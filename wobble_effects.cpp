// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// wobble_effects.cpp — Wobble / oscillation pattern implementations.

#include "wobble_effects.h"

#include <QtMath>
#include <cmath>

namespace laserapp {

// ── Pattern generators ──────────────────────────────────────────────────
//
// Each takes a parameter t ∈ [0, N_cycles] and returns perpendicular
// (u) and tangential (v) offsets in mm.

static void wobbleCircle(double t, double r, double /*amp2*/, QPointF &offset)
{
    double angle = t * 2.0 * M_PI;
    offset = QPointF(r * std::cos(angle), r * std::sin(angle));
}

static void wobbleSine(double t, double r, double /*amp2*/, QPointF &offset)
{
    // Perpendicular sine wave, no tangential deviation
    offset = QPointF(0.0, r * std::sin(t * 2.0 * M_PI));
}

static void wobbleSawTooth(double t, double r, double /*amp2*/, QPointF &offset)
{
    double frac = t - std::floor(t);
    offset = QPointF(0.0, r * (2.0 * frac - 1.0));
}

static void wobbleSquare(double t, double r, double /*amp2*/, QPointF &offset)
{
    double frac = t - std::floor(t);
    offset = QPointF(0.0, frac < 0.5 ? r : -r);
}

static void wobbleJigsaw(double t, double r, double /*amp2*/, QPointF &offset)
{
    // Zigzag with interlocking teeth
    double frac = t - std::floor(t);
    double y;
    if (frac < 0.25)       y = r * (frac / 0.25);
    else if (frac < 0.5)   y = r;
    else if (frac < 0.75)  y = r * (1.0 - (frac - 0.5) / 0.25);
    else                    y = 0.0;
    offset = QPointF(0.0, y - r * 0.5);
}

static void wobbleGear(double t, double r, double /*amp2*/, QPointF &offset)
{
    // Gear tooth: rectangular pulses with ramp transitions
    double frac = t - std::floor(t);
    double rampWidth = 0.1;
    double y;
    if (frac < rampWidth) {
        y = r * (frac / rampWidth);
    } else if (frac < 0.5 - rampWidth) {
        y = r;
    } else if (frac < 0.5 + rampWidth) {
        y = r * (1.0 - (frac - 0.5 + rampWidth) / (2.0 * rampWidth));
    } else if (frac < 1.0 - rampWidth) {
        y = 0.0;
    } else {
        y = r * ((frac - 1.0 + rampWidth) / rampWidth);
    }
    offset = QPointF(0.0, y - r * 0.5);
}

static void wobbleMeander(double t, double r, double amp2, QPointF &offset)
{
    // Greek key pattern — step function in both axes
    double tangentialAmp = amp2 > 0.0 ? amp2 : r * 0.5;
    int phase = static_cast<int>(std::floor(t * 4.0)) % 4;
    switch (phase) {
    case 0: offset = QPointF(tangentialAmp, r);  break;
    case 1: offset = QPointF(tangentialAmp, -r); break;
    case 2: offset = QPointF(-tangentialAmp, -r); break;
    case 3: offset = QPointF(-tangentialAmp, r);  break;
    }
}

static void wobbleFigureEight(double t, double r, double amp2, QPointF &offset)
{
    // Lissajous 1:2 — figure-8 shape
    double a2 = amp2 > 0.0 ? amp2 : r * 0.6;
    double angle = t * 2.0 * M_PI;
    offset = QPointF(a2 * std::sin(angle), r * std::sin(2.0 * angle));
}

static void wobbleInfinity(double t, double r, double amp2, QPointF &offset)
{
    // Rotated figure-8 (lemniscate-like)
    double a2 = amp2 > 0.0 ? amp2 : r;
    double angle = t * 2.0 * M_PI;
    double denom = 1.0 + std::sin(angle) * std::sin(angle);
    offset = QPointF(a2 * std::cos(angle) / denom,
                     r * std::sin(angle) * std::cos(angle) / denom);
}

static void wobbleSpiral(double t, double r, double /*amp2*/, QPointF &offset)
{
    // Spiral out and back per cycle
    double frac = t - std::floor(t);
    double rCur = (frac < 0.5) ? (r * frac * 2.0) : (r * (1.0 - frac) * 2.0);
    double angle = t * 2.0 * M_PI;
    offset = QPointF(rCur * std::cos(angle), rCur * std::sin(angle));
}

using WobbleFunc = void (*)(double t, double r, double amp2, QPointF &offset);

static WobbleFunc getPatternFunc(WobblePattern p)
{
    switch (p) {
    case WobblePattern::Circle:      return wobbleCircle;
    case WobblePattern::SineWave:    return wobbleSine;
    case WobblePattern::SawTooth:    return wobbleSawTooth;
    case WobblePattern::Square:      return wobbleSquare;
    case WobblePattern::Jigsaw:      return wobbleJigsaw;
    case WobblePattern::Gear:        return wobbleGear;
    case WobblePattern::Meander:     return wobbleMeander;
    case WobblePattern::FigureEight: return wobbleFigureEight;
    case WobblePattern::Infinity:    return wobbleInfinity;
    case WobblePattern::Spiral:      return wobbleSpiral;
    }
    return wobbleSine;
}

// ── Public API ──────────────────────────────────────────────────────────

QVector<QPointF> applyWobble(const QPointF &start,
                              const QPointF &end,
                              const WobbleEffect &fx)
{
    if (!fx.enabled || fx.radius < 1e-6 || fx.speed < 1e-6) {
        return {start, end};
    }

    QPointF delta = end - start;
    double length = std::sqrt(delta.x() * delta.x() + delta.y() * delta.y());
    if (length < 1e-9) return {start};

    // Unit tangent and perpendicular vectors
    QPointF tangent(delta.x() / length, delta.y() / length);
    QPointF perp(-tangent.y(), tangent.x()); // 90° CCW

    double totalCycles = length * fx.speed;
    int totalPoints = std::max(2, static_cast<int>(totalCycles * fx.resolution));

    QVector<QPointF> pts;
    pts.reserve(totalPoints);

    WobbleFunc func = getPatternFunc(fx.pattern);

    for (int i = 0; i < totalPoints; ++i) {
        double frac = static_cast<double>(i) / (totalPoints - 1);
        double t = frac * totalCycles + fx.phase / (2.0 * M_PI);

        // Base position along line
        QPointF base = start + delta * frac;

        // Wobble offset in local frame (x = tangent, y = perpendicular)
        QPointF localOffset;
        func(t, fx.radius, fx.amplitude2, localOffset);

        // Transform to world frame
        pts.push_back(base + perp * localOffset.y() + tangent * localOffset.x());
    }

    return pts;
}

QVector<QPointF> applyWobbleToPolyline(const QVector<QPointF> &polyline,
                                        const WobbleEffect &fx)
{
    if (!fx.enabled || polyline.size() < 2)
        return polyline;

    QVector<QPointF> result;
    result.reserve(polyline.size() * fx.resolution);

    for (int i = 0; i + 1 < polyline.size(); ++i) {
        QVector<QPointF> seg = applyWobble(polyline[i], polyline[i + 1], fx);
        if (i > 0 && !seg.isEmpty()) {
            // Skip first point of subsequent segments (= last point of previous)
            result.append(seg.mid(1));
        } else {
            result.append(seg);
        }
    }

    return result;
}

} // namespace laserapp
