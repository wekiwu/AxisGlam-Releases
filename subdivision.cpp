// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "subdivision.h"

#include <QHash>
#include <QPair>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace laserapp {
namespace subdivision {

// ============================================================================
// Edge key helper — canonical pair (min, max) for undirected edge hashing
// ============================================================================

struct EdgeKey {
    int v0, v1;
    EdgeKey(int a, int b) : v0(qMin(a, b)), v1(qMax(a, b)) {}
    bool operator==(const EdgeKey &o) const { return v0 == o.v0 && v1 == o.v1; }
};

static inline size_t qHash(const EdgeKey &k, size_t seed = 0) {
    return ::qHash(quint64(k.v0) << 32 | quint64(k.v1), seed);
}

// ============================================================================
// Loop Subdivision — single iteration
// ============================================================================

/// Perform one iteration of Loop subdivision on a triangle mesh.
/// Algorithm:
///   1. For each edge, compute an edge point (weighted average of edge endpoints
///      and opposite vertices of adjacent triangles).
///   2. For each original vertex, compute an updated position using the Loop
///      stencil (weighted combination of the vertex and its one-ring neighbors).
///   3. Connect edge points and updated vertices to form 4 new triangles per
///      original triangle.
static TriangleMesh subdivideLoopOnce(const TriangleMesh &mesh) {
    const int nVerts = mesh.vertices.size();
    const int nTris = mesh.indices.size() / 3;

    // ── Build adjacency ──

    // For each edge, store the indices of the two opposite vertices
    // (one from each adjacent triangle). Boundary edges have only one.
    struct EdgeInfo {
        int edgeVertex = -1;        // Index of the new edge vertex
        int oppA = -1, oppB = -1;   // Opposite vertices in adjacent triangles
    };
    QHash<EdgeKey, EdgeInfo> edgeMap;
    edgeMap.reserve(nTris * 3);

    // Neighbor lists for vertex stencil
    QVector<QVector<int>> vertexNeighbors(nVerts);

    for (int t = 0; t < nTris; ++t) {
        int i0 = mesh.indices[t * 3 + 0];
        int i1 = mesh.indices[t * 3 + 1];
        int i2 = mesh.indices[t * 3 + 2];

        // Process each of the 3 edges of this triangle
        auto processEdge = [&](int a, int b, int opposite) {
            EdgeKey ek(a, b);
            auto it = edgeMap.find(ek);
            if (it == edgeMap.end()) {
                EdgeInfo info;
                info.oppA = opposite;
                edgeMap.insert(ek, info);
            } else {
                it->oppB = opposite;
            }
        };

        processEdge(i0, i1, i2);
        processEdge(i1, i2, i0);
        processEdge(i2, i0, i1);

        // Build neighbor lists (deduplicated later)
        auto addNeighbor = [&](int v, int n) {
            if (!vertexNeighbors[v].contains(n))
                vertexNeighbors[v].append(n);
        };
        addNeighbor(i0, i1); addNeighbor(i0, i2);
        addNeighbor(i1, i0); addNeighbor(i1, i2);
        addNeighbor(i2, i0); addNeighbor(i2, i1);
    }

    // ── Create edge vertices ──

    TriangleMesh result;
    result.vertices.resize(nVerts); // First nVerts slots are updated originals

    int nextEdgeVert = nVerts;
    for (auto it = edgeMap.begin(); it != edgeMap.end(); ++it) {
        const EdgeKey &ek = it.key();
        EdgeInfo &info = it.value();

        const QVector3D &p0 = mesh.vertices[ek.v0];
        const QVector3D &p1 = mesh.vertices[ek.v1];

        QVector3D edgePos;
        if (info.oppB >= 0) {
            // Interior edge: 3/8 * (v0 + v1) + 1/8 * (oppA + oppB)
            const QVector3D &oA = mesh.vertices[info.oppA];
            const QVector3D &oB = mesh.vertices[info.oppB];
            edgePos = (p0 + p1) * 0.375f + (oA + oB) * 0.125f;
        } else {
            // Boundary edge: midpoint
            edgePos = (p0 + p1) * 0.5f;
        }

        info.edgeVertex = nextEdgeVert++;
        result.vertices.append(edgePos);
    }

    // ── Update original vertices using Loop stencil ──

    for (int v = 0; v < nVerts; ++v) {
        const auto &neighbors = vertexNeighbors[v];
        int n = neighbors.size();

        if (n < 2) {
            // Isolated vertex or degenerate — keep position
            result.vertices[v] = mesh.vertices[v];
            continue;
        }

        // Check if boundary vertex (has any edge with only one adjacent face)
        bool isBoundary = false;
        for (int nb : neighbors) {
            EdgeKey ek(v, nb);
            auto it = edgeMap.find(ek);
            if (it != edgeMap.end() && it->oppB < 0) {
                isBoundary = true;
                break;
            }
        }

        if (isBoundary) {
            // Boundary vertex: average of two boundary neighbors and self
            // Find the two boundary neighbors
            QVector<int> boundaryNeighbors;
            for (int nb : neighbors) {
                EdgeKey ek(v, nb);
                auto it = edgeMap.find(ek);
                if (it != edgeMap.end() && it->oppB < 0) {
                    boundaryNeighbors.append(nb);
                }
            }
            if (boundaryNeighbors.size() == 2) {
                result.vertices[v] = mesh.vertices[v] * 0.75f +
                    (mesh.vertices[boundaryNeighbors[0]] + mesh.vertices[boundaryNeighbors[1]]) * 0.125f;
            } else {
                result.vertices[v] = mesh.vertices[v];
            }
        } else {
            // Interior vertex: Loop stencil
            // beta = (n == 3) ? 3/16 : 3/(8*n)
            float beta;
            if (n == 3) {
                beta = 3.0f / 16.0f;
            } else {
                beta = 3.0f / (8.0f * float(n));
            }

            QVector3D neighborSum(0, 0, 0);
            for (int nb : neighbors) {
                neighborSum += mesh.vertices[nb];
            }

            result.vertices[v] = mesh.vertices[v] * (1.0f - float(n) * beta) + neighborSum * beta;
        }
    }

    // ── Generate new triangles ──
    // Each original triangle (v0, v1, v2) becomes 4 triangles:
    //   (v0, e01, e20)
    //   (v1, e12, e01)
    //   (v2, e20, e12)
    //   (e01, e12, e20)   [center triangle]

    result.indices.reserve(nTris * 4 * 3);

    for (int t = 0; t < nTris; ++t) {
        int v0 = mesh.indices[t * 3 + 0];
        int v1 = mesh.indices[t * 3 + 1];
        int v2 = mesh.indices[t * 3 + 2];

        int e01 = edgeMap[EdgeKey(v0, v1)].edgeVertex;
        int e12 = edgeMap[EdgeKey(v1, v2)].edgeVertex;
        int e20 = edgeMap[EdgeKey(v2, v0)].edgeVertex;

        // Triangle 1: (v0, e01, e20)
        result.indices << v0 << e01 << e20;
        // Triangle 2: (v1, e12, e01)
        result.indices << v1 << e12 << e01;
        // Triangle 3: (v2, e20, e12)
        result.indices << v2 << e20 << e12;
        // Triangle 4 (center): (e01, e12, e20)
        result.indices << e01 << e12 << e20;
    }

    return result;
}

// ============================================================================
// Public API
// ============================================================================

TriangleMesh subdivideLoop(const TriangleMesh &mesh, int levels) {
    levels = qBound(0, levels, 6);
    if (levels == 0 || !mesh.isValid())
        return mesh;

    TriangleMesh current = mesh;
    for (int i = 0; i < levels; ++i) {
        current = subdivideLoopOnce(current);
    }
    return current;
}

// ============================================================================
// Smooth Normal Computation
// ============================================================================

QVector<QVector3D> computeSmoothNormals(const TriangleMesh &mesh) {
    QVector<QVector3D> normals(mesh.vertices.size(), QVector3D(0, 0, 0));

    for (int t = 0; t < mesh.indices.size(); t += 3) {
        int i0 = mesh.indices[t];
        int i1 = mesh.indices[t + 1];
        int i2 = mesh.indices[t + 2];

        const QVector3D &v0 = mesh.vertices[i0];
        const QVector3D &v1 = mesh.vertices[i1];
        const QVector3D &v2 = mesh.vertices[i2];

        QVector3D faceNormal = QVector3D::crossProduct(v1 - v0, v2 - v0).normalized();

        normals[i0] += faceNormal;
        normals[i1] += faceNormal;
        normals[i2] += faceNormal;
    }

    for (int i = 0; i < normals.size(); ++i) {
        normals[i].normalize();
    }

    return normals;
}

QVector<QVector3D> computeAreaWeightedNormals(const TriangleMesh &mesh) {
    QVector<QVector3D> normals(mesh.vertices.size(), QVector3D(0, 0, 0));

    for (int t = 0; t < mesh.indices.size(); t += 3) {
        int i0 = mesh.indices[t];
        int i1 = mesh.indices[t + 1];
        int i2 = mesh.indices[t + 2];

        const QVector3D &v0 = mesh.vertices[i0];
        const QVector3D &v1 = mesh.vertices[i1];
        const QVector3D &v2 = mesh.vertices[i2];

        // Cross product (not normalized) — its length is 2x triangle area
        QVector3D areaNormal = QVector3D::crossProduct(v1 - v0, v2 - v0);

        normals[i0] += areaNormal;
        normals[i1] += areaNormal;
        normals[i2] += areaNormal;
    }

    for (int i = 0; i < normals.size(); ++i) {
        float len = normals[i].length();
        if (len > 1e-8f)
            normals[i] /= len;
    }

    return normals;
}

} // namespace subdivision
} // namespace laserapp
