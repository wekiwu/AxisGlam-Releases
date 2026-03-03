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
    if (mesh_ && mesh_->isValid()) {
        rebuildSpatialIndex();
        recomputeNormals();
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
// Raycasting (Möller–Trumbore)
// ============================================================================

bool SculptEngine::raycast(const QVector3D &rayOrigin, const QVector3D &rayDir,
                            QVector3D &hitPoint, QVector3D &hitNormal, float &hitDist) const {
    if (!mesh_ || !mesh_->isValid()) return false;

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

    for (int t = 0; t < mesh_->indices.size(); t += 3) {
        int i0 = mesh_->indices[t];
        int i1 = mesh_->indices[t + 1];
        int i2 = mesh_->indices[t + 2];

        auto addNeighbor = [&](int v, int n) {
            if (!neighborCache_[v].contains(n))
                neighborCache_[v].append(n);
        };
        addNeighbor(i0, i1); addNeighbor(i0, i2);
        addNeighbor(i1, i0); addNeighbor(i1, i2);
        addNeighbor(i2, i0); addNeighbor(i2, i1);
    }

    neighborCacheDirty_ = false;
}

} // namespace laserapp
