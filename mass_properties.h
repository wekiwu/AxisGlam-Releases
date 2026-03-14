// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QColor>
#include <QPair>
#include <QPainterPath>
#include <QVector>
#include <QVector3D>

namespace laserapp {

struct TriangleMesh; // forward decl (mesh_import.h)

// ═══════════════════════════════════════════════════════════════════
// Mass Properties Result
// ═══════════════════════════════════════════════════════════════════

struct MassProperties {
    double volume = 0.0;      // mm³
    double surfaceArea = 0.0; // mm²
    QVector3D centerOfMass{0, 0, 0};
    double mass = 0.0;        // grams (volume × density)
    double density = 1.0;     // g/mm³

    // Inertia tensor (about center of mass, in g·mm²)
    double Ixx = 0, Iyy = 0, Izz = 0;
    double Ixy = 0, Ixz = 0, Iyz = 0;
    QVector3D principalMoments;

    // Bounding box
    QVector3D boundingBoxMin;
    QVector3D boundingBoxMax;
    QVector3D boundingBoxSize;

    bool valid = false;
};

// ═══════════════════════════════════════════════════════════════════
// Measurement Result
// ═══════════════════════════════════════════════════════════════════

struct MeasureResult {
    enum Type { Distance, Angle, Area, Volume, Radius, Length };
    Type type = Distance;
    double value = 0.0;
    QString unit;
    QVector3D pointA, pointB;
    QString description;
};

// ═══════════════════════════════════════════════════════════════════
// Section Plane
// ═══════════════════════════════════════════════════════════════════

struct SectionPlane {
    QVector3D origin{0, 0, 0};
    QVector3D normal{0, 0, 1};
    QString name;
    bool visible = true;
    QColor fillColor{200, 200, 200, 128};
    double hatchSpacing = 2.0;
};

// ═══════════════════════════════════════════════════════════════════
// MeshAnalysis — static utility class
// ═══════════════════════════════════════════════════════════════════

class MeshAnalysis {
public:
    // ── Mass properties ─────────────────────────────────────────
    static MassProperties computeMassProperties(const TriangleMesh &mesh,
                                                double density = 1.0);
    static double computeVolume(const TriangleMesh &mesh);
    static double computeSurfaceArea(const TriangleMesh &mesh);
    static QVector3D computeCenterOfMass(const TriangleMesh &mesh);

    // ── Measurement tools ───────────────────────────────────────
    static MeasureResult measureDistance(const QVector3D &a, const QVector3D &b);
    static MeasureResult measureAngle(const QVector3D &vertex,
                                      const QVector3D &a, const QVector3D &b);
    static MeasureResult measureEdgeLength(const TriangleMesh &mesh, int v0, int v1);
    static MeasureResult measureFaceArea(const TriangleMesh &mesh, int triangleIndex);
    static MeasureResult measureMeshVolume(const TriangleMesh &mesh);

    // ── Section analysis ────────────────────────────────────────
    /// Compute closed contours where the plane intersects the mesh
    static QVector<QVector<QVector3D>> sectionContours(
        const TriangleMesh &mesh, const SectionPlane &plane);

    /// Project section contours to 2D painter paths
    static QVector<QPainterPath> sectionContoursAs2D(
        const TriangleMesh &mesh, const SectionPlane &plane,
        const QVector3D &projX, const QVector3D &projY);

    // ── Bounding box ────────────────────────────────────────────
    static QPair<QVector3D, QVector3D> computeAABB(const TriangleMesh &mesh);

    // ── Minimum distance from point to mesh ─────────────────────
    static double pointToMeshDistance(const QVector3D &point,
                                     const TriangleMesh &mesh);

private:
    MeshAnalysis() = delete;

    // Signed volume of tetrahedron formed with origin
    static double signedTetraVolume(const QVector3D &a, const QVector3D &b,
                                    const QVector3D &c);

    // Triangle area
    static double triangleArea(const QVector3D &a, const QVector3D &b,
                               const QVector3D &c);

    // Point-to-triangle closest distance
    static double pointTriangleDist(const QVector3D &p, const QVector3D &a,
                                    const QVector3D &b, const QVector3D &c);
};

} // namespace laserapp
