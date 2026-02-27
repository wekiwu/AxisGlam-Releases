#pragma once

#if !defined(__ANDROID__)

#include "scene_3d_document.h"

namespace laserapp {
namespace stress_overlay_simulator {

float computeNormalizedStress(const SceneObject3d &obj, float timeSec);

} // namespace stress_overlay_simulator
} // namespace laserapp

#endif // !defined(__ANDROID__)
