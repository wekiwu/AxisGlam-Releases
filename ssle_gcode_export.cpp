// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ssle_gcode_export.h"

#include <QTextStream>
#include <QtMath>

namespace laserapp {

// ─── Format helpers ─────────────────────────────────────────────────────────

static QByteArray fmtNum(double v, int decimals = 4)
{
    return QByteArray::number(v, 'f', decimals);
}

// ─── Galvo mark data export ─────────────────────────────────────────────────

static SsleExportResult exportGalvoMarkData(const SslePathResult &path,
                                            const SsleExportSettings &s)
{
    SsleExportResult result;
    QByteArray out;
    out.reserve(path.points.size() * 40); // rough estimate

    // Header comment
    out.append("; SSLE Subsurface Laser Engraving\n");
    out.append("; Points: " + QByteArray::number(path.points.size()) + "\n");
    out.append("; Slices: " + QByteArray::number(path.totalSlices) + "\n");
    out.append("; Est. time: " + fmtNum(path.estimatedTimeS, 1) + "s\n");
    out.append(";\n");

    // Set initial parameters
    out.append("S " + fmtNum(s.markSpeedMmS, 1) + "\n");
    out.append("P " + fmtNum(s.powerPercent, 1) + "\n");
    out.append("F " + fmtNum(s.frequencyKHz, 1) + "\n");

    int currentSlice = -1;
    double lastZ = -1e18;
    const double halfField = s.fieldSizeMm / 2.0;

    for (const auto &pt : path.points) {
        // Slice change comment
        if (pt.sliceIndex != currentSlice) {
            currentSlice = pt.sliceIndex;
            out.append("; --- Slice " + QByteArray::number(currentSlice) + " ---\n");
        }

        // Convert to galvo coordinates (centered on field)
        const double gx = pt.position.x() - halfField;
        const double gy = pt.position.y() - halfField;

        // Z focus: compute depth-dependent focus offset
        double zFocus = pt.position.z() * s.zScaleFactor + s.zFocusMm;
        if (s.invertZ) zFocus = -zFocus;

        // Set Z focus if depth changed significantly
        if (qAbs(pt.position.z() - lastZ) > 0.005) {
            out.append("Z " + fmtNum(zFocus, 3) + "\n");
            lastZ = pt.position.z();
            result.totalCommands++;
        }

        // Jump to point position
        out.append("J " + fmtNum(gx, 4) + " " + fmtNum(gy, 4) + "\n");
        result.totalCommands++;

        // Fire laser at point (using ListLaserOnPoint via 'L' command)
        const int dwellTicks = qMax(1, static_cast<int>(pt.dwellUs / 10.0));
        out.append("L " + QByteArray::number(dwellTicks) + "\n");
        result.totalCommands++;
        result.pointsExported++;

        // Cool-down pause if needed
        if (pt.pauseAfterMs > 0) {
            const int pauseUs = static_cast<int>(pt.pauseAfterMs * 1000);
            out.append("D " + QByteArray::number(pauseUs) + "\n");
            result.totalCommands++;
        }
    }

    result.markData = out;
    result.estimatedTimeS = path.estimatedTimeS;
    return result;
}

// ─── GRBL G-code export ─────────────────────────────────────────────────────

static SsleExportResult exportGrblGcode(const SslePathResult &path,
                                        const SsleExportSettings &s)
{
    SsleExportResult result;
    QByteArray out;
    out.reserve(path.points.size() * 60);

    // Header
    out.append("; SSLE Subsurface Laser Engraving — G-code\n");
    out.append("; Points: " + QByteArray::number(path.points.size()) + "\n");
    out.append("; Slices: " + QByteArray::number(path.totalSlices) + "\n");
    out.append("; Est. time: " + fmtNum(path.estimatedTimeS, 1) + "s\n");
    out.append(";\n");
    out.append("G90 ; Absolute positioning\n");
    out.append("G21 ; Millimeters\n");
    out.append("M5  ; Laser off\n");
    out.append("G0 F" + fmtNum(s.jumpSpeedMmS * 60, 0) + " ; Jump speed\n");
    out.append("\n");

    int currentSlice = -1;
    double lastZ = -1e18;
    const int laserPower = qRound(s.powerPercent / 100.0 * 1000); // S-value 0-1000

    for (const auto &pt : path.points) {
        // Slice change comment
        if (pt.sliceIndex != currentSlice) {
            currentSlice = pt.sliceIndex;
            out.append("; --- Slice " + QByteArray::number(currentSlice) + " ---\n");
        }

        // Z focus move
        double zFocus = pt.position.z() * s.zScaleFactor + s.zFocusMm;
        if (s.invertZ) zFocus = -zFocus;

        if (qAbs(pt.position.z() - lastZ) > 0.005) {
            out.append("G0 Z" + fmtNum(zFocus, 3) + "\n");
            lastZ = pt.position.z();
            result.totalCommands++;
        }

        // Rapid move to point XY
        out.append("G0 X" + fmtNum(pt.position.x(), 4) +
                   " Y" + fmtNum(pt.position.y(), 4) + "\n");
        result.totalCommands++;

        // Fire: laser on for dwell duration, then off
        out.append("M3 S" + QByteArray::number(laserPower) + "\n");
        const double dwellSeconds = pt.dwellUs / 1e6;
        out.append("G4 P" + fmtNum(dwellSeconds, 6) + "\n");
        out.append("M5\n");
        result.totalCommands += 3;
        result.pointsExported++;

        // Cool-down pause
        if (pt.pauseAfterMs > 0) {
            out.append("G4 P" + fmtNum(pt.pauseAfterMs / 1000.0, 4) + "\n");
            result.totalCommands++;
        }
    }

    // Footer
    out.append("\nM5 ; Laser off\n");
    out.append("G0 X0 Y0 Z0 ; Return home\n");
    out.append("M2 ; End program\n");

    result.markData = out;
    result.estimatedTimeS = path.estimatedTimeS;
    return result;
}

// ─── Public API ─────────────────────────────────────────────────────────────

SsleExportResult exportSslePath(const SslePathResult &path,
                                const SsleExportSettings &settings)
{
    if (!path.ok()) {
        SsleExportResult r;
        r.error = QStringLiteral("Cannot export invalid path: ") + path.error;
        return r;
    }

    switch (settings.format) {
    case SsleExportSettings::Format::GalvoMarkData:
        return exportGalvoMarkData(path, settings);
    case SsleExportSettings::Format::GrblGcode:
        return exportGrblGcode(path, settings);
    }

    SsleExportResult r;
    r.error = QStringLiteral("Unknown export format.");
    return r;
}

} // namespace laserapp
