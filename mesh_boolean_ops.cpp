// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mesh_boolean_ops.h"
#include "mesh_import.h"

#include <algorithm>
#include <cmath>

namespace laserapp {
namespace mesh_boolean {

// ═══════════════════════════════════════════════════════════════
//  Plane
// ═══════════════════════════════════════════════════════════════

Plane Plane::fromTriangle(const QVector3D &a, const QVector3D &b,
                           const QVector3D &c)
{
    QVector3D n = QVector3D::crossProduct(b - a, c - a).normalized();
    return {n, -QVector3D::dotProduct(n, a)};
}

Plane::Side Plane::classifyPoint(const QVector3D &pt, float epsilon) const
{
    float dist = QVector3D::dotProduct(normal, pt) + d;
    if (dist > epsilon) return Front;
    if (dist < -epsilon) return Back;
    return Coplanar;
}

// ═══════════════════════════════════════════════════════════════
//  Triangle splitting
// ═══════════════════════════════════════════════════════════════

/// Interpolate between two points based on the plane intersection.
static QVector3D planeIntersect(const Plane &plane,
                                 const QVector3D &a, const QVector3D &b)
{
    float da = QVector3D::dotProduct(plane.normal, a) + plane.d;
    float db = QVector3D::dotProduct(plane.normal, b) + plane.d;
    float denom = da - db;
    if (std::abs(denom) < 1e-10f) return (a + b) * 0.5f;
    float t = da / denom;
    return a + (b - a) * t;
}

/// Split a single triangle by a plane into front and back parts.
static void splitTriangle(const BspTriangle &tri, const Plane &plane,
                           QVector<BspTriangle> &front,
                           QVector<BspTriangle> &back,
                           QVector<BspTriangle> &coplanarFront,
                           QVector<BspTriangle> &coplanarBack)
{
    const QVector3D *verts[3] = {&tri.v0, &tri.v1, &tri.v2};
    Plane::Side sides[3];
    int frontCount = 0, backCount = 0;

    for (int i = 0; i < 3; ++i) {
        sides[i] = plane.classifyPoint(*verts[i]);
        if (sides[i] == Plane::Front) frontCount++;
        else if (sides[i] == Plane::Back) backCount++;
    }

    if (frontCount == 0 && backCount == 0) {
        // Coplanar — classify by normal alignment
        float dot = QVector3D::dotProduct(tri.plane().normal, plane.normal);
        if (dot > 0) coplanarFront.append(tri);
        else coplanarBack.append(tri);
        return;
    }

    if (backCount == 0) { front.append(tri); return; }
    if (frontCount == 0) { back.append(tri); return; }

    // Spanning triangle — split it
    QVector<QVector3D> frontVerts, backVerts;

    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3;
        const QVector3D &vi = *verts[i];
        const QVector3D &vj = *verts[j];
        Plane::Side si = sides[i];
        Plane::Side sj = sides[j];

        if (si != Plane::Back) frontVerts.append(vi);
        if (si != Plane::Front) backVerts.append(vi);

        if ((si == Plane::Front && sj == Plane::Back)
            || (si == Plane::Back && sj == Plane::Front)) {
            QVector3D mid = planeIntersect(plane, vi, vj);
            frontVerts.append(mid);
            backVerts.append(mid);
        }
    }

    // Fan-triangulate the resulting polygons
    for (int i = 1; i + 1 < frontVerts.size(); ++i)
        front.append(BspTriangle(frontVerts[0], frontVerts[i], frontVerts[i + 1]));
    for (int i = 1; i + 1 < backVerts.size(); ++i)
        back.append(BspTriangle(backVerts[0], backVerts[i], backVerts[i + 1]));
}

// ═══════════════════════════════════════════════════════════════
//  BspNode
// ═══════════════════════════════════════════════════════════════

BspNode::BspNode(const QVector<BspTriangle> &triangles)
{
    build(triangles);
}

BspNode::~BspNode()
{
    delete front_;
    delete back_;
}

BspNode::BspNode(BspNode &&other) noexcept
    : plane_(other.plane_)
    , triangles_(std::move(other.triangles_))
    , front_(other.front_)
    , back_(other.back_)
{
    other.front_ = nullptr;
    other.back_ = nullptr;
}

BspNode &BspNode::operator=(BspNode &&other) noexcept
{
    if (this != &other) {
        delete front_;
        delete back_;
        plane_ = other.plane_;
        triangles_ = std::move(other.triangles_);
        front_ = other.front_;
        back_ = other.back_;
        other.front_ = nullptr;
        other.back_ = nullptr;
    }
    return *this;
}

void BspNode::build(const QVector<BspTriangle> &triangles)
{
    if (triangles.isEmpty()) return;

    if (triangles_.isEmpty()) {
        // Pick splitting plane from first triangle
        plane_ = triangles.first().plane();
    }

    QVector<BspTriangle> frontList, backList;
    QVector<BspTriangle> coplanarFront, coplanarBack;

    for (const auto &tri : triangles) {
        splitTriangle(tri, plane_, frontList, backList,
                      coplanarFront, coplanarBack);
    }

    // Coplanar triangles stay at this node
    triangles_.append(coplanarFront);
    triangles_.append(coplanarBack);

    if (!frontList.isEmpty()) {
        if (!front_) front_ = new BspNode;
        front_->build(frontList);
    }
    if (!backList.isEmpty()) {
        if (!back_) back_ = new BspNode;
        back_->build(backList);
    }
}

QVector<BspTriangle> BspNode::allTriangles() const
{
    QVector<BspTriangle> result = triangles_;
    if (front_) result.append(front_->allTriangles());
    if (back_) result.append(back_->allTriangles());
    return result;
}

QVector<BspTriangle> BspNode::clipTriangles(
    const QVector<BspTriangle> &triangles) const
{
    if (triangles.isEmpty()) return {};

    QVector<BspTriangle> frontList, backList;
    QVector<BspTriangle> coplanarFront, coplanarBack;

    for (const auto &tri : triangles) {
        splitTriangle(tri, plane_, frontList, backList,
                      coplanarFront, coplanarBack);
    }

    // Keep front + coplanarFront, clip back recursively
    frontList.append(coplanarFront);

    if (front_)
        frontList = front_->clipTriangles(frontList);

    if (back_)
        backList = back_->clipTriangles(backList);
    else
        backList.clear(); // No back node = everything behind is clipped

    frontList.append(backList);
    return frontList;
}

void BspNode::clipTo(const BspNode &other)
{
    triangles_ = other.clipTriangles(triangles_);
    if (front_) front_->clipTo(other);
    if (back_) back_->clipTo(other);
}

void BspNode::invert()
{
    // Flip plane
    plane_.normal = -plane_.normal;
    plane_.d = -plane_.d;

    // Flip all triangles
    for (auto &tri : triangles_)
        tri.flip();

    // Swap children
    std::swap(front_, back_);

    // Recurse
    if (front_) front_->invert();
    if (back_) back_->invert();
}

void BspNode::addTriangles(const QVector<BspTriangle> &triangles)
{
    build(triangles);
}

void BspNode::splitTriangles(const QVector<BspTriangle> &triangles,
                              QVector<BspTriangle> &front,
                              QVector<BspTriangle> &back,
                              QVector<BspTriangle> &coplanarFront,
                              QVector<BspTriangle> &coplanarBack) const
{
    for (const auto &tri : triangles) {
        splitTriangle(tri, plane_, front, back, coplanarFront, coplanarBack);
    }
}

// ═══════════════════════════════════════════════════════════════
//  Mesh ↔ BSP conversion
// ═══════════════════════════════════════════════════════════════

QVector<BspTriangle> meshToBspTriangles(const TriangleMesh &mesh)
{
    QVector<BspTriangle> result;
    result.reserve(mesh.triangleCount());
    for (int i = 0; i < mesh.indices.size(); i += 3) {
        result.append(BspTriangle(
            mesh.vertices[mesh.indices[i]],
            mesh.vertices[mesh.indices[i + 1]],
            mesh.vertices[mesh.indices[i + 2]]));
    }
    return result;
}

TriangleMesh bspTrianglesToMesh(const QVector<BspTriangle> &triangles)
{
    TriangleMesh mesh;
    // Simple approach: no vertex merging (each triangle gets its own 3 vertices)
    mesh.vertices.reserve(triangles.size() * 3);
    mesh.indices.reserve(triangles.size() * 3);

    // Vertex dedup via spatial hash for cleaner output
    QHash<quint64, int> vertexMap;

    auto hashVertex = [](const QVector3D &v) -> quint64 {
        // Quantize to 10-micron resolution for dedup
        auto qi = [](float f) -> qint32 {
            return static_cast<qint32>(std::round(f * 100.0f));
        };
        quint64 hx = static_cast<quint64>(static_cast<quint32>(qi(v.x())));
        quint64 hy = static_cast<quint64>(static_cast<quint32>(qi(v.y())));
        quint64 hz = static_cast<quint64>(static_cast<quint32>(qi(v.z())));
        return (hx * 73856093ULL) ^ (hy * 19349669ULL) ^ (hz * 83492791ULL);
    };

    auto getVertexIdx = [&](const QVector3D &v) -> int {
        quint64 h = hashVertex(v);
        auto it = vertexMap.find(h);
        if (it != vertexMap.end()) {
            // Verify actual position match (hash collision check)
            if ((mesh.vertices[it.value()] - v).lengthSquared() < 1e-8f)
                return it.value();
        }
        int idx = mesh.vertices.size();
        mesh.vertices.append(v);
        vertexMap.insert(h, idx);
        return idx;
    };

    for (const auto &tri : triangles) {
        // Skip degenerate triangles
        QVector3D e1 = tri.v1 - tri.v0;
        QVector3D e2 = tri.v2 - tri.v0;
        if (QVector3D::crossProduct(e1, e2).lengthSquared() < 1e-12f)
            continue;

        mesh.indices.append(getVertexIdx(tri.v0));
        mesh.indices.append(getVertexIdx(tri.v1));
        mesh.indices.append(getVertexIdx(tri.v2));
    }

    return mesh;
}

// ═══════════════════════════════════════════════════════════════
//  CSG Boolean Operations
// ═══════════════════════════════════════════════════════════════

TriangleMesh compute(const TriangleMesh &meshA,
                     const TriangleMesh &meshB,
                     Operation op)
{
    if (!meshA.isValid()) return meshB;
    if (!meshB.isValid()) return meshA;

    auto trisA = meshToBspTriangles(meshA);
    auto trisB = meshToBspTriangles(meshB);

    BspNode a(trisA);
    BspNode b(trisB);

    switch (op) {
    case Operation::Union: {
        // A ∪ B = ¬(¬A ∩ ¬B)
        // Remove B's interior from A, A's interior from B, combine
        a.clipTo(b);
        b.clipTo(a);
        b.invert();
        b.clipTo(a);
        b.invert();
        a.addTriangles(b.allTriangles());
        break;
    }
    case Operation::Subtract: {
        // A \ B = A ∩ ¬B
        // Remove B's interior from A, then remove A's exterior from B
        a.invert();
        a.clipTo(b);
        b.clipTo(a);
        b.invert();
        b.clipTo(a);
        b.invert();
        a.addTriangles(b.allTriangles());
        a.invert();
        break;
    }
    case Operation::Intersect: {
        // A ∩ B = ¬(¬A ∪ ¬B)
        a.invert();
        b.clipTo(a);
        b.invert();
        a.clipTo(b);
        b.clipTo(a);
        a.addTriangles(b.allTriangles());
        a.invert();
        break;
    }
    }

    return bspTrianglesToMesh(a.allTriangles());
}

} // namespace mesh_boolean
} // namespace laserapp
