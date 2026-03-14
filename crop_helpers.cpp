// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "crop_helpers.h"

QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In) {
    const int w = sz.width();
    const int h = sz.height();
    if (w <= 0 || h <= 0) {
        return QRect();
    }
    QRectF r = crop01In.normalized();
    const double x0 = std::clamp(r.x(), 0.0, 1.0);
    const double y0 = std::clamp(r.y(), 0.0, 1.0);
    const double x1 = std::clamp(r.x() + r.width(), 0.0, 1.0);
    const double y1 = std::clamp(r.y() + r.height(), 0.0, 1.0);
    if (x1 <= x0 + 1e-12 || y1 <= y0 + 1e-12) {
        return QRect();
    }
    const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
    const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
    const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
    const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
    return QRect(ix0, iy0, ix1 - ix0, iy1 - iy0);
}
