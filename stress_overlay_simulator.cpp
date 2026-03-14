// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "stress_overlay_simulator.h"

#include <QVector3D>
#include <QtMath>
#include <cmath>
#include <limits>

// #if !defined(__ANDROID__)

namespace laserapp {
namespace stress_overlay_simulator {

static float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

float computeNormalizedStress(const SceneObject3d &obj, float timeSec) {
    if (!obj.originalMesh.isValid() || obj.originalMesh.vertices.isEmpty()) {
        return 0.0f;
    }

    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    float maxRad = 1e-6f;

    for (const QVector3D &v : obj.originalMesh.vertices) {
        minZ = std::min(minZ, v.z());
        maxZ = std::max(maxZ, v.z());
        const float radial = std::sqrt(v.x() * v.x() + v.y() * v.y());
        maxRad = std::max(maxRad, radial);
    }

    const float height = std::max(1e-6f, maxZ - minZ);
    const float slenderness = clampf(height / (2.0f * maxRad + 1e-3f), 0.0f, 4.0f) / 4.0f;

    const float scaleAnisotropy = clampf(
        std::fabs(obj.scaleFactors.x() - obj.scaleFactors.y()) +
        std::fabs(obj.scaleFactors.y() - obj.scaleFactors.z()) +
        std::fabs(obj.scaleFactors.z() - obj.scaleFactors.x()),
        0.0f,
        3.0f) / 3.0f;

    const float dynamicLoad = 0.5f + 0.5f * std::sin(timeSec * 1.9f + obj.position.x() * 0.07f + obj.position.y() * 0.05f);

    const float infillRatio = clampf(float(obj.infillPercent) / 100.0f, 0.0f, 1.0f);
    const float infillWeakness = 1.0f - infillRatio;

    float patternFactor = 1.0f;
    switch (obj.infillPattern) {
    case 0: // Grid
        patternFactor = 1.00f;
        break;
    case 1: // Triangles
        patternFactor = 0.93f;
        break;
    case 2: // Gyroid-like
        patternFactor = 0.90f;
        break;
    default:
        patternFactor = 1.00f;
        break;
    }

    const float base = 0.18f + 0.48f * slenderness + 0.24f * scaleAnisotropy;
    const float infillContribution = 0.38f * infillWeakness;
    return clampf((base + infillContribution + 0.28f * dynamicLoad) * patternFactor, 0.0f, 1.0f);
}

} // namespace stress_overlay_simulator
} // namespace laserapp

// #endif // !defined(__ANDROID__)
