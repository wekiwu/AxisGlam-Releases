// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "zip_extractor.h"
#if __has_include(<private/qzipreader_p.h>)
#include <private/qzipreader_p.h>
#define LASERAPP_HAS_QZIPREADER 1
#else
#define LASERAPP_HAS_QZIPREADER 0
#endif
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QBuffer>
#include <QRegularExpression>

namespace laserapp {

// Static member initialization
int ZipExtractor::maxExtractionSizeMB_ = 500;

// Thread-local error storage
namespace {
    thread_local QString g_lastError;
}

// ═══════════════════════════════════════════════════════════════════════════
// File Extraction
// ═══════════════════════════════════════════════════════════════════════════

QByteArray ZipExtractor::extractFile(const QString &zipPath, const QString &fileName) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    Q_UNUSED(fileName);
    setError(QStringLiteral("ZIP extraction unavailable: Qt private ZIP reader headers are not installed in this build."));
    return QByteArray();
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot open ZIP file: ") + zipPath);
        return QByteArray();
    }

    const QByteArray data = zip.fileData(fileName);
    if (data.isEmpty()) {
        // Try case-insensitive match
        const auto entries = zip.fileInfoList();
        for (const auto &entry : entries) {
            if (entry.filePath.compare(fileName, Qt::CaseInsensitive) == 0) {
                return zip.fileData(entry.filePath);
            }
        }
        setError(QStringLiteral("File not found in ZIP: ") + fileName);
    }
    return data;
#endif
}

bool ZipExtractor::extractAll(const QString &zipPath, const QString &destDir, bool overwrite) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    Q_UNUSED(destDir);
    Q_UNUSED(overwrite);
    setError(QStringLiteral("ZIP extraction unavailable: Qt private ZIP reader headers are not installed in this build."));
    return false;
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot open ZIP file: ") + zipPath);
        return false;
    }

    if (!ensureDirectory(destDir)) {
        setError(QStringLiteral("Cannot create destination directory: ") + destDir);
        return false;
    }

    // Check total uncompressed size against limit
    qint64 totalSize = 0;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (!entry.isDir)
            totalSize += entry.size;
    }
    const qint64 limitBytes = static_cast<qint64>(maxExtractionSizeMB_) * 1024 * 1024;
    if (totalSize > limitBytes) {
        setError(QStringLiteral("ZIP exceeds size limit (%1 MB > %2 MB)")
                     .arg(totalSize / (1024 * 1024))
                     .arg(maxExtractionSizeMB_));
        return false;
    }

    bool success = true;
    for (const auto &entry : entries) {
        if (entry.isDir) continue;

        const QString safePath = sanitizePath(entry.filePath);
        if (safePath.isEmpty()) continue;

        const QString fullPath = destDir + QStringLiteral("/") + safePath;
        QFileInfo fi(fullPath);
        if (!ensureDirectory(fi.path())) {
            success = false;
            continue;
        }

        if (!overwrite && fi.exists()) continue;

        const QByteArray data = zip.fileData(entry.filePath);
        if (!writeFile(fullPath, data, overwrite)) {
            success = false;
        }
    }
    return success;
#endif
}

int ZipExtractor::extractPattern(const QString &zipPath, const QString &destDir,
                                  const QString &pattern, bool overwrite) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    Q_UNUSED(destDir);
    Q_UNUSED(pattern);
    Q_UNUSED(overwrite);
    setError(QStringLiteral("ZIP extraction unavailable: Qt private ZIP reader headers are not installed in this build."));
    return 0;
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot open ZIP file: ") + zipPath);
        return 0;
    }

    if (!ensureDirectory(destDir)) {
        setError(QStringLiteral("Cannot create destination directory: ") + destDir);
        return 0;
    }

    // Convert wildcard pattern to regex
    const QRegularExpression rx(QRegularExpression::wildcardToRegularExpression(pattern),
                                QRegularExpression::CaseInsensitiveOption);
    int extracted = 0;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (entry.isDir) continue;
        if (!rx.match(entry.filePath).hasMatch()) continue;

        const QString safePath = sanitizePath(entry.filePath);
        if (safePath.isEmpty()) continue;

        const QString fullPath = destDir + QStringLiteral("/") + safePath;
        QFileInfo fi(fullPath);
        if (!ensureDirectory(fi.path())) continue;
        if (!overwrite && fi.exists()) continue;

        const QByteArray data = zip.fileData(entry.filePath);
        if (writeFile(fullPath, data, overwrite))
            ++extracted;
    }
    return extracted;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════
// Memory-Based Extraction
// ═══════════════════════════════════════════════════════════════════════════

bool ZipExtractor::extractFromMemory(const QByteArray &zipData, const QString &destDir,
                                      bool overwrite) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipData);
    Q_UNUSED(destDir);
    Q_UNUSED(overwrite);
    setError(QStringLiteral("ZIP extraction unavailable: Qt private ZIP reader headers are not installed in this build."));
    return false;
#else
    QBuffer buffer;
    buffer.setData(zipData);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot read ZIP data from memory"));
        return false;
    }

    if (!ensureDirectory(destDir)) {
        setError(QStringLiteral("Cannot create destination directory: ") + destDir);
        return false;
    }

    // Check total uncompressed size
    qint64 totalSize = 0;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (!entry.isDir)
            totalSize += entry.size;
    }
    const qint64 limitBytes = static_cast<qint64>(maxExtractionSizeMB_) * 1024 * 1024;
    if (totalSize > limitBytes) {
        setError(QStringLiteral("ZIP exceeds size limit (%1 MB > %2 MB)")
                     .arg(totalSize / (1024 * 1024))
                     .arg(maxExtractionSizeMB_));
        return false;
    }

    bool success = true;
    for (const auto &entry : entries) {
        if (entry.isDir) continue;

        const QString safePath = sanitizePath(entry.filePath);
        if (safePath.isEmpty()) continue;

        const QString fullPath = destDir + QStringLiteral("/") + safePath;
        QFileInfo fi(fullPath);
        if (!ensureDirectory(fi.path())) {
            success = false;
            continue;
        }
        if (!overwrite && fi.exists()) continue;

        const QByteArray data = zip.fileData(entry.filePath);
        if (!writeFile(fullPath, data, overwrite)) {
            success = false;
        }
    }
    return success;
#endif
}

QByteArray ZipExtractor::extractFileFromMemory(const QByteArray &zipData, const QString &fileName) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipData);
    Q_UNUSED(fileName);
    setError(QStringLiteral("ZIP extraction unavailable: Qt private ZIP reader headers are not installed in this build."));
    return QByteArray();
#else
    QBuffer buffer;
    buffer.setData(zipData);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot read ZIP data from memory"));
        return QByteArray();
    }

    const QByteArray data = zip.fileData(fileName);
    if (data.isEmpty()) {
        // Try case-insensitive match
        const auto entries = zip.fileInfoList();
        for (const auto &entry : entries) {
            if (entry.filePath.compare(fileName, Qt::CaseInsensitive) == 0) {
                return zip.fileData(entry.filePath);
            }
        }
        setError(QStringLiteral("File not found in ZIP: ") + fileName);
    }
    return data;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════
// Archive Inspection
// ═══════════════════════════════════════════════════════════════════════════

QStringList ZipExtractor::listFiles(const QString &zipPath) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    setError(QStringLiteral("ZIP listing unavailable: Qt private ZIP reader headers are not installed in this build."));
    return QStringList();
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot open ZIP file: ") + zipPath);
        return QStringList();
    }

    QStringList result;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (!entry.isDir)
            result.append(entry.filePath);
    }
    return result;
#endif
}

QStringList ZipExtractor::listFilesInMemory(const QByteArray &zipData) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipData);
    setError(QStringLiteral("ZIP listing unavailable: Qt private ZIP reader headers are not installed in this build."));
    return QStringList();
#else
    QBuffer buffer;
    buffer.setData(zipData);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot read ZIP data from memory"));
        return QStringList();
    }

    QStringList result;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (!entry.isDir)
            result.append(entry.filePath);
    }
    return result;
#endif
}

bool ZipExtractor::containsFile(const QString &zipPath, const QString &fileName) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    Q_UNUSED(fileName);
    setError(QStringLiteral("ZIP inspection unavailable: Qt private ZIP reader headers are not installed in this build."));
    return false;
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) return false;

    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (entry.filePath.compare(fileName, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
#endif
}

qint64 ZipExtractor::totalUncompressedSize(const QString &zipPath) {
    clearError();
#if !LASERAPP_HAS_QZIPREADER
    Q_UNUSED(zipPath);
    setError(QStringLiteral("ZIP inspection unavailable: Qt private ZIP reader headers are not installed in this build."));
    return -1;
#else
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError(QStringLiteral("Cannot open ZIP file: ") + zipPath);
        return -1;
    }

    qint64 total = 0;
    const auto entries = zip.fileInfoList();
    for (const auto &entry : entries) {
        if (!entry.isDir)
            total += entry.size;
    }
    return total;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════
// Validation & Security
// ═══════════════════════════════════════════════════════════════════════════

bool ZipExtractor::isValidZip(const QString &zipPath) {
    QFile file(zipPath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    
    // Check for ZIP magic number (PK\x03\x04)
    QByteArray header = file.read(4);
    return header.size() == 4 && 
           static_cast<unsigned char>(header[0]) == 0x50 && 
           static_cast<unsigned char>(header[1]) == 0x4B &&
           (static_cast<unsigned char>(header[2]) == 0x03 ||  
            static_cast<unsigned char>(header[2]) == 0x05) &&
           (static_cast<unsigned char>(header[3]) == 0x04 || 
            static_cast<unsigned char>(header[3]) == 0x06);
}

bool ZipExtractor::isValidZipData(const QByteArray &zipData) {
    if (zipData.size() < 4)
        return false;
    
    return static_cast<unsigned char>(zipData[0]) == 0x50 && 
           static_cast<unsigned char>(zipData[1]) == 0x4B &&
           (static_cast<unsigned char>(zipData[2]) == 0x03 ||  
            static_cast<unsigned char>(zipData[2]) == 0x05) &&
           (static_cast<unsigned char>(zipData[3]) == 0x04 || 
            static_cast<unsigned char>(zipData[3]) == 0x06);
}

void ZipExtractor::setMaxExtractionSize(int maxSizeMB) {
    if (maxSizeMB > 0) {
        maxExtractionSizeMB_ = maxSizeMB;
    }
}

int ZipExtractor::maxExtractionSize() {
    return maxExtractionSizeMB_;
}

// ═══════════════════════════════════════════════════════════════════════════
// Error Handling
// ═══════════════════════════════════════════════════════════════════════════

QString ZipExtractor::lastError() {
    return g_lastError;
}

void ZipExtractor::clearError() {
    g_lastError.clear();
}

// ═══════════════════════════════════════════════════════════════════════════
// Internal Helpers
// ═══════════════════════════════════════════════════════════════════════════

QString ZipExtractor::sanitizePath(const QString &path) {
    QString sanitized = path;
    sanitized.replace("\\", "/");
    
    if (sanitized.contains("..") || sanitized.startsWith("/")) {
        return QString();
    }
    
    return sanitized;
}

bool ZipExtractor::isSafePath(const QString &path) {
    if (path.isEmpty() || path.contains("..") || path.startsWith("/") || path.startsWith("\\")) {
        return false;
    }
    
    if (path.length() > 260) { // Windows MAX_PATH
        return false;
    }
    
    return true;
}

bool ZipExtractor::ensureDirectory(const QString &dir) {
    QDir d;
    return d.mkpath(dir);
}

bool ZipExtractor::writeFile(const QString &filePath, const QByteArray &data, bool overwrite) {
    QFileInfo info(filePath);
    
    if (info.exists() && !overwrite) {
        return false;
    }
    
    if (!ensureDirectory(info.path())) {
        return false;
    }
    
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    
    return file.write(data) == data.size();
}

void ZipExtractor::setError(const QString &message) {
    g_lastError = message;
}

// ═══════════════════════════════════════════════════════════════════════════
// Convenience Functions
// ═══════════════════════════════════════════════════════════════════════════

bool extractAmbientCGMaterial(const QString &zipPath, const QString &destDir) {
    // AmbientCG ZIPs typically contain files at the root or in a single subfolder:
    //   {AssetID}_{Resolution}-JPG/Color.jpg, Normal.jpg, Roughness.jpg, etc.
    // We extract the entire archive into destDir.
    if (!ZipExtractor::isValidZip(zipPath)) {
        ZipExtractor::clearError();
        return false;
    }

    if (!ZipExtractor::extractAll(zipPath, destDir, true)) {
        return false;
    }
    return true;
}

} // namespace laserapp
