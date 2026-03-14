// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mesh_ops.h"

#include <QtMath>
#include <QMatrix4x4>

#ifdef LASERAPP_USE_MANIFOLD
#include <manifold/manifold.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace laserapp {
namespace mesh_ops {

// ═══════════════════════════════════════════════════════════════════
// Conversion helpers
// ═══════════════════════════════════════════════════════════════════

#ifdef LASERAPP_USE_MANIFOLD

manifold::Manifold toManifold(const TriangleMesh &mesh)
{
    if (!mesh.isValid())
        return manifold::Manifold();

    manifold::MeshGL meshgl;
    meshgl.numProp = 3;

    // Flatten vertex positions
    const int nv = mesh.vertices.size();
    meshgl.vertProperties.resize(static_cast<size_t>(nv) * 3);
    for (int i = 0; i < nv; ++i) {
        const auto &v = mesh.vertices[i];
        meshgl.vertProperties[static_cast<size_t>(i) * 3 + 0] = v.x();
        meshgl.vertProperties[static_cast<size_t>(i) * 3 + 1] = v.y();
        meshgl.vertProperties[static_cast<size_t>(i) * 3 + 2] = v.z();
    }

    // Copy triangle indices
    const int ni = mesh.indices.size();
    meshgl.triVerts.resize(static_cast<size_t>(ni));
    for (int i = 0; i < ni; ++i)
        meshgl.triVerts[static_cast<size_t>(i)] = static_cast<uint32_t>(mesh.indices[i]);

    return manifold::Manifold(meshgl);
}

TriangleMesh toTriangleMesh(const manifold::Manifold &m)
{
    TriangleMesh result;
    if (m.IsEmpty())
        return result;

    const manifold::MeshGL meshgl = m.GetMeshGL();
    const int np = meshgl.numProp;
    const int nv = static_cast<int>(meshgl.vertProperties.size()) / np;

    result.vertices.resize(nv);
    for (int i = 0; i < nv; ++i) {
        result.vertices[i] = QVector3D(
            meshgl.vertProperties[static_cast<size_t>(i) * np + 0],
            meshgl.vertProperties[static_cast<size_t>(i) * np + 1],
            meshgl.vertProperties[static_cast<size_t>(i) * np + 2]);
    }

    const int ni = static_cast<int>(meshgl.triVerts.size());
    result.indices.resize(ni);
    for (int i = 0; i < ni; ++i)
        result.indices[i] = static_cast<int>(meshgl.triVerts[static_cast<size_t>(i)]);

    return result;
}

#endif // LASERAPP_USE_MANIFOLD

// ═══════════════════════════════════════════════════════════════════
// Primitives
// ═══════════════════════════════════════════════════════════════════

TriangleMesh createBox(const QVector3D &size)
{
#ifdef LASERAPP_USE_MANIFOLD
    auto box = manifold::Manifold::Cube(
        {static_cast<double>(size.x()),
         static_cast<double>(size.y()),
         static_cast<double>(size.z())},
        true /* center */);
    return toTriangleMesh(box);
#else
    // Fallback: manually create a box
    TriangleMesh m;
    const float hx = size.x() * 0.5f, hy = size.y() * 0.5f, hz = size.z() * 0.5f;
    m.vertices = {
        {-hx, -hy, -hz}, { hx, -hy, -hz}, { hx,  hy, -hz}, {-hx,  hy, -hz},
        {-hx, -hy,  hz}, { hx, -hy,  hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}
    };
    m.indices = {
        0,2,1, 0,3,2,  // bottom
        4,5,6, 4,6,7,  // top
        0,1,5, 0,5,4,  // front
        2,3,7, 2,7,6,  // back
        1,2,6, 1,6,5,  // right
        3,0,4, 3,4,7   // left
    };
    return m;
#endif
}

TriangleMesh createCylinder(double height, double radius, int segments)
{
#ifdef LASERAPP_USE_MANIFOLD
    auto cyl = manifold::Manifold::Cylinder(height, radius, radius, segments, true);
    return toTriangleMesh(cyl);
#else
    TriangleMesh m;
    const float r = static_cast<float>(radius);
    const float hh = static_cast<float>(height) * 0.5f;

    // 2 centre verts + ring top + ring bottom
    m.vertices.reserve(2 + segments * 2);
    m.vertices.append(QVector3D(0, 0, -hh)); // 0 = bottom centre
    m.vertices.append(QVector3D(0, 0,  hh)); // 1 = top centre

    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(2.0 * M_PI * i / segments);
        const float x = r * std::cos(a), y = r * std::sin(a);
        m.vertices.append(QVector3D(x, y, -hh)); // 2+i       bottom ring
        m.vertices.append(QVector3D(x, y,  hh)); // 2+segments+i  top ring — wrong, let me fix index
    }
    // Re-index: bottom ring starts at 2, top ring starts at 2+segments
    // Actually let me rebuild properly.
    m.vertices.clear();
    m.vertices.append(QVector3D(0, 0, -hh)); // 0
    m.vertices.append(QVector3D(0, 0,  hh)); // 1
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(2.0 * M_PI * i / segments);
        const float x = r * std::cos(a), y = r * std::sin(a);
        m.vertices.append(QVector3D(x, y, -hh)); // 2 + i
    }
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(2.0 * M_PI * i / segments);
        const float x = r * std::cos(a), y = r * std::sin(a);
        m.vertices.append(QVector3D(x, y, hh)); // 2 + segments + i
    }

    const int bBase = 2;
    const int tBase = 2 + segments;
    for (int i = 0; i < segments; ++i) {
        int n = (i + 1) % segments;
        // Bottom cap
        m.indices.append(0);
        m.indices.append(bBase + n);
        m.indices.append(bBase + i);
        // Top cap
        m.indices.append(1);
        m.indices.append(tBase + i);
        m.indices.append(tBase + n);
        // Side quad (2 tris)
        m.indices.append(bBase + i);
        m.indices.append(bBase + n);
        m.indices.append(tBase + i);

        m.indices.append(bBase + n);
        m.indices.append(tBase + n);
        m.indices.append(tBase + i);
    }
    return m;
#endif
}

TriangleMesh createSphere(double radius, int segments)
{
#ifdef LASERAPP_USE_MANIFOLD
    auto sph = manifold::Manifold::Sphere(radius, segments);
    return toTriangleMesh(sph);
#else
    TriangleMesh m;
    const int stacks = segments / 2;
    const float r = static_cast<float>(radius);

    for (int j = 0; j <= stacks; ++j) {
        const float phi = static_cast<float>(M_PI * j / stacks);
        const float sp = std::sin(phi), cp = std::cos(phi);
        for (int i = 0; i <= segments; ++i) {
            const float theta = static_cast<float>(2.0 * M_PI * i / segments);
            m.vertices.append(QVector3D(r * sp * std::cos(theta),
                                        r * sp * std::sin(theta),
                                        r * cp));
        }
    }
    const int cols = segments + 1;
    for (int j = 0; j < stacks; ++j) {
        for (int i = 0; i < segments; ++i) {
            int cur = j * cols + i;
            int nxt = cur + cols;
            m.indices.append(cur); m.indices.append(nxt); m.indices.append(cur + 1);
            m.indices.append(cur + 1); m.indices.append(nxt); m.indices.append(nxt + 1);
        }
    }
    return m;
#endif
}

TriangleMesh createCone(double height, double radiusBottom, double radiusTop, int segments)
{
#ifdef LASERAPP_USE_MANIFOLD
    auto cone = manifold::Manifold::Cylinder(height, radiusBottom, radiusTop, segments, true);
    return toTriangleMesh(cone);
#else
    // Use the same logic as cylinder but with different radii
    TriangleMesh m;
    const float rBot = static_cast<float>(radiusBottom);
    const float rTop = static_cast<float>(radiusTop);
    const float hh = static_cast<float>(height) * 0.5f;

    m.vertices.append(QVector3D(0, 0, -hh)); // 0 bottom centre
    m.vertices.append(QVector3D(0, 0,  hh)); // 1 top centre

    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(2.0 * M_PI * i / segments);
        m.vertices.append(QVector3D(rBot * std::cos(a), rBot * std::sin(a), -hh));
    }
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(2.0 * M_PI * i / segments);
        m.vertices.append(QVector3D(rTop * std::cos(a), rTop * std::sin(a), hh));
    }

    const int bBase = 2, tBase = 2 + segments;
    for (int i = 0; i < segments; ++i) {
        int n = (i + 1) % segments;
        m.indices.append(0); m.indices.append(bBase + n); m.indices.append(bBase + i);
        if (rTop > 0.001) {
            m.indices.append(1); m.indices.append(tBase + i); m.indices.append(tBase + n);
        }
        m.indices.append(bBase + i); m.indices.append(bBase + n); m.indices.append(tBase + i);
        m.indices.append(bBase + n); m.indices.append(tBase + n); m.indices.append(tBase + i);
    }
    return m;
#endif
}

TriangleMesh createTorus(double majorRadius, double minorRadius,
                         int majorSegments, int minorSegments)
{
#ifdef LASERAPP_USE_MANIFOLD
    // Build a cross-section circle as raw polygon, offset by majorRadius, then revolve.
    manifold::Polygons polys(1);
    auto &ring = polys[0];
    ring.resize(static_cast<size_t>(minorSegments));
    for (int i = 0; i < minorSegments; ++i) {
        const double a = 2.0 * M_PI * i / minorSegments;
        // Circle in XY plane at distance majorRadius from Y axis
        ring[static_cast<size_t>(i)] = {
            majorRadius + minorRadius * std::cos(a),
            minorRadius * std::sin(a)};
    }

    auto torus = manifold::Manifold::Revolve(polys, majorSegments);
    return toTriangleMesh(torus);
#else
    // Fallback parametric torus
    TriangleMesh m;
    const float R = static_cast<float>(majorRadius);
    const float r = static_cast<float>(minorRadius);

    for (int i = 0; i <= majorSegments; ++i) {
        const float u = static_cast<float>(2.0 * M_PI * i / majorSegments);
        for (int j = 0; j <= minorSegments; ++j) {
            const float v = static_cast<float>(2.0 * M_PI * j / minorSegments);
            m.vertices.append(QVector3D(
                (R + r * std::cos(v)) * std::cos(u),
                (R + r * std::cos(v)) * std::sin(u),
                r * std::sin(v)));
        }
    }
    const int cols = minorSegments + 1;
    for (int i = 0; i < majorSegments; ++i) {
        for (int j = 0; j < minorSegments; ++j) {
            int cur = i * cols + j;
            int nxt = cur + cols;
            m.indices.append(cur); m.indices.append(nxt); m.indices.append(cur + 1);
            m.indices.append(cur + 1); m.indices.append(nxt); m.indices.append(nxt + 1);
        }
    }
    return m;
#endif
}

// ═══════════════════════════════════════════════════════════════════
// Plane Primitive
// ═══════════════════════════════════════════════════════════════════

TriangleMesh createPlane(double width, double depth, int subdivisionsX, int subdivisionsY)
{
    TriangleMesh m;
    subdivisionsX = qMax(1, subdivisionsX);
    subdivisionsY = qMax(1, subdivisionsY);
    const float hw = static_cast<float>(width) * 0.5f;
    const float hd = static_cast<float>(depth) * 0.5f;
    const int cols = subdivisionsX + 1;
    const int rows = subdivisionsY + 1;

    m.vertices.reserve(cols * rows);
    for (int j = 0; j < rows; ++j) {
        float y = -hd + static_cast<float>(j) / subdivisionsY * (2.0f * hd);
        for (int i = 0; i < cols; ++i) {
            float x = -hw + static_cast<float>(i) / subdivisionsX * (2.0f * hw);
            m.vertices.append(QVector3D(x, y, 0.0f));
        }
    }

    m.indices.reserve(subdivisionsX * subdivisionsY * 6);
    for (int j = 0; j < subdivisionsY; ++j) {
        for (int i = 0; i < subdivisionsX; ++i) {
            int cur = j * cols + i;
            int nxt = cur + cols;
            m.indices.append(cur); m.indices.append(nxt); m.indices.append(cur + 1);
            m.indices.append(cur + 1); m.indices.append(nxt); m.indices.append(nxt + 1);
        }
    }
    return m;
}

// ═══════════════════════════════════════════════════════════════════
// Booleans
// ═══════════════════════════════════════════════════════════════════

#ifdef LASERAPP_USE_MANIFOLD

static TriangleMesh boolOp(const TriangleMesh &a, const TriangleMesh &b,
                           std::function<manifold::Manifold(manifold::Manifold, manifold::Manifold)> op)
{
    auto ma = toManifold(a);
    auto mb = toManifold(b);
    auto result = op(std::move(ma), std::move(mb));
    return toTriangleMesh(result);
}

#endif

TriangleMesh meshUnion(const TriangleMesh &a, const TriangleMesh &b)
{
#ifdef LASERAPP_USE_MANIFOLD
    return boolOp(a, b, [](manifold::Manifold x, manifold::Manifold y) { return x + y; });
#else
    // Naive concatenation (no real boolean)
    TriangleMesh m;
    m.vertices = a.vertices + b.vertices;
    m.indices = a.indices;
    const int offset = a.vertices.size();
    for (int idx : b.indices)
        m.indices.append(idx + offset);
    return m;
#endif
}

TriangleMesh meshDifference(const TriangleMesh &a, const TriangleMesh &b)
{
#ifdef LASERAPP_USE_MANIFOLD
    return boolOp(a, b, [](manifold::Manifold x, manifold::Manifold y) { return x - y; });
#else
    return a; // No CSG without Manifold
#endif
}

TriangleMesh meshIntersection(const TriangleMesh &a, const TriangleMesh &b)
{
#ifdef LASERAPP_USE_MANIFOLD
    return boolOp(a, b, [](manifold::Manifold x, manifold::Manifold y) { return x ^ y; });
#else
    return a; // No CSG without Manifold
#endif
}

// ═══════════════════════════════════════════════════════════════════
// Transforms
// ═══════════════════════════════════════════════════════════════════

TriangleMesh translate(const TriangleMesh &mesh, const QVector3D &offset)
{
    TriangleMesh m = mesh;
    for (auto &v : m.vertices)
        v += offset;
    return m;
}

TriangleMesh scale(const TriangleMesh &mesh, const QVector3D &factors)
{
    TriangleMesh m = mesh;
    for (auto &v : m.vertices)
        v = QVector3D(v.x() * factors.x(), v.y() * factors.y(), v.z() * factors.z());
    return m;
}

TriangleMesh rotate(const TriangleMesh &mesh, double xDeg, double yDeg, double zDeg)
{
    QMatrix4x4 mat;
    mat.rotate(static_cast<float>(xDeg), 1, 0, 0);
    mat.rotate(static_cast<float>(yDeg), 0, 1, 0);
    mat.rotate(static_cast<float>(zDeg), 0, 0, 1);

    TriangleMesh m = mesh;
    for (auto &v : m.vertices)
        v = mat.map(v);
    return m;
}

// ═══════════════════════════════════════════════════════════════════
// Utilities
// ═══════════════════════════════════════════════════════════════════

bool isManifoldAvailable()
{
#ifdef LASERAPP_USE_MANIFOLD
    return true;
#else
    return false;
#endif
}

void boundingBox(const TriangleMesh &mesh, QVector3D &outMin, QVector3D &outMax)
{
    if (mesh.vertices.isEmpty()) {
        outMin = outMax = QVector3D();
        return;
    }
    outMin = outMax = mesh.vertices.first();
    for (const auto &v : mesh.vertices) {
        outMin.setX(std::min(outMin.x(), v.x()));
        outMin.setY(std::min(outMin.y(), v.y()));
        outMin.setZ(std::min(outMin.z(), v.z()));
        outMax.setX(std::max(outMax.x(), v.x()));
        outMax.setY(std::max(outMax.y(), v.y()));
        outMax.setZ(std::max(outMax.z(), v.z()));
    }
}

} // namespace mesh_ops
} // namespace laserapp
