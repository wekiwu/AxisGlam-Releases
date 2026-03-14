// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// fill_algorithms.h — Advanced fill/hatch algorithms for laser engraving.
//
// Extends the existing scanline fill with:
//   - Eulerian fill (Euler-circuit based minimal-lift)
//   - Spiral/Contour fill (offset inward until fully covered)
//   - Cross-hatch fill (two perpendicular scanline passes)
//
// These operate on QPainterPath shapes and produce toolpath polylines.

#pragma once

#include <QPointF>
#include <QPolygonF>
#include <QPainterPath>
#include <QVector>

namespace laserapp {

// ── Fill strategy enum ──────────────────────────────────────────────────

enum class FillStrategy {
    Scanline  = 0, // existing horizontal scanline (default)
    CrossHatch,    // two scanline passes at different angles
    Eulerian,      // Euler-circuit based minimal-lift hatching
    Spiral,        // offset/contour inward to center
};

// ── Fill parameters ─────────────────────────────────────────────────────

struct FillParams {
    double spacingMm     = 0.1;   // distance between fill lines
    double angleDeg      = 0.0;   // scan angle in degrees
    bool   bidirectional = true;  // alternate scan direction per row
    double crossAngle2   = 90.0;  // second angle for cross-hatch mode
    int    spiralPasses   = 0;    // 0 = auto (fill completely)
};

// ── Toolpath segment ────────────────────────────────────────────────────

struct FillSegment {
    QPointF start;
    QPointF end;
    bool    isTravel;  // true = rapid/non-cutting move
};

using FillToolpath = QVector<FillSegment>;

// ── Public API ──────────────────────────────────────────────────────────

/// Generate fill toolpath for a shape using the specified strategy.
FillToolpath generateFill(const QPainterPath &shape,
                          FillStrategy strategy,
                          const FillParams &params = {});

/// Scanline fill — standard even-odd scanline pairing.
FillToolpath fillScanline(const QPainterPath &shape, const FillParams &params);

/// Cross-hatch — two scanline passes at different angles.
FillToolpath fillCrossHatch(const QPainterPath &shape, const FillParams &params);

/// Eulerian fill — graph-based minimal-lift connect of scanline segments.
FillToolpath fillEulerian(const QPainterPath &shape, const FillParams &params);

/// Spiral / contour fill — offset inward progressively.
FillToolpath fillSpiral(const QPainterPath &shape, const FillParams &params);

} // namespace laserapp
