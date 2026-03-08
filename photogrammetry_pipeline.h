#pragma once
#include <QVector>
#include <QImage>
#include <QString>
#include <functional>
#include "mesh_import.h"

namespace laserapp {

/// Parameters for the photogrammetry pipeline.
struct PhotogrammetryParams {
    int   maxFeatures      = 3000;   ///< Max ORB keypoints per image (SfM only)
    int   minInliers       = 25;     ///< Min RANSAC inliers to accept a pose
    int   meshResolution   = 96;     ///< Voxel grid resolution for Surface Nets
    bool  singleImageMode  = false;  ///< Force single-image AI depth fallback
    float depthFovDeg      = 60.0f;  ///< Camera horizontal FOV (depth unproject)
    float depthRange       = 300.0f; ///< Max depth in scene units (e.g. mm)
};

/// Progress notification sent from the reconstruction thread.
struct PhotogrammetryProgress {
    int     step       = 0;
    int     totalSteps = 0;
    QString message;
};

using PhotogrammetryProgressFn = std::function<void(const PhotogrammetryProgress &)>;

/// Reconstruct a 3D mesh from an ordered set of phone photos.
/// When OpenCV is available (LASERAPP_USE_PHOTOGRAMMETRY defined), runs a
/// full ORB-based Structure-from-Motion pipeline; otherwise falls back to
/// single-image AI depth estimation on the first image.
/// Returns an empty (invalid) mesh on failure; sets *errorOut if non-null.
TriangleMesh runPhotogrammetry(const QVector<QString>       &imagePaths,
                                const PhotogrammetryParams   &params    = {},
                                PhotogrammetryProgressFn      progress  = nullptr,
                                QString                      *errorOut  = nullptr);

/// Convert a single image to a 3D mesh via AI depth estimation + Surface Nets.
/// Requires ONNX Runtime (Windows desktop only).
TriangleMesh singleImageToMesh(const QImage              &image,
                                const PhotogrammetryParams &params   = {},
                                QString                   *errorOut  = nullptr);

/// Returns true when OpenCV SfM is compiled in.
bool isPhotogrammetryAvailable();

} // namespace laserapp
