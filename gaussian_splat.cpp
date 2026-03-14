// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gaussian_splat.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace laserapp {

// ═════════════════════════════════════════════════════════════════════════════
// GaussianSplat3D helpers
// ═════════════════════════════════════════════════════════════════════════════

QVector3D GaussianSplat3D::scale() const {
    // Eigenvalues of the 3×3 symmetric covariance matrix.
    // For a rough approximation, use the diagonal entries as scale when
    // off-diagonal terms are small.  Full eigendecomposition would require
    // a cubic solver — overkill for scale estimation.
    return QVector3D(std::sqrt(std::max(cov[0], 0.0f)),
                     std::sqrt(std::max(cov[3], 0.0f)),
                     std::sqrt(std::max(cov[5], 0.0f)));
}

float GaussianSplat3D::evaluate(const QVector3D &queryPoint) const {
    const QVector3D d = queryPoint - position;
    const float dx = d.x(), dy = d.y(), dz = d.z();

    // Inverse of symmetric covariance (cov = [cxx cxy cxz; cxy cyy cyz; cxz cyz czz])
    const float cxx = cov[0], cxy = cov[1], cxz = cov[2];
    const float cyy = cov[3], cyz = cov[4], czz = cov[5];

    // Determinant of 3×3 symmetric matrix
    const float det = cxx * (cyy * czz - cyz * cyz)
                    - cxy * (cxy * czz - cyz * cxz)
                    + cxz * (cxy * cyz - cyy * cxz);

    if (std::abs(det) < 1e-12f) return 0.0f;

    const float invDet = 1.0f / det;

    // Cofactor matrix (adjugate) entries for inverse
    const float ixx = (cyy * czz - cyz * cyz) * invDet;
    const float ixy = (cxz * cyz - cxy * czz) * invDet;
    const float ixz = (cxy * cyz - cxz * cyy) * invDet;
    const float iyy = (cxx * czz - cxz * cxz) * invDet;
    const float iyz = (cxz * cxy - cxx * cyz) * invDet;
    const float izz = (cxx * cyy - cxy * cxy) * invDet;

    // Mahalanobis distance squared: d^T * C^{-1} * d
    const float maha = dx*(ixx*dx + ixy*dy + ixz*dz)
                     + dy*(ixy*dx + iyy*dy + iyz*dz)
                     + dz*(ixz*dx + iyz*dy + izz*dz);

    return opacity * std::exp(-0.5f * maha);
}

// ═════════════════════════════════════════════════════════════════════════════
// SplatCloud
// ═════════════════════════════════════════════════════════════════════════════

// ── K-nearest neighbor search (brute force, suitable for sparse clouds) ─────
static QVector<int> findKNearest(const QVector<QVector3D> &points,
                                 int queryIdx, int k) {
    const int n = points.size();
    k = std::min(k, n - 1);

    struct Dist { int idx; float d2; };
    QVector<Dist> dists;
    dists.reserve(n);

    const QVector3D &q = points[queryIdx];
    for (int i = 0; i < n; ++i) {
        if (i == queryIdx) continue;
        float d2 = (points[i] - q).lengthSquared();
        dists.append({i, d2});
    }

    std::partial_sort(dists.begin(), dists.begin() + k, dists.end(),
                      [](const Dist &a, const Dist &b) { return a.d2 < b.d2; });

    QVector<int> result;
    result.reserve(k);
    for (int i = 0; i < k; ++i)
        result.append(dists[i].idx);
    return result;
}

void SplatCloud::initFromSparseCloud(const QVector<QVector3D> &points,
                                     int kNeighbors) {
    splats_.clear();
    if (points.isEmpty()) return;

    splats_.reserve(points.size());

    for (int i = 0; i < points.size(); ++i) {
        GaussianSplat3D splat;
        splat.position = points[i];
        splat.opacity  = 1.0f;

        // Estimate covariance from local neighborhood
        auto neighbors = findKNearest(points, i, kNeighbors);
        if (neighbors.size() >= 3) {
            // Compute centroid of neighborhood
            QVector3D centroid(0, 0, 0);
            for (int ni : neighbors)
                centroid += points[ni];
            centroid /= static_cast<float>(neighbors.size());

            // Scatter matrix → covariance
            float cxx = 0, cxy = 0, cxz = 0, cyy = 0, cyz = 0, czz = 0;
            for (int ni : neighbors) {
                QVector3D d = points[ni] - centroid;
                cxx += d.x() * d.x();
                cxy += d.x() * d.y();
                cxz += d.x() * d.z();
                cyy += d.y() * d.y();
                cyz += d.y() * d.z();
                czz += d.z() * d.z();
            }
            float inv = 1.0f / static_cast<float>(neighbors.size());
            splat.cov[0] = cxx * inv;
            splat.cov[1] = cxy * inv;
            splat.cov[2] = cxz * inv;
            splat.cov[3] = cyy * inv;
            splat.cov[4] = cyz * inv;
            splat.cov[5] = czz * inv;

            // Ensure positive definite with small regularization
            constexpr float eps = 1e-6f;
            splat.cov[0] += eps;
            splat.cov[3] += eps;
            splat.cov[5] += eps;
        }

        splats_.append(splat);
    }
}

void SplatCloud::constrainToSdf(const SpatialHashTsdf &tsdf,
                                int iterations, float step) {
    for (auto &splat : splats_) {
        for (int iter = 0; iter < iterations; ++iter) {
            VoxelKey key = tsdf.worldToKey(splat.position);
            const SparseVoxel *vox = tsdf.findVoxel(key);
            if (!vox || vox->weight <= 0.0f) break;

            float sdfVal = vox->sdf;
            if (std::abs(sdfVal) < 1e-4f) break; // Already on surface

            // Slide along negative SDF gradient towards zero-level set
            QVector3D grad = tsdf.sdfGradient(key);
            splat.position -= grad * (sdfVal * step * tsdf.voxelSize());
        }
    }
}

void SplatCloud::estimateNormals(const SpatialHashTsdf &tsdf) {
    for (auto &splat : splats_) {
        VoxelKey key = tsdf.worldToKey(splat.position);
        splat.normal = tsdf.sdfGradient(key);
    }
}

void SplatCloud::prune(float minOpacity) {
    QVector<GaussianSplat3D> kept;
    kept.reserve(splats_.size());
    for (auto &s : splats_) {
        if (s.opacity >= minOpacity)
            kept.append(std::move(s));
    }
    splats_ = std::move(kept);
}

void SplatCloud::densify(float maxScale) {
    QVector<GaussianSplat3D> result;
    result.reserve(splats_.size() * 2);

    for (auto &splat : splats_) {
        QVector3D sc = splat.scale();
        float maxSc = std::max({sc.x(), sc.y(), sc.z()});

        if (maxSc <= maxScale) {
            result.append(splat);
            continue;
        }

        // Find principal axis (largest scale) for splitting
        int axis = 0;
        if (sc.y() > sc.x()) axis = 1;
        if (sc.z() > sc[axis]) axis = 2;

        // Split into two splats offset along the principal axis
        QVector3D offset(0, 0, 0);
        offset[axis] = maxSc * 0.25f;

        GaussianSplat3D s1 = splat, s2 = splat;
        s1.position += offset;
        s2.position -= offset;

        // Reduce covariance along split axis (halve variance)
        s1.cov[axis == 0 ? 0 : (axis == 1 ? 3 : 5)] *= 0.5f;
        s2.cov[axis == 0 ? 0 : (axis == 1 ? 3 : 5)] *= 0.5f;
        s1.opacity *= 0.8f;
        s2.opacity *= 0.8f;

        result.append(s1);
        result.append(s2);
    }

    splats_ = std::move(result);
}

QVector<QVector3D> SplatCloud::transferColors(const TriangleMesh &mesh) const {
    QVector<QVector3D> colors;
    colors.resize(mesh.vertices.size(), QVector3D(0.8f, 0.8f, 0.8f));

    if (splats_.isEmpty()) return colors;

    for (int vi = 0; vi < mesh.vertices.size(); ++vi) {
        const QVector3D &vp = mesh.vertices[vi];

        // Find nearest splats and blend colors by Gaussian weight
        float totalWeight = 0.0f;
        float cr = 0.0f, cg = 0.0f, cb = 0.0f;

        for (const auto &splat : splats_) {
            float d2 = (splat.position - vp).lengthSquared();
            // Skip splats far away (beyond 4× max scale)
            QVector3D sc = splat.scale();
            float maxR = std::max({sc.x(), sc.y(), sc.z()}) * 4.0f;
            if (d2 > maxR * maxR) continue;

            float w = splat.evaluate(vp);
            if (w < 1e-6f) continue;

            cr += w * splat.r;
            cg += w * splat.g;
            cb += w * splat.b;
            totalWeight += w;
        }

        if (totalWeight > 1e-8f) {
            colors[vi] = QVector3D(cr / totalWeight,
                                   cg / totalWeight,
                                   cb / totalWeight);
        }
    }

    return colors;
}

} // namespace laserapp
