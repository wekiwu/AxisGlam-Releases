// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "scene_3d_document.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QMatrix4x4>
#include <QSet>
#include <QtGlobal>
#include <QtMath>

namespace laserapp {

namespace {

bool isVisibilityTimelineFeature(const QString &kind) {
    return kind == QStringLiteral("create")
        || kind == QStringLiteral("duplicate")
        || kind == QStringLiteral("boolean");
}

bool isReplayableTimelineFeature(const QString &kind) {
    return kind == QStringLiteral("create") || kind == QStringLiteral("transform");
}

int findLastReplayableFeatureIdForObject(const QVector<SceneFeature3d> &features, int objectId) {
    if (objectId < 0) return -1;
    for (int i = features.size() - 1; i >= 0; --i) {
        const auto &f = features[i];
        if (f.objectId != objectId) continue;
        if (!isReplayableTimelineFeature(f.kind)) continue;
        if (f.featureId < 0) continue;
        return f.featureId;
    }
    return -1;
}

int findLastReplayableFeatureIdForObjectBefore(const QVector<SceneFeature3d> &features, int objectId, int beforeIndex) {
    if (objectId < 0) return -1;
    const int start = qMin(beforeIndex - 1, features.size() - 1);
    for (int i = start; i >= 0; --i) {
        const auto &f = features[i];
        if (f.objectId != objectId) continue;
        if (!isReplayableTimelineFeature(f.kind)) continue;
        if (f.featureId < 0) continue;
        return f.featureId;
    }
    return -1;
}

QHash<int, int> buildFeatureIndexById(const QVector<SceneFeature3d> &features) {
    QHash<int, int> out;
    for (int i = 0; i < features.size(); ++i) {
        if (features[i].featureId >= 0) out.insert(features[i].featureId, i);
    }
    return out;
}

bool orderingHasDependencyViolations(const QVector<SceneFeature3d> &features) {
    const auto indexById = buildFeatureIndexById(features);
    for (int i = 0; i < features.size(); ++i) {
        const auto &f = features[i];
        for (int depId : f.dependsOnFeatureIds) {
            if (depId < 0) continue;
            if (!indexById.contains(depId)) continue;
            if (indexById.value(depId) >= i) {
                return true;
            }
        }
    }
    return false;
}

QString featureDisplayName(const SceneFeature3d &feature, int index) {
    const QString trimmed = feature.label.trimmed();
    if (!trimmed.isEmpty()) return trimmed;
    return QStringLiteral("Feature %1").arg(index + 1);
}

QString firstDependencyViolationReason(const QVector<SceneFeature3d> &features) {
    const auto indexById = buildFeatureIndexById(features);
    for (int i = 0; i < features.size(); ++i) {
        const auto &feature = features[i];
        for (int depId : feature.dependsOnFeatureIds) {
            if (depId < 0) continue;
            if (!indexById.contains(depId)) continue;
            const int depIndex = indexById.value(depId);
            if (depIndex < i) continue;
            return QStringLiteral("%1 depends on %2, which would come later.")
                .arg(featureDisplayName(feature, i), featureDisplayName(features[depIndex], depIndex));
        }
    }
    return QString();
}

QVector<int> sanitizeDependencyIds(const QVector<int> &rawDeps,
                                   int selfFeatureId,
                                   const QHash<int, int> &featureIndexById,
                                   int maxDependencyIndexExclusive) {
    QVector<int> out;
    out.reserve(rawDeps.size());
    QSet<int> seen;

    for (int depId : rawDeps) {
        if (depId < 0) continue;
        if (depId == selfFeatureId) continue;
        if (seen.contains(depId)) continue;

        const int depIndex = featureIndexById.value(depId, -1);
        if (depIndex < 0) continue;
        if (maxDependencyIndexExclusive >= 0 && depIndex >= maxDependencyIndexExclusive) continue;

        seen.insert(depId);
        out.append(depId);
    }

    return out;
}

} // namespace

// ============================================================================
// Constructor
// ============================================================================

Scene3dDocument::Scene3dDocument() = default;

// ============================================================================
// Object Management
// ============================================================================

int Scene3dDocument::addObject(SceneObject3d obj) {
    if (obj.objectId < 0) {
        obj.objectId = nextObjectId_++;
    } else {
        nextObjectId_ = qMax(nextObjectId_, obj.objectId + 1);
    }
    objects_.append(std::move(obj));
    return objects_.size() - 1;
}

void Scene3dDocument::removeObject(int index) {
    if (index < 0 || index >= objects_.size()) return;
    const int removedObjectId = objects_[index].objectId;
    objects_.removeAt(index);
    // Fix selection indices
    QList<int> newSel;
    for (int si : selectedIndices_) {
        if (si < index) newSel.append(si);
        else if (si > index) newSel.append(si - 1);
    }
    selectedIndices_ = newSel;

    for (auto &feature : features_) {
        if (feature.objectId == removedObjectId) {
            feature.objectId = -1;
            feature.objectIndex = -1;
            continue;
        }
        feature.objectIndex = indexForObjectId(feature.objectId);
    }
}

void Scene3dDocument::removeObjects(QList<int> indices) {
    std::sort(indices.begin(), indices.end(), std::greater<int>());
    for (int idx : indices) {
        removeObject(idx);
    }
}

SceneObject3d &Scene3dDocument::object(int index) {
    return objects_[index];
}

const SceneObject3d &Scene3dDocument::object(int index) const {
    return objects_[index];
}

int Scene3dDocument::objectCount() const {
    return objects_.size();
}

const QVector<SceneObject3d> &Scene3dDocument::objects() const {
    return objects_;
}

void Scene3dDocument::setObjects(const QVector<SceneObject3d> &objs) {
    objects_ = objs;
    int maxObjectId = 0;
    for (auto &obj : objects_) {
        if (obj.objectId < 0) {
            obj.objectId = ++maxObjectId;
        } else {
            maxObjectId = qMax(maxObjectId, obj.objectId);
        }
    }
    nextObjectId_ = maxObjectId + 1;
    for (auto &feature : features_) {
        feature.objectIndex = indexForObjectId(feature.objectId);
    }
    selectedIndices_.clear();
}

int Scene3dDocument::objectIdForIndex(int index) const {
    if (index < 0 || index >= objects_.size()) return -1;
    return objects_[index].objectId;
}

int Scene3dDocument::indexForObjectId(int objectId) const {
    if (objectId < 0) return -1;
    for (int i = 0; i < objects_.size(); ++i) {
        if (objects_[i].objectId == objectId) return i;
    }
    return -1;
}

int Scene3dDocument::addFeature(const SceneFeature3d &feature) {
    SceneFeature3d normalized = feature;
    if (normalized.featureId < 0) {
        normalized.featureId = nextFeatureId_++;
    } else {
        nextFeatureId_ = qMax(nextFeatureId_, normalized.featureId + 1);
    }
    if (normalized.objectId < 0) {
        normalized.objectId = objectIdForIndex(normalized.objectIndex);
    }
    if (normalized.objectId >= 0) {
        normalized.objectIndex = indexForObjectId(normalized.objectId);
    }

    const auto featureIndexById = buildFeatureIndexById(features_);
    normalized.dependsOnFeatureIds = sanitizeDependencyIds(
        normalized.dependsOnFeatureIds,
        normalized.featureId,
        featureIndexById,
        features_.size());

    if (normalized.dependsOnFeatureIds.isEmpty() && isReplayableTimelineFeature(normalized.kind)) {
        const int previousReplayable = findLastReplayableFeatureIdForObject(features_, normalized.objectId);
        if (previousReplayable >= 0) normalized.dependsOnFeatureIds.append(previousReplayable);
    }

    features_.append(std::move(normalized));
    return features_.size() - 1;
}

int Scene3dDocument::addFeature(const QString &kind, const QString &label, int objectIndex,
                                const QString &detailJson, int objectId,
                                const QVector<int> &dependsOnFeatureIds) {
    SceneFeature3d feature;
    feature.kind = kind;
    feature.label = label;
    feature.objectIndex = objectIndex;
    feature.objectId = objectId >= 0 ? objectId : objectIdForIndex(objectIndex);
    feature.dependsOnFeatureIds = dependsOnFeatureIds;
    if (feature.objectId >= 0) {
        feature.objectIndex = indexForObjectId(feature.objectId);
    }
    feature.suppressed = false;
    feature.detailJson = detailJson;
    return addFeature(feature);
}

const QVector<SceneFeature3d> &Scene3dDocument::features() const {
    return features_;
}

SceneFeature3d *Scene3dDocument::feature(int featureIndex) {
    if (featureIndex < 0 || featureIndex >= features_.size()) return nullptr;
    return &features_[featureIndex];
}

const SceneFeature3d *Scene3dDocument::feature(int featureIndex) const {
    if (featureIndex < 0 || featureIndex >= features_.size()) return nullptr;
    return &features_[featureIndex];
}

QString Scene3dDocument::featureMoveBlockReason(int fromIndex, int toIndex) const {
    if (fromIndex < 0 || fromIndex >= features_.size()) return QStringLiteral("Feature index is out of range.");
    if (toIndex < 0 || toIndex >= features_.size()) return QStringLiteral("Target position is out of range.");
    if (fromIndex == toIndex) return QStringLiteral("Feature is already at this position.");

    const auto &source = features_[fromIndex];
    if (!isReplayableTimelineFeature(source.kind)) return QStringLiteral("Only Create/Transform features can be reordered.");
    if (source.objectId < 0) return QStringLiteral("Feature is not linked to a valid object.");

    QVector<SceneFeature3d> reordered = features_;
    auto moved = reordered.takeAt(fromIndex);
    reordered.insert(toIndex, std::move(moved));
    if (orderingHasDependencyViolations(reordered)) {
        const QString detail = firstDependencyViolationReason(reordered);
        if (!detail.isEmpty()) return detail;
        return QStringLiteral("Move would violate feature dependency order.");
    }

    return QString();
}

bool Scene3dDocument::canMoveFeature(int fromIndex, int toIndex) const {
    return featureMoveBlockReason(fromIndex, toIndex).isEmpty();
}

bool Scene3dDocument::moveFeature(int fromIndex, int toIndex) {
    if (!canMoveFeature(fromIndex, toIndex)) return false;

    auto moved = features_.takeAt(fromIndex);
    features_.insert(toIndex, std::move(moved));
    for (auto &f : features_) {
        f.objectIndex = indexForObjectId(f.objectId);
    }
    return true;
}

bool Scene3dDocument::setFeatureSuppressed(int featureIndex, bool suppressed) {
    if (featureIndex < 0 || featureIndex >= features_.size()) return false;
    auto &feature = features_[featureIndex];
    if (feature.suppressed == suppressed) return false;
    feature.suppressed = suppressed;

    const int linkedIndex = indexForObjectId(feature.objectId);
    feature.objectIndex = linkedIndex;

    if (isVisibilityTimelineFeature(feature.kind)
        && linkedIndex >= 0 && linkedIndex < objects_.size()) {
        objects_[linkedIndex].visible = !suppressed;
    }

    return true;
}

bool Scene3dDocument::setFeatureLabel(int featureIndex, const QString &label) {
    if (featureIndex < 0 || featureIndex >= features_.size()) return false;
    const QString trimmed = label.trimmed();
    if (trimmed.isEmpty()) return false;
    if (features_[featureIndex].label == trimmed) return false;
    features_[featureIndex].label = trimmed;
    return true;
}

bool Scene3dDocument::setFeatureDetailJson(int featureIndex, const QString &detailJson) {
    if (featureIndex < 0 || featureIndex >= features_.size()) return false;
    if (features_[featureIndex].detailJson == detailJson) return false;
    features_[featureIndex].detailJson = detailJson;
    return true;
}

bool Scene3dDocument::repairFeatureDependencies() {
    bool changed = false;

    QSet<int> seenFeatureIds;
    int maxFeatureId = 0;
    for (auto &feature : features_) {
        int repairedId = feature.featureId;
        if (repairedId < 0 || seenFeatureIds.contains(repairedId)) {
            repairedId = maxFeatureId + 1;
        }
        if (feature.featureId != repairedId) {
            feature.featureId = repairedId;
            changed = true;
        }
        maxFeatureId = qMax(maxFeatureId, feature.featureId);
        seenFeatureIds.insert(feature.featureId);
    }

    const auto indexByFeatureId = buildFeatureIndexById(features_);
    for (int i = 0; i < features_.size(); ++i) {
        auto &feature = features_[i];
        const QVector<int> previous = feature.dependsOnFeatureIds;
        feature.dependsOnFeatureIds = sanitizeDependencyIds(
            feature.dependsOnFeatureIds,
            feature.featureId,
            indexByFeatureId,
            i);

        if (feature.dependsOnFeatureIds.isEmpty() && isReplayableTimelineFeature(feature.kind)) {
            const int prevId = findLastReplayableFeatureIdForObjectBefore(features_, feature.objectId, i);
            if (prevId >= 0) feature.dependsOnFeatureIds.append(prevId);
        }

        if (feature.dependsOnFeatureIds != previous) changed = true;

        const int resolvedIndex = indexForObjectId(feature.objectId);
        if (feature.objectIndex != resolvedIndex) {
            feature.objectIndex = resolvedIndex;
            changed = true;
        }
    }

    const int nextId = maxFeatureId + 1;
    if (nextFeatureId_ != nextId) {
        nextFeatureId_ = nextId;
        changed = true;
    }

    return changed;
}

QHash<int, QString> Scene3dDocument::featureReplayStatuses() const {
    QHash<int, QString> statuses;
    QSet<int> blockedObjectIds;
    const auto indexByFeatureId = buildFeatureIndexById(features_);

    for (int i = 0; i < features_.size(); ++i) {
        const auto &feature = features_[i];
        const int objectIndex = indexForObjectId(feature.objectId);
        const bool linked = feature.objectId >= 0 && objectIndex >= 0 && objectIndex < objects_.size();

        if (feature.suppressed) {
            statuses.insert(i, QStringLiteral("Suppressed"));
            continue;
        }

        if (feature.kind == QStringLiteral("sketch")) {
            statuses.insert(i, QStringLiteral("Boundary"));
            continue;
        }

        if (!linked) {
            statuses.insert(i, QStringLiteral("Unlinked"));
            continue;
        }

        if (!isReplayableTimelineFeature(feature.kind)) {
            statuses.insert(i, QStringLiteral("Boundary"));
            blockedObjectIds.insert(feature.objectId);
            continue;
        }

        bool dependencyBlocked = false;
        for (int depId : feature.dependsOnFeatureIds) {
            const int depIndex = indexByFeatureId.value(depId, -1);
            if (depIndex < 0 || depIndex >= features_.size()) {
                dependencyBlocked = true;
                break;
            }
            const QString depStatus = statuses.value(depIndex);
            if (depStatus != QStringLiteral("Active") && depStatus != QStringLiteral("Boundary")) {
                dependencyBlocked = true;
                break;
            }
        }
        if (dependencyBlocked) {
            statuses.insert(i, QStringLiteral("Blocked"));
            continue;
        }

        if (blockedObjectIds.contains(feature.objectId)) {
            statuses.insert(i, QStringLiteral("Blocked"));
            continue;
        }

        statuses.insert(i, QStringLiteral("Active"));
    }

    return statuses;
}

const Sketch3dDocument &Scene3dDocument::sketches() const {
    return sketches_;
}

Sketch3dDocument &Scene3dDocument::sketches() {
    return sketches_;
}

void Scene3dDocument::setSketches(const Sketch3dDocument &sketches) {
    sketches_ = sketches;
}

int Scene3dDocument::ensureDefaultSketchPlanes() {
    return sketches_.ensureDefaultPlanes();
}

int Scene3dDocument::addSketchPlane(const QString &name,
                                    const QVector3D &origin,
                                    const QVector3D &normal,
                                    const QVector3D &xAxis,
                                    const QVector3D &yAxis,
                                    bool makeActive) {
    SketchPlane3d plane;
    plane.name = name;
    plane.origin = origin;
    plane.normal = normal;
    plane.xAxis = xAxis;
    plane.yAxis = yAxis;

    const int index = sketches_.addPlane(plane);
    if (makeActive && index >= 0) {
        sketches_.setActivePlaneByIndex(index);
    }
    return index;
}

int Scene3dDocument::activeSketchPlaneId() const {
    return sketches_.activePlaneId();
}

bool Scene3dDocument::setActiveSketchPlaneId(int planeId) {
    return sketches_.setActivePlaneId(planeId);
}

int Scene3dDocument::addSketchPointOnActivePlane(const QVector3D &point) {
    ensureDefaultSketchPlanes();
    return sketches_.addPointOnActivePlane(point);
}

int Scene3dDocument::addSketchLineOnActivePlane(const QVector3D &a, const QVector3D &b) {
    ensureDefaultSketchPlanes();
    return sketches_.addLineOnActivePlane(a, b);
}

const SketchEntity3d *Scene3dDocument::sketchEntityById(int entityId) const {
    return sketches_.entityById(entityId);
}

int Scene3dDocument::sketchPlaneIdForEntity(int entityId) const {
    return sketches_.planeIdForEntity(entityId);
}

bool Scene3dDocument::removeSketchEntityById(int entityId) {
    const bool removed = sketches_.removeEntityById(entityId);
    if (removed && selectedSketchEntityId_ == entityId) {
        selectedSketchEntityId_ = -1;
    }
    return removed;
}

bool Scene3dDocument::setSketchEntityEndpoints(int entityId, const QVector3D &a, const QVector3D &b) {
    auto *entity = sketches_.entityById(entityId);
    if (!entity) return false;

    QVector3D nextA = a;
    QVector3D nextB = b;
    if (entity->type == SketchEntityType3d::Point) {
        nextB = nextA;
    } else if (entity->type == SketchEntityType3d::Line) {
        const QVector3D seg = nextB - nextA;
        if (seg.lengthSquared() < 1e-10f) {
            return false;
        }
    }

    const bool unchanged = (entity->a - nextA).lengthSquared() < 1e-10f
        && (entity->b - nextB).lengthSquared() < 1e-10f;
    if (unchanged) return false;

    entity->a = nextA;
    entity->b = nextB;
    return true;
}

int Scene3dDocument::selectedSketchEntityId() const {
    return selectedSketchEntityId_;
}

void Scene3dDocument::setSelectedSketchEntityId(int entityId) {
    selectedSketchEntityId_ = entityId;
}

// ============================================================================
// Selection
// ============================================================================

QList<int> Scene3dDocument::selectedIndices() const {
    return selectedIndices_;
}

void Scene3dDocument::setSelectedIndices(const QList<int> &indices) {
    selectedIndices_ = indices;
}

void Scene3dDocument::clearSelection() {
    selectedIndices_.clear();
}

bool Scene3dDocument::isSelected(int index) const {
    return selectedIndices_.contains(index);
}

// ============================================================================
// Build Plate
// ============================================================================

QVector3D Scene3dDocument::buildPlateSize() const { return buildPlateSize_; }
void Scene3dDocument::setBuildPlateSize(const QVector3D &size) { buildPlateSize_ = size; }

// ============================================================================
// Camera State
// ============================================================================

float Scene3dDocument::cameraDistance() const { return cameraDistance_; }
void Scene3dDocument::setCameraDistance(float d) { cameraDistance_ = d; }
float Scene3dDocument::cameraYaw() const { return cameraYaw_; }
void Scene3dDocument::setCameraYaw(float y) { cameraYaw_ = y; }
float Scene3dDocument::cameraPitch() const { return cameraPitch_; }
void Scene3dDocument::setCameraPitch(float p) { cameraPitch_ = p; }
QVector3D Scene3dDocument::cameraTarget() const { return cameraTarget_; }
void Scene3dDocument::setCameraTarget(const QVector3D &t) { cameraTarget_ = t; }

// ============================================================================
// Merge Helpers
// ============================================================================

static TriangleMesh applyTransformToMesh(const TriangleMesh &mesh,
                                          const QVector3D &pos,
                                          const QVector3D &rot,
                                          const QVector3D &scl) {
    QMatrix4x4 mat;
    mat.translate(pos);
    mat.rotate(rot.x(), 1, 0, 0);
    mat.rotate(rot.y(), 0, 1, 0);
    mat.rotate(rot.z(), 0, 0, 1);
    mat.scale(scl);

    TriangleMesh result;
    result.vertices.reserve(mesh.vertices.size());
    for (const auto &v : mesh.vertices) {
        result.vertices.append(mat.map(v));
    }
    result.indices = mesh.indices;
    return result;
}

TriangleMesh Scene3dDocument::mergeAllVisible() const {
    TriangleMesh combined;
    for (const auto &obj : objects_) {
        if (!obj.visible) continue;
        const auto &m = obj.transformedMesh.isValid() ? obj.transformedMesh : obj.originalMesh;
        if (!m.isValid()) continue;
        const int offset = combined.vertices.size();
        combined.vertices.append(m.vertices);
        for (int idx : m.indices) {
            combined.indices.append(idx + offset);
        }
    }
    return combined;
}

TriangleMesh Scene3dDocument::mergeSelected() const {
    TriangleMesh combined;
    for (int si : selectedIndices_) {
        if (si < 0 || si >= objects_.size()) continue;
        const auto &obj = objects_[si];
        const auto &m = obj.transformedMesh.isValid() ? obj.transformedMesh : obj.originalMesh;
        if (!m.isValid()) continue;
        const int offset = combined.vertices.size();
        combined.vertices.append(m.vertices);
        for (int idx : m.indices) {
            combined.indices.append(idx + offset);
        }
    }
    return combined;
}

// ============================================================================
// Serialization
// ============================================================================

static QJsonObject vec3ToJson(const QVector3D &v) {
    QJsonObject o;
    o[QStringLiteral("x")] = v.x();
    o[QStringLiteral("y")] = v.y();
    o[QStringLiteral("z")] = v.z();
    return o;
}

static QVector3D jsonToVec3(const QJsonObject &o) {
    return QVector3D(
        static_cast<float>(o[QStringLiteral("x")].toDouble()),
        static_cast<float>(o[QStringLiteral("y")].toDouble()),
        static_cast<float>(o[QStringLiteral("z")].toDouble())
    );
}

static QJsonArray meshToJson(const TriangleMesh &mesh) {
    QJsonArray verts;
    for (const auto &v : mesh.vertices) {
        QJsonArray va;
        va.append(v.x());
        va.append(v.y());
        va.append(v.z());
        verts.append(va);
    }
    QJsonArray idxs;
    for (int i : mesh.indices) {
        idxs.append(i);
    }
    QJsonArray arr;
    arr.append(verts);
    arr.append(idxs);
    return arr;
}

static TriangleMesh jsonToMesh(const QJsonArray &arr) {
    TriangleMesh mesh;
    if (arr.size() < 2) return mesh;
    const QJsonArray verts = arr[0].toArray();
    const QJsonArray idxs = arr[1].toArray();
    mesh.vertices.reserve(verts.size());
    for (const auto &va : verts) {
        const QJsonArray a = va.toArray();
        if (a.size() >= 3) {
            mesh.vertices.append(QVector3D(
                static_cast<float>(a[0].toDouble()),
                static_cast<float>(a[1].toDouble()),
                static_cast<float>(a[2].toDouble())
            ));
        }
    }
    mesh.indices.reserve(idxs.size());
    for (const auto &i : idxs) {
        mesh.indices.append(i.toInt());
    }
    return mesh;
}

QByteArray Scene3dDocument::serialize() const {
    QJsonObject root;
    root[QStringLiteral("version")] = 5;
    root[QStringLiteral("buildPlate")] = vec3ToJson(buildPlateSize_);
    root[QStringLiteral("cameraDistance")] = cameraDistance_;
    root[QStringLiteral("cameraYaw")] = cameraYaw_;
    root[QStringLiteral("cameraPitch")] = cameraPitch_;
    root[QStringLiteral("cameraTarget")] = vec3ToJson(cameraTarget_);

    QJsonArray objArray;
    for (const auto &obj : objects_) {
        QJsonObject o;
        o[QStringLiteral("objectId")] = obj.objectId;
        o[QStringLiteral("name")] = obj.name;
        o[QStringLiteral("type")] = obj.primitiveType;
        o[QStringLiteral("color")] = obj.color.name();
        o[QStringLiteral("visible")] = obj.visible;
        o[QStringLiteral("locked")] = obj.locked;
        o[QStringLiteral("position")] = vec3ToJson(obj.position);
        o[QStringLiteral("rotation")] = vec3ToJson(obj.rotation);
        o[QStringLiteral("scale")] = vec3ToJson(obj.scaleFactors);
        o[QStringLiteral("paramA")] = obj.paramA;
        o[QStringLiteral("paramB")] = obj.paramB;
        o[QStringLiteral("paramC")] = obj.paramC;
        o[QStringLiteral("segments")] = obj.segments;
        o[QStringLiteral("stressPreset")] = obj.stressMaterialPreset;
        o[QStringLiteral("infillPercent")] = obj.infillPercent;
        o[QStringLiteral("infillPattern")] = obj.infillPattern;
        o[QStringLiteral("subdivisionLevel")] = obj.subdivisionLevel;
        o[QStringLiteral("smoothShading")] = obj.smoothShading;
        o[QStringLiteral("mesh")] = meshToJson(obj.originalMesh);
        objArray.append(o);
    }
    root[QStringLiteral("objects")] = objArray;

    QJsonArray featureArray;
    for (const auto &feature : features_) {
        QJsonObject fo;
        fo[QStringLiteral("featureId")] = feature.featureId;
        fo[QStringLiteral("kind")] = feature.kind;
        fo[QStringLiteral("label")] = feature.label;
        fo[QStringLiteral("objectId")] = feature.objectId;
        QJsonArray deps;
        for (int depId : feature.dependsOnFeatureIds) deps.append(depId);
        fo[QStringLiteral("dependsOnFeatureIds")] = deps;
        fo[QStringLiteral("suppressed")] = feature.suppressed;
        fo[QStringLiteral("detailJson")] = feature.detailJson;
        featureArray.append(fo);
    }
    root[QStringLiteral("features")] = featureArray;

    QJsonArray selArr;
    for (int si : selectedIndices_) selArr.append(si);
    root[QStringLiteral("selected")] = selArr;
    root[QStringLiteral("sketches")] = sketches_.toJson();
    root[QStringLiteral("selectedSketchEntityId")] = selectedSketchEntityId_;

    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

Scene3dDocument Scene3dDocument::deserialize(const QByteArray &data) {
    Scene3dDocument doc;
    const QJsonDocument jdoc = QJsonDocument::fromJson(data);
    if (!jdoc.isObject()) return doc;
    const QJsonObject root = jdoc.object();
    const int version = root[QStringLiteral("version")].toInt(1);
    if (version >= 4 && root.contains(QStringLiteral("sketches"))) {
        doc.sketches_ = Sketch3dDocument::fromJson(root[QStringLiteral("sketches")].toObject());
    }
    if (version >= 5) {
        doc.selectedSketchEntityId_ = root[QStringLiteral("selectedSketchEntityId")].toInt(-1);
    }

    if (root.contains(QStringLiteral("buildPlate")))
        doc.buildPlateSize_ = jsonToVec3(root[QStringLiteral("buildPlate")].toObject());
    doc.cameraDistance_ = static_cast<float>(root[QStringLiteral("cameraDistance")].toDouble(300.0));
    doc.cameraYaw_ = static_cast<float>(root[QStringLiteral("cameraYaw")].toDouble(45.0));
    doc.cameraPitch_ = static_cast<float>(root[QStringLiteral("cameraPitch")].toDouble(30.0));
    if (root.contains(QStringLiteral("cameraTarget")))
        doc.cameraTarget_ = jsonToVec3(root[QStringLiteral("cameraTarget")].toObject());

    const QJsonArray objArray = root[QStringLiteral("objects")].toArray();
    int maxObjectId = 0;
    for (const auto &val : objArray) {
        const QJsonObject o = val.toObject();
        SceneObject3d obj;
        obj.objectId = o[QStringLiteral("objectId")].toInt(-1);
        if (obj.objectId < 0) {
            obj.objectId = maxObjectId + 1;
        }
        maxObjectId = qMax(maxObjectId, obj.objectId);
        obj.name = o[QStringLiteral("name")].toString();
        obj.primitiveType = o[QStringLiteral("type")].toString();
        obj.color = QColor(o[QStringLiteral("color")].toString(QStringLiteral("#b4b4dc")));
        obj.visible = o[QStringLiteral("visible")].toBool(true);
        obj.locked = o[QStringLiteral("locked")].toBool(false);
        obj.position = jsonToVec3(o[QStringLiteral("position")].toObject());
        obj.rotation = jsonToVec3(o[QStringLiteral("rotation")].toObject());
        obj.scaleFactors = jsonToVec3(o[QStringLiteral("scale")].toObject());
        obj.paramA = o[QStringLiteral("paramA")].toDouble(10.0);
        obj.paramB = o[QStringLiteral("paramB")].toDouble(10.0);
        obj.paramC = o[QStringLiteral("paramC")].toDouble(10.0);
        obj.segments = o[QStringLiteral("segments")].toInt(32);
        obj.stressMaterialPreset = o[QStringLiteral("stressPreset")].toInt(1);
        obj.infillPercent = o[QStringLiteral("infillPercent")].toInt(20);
        obj.infillPattern = o[QStringLiteral("infillPattern")].toInt(0);
        obj.subdivisionLevel = o[QStringLiteral("subdivisionLevel")].toInt(0);
        obj.smoothShading = o[QStringLiteral("smoothShading")].toBool(false);
        if (o.contains(QStringLiteral("mesh")))
            obj.originalMesh = jsonToMesh(o[QStringLiteral("mesh")].toArray());

        // Rebuild transformed mesh from original + transform
        obj.transformedMesh = applyTransformToMesh(
            obj.originalMesh, obj.position, obj.rotation, obj.scaleFactors);

        doc.objects_.append(std::move(obj));
    }
    doc.nextObjectId_ = maxObjectId + 1;

    const QJsonArray selArr = root[QStringLiteral("selected")].toArray();
    for (const auto &v : selArr) {
        doc.selectedIndices_.append(v.toInt());
    }

    const QJsonArray featureArray = root[QStringLiteral("features")].toArray();
    int maxFeatureId = 0;
    QSet<int> seenFeatureIds;
    for (const auto &v : featureArray) {
        const QJsonObject fo = v.toObject();
        SceneFeature3d feature;
        feature.featureId = fo[QStringLiteral("featureId")].toInt(-1);
        if (feature.featureId < 0 || seenFeatureIds.contains(feature.featureId)) {
            feature.featureId = maxFeatureId + 1;
        }
        maxFeatureId = qMax(maxFeatureId, feature.featureId);
        seenFeatureIds.insert(feature.featureId);
        feature.kind = fo[QStringLiteral("kind")].toString();
        feature.label = fo[QStringLiteral("label")].toString();
        feature.objectId = fo[QStringLiteral("objectId")].toInt(-1);
        if (feature.objectId < 0 && version < 2) {
            const int legacyObjectIndex = fo[QStringLiteral("objectIndex")].toInt(-1);
            if (legacyObjectIndex >= 0 && legacyObjectIndex < doc.objects_.size()) {
                feature.objectId = doc.objects_[legacyObjectIndex].objectId;
            }
        }
        feature.objectIndex = doc.indexForObjectId(feature.objectId);
        const QJsonArray deps = fo[QStringLiteral("dependsOnFeatureIds")].toArray();
        feature.dependsOnFeatureIds.clear();
        for (const auto &depVal : deps) feature.dependsOnFeatureIds.append(depVal.toInt(-1));
        feature.suppressed = fo[QStringLiteral("suppressed")].toBool(false);
        feature.detailJson = fo[QStringLiteral("detailJson")].toString();
        doc.features_.append(feature);

        if (feature.suppressed && feature.objectIndex >= 0 && feature.objectIndex < doc.objects_.size()) {
            doc.objects_[feature.objectIndex].visible = false;
        }
    }

    doc.nextFeatureId_ = maxFeatureId + 1;
    doc.repairFeatureDependencies();

    return doc;
}

// ============================================================================
// Clone
// ============================================================================

Scene3dDocument Scene3dDocument::clone() const {
    Scene3dDocument copy;
    copy.objects_ = objects_;
    copy.features_ = features_;
    copy.selectedIndices_ = selectedIndices_;
    copy.nextObjectId_ = nextObjectId_;
    copy.nextFeatureId_ = nextFeatureId_;
    copy.sketches_ = sketches_;
    copy.selectedSketchEntityId_ = selectedSketchEntityId_;
    copy.buildPlateSize_ = buildPlateSize_;
    copy.cameraDistance_ = cameraDistance_;
    copy.cameraYaw_ = cameraYaw_;
    copy.cameraPitch_ = cameraPitch_;
    copy.cameraTarget_ = cameraTarget_;
    return copy;
}

} // namespace laserapp
