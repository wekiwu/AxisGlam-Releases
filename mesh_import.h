// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QVector>
#include <QVector3D>
#include <QString>

namespace laserapp {

/**
 * @brief 3D triangle mesh representation.
 * 
 * Stores mesh as vertex positions and triangle indices for efficient processing.
 */
struct TriangleMesh {
	QVector<QVector3D> vertices;  ///< 3D vertex positions (typically in mm)
	QVector<int> indices;          ///< Triangle indices (groups of 3 into vertices)

	bool isValid() const { return (indices.size() % 3) == 0 && !vertices.isEmpty(); }
	int triangleCount() const { return indices.size() / 3; }
};

/**
 * @brief Result of mesh file import operation.
 */
struct MeshImportResult {
	TriangleMesh mesh;    ///< Loaded mesh geometry
	QString warning;      ///< Non-fatal warnings (e.g., "ignored 5 degenerate triangles")
	QString error;        ///< Fatal error message, if any
	bool ok() const { return error.isEmpty() && mesh.isValid(); }
};

/**
 * @brief Load 3D mesh from STL or OBJ file.
 * 
 * Supports:
 * - **STL (ASCII and binary)**: Both ASCII text and binary formats
 * - **OBJ**: Wavefront format with triangulated faces only
 * 
 * Features:
 * - Automatic format detection by file extension and content
 * - Degenerate triangle removal (< 0.001 mm)
 * - Automatic center calculation for preview placement
 * - Preserves Z-up coordinate convention
 * 
 * Error handling:
 * - File not found: error message in result
 * - Corrupted data: skips bad triangles, returns warning + partial mesh
 * - Unsupported format: detailed error explaining missing features
 * - Empty mesh: error "No valid triangles found"
 * 
 * @param[in] filePath Path to .stl or .obj file
 * @return MeshImportResult with loaded mesh or error details
 * 
 * @note Coordinates assumed to be in mm. Z-axis treated as height (up).
 */
MeshImportResult loadMeshFromFile(const QString &filePath);

/// Alias for loadMeshFromFile.
inline MeshImportResult importTriangleMesh(const QString &path) { return loadMeshFromFile(path); }

/// Export a TriangleMesh to binary STL format.
/// @return true on success.
bool exportStlBinary(const QString &filePath, const TriangleMesh &mesh);

/// Export a TriangleMesh to Wavefront OBJ format.
/// @return true on success.
bool exportObj(const QString &filePath, const TriangleMesh &mesh);

/// Export a TriangleMesh to PLY (binary little-endian) format.
/// This is the standard interchange format for photogrammetry tools such as
/// MeshLab, CloudCompare, Blender, and most slicers.
/// @param scaleMm  When > 0, embeds a "comment scale: <scaleMm> mm" header line
///                 so downstream tools know the unit system.
/// @return true on success.
bool exportPly(const QString &filePath, const TriangleMesh &mesh, double scaleMm = 0.0);

/// Laplacian mesh smoothing: iteratively moves each vertex towards the average
/// of its edge-connected neighbours.  Reduces Marching Cubes staircase
/// artifacts without significantly changing macro-scale shape.
///
/// @param iterations  Number of smoothing passes (3 is typical; more = smoother
///                    but may shrink the mesh slightly).
/// @param lambda      Relaxation term in [0,1]: 0 = no movement, 1 = full step.
TriangleMesh smoothMesh(const TriangleMesh &mesh, int iterations = 3, float lambda = 0.5f);

/// Fill small holes in a mesh by detecting boundary edge loops and
/// fan-triangulating each closed loop from its centroid.
///
/// Only holes whose boundary loop has at most @p maxBoundaryEdges edges are
/// filled; larger holes are skipped to avoid incorrect geometry.
TriangleMesh fillMeshHoles(const TriangleMesh &mesh, int maxBoundaryEdges = 50);

/// Reduce a mesh's triangle count using Quadric Error Metrics (Garland 1997).
///
/// Iteratively collapses the cheapest edges (by combined vertex quadric error)
/// until @p targetTriangles is reached or no more safely collapsible edges
/// remain.  Boundary edges incur an implicit high cost so silhouettes are
/// preserved.  Returns the original mesh unchanged when
/// targetTriangles >= mesh.triangleCount().
TriangleMesh decimateMesh(const TriangleMesh &mesh, int targetTriangles);

} // namespace laserapp
