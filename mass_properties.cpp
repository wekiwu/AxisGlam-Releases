// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mass_properties.h"
#include "mesh_import.h"

#include <QtMath>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Internal helpers
// ═══════════════════════════════════════════════════════════════════

double MeshAnalysis::signedTetraVolume(const QVector3D &a, const QVector3D &b,
                                       const QVector3D &c)
{
    // V = (1/6) * a · (b × c)
    return static_cast<double>(QVector3D::dotProduct(a, QVector3D::crossProduct(b, c))) / 6.0;
}

double MeshAnalysis::triangleArea(const QVector3D &a, const QVector3D &b,
                                   const QVector3D &c)
{
    return static_cast<double>(QVector3D::crossProduct(b - a, c - a).length()) * 0.5;
}

double MeshAnalysis::pointTriangleDist(const QVector3D &p, const QVector3D &a,
                                        const QVector3D &b, const QVector3D &c)
{
    const QVector3D ab = b - a, ac = c - a, ap = p - a;
    const float d1 = QVector3D::dotProduct(ab, ap);
    const float d2 = QVector3D::dotProduct(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f)
        return static_cast<double>((p - a).length());

    const QVector3D bp = p - b;
    const float d3 = QVector3D::dotProduct(ab, bp);
    const float d4 = QVector3D::dotProduct(ac, bp);
    if (d3 >= 0.0f && d4 <= d3)
        return static_cast<double>((p - b).length());

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float v = d1 / (d1 - d3);
        return static_cast<double>((p - (a + ab * v)).length());
    }

    const QVector3D cp = p - c;
    const float d5 = QVector3D::dotProduct(ab, cp);
    const float d6 = QVector3D::dotProduct(ac, cp);
    if (d6 >= 0.0f && d5 <= d6)
        return static_cast<double>((p - c).length());

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float w = d2 / (d2 - d6);
        return static_cast<double>((p - (a + ac * w)).length());
    }

    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return static_cast<double>((p - (b + (c - b) * w)).length());
    }

    const float denom = 1.0f / (va + vb + vc);
    const float v = vb * denom;
    const float w = vc * denom;
    return static_cast<double>((p - (a + ab * v + ac * w)).length());
}

// ═══════════════════════════════════════════════════════════════════
// Volume (signed tetrahedron method)
// ═══════════════════════════════════════════════════════════════════

double MeshAnalysis::computeVolume(const TriangleMesh &mesh)
{
    if (mesh.indices.size() < 3) return 0.0;

    double vol = 0.0;
    const int triCount = mesh.indices.size() / 3;
    for (int i = 0; i < triCount; ++i) {
        const auto &v0 = mesh.vertices[mesh.indices[i * 3]];
        const auto &v1 = mesh.vertices[mesh.indices[i * 3 + 1]];
        const auto &v2 = mesh.vertices[mesh.indices[i * 3 + 2]];
        vol += signedTetraVolume(v0, v1, v2);
    }
    return std::abs(vol);
}

// ═══════════════════════════════════════════════════════════════════
// Surface Area
// ═══════════════════════════════════════════════════════════════════

double MeshAnalysis::computeSurfaceArea(const TriangleMesh &mesh)
{
    if (mesh.indices.size() < 3) return 0.0;

    double area = 0.0;
    const int triCount = mesh.indices.size() / 3;
    for (int i = 0; i < triCount; ++i) {
        const auto &v0 = mesh.vertices[mesh.indices[i * 3]];
        const auto &v1 = mesh.vertices[mesh.indices[i * 3 + 1]];
        const auto &v2 = mesh.vertices[mesh.indices[i * 3 + 2]];
        area += triangleArea(v0, v1, v2);
    }
    return area;
}

// ═══════════════════════════════════════════════════════════════════
// Center of Mass (volume-weighted centroid of signed tetrahedra)
// ═══════════════════════════════════════════════════════════════════

QVector3D MeshAnalysis::computeCenterOfMass(const TriangleMesh &mesh)
{
    if (mesh.indices.size() < 3) return {};

    double totalVol = 0.0;
    double cx = 0, cy = 0, cz = 0;
    const int triCount = mesh.indices.size() / 3;

    for (int i = 0; i < triCount; ++i) {
        const auto &v0 = mesh.vertices[mesh.indices[i * 3]];
        const auto &v1 = mesh.vertices[mesh.indices[i * 3 + 1]];
        const auto &v2 = mesh.vertices[mesh.indices[i * 3 + 2]];
        const double tetVol = signedTetraVolume(v0, v1, v2);
        totalVol += tetVol;
        // Centroid of tetrahedron with origin = (v0+v1+v2)/4
        cx += tetVol * static_cast<double>(v0.x() + v1.x() + v2.x()) * 0.25;
        cy += tetVol * static_cast<double>(v0.y() + v1.y() + v2.y()) * 0.25;
        cz += tetVol * static_cast<double>(v0.z() + v1.z() + v2.z()) * 0.25;
    }

    if (std::abs(totalVol) < 1e-15) return {};
    return QVector3D(static_cast<float>(cx / totalVol),
                     static_cast<float>(cy / totalVol),
                     static_cast<float>(cz / totalVol));
}

// ═══════════════════════════════════════════════════════════════════
// Full Mass Properties
// ═══════════════════════════════════════════════════════════════════

MassProperties MeshAnalysis::computeMassProperties(const TriangleMesh &mesh,
                                                   double density)
{
    MassProperties mp;
    if (mesh.indices.size() < 3) return mp;

    mp.volume = computeVolume(mesh);
    mp.surfaceArea = computeSurfaceArea(mesh);
    mp.centerOfMass = computeCenterOfMass(mesh);
    mp.density = density;
    mp.mass = mp.volume * density;

    // Compute inertia tensor via signed tetrahedra
    // Using the canonical formulas from Mirtich (1996)
    double xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
    const int triCount = mesh.indices.size() / 3;
    for (int i = 0; i < triCount; ++i) {
        const auto &a = mesh.vertices[mesh.indices[i * 3]];
        const auto &b = mesh.vertices[mesh.indices[i * 3 + 1]];
        const auto &c = mesh.vertices[mesh.indices[i * 3 + 2]];

        const double ax = static_cast<double>(a.x()), ay = static_cast<double>(a.y()), az = static_cast<double>(a.z());
        const double bx = static_cast<double>(b.x()), by = static_cast<double>(b.y()), bz = static_cast<double>(b.z());
        const double cx = static_cast<double>(c.x()), cy = static_cast<double>(c.y()), cz = static_cast<double>(c.z());

        // Cross product for face normal direction
        const double d1x = bx - ax, d1y = by - ay, d1z = bz - az;
        const double d2x = cx - ax, d2y = cy - ay, d2z = cz - az;
        const double nx = d1y * d2z - d1z * d2y;
        const double ny = d1z * d2x - d1x * d2z;
        const double nz = d1x * d2y - d1y * d2x;

        // Second-order surface integrals (divided by 24 after summing)
        const double g0x = ax * ax + ax * bx + bx * bx + (ax + bx) * cx + cx * cx;
        const double g0y = ay * ay + ay * by + by * by + (ay + by) * cy + cy * cy;
        const double g0z = az * az + az * bz + bz * bz + (az + bz) * cz + cz * cz;

        const double f1x = ax + bx + cx;
        const double f1y = ay + by + cy;
        const double f1z = az + bz + cz;

        xx += nx * g0x;
        yy += ny * g0y;
        zz += nz * g0z;

        xy += nx * (ax * (2.0 * ay + by + cy) + bx * (ay + 2.0 * by + cy) +
                     cx * (ay + by + 2.0 * cy));
        xz += ny * (ay * (2.0 * az + bz + cz) + by * (az + 2.0 * bz + cz) +
                     cy * (az + bz + 2.0 * cz));
        yz += nz * (az * (2.0 * ax + bx + cx) + bz * (ax + 2.0 * bx + cx) +
                     cz * (ax + bx + 2.0 * cx));
    }

    xx *= density / 24.0;
    yy *= density / 24.0;
    zz *= density / 24.0;
    xy *= density / 24.0;
    xz *= density / 24.0;
    yz *= density / 24.0;

    // Inertia tensor = trace(S)*I - S for diagonal, and -S for off-diagonal
    mp.Ixx = yy + zz;
    mp.Iyy = xx + zz;
    mp.Izz = xx + yy;
    mp.Ixy = -xy;
    mp.Ixz = -yz;
    mp.Iyz = -xz;

    // Principal moments (eigenvalues of symmetric 3x3)
    mp.principalMoments = QVector3D(static_cast<float>(mp.Ixx),
                                    static_cast<float>(mp.Iyy),
                                    static_cast<float>(mp.Izz));

    // Bounding box
    auto aabb = computeAABB(mesh);
    mp.boundingBoxMin = aabb.first;
    mp.boundingBoxMax = aabb.second;
    mp.boundingBoxSize = aabb.second - aabb.first;

    mp.valid = true;
    return mp;
}

// ═══════════════════════════════════════════════════════════════════
// Measurement Tools
// ═══════════════════════════════════════════════════════════════════

MeasureResult MeshAnalysis::measureDistance(const QVector3D &a, const QVector3D &b)
{
    MeasureResult r;
    r.type = MeasureResult::Distance;
    r.pointA = a;
    r.pointB = b;
    r.value = static_cast<double>((b - a).length());
    r.unit = QStringLiteral("mm");
    r.description = QStringLiteral("Point-to-point distance: %1 mm")
                        .arg(r.value, 0, 'f', 3);
    return r;
}

MeasureResult MeshAnalysis::measureAngle(const QVector3D &vertex,
                                          const QVector3D &a, const QVector3D &b)
{
    MeasureResult r;
    r.type = MeasureResult::Angle;
    r.pointA = a;
    r.pointB = b;

    const QVector3D va = (a - vertex).normalized();
    const QVector3D vb = (b - vertex).normalized();
    const float dot = QVector3D::dotProduct(va, vb);
    r.value = qRadiansToDegrees(std::acos(qBound(-1.0f, dot, 1.0f)));
    r.unit = QStringLiteral("°");
    r.description = QStringLiteral("Angle: %1°").arg(r.value, 0, 'f', 2);
    return r;
}

MeasureResult MeshAnalysis::measureEdgeLength(const TriangleMesh &mesh, int v0, int v1)
{
    MeasureResult r;
    r.type = MeasureResult::Length;
    if (v0 < 0 || v0 >= mesh.vertices.size() || v1 < 0 || v1 >= mesh.vertices.size())
        return r;
    r.pointA = mesh.vertices[v0];
    r.pointB = mesh.vertices[v1];
    r.value = static_cast<double>((r.pointB - r.pointA).length());
    r.unit = QStringLiteral("mm");
    r.description = QStringLiteral("Edge length: %1 mm").arg(r.value, 0, 'f', 3);
    return r;
}

MeasureResult MeshAnalysis::measureFaceArea(const TriangleMesh &mesh, int triangleIndex)
{
    MeasureResult r;
    r.type = MeasureResult::Area;
    const int baseIdx = triangleIndex * 3;
    if (baseIdx + 2 >= mesh.indices.size()) return r;
    const auto &v0 = mesh.vertices[mesh.indices[baseIdx]];
    const auto &v1 = mesh.vertices[mesh.indices[baseIdx + 1]];
    const auto &v2 = mesh.vertices[mesh.indices[baseIdx + 2]];
    r.value = triangleArea(v0, v1, v2);
    r.unit = QStringLiteral("mm²");
    r.description = QStringLiteral("Face area: %1 mm²").arg(r.value, 0, 'f', 4);
    return r;
}

MeasureResult MeshAnalysis::measureMeshVolume(const TriangleMesh &mesh)
{
    MeasureResult r;
    r.type = MeasureResult::Volume;
    r.value = computeVolume(mesh);
    r.unit = QStringLiteral("mm³");
    r.description = QStringLiteral("Volume: %1 mm³").arg(r.value, 0, 'f', 2);
    return r;
}

// ═══════════════════════════════════════════════════════════════════
// Section Analysis
// ═══════════════════════════════════════════════════════════════════

QVector<QVector<QVector3D>> MeshAnalysis::sectionContours(
    const TriangleMesh &mesh, const SectionPlane &plane)
{
    // Find all edges that cross the plane, compute intersection points,
    // then connect them into closed contour loops.

    struct EdgeIntersect {
        QVector3D point;
        int triIndex;
    };

    // For each triangle, find edges that cross the plane
    QVector<QPair<QVector3D, QVector3D>> segments; // ordered pairs per triangle
    const int triCount = mesh.indices.size() / 3;
    const QVector3D &pn = plane.normal;
    const float pd = QVector3D::dotProduct(pn, plane.origin);

    for (int t = 0; t < triCount; ++t) {
        const auto &v0 = mesh.vertices[mesh.indices[t * 3]];
        const auto &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
        const auto &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];

        const float d0 = QVector3D::dotProduct(pn, v0) - pd;
        const float d1 = QVector3D::dotProduct(pn, v1) - pd;
        const float d2 = QVector3D::dotProduct(pn, v2) - pd;

        QVector<QVector3D> crossPts;
        auto checkEdge = [&](const QVector3D &va, const QVector3D &vb, float da, float db) {
            if ((da > 0 && db < 0) || (da < 0 && db > 0)) {
                const float t_val = da / (da - db);
                crossPts.append(va + (vb - va) * t_val);
            } else if (std::abs(da) < 1e-6f) {
                crossPts.append(va);
            }
        };

        checkEdge(v0, v1, d0, d1);
        checkEdge(v1, v2, d1, d2);
        checkEdge(v2, v0, d2, d0);

        if (crossPts.size() == 2)
            segments.append({crossPts[0], crossPts[1]});
    }

    // Connect segments into closed loops via endpoint matching
    QVector<QVector<QVector3D>> contours;
    QVector<bool> used(segments.size(), false);
    constexpr float tolerance = 1e-4f;

    for (int i = 0; i < segments.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;

        QVector<QVector3D> contour;
        contour.append(segments[i].first);
        contour.append(segments[i].second);

        bool extended = true;
        while (extended) {
            extended = false;
            for (int j = 0; j < segments.size(); ++j) {
                if (used[j]) continue;
                const QVector3D &tail = contour.last();
                if ((segments[j].first - tail).lengthSquared() < tolerance * tolerance) {
                    contour.append(segments[j].second);
                    used[j] = true;
                    extended = true;
                } else if ((segments[j].second - tail).lengthSquared() < tolerance * tolerance) {
                    contour.append(segments[j].first);
                    used[j] = true;
                    extended = true;
                }
            }
        }
        if (contour.size() >= 3)
            contours.append(contour);
    }

    return contours;
}

QVector<QPainterPath> MeshAnalysis::sectionContoursAs2D(
    const TriangleMesh &mesh, const SectionPlane &plane,
    const QVector3D &projX, const QVector3D &projY)
{
    const auto contours3D = sectionContours(mesh, plane);
    QVector<QPainterPath> paths;
    paths.reserve(contours3D.size());

    for (const auto &contour : contours3D) {
        QPainterPath path;
        if (contour.isEmpty()) continue;

        const auto project = [&](const QVector3D &p) -> QPointF {
            const QVector3D rel = p - plane.origin;
            return QPointF(static_cast<double>(QVector3D::dotProduct(rel, projX)),
                           static_cast<double>(QVector3D::dotProduct(rel, projY)));
        };

        path.moveTo(project(contour[0]));
        for (int i = 1; i < contour.size(); ++i)
            path.lineTo(project(contour[i]));
        path.closeSubpath();
        paths.append(path);
    }

    return paths;
}

// ═══════════════════════════════════════════════════════════════════
// Bounding Box
// ═══════════════════════════════════════════════════════════════════

QPair<QVector3D, QVector3D> MeshAnalysis::computeAABB(const TriangleMesh &mesh)
{
    if (mesh.vertices.isEmpty())
        return {QVector3D(), QVector3D()};

    QVector3D mn = mesh.vertices[0], mx = mesh.vertices[0];
    for (int i = 1; i < mesh.vertices.size(); ++i) {
        const auto &v = mesh.vertices[i];
        mn.setX(std::min(mn.x(), v.x()));
        mn.setY(std::min(mn.y(), v.y()));
        mn.setZ(std::min(mn.z(), v.z()));
        mx.setX(std::max(mx.x(), v.x()));
        mx.setY(std::max(mx.y(), v.y()));
        mx.setZ(std::max(mx.z(), v.z()));
    }
    return {mn, mx};
}

// ═══════════════════════════════════════════════════════════════════
// Point-to-Mesh Distance
// ═══════════════════════════════════════════════════════════════════

double MeshAnalysis::pointToMeshDistance(const QVector3D &point,
                                         const TriangleMesh &mesh)
{
    double minDist = std::numeric_limits<double>::max();
    const int triCount = mesh.indices.size() / 3;
    for (int i = 0; i < triCount; ++i) {
        const auto &v0 = mesh.vertices[mesh.indices[i * 3]];
        const auto &v1 = mesh.vertices[mesh.indices[i * 3 + 1]];
        const auto &v2 = mesh.vertices[mesh.indices[i * 3 + 2]];
        const double d = pointTriangleDist(point, v0, v1, v2);
        if (d < minDist) minDist = d;
    }
    return minDist;
}

} // namespace laserapp
