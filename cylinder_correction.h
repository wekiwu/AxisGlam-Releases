// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// cylinder_correction.h — Geometric cylinder / rotary warp correction.
//
// The existing rotary support in gcode_export.cpp does linear Y-axis scaling
// (object_diameter / roller_diameter).  This module adds the GEOMETRIC
// correction needed when engraving images on cylindrical surfaces:
//
//   x' = r * sin((x - center) / r)
//
// Without this correction, features near the edges of the cylinder appear
// stretched because the laser beam strikes the curved surface at an oblique
// angle.  The CylinderCorrection pre-warps coordinates so the result
// appears undistorted on the physical cylinder.
//
// Inspired by MeerK40t's CylinderModifier.

#pragma once

#include <QPointF>
#include <QVector>
#include <QImage>

namespace laserapp {

// ── Configuration ───────────────────────────────────────────────────────

struct CylinderConfig {
    bool   enabled        = false;
    double objectDiameter = 50.0;  // mm — diameter of the cylinder
    bool   xAxis          = true;  // true = horizontal cylinder (correct X), false = correct Y
    double centerOffset   = 0.0;   // mm — offset of cylinder center from origin
    bool   mirror         = false; // mirror the correction
};

// ── Point correction ────────────────────────────────────────────────────

/// Apply cylinder warp correction to a single point.
/// For a horizontal cylinder (xAxis=true), the X coordinate is warped:
///   x' = r * sin((x - center) / r)
QPointF cylinderCorrectPoint(const QPointF &pt, const CylinderConfig &cfg);

/// Apply cylinder correction to a polyline (vector of points).
QVector<QPointF> cylinderCorrectPolyline(const QVector<QPointF> &pts,
                                          const CylinderConfig &cfg);

// ── Image pre-warp ──────────────────────────────────────────────────────

/// Pre-warp a raster image so that when projected onto a cylinder it appears
/// undistorted.  The output image has the same height but may be wider.
/// This is the inverse operation: we sample from the source at positions
/// that will map to correct positions on the cylinder.
QImage cylinderWarpImage(const QImage &src, const CylinderConfig &cfg,
                          double dpi = 254.0);

} // namespace laserapp
