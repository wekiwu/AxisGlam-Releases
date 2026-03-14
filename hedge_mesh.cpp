// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "hedge_mesh.h"
#include "mesh_import.h"

#include <QHash>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ============================================================================
// Construction from TriangleMesh
// ============================================================================

HEdgeMesh HEdgeMesh::fromTriangleMesh(const TriangleMesh &mesh) {
    HEdgeMesh hm;
    if (!mesh.isValid()) return hm;

    // Copy vertices
    hm.vertices_.resize(mesh.vertices.size());
    for (int i = 0; i < mesh.vertices.size(); ++i) {
        hm.vertices_[i].position = mesh.vertices[i];
        hm.vertices_[i].halfEdge = -1;
    }

    // Map from directed edge (v0→v1) to half-edge index for twin matching
    QHash<quint64, int> edgeMap;
    auto edgeKey = [](int v0, int v1) -> quint64 {
        return (quint64(v0) << 32) | quint64(v1);
    };

    // Create faces and half-edges
    int triCount = mesh.indices.size() / 3;
    for (int t = 0; t < triCount; ++t) {
        int vi[3] = {
            mesh.indices[t * 3],
            mesh.indices[t * 3 + 1],
            mesh.indices[t * 3 + 2]
        };

        int fi = hm.addFace();
        int heStart = hm.halfEdges_.size();

        // Create 3 half-edges for this triangle
        for (int e = 0; e < 3; ++e) {
            int hei = hm.addHalfEdge();
            auto &he = hm.halfEdges_[hei];
            he.vertex = vi[(e + 1) % 3]; // points TO next vertex
            he.face = fi;
        }

        // Link next/prev within face loop
        for (int e = 0; e < 3; ++e) {
            hm.halfEdges_[heStart + e].next = heStart + (e + 1) % 3;
            hm.halfEdges_[heStart + e].prev = heStart + (e + 2) % 3;
        }

        hm.faces_[fi].halfEdge = heStart;

        // Set vertex outgoing half-edge
        for (int e = 0; e < 3; ++e) {
            int fromV = vi[e];
            if (hm.vertices_[fromV].halfEdge < 0) {
                hm.vertices_[fromV].halfEdge = heStart + e;
            }
        }

        // Register edges for twin matching
        for (int e = 0; e < 3; ++e) {
            int fromV = vi[e];
            int toV = vi[(e + 1) % 3];
            edgeMap.insert(edgeKey(fromV, toV), heStart + e);
        }
    }

    // Match twins
    for (auto it = edgeMap.constBegin(); it != edgeMap.constEnd(); ++it) {
        int hei = it.value();
        auto &he = hm.halfEdges_[hei];
        if (he.twin >= 0) continue;

        // The twin of edge(v0→v1) is edge(v1→v0)
        int toV = he.vertex;
        int prevHe = he.prev;
        int fromV = hm.halfEdges_[prevHe].vertex;
        // Actually fromV is the vertex that the prev half-edge points to,
        // which is the same as the origin of the current half-edge.
        // Wait, let me reconsider. For half-edge e in face [v0,v1,v2]:
        // he[0]: v0→v1, he.vertex = v1
        // he[1]: v1→v2, he.vertex = v2
        // he[2]: v2→v0, he.vertex = v0
        // So the origin of he[i] is he[i].prev->vertex
        // But we stored fromV = vi[e] in the edge key already.
        // Let me look up the key properly.

        // We need origin of this half-edge. Origin = prev's target = halfEdges_[prev].vertex
        // Wait, actually for he[0] pointing TO v1:
        //   prev is he[2] which points TO v0
        //   So origin of he[0] is v0. Correct.
        int originV = hm.halfEdges_[he.prev].vertex;
        quint64 twinKey = edgeKey(toV, originV);
        auto twinIt = edgeMap.find(twinKey);
        if (twinIt != edgeMap.end()) {
            int twinIdx = twinIt.value();
            he.twin = twinIdx;
            hm.halfEdges_[twinIdx].twin = hei;
        }
    }

    hm.computeAllNormals();
    return hm;
}

// ============================================================================
// Conversion to TriangleMesh
// ============================================================================

TriangleMesh HEdgeMesh::toTriangleMesh() const {
    TriangleMesh result;
    result.vertices.resize(vertices_.size());
    for (int i = 0; i < vertices_.size(); ++i) {
        result.vertices[i] = vertices_[i].position;
    }

    // Triangulate all faces
    for (int fi = 0; fi < faces_.size(); ++fi) {
        triangulateFace(fi, result.indices);
    }

    return result;
}

void HEdgeMesh::triangulateFace(int faceIdx, QVector<int> &outIndices) const {
    auto verts = faceVertexIndices(faceIdx);
    if (verts.size() < 3) return;

    // Fan triangulation from first vertex
    for (int i = 1; i < verts.size() - 1; ++i) {
        outIndices.append(verts[0]);
        outIndices.append(verts[i]);
        outIndices.append(verts[i + 1]);
    }
}

// ============================================================================
// Accessors / Helpers
// ============================================================================

int HEdgeMesh::addVertex(const QVector3D &pos) {
    HVertex v;
    v.position = pos;
    v.halfEdge = -1;
    vertices_.append(v);
    return vertices_.size() - 1;
}

int HEdgeMesh::addHalfEdge() {
    halfEdges_.append(HalfEdge());
    return halfEdges_.size() - 1;
}

int HEdgeMesh::addFace() {
    faces_.append(HFace());
    return faces_.size() - 1;
}

QVector<int> HEdgeMesh::faceVertexIndices(int faceIdx) const {
    QVector<int> result;
    if (faceIdx < 0 || faceIdx >= faces_.size()) return result;
    int start = faces_[faceIdx].halfEdge;
    if (start < 0) return result;

    int he = start;
    int safety = 0;
    do {
        result.append(halfEdges_[he].vertex);
        he = halfEdges_[he].next;
        if (++safety > 1000) break; // guard against infinite loops
    } while (he != start);

    return result;
}

QVector<QVector3D> HEdgeMesh::faceVertices(int faceIdx) const {
    QVector<QVector3D> result;
    auto indices = faceVertexIndices(faceIdx);
    result.reserve(indices.size());
    for (int vi : indices) {
        result.append(vertices_[vi].position);
    }
    return result;
}

int HEdgeMesh::faceVertexCount(int faceIdx) const {
    if (faceIdx < 0 || faceIdx >= faces_.size()) return 0;
    int start = faces_[faceIdx].halfEdge;
    if (start < 0) return 0;
    int count = 0;
    int he = start;
    do {
        ++count;
        he = halfEdges_[he].next;
    } while (he != start && count < 1000);
    return count;
}

QVector3D HEdgeMesh::faceNormal(int faceIdx) const {
    if (faceIdx < 0 || faceIdx >= faces_.size()) return QVector3D(0, 0, 1);
    return faces_[faceIdx].normal;
}

QVector3D HEdgeMesh::faceCentroid(int faceIdx) const {
    auto verts = faceVertices(faceIdx);
    if (verts.isEmpty()) return QVector3D();
    QVector3D sum;
    for (const auto &v : verts) sum += v;
    return sum / float(verts.size());
}

void HEdgeMesh::computeFaceNormal(int faceIdx) {
    auto verts = faceVertices(faceIdx);
    if (verts.size() < 3) {
        faces_[faceIdx].normal = QVector3D(0, 0, 1);
        return;
    }
    // Newell's method for N-gon normal
    QVector3D normal;
    for (int i = 0; i < verts.size(); ++i) {
        const auto &cur = verts[i];
        const auto &nxt = verts[(i + 1) % verts.size()];
        normal.setX(normal.x() + (cur.y() - nxt.y()) * (cur.z() + nxt.z()));
        normal.setY(normal.y() + (cur.z() - nxt.z()) * (cur.x() + nxt.x()));
        normal.setZ(normal.z() + (cur.x() - nxt.x()) * (cur.y() + nxt.y()));
    }
    float len = normal.length();
    faces_[faceIdx].normal = (len > 1e-8f) ? (normal / len) : QVector3D(0, 0, 1);
}

void HEdgeMesh::computeAllNormals() {
    for (int i = 0; i < faces_.size(); ++i) {
        computeFaceNormal(i);
    }
}

// ============================================================================
// Selection
// ============================================================================

void HEdgeMesh::selectFace(int faceIdx, bool sel) {
    if (faceIdx >= 0 && faceIdx < faces_.size())
        faces_[faceIdx].selected = sel;
}

void HEdgeMesh::clearFaceSelection() {
    for (auto &f : faces_) f.selected = false;
}

QList<int> HEdgeMesh::selectedFaces() const {
    QList<int> result;
    for (int i = 0; i < faces_.size(); ++i) {
        if (faces_[i].selected) result.append(i);
    }
    return result;
}

bool HEdgeMesh::isFaceSelected(int faceIdx) const {
    return faceIdx >= 0 && faceIdx < faces_.size() && faces_[faceIdx].selected;
}

// ── Vertex Selection ──

void HEdgeMesh::selectVertex(int vertIdx, bool sel) {
    if (vertIdx >= 0 && vertIdx < vertices_.size())
        vertices_[vertIdx].selected = sel;
}

void HEdgeMesh::clearVertexSelection() {
    for (auto &v : vertices_) v.selected = false;
}

QList<int> HEdgeMesh::selectedVertices() const {
    QList<int> result;
    for (int i = 0; i < vertices_.size(); ++i) {
        if (vertices_[i].selected) result.append(i);
    }
    return result;
}

bool HEdgeMesh::isVertexSelected(int vertIdx) const {
    return vertIdx >= 0 && vertIdx < vertices_.size() && vertices_[vertIdx].selected;
}

// ── Edge Selection ──

void HEdgeMesh::selectEdge(int heIdx, bool sel) {
    if (heIdx >= 0 && heIdx < halfEdges_.size()) {
        halfEdges_[heIdx].selected = sel;
        // Also select twin so both directions are marked
        int tw = halfEdges_[heIdx].twin;
        if (tw >= 0 && tw < halfEdges_.size())
            halfEdges_[tw].selected = sel;
    }
}

void HEdgeMesh::clearEdgeSelection() {
    for (auto &he : halfEdges_) he.selected = false;
}

QList<int> HEdgeMesh::selectedEdges() const {
    QList<int> result;
    for (int i = 0; i < halfEdges_.size(); ++i) {
        if (!halfEdges_[i].selected) continue;
        // Only include canonical direction (lower index)
        int tw = halfEdges_[i].twin;
        if (tw >= 0 && tw < i) continue;
        result.append(i);
    }
    return result;
}

bool HEdgeMesh::isEdgeSelected(int heIdx) const {
    return heIdx >= 0 && heIdx < halfEdges_.size() && halfEdges_[heIdx].selected;
}

QPair<int,int> HEdgeMesh::edgeVertices(int heIdx) const {
    if (heIdx < 0 || heIdx >= halfEdges_.size()) return {-1, -1};
    const auto &he = halfEdges_[heIdx];
    int v1 = he.vertex;
    int v0 = (he.prev >= 0 && he.prev < halfEdges_.size())
             ? halfEdges_[he.prev].vertex : -1;
    return {v0, v1};
}

QList<int> HEdgeMesh::connectedCoplanarFaces(int seedFaceIdx,
                                             float normalDotThreshold,
                                             float planeDistanceTolerance) const {
    QList<int> result;
    if (seedFaceIdx < 0 || seedFaceIdx >= faces_.size()) return result;

    const QVector3D seedNormal = faceNormal(seedFaceIdx);
    if (seedNormal.lengthSquared() < 1e-8f) {
        result.append(seedFaceIdx);
        return result;
    }

    const QVector3D seedCentroid = faceCentroid(seedFaceIdx);
    const float seedPlane = QVector3D::dotProduct(seedNormal, seedCentroid);

    QVector<bool> visited(faces_.size(), false);
    QVector<int> stack;
    stack.append(seedFaceIdx);

    while (!stack.isEmpty()) {
        const int fi = stack.takeLast();
        if (fi < 0 || fi >= faces_.size() || visited[fi]) continue;
        visited[fi] = true;

        const QVector3D n = faceNormal(fi);
        if (QVector3D::dotProduct(seedNormal, n) < normalDotThreshold) continue;

        const QVector3D c = faceCentroid(fi);
        if (std::fabs(QVector3D::dotProduct(seedNormal, c) - seedPlane) > planeDistanceTolerance) continue;

        result.append(fi);

        int start = faces_[fi].halfEdge;
        if (start < 0 || start >= halfEdges_.size()) continue;

        int he = start;
        do {
            const int twin = halfEdges_[he].twin;
            if (twin >= 0 && twin < halfEdges_.size()) {
                const int neighborFace = halfEdges_[twin].face;
                if (neighborFace >= 0 && neighborFace < faces_.size() && !visited[neighborFace]) {
                    stack.append(neighborFace);
                }
            }
            he = halfEdges_[he].next;
        } while (he != start && he >= 0 && he < halfEdges_.size());
    }

    if (result.isEmpty()) {
        result.append(seedFaceIdx);
    }
    return result;
}

// ============================================================================
// Ray-Triangle Picking
// ============================================================================

static bool rayTriangleIntersect(const QVector3D &orig, const QVector3D &dir,
                                  const QVector3D &v0, const QVector3D &v1,
                                  const QVector3D &v2, float &t) {
    const float EPSILON = 1e-7f;
    QVector3D e1 = v1 - v0;
    QVector3D e2 = v2 - v0;
    QVector3D h = QVector3D::crossProduct(dir, e2);
    float a = QVector3D::dotProduct(e1, h);
    if (std::fabs(a) < EPSILON) return false;

    float f = 1.0f / a;
    QVector3D s = orig - v0;
    float u = f * QVector3D::dotProduct(s, h);
    if (u < 0.0f || u > 1.0f) return false;

    QVector3D q = QVector3D::crossProduct(s, e1);
    float v = f * QVector3D::dotProduct(dir, q);
    if (v < 0.0f || u + v > 1.0f) return false;

    t = f * QVector3D::dotProduct(e2, q);
    return t > EPSILON;
}

int HEdgeMesh::pickFace(const QVector3D &rayOrigin, const QVector3D &rayDir) const {
    int bestFace = -1;
    float bestT = std::numeric_limits<float>::max();

    for (int fi = 0; fi < faces_.size(); ++fi) {
        auto verts = faceVertices(fi);
        if (verts.size() < 3) continue;

        // Fan-triangulate and test each triangle
        for (int i = 1; i < verts.size() - 1; ++i) {
            float t;
            if (rayTriangleIntersect(rayOrigin, rayDir, verts[0], verts[i], verts[i + 1], t)) {
                if (t < bestT) {
                    bestT = t;
                    bestFace = fi;
                }
            }
        }
    }

    return bestFace;
}

int HEdgeMesh::pickVertex(const QVector3D &rayOrigin, const QVector3D &rayDir,
                            float threshold) const {
    int bestVert = -1;
    float bestDist = std::numeric_limits<float>::max();

    for (int vi = 0; vi < vertices_.size(); ++vi) {
        const QVector3D &p = vertices_[vi].position;
        // Distance from point to ray: |cross(p - origin, dir)| / |dir|
        QVector3D op = p - rayOrigin;
        float proj = QVector3D::dotProduct(op, rayDir);
        if (proj < 0.0f) continue; // behind camera
        QVector3D closest = rayOrigin + rayDir * proj;
        float dist = (p - closest).length();
        if (dist < threshold && dist < bestDist) {
            bestDist = dist;
            bestVert = vi;
        }
    }

    return bestVert;
}

int HEdgeMesh::pickEdge(const QVector3D &rayOrigin, const QVector3D &rayDir,
                          float threshold) const {
    int bestEdge = -1;
    float bestDist = std::numeric_limits<float>::max();

    for (int hei = 0; hei < halfEdges_.size(); ++hei) {
        const auto &he = halfEdges_[hei];
        if (he.twin >= 0 && he.twin < hei) continue; // only test each edge once

        int v0 = halfEdges_[he.prev].vertex;
        int v1 = he.vertex;
        if (v0 < 0 || v1 < 0 || v0 >= vertices_.size() || v1 >= vertices_.size()) continue;

        QVector3D a = vertices_[v0].position;
        QVector3D b = vertices_[v1].position;
        QVector3D ab = b - a;
        QVector3D ao = rayOrigin - a;

        // Closest point between ray and line segment
        float abab = QVector3D::dotProduct(ab, ab);
        if (abab < 1e-10f) continue;

        QVector3D n = QVector3D::crossProduct(ab, rayDir);
        float nLen2 = QVector3D::dotProduct(n, n);
        if (nLen2 < 1e-10f) continue;

        float dist = std::fabs(QVector3D::dotProduct(ao, n)) / std::sqrt(nLen2);
        if (dist < bestDist) {
            bestDist = dist;
            bestEdge = hei;
        }
    }

    return (bestDist < threshold) ? bestEdge : -1;
}

} // namespace laserapp
