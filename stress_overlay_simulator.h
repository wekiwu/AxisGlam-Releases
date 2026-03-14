// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "scene_3d_document.h"

namespace laserapp {
namespace stress_overlay_simulator {

float computeNormalizedStress(const SceneObject3d &obj, float timeSec);

} // namespace stress_overlay_simulator
} // namespace laserapp
