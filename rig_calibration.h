// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

// rig_calibration.h — Multi-camera rigid-rig calibration.
//
// Stores the result of a once-off checkerboard calibration session:
//   • Per-camera intrinsics (fx, fy, cx, cy, k1, k2)
//   • Inter-camera rigid body transform (R, T) relative to camera 0
//
// How the absolute-scale lock works
// ──────────────────────────────────
// In uncalibrated SfM the initial recoverPose() call produces a unit-length
// translation (||T|| = 1), so the reconstruction lives in a scale-free
// coordinate system.  When a rig calibration is available the known physical
// baseline (e.g. 350 mm between phone mounting slots) is injected as a
// scale anchor: images shot simultaneously from a rig burst are linked by a
// fixed, pre-measured R/T whose magnitude is in real-world units.  Ceres BA
// locks those inter-rig relative poses (SetParameterBlockConstant) while
// still freely optimising the global walk poses — this eliminates scale drift
// across an entire car walk-around.
//
// Usage
// ─────
//   1. Print a 10×7 checkerboard (9×6 inner corners) on A1, lay it on the floor.
//   2. Take a burst of images from the rig at 5-8 positions / angles.
//   3. Call RigCalibration::calibrate(imageSetsPerPosition, params, &err)
//   4. Save to JSON with save() / load with load()
//   5. Assign to PhotogrammetryParams::rigCalibration before reconstruction

#include <QVector>
#include <QString>
#include <QJsonObject>
#include <array>

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
#  include <opencv2/core.hpp>
#endif

namespace laserapp {

/// Intrinsic + radial distortion for one camera in the rig.
struct CameraIntrinsics {
    double fx = 0, fy = 0;   ///< Focal lengths (pixels)
    double cx = 0, cy = 0;   ///< Principal point (pixels)
    double k1 = 0, k2 = 0;   ///< Brown-Conrady radial distortion
    int    imageWidth  = 0;
    int    imageHeight = 0;

    bool isValid() const { return fx > 0 && fy > 0; }
#ifdef LASERAPP_USE_PHOTOGRAMMETRY
    cv::Mat K() const;           ///< 3×3 intrinsic matrix (CV_64F)
    cv::Mat distCoeffs() const;  ///< 4×1 [k1,k2,0,0] (CV_64F)
#endif
};

/// Rigid transform: position of camera `camIdx` relative to camera 0.
/// R is world-to-camera, T is translation in the same units as the
/// Checkerboard square size (e.g. mm if you specify markerSizeMm).
struct CameraExtrinsic {
    std::array<double,9> R = {1,0,0, 0,1,0, 0,0,1};  ///< 3×3 row-major
    std::array<double,3> T = {0,0,0};                 ///< 3×1

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
    cv::Mat Rcv() const;  ///< CV_64F 3×3
    cv::Mat Tcv() const;  ///< CV_64F 3×1
#endif
    /// Physical baseline in whatever unit markerSizeMm was specified in.
    double baselineMm() const;
};

/// Full rig calibration result — one intrinsics + extrinsic per camera.
/// Camera 0 is the primary (phone held by user); cameras 1..N-1 are extras.
struct RigCalibration {
    QVector<CameraIntrinsics> cameras;   ///< cameras.size() == numRigCameras
    QVector<CameraExtrinsic>  extrinsics;///< extrinsics[0] is identity (cam0 frame)
    QString                   createdAt; ///< ISO-8601 timestamp for display
    bool                      valid = false;

    int numCameras() const { return cameras.size(); }

    /// Serialize to / deserialize from JSON.
    QJsonObject toJson()   const;
    static RigCalibration fromJson(const QJsonObject &obj);

    /// Convenience: save/load to a .axisrig JSON file.
    bool save(const QString &path, QString *errOut = nullptr) const;
    static RigCalibration load(const QString &path, QString *errOut = nullptr);

    /// Calibrate a multi-camera rig from checkerboard image sets.
    ///
    /// @param imageSets   imageSets[position][camIdx] = path to image.
    ///                    Every position must contain exactly numCameras images.
    ///                    Minimum 5 positions; 8–12 recommended.
    ///                    Point the rig at a 10×7 checkerboard (9×6 inner corners)
    ///                    from several angles and distances.
    /// @param numCameras  Number of cameras in the rig.
    /// @param markerSizeMm  Physical side length of one checkerboard square (mm).
    ///                      Measure with calipers — this locks the absolute scale
    ///                      for 1:N print output; 5% error here = 5% scale error.
    /// @param errorOut    Human-readable error on failure.
    /// @return Populated RigCalibration on success; valid==false on failure.
    static RigCalibration calibrate(
        const QVector<QVector<QString>> &imageSets,
        int    numCameras,
        double markerSizeMm,
        QString *errorOut = nullptr);
};

} // namespace laserapp
