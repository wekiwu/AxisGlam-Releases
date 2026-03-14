// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// cutcode.cpp — CutCode primitive implementations.

#include "cutcode.h"

#include <cmath>
#include <QtMath>

namespace laserapp {

// ── QuadCut ─────────────────────────────────────────────────────────────

double QuadCut::length() const
{
    // Approximate quadratic Bézier length using 16-point polyline.
    constexpr int N = 16;
    double len = 0.0;
    QPointF prev = p0;
    for (int i = 1; i <= N; ++i) {
        double t = static_cast<double>(i) / N;
        double u = 1.0 - t;
        QPointF pt = u * u * p0 + 2.0 * u * t * p1 + t * t * p2;
        len += QLineF(prev, pt).length();
        prev = pt;
    }
    return len;
}

QVector<QPointF> QuadCut::toPolyline(double resolution) const
{
    double totalLen = length();
    int n = std::max(2, static_cast<int>(std::ceil(totalLen / resolution)));
    QVector<QPointF> pts;
    pts.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        double t = static_cast<double>(i) / n;
        double u = 1.0 - t;
        pts.push_back(u * u * p0 + 2.0 * u * t * p1 + t * t * p2);
    }
    return pts;
}

// ── CubicCut ────────────────────────────────────────────────────────────

double CubicCut::length() const
{
    constexpr int N = 32;
    double len = 0.0;
    QPointF prev = p0;
    for (int i = 1; i <= N; ++i) {
        double t = static_cast<double>(i) / N;
        double u = 1.0 - t;
        QPointF pt = u*u*u * p0 + 3.0*u*u*t * p1 + 3.0*u*t*t * p2 + t*t*t * p3;
        len += QLineF(prev, pt).length();
        prev = pt;
    }
    return len;
}

QVector<QPointF> CubicCut::toPolyline(double resolution) const
{
    double totalLen = length();
    int n = std::max(2, static_cast<int>(std::ceil(totalLen / resolution)));
    QVector<QPointF> pts;
    pts.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        double t = static_cast<double>(i) / n;
        double u = 1.0 - t;
        pts.push_back(u*u*u * p0 + 3.0*u*u*t * p1 + 3.0*u*t*t * p2 + t*t*t * p3);
    }
    return pts;
}

// ── PlotCut ─────────────────────────────────────────────────────────────

double PlotCut::length() const
{
    double len = 0.0;
    for (int i = 1; i < points.size(); ++i)
        len += QLineF(points[i - 1].pos, points[i].pos).length();
    return len;
}

QVector<QPointF> PlotCut::toPolyline(double /*res*/) const
{
    QVector<QPointF> pts;
    pts.reserve(points.size());
    for (const auto &pp : points)
        pts.push_back(pp.pos);
    return pts;
}

// ── CutCode container ──────────────────────────────────────────────────

double CutCode::totalCutLength() const
{
    double total = 0.0;
    for (const auto &obj : objects_)
        if (obj->settings.laserOn)
            total += obj->length();
    return total;
}

double CutCode::totalTravelLength() const
{
    double total = 0.0;
    for (const auto &obj : objects_)
        if (!obj->settings.laserOn && obj->type == CutType::Goto)
            total += obj->length();
    return total;
}

double CutCode::estimatedTimeSeconds() const
{
    double totalSec = 0.0;
    for (const auto &obj : objects_) {
        if (obj->type == CutType::Wait) {
            auto wt = std::static_pointer_cast<WaitCut>(obj);
            totalSec += wt->durationMs / 1000.0;
        } else if (obj->type == CutType::Dwell) {
            auto dw = std::static_pointer_cast<DwellCut>(obj);
            totalSec += dw->durationMs / 1000.0;
        } else {
            double len = obj->length();
            double speed = obj->settings.speedMmPerMin;
            if (speed < 1.0) speed = 3000.0; // default rapid
            totalSec += (len / speed) * 60.0;
        }
    }
    return totalSec;
}

} // namespace laserapp
