// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// cylinder_correction.cpp — Geometric cylinder warp correction.

#include "cylinder_correction.h"

#include <cmath>
#include <QtMath>
#include <algorithm>

namespace laserapp {

// ── Point correction ────────────────────────────────────────────────────

QPointF cylinderCorrectPoint(const QPointF &pt, const CylinderConfig &cfg)
{
    if (!cfg.enabled || cfg.objectDiameter < 0.01)
        return pt;

    double r = cfg.objectDiameter / 2.0;
    double center = cfg.centerOffset;

    if (cfg.xAxis) {
        // Horizontal cylinder: correct X coordinate
        double xRel = pt.x() - center;
        // Clamp to valid range: |x - center| / r must be <= 1 for asin,
        // but we're going the other direction: x' = r * sin(x / r)
        double angle = xRel / r;
        double xCorrected = r * std::sin(angle);
        if (cfg.mirror) xCorrected = -xCorrected;
        return QPointF(xCorrected + center, pt.y());
    } else {
        // Vertical cylinder: correct Y coordinate
        double yRel = pt.y() - center;
        double angle = yRel / r;
        double yCorrected = r * std::sin(angle);
        if (cfg.mirror) yCorrected = -yCorrected;
        return QPointF(pt.x(), yCorrected + center);
    }
}

// ── Polyline correction ─────────────────────────────────────────────────

QVector<QPointF> cylinderCorrectPolyline(const QVector<QPointF> &pts,
                                          const CylinderConfig &cfg)
{
    if (!cfg.enabled) return pts;

    QVector<QPointF> result;
    result.reserve(pts.size());
    for (const QPointF &p : pts)
        result.push_back(cylinderCorrectPoint(p, cfg));
    return result;
}

// ── Image pre-warp ──────────────────────────────────────────────────────

QImage cylinderWarpImage(const QImage &src, const CylinderConfig &cfg, double dpi)
{
    if (!cfg.enabled || cfg.objectDiameter < 0.01 || src.isNull())
        return src;

    double r = cfg.objectDiameter / 2.0;
    double pxPerMm = dpi / 25.4;

    int srcW = src.width();
    int srcH = src.height();

    // The warped image dimensions: for a full cylinder half (angle from -pi/2 to pi/2),
    // the arc length = r * pi, which maps to a flat width of 2*r.
    // We keep the output the same size as input; the mapping handles the stretching.

    double srcWidthMm = srcW / pxPerMm;
    double centerMm = srcWidthMm / 2.0;

    // Work in ARGB32 for fast scanLine access
    QImage src32 = src.format() == QImage::Format_ARGB32
                       ? src
                       : src.convertToFormat(QImage::Format_ARGB32);
    QImage dst(srcW, srcH, QImage::Format_ARGB32);
    dst.fill(Qt::white);

    bool horizontal = cfg.xAxis;

    for (int dstY = 0; dstY < srcH; ++dstY) {
        auto *dstLine = reinterpret_cast<QRgb *>(dst.scanLine(dstY));

        if (horizontal) {
            const auto *srcLine =
                reinterpret_cast<const QRgb *>(src32.constScanLine(dstY));
            for (int dstX = 0; dstX < srcW; ++dstX) {
                double dstMm = (dstX / pxPerMm) - centerMm;
                double ratio = dstMm / r;
                if (ratio < -1.0 || ratio > 1.0) continue;

                double srcMm = r * std::asin(ratio);
                double srcPx = (srcMm + centerMm) * pxPerMm;
                int sx = static_cast<int>(std::round(srcPx));
                if (sx < 0 || sx >= srcW) continue;
                dstLine[dstX] = srcLine[sx];
            }
        } else {
            for (int dstX = 0; dstX < srcW; ++dstX) {
                double centerMmY = (srcH / pxPerMm) / 2.0;
                double dstMm = (dstY / pxPerMm) - centerMmY;
                double ratio = dstMm / r;
                if (ratio < -1.0 || ratio > 1.0) continue;

                double srcMm = r * std::asin(ratio);
                double srcPx = (srcMm + centerMmY) * pxPerMm;
                int sy = static_cast<int>(std::round(srcPx));
                if (sy < 0 || sy >= srcH) continue;
                const auto *srcLine =
                    reinterpret_cast<const QRgb *>(src32.constScanLine(sy));
                dstLine[dstX] = srcLine[dstX];
            }
        }
    }

    return dst;
}

} // namespace laserapp
