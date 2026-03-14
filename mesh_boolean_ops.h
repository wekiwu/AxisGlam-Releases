// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QVector>
#include <QVector3D>

namespace laserapp {

struct TriangleMesh;

/// 3D Constructive Solid Geometry (CSG) boolean operations.
/// Uses BSP tree decomposition for robust mesh-to-mesh operations.
namespace mesh_boolean {

enum class Operation { Union, Subtract, Intersect };

/// Perform a CSG boolean operation on two triangle meshes.
/// @param meshA  The first operand (kept for Union/Intersect, subtracted-from for Subtract).
/// @param meshB  The second operand.
/// @param op     The boolean operation type.
/// @return       Result mesh. Returns meshA unchanged on failure.
TriangleMesh compute(const TriangleMesh &meshA,
                     const TriangleMesh &meshB,
                     Operation op);

// ═══════════════════════════════════════════════════════════════
//  BSP Tree Node (internal implementation exposed for testing)
// ═══════════════════════════════════════════════════════════════

struct Plane {
    QVector3D normal;
    float d = 0.0f; ///< ax + by + cz + d = 0

    Plane() = default;
    Plane(const QVector3D &n, float dist) : normal(n), d(dist) {}

    /// Build plane from three points.
    static Plane fromTriangle(const QVector3D &a, const QVector3D &b,
                               const QVector3D &c);

    /// Classify a point relative to plane.
    enum Side { Front, Back, Coplanar, Spanning };
    Side classifyPoint(const QVector3D &pt, float epsilon = 1e-5f) const;
};

struct BspTriangle {
    QVector3D v0, v1, v2;
    BspTriangle() = default;
    BspTriangle(const QVector3D &a, const QVector3D &b, const QVector3D &c)
        : v0(a), v1(b), v2(c) {}
    Plane plane() const { return Plane::fromTriangle(v0, v1, v2); }
    void flip() { std::swap(v0, v2); }
};

class BspNode {
public:
    BspNode() = default;
    explicit BspNode(const QVector<BspTriangle> &triangles);
    ~BspNode();

    // Non-copyable, movable
    BspNode(const BspNode &) = delete;
    BspNode &operator=(const BspNode &) = delete;
    BspNode(BspNode &&other) noexcept;
    BspNode &operator=(BspNode &&other) noexcept;

    /// Build BSP tree from triangles.
    void build(const QVector<BspTriangle> &triangles);

    /// Collect all triangles in the tree.
    QVector<BspTriangle> allTriangles() const;

    /// Remove all triangles inside the other BSP tree.
    void clipTo(const BspNode &other);

    /// Invert the tree (flip all normals and swap front/back).
    void invert();

    /// Insert additional triangles into the tree.
    void addTriangles(const QVector<BspTriangle> &triangles);

    bool isEmpty() const { return triangles_.isEmpty() && !front_ && !back_; }

private:
    /// Split triangles by this node's plane into front/back/coplanar.
    void splitTriangles(const QVector<BspTriangle> &triangles,
                        QVector<BspTriangle> &front,
                        QVector<BspTriangle> &back,
                        QVector<BspTriangle> &coplanarFront,
                        QVector<BspTriangle> &coplanarBack) const;

    /// Clip a list of triangles against this BSP tree.
    QVector<BspTriangle> clipTriangles(
        const QVector<BspTriangle> &triangles) const;

    Plane plane_;
    QVector<BspTriangle> triangles_;
    BspNode *front_ = nullptr;
    BspNode *back_ = nullptr;
};

/// Convert TriangleMesh to/from BspTriangle list.
QVector<BspTriangle> meshToBspTriangles(const TriangleMesh &mesh);
TriangleMesh bspTrianglesToMesh(const QVector<BspTriangle> &triangles);

} // namespace mesh_boolean
} // namespace laserapp
