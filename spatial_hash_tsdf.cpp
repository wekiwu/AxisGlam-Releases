// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "spatial_hash_tsdf.h"
#include "tsdf_volume.h" // DepthFrame + extern MC tables
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace laserapp {

// Marching Cubes tables (defined in tsdf_volume.cpp)
extern const int kEdgeTable[256];
extern const int kTriTable[256][16];

// ═════════════════════════════════════════════════════════════════════════════
// Corner offsets and edge endpoints (Lorensen & Cline 1987 cube topology)
// ═════════════════════════════════════════════════════════════════════════════

static const int kCorner[8][3] = {
    {0,0,0},{1,0,0},{1,1,0},{0,1,0},
    {0,0,1},{1,0,1},{1,1,1},{0,1,1}
};

static const int kEdge[12][2] = {
    {0,1},{1,2},{2,3},{3,0},
    {4,5},{5,6},{6,7},{7,4},
    {0,4},{1,5},{2,6},{3,7}
};

// ═════════════════════════════════════════════════════════════════════════════
// SpatialHashTsdf
// ═════════════════════════════════════════════════════════════════════════════

SpatialHashTsdf::SpatialHashTsdf(float voxelSize, float truncDist)
    : voxelSize_(voxelSize), truncDist_(truncDist) {}

VoxelKey SpatialHashTsdf::worldToKey(const QVector3D &worldPos) const {
    return {
        static_cast<int>(std::floor(worldPos.x() / voxelSize_)),
        static_cast<int>(std::floor(worldPos.y() / voxelSize_)),
        static_cast<int>(std::floor(worldPos.z() / voxelSize_))
    };
}

QVector3D SpatialHashTsdf::keyToWorld(const VoxelKey &key) const {
    return QVector3D(
        (key.x + 0.5f) * voxelSize_,
        (key.y + 0.5f) * voxelSize_,
        (key.z + 0.5f) * voxelSize_
    );
}

const SparseVoxel *SpatialHashTsdf::findVoxel(const VoxelKey &key) const {
    auto it = voxels_.find(key);
    return (it != voxels_.end()) ? &it->second : nullptr;
}

SparseVoxel &SpatialHashTsdf::voxelAt(const VoxelKey &key) {
    return voxels_[key];
}

int SpatialHashTsdf::occupiedVoxels() const {
    return static_cast<int>(voxels_.size());
}

// ─────────────────────────────────────────────────────────────────────────────
// Depth frame integration
// ─────────────────────────────────────────────────────────────────────────────

void SpatialHashTsdf::integrate(const DepthFrame &frame) {
    if (!frame.isValid()) return;

    const float fx = frame.K[0], fy = frame.K[4];
    const float cx = frame.K[2], cy = frame.K[5];
    if (fx <= 0.0f || fy <= 0.0f) return;

    // Camera-to-world rotation & translation
    const float *R = frame.Rcw;
    const float *t = frame.tcw;
    const QVector3D camPos(t[0], t[1], t[2]);

    // World-to-camera rotation (transpose of Rcw)
    const float Rwc[9] = {
        R[0], R[3], R[6],
        R[1], R[4], R[7],
        R[2], R[5], R[8]
    };

    // For each pixel with valid depth, ray-march the truncation band
    for (int v = 0; v < frame.height; ++v) {
        for (int u = 0; u < frame.width; ++u) {
            const float d = frame.depth[v * frame.width + u];
            if (d <= 0.0f) continue;

            // Back-project pixel to world space
            const float xc = (u - cx) * d / fx;
            const float yc = (v - cy) * d / fy;
            const float zc = d;

            // Camera → world: p_world = Rcw * p_cam + tcw
            const float wx = R[0]*xc + R[1]*yc + R[2]*zc + t[0];
            const float wy = R[3]*xc + R[4]*yc + R[5]*zc + t[1];
            const float wz = R[6]*xc + R[7]*yc + R[8]*zc + t[2];
            const QVector3D surfacePt(wx, wy, wz);
            const QVector3D ray = (surfacePt - camPos).normalized();

            // Step through voxels in the truncation band [d - δ, d + δ]
            const float nearT = std::max(0.0f, d - truncDist_);
            const float farT  = d + truncDist_;

            for (float rt = nearT; rt <= farT; rt += voxelSize_ * 0.5f) {
                const QVector3D pt = camPos + ray * rt;
                const VoxelKey key = worldToKey(pt);

                // Signed distance: positive in front of surface, negative behind
                const float sdf = (d - rt) / truncDist_;
                const float tsdf = std::max(-1.0f, std::min(1.0f, sdf));

                // Inverse-depth² weighting (Curless & Levoy 1996)
                const float w = 1.0f / (d * d);

                SparseVoxel &vox = voxels_[key];
                const float oldW = vox.weight;
                const float newW = oldW + w;
                if (newW > 0.0f) {
                    vox.sdf = (vox.sdf * oldW + tsdf * w) / newW;
                }
                vox.weight = std::min(newW, 64.0f);
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// SDF gradient via central differences
// ─────────────────────────────────────────────────────────────────────────────

QVector3D SpatialHashTsdf::sdfGradient(const VoxelKey &key) const {
    auto sdfAt = [this](const VoxelKey &k) -> float {
        auto it = voxels_.find(k);
        return (it != voxels_.end() && it->second.weight > 0.0f)
                   ? it->second.sdf : 1.0f;
    };

    float dx = sdfAt({key.x+1,key.y,key.z}) - sdfAt({key.x-1,key.y,key.z});
    float dy = sdfAt({key.x,key.y+1,key.z}) - sdfAt({key.x,key.y-1,key.z});
    float dz = sdfAt({key.x,key.y,key.z+1}) - sdfAt({key.x,key.y,key.z-1});

    QVector3D grad(dx, dy, dz);
    float len = grad.length();
    return (len > 1e-8f) ? grad / len : QVector3D(0.0f, 0.0f, 1.0f);
}

// ─────────────────────────────────────────────────────────────────────────────
// Marching Cubes on sparse voxel set
// ─────────────────────────────────────────────────────────────────────────────

TriangleMesh SpatialHashTsdf::extractMesh() const {
    TriangleMesh mesh;
    if (voxels_.empty()) return mesh;

    // Candidate cube set: for each occupied voxel, it can be one of 8 corners
    // of a cube. Collect all unique cube positions that might contain a surface.
    struct CubeKey {
        int x, y, z;
        bool operator==(const CubeKey &o) const {
            return x == o.x && y == o.y && z == o.z;
        }
    };
    struct CubeKeyHash {
        std::size_t operator()(const CubeKey &k) const {
            std::size_t h = 0;
            h ^= std::hash<int>{}(k.x) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<int>{}(k.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<int>{}(k.z) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return h;
        }
    };

    std::unordered_set<CubeKey, CubeKeyHash> cubes;
    for (auto &[key, vox] : voxels_) {
        if (vox.weight <= 0.0f) continue;
        // This voxel is corner of 8 cubes at offsets (-1,-1,-1) through (0,0,0)
        for (int dz = -1; dz <= 0; ++dz)
            for (int dy = -1; dy <= 0; ++dy)
                for (int dx = -1; dx <= 0; ++dx)
                    cubes.insert({key.x + dx, key.y + dy, key.z + dz});
    }

    // Vertex cache: deduplicate vertices at shared edges
    struct EdgeKey {
        int64_t a, b;
        bool operator==(const EdgeKey &o) const { return a == o.a && b == o.b; }
    };
    struct EdgeKeyHash {
        std::size_t operator()(const EdgeKey &k) const {
            return std::hash<int64_t>{}(k.a) ^ (std::hash<int64_t>{}(k.b) << 32);
        }
    };
    std::unordered_map<EdgeKey, int, EdgeKeyHash> edgeCache;

    auto cornerHash = [](int cx, int cy, int cz) -> int64_t {
        return (static_cast<int64_t>(cx) & 0x1FFFFF)
             | ((static_cast<int64_t>(cy) & 0x1FFFFF) << 21)
             | ((static_cast<int64_t>(cz) & 0x1FFFFF) << 42);
    };

    auto sdfAt = [this](int gx, int gy, int gz) -> float {
        auto it = voxels_.find({gx, gy, gz});
        return (it != voxels_.end() && it->second.weight > 0.0f)
                   ? it->second.sdf : 1.0f;
    };

    auto weightAt = [this](int gx, int gy, int gz) -> float {
        auto it = voxels_.find({gx, gy, gz});
        return (it != voxels_.end()) ? it->second.weight : 0.0f;
    };

    for (auto &cube : cubes) {
        float cSdf[8];
        bool  anyObserved = false;

        for (int i = 0; i < 8; ++i) {
            int gx = cube.x + kCorner[i][0];
            int gy = cube.y + kCorner[i][1];
            int gz = cube.z + kCorner[i][2];
            cSdf[i] = sdfAt(gx, gy, gz);
            if (weightAt(gx, gy, gz) > 0.0f) anyObserved = true;
        }
        if (!anyObserved) continue;

        // Build cube index
        int idx = 0;
        for (int i = 0; i < 8; ++i)
            if (cSdf[i] < 0.0f) idx |= (1 << i);

        if (kEdgeTable[idx] == 0) continue;

        // Interpolate edge vertices
        int edgeVerts[12];
        for (int e = 0; e < 12; ++e) {
            edgeVerts[e] = -1;
            if (!(kEdgeTable[idx] & (1 << e))) continue;

            int c0 = kEdge[e][0], c1 = kEdge[e][1];
            int gx0 = cube.x + kCorner[c0][0], gy0 = cube.y + kCorner[c0][1],
                gz0 = cube.z + kCorner[c0][2];
            int gx1 = cube.x + kCorner[c1][0], gy1 = cube.y + kCorner[c1][1],
                gz1 = cube.z + kCorner[c1][2];

            int64_t h0 = cornerHash(gx0, gy0, gz0);
            int64_t h1 = cornerHash(gx1, gy1, gz1);
            EdgeKey ek = (h0 < h1) ? EdgeKey{h0, h1} : EdgeKey{h1, h0};

            auto cit = edgeCache.find(ek);
            if (cit != edgeCache.end()) {
                edgeVerts[e] = cit->second;
            } else {
                float v0 = cSdf[c0], v1 = cSdf[c1];
                float t = (std::abs(v1 - v0) > 1e-8f)
                              ? (-v0 / (v1 - v0)) : 0.5f;
                t = std::max(0.0f, std::min(1.0f, t));

                QVector3D p0((gx0 + 0.5f) * voxelSize_,
                             (gy0 + 0.5f) * voxelSize_,
                             (gz0 + 0.5f) * voxelSize_);
                QVector3D p1((gx1 + 0.5f) * voxelSize_,
                             (gy1 + 0.5f) * voxelSize_,
                             (gz1 + 0.5f) * voxelSize_);

                int vi = mesh.vertices.size();
                mesh.vertices.append(p0 + t * (p1 - p0));
                edgeCache[ek] = vi;
                edgeVerts[e] = vi;
            }
        }

        // Emit triangles
        for (int t = 0; kTriTable[idx][t] != -1; t += 3) {
            int e0 = kTriTable[idx][t],
                e1 = kTriTable[idx][t + 1],
                e2 = kTriTable[idx][t + 2];
            if (edgeVerts[e0] >= 0 && edgeVerts[e1] >= 0 &&
                edgeVerts[e2] >= 0) {
                mesh.indices.append(edgeVerts[e0]);
                mesh.indices.append(edgeVerts[e1]);
                mesh.indices.append(edgeVerts[e2]);
            }
        }
    }

    return mesh;
}

// ─────────────────────────────────────────────────────────────────────────────
// Factory function
// ─────────────────────────────────────────────────────────────────────────────

SpatialHashTsdf createSparseFromDepthFrames(
    const QVector<DepthFrame> &frames,
    float voxelSize,
    float truncDist)
{
    SpatialHashTsdf vol(voxelSize, truncDist);
    for (const auto &frame : frames)
        vol.integrate(frame);
    return vol;
}

} // namespace laserapp
