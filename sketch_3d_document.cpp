// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sketch_3d_document.h"

#include <QJsonArray>


namespace laserapp {

namespace {

QString presetPlaneName(SketchPlanePreset3d preset) {
    switch (preset) {
    case SketchPlanePreset3d::XY: return QStringLiteral("XY Plane");
    case SketchPlanePreset3d::XZ: return QStringLiteral("XZ Plane");
    case SketchPlanePreset3d::YZ: return QStringLiteral("YZ Plane");
    }
    return QStringLiteral("Sketch Plane");
}

SketchPlane3d presetPlaneDefinition(SketchPlanePreset3d preset) {
    SketchPlane3d plane;
    plane.name = presetPlaneName(preset);
    plane.origin = QVector3D(0, 0, 0);
    switch (preset) {
    case SketchPlanePreset3d::XY:
        plane.normal = QVector3D(0, 0, 1);
        plane.xAxis = QVector3D(1, 0, 0);
        plane.yAxis = QVector3D(0, 1, 0);
        break;
    case SketchPlanePreset3d::XZ:
        plane.normal = QVector3D(0, 1, 0);
        plane.xAxis = QVector3D(1, 0, 0);
        plane.yAxis = QVector3D(0, 0, 1);
        break;
    case SketchPlanePreset3d::YZ:
        plane.normal = QVector3D(1, 0, 0);
        plane.xAxis = QVector3D(0, 1, 0);
        plane.yAxis = QVector3D(0, 0, 1);
        break;
    }
    return plane;
}

QString entityTypeToString(SketchEntityType3d type) {
    switch (type) {
    case SketchEntityType3d::Line: return QStringLiteral("line");
    case SketchEntityType3d::Circle: return QStringLiteral("circle");
    case SketchEntityType3d::Arc: return QStringLiteral("arc");
    case SketchEntityType3d::Point: return QStringLiteral("point");
    }
    return QStringLiteral("line");
}

SketchEntityType3d entityTypeFromString(const QString &value) {
    if (value == QStringLiteral("circle")) return SketchEntityType3d::Circle;
    if (value == QStringLiteral("arc")) return SketchEntityType3d::Arc;
    if (value == QStringLiteral("point")) return SketchEntityType3d::Point;
    return SketchEntityType3d::Line;
}

QJsonObject vec3ToJson(const QVector3D &v) {
    QJsonObject o;
    o[QStringLiteral("x")] = v.x();
    o[QStringLiteral("y")] = v.y();
    o[QStringLiteral("z")] = v.z();
    return o;
}

QVector3D jsonToVec3(const QJsonObject &o, const QVector3D &fallback = QVector3D()) {
    if (o.isEmpty()) return fallback;
    return QVector3D(
        static_cast<float>(o[QStringLiteral("x")].toDouble(fallback.x())),
        static_cast<float>(o[QStringLiteral("y")].toDouble(fallback.y())),
        static_cast<float>(o[QStringLiteral("z")].toDouble(fallback.z())));
}

QJsonArray intsToJson(const QVector<int> &values) {
    QJsonArray out;
    for (int v : values) out.append(v);
    return out;
}

QVector<int> jsonToInts(const QJsonArray &array) {
    QVector<int> out;
    out.reserve(array.size());
    for (const auto &v : array) out.append(v.toInt(-1));
    return out;
}

QJsonObject entityToJson(const SketchEntity3d &entity) {
    QJsonObject o;
    o[QStringLiteral("id")] = entity.id;
    o[QStringLiteral("type")] = entityTypeToString(entity.type);
    o[QStringLiteral("a")] = vec3ToJson(entity.a);
    o[QStringLiteral("b")] = vec3ToJson(entity.b);
    o[QStringLiteral("radius")] = entity.radius;
    return o;
}

SketchEntity3d jsonToEntity(const QJsonObject &o) {
    SketchEntity3d entity;
    entity.id = o[QStringLiteral("id")].toInt(-1);
    entity.type = entityTypeFromString(o[QStringLiteral("type")].toString());
    entity.a = jsonToVec3(o[QStringLiteral("a")].toObject());
    entity.b = jsonToVec3(o[QStringLiteral("b")].toObject());
    entity.radius = o[QStringLiteral("radius")].toDouble(0.0);
    return entity;
}

QJsonObject constraintToJson(const SketchConstraint3d &constraint) {
    QJsonObject o;
    o[QStringLiteral("id")] = constraint.id;
    o[QStringLiteral("type")] = constraint.type;
    o[QStringLiteral("entityIds")] = intsToJson(constraint.entityIds);
    o[QStringLiteral("value")] = constraint.value;
    return o;
}

SketchConstraint3d jsonToConstraint(const QJsonObject &o) {
    SketchConstraint3d constraint;
    constraint.id = o[QStringLiteral("id")].toInt(-1);
    constraint.type = o[QStringLiteral("type")].toString();
    constraint.entityIds = jsonToInts(o[QStringLiteral("entityIds")].toArray());
    constraint.value = o[QStringLiteral("value")].toDouble(0.0);
    return constraint;
}

QJsonObject dimensionToJson(const SketchDimension3d &dimension) {
    QJsonObject o;
    o[QStringLiteral("id")] = dimension.id;
    o[QStringLiteral("type")] = dimension.type;
    o[QStringLiteral("entityIds")] = intsToJson(dimension.entityIds);
    o[QStringLiteral("value")] = dimension.value;
    o[QStringLiteral("label")] = dimension.label;
    return o;
}

SketchDimension3d jsonToDimension(const QJsonObject &o) {
    SketchDimension3d dimension;
    dimension.id = o[QStringLiteral("id")].toInt(-1);
    dimension.type = o[QStringLiteral("type")].toString();
    dimension.entityIds = jsonToInts(o[QStringLiteral("entityIds")].toArray());
    dimension.value = o[QStringLiteral("value")].toDouble(0.0);
    dimension.label = o[QStringLiteral("label")].toString();
    return dimension;
}

} // namespace

int Sketch3dDocument::addPlane(const SketchPlane3d &plane) {
    SketchPlane3d normalized = plane;
    if (normalized.id < 0) {
        normalized.id = nextPlaneId_++;
    } else {
        nextPlaneId_ = qMax(nextPlaneId_, normalized.id + 1);
    }
    planes_.append(std::move(normalized));
    if (activePlaneId_ < 0) {
        activePlaneId_ = planes_.last().id;
    }
    return planes_.size() - 1;
}

const QVector<SketchPlane3d> &Sketch3dDocument::planes() const {
    return planes_;
}

QVector<SketchPlane3d> &Sketch3dDocument::planes() {
    return planes_;
}

int Sketch3dDocument::activePlaneId() const {
    return activePlaneId_;
}

int Sketch3dDocument::activePlaneIndex() const {
    if (activePlaneId_ < 0) return -1;
    for (int i = 0; i < planes_.size(); ++i) {
        if (planes_[i].id == activePlaneId_) return i;
    }
    return -1;
}

bool Sketch3dDocument::setActivePlaneId(int planeId) {
    if (planeId < 0) {
        if (activePlaneId_ == -1) return false;
        activePlaneId_ = -1;
        return true;
    }
    for (const auto &plane : planes_) {
        if (plane.id != planeId) continue;
        if (activePlaneId_ == planeId) return false;
        activePlaneId_ = planeId;
        return true;
    }
    return false;
}

bool Sketch3dDocument::setActivePlaneByIndex(int planeIndex) {
    if (planeIndex < 0 || planeIndex >= planes_.size()) return false;
    return setActivePlaneId(planes_[planeIndex].id);
}

int Sketch3dDocument::ensureStandardPlane(SketchPlanePreset3d preset) {
    const QString wantedName = presetPlaneName(preset);
    for (int i = 0; i < planes_.size(); ++i) {
        if (planes_[i].name != wantedName) continue;
        if (planes_[i].id >= 0 && activePlaneId_ < 0) activePlaneId_ = planes_[i].id;
        return i;
    }

    const SketchPlane3d plane = presetPlaneDefinition(preset);
    return addPlane(plane);
}

int Sketch3dDocument::ensureDefaultPlanes() {
    ensureStandardPlane(SketchPlanePreset3d::XY);
    ensureStandardPlane(SketchPlanePreset3d::XZ);
    ensureStandardPlane(SketchPlanePreset3d::YZ);

    if (activePlaneIndex() < 0 && !planes_.isEmpty()) {
        activePlaneId_ = planes_.first().id;
    }
    return planes_.size();
}

int Sketch3dDocument::addEntityToPlaneById(int planeId, const SketchEntity3d &entity) {
    if (planeId < 0) return -1;
    for (auto &plane : planes_) {
        if (plane.id != planeId) continue;

        SketchEntity3d normalized = entity;
        if (normalized.id < 0) {
            normalized.id = nextEntityId_++;
        } else {
            nextEntityId_ = qMax(nextEntityId_, normalized.id + 1);
        }

        plane.entities.append(std::move(normalized));
        return plane.entities.last().id;
    }
    return -1;
}

int Sketch3dDocument::addPointOnActivePlane(const QVector3D &point) {
    if (activePlaneIndex() < 0) ensureDefaultPlanes();
    if (activePlaneIndex() < 0) return -1;

    SketchEntity3d entity;
    entity.type = SketchEntityType3d::Point;
    entity.a = point;
    entity.b = point;
    entity.radius = 0.0;
    return addEntityToPlaneById(activePlaneId_, entity);
}

int Sketch3dDocument::addLineOnActivePlane(const QVector3D &a, const QVector3D &b) {
    if (activePlaneIndex() < 0) ensureDefaultPlanes();
    if (activePlaneIndex() < 0) return -1;

    SketchEntity3d entity;
    entity.type = SketchEntityType3d::Line;
    entity.a = a;
    entity.b = b;
    entity.radius = 0.0;
    return addEntityToPlaneById(activePlaneId_, entity);
}

const SketchEntity3d *Sketch3dDocument::entityById(int entityId) const {
    if (entityId < 0) return nullptr;
    for (const auto &plane : planes_) {
        for (const auto &entity : plane.entities) {
            if (entity.id == entityId) return &entity;
        }
    }
    return nullptr;
}

SketchEntity3d *Sketch3dDocument::entityById(int entityId) {
    if (entityId < 0) return nullptr;
    for (auto &plane : planes_) {
        for (auto &entity : plane.entities) {
            if (entity.id == entityId) return &entity;
        }
    }
    return nullptr;
}

int Sketch3dDocument::planeIdForEntity(int entityId) const {
    if (entityId < 0) return -1;
    for (const auto &plane : planes_) {
        for (const auto &entity : plane.entities) {
            if (entity.id == entityId) return plane.id;
        }
    }
    return -1;
}

bool Sketch3dDocument::removeEntityById(int entityId) {
    if (entityId < 0) return false;
    for (auto &plane : planes_) {
        for (int i = 0; i < plane.entities.size(); ++i) {
            if (plane.entities[i].id != entityId) continue;
            plane.entities.removeAt(i);
            return true;
        }
    }
    return false;
}

int Sketch3dDocument::nextPlaneId() const {
    return nextPlaneId_;
}

int Sketch3dDocument::nextEntityId() const {
    return nextEntityId_;
}

QJsonObject Sketch3dDocument::toJson() const {
    QJsonObject root;
    root[QStringLiteral("version")] = 2;
    root[QStringLiteral("activePlaneId")] = activePlaneId_;
    root[QStringLiteral("nextEntityId")] = nextEntityId_;

    QJsonArray planesArray;
    for (const auto &plane : planes_) {
        QJsonObject o;
        o[QStringLiteral("id")] = plane.id;
        o[QStringLiteral("name")] = plane.name;
        o[QStringLiteral("origin")] = vec3ToJson(plane.origin);
        o[QStringLiteral("normal")] = vec3ToJson(plane.normal);
        o[QStringLiteral("xAxis")] = vec3ToJson(plane.xAxis);
        o[QStringLiteral("yAxis")] = vec3ToJson(plane.yAxis);

        QJsonArray entities;
        for (const auto &entity : plane.entities) entities.append(entityToJson(entity));
        o[QStringLiteral("entities")] = entities;

        QJsonArray constraints;
        for (const auto &constraint : plane.constraints) constraints.append(constraintToJson(constraint));
        o[QStringLiteral("constraints")] = constraints;

        QJsonArray dimensions;
        for (const auto &dimension : plane.dimensions) dimensions.append(dimensionToJson(dimension));
        o[QStringLiteral("dimensions")] = dimensions;

        planesArray.append(o);
    }

    root[QStringLiteral("planes")] = planesArray;
    return root;
}

Sketch3dDocument Sketch3dDocument::fromJson(const QJsonObject &obj) {
    Sketch3dDocument doc;
    int maxPlaneId = 0;
    int maxEntityId = 0;

    const auto planesArray = obj[QStringLiteral("planes")].toArray();
    for (const auto &pv : planesArray) {
        const auto po = pv.toObject();

        SketchPlane3d plane;
        plane.id = po[QStringLiteral("id")].toInt(-1);
        if (plane.id < 0) plane.id = maxPlaneId + 1;
        maxPlaneId = qMax(maxPlaneId, plane.id);

        plane.name = po[QStringLiteral("name")].toString();
        plane.origin = jsonToVec3(po[QStringLiteral("origin")].toObject(), QVector3D(0, 0, 0));
        plane.normal = jsonToVec3(po[QStringLiteral("normal")].toObject(), QVector3D(0, 0, 1));
        plane.xAxis = jsonToVec3(po[QStringLiteral("xAxis")].toObject(), QVector3D(1, 0, 0));
        plane.yAxis = jsonToVec3(po[QStringLiteral("yAxis")].toObject(), QVector3D(0, 1, 0));

        const auto entities = po[QStringLiteral("entities")].toArray();
        plane.entities.reserve(entities.size());
        for (const auto &ev : entities) {
            SketchEntity3d entity = jsonToEntity(ev.toObject());
            if (entity.id < 0) entity.id = maxEntityId + 1;
            maxEntityId = qMax(maxEntityId, entity.id);
            plane.entities.append(std::move(entity));
        }

        const auto constraints = po[QStringLiteral("constraints")].toArray();
        plane.constraints.reserve(constraints.size());
        for (const auto &cv : constraints) plane.constraints.append(jsonToConstraint(cv.toObject()));

        const auto dimensions = po[QStringLiteral("dimensions")].toArray();
        plane.dimensions.reserve(dimensions.size());
        for (const auto &dv : dimensions) plane.dimensions.append(jsonToDimension(dv.toObject()));

        doc.planes_.append(std::move(plane));
    }

    doc.nextPlaneId_ = maxPlaneId + 1;
    doc.nextEntityId_ = qMax(obj[QStringLiteral("nextEntityId")].toInt(maxEntityId + 1), maxEntityId + 1);
    doc.activePlaneId_ = obj[QStringLiteral("activePlaneId")].toInt(-1);
    if (doc.activePlaneIndex() < 0 && !doc.planes_.isEmpty()) {
        doc.activePlaneId_ = doc.planes_.first().id;
    }
    return doc;
}

} // namespace laserapp

