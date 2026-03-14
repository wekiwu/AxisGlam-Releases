// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// zip_extractor.h
// Lightweight ZIP file extraction utility
// Uses Qt6's built-in QZipReader (private API) - no external dependencies required

#pragma once

#include <QString>
#include <QStringList>
#include <QByteArray>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════════════
// ZIP Extraction Utility
// ═══════════════════════════════════════════════════════════════════════════

/// Lightweight ZIP archive extraction utility
/// 
/// Implementation Details:
/// - Uses Qt6's built-in QZipReader from <private/qzipreader_p.h>
/// - No external dependencies (QuaZIP not required)
/// - Supports reading from file or memory buffer
/// - Includes security validation (path traversal protection, size limits)
/// 
/// Typical Usage:
/// ```cpp
/// // Extract entire archive
/// ZipExtractor::extractAll("materials.zip", "output/dir");
/// 
/// // Extract single file
/// QByteArray data = ZipExtractor::extractFile("archive.zip", "Color.jpg");
/// 
/// // Extract from downloaded data
/// QByteArray zipData = networkReply->readAll();
/// ZipExtractor::extractFromMemory(zipData, "dest/dir");
/// ```
class ZipExtractor {
public:
	// ───────────────────────────────────────────────────────────────────────
	// File Extraction
	// ───────────────────────────────────────────────────────────────────────
	
	/// Extract a single file from a ZIP archive
	/// @param zipPath Path to the ZIP file
	/// @param fileName Name of the file to extract (e.g., "Color.jpg", "Wood066/Normal.jpg")
	/// @return File contents as byte array (empty if not found or error)
	static QByteArray extractFile(const QString &zipPath, const QString &fileName);
	
	/// Extract all files from a ZIP archive to a destination directory
	/// @param zipPath Path to the ZIP file
	/// @param destDir Destination directory (created if doesn't exist)
	/// @param overwrite If true, overwrite existing files; if false, skip existing
	/// @return true if extraction successful (at least partially)
	static bool extractAll(const QString &zipPath, const QString &destDir, bool overwrite = true);
	
	/// Extract specific files matching a pattern
	/// @param zipPath Path to the ZIP file
	/// @param destDir Destination directory
	/// @param pattern Wildcard pattern (e.g., "*.jpg", "Wood066/*")
	/// @param overwrite Whether to overwrite existing files
	/// @return Number of files extracted
	static int extractPattern(const QString &zipPath, const QString &destDir, 
	                          const QString &pattern, bool overwrite = true);
	
	// ───────────────────────────────────────────────────────────────────────
	// Memory-Based Extraction
	// ───────────────────────────────────────────────────────────────────────
	
	/// Extract from a ZIP file loaded in memory (useful for network downloads)
	/// @param zipData ZIP file contents as byte array
	/// @param destDir Destination directory
	/// @param overwrite Whether to overwrite existing files
	/// @return true if extraction successful
	static bool extractFromMemory(const QByteArray &zipData, const QString &destDir, 
	                               bool overwrite = true);
	
	/// Extract a single file from memory-loaded ZIP
	/// @param zipData ZIP file contents
	/// @param fileName File to extract
	/// @return File contents (empty if not found)
	static QByteArray extractFileFromMemory(const QByteArray &zipData, const QString &fileName);
	
	// ───────────────────────────────────────────────────────────────────────
	// Archive Inspection
	// ───────────────────────────────────────────────────────────────────────
	
	/// List all files in a ZIP archive
	/// @param zipPath Path to the ZIP file
	/// @return List of file paths in the archive (empty on error)
	static QStringList listFiles(const QString &zipPath);
	
	/// List files in a memory-loaded ZIP
	/// @param zipData ZIP file contents
	/// @return List of file paths
	static QStringList listFilesInMemory(const QByteArray &zipData);
	
	/// Check if a file exists in the ZIP archive
	/// @param zipPath Path to the ZIP file
	/// @param fileName File to check
	/// @return true if file exists in archive
	static bool containsFile(const QString &zipPath, const QString &fileName);
	
	/// Get uncompressed size of a ZIP archive
	/// @param zipPath Path to the ZIP file
	/// @return Total uncompressed size in bytes (-1 on error)
	static qint64 totalUncompressedSize(const QString &zipPath);
	
	// ───────────────────────────────────────────────────────────────────────
	// Validation & Security
	// ───────────────────────────────────────────────────────────────────────
	
	/// Validate ZIP file integrity
	/// @param zipPath Path to the ZIP file
	/// @return true if ZIP file is valid and readable
	static bool isValidZip(const QString &zipPath);
	
	/// Validate memory-loaded ZIP data
	/// @param zipData ZIP file contents
	/// @return true if data is a valid ZIP archive
	static bool isValidZipData(const QByteArray &zipData);
	
	/// Set maximum extraction size limit (security measure)
	/// Prevents zip bombs (files with extreme compression ratios)
	/// @param maxSizeMB Maximum uncompressed size in megabytes (default: 500 MB)
	static void setMaxExtractionSize(int maxSizeMB);
	
	/// Get current extraction size limit
	/// @return Max size in MB
	static int maxExtractionSize();
	
	// ───────────────────────────────────────────────────────────────────────
	// Error Handling
	// ───────────────────────────────────────────────────────────────────────
	
	/// Get last error message
	/// @return Human-readable error description (empty if no error)
	static QString lastError();
	
	/// Clear last error
	static void clearError();
	
private:
	// Private constructor - this is a static utility class
	ZipExtractor() = delete;
	
	// ───────────────────────────────────────────────────────────────────────
	// Internal Helpers
	// ───────────────────────────────────────────────────────────────────────
	
	/// Sanitize a file path from ZIP to prevent directory traversal attacks
	/// Removes "..", absolute paths, and other security risks
	/// @param path Original path from ZIP entry
	/// @return Sanitized relative path (empty if invalid)
	static QString sanitizePath(const QString &path);
	
	/// Check if a path is safe for extraction
	/// @param path Path to validate
	/// @return true if path is safe
	static bool isSafePath(const QString &path);
	
	/// Ensure destination directory exists
	/// @param dir Directory path
	/// @return true if directory exists or was created
	static bool ensureDirectory(const QString &dir);
	
	/// Write extracted data to file
	/// @param filePath Destination file path
	/// @param data File contents
	/// @param overwrite Whether to overwrite existing file
	/// @return true if write successful
	static bool writeFile(const QString &filePath, const QByteArray &data, bool overwrite);
	
	/// Set error message (thread-local storage)
	static void setError(const QString &message);
	
	// ───────────────────────────────────────────────────────────────────────
	// Static Configuration
	// ───────────────────────────────────────────────────────────────────────
	
	static int maxExtractionSizeMB_;   // Global extraction size limit
};

// ═══════════════════════════════════════════════════════════════════════════
// Convenience Functions
// ═══════════════════════════════════════════════════════════════════════════

/// Quick check if a file is a ZIP archive (checks magic bytes)
/// @param filePath Path to file
/// @return true if file starts with ZIP magic bytes (PK\x03\x04)
inline bool isZipFile(const QString &filePath) {
	return ZipExtractor::isValidZip(filePath);
}

/// Extract ambientcg.com material ZIP (specific structure)
/// Expected format: {AssetID}_{Resolution}-JPG.zip containing Color.jpg, Normal.jpg, etc.
/// @param zipPath Path to material ZIP file
/// @param destDir Destination directory (will create {AssetID}/ subdirectory)
/// @return true if extraction successful
bool extractAmbientCGMaterial(const QString &zipPath, const QString &destDir);

} // namespace laserapp
