// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"
#include <QVector3D>
#include <QVector>
#include <functional>

namespace laserapp {

// ============================================================================
// Sculpt Brush Types
// ============================================================================

enum class SculptBrush {
    Grab,       ///< Pull vertices under brush in stroke direction
    Smooth,     ///< Average vertex positions with neighbors
    Inflate,    ///< Push vertices outward along their normals
    Flatten,    ///< Flatten vertices toward a plane
    Crease,     ///< Pull vertices inward along normals (inverse inflate)
    Pinch,      ///< Pull vertices toward brush center
    Clay,       ///< Add material (push along averaged normal)
    Scrape,     ///< Flatten toward a defined plane from above
};

// ============================================================================
// Sculpt Stroke Parameters
// ============================================================================

struct SculptParams {
    SculptBrush brush = SculptBrush::Grab;
    float radius = 10.0f;       ///< Brush radius in world units (mm)
    float strength = 0.5f;      ///< Brush strength [0..1]
    bool invert = false;        ///< Invert brush effect (push instead of pull, etc.)
    bool mirrorX = false;       ///< Mirror strokes across X=0 plane
    bool mirrorY = false;       ///< Mirror strokes across Y=0 plane
    bool mirrorZ = false;       ///< Mirror strokes across Z=0 plane
};

// ============================================================================
// Spatial Grid — simple uniform grid for fast radius queries
// ============================================================================

/// Uniform spatial grid for fast neighbor/radius queries on mesh vertices.
class SpatialGrid {
public:
    SpatialGrid() = default;

    /// Build grid from vertex positions. cellSize should be ~2x brush radius.
    void build(const QVector<QVector3D> &vertices, float cellSize);

    /// Find all vertex indices within radius of center.
    QVector<int> queryRadius(const QVector3D &center, float radius) const;

    /// Find all vertex indices within the AABB.
    QVector<int> queryBox(const QVector3D &bmin, const QVector3D &bmax) const;

    bool isBuilt() const { return !cells_.isEmpty(); }

private:
    struct Cell {
        QVector<int> vertexIndices;
    };

    int cellIndex(int cx, int cy, int cz) const;
    void worldToCell(const QVector3D &pos, int &cx, int &cy, int &cz) const;

    QVector<Cell> cells_;
    float cellSize_ = 1.0f;
    QVector3D gridMin_;
    int gridDimX_ = 0, gridDimY_ = 0, gridDimZ_ = 0;
    const QVector<QVector3D> *vertices_ = nullptr;
};

// ============================================================================
// Sculpt Engine
// ============================================================================

/// High-performance sculpt engine that operates directly on TriangleMesh data.
/// Maintains a spatial index for fast brush queries and supports undo snapshots.
class SculptEngine {
public:
    SculptEngine();
    ~SculptEngine();

    /// Set the mesh to sculpt. Builds spatial index and computes smooth normals.
    void setMesh(TriangleMesh *mesh);

    /// Get the current mesh (may be null).
    TriangleMesh *mesh() const { return mesh_; }

    /// Rebuild spatial index (call after manual mesh modifications).
    void rebuildSpatialIndex();

    /// Recompute vertex normals from current mesh.
    void recomputeNormals();

    /// Get computed smooth normals (parallel to mesh vertices).
    const QVector<QVector3D> &normals() const { return normals_; }

    // ── Brush Strokes ──

    /// Begin a sculpt stroke (saves undo snapshot).
    void beginStroke();

    /// Apply brush at world position with given direction.
    /// @param hitPoint   World position where brush is centered
    /// @param viewDir    View direction (for grab brush screen-space offset)
    /// @param delta      Mouse delta (for grab brush displacement)
    void applyBrush(const SculptParams &params,
                    const QVector3D &hitPoint,
                    const QVector3D &viewDir = QVector3D(0, 0, -1),
                    const QVector3D &delta = QVector3D(0, 0, 0));

    /// End a sculpt stroke.
    void endStroke();

    /// Check if currently in a stroke.
    bool inStroke() const { return inStroke_; }

    // ── Dynamic Topology ──

    /// Enable/disable dynamic topology (adaptive tessellation during sculpt).
    void setDyntopoEnabled(bool enabled) { dyntopoEnabled_ = enabled; }
    bool dyntopoEnabled() const { return dyntopoEnabled_; }

    /// Set detail size for dyntopo (target edge length in world units).
    void setDyntopoDetailSize(float size) { dyntopoDetail_ = qMax(0.1f, size); }
    float dyntopoDetailSize() const { return dyntopoDetail_; }

    /// Split edges longer than maxEdgeLen, collapse edges shorter than minEdgeLen.
    /// Call after applyBrush to maintain uniform tessellation.
    /// Returns number of topology changes made.
    int adaptiveRemesh(const QVector3D &center, float radius);

    // ── Undo ──

    /// Undo last stroke (restores vertex positions).
    bool undo();

    /// Redo last undone stroke.
    bool redo();

    /// Number of available undo steps.
    int undoCount() const { return undoStack_.size(); }

    // ── Ray Intersection ──

    /// Find the closest triangle intersection with a ray.
    /// Returns true if hit, with hitPoint and hitNormal set.
    bool raycast(const QVector3D &rayOrigin, const QVector3D &rayDir,
                 QVector3D &hitPoint, QVector3D &hitNormal, float &hitDist) const;

private:
    /// Smooth falloff function: 1 at center, 0 at radius.
    static float falloff(float distSq, float radiusSq);

    /// Apply brush to a single vertex.
    void applyBrushToVertex(int vertIdx, const SculptParams &params,
                            const QVector3D &center, const QVector3D &planeNormal,
                            const QVector3D &delta, float distSq);

    /// Apply brush with optional mirroring.
    void applyBrushWithMirror(const SculptParams &params,
                              const QVector3D &hitPoint,
                              const QVector3D &viewDir,
                              const QVector3D &delta);

    /// BVH node for accelerated raycasting.
    struct BvhNode {
        QVector3D bmin, bmax;
        int left = -1, right = -1;   // child indices or -1
        int triStart = -1, triCount = 0; // leaf: range into triIndices_
    };
    void buildBvh();
    bool raycastBvh(int nodeIdx, const QVector3D &rayOrig, const QVector3D &rayDir,
                    float &closestT, QVector3D &hitPoint, QVector3D &hitNormal) const;

    TriangleMesh *mesh_ = nullptr;
    SpatialGrid grid_;
    QVector<QVector3D> normals_;
    bool inStroke_ = false;
    int strokeApplyCount_ = 0;     ///< Brush applications since last refresh

    // Dynamic topology
    bool dyntopoEnabled_ = false;
    float dyntopoDetail_ = 2.0f;   ///< Target edge length in world units

    // BVH for raycasting
    QVector<BvhNode> bvhNodes_;
    QVector<int> bvhTriIndices_;   ///< Triangle indices (each is a base index into mesh->indices)

    // Undo system
    struct UndoSnapshot {
        QVector<QVector3D> vertices;
    };
    QVector<UndoSnapshot> undoStack_;
    QVector<UndoSnapshot> redoStack_;
    static constexpr int kMaxUndoSteps = 32;

    // Neighbor cache for smooth brush
    QVector<QVector<int>> neighborCache_;
    bool neighborCacheDirty_ = true;
    void ensureNeighborCache();
};

} // namespace laserapp
