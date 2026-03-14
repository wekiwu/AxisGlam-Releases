// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtGui/QImage>
#include <QtCore/QByteArray>
#include <QtCore/QSize>

namespace laserapp {

// Render SVG bytes into a QImage using Cairo + librsvg when available.
// Returns true on success and places image in outImage (ARGB32), sized to targetPx.
// If targetPx is empty, renderer's default size or a reasonable default is used.
bool renderSvgBytesWithCairo(const QByteArray &svgBytes, QImage &outImage, const QSize &targetPx = QSize());

} // namespace laserapp
