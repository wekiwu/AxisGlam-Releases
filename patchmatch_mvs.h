// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#ifdef LASERAPP_USE_PHOTOGRAMMETRY

#include <QVector>
#include <opencv2/core.hpp>
#include "tsdf_volume.h"
#include "photogrammetry_pipeline.h"

namespace laserapp {

/// PatchMatch Multi-View Stereo: produce per-camera depth frames suitable for
/// TSDF fusion.  Replaces SGBM stereo when `enablePatchMatchMVS` is set.
///
/// Algorithm: random depth initialisation on a stride-2 grid, followed by
/// three PatchMatch propagate+refine iterations (alternating forward/backward
/// scan direction).  Each hypothesis is scored via 7×7 ZNCC across all valid
/// source views simultaneously, making it naturally multi-view rather than
/// pairwise.  This handles wide-baseline pairs and eliminates the hard
/// disparity-range ceiling that limits SGBM.
///
/// @param grays       Downscaled grayscale images (CV_8UC1, same resolution).
/// @param Rs          World-to-camera rotation matrices (CV_64F, 3×3).
/// @param ts          World-to-camera translation vectors (CV_64F, 3×1).
/// @param valid       Pose validity flags — only valid cameras participate.
/// @param K           Shared pinhole intrinsics (CV_64F, 3×3).
/// @param distCoeffs  Brown-Conrady k1,k2 (CV_64F, 4×1); applied upstream.
/// @param params      Pipeline params (reads sgbmNumDisparities for depth hint).
/// @return            One DepthFrame per valid camera (camera Z_cam depths).
QVector<DepthFrame> runPatchMatchMVS(
    const QVector<cv::Mat>     &grays,
    const QVector<cv::Mat>     &Rs,
    const QVector<cv::Mat>     &ts,
    const QVector<bool>        &valid,
    const cv::Mat              &K,
    const cv::Mat              &distCoeffs,
    const PhotogrammetryParams &params);

} // namespace laserapp

#endif // LASERAPP_USE_PHOTOGRAMMETRY
