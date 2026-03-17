// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QVector>
#include <QImage>
#include <QString>
#include <QSharedPointer>
#include <functional>
#include "mesh_import.h"
#include "mesh_texture.h"
#include "tsdf_volume.h"
#include "iso_splat_fusion.h"
#include "rig_calibration.h"

namespace laserapp {

/// Optional per-photo metadata captured during acquisition.
struct PhotogrammetryShotMetadata {
    bool  hasOrientation       = false;
    float pitchDeg             = 0.0f;
    float rollDeg              = 0.0f;
    float yawDeg               = 0.0f;
    float orientationConfidence = 0.0f; ///< 0..1 confidence for orientation estimate
};

/// Parameters for the photogrammetry pipeline.
struct PhotogrammetryParams {
    int   maxFeatures      = 3000;   ///< Max SIFT keypoints per image (SfM only)
    int   minInliers       = 25;     ///< Min RANSAC inliers to accept a pose
    int   meshResolution   = 96;     ///< Voxel grid resolution for sparse-cloud mesh
    bool  singleImageMode  = false;  ///< Force single-image AI depth fallback
    float depthFovDeg      = 75.0f;  ///< Camera horizontal FOV — 75° suits most phone cameras (Ceres BA refines this)
    float depthRange       = 300.0f; ///< Max depth in scene units (e.g. mm)

    // ── Bundle adjustment (alternating pose refinement) ────────────────────
    bool  enableBundleAdjustment = true; ///< Iterative pose refinement via solvePnP after SfM
    int   baIterations            = 4;   ///< Number of alternating BA passes

    // ── Dense Multi-View Stereo (OpenCV SGBM) ─────────────────────────────
    bool  enableDenseMVS       = true; ///< Dense stereo depth fusion on every consecutive pair
    int   sgbmNumDisparities   = 96;   ///< SGBM disparity range (rounded up to multiple of 16)
    int   sgbmBlockSize        = 11;   ///< SGBM matching window size (odd, 5–21)
    int   denseMeshResolution  = 192;  ///< Voxel resolution for mesh when dense MVS ran

    // ── TSDF fusion (manufacturing-grade meshing) ──────────────────────────
    bool  enableTsdfFusion     = true;  ///< Use TSDF + Marching Cubes instead of Surface Nets
    int   tsdfResolution       = 256;   ///< TSDF grid resolution along longest axis

    // ── Iso-Splat Fusion (sparse TSDF + Gaussian splats) ─────────────────
    bool           enableIsoSplatFusion = false; ///< Use ISF pipeline instead of dense TSDF
    IsoSplatParams isoSplatParams;               ///< ISF-specific configuration
    // ── Advanced reconstruction quality options ───────────────────────────────
    bool  enablePerCameraDistortion = false; ///< Per-source k1,k2 radial distortion (mixed-camera rigs)
    bool  enablePatchMatchMVS       = false; ///< PatchMatch depth over SGBM for denser TSDF frames
    // ── Sensor prior integration ───────────────────────────────────────────
    bool  enableImuPriors      = true;  ///< Fuse IMU orientation as soft pair-score prior
    float imuPairScoreWeight   = 0.55f; ///< Additional weight for IMU angular diversity
    // ── Rig calibration (absolute scale + per-camera intrinsics) ──────────────
    /// Pre-measured multi-camera rig calibration.  When set, the Ceres BA uses
    /// per-camera intrinsics (fx/fy/cx/cy/k1/k2) and injects a known physical
    /// baseline as a scale anchor so the reconstruction is in real-world units.
    /// null = uncalibrated single-camera mode (scale-free / SfM default).
    QSharedPointer<RigCalibration> rigCalibration;
    /// Maps image index i → rig camera index (0..numCameras-1).
    /// Interleaved burst layout: {0,1,2, 0,1,2, …}  (cam0/cam1/cam2 per position)
    /// Empty = all images treated as single-camera (camera index 0).
    QVector<int> imageCamera;
    /// Conservative preset for on-device mobile reconstruction.
    /// Half the feature count, smaller downscale ceiling, sparse-only output.
    /// Dense MVS is disabled — it's too slow and memory-hungry on a phone.
    /// Bundle adjustment still runs (fast alternating-solvePnP path on Android,
    /// full Ceres LM on desktop if compiled in).
    static PhotogrammetryParams mobilePreset()
    {
        PhotogrammetryParams p;
        p.maxFeatures    = 1500;   // keep feature extraction responsive on mobile
        p.minInliers     = 20;     // slightly more lenient for phone cameras
        p.meshResolution = 80;     // coarser voxel grid — faster meshing
        p.enableDenseMVS = false;  // SGBM is too slow on-device; skip it
        p.enableTsdfFusion = false; // TSDF volume too memory-heavy on mobile
        p.enableIsoSplatFusion = false; // ISF also too heavy for mobile
        p.baIterations   = 3;      // fewer BA rounds to save battery / time
        return p;
    }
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
/// SIFT-based Structure-from-Motion pipeline (Schönberger & Frahm, CVPR 2016);
/// otherwise falls back to single-image AI depth estimation on the first image.
/// Returns an empty (invalid) mesh on failure; sets *errorOut if non-null.
TriangleMesh runPhotogrammetry(const QVector<QString>       &imagePaths,
                                const PhotogrammetryParams   &params    = {},
                                const QVector<PhotogrammetryShotMetadata> *shotMetadata = nullptr,
                                PhotogrammetryProgressFn      progress  = nullptr,
                                QString                      *errorOut  = nullptr);

/// Convert a single image to a 3D mesh via AI depth estimation + Surface Nets.
/// Requires ONNX Runtime (Windows desktop only).
TriangleMesh singleImageToMesh(const QImage              &image,
                                const PhotogrammetryParams &params   = {},
                                QString                   *errorOut  = nullptr);

/// Returns true when OpenCV SfM is compiled in.
bool isPhotogrammetryAvailable();

/// Extended result from runPhotogrammetryFull().
struct PhotogrammetryResult {
    TriangleMesh  mesh;           ///< Reconstructed geometry (always attempted)
    TexturedMesh  texturedMesh;   ///< Photo-textured mesh (valid when SfM succeeded)
    QString       error;          ///< Non-empty on failure or partial failure
    bool ok() const { return mesh.isValid(); }
};

/// Like runPhotogrammetry() but also performs texture projection using the
/// BA-refined camera poses.  The texturedMesh field is valid only when
/// OpenCV SfM completed successfully.
PhotogrammetryResult runPhotogrammetryFull(
    const QVector<QString>                    &imagePaths,
    const PhotogrammetryParams                &params       = {},
    const QVector<PhotogrammetryShotMetadata> *shotMetadata = nullptr,
    PhotogrammetryProgressFn                   progress     = nullptr);

} // namespace laserapp
