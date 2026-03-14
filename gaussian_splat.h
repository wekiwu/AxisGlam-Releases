// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// gaussian_splat.h — 3D Gaussian Splat representation for Iso-Splat Fusion.
//
// Implements the "visual payload" half of the AVSF/ISF architecture:
// each splat is an oriented 3D Gaussian ellipsoid with position, covariance,
// opacity, color, and a surface normal.  Splats are initialized from sparse
// SfM points and then SDF-tethered to the TSDF zero-level set to prevent
// drift (the "Anchor" operator from Iso-Splat Fusion).
//
// Splats serve two roles:
//   1. Confidence-weighted TSDF integration (per-splat covariance informs
//      the weight of nearby depth samples).
//   2. Vertex color transfer — after Marching Cubes mesh extraction, each
//      mesh vertex interpolates color from its nearest resident splats.

#include "spatial_hash_tsdf.h"
#include <QVector>
#include <QVector3D>

namespace laserapp {

// ─────────────────────────────────────────────────────────────────────────────
// 3D Gaussian Splat primitive
// ─────────────────────────────────────────────────────────────────────────────
struct GaussianSplat3D {
    QVector3D position;   ///< World-space center (mean)
    QVector3D normal;     ///< Estimated surface normal (unit vector)

    /// Covariance stored as upper-triangle of symmetric 3×3 matrix:
    /// [cxx, cxy, cxz, cyy, cyz, czz]
    float cov[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f};

    float opacity = 1.0f; ///< Opacity (confidence), 0..1
    float r = 0.8f;       ///< Color red   (0..1)
    float g = 0.8f;       ///< Color green (0..1)
    float b = 0.8f;       ///< Color blue  (0..1)

    /// Scale: principal axis lengths (eigenvalues of covariance).
    /// Computed from covariance; used for spatial extent queries.
    QVector3D scale() const;

    /// Evaluate Gaussian weight at a query point:
    ///   w = opacity * exp(-0.5 * (p - mean)^T * cov^{-1} * (p - mean))
    float evaluate(const QVector3D &queryPoint) const;
};

// ─────────────────────────────────────────────────────────────────────────────
// Splat cloud: collection of Gaussians with batch operations
// ─────────────────────────────────────────────────────────────────────────────
class SplatCloud {
public:
    /// Initialize splats from a sparse SfM point cloud.
    /// Each point becomes a Gaussian whose covariance is estimated from
    /// its k-nearest neighbors (local surface orientation).
    void initFromSparseCloud(const QVector<QVector3D> &points, int kNeighbors = 8);

    /// SDF Tether: project every splat onto the zero-level set of the
    /// given TSDF volume.  Each splat is slid along the SDF gradient
    /// by (sdf_value * step) to approach the surface.
    /// @param iterations  Number of gradient-descent steps (1–5 typical).
    /// @param step        Step multiplier (0.5 = half of SDF distance per step).
    void constrainToSdf(const SpatialHashTsdf &tsdf,
                        int iterations = 3, float step = 0.5f);

    /// Estimate normals from the SDF gradient at each splat's position.
    void estimateNormals(const SpatialHashTsdf &tsdf);

    /// Remove splats with opacity below a threshold.
    void prune(float minOpacity = 0.05f);

    /// Densify: split large splats (scale > maxScale) into smaller ones.
    void densify(float maxScale);

    /// Transfer splat colors to mesh vertices via inverse-distance weighting.
    /// Modifies mesh.vertices by nearest-splat color (returns per-vertex RGB).
    QVector<QVector3D> transferColors(const TriangleMesh &mesh) const;

    // Access
    const QVector<GaussianSplat3D> &splats() const { return splats_; }
    QVector<GaussianSplat3D>       &splats()       { return splats_; }
    int size() const { return splats_.size(); }

private:
    QVector<GaussianSplat3D> splats_;
};

} // namespace laserapp
