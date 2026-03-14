// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "ssle_path_planner.h"
#include <QString>
#include <QByteArray>

namespace laserapp {

// ─── SSLE mark data export for galvo controllers ───────────────────────────

/**
 * @brief Settings for SSLE G-code / mark data export.
 */
struct SsleExportSettings {
    // Laser parameters
    double powerPercent       = 30.0;   ///< Laser power (0-100%)
    double frequencyKHz       = 40.0;   ///< Q-switch frequency (kHz)
    double markSpeedMmS       = 500.0;  ///< Galvo mark speed (mm/s)
    double jumpSpeedMmS       = 5000.0; ///< Galvo jump speed (mm/s)
    double pulseDurationUs    = 10.0;   ///< Pulse duration for point mode (µs)

    // Focus (Z) control
    double zFocusMm           = 0.0;    ///< Z focus offset for glass surface (mm)
    double zScaleFactor       = 1.0;    ///< Z DAC scale (varies by hardware)
    bool   invertZ            = false;  ///< Invert Z direction

    // Timing
    int    jumpDelayUs        = 100;    ///< Delay after jump (µs)
    int    laserOnDelayUs     = 100;    ///< Laser-on delay (µs)
    int    laserOffDelayUs    = 100;    ///< Laser-off delay (µs)

    // Field
    double fieldSizeMm        = 110.0;  ///< Galvo field size (mm)

    // Output format
    enum class Format {
        GalvoMarkData,      ///< JCZ/EZCAD galvo mark data (text protocol)
        GrblGcode,          ///< Standard G-code for GRBL with Z axis
    };
    Format format             = Format::GalvoMarkData;
};

/**
 * @brief Result of SSLE export.
 */
struct SsleExportResult {
    QByteArray markData;        ///< Mark data / G-code output
    int   totalCommands  = 0;   ///< Number of commands generated
    int   pointsExported = 0;   ///< Number of points in output
    double estimatedTimeS = 0;  ///< Estimated time (seconds)
    QString warning;
    QString error;

    bool ok() const { return error.isEmpty() && !markData.isEmpty(); }
};

/**
 * @brief Export a planned SSLE path to galvo mark data or G-code.
 *
 * For galvo mark data, generates the text command protocol understood
 * by GalvoController::sendMarkData():
 *   J x y   — Jump to position
 *   L dur   — Laser-on-point for duration (µs ticks)
 *   Z depth — Set Z focus depth (mm)
 *   D µs    — Delay
 *   P pwr   — Set power
 *   F freq  — Set frequency
 *   S speed — Set speed
 *
 * For GRBL G-code, generates standard G0/G1/G4 with Z-axis moves.
 *
 * @param path      Planned path from planSslePath()
 * @param settings  Export parameters
 * @return Export result with mark data or G-code
 */
SsleExportResult exportSslePath(const SslePathResult &path,
                                const SsleExportSettings &settings);

} // namespace laserapp
