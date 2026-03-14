// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sculpt_engine.h"
#include "subdivision.h"

#include <QtMath>
#include <QHash>
#include <cmath>
#include <algorithm>
#include <limits>

namespace laserapp {

// ============================================================================
// SpatialGrid Implementation
// ============================================================================

void SpatialGrid::build(const QVector<QVector3D> &vertices, float cellSize) {
    vertices_ = &vertices;
    cellSize_ = qMax(cellSize, 0.001f);

    if (vertices.isEmpty()) {
        cells_.clear();
        gridDimX_ = gridDimY_ = gridDimZ_ = 0;
        return;
    }

    // Compute AABB
    QVector3D bmin = vertices[0], bmax = vertices[0];
    for (int i = 1; i < vertices.size(); ++i) {
        const QVector3D &v = vertices[i];
        bmin.setX(qMin(bmin.x(), v.x()));
        bmin.setY(qMin(bmin.y(), v.y()));
        bmin.setZ(qMin(bmin.z(), v.z()));
        bmax.setX(qMax(bmax.x(), v.x()));
        bmax.setY(qMax(bmax.y(), v.y()));
        bmax.setZ(qMax(bmax.z(), v.z()));
    }

    // Expand slightly to avoid edge cases
    gridMin_ = bmin - QVector3D(cellSize_, cellSize_, cellSize_);
    QVector3D range = bmax - gridMin_ + QVector3D(cellSize_ * 2, cellSize_ * 2, cellSize_ * 2);

    gridDimX_ = qMax(1, int(std::ceil(range.x() / cellSize_)));
    gridDimY_ = qMax(1, int(std::ceil(range.y() / cellSize_)));
    gridDimZ_ = qMax(1, int(std::ceil(range.z() / cellSize_)));

    // Clamp to prevent insane memory use
    if (qint64(gridDimX_) * gridDimY_ * gridDimZ_ > 4000000) {
        float scale = std::cbrt(float(qint64(gridDimX_) * gridDimY_ * gridDimZ_) / 4000000.0f);
        cellSize_ *= scale;
        gridDimX_ = qMax(1, int(std::ceil(range.x() / cellSize_)));
        gridDimY_ = qMax(1, int(std::ceil(range.y() / cellSize_)));
        gridDimZ_ = qMax(1, int(std::ceil(range.z() / cellSize_)));
    }

    cells_.clear();
    cells_.resize(gridDimX_ * gridDimY_ * gridDimZ_);

    for (int i = 0; i < vertices.size(); ++i) {
        int cx, cy, cz;
        worldToCell(vertices[i], cx, cy, cz);
        int ci = cellIndex(cx, cy, cz);
        if (ci >= 0 && ci < cells_.size())
            cells_[ci].vertexIndices.append(i);
    }
}

QVector<int> SpatialGrid::queryRadius(const QVector3D &center, float radius) const {
    QVector<int> result;
    if (!vertices_ || cells_.isEmpty())
        return result;

    float radiusSq = radius * radius;

    int cxMin, cyMin, czMin, cxMax, cyMax, czMax;
    worldToCell(center - QVector3D(radius, radius, radius), cxMin, cyMin, czMin);
    worldToCell(center + QVector3D(radius, radius, radius), cxMax, cyMax, czMax);

    cxMin = qMax(0, cxMin); cyMin = qMax(0, cyMin); czMin = qMax(0, czMin);
    cxMax = qMin(gridDimX_ - 1, cxMax);
    cyMax = qMin(gridDimY_ - 1, cyMax);
    czMax = qMin(gridDimZ_ - 1, czMax);

    for (int cz = czMin; cz <= czMax; ++cz) {
        for (int cy = cyMin; cy <= cyMax; ++cy) {
            for (int cx = cxMin; cx <= cxMax; ++cx) {
                int ci = cellIndex(cx, cy, cz);
                if (ci < 0 || ci >= cells_.size()) continue;
                const auto &cell = cells_[ci];
                for (int vi : cell.vertexIndices) {
                    float dSq = ((*vertices_)[vi] - center).lengthSquared();
                    if (dSq <= radiusSq)
                        result.append(vi);
                }
            }
        }
    }

    return result;
}

QVector<int> SpatialGrid::queryBox(const QVector3D &bmin, const QVector3D &bmax) const {
    QVector<int> result;
    if (!vertices_ || cells_.isEmpty()) return result;

    int cxMin, cyMin, czMin, cxMax, cyMax, czMax;
    worldToCell(bmin, cxMin, cyMin, czMin);
    worldToCell(bmax, cxMax, cyMax, czMax);
    cxMin = qMax(0, cxMin); cyMin = qMax(0, cyMin); czMin = qMax(0, czMin);
    cxMax = qMin(gridDimX_ - 1, cxMax);
    cyMax = qMin(gridDimY_ - 1, cyMax);
    czMax = qMin(gridDimZ_ - 1, czMax);

    for (int cz = czMin; cz <= czMax; ++cz)
        for (int cy = cyMin; cy <= cyMax; ++cy)
            for (int cx = cxMin; cx <= cxMax; ++cx) {
                int ci = cellIndex(cx, cy, cz);
                if (ci < 0 || ci >= cells_.size()) continue;
                for (int vi : cells_[ci].vertexIndices) {
                    const QVector3D &v = (*vertices_)[vi];
                    if (v.x() >= bmin.x() && v.x() <= bmax.x() &&
                        v.y() >= bmin.y() && v.y() <= bmax.y() &&
                        v.z() >= bmin.z() && v.z() <= bmax.z())
                        result.append(vi);
                }
            }
    return result;
}

int SpatialGrid::cellIndex(int cx, int cy, int cz) const {
    if (cx < 0 || cx >= gridDimX_ || cy < 0 || cy >= gridDimY_ || cz < 0 || cz >= gridDimZ_)
        return -1;
    return (cz * gridDimY_ + cy) * gridDimX_ + cx;
}

void SpatialGrid::worldToCell(const QVector3D &pos, int &cx, int &cy, int &cz) const {
    QVector3D rel = pos - gridMin_;
    cx = int(std::floor(rel.x() / cellSize_));
    cy = int(std::floor(rel.y() / cellSize_));
    cz = int(std::floor(rel.z() / cellSize_));
}

// ============================================================================
// SculptEngine Implementation
// ============================================================================

SculptEngine::SculptEngine() = default;
SculptEngine::~SculptEngine() = default;

void SculptEngine::setMesh(TriangleMesh *mesh) {
    mesh_ = mesh;
    neighborCacheDirty_ = true;
    undoStack_.clear();
    redoStack_.clear();
    strokeApplyCount_ = 0;
    if (mesh_ && mesh_->isValid()) {
        rebuildSpatialIndex();
        recomputeNormals();
        buildBvh();
    } else {
        bvhNodes_.clear();
        bvhTriIndices_.clear();
    }
}

void SculptEngine::rebuildSpatialIndex() {
    if (!mesh_ || !mesh_->isValid()) return;

    // Use cell size proportional to mesh extent
    QVector3D bmin = mesh_->vertices[0], bmax = mesh_->vertices[0];
    for (const auto &v : mesh_->vertices) {
        bmin.setX(qMin(bmin.x(), v.x()));
        bmin.setY(qMin(bmin.y(), v.y()));
        bmin.setZ(qMin(bmin.z(), v.z()));
        bmax.setX(qMax(bmax.x(), v.x()));
        bmax.setY(qMax(bmax.y(), v.y()));
        bmax.setZ(qMax(bmax.z(), v.z()));
    }

    float extent = (bmax - bmin).length();
    // Target ~20 cells across each axis
    float cellSize = qMax(extent / 20.0f, 0.5f);
    grid_.build(mesh_->vertices, cellSize);
}

void SculptEngine::recomputeNormals() {
    if (!mesh_ || !mesh_->isValid()) {
        normals_.clear();
        return;
    }
    normals_ = subdivision::computeAreaWeightedNormals(*mesh_);
}

// ============================================================================
// Brush Strokes
// ============================================================================

void SculptEngine::beginStroke() {
    if (!mesh_ || inStroke_) return;
    inStroke_ = true;
    strokeApplyCount_ = 0;

    // Save undo snapshot
    UndoSnapshot snap;
    snap.vertices = mesh_->vertices;
    undoStack_.append(snap);
    if (undoStack_.size() > kMaxUndoSteps)
        undoStack_.removeFirst();
    redoStack_.clear();
}

void SculptEngine::endStroke() {
    if (!inStroke_) return;
    inStroke_ = false;
    strokeApplyCount_ = 0;

    // Rebuild spatial index and normals after stroke completes
    rebuildSpatialIndex();
    recomputeNormals();
    neighborCacheDirty_ = true;
}

float SculptEngine::falloff(float distSq, float radiusSq) {
    // Smooth cubic falloff: (1 - (d/r)^2)^2
    float t = 1.0f - distSq / radiusSq;
    return t * t;
}

void SculptEngine::applyBrush(const SculptParams &params,
                               const QVector3D &hitPoint,
                               const QVector3D &viewDir,
                               const QVector3D &delta) {
    if (!mesh_ || !mesh_->isValid()) return;

    applyBrushWithMirror(params, hitPoint, viewDir, delta);

    // Periodically refresh normals and spatial grid mid-stroke
    ++strokeApplyCount_;
    if (strokeApplyCount_ % 8 == 0) {
        recomputeNormals();
    }
    if (strokeApplyCount_ % 16 == 0) {
        rebuildSpatialIndex();
    }
}

void SculptEngine::applyBrushWithMirror(const SculptParams &params,
                                         const QVector3D &hitPoint,
                                         const QVector3D &viewDir,
                                         const QVector3D &delta) {
    // Primary stroke
    auto affected = grid_.queryRadius(hitPoint, params.radius);
    float radiusSq = params.radius * params.radius;

    // Compute average normal of affected area for flatten/clay brushes
    QVector3D avgNormal(0, 0, 0);
    for (int vi : affected) {
        if (vi < normals_.size())
            avgNormal += normals_[vi];
    }
    if (avgNormal.lengthSquared() > 1e-8f)
        avgNormal.normalize();
    else
        avgNormal = QVector3D(0, 0, 1);

    for (int vi : affected) {
        float dSq = (mesh_->vertices[vi] - hitPoint).lengthSquared();
        applyBrushToVertex(vi, params, hitPoint, avgNormal, delta, dSq);
    }

    // Mirror strokes
    auto mirrorApply = [&](const QVector3D &mirroredHit, const QVector3D &mirroredDelta) {
        auto mirrorAffected = grid_.queryRadius(mirroredHit, params.radius);
        QVector3D mirrorAvgN(0, 0, 0);
        for (int vi : mirrorAffected) {
            if (vi < normals_.size())
                mirrorAvgN += normals_[vi];
        }
        if (mirrorAvgN.lengthSquared() > 1e-8f)
            mirrorAvgN.normalize();
        else
            mirrorAvgN = QVector3D(0, 0, 1);

        for (int vi : mirrorAffected) {
            float dSq = (mesh_->vertices[vi] - mirroredHit).lengthSquared();
            applyBrushToVertex(vi, params, mirroredHit, mirrorAvgN, mirroredDelta, dSq);
        }
    };

    if (params.mirrorX) {
        QVector3D mHit(-hitPoint.x(), hitPoint.y(), hitPoint.z());
        QVector3D mDelta(-delta.x(), delta.y(), delta.z());
        mirrorApply(mHit, mDelta);
    }
    if (params.mirrorY) {
        QVector3D mHit(hitPoint.x(), -hitPoint.y(), hitPoint.z());
        QVector3D mDelta(delta.x(), -delta.y(), delta.z());
        mirrorApply(mHit, mDelta);
    }
    if (params.mirrorZ) {
        QVector3D mHit(hitPoint.x(), hitPoint.y(), -hitPoint.z());
        QVector3D mDelta(delta.x(), delta.y(), -delta.z());
        mirrorApply(mHit, mDelta);
    }
}

void SculptEngine::applyBrushToVertex(int vertIdx, const SculptParams &params,
                                       const QVector3D &center, const QVector3D &planeNormal,
                                       const QVector3D &delta, float distSq) {
    float radiusSq = params.radius * params.radius;
    if (distSq > radiusSq) return;

    float weight = falloff(distSq, radiusSq) * params.strength;
    float sign = params.invert ? -1.0f : 1.0f;

    QVector3D &pos = mesh_->vertices[vertIdx];
    QVector3D normal = (vertIdx < normals_.size()) ? normals_[vertIdx] : QVector3D(0, 0, 1);

    switch (params.brush) {
    case SculptBrush::Grab:
        pos += delta * weight;
        break;

    case SculptBrush::Smooth: {
        ensureNeighborCache();
        if (vertIdx >= neighborCache_.size()) break;
        const auto &neighbors = neighborCache_[vertIdx];
        if (neighbors.isEmpty()) break;
        QVector3D avg(0, 0, 0);
        for (int ni : neighbors)
            avg += mesh_->vertices[ni];
        avg /= float(neighbors.size());
        pos += (avg - pos) * weight * sign;
        break;
    }

    case SculptBrush::Inflate:
        pos += normal * weight * params.radius * 0.05f * sign;
        break;

    case SculptBrush::Flatten: {
        // Project vertex onto the plane at brush center with planeNormal
        float dist = QVector3D::dotProduct(pos - center, planeNormal);
        pos -= planeNormal * dist * weight * sign;
        break;
    }

    case SculptBrush::Crease:
        // Pull inward along normal (negative inflate)
        pos -= normal * weight * params.radius * 0.05f * sign;
        break;

    case SculptBrush::Pinch: {
        // Pull toward brush center along the tangent plane
        QVector3D toCenter = center - pos;
        // Remove the normal component to stay on the surface
        toCenter -= QVector3D::dotProduct(toCenter, normal) * normal;
        pos += toCenter * weight * 0.3f * sign;
        break;
    }

    case SculptBrush::Clay:
        // Add material: push along averaged normal
        pos += planeNormal * weight * params.radius * 0.03f * sign;
        break;

    case SculptBrush::Scrape: {
        // Only affect vertices above the plane
        float dist = QVector3D::dotProduct(pos - center, planeNormal);
        if ((sign > 0 && dist > 0) || (sign < 0 && dist < 0)) {
            pos -= planeNormal * dist * weight * sign;
        }
        break;
    }
    }
}

// ============================================================================
// Undo / Redo
// ============================================================================

bool SculptEngine::undo() {
    if (undoStack_.isEmpty() || !mesh_) return false;

    UndoSnapshot redo;
    redo.vertices = mesh_->vertices;
    redoStack_.append(redo);

    mesh_->vertices = undoStack_.last().vertices;
    undoStack_.removeLast();

    rebuildSpatialIndex();
    recomputeNormals();
    neighborCacheDirty_ = true;
    return true;
}

bool SculptEngine::redo() {
    if (redoStack_.isEmpty() || !mesh_) return false;

    UndoSnapshot undo;
    undo.vertices = mesh_->vertices;
    undoStack_.append(undo);

    mesh_->vertices = redoStack_.last().vertices;
    redoStack_.removeLast();

    rebuildSpatialIndex();
    recomputeNormals();
    neighborCacheDirty_ = true;
    return true;
}

// ============================================================================
// BVH Construction for Accelerated Raycasting
// ============================================================================

void SculptEngine::buildBvh() {
    bvhNodes_.clear();
    bvhTriIndices_.clear();
    if (!mesh_ || !mesh_->isValid()) return;

    int triCount = mesh_->indices.size() / 3;
    bvhTriIndices_.resize(triCount);
    for (int i = 0; i < triCount; ++i) bvhTriIndices_[i] = i;

    // Compute centroids
    QVector<QVector3D> centroids(triCount);
    for (int i = 0; i < triCount; ++i) {
        int base = i * 3;
        centroids[i] = (mesh_->vertices[mesh_->indices[base]] +
                        mesh_->vertices[mesh_->indices[base + 1]] +
                        mesh_->vertices[mesh_->indices[base + 2]]) / 3.0f;
    }

    // Build recursively using a stack
    struct BuildTask { int nodeIdx, start, count; };
    bvhNodes_.reserve(triCount * 2);

    auto computeAABB = [&](int start, int count, QVector3D &bmin, QVector3D &bmax) {
        bmin = QVector3D(1e30f, 1e30f, 1e30f);
        bmax = QVector3D(-1e30f, -1e30f, -1e30f);
        for (int i = start; i < start + count; ++i) {
            int ti = bvhTriIndices_[i];
            for (int j = 0; j < 3; ++j) {
                const QVector3D &v = mesh_->vertices[mesh_->indices[ti * 3 + j]];
                bmin.setX(qMin(bmin.x(), v.x())); bmin.setY(qMin(bmin.y(), v.y())); bmin.setZ(qMin(bmin.z(), v.z()));
                bmax.setX(qMax(bmax.x(), v.x())); bmax.setY(qMax(bmax.y(), v.y())); bmax.setZ(qMax(bmax.z(), v.z()));
            }
        }
    };

    QVector<BuildTask> stack;
    BvhNode root;
    computeAABB(0, triCount, root.bmin, root.bmax);
    root.triStart = 0; root.triCount = triCount;
    bvhNodes_.append(root);
    stack.append({0, 0, triCount});

    while (!stack.isEmpty()) {
        auto task = stack.takeLast();
        auto &node = bvhNodes_[task.nodeIdx];

        if (task.count <= 4) {
            node.triStart = task.start;
            node.triCount = task.count;
            continue;
        }

        // Split along longest axis using midpoint
        QVector3D extent = node.bmax - node.bmin;
        int axis = 0;
        if (extent.y() > extent.x()) axis = 1;
        if (extent.z() > (axis == 0 ? extent.x() : extent.y())) axis = 2;

        float mid = (axis == 0 ? node.bmin.x() + node.bmax.x() :
                     axis == 1 ? node.bmin.y() + node.bmax.y() :
                     node.bmin.z() + node.bmax.z()) * 0.5f;

        // Partition
        int i = task.start, j = task.start + task.count - 1;
        while (i <= j) {
            float cv = (axis == 0 ? centroids[bvhTriIndices_[i]].x() :
                        axis == 1 ? centroids[bvhTriIndices_[i]].y() :
                        centroids[bvhTriIndices_[i]].z());
            if (cv < mid) { ++i; }
            else { std::swap(bvhTriIndices_[i], bvhTriIndices_[j]); --j; }
        }

        int leftCount = i - task.start;
        if (leftCount == 0 || leftCount == task.count) {
            // Can't split further, make leaf
            node.triStart = task.start;
            node.triCount = task.count;
            continue;
        }

        int rightCount = task.count - leftCount;

        BvhNode leftNode, rightNode;
        computeAABB(task.start, leftCount, leftNode.bmin, leftNode.bmax);
        computeAABB(task.start + leftCount, rightCount, rightNode.bmin, rightNode.bmax);

        int leftIdx = bvhNodes_.size();
        bvhNodes_.append(leftNode);
        int rightIdx = bvhNodes_.size();
        bvhNodes_.append(rightNode);

        bvhNodes_[task.nodeIdx].left = leftIdx;
        bvhNodes_[task.nodeIdx].right = rightIdx;
        bvhNodes_[task.nodeIdx].triStart = -1;
        bvhNodes_[task.nodeIdx].triCount = 0;

        stack.append({leftIdx, task.start, leftCount});
        stack.append({rightIdx, task.start + leftCount, rightCount});
    }
}

static bool rayAABBIntersect(const QVector3D &rayOrig, const QVector3D &invDir,
                              const QVector3D &bmin, const QVector3D &bmax, float maxT) {
    float t1 = (bmin.x() - rayOrig.x()) * invDir.x();
    float t2 = (bmax.x() - rayOrig.x()) * invDir.x();
    float t3 = (bmin.y() - rayOrig.y()) * invDir.y();
    float t4 = (bmax.y() - rayOrig.y()) * invDir.y();
    float t5 = (bmin.z() - rayOrig.z()) * invDir.z();
    float t6 = (bmax.z() - rayOrig.z()) * invDir.z();
    float tmin = qMax(qMax(qMin(t1, t2), qMin(t3, t4)), qMin(t5, t6));
    float tmax = qMin(qMin(qMax(t1, t2), qMax(t3, t4)), qMax(t5, t6));
    return tmax >= qMax(0.0f, tmin) && tmin < maxT;
}

bool SculptEngine::raycastBvh(int nodeIdx, const QVector3D &rayOrig, const QVector3D &rayDir,
                               float &closestT, QVector3D &hitPoint, QVector3D &hitNormal) const {
    if (nodeIdx < 0 || nodeIdx >= bvhNodes_.size()) return false;
    const auto &node = bvhNodes_[nodeIdx];

    const float EPSILON = 1e-7f;
    auto safeInv = [](float v, float eps) {
        return (std::fabs(v) > eps) ? (1.0f / v) : std::copysign(1.0f / eps, v);
    };
    QVector3D invDir(safeInv(rayDir.x(), EPSILON),
                     safeInv(rayDir.y(), EPSILON),
                     safeInv(rayDir.z(), EPSILON));

    if (!rayAABBIntersect(rayOrig, invDir, node.bmin, node.bmax, closestT))
        return false;

    bool found = false;

    if (node.triCount > 0) {
        // Leaf: test triangles
        for (int i = node.triStart; i < node.triStart + node.triCount; ++i) {
            int ti = bvhTriIndices_[i];
            int base = ti * 3;
            const QVector3D &v0 = mesh_->vertices[mesh_->indices[base]];
            const QVector3D &v1 = mesh_->vertices[mesh_->indices[base + 1]];
            const QVector3D &v2 = mesh_->vertices[mesh_->indices[base + 2]];

            QVector3D edge1 = v1 - v0, edge2 = v2 - v0;
            QVector3D h = QVector3D::crossProduct(rayDir, edge2);
            float a = QVector3D::dotProduct(edge1, h);
            if (a > -EPSILON && a < EPSILON) continue;

            float f = 1.0f / a;
            QVector3D s = rayOrig - v0;
            float u = f * QVector3D::dotProduct(s, h);
            if (u < 0.0f || u > 1.0f) continue;

            QVector3D q = QVector3D::crossProduct(s, edge1);
            float v = f * QVector3D::dotProduct(rayDir, q);
            if (v < 0.0f || u + v > 1.0f) continue;

            float tVal = f * QVector3D::dotProduct(edge2, q);
            if (tVal > EPSILON && tVal < closestT) {
                closestT = tVal;
                hitPoint = rayOrig + rayDir * tVal;
                hitNormal = QVector3D::crossProduct(edge1, edge2).normalized();
                found = true;
            }
        }
    } else {
        // Internal: recurse into children
        if (node.left >= 0)
            found |= raycastBvh(node.left, rayOrig, rayDir, closestT, hitPoint, hitNormal);
        if (node.right >= 0)
            found |= raycastBvh(node.right, rayOrig, rayDir, closestT, hitPoint, hitNormal);
    }
    return found;
}

// ============================================================================
// Raycasting — BVH accelerated with brute-force fallback
// ============================================================================

bool SculptEngine::raycast(const QVector3D &rayOrigin, const QVector3D &rayDir,
                            QVector3D &hitPoint, QVector3D &hitNormal, float &hitDist) const {
    if (!mesh_ || !mesh_->isValid()) return false;

    // Use BVH if available
    if (!bvhNodes_.isEmpty()) {
        float closestT = std::numeric_limits<float>::max();
        bool found = raycastBvh(
            0, rayOrigin, rayDir, closestT, hitPoint, hitNormal);
        if (found) hitDist = closestT;
        return found;
    }

    // Fallback brute-force for small meshes / before BVH built
    const float EPSILON = 1e-7f;
    float closestT = std::numeric_limits<float>::max();
    bool found = false;

    for (int t = 0; t < mesh_->indices.size(); t += 3) {
        const QVector3D &v0 = mesh_->vertices[mesh_->indices[t]];
        const QVector3D &v1 = mesh_->vertices[mesh_->indices[t + 1]];
        const QVector3D &v2 = mesh_->vertices[mesh_->indices[t + 2]];

        QVector3D edge1 = v1 - v0;
        QVector3D edge2 = v2 - v0;
        QVector3D h = QVector3D::crossProduct(rayDir, edge2);
        float a = QVector3D::dotProduct(edge1, h);

        if (a > -EPSILON && a < EPSILON) continue;

        float f = 1.0f / a;
        QVector3D s = rayOrigin - v0;
        float u = f * QVector3D::dotProduct(s, h);
        if (u < 0.0f || u > 1.0f) continue;

        QVector3D q = QVector3D::crossProduct(s, edge1);
        float v = f * QVector3D::dotProduct(rayDir, q);
        if (v < 0.0f || u + v > 1.0f) continue;

        float tVal = f * QVector3D::dotProduct(edge2, q);
        if (tVal > EPSILON && tVal < closestT) {
            closestT = tVal;
            hitPoint = rayOrigin + rayDir * tVal;
            hitNormal = QVector3D::crossProduct(edge1, edge2).normalized();
            found = true;
        }
    }

    if (found) {
        hitDist = closestT;
    }
    return found;
}

// ============================================================================
// Neighbor Cache (for Smooth brush)
// ============================================================================

void SculptEngine::ensureNeighborCache() {
    if (!neighborCacheDirty_ || !mesh_) return;

    int nVerts = mesh_->vertices.size();
    neighborCache_.clear();
    neighborCache_.resize(nVerts);

    // Use temporary QSet for O(1) lookups, then copy to QVector
    QVector<QSet<int>> tempSets(nVerts);
    for (int t = 0; t < mesh_->indices.size(); t += 3) {
        int i0 = mesh_->indices[t];
        int i1 = mesh_->indices[t + 1];
        int i2 = mesh_->indices[t + 2];
        tempSets[i0].insert(i1); tempSets[i0].insert(i2);
        tempSets[i1].insert(i0); tempSets[i1].insert(i2);
        tempSets[i2].insert(i0); tempSets[i2].insert(i1);
    }
    for (int i = 0; i < nVerts; ++i)
        neighborCache_[i] = QVector<int>(tempSets[i].begin(), tempSets[i].end());

    neighborCacheDirty_ = false;
}

// ============================================================================
// Adaptive Remesh (Dynamic Topology)
// ============================================================================

int SculptEngine::adaptiveRemesh(const QVector3D &center, float radius) {
    if (!mesh_ || !dyntopoEnabled_) return 0;

    float maxEdgeLen = dyntopoDetail_ * 1.5f;
    float minEdgeLen = dyntopoDetail_ * 0.5f;
    float maxEdgeLenSq = maxEdgeLen * maxEdgeLen;
    float minEdgeLenSq = minEdgeLen * minEdgeLen;
    float radiusSq = radius * radius;
    int changes = 0;

    // Pass 1: Split long edges
    int triCount = mesh_->indices.size() / 3;
    for (int ti = 0; ti < triCount; ++ti) {
        int i0 = mesh_->indices[ti * 3];
        int i1 = mesh_->indices[ti * 3 + 1];
        int i2 = mesh_->indices[ti * 3 + 2];

        const QVector3D &v0 = mesh_->vertices[i0];
        const QVector3D &v1 = mesh_->vertices[i1];
        const QVector3D &v2 = mesh_->vertices[i2];

        // Only process triangles near the brush
        QVector3D triCenter = (v0 + v1 + v2) / 3.0f;
        if ((triCenter - center).lengthSquared() > radiusSq * 4.0f) continue;

        // Find longest edge
        float d01 = (v1 - v0).lengthSquared();
        float d12 = (v2 - v1).lengthSquared();
        float d20 = (v0 - v2).lengthSquared();

        int splitA = -1, splitB = -1, opposite = -1;
        float longestSq = 0.0f;
        if (d01 > d12 && d01 > d20 && d01 > maxEdgeLenSq) {
            splitA = i0; splitB = i1; opposite = i2; longestSq = d01;
        } else if (d12 > d01 && d12 > d20 && d12 > maxEdgeLenSq) {
            splitA = i1; splitB = i2; opposite = i0; longestSq = d12;
        } else if (d20 > maxEdgeLenSq) {
            splitA = i2; splitB = i0; opposite = i1; longestSq = d20;
        }

        if (splitA < 0) continue;

        // Insert midpoint vertex
        QVector3D midPos = (mesh_->vertices[splitA] + mesh_->vertices[splitB]) * 0.5f;
        int midIdx = mesh_->vertices.size();
        mesh_->vertices.append(midPos);

        // Replace original triangle: (opposite, splitA, mid)
        mesh_->indices[ti * 3]     = opposite;
        mesh_->indices[ti * 3 + 1] = splitA;
        mesh_->indices[ti * 3 + 2] = midIdx;

        // Add new triangle: (opposite, mid, splitB)
        mesh_->indices.append(opposite);
        mesh_->indices.append(midIdx);
        mesh_->indices.append(splitB);

        ++changes;
    }

    // Pass 2: Collapse short edges (conservative — only collapse if safe)
    triCount = mesh_->indices.size() / 3;
    for (int ti = triCount - 1; ti >= 0; --ti) {
        int i0 = mesh_->indices[ti * 3];
        int i1 = mesh_->indices[ti * 3 + 1];
        int i2 = mesh_->indices[ti * 3 + 2];

        if (i0 < 0 || i1 < 0 || i2 < 0) continue;
        if (i0 >= mesh_->vertices.size() || i1 >= mesh_->vertices.size() || i2 >= mesh_->vertices.size()) continue;

        const QVector3D &v0 = mesh_->vertices[i0];
        const QVector3D &v1 = mesh_->vertices[i1];
        const QVector3D &v2 = mesh_->vertices[i2];

        QVector3D triCenter = (v0 + v1 + v2) / 3.0f;
        if ((triCenter - center).lengthSquared() > radiusSq * 4.0f) continue;

        // Find shortest edge
        float d01 = (v1 - v0).lengthSquared();
        float d12 = (v2 - v1).lengthSquared();
        float d20 = (v0 - v2).lengthSquared();

        int collapseA = -1, collapseB = -1;
        if (d01 < d12 && d01 < d20 && d01 < minEdgeLenSq) {
            collapseA = i0; collapseB = i1;
        } else if (d12 < d01 && d12 < d20 && d12 < minEdgeLenSq) {
            collapseA = i1; collapseB = i2;
        } else if (d20 < minEdgeLenSq) {
            collapseA = i2; collapseB = i0;
        }

        if (collapseA < 0) continue;

        // Collapse: move collapseA to midpoint, replace all refs of collapseB with collapseA
        mesh_->vertices[collapseA] = (mesh_->vertices[collapseA] + mesh_->vertices[collapseB]) * 0.5f;

        // Replace all occurrences of collapseB with collapseA
        for (int &idx : mesh_->indices) {
            if (idx == collapseB) idx = collapseA;
        }

        // Remove degenerate triangles (any triangle with duplicate vertex indices)
        for (int ri = mesh_->indices.size() / 3 - 1; ri >= 0; --ri) {
            int a = mesh_->indices[ri * 3];
            int b = mesh_->indices[ri * 3 + 1];
            int c = mesh_->indices[ri * 3 + 2];
            if (a == b || b == c || a == c) {
                // Remove this triangle
                mesh_->indices.remove(ri * 3, 3);
            }
        }

        ++changes;
        break; // Only one collapse per frame to avoid cascading issues
    }

    if (changes > 0) {
        // Rebuild spatial structures after topology change
        normals_.resize(mesh_->vertices.size());
        recomputeNormals();
        neighborCacheDirty_ = true;
        rebuildSpatialIndex();
        buildBvh();
    }

    return changes;
}

} // namespace laserapp
