// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QImage>
#include <QVector>
#include <QVector3D>
#include "mesh_import.h"
#include "tsdf_volume.h"

namespace laserapp {

/// Unproject a grayscale depth image to a 3D point cloud using a pinhole
/// camera model. White pixels = far, black = near (depth 0 is skipped).
/// fovDeg is the horizontal field of view. depthRange is the maximum depth
/// in scene units (e.g. mm). Every 4th pixel is sampled to limit density.
QVector<QVector3D> depthMapToPointCloud(const QImage &depthMap,
                                        float fovDeg      = 60.0f,
                                        float depthRange  = 300.0f);

/// Convert a sparse 3D point cloud to a watertight TriangleMesh using
/// voxelisation + morphological dilation + Naive Surface Nets extraction.
/// resolution controls the voxel grid side length along the longest axis
/// (96 gives ~3-5mm voxels for a typical 300mm object).
///
/// NOTE: for manufacturing-grade accuracy (CNC milling, 3D printing),
/// prefer tsdfFusionToMesh() which integrates depth maps directly into
/// a signed-distance field at sub-millimetre resolution.
TriangleMesh pointCloudToMesh(const QVector<QVector3D> &points,
                               int resolution = 96);

/// Fuse multiple depth frames into a TSDF volume, then extract a mesh via
/// Marching Cubes.  This is the manufacturing-grade path: sub-millimetre
/// accuracy suitable for CNC milling, 3D printing, and reverse engineering.
///
/// @param depthFrames   Rectified depth frames with world-frame poses.
/// @param sparseCloud   SfM sparse point cloud (used only for AABB estimation).
/// @param resolution    Voxel resolution along the longest axis (default 256).
/// @return              Watertight TriangleMesh at the iso-surface zero-crossing.
TriangleMesh tsdfFusionToMesh(const QVector<DepthFrame> &depthFrames,
                               const QVector<QVector3D>  &sparseCloud,
                               int resolution = 256);

} // namespace laserapp
