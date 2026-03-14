// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPainterPath>
#include <QVector>
#include <QPointF>

namespace geargen {

// ============================================================
// Bearing Geometry
// ============================================================
enum class BearingType {
    Plain,      // Simple bushing (two concentric circles)
    Ball,       // Ball bearing (inner/outer race + ball positions)
    Needle,     // Needle bearing (thin inner, tight outer)
    Thrust,     // Thrust bearing (flat washer-like)
};

struct BearingParams {
    BearingType type = BearingType::Plain;
    double boreDiameter = 8.0;      // mm — inner bore (shaft hole)
    double outerDiameter = 22.0;    // mm — outer race diameter
    double width = 7.0;             // mm — bearing width (for 2D: annotation)
    int    numBalls = 8;            // ball count (for Ball type)
    double ballDiameter = 0.0;      // 0 = auto
    bool   addRetainerSlots = true; // add mounting/retainer features
    bool   addCenterMark = true;
};

struct BearingResult {
    QPainterPath cutPath;       // outer boundary + inner bore (cut these)
    QPainterPath engravePath;   // ball positions, labels (engrave these)
    double outerRadius = 0.0;
    double boreRadius = 0.0;
};

BearingResult generateBearing(const BearingParams &params);

// ============================================================
// Shaft Cross-Section
// ============================================================
enum class ShaftFeature {
    None,
    Keyway,
    DFlat,
    Hex,
    Spline,
};

struct ShaftParams {
    double diameter = 8.0;          // mm
    double length = 50.0;           // mm — for side-view
    ShaftFeature feature = ShaftFeature::None;
    double keywayWidth = 3.0;       // mm
    double keywayDepth = 1.5;       // mm
    double dFlatDepth = 0.0;        // 0 = auto
    int    splineCount = 6;
    bool   addShoulders = false;
    double shoulderDiameter = 12.0;
    double shoulderLength = 5.0;
    bool   topView = true;          // true = cross-section, false = side view
};

struct ShaftResult {
    QPainterPath cutPath;
    QPainterPath engravePath;
};

ShaftResult generateShaft(const ShaftParams &params);

// ============================================================
// Mounting Plate
// ============================================================
enum class MountingShape {
    Square,
    Round,
    LBracket,
    TBracket,
};

struct MountingParams {
    MountingShape shape = MountingShape::Square;
    double width = 40.0;            // mm
    double height = 40.0;           // mm
    double thickness = 3.0;         // mm (annotation)
    double centerBore = 22.0;       // mm — center hole for bearing
    double boltHoleDiameter = 4.0;  // mm
    int    boltHoleCount = 4;
    double boltCircleDiameter = 30.0; // mm — PCD for bolt holes
    double cornerRadius = 3.0;      // mm
    bool   addSlottedHoles = false;
    double slotLength = 6.0;        // mm
    bool   addCenterMark = true;
};

struct MountingResult {
    QPainterPath cutPath;
    QPainterPath engravePath;
};

MountingResult generateMountingPlate(const MountingParams &params);

} // namespace geargen
