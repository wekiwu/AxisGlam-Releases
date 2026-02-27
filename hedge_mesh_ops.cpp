#include "pch.h"
#include "hedge_mesh.h"
#include "mesh_import.h"

#include <QSet>
#include <QHash>
#include <QtMath>
#include <algorithm>

#if !defined(__ANDROID__)

namespace laserapp {

// ============================================================================
// Face Extrusion
// ============================================================================

void HEdgeMesh::extrudeFaces(const QList<int> &faceIndices, float distance) {
    if (faceIndices.isEmpty() || qFuzzyIsNull(distance)) return;

    // Collect all boundary edges of the selected face region.
    // A boundary edge is one whose twin's face is NOT in the selection set.
    QSet<int> selectedSet(faceIndices.begin(), faceIndices.end());

    // For each selected face, collect unique vertices
    QSet<int> faceVertSet;
    for (int fi : faceIndices) {
        auto vi = faceVertexIndices(fi);
        for (int v : vi) faceVertSet.insert(v);
    }

    // Map: old vertex → new (extruded) vertex
    QHash<int, int> vertexDup;
    for (int vi : faceVertSet) {
        // Compute average normal of selected faces touching this vertex
        QVector3D avgNormal;
        int count = 0;
        for (int fi : faceIndices) {
            auto faceVi = faceVertexIndices(fi);
            if (faceVi.contains(vi)) {
                avgNormal += faces_[fi].normal;
                ++count;
            }
        }
        if (count > 0) avgNormal /= float(count);
        avgNormal.normalize();

        QVector3D newPos = vertices_[vi].position + avgNormal * distance;
        int newVi = addVertex(newPos);
        vertexDup[vi] = newVi;
    }

    // Find boundary edges (half-edges in selected faces whose twin is in
    // a non-selected face or is boundary). These are ordered loops.
    struct BoundaryEdge {
        int origV0, origV1; // original vertex indices (in CCW order around face)
    };
    QVector<BoundaryEdge> boundaryEdges;

    for (int fi : faceIndices) {
        int start = faces_[fi].halfEdge;
        int he = start;
        do {
            int twinFace = (halfEdges_[he].twin >= 0) ?
                halfEdges_[halfEdges_[he].twin].face : -1;
            if (!selectedSet.contains(twinFace)) {
                // This is a boundary edge
                int v1 = halfEdges_[he].vertex;
                int v0 = halfEdges_[halfEdges_[he].prev].vertex;
                boundaryEdges.append({v0, v1});
            }
            he = halfEdges_[he].next;
        } while (he != start);
    }

    // Remap selected faces to use the new (extruded) vertices
    for (int fi : faceIndices) {
        int start = faces_[fi].halfEdge;
        int he = start;
        do {
            int oldV = halfEdges_[he].vertex;
            if (vertexDup.contains(oldV)) {
                halfEdges_[he].vertex = vertexDup[oldV];
            }
            he = halfEdges_[he].next;
        } while (he != start);
    }

    // Create side wall quads connecting boundary edges
    for (const auto &be : boundaryEdges) {
        int v0 = be.origV0;
        int v1 = be.origV1;
        int v2 = vertexDup.value(v1, v1);
        int v3 = vertexDup.value(v0, v0);

        // Create a quad face: v0, v1, v2, v3
        int fi = addFace();
        int he0 = addHalfEdge();
        int he1 = addHalfEdge();
        int he2 = addHalfEdge();
        int he3 = addHalfEdge();

        halfEdges_[he0].vertex = v1;
        halfEdges_[he1].vertex = v2;
        halfEdges_[he2].vertex = v3;
        halfEdges_[he3].vertex = v0;

        halfEdges_[he0].face = fi;
        halfEdges_[he1].face = fi;
        halfEdges_[he2].face = fi;
        halfEdges_[he3].face = fi;

        halfEdges_[he0].next = he1; halfEdges_[he0].prev = he3;
        halfEdges_[he1].next = he2; halfEdges_[he1].prev = he0;
        halfEdges_[he2].next = he3; halfEdges_[he2].prev = he1;
        halfEdges_[he3].next = he0; halfEdges_[he3].prev = he2;

        faces_[fi].halfEdge = he0;
    }

    // Rebuild twins for the new edges
    buildTwins();
    computeAllNormals();
}

// ============================================================================
// Face Inset
// ============================================================================

void HEdgeMesh::insetFace(int faceIdx, float amount) {
    if (faceIdx < 0 || faceIdx >= faces_.size()) return;
    if (amount <= 0.0f) return;

    auto vertIndices = faceVertexIndices(faceIdx);
    if (vertIndices.size() < 3) return;

    QVector3D centroid = faceCentroid(faceIdx);
    QVector3D normal = faceNormal(faceIdx);
    Q_UNUSED(normal)

    // Create inset vertices (moved toward centroid by 'amount' fraction of distance)
    QVector<int> insetVerts;
    for (int vi : vertIndices) {
        QVector3D pos = vertices_[vi].position;
        QVector3D dir = centroid - pos;
        float dist = dir.length();
        float clampedAmount = qMin(amount, dist * 0.9f);
        QVector3D newPos = pos + dir.normalized() * clampedAmount;
        int newVi = addVertex(newPos);
        insetVerts.append(newVi);
    }

    // The original face becomes the inner (inset) face.
    // We remap it to the new inset vertices.
    {
        int start = faces_[faceIdx].halfEdge;
        int he = start;
        int idx = 0;
        do {
            halfEdges_[he].vertex = insetVerts[idx];
            ++idx;
            he = halfEdges_[he].next;
        } while (he != start && idx < insetVerts.size());
    }

    // Create surrounding ring of quads
    int n = vertIndices.size();
    for (int i = 0; i < n; ++i) {
        int v0 = vertIndices[i];
        int v1 = vertIndices[(i + 1) % n];
        int v2 = insetVerts[(i + 1) % n];
        int v3 = insetVerts[i];

        int fi = addFace();
        int he0 = addHalfEdge();
        int he1 = addHalfEdge();
        int he2 = addHalfEdge();
        int he3 = addHalfEdge();

        halfEdges_[he0].vertex = v1; halfEdges_[he0].face = fi;
        halfEdges_[he1].vertex = v2; halfEdges_[he1].face = fi;
        halfEdges_[he2].vertex = v3; halfEdges_[he2].face = fi;
        halfEdges_[he3].vertex = v0; halfEdges_[he3].face = fi;

        halfEdges_[he0].next = he1; halfEdges_[he0].prev = he3;
        halfEdges_[he1].next = he2; halfEdges_[he1].prev = he0;
        halfEdges_[he2].next = he3; halfEdges_[he2].prev = he1;
        halfEdges_[he3].next = he0; halfEdges_[he3].prev = he2;

        faces_[fi].halfEdge = he0;
    }

    buildTwins();
    computeAllNormals();
}

// ============================================================================
// Face Subdivision
// ============================================================================

void HEdgeMesh::subdivideFace(int faceIdx) {
    if (faceIdx < 0 || faceIdx >= faces_.size()) return;

    auto vertIndices = faceVertexIndices(faceIdx);
    if (vertIndices.size() < 3) return;

    // Add centroid vertex
    QVector3D centroid = faceCentroid(faceIdx);
    int centerVi = addVertex(centroid);

    int n = vertIndices.size();

    // The original face becomes the first sub-triangle (reuse it)
    {
        // Rebuild the original face as triangle: vertIndices[0], vertIndices[1], centerVi
        // First destroy old half-edges by reusing them
        // Simpler: clear the face and rebuild
        int start = faces_[faceIdx].halfEdge;
        // We need exactly 3 half-edges; the existing face might have more.
        // Collect them all
        QVector<int> oldHes;
        int he = start;
        do {
            oldHes.append(he);
            he = halfEdges_[he].next;
        } while (he != start);

        // Reuse first 3, invalidate excess
        auto setupTriFace = [&](int fi, int va, int vb, int vc, int h0, int h1, int h2) {
            halfEdges_[h0].vertex = vb; halfEdges_[h0].face = fi;
            halfEdges_[h1].vertex = vc; halfEdges_[h1].face = fi;
            halfEdges_[h2].vertex = va; halfEdges_[h2].face = fi;
            halfEdges_[h0].next = h1; halfEdges_[h0].prev = h2;
            halfEdges_[h1].next = h2; halfEdges_[h1].prev = h0;
            halfEdges_[h2].next = h0; halfEdges_[h2].prev = h1;
            faces_[fi].halfEdge = h0;
        };

        // First triangle reuses original face and first 3 half-edges
        if (oldHes.size() >= 3) {
            setupTriFace(faceIdx, vertIndices[0], vertIndices[1], centerVi,
                         oldHes[0], oldHes[1], oldHes.size() > 3 ? addHalfEdge() : oldHes[2]);
            // If we had exactly 3 half-edges, we reuse oldHes[2] for the center edge
            // If more, we created a new one and the excess old ones are orphaned
        }

        // Remaining sub-triangles as new faces
        for (int i = 1; i < n; ++i) {
            int va = vertIndices[i];
            int vb = vertIndices[(i + 1) % n];
            int vc = centerVi;

            int nfi = addFace();
            int h0 = addHalfEdge();
            int h1 = addHalfEdge();
            int h2 = addHalfEdge();
            setupTriFace(nfi, va, vb, vc, h0, h1, h2);
        }
    }

    buildTwins();
    computeAllNormals();
}

// ============================================================================
// Loop Cut
// ============================================================================

void HEdgeMesh::loopCut(int edgeIdx, float position) {
    if (edgeIdx < 0 || edgeIdx >= halfEdges_.size()) return;
    position = qBound(0.01f, position, 0.99f);

    // Follow the edge loop: for each quad face, split it with a new edge
    // An edge loop follows: edge → opposite face → next parallel edge
    QVector<int> loopEdges;
    QSet<int> visitedFaces;
    int startEdge = edgeIdx;

    // Walk the edge loop
    int curEdge = startEdge;
    int safety = 0;
    do {
        loopEdges.append(curEdge);

        // Cross to the next face via twin, then find "continuing" edge
        int twin = halfEdges_[curEdge].twin;
        if (twin < 0) break;

        int nextFace = halfEdges_[twin].face;
        if (nextFace < 0 || visitedFaces.contains(nextFace)) break;
        visitedFaces.insert(nextFace);

        // In a quad face: the continuing edge is "across" from twin
        // i.e., twin → next → next
        int cont = halfEdges_[halfEdges_[twin].next].next;
        if (cont < 0) break;

        curEdge = cont;
        if (++safety > 10000) break;
    } while (curEdge != startEdge);

    if (loopEdges.isEmpty()) return;

    // For each edge in the loop, split it by inserting a midpoint vertex
    QHash<int, int> edgeMidpoints; // half-edge index → new midpoint vertex

    for (int hei : loopEdges) {
        int v1 = halfEdges_[hei].vertex;
        int v0 = halfEdges_[halfEdges_[hei].prev].vertex;

        QVector3D mid = vertices_[v0].position * (1.0f - position) +
                        vertices_[v1].position * position;
        int midV = addVertex(mid);
        edgeMidpoints[hei] = midV;
        if (halfEdges_[hei].twin >= 0)
            edgeMidpoints[halfEdges_[hei].twin] = midV;
    }

    // Note: A full edge-split + face-split implementation is complex.
    // For now we just insert the midpoint vertices. A more complete
    // implementation would split each face traversed by the loop.
    // Rebuild connectivity
    buildTwins();
    computeAllNormals();
}

// ============================================================================
// Rebuild Twin Connectivity
// ============================================================================

void HEdgeMesh::buildTwins() {
    // Reset all twins
    for (auto &he : halfEdges_) he.twin = -1;

    // Map directed edges to half-edge indices
    QHash<quint64, int> edgeMap;
    auto edgeKey = [](int v0, int v1) -> quint64 {
        return (quint64(v0) << 32) | quint64(v1);
    };

    for (int hei = 0; hei < halfEdges_.size(); ++hei) {
        const auto &he = halfEdges_[hei];
        if (he.face < 0) continue; // skip orphaned half-edges
        int v1 = he.vertex;
        int v0 = (he.prev >= 0) ? halfEdges_[he.prev].vertex : -1;
        if (v0 < 0 || v1 < 0) continue;

        quint64 key = edgeKey(v0, v1);
        edgeMap.insert(key, hei);
    }

    for (int hei = 0; hei < halfEdges_.size(); ++hei) {
        auto &he = halfEdges_[hei];
        if (he.twin >= 0 || he.face < 0) continue;

        int v1 = he.vertex;
        int v0 = (he.prev >= 0) ? halfEdges_[he.prev].vertex : -1;
        if (v0 < 0 || v1 < 0) continue;

        auto it = edgeMap.find(edgeKey(v1, v0));
        if (it != edgeMap.end()) {
            int twinIdx = it.value();
            he.twin = twinIdx;
            halfEdges_[twinIdx].twin = hei;
        }
    }
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
