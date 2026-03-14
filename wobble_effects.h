// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// wobble_effects.h — Wobble / oscillation pattern effects for laser toolpaths.
//
// Inspired by MeerK40t's wobble module.  Each pattern modifies a straight-line
// cut by adding perpendicular oscillation, producing wider kerf, improved
// aesthetics, or specific welding patterns.
//
// Usage:
//   WobbleEffect fx;
//   fx.pattern  = WobblePattern::Circle;
//   fx.radius   = 0.3;  // mm
//   fx.speed    = 20.0; // oscillations per mm of travel
//   auto pts = applyWobble(QPointF(0,0), QPointF(10,0), fx);

#pragma once

#include <QPointF>
#include <QVector>

namespace laserapp {

// ── Pattern catalogue ───────────────────────────────────────────────────

enum class WobblePattern {
    Circle     = 0,  // circular oscillation (like orbital welding)
    SineWave   = 1,  // sine wave perpendicular to travel
    SawTooth   = 2,  // triangular wave — ramp up, snap down
    Square     = 3,  // square wave (back-and-forth jumps)
    Jigsaw     = 4,  // interlocking zigzag
    Gear       = 5,  // gear-tooth pattern
    Meander    = 6,  // Greek key / meander
    FigureEight= 7,  // figure-8 (Lissajous 1:2)
    Infinity   = 8,  // rotated figure-8
    Spiral     = 9,  // spiral out and back
};

// ── Effect parameters ───────────────────────────────────────────────────

struct WobbleEffect {
    WobblePattern pattern = WobblePattern::Circle;
    double radius    = 0.3;   // max perpendicular deflection (mm)
    double speed     = 20.0;  // oscillations per mm of line travel
    double amplitude2 = 0.0;  // secondary amplitude (for figure-8, meander)
    double phase     = 0.0;   // phase offset in radians
    int    resolution = 10;   // points per oscillation cycle
    bool   enabled   = false;
};

// ── Public API ──────────────────────────────────────────────────────────

/// Apply wobble effect to a straight segment.  Returns densified polyline
/// with the oscillation pattern applied.  If effect is disabled, returns
/// {start, end}.
QVector<QPointF> applyWobble(const QPointF &start,
                              const QPointF &end,
                              const WobbleEffect &fx);

/// Apply wobble effect to an entire polyline (each consecutive pair
/// of points is treated as a straight segment).
QVector<QPointF> applyWobbleToPolyline(const QVector<QPointF> &polyline,
                                        const WobbleEffect &fx);

} // namespace laserapp
