// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// tsdf_volume.h — Truncated Signed Distance Function (TSDF) volume.
//
// Implements GPU-free volumetric fusion of depth maps into a watertight
// signed-distance field, suitable for sub-millimetre reconstruction for
// CNC milling, 3D printing, and laser-cut profile extraction.
//
// Each voxel stores a running weighted average of the signed distance to
// the nearest surface, updated via Gaussian-weighted projective TSDF
// integration (Curless & Levoy, SIGGRAPH 1996).
//
// The volume is a uniform grid indexed by (ix, iy, iz).  After all depth
// frames are integrated, call extractMesh() to run Marching Cubes and
// produce a TriangleMesh.

#include "mesh_import.h"
#include <QVector3D>
#include <QVector>
#include <cmath>
#include <cstdint>

namespace laserapp {

// ─────────────────────────────────────────────────────────────────────────────
// Depth frame — one rectified depth image with its world-frame pose.
// ─────────────────────────────────────────────────────────────────────────────
struct DepthFrame {
    /// Per-pixel depth in camera-local Z (metres or mm, consistent with volume).
    /// Stored row-major, width × height.  Zero or negative = invalid.
    QVector<float> depth;
    int width  = 0;
    int height = 0;

    /// 3×3 camera intrinsic matrix stored row-major [fx 0 cx; 0 fy cy; 0 0 1].
    float K[9] = {};

    /// Camera-to-world rotation (3×3 row-major).
    float Rcw[9] = {};

    /// Camera-to-world translation (3×1).
    float tcw[3] = {};

    bool isValid() const { return !depth.isEmpty() && width > 0 && height > 0; }
};

// ─────────────────────────────────────────────────────────────────────────────
// TSDF Voxel
// ─────────────────────────────────────────────────────────────────────────────
struct TsdfVoxel {
    float tsdf   = 1.0f;   ///< Truncated signed distance (positive = outside)
    float weight = 0.0f;   ///< Running integration weight
};

// ─────────────────────────────────────────────────────────────────────────────
// TSDF Volume
// ─────────────────────────────────────────────────────────────────────────────
class TsdfVolume {
public:
    /// Construct a volume covering the axis-aligned bounding box [origin, origin + extent).
    /// @param resolution  Number of voxels along the longest axis.
    /// @param truncDist   Truncation distance (same units as depth frames).
    TsdfVolume(const QVector3D &origin, const QVector3D &extent,
               int resolution, float truncDist);

    /// Integrate one depth frame into the volume using projective TSDF
    /// with Gaussian-weighted running average (Curless & Levoy 1996).
    void integrate(const DepthFrame &frame);

    /// Extract a watertight mesh from the zero-crossing iso-surface
    /// using the Marching Cubes algorithm with the 256-entry Lorensen LUT.
    TriangleMesh extractMesh() const;

    // Accessors
    int    nx() const { return nx_; }
    int    ny() const { return ny_; }
    int    nz() const { return nz_; }
    float  voxelSize() const { return voxelSize_; }
    QVector3D origin() const { return origin_; }

private:
    inline int idx(int x, int y, int z) const { return (x * ny_ + y) * nz_ + z; }
    inline QVector3D voxelCenter(int x, int y, int z) const {
        return origin_ + QVector3D((x + 0.5f) * voxelSize_,
                                   (y + 0.5f) * voxelSize_,
                                   (z + 0.5f) * voxelSize_);
    }

    QVector3D origin_;     ///< World-space origin of the volume AABB
    float     voxelSize_;  ///< Side length of each cubic voxel (mm or scene units)
    float     truncDist_;  ///< Truncation distance δ
    int       nx_, ny_, nz_;
    QVector<TsdfVoxel> voxels_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Convenience: compute AABB from a point cloud with a margin, then build volume.
// ─────────────────────────────────────────────────────────────────────────────
TsdfVolume createTsdfFromPointCloud(const QVector<QVector3D> &sparseCloud,
                                     int resolution = 256,
                                     float marginFraction = 0.1f);

} // namespace laserapp
