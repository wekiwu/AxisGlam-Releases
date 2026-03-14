// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "iso_splat_fusion.h"
#include "tsdf_volume.h" // DepthFrame definition
#include <cmath>
#include <algorithm>

namespace laserapp {

// ═════════════════════════════════════════════════════════════════════════════
// Mesh post-processing helpers
// ═════════════════════════════════════════════════════════════════════════════

/// Weld coincident vertices (merge vertices within tolerance).
static TriangleMesh weldVertices(const TriangleMesh &in, float tolerance) {
    if (in.vertices.isEmpty()) return in;

    const float tol2 = tolerance * tolerance;
    QVector<int> remap(in.vertices.size());
    QVector<QVector3D> welded;
    welded.reserve(in.vertices.size());

    for (int i = 0; i < in.vertices.size(); ++i) {
        int found = -1;
        // Search backwards (recently added vertices are more likely matches)
        for (int j = welded.size() - 1; j >= 0; --j) {
            if ((welded[j] - in.vertices[i]).lengthSquared() < tol2) {
                found = j;
                break;
            }
        }
        if (found >= 0) {
            remap[i] = found;
        } else {
            remap[i] = welded.size();
            welded.append(in.vertices[i]);
        }
    }

    TriangleMesh out;
    out.vertices = std::move(welded);
    out.indices.reserve(in.indices.size());
    for (int idx : in.indices)
        out.indices.append(remap[idx]);
    return out;
}

/// Remove degenerate triangles (zero-area or with duplicate vertex indices).
static TriangleMesh removeDegenerate(const TriangleMesh &in) {
    TriangleMesh out;
    out.vertices = in.vertices;
    out.indices.reserve(in.indices.size());

    for (int i = 0; i + 2 < in.indices.size(); i += 3) {
        int i0 = in.indices[i], i1 = in.indices[i + 1], i2 = in.indices[i + 2];
        if (i0 == i1 || i1 == i2 || i0 == i2) continue;

        const QVector3D &v0 = in.vertices[i0];
        const QVector3D &v1 = in.vertices[i1];
        const QVector3D &v2 = in.vertices[i2];
        QVector3D cross = QVector3D::crossProduct(v1 - v0, v2 - v0);
        if (cross.lengthSquared() < 1e-14f) continue;

        out.indices.append(i0);
        out.indices.append(i1);
        out.indices.append(i2);
    }
    return out;
}

/// Uniform Laplacian smoothing (edge-length weighted).
static void smoothLaplacian(TriangleMesh &mesh, int passes, float lambda) {
    if (passes <= 0 || mesh.vertices.isEmpty()) return;

    const int nv = mesh.vertices.size();

    // Build adjacency list from triangle indices
    QVector<QVector<int>> adj(nv);
    for (int i = 0; i + 2 < mesh.indices.size(); i += 3) {
        int i0 = mesh.indices[i], i1 = mesh.indices[i + 1], i2 = mesh.indices[i + 2];
        adj[i0].append(i1); adj[i0].append(i2);
        adj[i1].append(i0); adj[i1].append(i2);
        adj[i2].append(i0); adj[i2].append(i1);
    }

    // Remove duplicate neighbors
    for (auto &a : adj) {
        std::sort(a.begin(), a.end());
        a.erase(std::unique(a.begin(), a.end()), a.end());
    }

    QVector<QVector3D> temp(nv);
    for (int pass = 0; pass < passes; ++pass) {
        for (int v = 0; v < nv; ++v) {
            if (adj[v].isEmpty()) {
                temp[v] = mesh.vertices[v];
                continue;
            }
            QVector3D avg(0, 0, 0);
            for (int nb : adj[v])
                avg += mesh.vertices[nb];
            avg /= static_cast<float>(adj[v].size());
            temp[v] = mesh.vertices[v] + lambda * (avg - mesh.vertices[v]);
        }
        mesh.vertices = temp;
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// Iso-Splat Fusion pipeline
// ═════════════════════════════════════════════════════════════════════════════

static void emitProgress(const IsoSplatProgressFn &fn, int step,
                          const QString &msg) {
    if (fn) fn({step, 6, msg});
}

IsoSplatResult runIsoSplatFusion(
    const QVector<DepthFrame>   &depthFrames,
    const QVector<QVector3D>    &sparsePoints,
    const IsoSplatParams        &params,
    IsoSplatProgressFn           progress)
{
    IsoSplatResult result;

    if (depthFrames.isEmpty()) {
        result.error = QStringLiteral("No depth frames provided.");
        return result;
    }

    // ── Step 1: Sparse TSDF integration ────────────────────────────────────
    emitProgress(progress, 1, QStringLiteral("Integrating sparse TSDF..."));

    SpatialHashTsdf tsdf(params.voxelSize, params.truncDist);
    for (const auto &frame : depthFrames)
        tsdf.integrate(frame);

    result.voxelCount = tsdf.occupiedVoxels();
    if (result.voxelCount == 0) {
        result.error = QStringLiteral("TSDF integration produced no voxels.");
        return result;
    }

    // ── Step 2: Initialize Gaussian splats ─────────────────────────────────
    emitProgress(progress, 2, QStringLiteral("Initializing Gaussian splats..."));

    SplatCloud cloud;
    if (!sparsePoints.isEmpty()) {
        cloud.initFromSparseCloud(sparsePoints, params.splatKNeighbors);
    }

    // ── Step 3: SDF-constrain splats (Anchor operator) ─────────────────────
    emitProgress(progress, 3, QStringLiteral("Constraining splats to SDF..."));

    if (cloud.size() > 0) {
        cloud.constrainToSdf(tsdf, params.constrainIter, params.constrainStep);
        cloud.estimateNormals(tsdf);
        cloud.prune(params.pruneOpacity);
        if (params.densifyScale > 0.0f)
            cloud.densify(params.densifyScale);
    }
    result.splatCount = cloud.size();

    // ── Step 4: Marching Cubes mesh extraction ─────────────────────────────
    emitProgress(progress, 4, QStringLiteral("Extracting mesh (Marching Cubes)..."));

    result.mesh = tsdf.extractMesh();
    if (!result.mesh.isValid()) {
        result.error = QStringLiteral("Marching Cubes produced no geometry.");
        return result;
    }

    // ── Step 5: Transfer splat colors to mesh ──────────────────────────────
    emitProgress(progress, 5, QStringLiteral("Transferring colors..."));

    if (cloud.size() > 0) {
        result.vertColors = cloud.transferColors(result.mesh);
    } else {
        // Default: neutral gray when no splats available
        result.vertColors.resize(result.mesh.vertices.size(),
                                 QVector3D(0.8f, 0.8f, 0.8f));
    }

    // ── Step 6: Mesh post-processing ───────────────────────────────────────
    emitProgress(progress, 6, QStringLiteral("Optimizing mesh..."));

    if (params.weldTolerance > 0.0f)
        result.mesh = weldVertices(result.mesh, params.weldTolerance);
    result.mesh = removeDegenerate(result.mesh);
    if (params.smoothPasses > 0)
        smoothLaplacian(result.mesh, params.smoothPasses, params.smoothLambda);

    return result;
}

} // namespace laserapp
