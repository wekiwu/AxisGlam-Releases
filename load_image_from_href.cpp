// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "load_image_from_href.h"
#include "data_uri_utils.h"
#include <QUrl>
#include <QFileInfo>
#include <QImageReader>

QImage loadImageFromHref(const QString &hrefRaw) {
    try {
        const QString href = hrefRaw.trimmed();
        if (href.isEmpty()) {
            return QImage();
        }
        if (href.startsWith("data:", Qt::CaseInsensitive)) {
            return laserapp::decodeImageFromDataHref(href);
        }

        QUrl url(href);
        QString localPath;
        if (url.isValid() && url.isLocalFile()) {
            localPath = url.toLocalFile();
        } else {
            localPath = href;
        }
        if (localPath.isEmpty() || !QFileInfo::exists(localPath)) {
            return QImage();
        }

        QImageReader reader(localPath);
        reader.setAutoTransform(true);
        return reader.read();
    } catch (...) {
        return QImage();
    }
}
