// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// material_test_generator.cpp — Standalone material test grid generator.

#define _USE_MATH_DEFINES
#include <cmath>

#include "material_test_generator.h"

#include <QStringList>

namespace laserapp {

// ── Helpers ─────────────────────────────────────────────────────────────

static double lerp(double a, double b, double t) { return a + (b - a) * t; }

static void appendGcodeCell(QStringList &lines,
                             const TestGridCell &cell,
                             const MaterialTestConfig &config,
                             double rapid)
{
    double cx = cell.bounds.center().x();
    double cy = cell.bounds.center().y();
    double hw = cell.bounds.width() * 0.4;  // slight margin
    double hh = cell.bounds.height() * 0.4;

    // Comment
    lines.push_back(QStringLiteral("; Cell [%1,%2] Power=%3% S=%4 Speed=%5mm/min")
                        .arg(cell.row).arg(cell.col)
                        .arg(cell.powerPct, 0, 'f', 1)
                        .arg(cell.powerS)
                        .arg(cell.speedMmMin, 0, 'f', 0));

    switch (config.shape) {
    case TestGridShape::Square:
        lines.push_back(QStringLiteral("G0 X%1 Y%2 F%3")
                            .arg(cx - hw, 0, 'f', 3).arg(cy - hh, 0, 'f', 3).arg(rapid));
        lines.push_back(QStringLiteral("%1 S%2").arg(config.useM4 ? "M4" : "M3").arg(cell.powerS));
        lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                            .arg(cx + hw, 0, 'f', 3).arg(cy - hh, 0, 'f', 3).arg(cell.speedMmMin));
        lines.push_back(QStringLiteral("G1 X%1 Y%2").arg(cx + hw, 0, 'f', 3).arg(cy + hh, 0, 'f', 3));
        lines.push_back(QStringLiteral("G1 X%1 Y%2").arg(cx - hw, 0, 'f', 3).arg(cy + hh, 0, 'f', 3));
        lines.push_back(QStringLiteral("G1 X%1 Y%2").arg(cx - hw, 0, 'f', 3).arg(cy - hh, 0, 'f', 3));
        lines.push_back("M5 S0");
        break;

    case TestGridShape::Circle: {
        int segs = 36;
        double r = std::min(hw, hh);
        lines.push_back(QStringLiteral("G0 X%1 Y%2 F%3")
                            .arg(cx + r, 0, 'f', 3).arg(cy, 0, 'f', 3).arg(rapid));
        lines.push_back(QStringLiteral("%1 S%2").arg(config.useM4 ? "M4" : "M3").arg(cell.powerS));
        for (int i = 1; i <= segs; ++i) {
            double a = (2.0 * M_PI * i) / segs;
            lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                                .arg(cx + r * std::cos(a), 0, 'f', 3)
                                .arg(cy + r * std::sin(a), 0, 'f', 3)
                                .arg(cell.speedMmMin));
        }
        lines.push_back("M5 S0");
        break;
    }

    case TestGridShape::Line:
        lines.push_back(QStringLiteral("G0 X%1 Y%2 F%3")
                            .arg(cx - hw, 0, 'f', 3).arg(cy, 0, 'f', 3).arg(rapid));
        lines.push_back(QStringLiteral("%1 S%2").arg(config.useM4 ? "M4" : "M3").arg(cell.powerS));
        lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                            .arg(cx + hw, 0, 'f', 3).arg(cy, 0, 'f', 3).arg(cell.speedMmMin));
        lines.push_back("M5 S0");
        break;

    case TestGridShape::DiagonalLine:
        lines.push_back(QStringLiteral("G0 X%1 Y%2 F%3")
                            .arg(cx - hw, 0, 'f', 3).arg(cy - hh, 0, 'f', 3).arg(rapid));
        lines.push_back(QStringLiteral("%1 S%2").arg(config.useM4 ? "M4" : "M3").arg(cell.powerS));
        lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                            .arg(cx + hw, 0, 'f', 3).arg(cy + hh, 0, 'f', 3).arg(cell.speedMmMin));
        lines.push_back("M5 S0");
        break;

    case TestGridShape::Text:
        // Text shapes need font rendering — emit as filled square fallback
        lines.push_back(QStringLiteral("G0 X%1 Y%2 F%3")
                            .arg(cx - hw, 0, 'f', 3).arg(cy - hh, 0, 'f', 3).arg(rapid));
        lines.push_back(QStringLiteral("%1 S%2").arg(config.useM4 ? "M4" : "M3").arg(cell.powerS));
        // Fill with horizontal scanlines
        for (double y = cy - hh; y <= cy + hh; y += 0.1) {
            lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                                .arg(cx + hw, 0, 'f', 3).arg(y, 0, 'f', 3).arg(cell.speedMmMin));
            y += 0.1;
            if (y > cy + hh) break;
            lines.push_back(QStringLiteral("G0 X%1 Y%2").arg(cx + hw, 0, 'f', 3).arg(y, 0, 'f', 3));
            lines.push_back(QStringLiteral("G1 X%1 Y%2 F%3")
                                .arg(cx - hw, 0, 'f', 3).arg(y, 0, 'f', 3).arg(cell.speedMmMin));
        }
        lines.push_back("M5 S0");
        break;
    }
}

// ── Public API ──────────────────────────────────────────────────────────

MaterialTestResult generateMaterialTest(const MaterialTestConfig &config)
{
    MaterialTestResult result;

    double totalW = config.powerSteps * (config.cellWidthMm + config.cellGapMm) - config.cellGapMm;
    double totalH = config.speedSteps * (config.cellHeightMm + config.cellGapMm) - config.cellGapMm;

    // Add margin for labels
    double labelMargin = config.showLabels ? (config.labelFontSize * 3.0) : 0.0;

    result.totalBounds = QRectF(config.originX - labelMargin,
                                 config.originY - labelMargin,
                                 totalW + labelMargin,
                                 totalH + labelMargin);

    // Generate cells
    result.cells.reserve(config.powerSteps * config.speedSteps);
    for (int r = 0; r < config.speedSteps; ++r) {
        for (int c = 0; c < config.powerSteps; ++c) {
            TestGridCell cell;
            cell.row = r;
            cell.col = c;

            double tPower = (config.powerSteps > 1) ?
                static_cast<double>(c) / (config.powerSteps - 1) : 0.5;
            double tSpeed = (config.speedSteps > 1) ?
                static_cast<double>(r) / (config.speedSteps - 1) : 0.5;

            cell.powerPct = lerp(config.powerMinPct, config.powerMaxPct, tPower);
            cell.powerS = static_cast<int>(std::round(cell.powerPct / 100.0 * config.powerMaxS));
            cell.speedMmMin = lerp(config.speedMinMmMin, config.speedMaxMmMin, tSpeed);

            double x = config.originX + c * (config.cellWidthMm + config.cellGapMm);
            double y = config.originY + r * (config.cellHeightMm + config.cellGapMm);
            cell.bounds = QRectF(x, y, config.cellWidthMm, config.cellHeightMm);

            result.cells.push_back(cell);
        }
    }

    // Generate G-code
    QStringList lines;
    double rapid = 3000.0;

    lines.push_back("; Material Test Grid");
    lines.push_back(QStringLiteral("; Power: %1%% - %2%% (%3 steps)")
                        .arg(config.powerMinPct, 0, 'f', 1)
                        .arg(config.powerMaxPct, 0, 'f', 1)
                        .arg(config.powerSteps));
    lines.push_back(QStringLiteral("; Speed: %1 - %2 mm/min (%3 steps)")
                        .arg(config.speedMinMmMin, 0, 'f', 0)
                        .arg(config.speedMaxMmMin, 0, 'f', 0)
                        .arg(config.speedSteps));
    lines.push_back(QStringLiteral("; Total cells: %1").arg(result.cells.size()));
    lines.push_back("");
    lines.push_back("G90 ; absolute positioning");
    lines.push_back("G21 ; mm units");
    lines.push_back("M5 S0 ; laser off");
    lines.push_back("");

    double totalCutTime = 0.0;
    for (const auto &cell : result.cells) {
        double perimeter = 2.0 * (config.cellWidthMm + config.cellHeightMm) * 0.8;
        totalCutTime += (perimeter / cell.speedMmMin) * 60.0;

        for (int pass = 0; pass < config.passCount; ++pass) {
            if (config.passCount > 1)
                lines.push_back(QStringLiteral("; Pass %1/%2").arg(pass + 1).arg(config.passCount));
            appendGcodeCell(lines, cell, config, rapid);
        }
        lines.push_back("");
    }

    lines.push_back("G0 X0 Y0 ; return home");
    lines.push_back("M5 ; laser off");
    lines.push_back("M2 ; end program");

    result.gcode = lines.join('\n');
    result.estimatedTimeMin = totalCutTime / 60.0;

    result.summary = QStringLiteral("Material Test Grid: %1 x %2 cells (%3 total)\n"
                                     "Power: %4%% - %5%%\n"
                                     "Speed: %6 - %7 mm/min\n"
                                     "Est. time: %8 min")
                         .arg(config.powerSteps).arg(config.speedSteps)
                         .arg(result.cells.size())
                         .arg(config.powerMinPct, 0, 'f', 1)
                         .arg(config.powerMaxPct, 0, 'f', 1)
                         .arg(config.speedMinMmMin, 0, 'f', 0)
                         .arg(config.speedMaxMmMin, 0, 'f', 0)
                         .arg(result.estimatedTimeMin, 0, 'f', 1);

    return result;
}

QString generateMaterialTestGcode(const MaterialTestConfig &config)
{
    return generateMaterialTest(config).gcode;
}

QPainterPath generateMaterialTestPath(const MaterialTestConfig &config)
{
    QPainterPath path;

    for (int r = 0; r < config.speedSteps; ++r) {
        for (int c = 0; c < config.powerSteps; ++c) {
            double x = config.originX + c * (config.cellWidthMm + config.cellGapMm);
            double y = config.originY + r * (config.cellHeightMm + config.cellGapMm);
            QRectF cell(x, y, config.cellWidthMm, config.cellHeightMm);

            switch (config.shape) {
            case TestGridShape::Square:
                path.addRect(cell);
                break;
            case TestGridShape::Circle:
                path.addEllipse(cell);
                break;
            case TestGridShape::Line:
                path.moveTo(cell.left(), cell.center().y());
                path.lineTo(cell.right(), cell.center().y());
                break;
            case TestGridShape::DiagonalLine:
                path.moveTo(cell.topLeft());
                path.lineTo(cell.bottomRight());
                break;
            case TestGridShape::Text:
                path.addRect(cell); // fallback
                break;
            }
        }
    }

    return path;
}

} // namespace laserapp
