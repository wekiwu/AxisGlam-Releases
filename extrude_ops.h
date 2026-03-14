// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include <QPainterPath>
#include <QVector>
#include <QVector3D>

namespace laserapp {

struct TriangleMesh;
struct SvgShape;

// ============================================================================
// SVG-to-3D Extrusion
// ============================================================================

/// Parameters for extruding a 2D profile into a 3D solid.
struct ExtrudeParams {
    float height = 10.0f;       ///< Extrusion height (mm)
    float twistDegrees = 0.0f;  ///< Twist during extrusion (degrees)
    float scaleTop = 1.0f;      ///< Scale factor at top (1.0 = uniform)
    int divisions = 0;          ///< Number of intermediate slices (0 = auto)
    bool flipNormals = false;   ///< Flip winding for inverted solids
    bool centerZ = false;       ///< Center the extrusion around Z=0
};

/// Extrude a QPainterPath into a 3D solid mesh.
/// The path is interpreted as a 2D cross-section in the XY plane.
TriangleMesh extrudePath(const QPainterPath &path, const ExtrudeParams &params);

/// Extrude an SvgShape into a 3D solid mesh.
/// Applies the shape's transform before extrusion.
TriangleMesh extrudeShape(const SvgShape &shape, const ExtrudeParams &params);

/// Revolve a QPainterPath around the Y axis to create a solid of revolution.
TriangleMesh revolvePath(const QPainterPath &path, float degrees = 360.0f,
                         int segments = 32);

// ============================================================================
// CNC Mill G-code Export
// ============================================================================

/// Parameters for CNC milling G-code generation.
struct MillParams {
    // Tool
    float toolDiameter = 3.175f; ///< End mill diameter (mm, default 1/8")
    float stepDown = 1.0f;       ///< Depth per pass (mm)
    float stepOver = 0.4f;       ///< Step-over as fraction of tool diameter
    float safeZ = 5.0f;          ///< Safe retract height (mm)
    float feedXY = 600.0f;       ///< XY feed rate (mm/min)
    float feedZ = 100.0f;        ///< Z plunge feed rate (mm/min)
    float spindleRpm = 12000.0f; ///< Spindle RPM

    // Strategy
    enum class Strategy { Pocket, Contour, Facing, Drill };
    Strategy strategy = Strategy::Pocket;

    // Stock
    float stockTop = 0.0f;      ///< Top of stock Z (mm)
    float targetDepth = -5.0f;   ///< Target depth Z (mm)
    bool climbMill = true;       ///< Climb vs conventional milling
};

/// Generate CNC mill G-code from a 2D contour path and milling parameters.
/// Returns the G-code as a string.
QString generateMillGcode(const QPainterPath &contour, const MillParams &params);

/// Generate CNC mill G-code from a 3D mesh (2.5D pocket from top-down slices).
QString generateMillGcodeFromMesh(const TriangleMesh &mesh, const MillParams &params);

} // namespace laserapp

