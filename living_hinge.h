// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// living_hinge.h — Living hinge pattern generator for laser cutting.
//
// A living hinge is a thin, flexible section of material created by cutting
// a pattern of repeated cuts that allows rigid materials (wood, acrylic)
// to bend.  Common patterns include:
//
//   - Straight cuts: parallel slits offset per row
//   - Lattice: diagonal cross-hatched slits
//   - Wavy: sinusoidal cuts
//   - Honeycomb: hexagonal cut cells
//   - Diamond: diamond-shaped openings
//   - Cross: repeated + shaped cuts
//
// Usage:
//   LivingHingeParams params;
//   params.pattern = LivingHingePattern::Straight;
//   params.width   = 100.0;
//   params.height  = 30.0;
//   params.cellWidth  = 4.0;
//   params.cellHeight = 4.0;
//   params.cutLength  = 3.0;
//   QPainterPath path = generateLivingHinge(params);

#pragma once

#include <QPainterPath>
#include <QPointF>
#include <QVector>

namespace laserapp {

// ── Pattern types ───────────────────────────────────────────────────────

enum class LivingHingePattern {
    Straight  = 0, // offset parallel slits (most common)
    Lattice   = 1, // diagonal cross-hatching
    Wavy      = 2, // sinusoidal cuts
    Honeycomb = 3, // hex cells
    Diamond   = 4, // diamond openings
    Cross     = 5, // + shaped cuts
};

// ── Parameters ──────────────────────────────────────────────────────────

struct LivingHingeParams {
    LivingHingePattern pattern = LivingHingePattern::Straight;

    // Overall area dimensions (mm)
    double width      = 100.0;
    double height     = 30.0;

    // Cell dimensions (mm)
    double cellWidth  = 4.0;
    double cellHeight = 4.0;

    // Cut parameters
    double cutLength  = 3.0;  // length of each slit (for straight/lattice)
    double cutGap     = 1.0;  // gap between cuts (uncut material = "beam")
    double kerf       = 0.2;  // cut width (for simulation display only)

    // Pattern-specific
    double waveAmplitude = 1.5; // amplitude for wavy pattern (mm)
    double waveFrequency = 2.0; // frequency for wavy pattern (cycles per cell)

    // Position offset
    double originX = 0.0;
    double originY = 0.0;
};

// ── Public API ──────────────────────────────────────────────────────────

/// Generate a living hinge pattern as a QPainterPath (in mm coordinates).
QPainterPath generateLivingHinge(const LivingHingeParams &params);

/// Generate as a list of line segments (for direct export to G-code).
struct HingeLine { QPointF a, b; };
QVector<HingeLine> generateLivingHingeLines(const LivingHingeParams &params);

} // namespace laserapp
