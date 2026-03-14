// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "ssle_point_cloud.h"
#include <QVector>
#include <QVector3D>
#include <QString>

namespace laserapp {

// ─── Thermal-aware path planning for subsurface laser engraving ─────────────

/**
 * @brief Path planning strategy for SSLE.
 */
enum class SslePathStrategy {
    BottomUp,       ///< Simple bottom-to-top Z ordering (baseline)
    HilbertBottomUp,///< Hilbert curve within each Z slice, bottom to top
    RandomizedLocal,///< Randomized order with minimum neighbor distance
    ThermalBudget,  ///< Full thermal model with adaptive pauses
};

/**
 * @brief Settings for thermal-aware path planning.
 */
struct SslePathSettings {
    SslePathStrategy strategy     = SslePathStrategy::HilbertBottomUp;

    // Z-slice parameters
    double zSliceThicknessMm      = 0.10;   ///< Group points into Z slices of this height
    bool   bottomToTop            = true;    ///< Process deepest points first (mandatory for SSLE)

    // Spatial separation within each slice
    int    hilbertOrder           = 6;       ///< Hilbert curve resolution (2^N grid)
    double minNeighborDistMm      = 0.5;     ///< Min distance between consecutive points (Randomized)

    // Thermal budget parameters
    double maxHeatPerRegionJ      = 0.05;    ///< Max accumulated energy per cubic mm
    double thermalDiffusivityMm2s = 0.5;     ///< Glass thermal diffusivity (~0.34 for soda-lime)
    double cooldownPauseMs        = 50.0;     ///< Pause inserted when thermal limit reached
    double regionSizeMm           = 2.0;     ///< Size of thermal tracking regions

    // Per-point laser parameters
    double pulseEnergyMJ          = 0.01;    ///< Energy per pulse (millijoules)
    double pulseDurationUs        = 10.0;    ///< Pulse width (microseconds)
    double pointDwellUs           = 50.0;    ///< Dwell time per point (microseconds)
};

/**
 * @brief A planned SSLE point with optional pause annotation.
 */
struct SslePathPoint {
    QVector3D position;                     ///< 3D point in glass coordinates (mm)
    double    dwellUs     = 50.0;           ///< Dwell time at this point (µs)
    double    pauseAfterMs = 0.0;           ///< Cool-down pause after this point (ms)
    int       sliceIndex   = 0;             ///< Which Z-slice this point belongs to
};

/**
 * @brief Result of path planning — ordered sequence of points with annotations.
 */
struct SslePathResult {
    QVector<SslePathPoint> points;          ///< Ordered sequence of points to engrave
    int    totalSlices       = 0;           ///< Number of Z-slices used
    int    pausesInserted    = 0;           ///< Number of thermal cool-down pauses added
    double estimatedTimeS    = 0;           ///< Estimated total engraving time (seconds)
    double totalTravelMm     = 0;           ///< Total galvo travel distance
    QString warning;
    QString error;

    bool ok() const { return error.isEmpty() && !points.isEmpty(); }
};

/**
 * @brief Plan the engraving path for a point cloud.
 *
 * Plans the optimal order to engrave points to minimize thermal stress:
 * 1. Sort points into Z-slices (bottom-to-top)
 * 2. Within each slice, order points using the selected strategy
 * 3. Insert cool-down pauses based on thermal budget tracking
 *
 * @param cloud  The point cloud to engrave
 * @param settings  Path planning parameters
 * @return Ordered path with timing annotations
 */
SslePathResult planSslePath(const SslePointCloud &cloud,
                            const SslePathSettings &settings);

/**
 * @brief Estimate engraving time without full planning.
 * @return Estimated seconds.
 */
double estimateSsleTime(int pointCount, const SslePathSettings &settings);

} // namespace laserapp
