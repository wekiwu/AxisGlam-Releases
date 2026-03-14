// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QVector>
#include <QVector3D>
#include <QString>

namespace laserapp {

struct TriangleMesh;  // forward declaration from mesh_import.h

// ─── Point cloud generated from a 3D mesh for subsurface laser engraving ─────

/**
 * @brief Settings for converting a 3D mesh into a point cloud.
 */
struct PointCloudSettings {
    double pointSpacingMm     = 0.10;   ///< Distance between points (mm)
    double surfaceOffsetMm    = 0.5;    ///< Minimum distance from glass surface (mm)
    double maxDepthMm         = 30.0;   ///< Maximum engraving depth from surface (mm)
    double glassSizeMm[3]     = {50, 50, 50}; ///< Glass block dimensions X,Y,Z (mm)
    bool   surfaceOnly        = false;  ///< If true, sample only the mesh surface
    bool   fillInterior       = false;  ///< If true, fill interior volume
    int    densityVariation    = 0;     ///< 0=uniform, 1=surface-dense, 2=center-dense
    double scaleFactor         = 1.0;   ///< Scale mesh to fit glass block
    bool   autoCenter          = true;  ///< Center mesh in glass block
    bool   autoScale           = true;  ///< Auto-scale to fit within glass bounds
};

/**
 * @brief A 3D point cloud for subsurface engraving.
 */
struct SslePointCloud {
    QVector<QVector3D> points;          ///< 3D point positions in glass coordinates (mm)
    double boundingBox[6] = {};         ///< min-x, min-y, min-z, max-x, max-y, max-z (mm)
    int    originalMeshTriangles = 0;   ///< Triangle count of source mesh

    bool isEmpty() const { return points.isEmpty(); }
    int  pointCount() const { return points.size(); }

    /// Recompute bounding box from current points.
    void updateBoundingBox();
};

/**
 * @brief Result of point cloud generation.
 */
struct PointCloudResult {
    SslePointCloud cloud;
    QString warning;
    QString error;
    bool ok() const { return error.isEmpty() && !cloud.isEmpty(); }
};

/// Generate a surface point cloud by sampling mesh triangles.
/// Each triangle is subdivided and sampled at the given spacing.
PointCloudResult generateSurfacePointCloud(const TriangleMesh &mesh,
                                           const PointCloudSettings &settings);

/// Generate a volumetric point cloud from a closed mesh using ray-casting.
/// Points are placed on a 3D grid and tested for containment within the mesh.
PointCloudResult generateVolumetricPointCloud(const TriangleMesh &mesh,
                                              const PointCloudSettings &settings);

/// Generate point cloud from a 2D depth map image.
/// Grayscale intensity maps to Z depth within the glass.
PointCloudResult generateDepthMapPointCloud(const QImage &depthMap,
                                            double widthMm, double heightMm,
                                            const PointCloudSettings &settings);

/// Get a 2D XY projection of the cloud for canvas preview.
QVector<QPointF> projectToXY(const SslePointCloud &cloud);

/// Get a Z-slice of the cloud for preview at a given depth.
QVector<QPointF> sliceAtZ(const SslePointCloud &cloud, double zMm, double thicknessMm = 0.1);

} // namespace laserapp
