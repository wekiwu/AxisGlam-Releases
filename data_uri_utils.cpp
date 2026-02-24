#include "data_uri_utils.h"

#include <QtCore/QBuffer>
#include <QtCore/QUrl>
#include <QtCore/QRegularExpression>
#include <QtGui/QImageReader>
#include <QtCore/QCryptographicHash>
#include <QtCore/QStandardPaths>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtGui/QImageWriter>

namespace laserapp {

QImage decodeImageFromDataBytes(const QByteArray &bytes) {
    try {
        if (bytes.isEmpty()) return QImage();
        QBuffer buf;
        buf.setData(bytes);
        if (!buf.open(QIODevice::ReadOnly)) return QImage();

        QImageReader reader(&buf);
        reader.setAutoTransform(true);
        reader.setDecideFormatFromContent(true);
        QImage img = reader.read();

        // Fallback to QImage::loadFromData if reader fails for some reason.
        if (img.isNull()) {
            QImage tmp;
            tmp.loadFromData(bytes);
            img = tmp;
        }

        if (img.isNull()) return QImage();

        // Ensure we return an ARGB32 image so callers can rely on alpha channel
        if (img.format() != QImage::Format_ARGB32) {
            img = img.convertToFormat(QImage::Format_ARGB32);
        }
        return img;
    } catch (...) {
        return QImage();
    }
}

QImage decodeImageFromDataHref(const QString &href) {
    try {
        const QString h = href.trimmed();
        if (!h.startsWith("data:", Qt::CaseInsensitive)) return QImage();
        const int comma = h.indexOf(',');
        if (comma <= 0) return QImage();

        const QString meta = h.left(comma);
        QString payload = h.mid(comma + 1);
        // data: payload may be percent-encoded; decode then strip whitespace.
        payload = QUrl::fromPercentEncoding(payload.toUtf8());
        static const QRegularExpression reWhitespace(QStringLiteral("\\s+"));
        payload.remove(reWhitespace);

        QByteArray bytes;
        if (meta.contains("base64", Qt::CaseInsensitive)) {
            bytes = QByteArray::fromBase64(payload.toUtf8());
        } else {
            bytes = payload.toUtf8();
        }

        return decodeImageFromDataBytes(bytes);
    } catch (...) {
        return QImage();
    }
}

QString cacheImageToFileUrl(const QImage &img, const QString &ext) {
    if (img.isNull()) return QString();

    // Encode image as PNG bytes (lossless, keeps alpha)
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    QImageWriter w(&buf, "png");
    w.setQuality(-1);
    if (!w.write(img)) return QString();
    buf.close();

    // Content-address the image
    const QByteArray key = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex();

    // Determine cache dir (mirror svg_view's layout: <temp>/AxisGlam/remote_images)
    QString cacheBase = QDir::tempPath();
    QDir d(cacheBase);
    if (!d.exists("AxisGlam")) d.mkdir("AxisGlam");
    d.cd("AxisGlam");
    if (!d.exists("remote_images")) d.mkdir("remote_images");
    d.cd("remote_images");

    QString outPath = d.filePath(QString::fromLatin1(key) + "." + ext);
    if (QFileInfo::exists(outPath) && QFileInfo(outPath).size() > 0) {
        return QUrl::fromLocalFile(QFileInfo(outPath).absoluteFilePath()).toString();
    }

    QFile f(outPath);
    if (!f.open(QIODevice::WriteOnly)) return QString();
    if (f.write(bytes) != bytes.size()) return QString();
    f.close();
    return QUrl::fromLocalFile(QFileInfo(outPath).absoluteFilePath()).toString();
}

QString imageToDataUri(const QImage &img, const QString &format) {
    if (img.isNull()) return QString();

    // Make a copy to ensure DPI metadata is set if not already present
    QImage imgWithDpi = img;
    // If image has no DPI set, set it to 96 DPI (standard screen resolution)
    // This ensures consistent size calculations when the image is decoded later
    if (imgWithDpi.dotsPerMeterX() == 0 || imgWithDpi.dotsPerMeterY() == 0) {
        const int dpm = qRound(96.0 * 39.3701); // 96 DPI in dots per meter
        imgWithDpi.setDotsPerMeterX(dpm);
        imgWithDpi.setDotsPerMeterY(dpm);
        qDebug() << "imageToDataUri: Set default DPI (96) on image";
    } else {
        qDebug() << "imageToDataUri: Image already has DPI:"
                 << (imgWithDpi.dotsPerMeterX() / 39.3701) << "x"
                 << (imgWithDpi.dotsPerMeterY() / 39.3701);
    }

    // Encode image to specified format (default PNG which preserves DPI)
    QByteArray imgData;
    QBuffer buffer(&imgData);
    buffer.open(QIODevice::WriteOnly);
    if (!imgWithDpi.save(&buffer, format.toUtf8().constData())) {
        return QString();
    }

    // Convert to base64 and create data URI
    const QString base64 = imgData.toBase64();
    const QString mimeType = format.toLower() == "jpg" || format.toLower() == "jpeg"
        ? "image/jpeg"
        : QString("image/%1").arg(format.toLower());

    return QString("data:%1;base64,%2").arg(mimeType, base64);
}

} // namespace laserapp