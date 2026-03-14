// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"
#include <QVector3D>

#ifdef LASERAPP_USE_MANIFOLD
#include <manifold/manifold.h>
#endif

namespace laserapp {
namespace mesh_ops {

// ── Conversion ──────────────────────────────────────────────────

#ifdef LASERAPP_USE_MANIFOLD
/// Convert TriangleMesh → manifold::Manifold.
manifold::Manifold toManifold(const TriangleMesh &mesh);

/// Convert manifold::Manifold → TriangleMesh.
TriangleMesh toTriangleMesh(const manifold::Manifold &m);
#endif

// ── Primitives (return TriangleMesh) ────────────────────────────

/// Axis-aligned box centred at origin. size = (width, depth, height).
TriangleMesh createBox(const QVector3D &size);

/// Cylinder along Z, centred at origin.
TriangleMesh createCylinder(double height, double radius, int segments = 32);

/// Sphere centred at origin.
TriangleMesh createSphere(double radius, int segments = 32);

/// Truncated cone / cone along Z, centred at origin.
TriangleMesh createCone(double height, double radiusBottom, double radiusTop = 0.0,
                        int segments = 32);

/// Torus centred at origin, lying in XY plane.
TriangleMesh createTorus(double majorRadius, double minorRadius,
                         int majorSegments = 32, int minorSegments = 16);

/// Subdivided plane in XY, centred at origin.
TriangleMesh createPlane(double width, double depth, int subdivisionsX = 1, int subdivisionsY = 1);

// ── Boolean operations ──────────────────────────────────────────

/// Union (A + B).
TriangleMesh meshUnion(const TriangleMesh &a, const TriangleMesh &b);

/// Difference (A − B).
TriangleMesh meshDifference(const TriangleMesh &a, const TriangleMesh &b);

/// Intersection (A ∩ B).
TriangleMesh meshIntersection(const TriangleMesh &a, const TriangleMesh &b);

// ── Transforms ──────────────────────────────────────────────────

/// Translate every vertex by offset.
TriangleMesh translate(const TriangleMesh &mesh, const QVector3D &offset);

/// Scale every vertex component-wise around origin.
TriangleMesh scale(const TriangleMesh &mesh, const QVector3D &factors);

/// Rotate mesh around X, Y, Z axes (degrees).
TriangleMesh rotate(const TriangleMesh &mesh, double xDeg, double yDeg, double zDeg);

// ── Utility ─────────────────────────────────────────────────────

/// Returns true when Manifold CSG is available at runtime.
bool isManifoldAvailable();

/// Bounding box min / max of the mesh.
void boundingBox(const TriangleMesh &mesh, QVector3D &outMin, QVector3D &outMax);

} // namespace mesh_ops
} // namespace laserapp
