// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "mesh_import.h"
#include <QImage>
#include <QString>
#include <QVector>
#include <QVector2D>
#include <array>

namespace laserapp {

/// Mesh with per-face-vertex UV coordinates and a baked texture atlas.
///
/// uvPerFaceVertex stores one UV pair per face-vertex in traversal order,
/// i.e. for triangle t, vertices are at indices t*3+0, t*3+1, t*3+2.
/// This allows every triangle to have independent UV seams (no vertex sharing
/// across UV boundaries), which is required for atlas-based photo texturing.
struct TexturedMesh {
    TriangleMesh geometry;
    QVector<QVector2D> uvPerFaceVertex;  ///< size == geometry.triangleCount() * 3
    QImage textureAtlas;                  ///< RGBA baked atlas; square power-of-2
    QImage normalMap;                     ///< RGB tangent-space normal map; same size as atlas; null if not baked

    bool isValid() const {
        return geometry.isValid()
            && !textureAtlas.isNull()
            && uvPerFaceVertex.size() == geometry.triangleCount() * 3;
    }
};

/// World-to-camera pinhole camera pose + intrinsics for texture projection.
struct CameraTextureRecord {
    std::array<float, 9>  R;        ///< row-major 3×3 world-to-camera rotation
    std::array<float, 3>  t;        ///< world-to-camera translation
    float fx = 0.0f, fy = 0.0f;    ///< focal lengths (pixels)
    float cx = 0.0f, cy = 0.0f;    ///< principal point (pixels)
    int   imageW = 0, imageH = 0;   ///< source image dimensions
};

/// Project source images onto a reconstructed mesh to build a texture atlas.
///
/// For each triangle the algorithm picks the camera where the triangle is most
/// frontally visible (face normal best aligned with the camera direction) and
/// all three projected vertices fall within the image frame.  Triangles with
/// no valid camera assignment are left with UV (0,0) and will sample the
/// top-left corner of the atlas — typically treated as an occlusion fallback.
///
/// The atlas is a regular grid of camera tiles: ceil(sqrt(N)) × ceil(sqrt(N)).
/// Each used camera contributes one tile; camera images are bilinearly scaled
/// into the tile and drawn with QPainter.
///
/// @param mesh        Reconstructed 3-D mesh.
/// @param imagePaths  Source photo file paths, one per entry in `cameras`.
/// @param cameras     Per-image pose + intrinsics produced by SfM.
/// @param atlasSize   Output atlas side length in pixels (default 2048).
///
/// @return TexturedMesh with uvPerFaceVertex filled and textureAtlas baked.
///         Returns an empty TexturedMesh if the mesh is invalid or no cameras
///         are visible from any triangle face.
TexturedMesh projectTextures(
    const TriangleMesh                  &mesh,
    const QVector<QString>              &imagePaths,
    const QVector<CameraTextureRecord>  &cameras,
    int                                  atlasSize = 2048);

/// Export a TexturedMesh as OBJ + MTL + PNG atlas.
/// Creates files: <basePath>.obj, <basePath>.mtl, <basePath>_atlas.png.
/// Returns true on success.  The PNG atlas path stored in the .mtl uses only
/// the filename component so the group is portable (same directory).
bool exportTexturedObj(const QString &basePath, const TexturedMesh &mesh);

/// Export a TexturedMesh as a binary PLY with per-face UV attributes.
/// The UV coordinates are written as per-vertex texture attributes in the
/// header so standard PLY viewers can display the textured mesh.
bool exportTexturedPly(const QString &basePath, const TexturedMesh &mesh);

/// Export a TexturedMesh as a glTF 2.0 asset.
/// Creates files: <basePath>.gltf, <basePath>.bin, <basePath>_atlas.png.
/// Expands the mesh to per-face-vertex layout (no vertex sharing across UV
/// seams) matching the glTF spec for per-face-corner UVs.
/// Returns true on success; false if the mesh is invalid or file write fails.
bool exportGltf(const QString &basePath, const TexturedMesh &mesh);

} // namespace laserapp
