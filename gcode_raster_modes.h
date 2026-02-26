#pragma once
#include <QtCore/QVector>
#include <QtGui/QImage>
#include "gcode_export.h"

namespace laserapp {

// Compute the per-pixel laser power grid for a raster mode.
// Handles all modes except HeightMapRelief (which requires multi-pass emission
// and is handled inline in gcode_raster_export.cpp).
// The power grid is pre-allocated before calling this function.
void computeRasterModePowerGrid(
    QVector<QVector<int>> &power,
    const QImage &img,
    RasterMode mode,
    const GcodeSettings &gs,
    int maxPowerS,
    bool bidirectional);

} // namespace laserapp
