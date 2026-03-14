// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "image_to_png_data_url.h"
#include <QBuffer>
#include <QImageWriter>

QString imageToPngDataUrl(const QImage &img) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return QString();
    }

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
