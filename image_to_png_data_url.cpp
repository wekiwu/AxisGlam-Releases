#include "image_to_png_data_url.h"
#include <QBuffer>
#include <QImageWriter>

QString imageToPngDataUrl(const QImage &img) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return QString();
    }
    
    // Only embed small images as base64 to avoid memory issues
    // For larger images, return empty and let caller use file URL fallback
    const qint64 pixelCount = static_cast<qint64>(img.width()) * img.height();
    const qint64 maxEmbedPixels = 256 * 256; // Only embed very small images
    
    if (pixelCount > maxEmbedPixels) {
        // Return empty - caller should fall back to file URL
        return QString();
    }
    
    // For small images, embed as base64
    QByteArray bytes;
    QBuffer buf(&bytes);
    if (!buf.open(QIODevice::WriteOnly)) {
        return QString();
    }
    
    QImageWriter w(&buf, "PNG");
    if (!w.write(img)) {
        return QString();
    }
    const QByteArray b64 = bytes.toBase64();
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(b64);
}
