// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "matcap_material.h"

#include <QColor>
#include <QtMath>
#include <cmath>

namespace laserapp {
namespace matcap {

// ============================================================================
// Preset Names
// ============================================================================

QString presetName(MatcapPreset preset) {
    switch (preset) {
    case MatcapPreset::Clay:       return QStringLiteral("Clay");
    case MatcapPreset::Silver:     return QStringLiteral("Silver");
    case MatcapPreset::Gold:       return QStringLiteral("Gold");
    case MatcapPreset::Jade:       return QStringLiteral("Jade");
    case MatcapPreset::RedWax:     return QStringLiteral("Red Wax");
    case MatcapPreset::BlueMetal:  return QStringLiteral("Blue Metal");
    case MatcapPreset::Pearl:      return QStringLiteral("Pearl");
    case MatcapPreset::DarkSteel:  return QStringLiteral("Dark Steel");
    case MatcapPreset::Copper:     return QStringLiteral("Copper");
    case MatcapPreset::MatteWhite: return QStringLiteral("Matte White");
    }
    return QStringLiteral("Unknown");
}

int presetCount() { return 10; }

QVector<QString> allPresetNames() {
    QVector<QString> names;
    for (int i = 0; i < presetCount(); ++i)
        names.append(presetName(static_cast<MatcapPreset>(i)));
    return names;
}

// ============================================================================
// Matcap Generation (procedural sphere lighting simulation)
// ============================================================================

/// Internal helper: compute lit color for a point on a unit hemisphere
/// given view-space normal (nx, ny, nz).
static QColor computeMatcapColor(float nx, float ny, float nz,
                                  const QColor &baseColor,
                                  const QColor &highlightColor,
                                  const QColor &rimColor,
                                  float roughness,
                                  float metallic) {
    // View direction is (0, 0, 1) in view space
    // Light directions (slightly off-center for visual interest)
    QVector3D N(nx, ny, nz);
    QVector3D V(0, 0, 1);
    QVector3D L1 = QVector3D(0.5f, 0.6f, 0.7f).normalized();  // Key light
    QVector3D L2 = QVector3D(-0.4f, -0.2f, 0.5f).normalized(); // Fill light
    QVector3D L3 = QVector3D(0.0f, 0.8f, 0.3f).normalized();   // Top rim

    // Hemisphere ambient
    float hemi = N.z() * 0.5f + 0.5f;
    float ambR = baseColor.redF() * (0.15f + 0.1f * hemi);
    float ambG = baseColor.greenF() * (0.15f + 0.1f * hemi);
    float ambB = baseColor.blueF() * (0.15f + 0.1f * hemi);

    // Key light diffuse + specular
    float diff1 = qMax(0.0f, QVector3D::dotProduct(N, L1));
    QVector3D H1 = (L1 + V).normalized();
    float specPow = 2.0f / (roughness * roughness + 0.001f);
    float spec1 = std::pow(qMax(0.0f, QVector3D::dotProduct(N, H1)), specPow);

    // Fill light
    float diff2 = qMax(0.0f, QVector3D::dotProduct(N, L2));
    QVector3D H2 = (L2 + V).normalized();
    float spec2 = std::pow(qMax(0.0f, QVector3D::dotProduct(N, H2)), specPow * 0.5f);

    // Top rim light
    float diff3 = qMax(0.0f, QVector3D::dotProduct(N, L3));

    // Fresnel (rim effect)
    float fresnel = std::pow(1.0f - qMax(0.0f, QVector3D::dotProduct(N, V)), 4.0f);
    float fresnelMix = fresnel * (1.0f - roughness * 0.7f);

    // Combine
    float diffR = baseColor.redF() * (diff1 * 0.6f + diff2 * 0.2f + diff3 * 0.15f);
    float diffG = baseColor.greenF() * (diff1 * 0.6f + diff2 * 0.2f + diff3 * 0.15f);
    float diffB = baseColor.blueF() * (diff1 * 0.6f + diff2 * 0.2f + diff3 * 0.15f);

    // Specular: metallic uses base color as specular color, dielectric uses highlight color
    float specIntensity = spec1 * 0.5f + spec2 * 0.15f;
    float specR = (metallic * baseColor.redF() + (1.0f - metallic) * highlightColor.redF()) * specIntensity;
    float specG = (metallic * baseColor.greenF() + (1.0f - metallic) * highlightColor.greenF()) * specIntensity;
    float specB = (metallic * baseColor.blueF() + (1.0f - metallic) * highlightColor.blueF()) * specIntensity;

    // Rim
    float rimR = rimColor.redF() * fresnelMix * 0.4f;
    float rimG = rimColor.greenF() * fresnelMix * 0.4f;
    float rimB = rimColor.blueF() * fresnelMix * 0.4f;

    float r = qBound(0.0f, ambR + diffR + specR + rimR, 1.0f);
    float g = qBound(0.0f, ambG + diffG + specG + rimG, 1.0f);
    float b = qBound(0.0f, ambB + diffB + specB + rimB, 1.0f);

    // Gamma correction
    r = std::pow(r, 1.0f / 2.2f);
    g = std::pow(g, 1.0f / 2.2f);
    b = std::pow(b, 1.0f / 2.2f);

    return QColor::fromRgbF(qBound(0.0, double(r), 1.0),
                             qBound(0.0, double(g), 1.0),
                             qBound(0.0, double(b), 1.0));
}

QImage generateCustomMatcap(const QColor &baseColor,
                             const QColor &highlightColor,
                             const QColor &rimColor,
                             float roughness,
                             float metallic) {
    const int size = 256;
    QImage img(size, size, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    float cx = float(size) / 2.0f;
    float cy = float(size) / 2.0f;
    float maxR = float(size) / 2.0f - 1.0f;

    for (int y = 0; y < size; ++y) {
        auto *scanline = reinterpret_cast<quint32 *>(img.scanLine(y));
        for (int x = 0; x < size; ++x) {
            float dx = (float(x) - cx) / maxR;
            float dy = (float(y) - cy) / maxR;
            float r2 = dx * dx + dy * dy;

            if (r2 > 1.0f) {
                scanline[x] = 0; // Transparent outside sphere
                continue;
            }

            float nz = std::sqrt(1.0f - r2);
            float nx = dx;
            float ny = -dy; // Flip Y (screen to view space)

            QColor c = computeMatcapColor(nx, ny, nz, baseColor, highlightColor,
                                           rimColor, roughness, metallic);
            scanline[x] = qRgba(c.red(), c.green(), c.blue(), 255);
        }
    }

    return img;
}

// ============================================================================
// Preset Matcaps
// ============================================================================

QImage generateMatcap(MatcapPreset preset) {
    switch (preset) {
    case MatcapPreset::Clay:
        return generateCustomMatcap(
            QColor(200, 160, 130), // Warm clay
            QColor(255, 245, 230), // Warm highlight
            QColor(180, 140, 110), // Warm rim
            0.55f, 0.05f);

    case MatcapPreset::Silver:
        return generateCustomMatcap(
            QColor(190, 195, 200),
            QColor(255, 255, 255),
            QColor(160, 170, 180),
            0.15f, 0.95f);

    case MatcapPreset::Gold:
        return generateCustomMatcap(
            QColor(212, 175, 55),
            QColor(255, 235, 150),
            QColor(180, 140, 40),
            0.2f, 0.9f);

    case MatcapPreset::Jade:
        return generateCustomMatcap(
            QColor(80, 160, 100),
            QColor(200, 255, 220),
            QColor(60, 130, 80),
            0.35f, 0.1f);

    case MatcapPreset::RedWax:
        return generateCustomMatcap(
            QColor(180, 50, 50),
            QColor(255, 200, 200),
            QColor(120, 30, 30),
            0.4f, 0.05f);

    case MatcapPreset::BlueMetal:
        return generateCustomMatcap(
            QColor(80, 120, 200),
            QColor(200, 220, 255),
            QColor(60, 90, 160),
            0.2f, 0.85f);

    case MatcapPreset::Pearl:
        return generateCustomMatcap(
            QColor(230, 225, 220),
            QColor(255, 255, 255),
            QColor(200, 210, 230),
            0.25f, 0.15f);

    case MatcapPreset::DarkSteel:
        return generateCustomMatcap(
            QColor(60, 65, 70),
            QColor(180, 190, 200),
            QColor(40, 45, 50),
            0.3f, 0.9f);

    case MatcapPreset::Copper:
        return generateCustomMatcap(
            QColor(200, 120, 70),
            QColor(255, 200, 150),
            QColor(160, 90, 50),
            0.25f, 0.85f);

    case MatcapPreset::MatteWhite:
        return generateCustomMatcap(
            QColor(235, 235, 235),
            QColor(255, 255, 255),
            QColor(200, 205, 210),
            0.7f, 0.0f);
    }

    // Fallback
    return generateCustomMatcap(
        QColor(180, 180, 180), QColor(255, 255, 255),
        QColor(150, 150, 150), 0.5f, 0.3f);
}

} // namespace matcap
} // namespace laserapp
