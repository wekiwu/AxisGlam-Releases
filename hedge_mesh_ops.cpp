// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "hedge_mesh.h"
#include "mesh_import.h"

#include <QSet>
#include <QHash>
#include <QtMath>
#include <algorithm>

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
// Trace Edge Ring — returns half-edge indices forming the loop (for preview)
// ============================================================================

QVector<int> HEdgeMesh::traceEdgeRing(int edgeIdx) const {
    if (edgeIdx < 0 || edgeIdx >= halfEdges_.size()) return {};

    QVector<int> loopEdges;
    QSet<int> visitedFaces;
    int curEdge = edgeIdx;
    int safety = 0;

    do {
        loopEdges.append(curEdge);

        int twin = halfEdges_[curEdge].twin;
        if (twin < 0) break;

        int nextFace = halfEdges_[twin].face;
        if (nextFace < 0 || visitedFaces.contains(nextFace)) break;
        visitedFaces.insert(nextFace);

        // In a quad face: the continuing edge is "across" from twin
        int cont = halfEdges_[halfEdges_[twin].next].next;
        if (cont < 0) break;

        curEdge = cont;
        if (++safety > 10000) break;
    } while (curEdge != edgeIdx);

    return loopEdges;
}

// ============================================================================
// Loop Cut — splits faces along an edge loop
// ============================================================================

void HEdgeMesh::loopCut(int edgeIdx, float position) {
    if (edgeIdx < 0 || edgeIdx >= halfEdges_.size()) return;
    position = qBound(0.01f, position, 0.99f);

    // Follow the edge loop: for each quad face, split it with a new edge
    QVector<int> loopEdges;
    QSet<int> visitedFaces;
    int startEdge = edgeIdx;

    // Walk the edge loop
    int curEdge = startEdge;
    int safety = 0;
    do {
        loopEdges.append(curEdge);

        int twin = halfEdges_[curEdge].twin;
        if (twin < 0) break;

        int nextFace = halfEdges_[twin].face;
        if (nextFace < 0 || visitedFaces.contains(nextFace)) break;
        visitedFaces.insert(nextFace);

        // In a quad face: the continuing edge is "across" from twin
        int cont = halfEdges_[halfEdges_[twin].next].next;
        if (cont < 0) break;

        curEdge = cont;
        if (++safety > 10000) break;
    } while (curEdge != startEdge);

    if (loopEdges.isEmpty()) return;

    // For each edge in the loop, insert a midpoint vertex and track the split
    struct EdgeSplit {
        int edgeIdx;
        int midVertex;
        int twinIdx;
    };
    QVector<EdgeSplit> splits;

    for (int hei : loopEdges) {
        int v1 = halfEdges_[hei].vertex;
        int v0 = halfEdges_[halfEdges_[hei].prev].vertex;

        QVector3D mid = vertices_[v0].position * (1.0f - position) +
                        vertices_[v1].position * position;
        int midV = addVertex(mid);

        EdgeSplit es;
        es.edgeIdx = hei;
        es.midVertex = midV;
        es.twinIdx = halfEdges_[hei].twin;
        splits.append(es);
    }

    // For each face touched by the loop, also find the "opposite" edge's midpoint
    // and split the face into two by connecting two midpoints.
    QSet<int> splitFaces;
    for (const auto &es : splits) {
        int face = halfEdges_[es.edgeIdx].face;
        if (face >= 0) splitFaces.insert(face);
        if (es.twinIdx >= 0) {
            int twinFace = halfEdges_[es.twinIdx].face;
            if (twinFace >= 0) splitFaces.insert(twinFace);
        }
    }

    // Map: half-edge → midpoint for fast lookup
    QHash<int, int> edgeMidpoint;
    for (const auto &es : splits) {
        edgeMidpoint[es.edgeIdx] = es.midVertex;
        if (es.twinIdx >= 0) edgeMidpoint[es.twinIdx] = es.midVertex;
    }

    // For each face that has exactly 2 edges with midpoints, split it
    for (int fi : splitFaces) {
        if (fi < 0 || fi >= faces_.size()) continue;

        // Collect half-edges of this face that have midpoints
        QVector<int> splitHalfEdges;
        int start = faces_[fi].halfEdge;
        int he = start;
        do {
            if (edgeMidpoint.contains(he))
                splitHalfEdges.append(he);
            he = halfEdges_[he].next;
        } while (he != start);

        if (splitHalfEdges.size() != 2) continue;

        // We need to split this face into two by inserting midpoint vertices
        // Collect the full vertex loop of this face
        QVector<int> faceVerts;
        QVector<int> faceHalfEdges;
        he = start;
        do {
            faceVerts.append(halfEdges_[halfEdges_[he].prev].vertex);
            faceHalfEdges.append(he);
            he = halfEdges_[he].next;
        } while (he != start);

        if (faceVerts.size() < 3) continue;

        // Insert midpoints into the vertex sequence
        // Build new vertex list with midpoints inserted after the split edges
        QVector<int> newVerts;
        QSet<int> splitHeSet(splitHalfEdges.begin(), splitHalfEdges.end());
        for (int i = 0; i < faceHalfEdges.size(); ++i) {
            newVerts.append(halfEdges_[halfEdges_[faceHalfEdges[i]].prev].vertex);
            if (splitHeSet.contains(faceHalfEdges[i])) {
                newVerts.append(edgeMidpoint[faceHalfEdges[i]]);
            }
        }

        if (newVerts.size() < 4) continue;

        // Find the two midpoint positions in newVerts
        int mid1Pos = -1, mid2Pos = -1;
        for (int i = 0; i < newVerts.size(); ++i) {
            if (newVerts[i] == edgeMidpoint[splitHalfEdges[0]]) mid1Pos = i;
            if (newVerts[i] == edgeMidpoint[splitHalfEdges[1]]) mid2Pos = i;
        }

        if (mid1Pos < 0 || mid2Pos < 0 || mid1Pos == mid2Pos) continue;

        // Split newVerts into two faces at the midpoint positions
        QVector<int> face1Verts, face2Verts;
        int p = mid1Pos;
        while (true) {
            face1Verts.append(newVerts[p]);
            if (p == mid2Pos && face1Verts.size() > 1) break;
            p = (p + 1) % newVerts.size();
            if (face1Verts.size() > newVerts.size()) break;
        }
        p = mid2Pos;
        while (true) {
            face2Verts.append(newVerts[p]);
            if (p == mid1Pos && face2Verts.size() > 1) break;
            p = (p + 1) % newVerts.size();
            if (face2Verts.size() > newVerts.size()) break;
        }

        if (face1Verts.size() < 3 || face2Verts.size() < 3) continue;

        // Rebuild the original face with face1Verts
        auto buildFacePoly = [&](int faceIndex, const QVector<int> &verts) {
            QVector<int> hes;
            for (int i = 0; i < verts.size(); ++i) {
                hes.append(addHalfEdge());
            }
            for (int i = 0; i < verts.size(); ++i) {
                int nextI = (i + 1) % verts.size();
                int prevI = (i + verts.size() - 1) % verts.size();
                halfEdges_[hes[i]].vertex = verts[nextI];
                halfEdges_[hes[i]].face = faceIndex;
                halfEdges_[hes[i]].next = hes[nextI];
                halfEdges_[hes[i]].prev = hes[prevI];
            }
            faces_[faceIndex].halfEdge = hes[0];
        };

        // Reuse original face for face1
        buildFacePoly(fi, face1Verts);

        // Create new face for face2
        int newFi = addFace();
        buildFacePoly(newFi, face2Verts);
    }

    buildTwins();
    computeAllNormals();
}

// ============================================================================
// Bevel Faces — inset + extrude in a single operation
// ============================================================================

void HEdgeMesh::bevelFaces(const QList<int> &faceIndices, float amount) {
    if (faceIndices.isEmpty() || amount <= 0.0f) return;

    // Bevel = inset each face, then extrude the original boundary outward
    // Simplified approach: inset each selected face, creating the chamfer ring
    for (int fi : faceIndices) {
        if (fi < 0 || fi >= faces_.size()) continue;
        insetFace(fi, amount);
    }

    // The inset already creates the surrounding ring of quads (the bevel faces)
    // Now slightly extrude the inset faces to create the stepped bevel effect
    if (!faceIndices.isEmpty()) {
        extrudeFaces(faceIndices, amount * 0.1f);
    }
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

// ============================================================================
// Edge Loop Traversal — follows connected edges sharing vertices
// ============================================================================

QVector<int> HEdgeMesh::traceEdgeLoop(int edgeIdx) const {
    if (edgeIdx < 0 || edgeIdx >= halfEdges_.size()) return {};

    // An edge loop follows edges that share vertices by picking the "straightest"
    // continuation at each vertex. For quads, follow prev→twin at each end.
    // This walks along edges rather than across faces (which is traceEdgeRing).

    QVector<int> result;
    QSet<int> visited;

    // Normalize to canonical half-edge (lower index of pair)
    auto canonical = [this](int he) -> int {
        int tw = halfEdges_[he].twin;
        if (tw >= 0 && tw < he) return tw;
        return he;
    };

    // Walk in one direction from the starting edge
    auto walkLoop = [&](int startHe, bool forward) -> QVector<int> {
        QVector<int> path;
        int cur = startHe;
        int safety = 0;

        while (++safety < 10000) {
            int canon = canonical(cur);
            if (visited.contains(canon)) break;
            visited.insert(canon);
            path.append(cur);

            // Get the vertex we're walking toward
            const auto &he = halfEdges_[cur];
            int targetVertex = forward ? he.vertex : halfEdges_[he.prev >= 0 ? he.prev : cur].vertex;
            if (forward && he.prev >= 0) {
                // Target vertex = he.vertex (where the current half-edge points TO)
                targetVertex = he.vertex;
            } else if (!forward) {
                // We're walking backward: target vertex is the origin vertex
                // Origin = the vertex that the prev half-edge points TO... which is
                // the vertex that twin points FROM.
                if (he.twin >= 0) targetVertex = halfEdges_[he.twin].vertex;
                else if (he.prev >= 0) targetVertex = halfEdges_[he.prev].vertex;
                else break;
            }

            // At this vertex, find the best continuation edge.
            // For quad meshes, the continuation is: next→next→twin (the "across" edge at the vertex).
            // For general meshes, pick the edge most collinear with the current edge.

            int bestNext = -1;

            if (forward) {
                // Try quad continuation: he→next→twin gives the edge across, then next
                // Actually for edge loop: at the target vertex, continue via next->twin->next
                // which is: the edge on the opposite side of the face from where we came in
                int n = he.next;
                if (n >= 0) {
                    int nn = halfEdges_[n].next;
                    // Check if face is a quad (count edges)
                    int faceEdgeCount = 0;
                    int iter = he.next;
                    if (iter >= 0) {
                        int start = iter;
                        do {
                            faceEdgeCount++;
                            iter = halfEdges_[iter].next;
                        } while (iter != start && iter >= 0 && faceEdgeCount < 100);
                    }

                    if (faceEdgeCount == 3 && nn >= 0) {
                        // Triangle: take the exit edge (next→next)
                        int exitTwin = halfEdges_[nn].twin;
                        if (exitTwin >= 0) bestNext = exitTwin;
                    } else if (faceEdgeCount == 4 && nn >= 0) {
                        // Quad: skip one more to get the opposite edge
                        int nnn = halfEdges_[nn].next;
                        if (nnn >= 0) {
                            int exitTwin = halfEdges_[nnn].twin;
                            if (exitTwin >= 0 && !visited.contains(canonical(exitTwin)))
                                bestNext = exitTwin;
                        }
                    }
                }
            } else {
                // Walking backward: use twin→prev→prev→twin pattern
                int tw = he.twin;
                if (tw >= 0) {
                    int p = halfEdges_[tw].prev;
                    if (p >= 0) {
                        int faceEdgeCount = 0;
                        int iter = halfEdges_[tw].next;
                        if (iter >= 0) {
                            int start = iter;
                            do {
                                faceEdgeCount++;
                                iter = halfEdges_[iter].next;
                            } while (iter != start && iter >= 0 && faceEdgeCount < 100);
                        }

                        if (faceEdgeCount == 3) {
                            int pp = halfEdges_[p].prev;
                            if (pp >= 0 && !visited.contains(canonical(pp)))
                                bestNext = pp;
                        } else if (faceEdgeCount == 4) {
                            int pp = halfEdges_[p].prev;
                            if (pp >= 0) {
                                int ppp = halfEdges_[pp].prev;
                                if (ppp >= 0 && !visited.contains(canonical(ppp)))
                                    bestNext = ppp;
                            }
                        }
                    }
                }
            }

            if (bestNext < 0) break;
            cur = bestNext;
        }

        return path;
    };

    // Walk forward from the starting edge
    QVector<int> forward = walkLoop(edgeIdx, true);

    // Walk backward
    QVector<int> backward = walkLoop(edgeIdx, false);

    // Combine: backward (reversed, excluding first which is edgeIdx) + forward
    result.reserve(forward.size() + backward.size());
    for (int i = backward.size() - 1; i > 0; --i)
        result.append(backward[i]);
    result.append(forward);

    return result;
}

} // namespace laserapp
