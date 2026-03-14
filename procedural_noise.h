// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"
#include <QVector3D>
#include <QString>

namespace laserapp {

// ============================================================================
// Noise Type
// ============================================================================

enum class NoiseType {
    Perlin,
    Simplex,
    Ridged,     ///< abs(noise) for ridge-like features
    Turbulence, ///< Additive octaves of abs(noise)
};

// ============================================================================
// Displacement Preset
// ============================================================================

enum class DisplacementPreset {
    Custom,     ///< Manual parameters
    Scales,     ///< Organic fish/dragon scales
    Bark,       ///< Tree bark texture
    Stone,      ///< Rough stone/rock surface
    Metal,      ///< Hammered/brushed metal
    Organic,    ///< Smooth organic undulation
    Terrain,    ///< Terrain-like heightfield
    Fabric,     ///< Woven fabric texture
};

// ============================================================================
// Noise Parameters
// ============================================================================

struct NoiseParams {
    NoiseType type = NoiseType::Simplex;
    DisplacementPreset preset = DisplacementPreset::Custom;

    float frequency = 0.1f;     ///< Spatial frequency (higher = more detail)
    float amplitude = 1.0f;     ///< Displacement magnitude in world units (mm)
    int octaves = 4;            ///< Number of noise octaves (1-8)
    float lacunarity = 2.0f;    ///< Frequency multiplier per octave
    float persistence = 0.5f;   ///< Amplitude multiplier per octave
    float offset = 0.0f;        ///< Base offset added to noise value

    QVector3D seed{0, 0, 0};    ///< Position offset (for variation)
    bool alongNormal = true;    ///< Displace along vertex normal (vs. radial)
};

// ============================================================================
// Public API
// ============================================================================

namespace procedural_noise {

/// Get preset display name.
QString presetName(DisplacementPreset preset);

/// Fill params with values for a built-in preset.
NoiseParams presetParams(DisplacementPreset preset);

/// Apply noise displacement to mesh vertices.
/// Displaces each vertex along its smooth normal by the noise value.
/// @param mesh   Mesh to modify (in-place).
/// @param params Noise parameters.
void applyDisplacement(TriangleMesh &mesh, const NoiseParams &params);

/// Generate a displacement preview (noise value per vertex, [-1..1] range).
/// Useful for color-mapped previews without modifying geometry.
QVector<float> computeNoiseField(const TriangleMesh &mesh, const NoiseParams &params);

/// 3D noise value at a point (unified interface for all noise types).
float noise3d(const QVector3D &pos, const NoiseParams &params);

} // namespace procedural_noise
} // namespace laserapp
