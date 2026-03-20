// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "ai/ai_laser_features.h"
#include <QPainterPath>
#include <QVector>

namespace laserapp::ai {

/// Bottom-Left Fill (BLF) nesting with rotation search.
/// Accepts a set of part outlines as QPainterPaths and packs them onto
/// a sheet of the given size, minimizing waste.
NestResult nestParts(const QVector<QPainterPath> &parts,
                     const NestParams &params);

} // namespace laserapp::ai
