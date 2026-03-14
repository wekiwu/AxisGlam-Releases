// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>
#include "gcode_export.h"

namespace laserapp {

// Post-process raster image G-code to optimize move ordering using path optimization.
// Extracts (X, Y) move points from the raster G-code, applies the path optimizer algorithm
// to reorder them for minimum travel, and regenerates the G-code with optimized move sequence.
// Only optimizes when pathOptimizeMode is not Off and the G-code contains raster commands.
QString optimizeRasterGcode(const QString &gcodeIn, PathOptimizeMode mode);

} // namespace laserapp
