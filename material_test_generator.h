// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// material_test_generator.h — Standalone material test grid generator.
//
// Generates a complete power/speed test grid with labeled axes,
// ready to export as G-code or add to the SVG canvas.
//
// This complements the existing Array tool's test grid mode by providing:
//   - Standalone dialog/generation (no selection required)
//   - Configurable shapes (square, circle, line, text)
//   - Auto-labeled power/speed axes
//   - Direct G-code export without going through the canvas
//   - Summary report after completion

#pragma once

#include <QString>
#include <QVector>
#include <QRectF>
#include <QPainterPath>

namespace laserapp {

// ── Configuration ───────────────────────────────────────────────────────

enum class TestGridShape {
    Square,
    Circle,
    Line,
    DiagonalLine,
    Text,  // uses a configurable test string
};

struct MaterialTestConfig {
    // Grid dimensions
    int    powerSteps   = 10;    // number of power levels (columns)
    int    speedSteps   = 10;    // number of speed levels (rows)

    // Power range
    double powerMinPct  = 10.0;  // min power percent
    double powerMaxPct  = 100.0; // max power percent
    int    powerMaxS    = 1000;  // S value for 100% power

    // Speed range
    double speedMinMmMin = 100.0;
    double speedMaxMmMin = 3000.0;

    // Cell dimensions
    double cellWidthMm   = 10.0;
    double cellHeightMm  = 10.0;
    double cellGapMm     = 2.0;  // gap between cells

    // Shape per cell
    TestGridShape shape  = TestGridShape::Square;
    QString testText     = "T";  // text to use for Text shape

    // Labels
    bool   showLabels    = true;
    double labelFontSize = 3.0;  // mm

    // Engraving parameters
    int    passCount     = 1;
    bool   useM4         = false;// dynamic power mode
    bool   bidirectional = true;

    // Origin
    double originX = 0.0;
    double originY = 0.0;
};

// ── Result ──────────────────────────────────────────────────────────────

struct TestGridCell {
    int    row;            // 0-based
    int    col;            // 0-based
    double powerPct;       // power percent for this cell
    int    powerS;         // S value for this cell
    double speedMmMin;     // feed rate for this cell
    QRectF bounds;         // cell bounding box in mm
};

struct MaterialTestResult {
    QVector<TestGridCell> cells;
    QString gcode;         // complete G-code for the test
    QRectF  totalBounds;   // total grid bounding box
    double  estimatedTimeMin; // estimated job time in minutes
    QString summary;       // human-readable summary
};

// ── Public API ──────────────────────────────────────────────────────────

/// Generate a complete material test grid.
MaterialTestResult generateMaterialTest(const MaterialTestConfig &config);

/// Generate just the G-code for the test grid.
QString generateMaterialTestGcode(const MaterialTestConfig &config);

/// Generate a QPainterPath representing the grid (for canvas display).
QPainterPath generateMaterialTestPath(const MaterialTestConfig &config);

} // namespace laserapp
