#include "pch.h"
#include "stress_overlay_simulator.h"

#include <QVector3D>
#include <QtMath>
#include <cmath>
#include <limits>

#if !defined(__ANDROID__)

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

    const float base = 0.18f + 0.48f * slenderness + 0.24f * scaleAnisotropy;
    return clampf(base + 0.28f * dynamicLoad, 0.0f, 1.0f);
}

} // namespace stress_overlay_simulator
} // namespace laserapp

#endif // !defined(__ANDROID__)
