// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "procedural_noise.h"
#include "subdivision.h"

#include <QtMath>
#include <cmath>
#include <array>

namespace laserapp {
namespace procedural_noise {

// ============================================================================
// Simplex Noise 3D — Stefan Gustavson's implementation (public domain)
// ============================================================================

static const int perm[512] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,
    142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,
    203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,
    74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,
    220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,
    132,187,208,89,18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,
    186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,
    59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,44,154,163,
    70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,
    178,185,112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,
    241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,
    176,115,121,50,45,127,4,150,254,138,236,205,93,222,114,67,29,24,72,243,141,
    128,195,78,66,215,61,156,180,
    // Second copy (wrap for indexing convenience)
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,
    142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,
    203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,
    74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,
    220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,
    132,187,208,89,18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,
    186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,
    59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,44,154,163,
    70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,
    178,185,112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,
    241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,
    176,115,121,50,45,127,4,150,254,138,236,205,93,222,114,67,29,24,72,243,141,
    128,195,78,66,215,61,156,180
};

static const float grad3[12][3] = {
    {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},
    {1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},
    {0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1}
};

static float dot3(const float g[3], float x, float y, float z) {
    return g[0]*x + g[1]*y + g[2]*z;
}

// Classic 3D Perlin noise
static float perlinNoise3d(float x, float y, float z) {
    // Find unit grid cell containing point
    int X = int(std::floor(x)) & 255;
    int Y = int(std::floor(y)) & 255;
    int Z = int(std::floor(z)) & 255;

    // Relative position in cell
    x -= std::floor(x);
    y -= std::floor(y);
    z -= std::floor(z);

    // Fade curves
    auto fade = [](float t) -> float { return t * t * t * (t * (t * 6 - 15) + 10); };
    float u = fade(x), v = fade(y), w = fade(z);

    // Hash coordinates
    int A  = perm[X] + Y;
    int AA = perm[A] + Z;
    int AB = perm[A + 1] + Z;
    int B  = perm[X + 1] + Y;
    int BA = perm[B] + Z;
    int BB = perm[B + 1] + Z;

    // Gradient dotproducts and trilinear interpolation
    auto lerp = [](float t, float a, float b) -> float { return a + t * (b - a); };

    float res = lerp(w,
        lerp(v,
            lerp(u, dot3(grad3[perm[AA] % 12], x, y, z),
                    dot3(grad3[perm[BA] % 12], x-1, y, z)),
            lerp(u, dot3(grad3[perm[AB] % 12], x, y-1, z),
                    dot3(grad3[perm[BB] % 12], x-1, y-1, z))),
        lerp(v,
            lerp(u, dot3(grad3[perm[AA+1] % 12], x, y, z-1),
                    dot3(grad3[perm[BA+1] % 12], x-1, y, z-1)),
            lerp(u, dot3(grad3[perm[AB+1] % 12], x, y-1, z-1),
                    dot3(grad3[perm[BB+1] % 12], x-1, y-1, z-1))));
    return res;
}

// 3D Simplex noise
static float simplexNoise3d(float x, float y, float z) {
    const float F3 = 1.0f / 3.0f;
    const float G3 = 1.0f / 6.0f;

    float s = (x + y + z) * F3;
    int i = int(std::floor(x + s));
    int j = int(std::floor(y + s));
    int k = int(std::floor(z + s));

    float t = float(i + j + k) * G3;
    float X0 = float(i) - t;
    float Y0 = float(j) - t;
    float Z0 = float(k) - t;
    float x0 = x - X0;
    float y0 = y - Y0;
    float z0 = z - Z0;

    int i1, j1, k1, i2, j2, k2;
    if (x0 >= y0) {
        if (y0 >= z0) { i1=1; j1=0; k1=0; i2=1; j2=1; k2=0; }
        else if (x0 >= z0) { i1=1; j1=0; k1=0; i2=1; j2=0; k2=1; }
        else { i1=0; j1=0; k1=1; i2=1; j2=0; k2=1; }
    } else {
        if (y0 < z0) { i1=0; j1=0; k1=1; i2=0; j2=1; k2=1; }
        else if (x0 < z0) { i1=0; j1=1; k1=0; i2=0; j2=1; k2=1; }
        else { i1=0; j1=1; k1=0; i2=1; j2=1; k2=0; }
    }

    float x1 = x0 - float(i1) + G3;
    float y1 = y0 - float(j1) + G3;
    float z1 = z0 - float(k1) + G3;
    float x2 = x0 - float(i2) + 2.0f * G3;
    float y2 = y0 - float(j2) + 2.0f * G3;
    float z2 = z0 - float(k2) + 2.0f * G3;
    float x3 = x0 - 1.0f + 3.0f * G3;
    float y3 = y0 - 1.0f + 3.0f * G3;
    float z3 = z0 - 1.0f + 3.0f * G3;

    int ii = i & 255, jj = j & 255, kk = k & 255;
    int gi0 = perm[ii + perm[jj + perm[kk]]] % 12;
    int gi1 = perm[ii + i1 + perm[jj + j1 + perm[kk + k1]]] % 12;
    int gi2 = perm[ii + i2 + perm[jj + j2 + perm[kk + k2]]] % 12;
    int gi3 = perm[ii + 1 + perm[jj + 1 + perm[kk + 1]]] % 12;

    float n0 = 0, n1 = 0, n2 = 0, n3 = 0;
    float t0 = 0.6f - x0*x0 - y0*y0 - z0*z0;
    if (t0 >= 0) { t0 *= t0; n0 = t0 * t0 * dot3(grad3[gi0], x0, y0, z0); }
    float t1 = 0.6f - x1*x1 - y1*y1 - z1*z1;
    if (t1 >= 0) { t1 *= t1; n1 = t1 * t1 * dot3(grad3[gi1], x1, y1, z1); }
    float t2 = 0.6f - x2*x2 - y2*y2 - z2*z2;
    if (t2 >= 0) { t2 *= t2; n2 = t2 * t2 * dot3(grad3[gi2], x2, y2, z2); }
    float t3 = 0.6f - x3*x3 - y3*y3 - z3*z3;
    if (t3 >= 0) { t3 *= t3; n3 = t3 * t3 * dot3(grad3[gi3], x3, y3, z3); }

    return 32.0f * (n0 + n1 + n2 + n3);
}

// ============================================================================
// Unified noise evaluation with multi-octave support
// ============================================================================

float noise3d(const QVector3D &pos, const NoiseParams &params) {
    float x = (pos.x() + params.seed.x()) * params.frequency;
    float y = (pos.y() + params.seed.y()) * params.frequency;
    float z = (pos.z() + params.seed.z()) * params.frequency;

    float value = 0.0f;
    float amp = 1.0f;
    float freq = 1.0f;
    float maxVal = 0.0f;

    for (int o = 0; o < params.octaves; ++o) {
        float nx = x * freq;
        float ny = y * freq;
        float nz = z * freq;

        float n = 0.0f;
        switch (params.type) {
        case NoiseType::Perlin:
            n = perlinNoise3d(nx, ny, nz);
            break;
        case NoiseType::Simplex:
            n = simplexNoise3d(nx, ny, nz);
            break;
        case NoiseType::Ridged:
            n = 1.0f - std::abs(simplexNoise3d(nx, ny, nz));
            n = n * n;  // Sharpen ridges
            break;
        case NoiseType::Turbulence:
            n = std::abs(simplexNoise3d(nx, ny, nz));
            break;
        }

        value += n * amp;
        maxVal += amp;
        freq *= params.lacunarity;
        amp *= params.persistence;
    }

    if (maxVal > 0.0f)
        value /= maxVal;

    return value + params.offset;
}

// ============================================================================
// Preset Parameters
// ============================================================================

QString presetName(DisplacementPreset preset) {
    switch (preset) {
    case DisplacementPreset::Custom:  return QStringLiteral("Custom");
    case DisplacementPreset::Scales:  return QStringLiteral("Scales");
    case DisplacementPreset::Bark:    return QStringLiteral("Bark");
    case DisplacementPreset::Stone:   return QStringLiteral("Stone");
    case DisplacementPreset::Metal:   return QStringLiteral("Metal");
    case DisplacementPreset::Organic: return QStringLiteral("Organic");
    case DisplacementPreset::Terrain: return QStringLiteral("Terrain");
    case DisplacementPreset::Fabric:  return QStringLiteral("Fabric");
    }
    return QStringLiteral("Custom");
}

NoiseParams presetParams(DisplacementPreset preset) {
    NoiseParams p;
    p.preset = preset;

    switch (preset) {
    case DisplacementPreset::Custom:
        break;
    case DisplacementPreset::Scales:
        p.type = NoiseType::Ridged;
        p.frequency = 0.3f;
        p.amplitude = 0.8f;
        p.octaves = 3;
        p.lacunarity = 2.5f;
        p.persistence = 0.4f;
        break;
    case DisplacementPreset::Bark:
        p.type = NoiseType::Turbulence;
        p.frequency = 0.08f;
        p.amplitude = 1.5f;
        p.octaves = 6;
        p.lacunarity = 2.0f;
        p.persistence = 0.55f;
        break;
    case DisplacementPreset::Stone:
        p.type = NoiseType::Simplex;
        p.frequency = 0.15f;
        p.amplitude = 2.0f;
        p.octaves = 5;
        p.lacunarity = 2.2f;
        p.persistence = 0.5f;
        break;
    case DisplacementPreset::Metal:
        p.type = NoiseType::Perlin;
        p.frequency = 0.5f;
        p.amplitude = 0.3f;
        p.octaves = 2;
        p.lacunarity = 3.0f;
        p.persistence = 0.3f;
        break;
    case DisplacementPreset::Organic:
        p.type = NoiseType::Simplex;
        p.frequency = 0.05f;
        p.amplitude = 3.0f;
        p.octaves = 4;
        p.lacunarity = 2.0f;
        p.persistence = 0.6f;
        break;
    case DisplacementPreset::Terrain:
        p.type = NoiseType::Ridged;
        p.frequency = 0.02f;
        p.amplitude = 10.0f;
        p.octaves = 6;
        p.lacunarity = 2.1f;
        p.persistence = 0.5f;
        break;
    case DisplacementPreset::Fabric:
        p.type = NoiseType::Perlin;
        p.frequency = 0.4f;
        p.amplitude = 0.5f;
        p.octaves = 3;
        p.lacunarity = 2.0f;
        p.persistence = 0.45f;
        break;
    }
    return p;
}

// ============================================================================
// Apply Displacement
// ============================================================================

void applyDisplacement(TriangleMesh &mesh, const NoiseParams &params) {
    if (!mesh.isValid()) return;

    // Compute smooth normals for directional displacement
    QVector<QVector3D> normals = subdivision::computeAreaWeightedNormals(mesh);

    for (int i = 0; i < mesh.vertices.size(); ++i) {
        const QVector3D &pos = mesh.vertices[i];
        float n = noise3d(pos, params);

        QVector3D direction;
        if (params.alongNormal && i < normals.size()) {
            direction = normals[i];
        } else {
            // Radial from origin
            direction = pos.normalized();
            if (direction.lengthSquared() < 1e-8f)
                direction = QVector3D(0, 0, 1);
        }

        mesh.vertices[i] += direction * n * params.amplitude;
    }
}

QVector<float> computeNoiseField(const TriangleMesh &mesh, const NoiseParams &params) {
    QVector<float> field(mesh.vertices.size());
    for (int i = 0; i < mesh.vertices.size(); ++i) {
        field[i] = noise3d(mesh.vertices[i], params);
    }
    return field;
}

} // namespace procedural_noise
} // namespace laserapp
