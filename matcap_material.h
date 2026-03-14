// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QString>
#include <QVector>

namespace laserapp {

// ============================================================================
// Built-in Matcap Presets
// ============================================================================

enum class MatcapPreset {
    Clay,           ///< Warm clay / ZBrush-like
    Silver,         ///< Polished silver/chrome
    Gold,           ///< Warm gold metallic
    Jade,           ///< Green jade stone
    RedWax,         ///< Red wax / ceramic
    BlueMetal,      ///< Cool blue metallic
    Pearl,          ///< Iridescent pearl
    DarkSteel,      ///< Dark gunmetal steel
    Copper,         ///< Warm copper
    MatteWhite,     ///< Matte white (studio lighting)
};

// ============================================================================
// Matcap Material Manager
// ============================================================================

namespace matcap {

/// Get display name for a matcap preset.
QString presetName(MatcapPreset preset);

/// Number of built-in presets.
int presetCount();

/// Get all preset names for UI combobox.
QVector<QString> allPresetNames();

/// Generate a matcap texture for the given preset.
/// Returns a 256x256 RGBA image.
QImage generateMatcap(MatcapPreset preset);

/// Generate a matcap from custom parameters.
/// @param baseColor    Base diffuse color (RGB)
/// @param highlightColor  Specular highlight color
/// @param rimColor     Rim/edge color
/// @param roughness    Surface roughness [0..1] (0 = mirror, 1 = matte)
/// @param metallic     Metallic factor [0..1]
QImage generateCustomMatcap(const QColor &baseColor,
                             const QColor &highlightColor,
                             const QColor &rimColor,
                             float roughness = 0.4f,
                             float metallic = 0.5f);

} // namespace matcap
} // namespace laserapp
