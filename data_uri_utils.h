// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtGui/QImage>
#include <QtCore/QByteArray>
#include <QtCore/QString>

// Decode an image provided as raw bytes and return a QImage converted to
// Format_ARGB32 (preserving alpha when present).
namespace laserapp {
QImage decodeImageFromDataBytes(const QByteArray &bytes);

// Decode an image referenced by a data: URI (e.g. "data:image/png;base64,...").
// Returns an ARGB32 QImage or a null QImage on failure.
QImage decodeImageFromDataHref(const QString &href);

// Cache an ARGB image as a PNG on disk and return a file:// URL string to the cached image.
// File names are content-addressed (SHA1 of PNG bytes) so repeated writes are deduplicated.
QString cacheImageToFileUrl(const QImage &img, const QString &ext = "png");

// Convert an image to a data URI for portable embedding in documents.
// Returns "data:image/png;base64,..." or empty string on failure.
QString imageToDataUri(const QImage &img, const QString &format = "PNG");
}