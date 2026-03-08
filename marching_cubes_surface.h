#pragma once
#include <QImage>
#include <QVector>
#include <QVector3D>
#include "mesh_import.h"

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
TriangleMesh pointCloudToMesh(const QVector<QVector3D> &points,
                               int resolution = 96);

} // namespace laserapp
