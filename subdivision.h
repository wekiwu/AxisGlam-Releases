// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"
#include <QVector3D>

namespace laserapp {
namespace subdivision {

/// Apply Loop subdivision to a triangle mesh.
/// Each level quadruples the triangle count: T_out = T_in * 4^levels.
/// @param mesh   Input triangle mesh (must be manifold or at least well-indexed).
/// @param levels Number of subdivision iterations (1-5 recommended; clamped to [0,6]).
/// @return       Subdivided triangle mesh with smooth vertex positions.
TriangleMesh subdivideLoop(const TriangleMesh &mesh, int levels = 1);

/// Compute per-vertex smooth normals by averaging adjacent face normals.
/// Returns a vector of normals parallel to mesh.vertices.
QVector<QVector3D> computeSmoothNormals(const TriangleMesh &mesh);

/// Compute per-vertex smooth normals weighted by face area (higher quality).
QVector<QVector3D> computeAreaWeightedNormals(const TriangleMesh &mesh);

} // namespace subdivision
} // namespace laserapp
