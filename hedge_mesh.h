// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QVector>
#include <QVector3D>
#include <QList>
#include <QPair>

namespace laserapp {

struct TriangleMesh; // forward

// ============================================================================
// Half-Edge Data Structures
// ============================================================================

/// Vertex in half-edge mesh.
struct HVertex {
    QVector3D position;
    int halfEdge = -1;  ///< Index of one outgoing half-edge
    bool selected = false;
};

/// Face in half-edge mesh (can be N-gon, not just triangle).
struct HFace {
    int halfEdge = -1;  ///< Index of one half-edge bounding this face
    QVector3D normal;
    bool selected = false;
};

/// Half-edge — directed edge. Each edge is represented by two half-edges.
struct HalfEdge {
    int vertex = -1;    ///< Vertex this half-edge points TO
    int face = -1;      ///< Face to the left (-1 = boundary)
    int next = -1;      ///< Next half-edge in face loop (CCW)
    int prev = -1;      ///< Previous half-edge in face loop
    int twin = -1;      ///< Opposite half-edge (-1 = boundary)
    bool selected = false;
};

// ============================================================================
// Half-Edge Mesh Class
// ============================================================================

/// Half-edge mesh supporting face-level editing (extrude, inset, subdivide, loop cut).
/// Use fromTriangleMesh() to build, edit, then toTriangleMesh() to convert back.
class HEdgeMesh {
public:
    HEdgeMesh() = default;

    // ── Construction ──
    static HEdgeMesh fromTriangleMesh(const TriangleMesh &mesh);
    TriangleMesh toTriangleMesh() const;

    // ── Accessors ──
    int vertexCount() const { return vertices_.size(); }
    int faceCount() const { return faces_.size(); }
    int halfEdgeCount() const { return halfEdges_.size(); }

    const HVertex &vertex(int i) const { return vertices_[i]; }
    HVertex &vertex(int i) { return vertices_[i]; }
    const HFace &face(int i) const { return faces_[i]; }
    HFace &face(int i) { return faces_[i]; }
    const HalfEdge &halfEdge(int i) const { return halfEdges_[i]; }

    // ── Face Queries ──
    QVector3D faceNormal(int faceIdx) const;
    QVector3D faceCentroid(int faceIdx) const;
    QVector<int> faceVertexIndices(int faceIdx) const;
    QVector<QVector3D> faceVertices(int faceIdx) const;
    int faceVertexCount(int faceIdx) const;

    // ── Selection ──
    void selectFace(int faceIdx, bool sel = true);
    void clearFaceSelection();
    QList<int> selectedFaces() const;
    bool isFaceSelected(int faceIdx) const;

    void selectVertex(int vertIdx, bool sel = true);
    void clearVertexSelection();
    QList<int> selectedVertices() const;
    bool isVertexSelected(int vertIdx) const;

    void selectEdge(int heIdx, bool sel = true);
    void clearEdgeSelection();
    QList<int> selectedEdges() const;
    bool isEdgeSelected(int heIdx) const;
    QList<int> connectedCoplanarFaces(int seedFaceIdx,
                                      float normalDotThreshold = 0.998f,
                                      float planeDistanceTolerance = 0.01f) const;

    // ── Editing Operations ──

    /// Extrude selected faces outward along their normals by `distance`.
    /// Creates side walls connecting original boundary to extruded faces.
    void extrudeFaces(const QList<int> &faceIndices, float distance);

    /// Inset a face by `amount` (shrinks face and creates surrounding ring of quads).
    void insetFace(int faceIdx, float amount);

    /// Subdivide a face into triangles from its centroid.
    void subdivideFace(int faceIdx);

    /// Insert a loop cut along the edge ring containing `edgeIdx` at `position` (0..1).
    void loopCut(int edgeIdx, float position = 0.5f);

    /// Trace the edge ring starting from `edgeIdx` and return the list of half-edge indices.
    /// Used for loop cut preview (visualize where the cut will go before committing).
    QVector<int> traceEdgeRing(int edgeIdx) const;

    /// Trace the edge loop starting from `edgeIdx` (follows edges sharing faces).
    /// Unlike traceEdgeRing (which crosses faces), this follows edges around a loop
    /// of connected edges — useful for Alt+Click edge loop selection.
    QVector<int> traceEdgeLoop(int edgeIdx) const;

    /// Bevel selected faces outward by `amount`, creating chamfered transition faces.
    void bevelFaces(const QList<int> &faceIndices, float amount);

    // ── Ray Picking ──

    /// Pick a face by ray intersection. Returns face index or -1.
    int pickFace(const QVector3D &rayOrigin, const QVector3D &rayDir) const;

    /// Pick a vertex by proximity. Returns vertex index or -1.
    int pickVertex(const QVector3D &rayOrigin, const QVector3D &rayDir,
                   float threshold = 3.0f) const;

    /// Pick an edge by proximity. Returns half-edge index or -1.
    int pickEdge(const QVector3D &rayOrigin, const QVector3D &rayDir,
                 float threshold = 2.0f) const;

    /// Get edge endpoints (returns the two vertex indices).
    QPair<int,int> edgeVertices(int heIdx) const;

private:
    int addVertex(const QVector3D &pos);
    int addHalfEdge();
    int addFace();
    void computeFaceNormal(int faceIdx);
    void computeAllNormals();
    void buildTwins();

    /// Fan-triangulate an N-gon face for conversion to triangle mesh.
    void triangulateFace(int faceIdx, QVector<int> &outIndices) const;

    QVector<HVertex> vertices_;
    QVector<HFace> faces_;
    QVector<HalfEdge> halfEdges_;
};

} // namespace laserapp
