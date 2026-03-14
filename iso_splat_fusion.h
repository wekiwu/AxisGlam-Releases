// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// iso_splat_fusion.h — Iso-Splat Fusion: TSDF skeleton + Gaussian skin.
//
// Hybrid pipeline combining a sparse voxel-hashed TSDF (geometric truth)
// with 3D Gaussian Splats (appearance and confidence) for manufacturing-
// grade mesh output with per-vertex color.
//
// Pipeline stages:
//   1. Sparse TSDF integration from depth frames (projective Curless & Levoy)
//   2. Gaussian splat initialization from sparse SfM points
//   3. SDF-constrained splat anchoring (slide splats to zero-level set)
//   4. Marching Cubes mesh extraction from sparse TSDF
//   5. Color transfer from splats to mesh vertices
//   6. Mesh optimization (weld, degenerate removal, optional smoothing)

#include "spatial_hash_tsdf.h"
#include "gaussian_splat.h"
#include "mesh_import.h"
#include <QVector>
#include <QVector3D>
#include <QString>
#include <functional>

namespace laserapp {

struct DepthFrame; // Forward (tsdf_volume.h)

// ─────────────────────────────────────────────────────────────────────────────
// ISF configuration
// ─────────────────────────────────────────────────────────────────────────────
struct IsoSplatParams {
    // ── Sparse TSDF ──
    float voxelSize       = 0.5f;  ///< Voxel edge length (scene units, e.g., mm)
    float truncDist       = 2.5f;  ///< Truncation distance (scene units)

    // ── Gaussian splats ──
    int   splatKNeighbors = 8;     ///< k for neighborhood covariance estimation
    int   constrainIter   = 3;     ///< SDF-tether gradient descent iterations
    float constrainStep   = 0.5f;  ///< Step multiplier per tether iteration
    float pruneOpacity    = 0.05f; ///< Minimum opacity to keep a splat
    float densifyScale    = 0.0f;  ///< Densify max-scale (0 = skip densification)

    // ── Mesh post-processing ──
    float weldTolerance   = 1e-5f; ///< Vertex welding distance
    int   smoothPasses    = 0;     ///< Laplacian smooth passes (0 = none)
    float smoothLambda    = 0.3f;  ///< Laplacian smoothing factor (0..1)
};

// ─────────────────────────────────────────────────────────────────────────────
// ISF result
// ─────────────────────────────────────────────────────────────────────────────
struct IsoSplatResult {
    TriangleMesh            mesh;        ///< Extracted triangle mesh
    QVector<QVector3D>      vertColors;  ///< Per-vertex RGB (0..1), same size as mesh.vertices
    int                     voxelCount  = 0;  ///< Occupied voxels after integration
    int                     splatCount  = 0;  ///< Splats after pruning
    QString                 error;             ///< Non-empty on failure
};

// ─────────────────────────────────────────────────────────────────────────────
// Progress callback
// ─────────────────────────────────────────────────────────────────────────────
struct IsoSplatProgress {
    int     step       = 0;
    int     totalSteps = 6;
    QString message;
};

using IsoSplatProgressFn = std::function<void(const IsoSplatProgress &)>;

// ─────────────────────────────────────────────────────────────────────────────
// Pipeline entry point
// ─────────────────────────────────────────────────────────────────────────────

/// Run the full Iso-Splat Fusion pipeline.
///
/// @param depthFrames    Depth frames from MVS or AI depth estimation.
/// @param sparsePoints   Sparse SfM point cloud (optional but recommended).
/// @param params         ISF configuration.
/// @param progress       Optional progress callback.
/// @return IsoSplatResult with mesh, vertex colors, and statistics.
IsoSplatResult runIsoSplatFusion(
    const QVector<DepthFrame>   &depthFrames,
    const QVector<QVector3D>    &sparsePoints,
    const IsoSplatParams        &params   = {},
    IsoSplatProgressFn           progress = nullptr);

} // namespace laserapp
