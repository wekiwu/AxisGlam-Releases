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

} // namespace laserapp
