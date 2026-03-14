// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPolygonF>
#include <QTransform>
#include <QPointF>
#include <QString>
#include <QByteArray>
#include <QUrl>
#include <QRectF>
#include <optional>

namespace svg_image_utils {

bool isUniformScaleTranslateOnly(const QTransform &t, qreal *scaleOut = nullptr);

QPolygonF offsetClosedPolygonMiter(const QPolygonF &inPolyClosed, double offsetMm);

void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine);

void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine);

QString ensureCacheDir();

QString cacheBytesToFile(const QByteArray &bytes, const QString &extHint);

QString cacheDataImageToFileUrl(const QString &hrefRaw);

QString guessFileExtensionFromContentType(const QByteArray &contentType);

QString downloadRemoteToCache(const QUrl &url, int timeoutMs = 5000);

QString resolvedImageHrefToFileUrl(const QString &hrefRaw, const QString &baseDir);

std::optional<double> parseLenNumber(QStringView s);

QSize clampRasterSize(int w, int h);

QImage autoClearBackground(QImage img);

QString rasterizeSvgBytesToCachedPngUrl(const QByteArray &svgBytes, const QSize &targetPx);

QByteArray buildIsolatedElementSvgBytes(const QByteArray &fullSvg, const QString &elementId, const QRectF &elementDocRect);

QImage decodeImageFromDataBytes(const QByteArray &bytes);

} // namespace svg_image_utils