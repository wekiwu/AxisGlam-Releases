// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QRect>
#include <QSize>
#include <QRectF>

// Computes pixel rectangle corresponding to a normalized [0..1] crop rectangle.
QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In);
