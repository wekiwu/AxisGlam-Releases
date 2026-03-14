// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// spatial_hash_tsdf.h — Sparse voxel-hashed TSDF volume.
//
// Implements the "Spatial Voxel Hashing" approach from Niessner et al. 2013
// and VDBFusion (Vizzo et al. 2022). Instead of allocating a dense N³ grid,
// only voxels within the truncation band of observed surfaces are stored in
// an unordered hash map, reducing memory usage by ~90% compared to a dense
// grid of equivalent resolution.
//
// This is the "Sparse TSDF" concept from the AVSF (Adaptive Voxel-Splat
// Fusion) architecture: the geometric backbone that provides hard surface
// truth for mesh extraction and Gaussian Splat anchoring.

#include "mesh_import.h"
#include <QVector>
#include <QVector3D>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace laserapp {

struct DepthFrame; // Forward declaration (defined in tsdf_volume.h)

// ─────────────────────────────────────────────────────────────────────────────
// 3D integer voxel coordinate
// ─────────────────────────────────────────────────────────────────────────────
struct VoxelKey {
    int x = 0, y = 0, z = 0;

    bool operator==(const VoxelKey &o) const {
        return x == o.x && y == o.y && z == o.z;
    }
    bool operator!=(const VoxelKey &o) const { return !(*this == o); }
};

// Spatial hash for VoxelKey (Teschner et al. 2003 boost::hash_combine style).
struct VoxelKeyHash {
    std::size_t operator()(const VoxelKey &k) const {
        std::size_t h = 0;
        h ^= std::hash<int>{}(k.x) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}(k.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}(k.z) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Sparse voxel: SDF value + integration weight + accumulated color
// ─────────────────────────────────────────────────────────────────────────────
struct SparseVoxel {
    float sdf    = 1.0f;  ///< Truncated signed distance (+outside, -inside)
    float weight = 0.0f;  ///< Accumulated confidence weight
    float r = 0.0f;       ///< Accumulated red   channel (0..1)
    float g = 0.0f;       ///< Accumulated green channel (0..1)
    float b = 0.0f;       ///< Accumulated blue  channel (0..1)
};

using SparseVoxelMap = std::unordered_map<VoxelKey, SparseVoxel, VoxelKeyHash>;

// ─────────────────────────────────────────────────────────────────────────────
// Hash-map-based sparse TSDF volume
// ─────────────────────────────────────────────────────────────────────────────
class SpatialHashTsdf {
public:
    SpatialHashTsdf(float voxelSize, float truncDist);

    /// Integrate one depth frame via projective TSDF (Curless & Levoy 1996).
    /// Only allocates voxels within the truncation band of observed surfaces.
    void integrate(const DepthFrame &frame);

    /// Extract a triangle mesh via Marching Cubes on occupied voxels only.
    TriangleMesh extractMesh() const;

    /// Compute SDF gradient at a grid position (central differences).
    QVector3D sdfGradient(const VoxelKey &key) const;

    // Voxel access
    const SparseVoxel *findVoxel(const VoxelKey &key) const;
    SparseVoxel       &voxelAt(const VoxelKey &key);

    // Coordinate conversion
    VoxelKey  worldToKey(const QVector3D &worldPos) const;
    QVector3D keyToWorld(const VoxelKey &key) const;

    // Statistics
    int   occupiedVoxels() const;
    float voxelSize() const { return voxelSize_; }
    float truncDist() const { return truncDist_; }
    const SparseVoxelMap &voxels() const { return voxels_; }

private:
    float voxelSize_;
    float truncDist_;
    SparseVoxelMap voxels_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Convenience factory
// ─────────────────────────────────────────────────────────────────────────────

/// Build a sparse TSDF from multiple depth frames with automatic voxel size.
/// @param voxelSize  Side length of each cubic voxel (scene units).
/// @param truncDist  Truncation distance δ (scene units).
SpatialHashTsdf createSparseFromDepthFrames(
    const QVector<DepthFrame> &frames,
    float voxelSize,
    float truncDist);

} // namespace laserapp
