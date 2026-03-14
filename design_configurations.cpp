// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_configurations.h"
#include "parametric_feature_engine.h"
#include "engineering_helpers.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QtMath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// DesignVariant JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignVariant::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("description")] = description;
    obj[QStringLiteral("created")] = created.toString(Qt::ISODate);

    QJsonObject overrides;
    for (auto it = paramOverrides.cbegin(); it != paramOverrides.cend(); ++it)
        overrides[it.key()] = it.value();
    obj[QStringLiteral("paramOverrides")] = overrides;

    QJsonObject suppressions;
    for (auto it = featureSuppressions.cbegin(); it != featureSuppressions.cend(); ++it)
        suppressions[QString::number(it.key())] = it.value();
    obj[QStringLiteral("featureSuppressions")] = suppressions;

    return obj;
}

DesignVariant DesignVariant::fromJson(const QJsonObject &obj)
{
    DesignVariant v;
    v.name = obj[QStringLiteral("name")].toString();
    v.description = obj[QStringLiteral("description")].toString();
    v.created = QDateTime::fromString(obj[QStringLiteral("created")].toString(), Qt::ISODate);

    const auto overrides = obj[QStringLiteral("paramOverrides")].toObject();
    for (auto it = overrides.begin(); it != overrides.end(); ++it)
        v.paramOverrides[it.key()] = it.value().toDouble();

    const auto suppressions = obj[QStringLiteral("featureSuppressions")].toObject();
    for (auto it = suppressions.begin(); it != suppressions.end(); ++it)
        v.featureSuppressions[it.key().toInt()] = it.value().toBool();

    return v;
}

// ═══════════════════════════════════════════════════════════════════
// ReferencePlane JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject ReferencePlane::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = id;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("originX")] = static_cast<double>(origin.x());
    obj[QStringLiteral("originY")] = static_cast<double>(origin.y());
    obj[QStringLiteral("originZ")] = static_cast<double>(origin.z());
    obj[QStringLiteral("normalX")] = static_cast<double>(normal.x());
    obj[QStringLiteral("normalY")] = static_cast<double>(normal.y());
    obj[QStringLiteral("normalZ")] = static_cast<double>(normal.z());
    obj[QStringLiteral("isDefault")] = isDefault;
    obj[QStringLiteral("offset")] = offset;
    obj[QStringLiteral("parentPlaneId")] = parentPlaneId;
    obj[QStringLiteral("visible")] = visible;
    return obj;
}

ReferencePlane ReferencePlane::fromJson(const QJsonObject &obj)
{
    ReferencePlane p;
    p.id = obj[QStringLiteral("id")].toInt(-1);
    p.name = obj[QStringLiteral("name")].toString();
    p.origin = QVector3D(
        static_cast<float>(obj[QStringLiteral("originX")].toDouble()),
        static_cast<float>(obj[QStringLiteral("originY")].toDouble()),
        static_cast<float>(obj[QStringLiteral("originZ")].toDouble()));
    p.normal = QVector3D(
        static_cast<float>(obj[QStringLiteral("normalX")].toDouble()),
        static_cast<float>(obj[QStringLiteral("normalY")].toDouble()),
        static_cast<float>(obj[QStringLiteral("normalZ")].toDouble()));
    p.isDefault = obj[QStringLiteral("isDefault")].toBool();
    p.offset = obj[QStringLiteral("offset")].toDouble();
    p.parentPlaneId = obj[QStringLiteral("parentPlaneId")].toInt(-1);
    p.visible = obj[QStringLiteral("visible")].toBool(true);
    return p;
}

// ═══════════════════════════════════════════════════════════════════
// LinkedPartRef JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject LinkedPartRef::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("sourceFilePath")] = sourceFilePath;
    obj[QStringLiteral("partName")] = partName;
    obj[QStringLiteral("posX")] = static_cast<double>(position.x());
    obj[QStringLiteral("posY")] = static_cast<double>(position.y());
    obj[QStringLiteral("posZ")] = static_cast<double>(position.z());
    obj[QStringLiteral("rotX")] = static_cast<double>(rotation.x());
    obj[QStringLiteral("rotY")] = static_cast<double>(rotation.y());
    obj[QStringLiteral("rotZ")] = static_cast<double>(rotation.z());
    obj[QStringLiteral("autoUpdate")] = autoUpdate;
    obj[QStringLiteral("lastSync")] = lastSync.toString(Qt::ISODate);
    obj[QStringLiteral("checksum")] = checksum;
    return obj;
}

LinkedPartRef LinkedPartRef::fromJson(const QJsonObject &obj)
{
    LinkedPartRef r;
    r.sourceFilePath = obj[QStringLiteral("sourceFilePath")].toString();
    r.partName = obj[QStringLiteral("partName")].toString();
    r.position = QVector3D(
        static_cast<float>(obj[QStringLiteral("posX")].toDouble()),
        static_cast<float>(obj[QStringLiteral("posY")].toDouble()),
        static_cast<float>(obj[QStringLiteral("posZ")].toDouble()));
    r.rotation = QVector3D(
        static_cast<float>(obj[QStringLiteral("rotX")].toDouble()),
        static_cast<float>(obj[QStringLiteral("rotY")].toDouble()),
        static_cast<float>(obj[QStringLiteral("rotZ")].toDouble()));
    r.autoUpdate = obj[QStringLiteral("autoUpdate")].toBool(true);
    r.lastSync = QDateTime::fromString(obj[QStringLiteral("lastSync")].toString(), Qt::ISODate);
    r.checksum = obj[QStringLiteral("checksum")].toString();
    return r;
}

// ═══════════════════════════════════════════════════════════════════
// DesignConfigurationManager
// ═══════════════════════════════════════════════════════════════════

DesignConfigurationManager::DesignConfigurationManager()
{
    DesignVariant defaultVar;
    defaultVar.name = QStringLiteral("Default");
    defaultVar.description = QStringLiteral("Default configuration");
    defaultVar.created = QDateTime::currentDateTime();
    variants_.append(defaultVar);
}

void DesignConfigurationManager::addVariant(const DesignVariant &v)
{
    for (auto &existing : variants_) {
        if (existing.name == v.name) {
            existing = v;
            return;
        }
    }
    variants_.append(v);
}

bool DesignConfigurationManager::removeVariant(const QString &name)
{
    if (name == QStringLiteral("Default"))
        return false; // never remove Default
    for (int i = 0; i < variants_.size(); ++i) {
        if (variants_[i].name == name) {
            variants_.removeAt(i);
            if (activeVariant_ == name)
                activeVariant_ = QStringLiteral("Default");
            return true;
        }
    }
    return false;
}

bool DesignConfigurationManager::setActiveVariant(const QString &name)
{
    for (const auto &v : variants_) {
        if (v.name == name) {
            activeVariant_ = name;
            return true;
        }
    }
    return false;
}

QString DesignConfigurationManager::activeVariant() const { return activeVariant_; }

QStringList DesignConfigurationManager::variantNames() const
{
    QStringList names;
    names.reserve(variants_.size());
    for (const auto &v : variants_)
        names.append(v.name);
    return names;
}

const DesignVariant *DesignConfigurationManager::variant(const QString &name) const
{
    for (const auto &v : variants_)
        if (v.name == name) return &v;
    return nullptr;
}

DesignVariant *DesignConfigurationManager::variant(const QString &name)
{
    for (auto &v : variants_)
        if (v.name == name) return &v;
    return nullptr;
}

int DesignConfigurationManager::variantCount() const { return variants_.size(); }

void DesignConfigurationManager::applyToEngine(ParametricFeatureEngine &engine,
                                               GlobalParameterTable &params) const
{
    const DesignVariant *v = variant(activeVariant_);
    if (!v) return;

    // Apply parameter overrides to the global parameter table
    for (auto it = v->paramOverrides.cbegin(); it != v->paramOverrides.cend(); ++it)
        params.setParameterValue(it.key(), it.value());

    // Apply feature suppressions
    for (auto it = v->featureSuppressions.cbegin(); it != v->featureSuppressions.cend(); ++it)
        engine.suppressFeature(it.key(), it.value());
}

int DesignConfigurationManager::rollbackTo(ParametricFeatureEngine &engine,
                                           Scene3dDocument &scene, int featureId)
{
    const auto &features = engine.features();
    bool pastTarget = false;
    QVector<int> toSuppress;

    for (const auto &feat : features) {
        if (feat.id == featureId)
            pastTarget = true;
        else if (pastTarget)
            toSuppress.append(feat.id);
    }

    // Suppress features after the target
    for (int id : toSuppress)
        engine.suppressFeature(id, true);

    int rebuilt = engine.rebuildAll(scene);

    return rebuilt;
}

// ── Reference planes ────────────────────────────────────────────

int DesignConfigurationManager::addReferencePlane(ReferencePlane plane)
{
    plane.id = nextPlaneId_++;
    refPlanes_.append(plane);
    return plane.id;
}

bool DesignConfigurationManager::removeReferencePlane(int id)
{
    for (int i = 0; i < refPlanes_.size(); ++i) {
        if (refPlanes_[i].id == id) {
            if (refPlanes_[i].isDefault) return false;
            refPlanes_.removeAt(i);
            return true;
        }
    }
    return false;
}

const ReferencePlane *DesignConfigurationManager::referencePlane(int id) const
{
    for (const auto &p : refPlanes_)
        if (p.id == id) return &p;
    return nullptr;
}

QVector<ReferencePlane> DesignConfigurationManager::referencePlanes() const { return refPlanes_; }

void DesignConfigurationManager::initDefaultPlanes()
{
    refPlanes_.clear();

    ReferencePlane front;
    front.id = nextPlaneId_++;
    front.name = QStringLiteral("Front");
    front.normal = QVector3D(0, 0, 1);
    front.isDefault = true;
    refPlanes_.append(front);

    ReferencePlane top;
    top.id = nextPlaneId_++;
    top.name = QStringLiteral("Top");
    top.normal = QVector3D(0, 1, 0);
    top.isDefault = true;
    refPlanes_.append(top);

    ReferencePlane right;
    right.id = nextPlaneId_++;
    right.name = QStringLiteral("Right");
    right.normal = QVector3D(1, 0, 0);
    right.isDefault = true;
    refPlanes_.append(right);
}

int DesignConfigurationManager::addOffsetPlane(int parentPlaneId, double offset,
                                               const QString &name)
{
    const ReferencePlane *parent = referencePlane(parentPlaneId);
    if (!parent) return -1;

    ReferencePlane p;
    p.name = name;
    p.normal = parent->normal;
    p.origin = parent->origin + parent->normal * static_cast<float>(offset);
    p.offset = offset;
    p.parentPlaneId = parentPlaneId;
    return addReferencePlane(p);
}

int DesignConfigurationManager::addPlaneThrough3Points(const QVector3D &p1,
                                                        const QVector3D &p2,
                                                        const QVector3D &p3,
                                                        const QString &name)
{
    const QVector3D edge1 = p2 - p1;
    const QVector3D edge2 = p3 - p1;
    QVector3D normal = QVector3D::crossProduct(edge1, edge2);
    if (normal.lengthSquared() < 1e-10f)
        return -1; // degenerate

    normal.normalize();

    ReferencePlane p;
    p.name = name;
    p.origin = p1;
    p.normal = normal;
    return addReferencePlane(p);
}

// ── Linked parts ────────────────────────────────────────────────

void DesignConfigurationManager::addLinkedPart(const LinkedPartRef &ref)
{
    for (auto &existing : linkedParts_) {
        if (existing.sourceFilePath == ref.sourceFilePath) {
            existing = ref;
            return;
        }
    }
    linkedParts_.append(ref);
}

bool DesignConfigurationManager::removeLinkedPart(const QString &sourceFilePath)
{
    for (int i = 0; i < linkedParts_.size(); ++i) {
        if (linkedParts_[i].sourceFilePath == sourceFilePath) {
            linkedParts_.removeAt(i);
            return true;
        }
    }
    return false;
}

const QVector<LinkedPartRef> &DesignConfigurationManager::linkedParts() const
{
    return linkedParts_;
}

bool DesignConfigurationManager::hasOutdatedLinks() const
{
    const auto now = QDateTime::currentDateTime();
    for (const auto &link : linkedParts_) {
        if (!link.autoUpdate) continue;
        if (link.lastSync.isValid() && link.lastSync.secsTo(now) > 3600)
            return true; // stale if > 1 hour old
    }
    return false;
}

// ═══════════════════════════════════════════════════════════════════
// JSON Serialization
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignConfigurationManager::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("activeVariant")] = activeVariant_;

    QJsonArray varArr;
    for (const auto &v : variants_)
        varArr.append(v.toJson());
    obj[QStringLiteral("variants")] = varArr;

    QJsonArray planeArr;
    for (const auto &p : refPlanes_)
        planeArr.append(p.toJson());
    obj[QStringLiteral("referencePlanes")] = planeArr;

    QJsonArray linkArr;
    for (const auto &l : linkedParts_)
        linkArr.append(l.toJson());
    obj[QStringLiteral("linkedParts")] = linkArr;

    return obj;
}

DesignConfigurationManager DesignConfigurationManager::fromJson(const QJsonObject &obj)
{
    DesignConfigurationManager mgr;
    mgr.variants_.clear();
    mgr.activeVariant_ = obj[QStringLiteral("activeVariant")].toString(QStringLiteral("Default"));

    const auto varArr = obj[QStringLiteral("variants")].toArray();
    for (const auto &val : varArr)
        mgr.variants_.append(DesignVariant::fromJson(val.toObject()));
    if (mgr.variants_.isEmpty()) {
        DesignVariant def;
        def.name = QStringLiteral("Default");
        mgr.variants_.append(def);
    }

    mgr.refPlanes_.clear();
    const auto planeArr = obj[QStringLiteral("referencePlanes")].toArray();
    for (const auto &val : planeArr) {
        auto p = ReferencePlane::fromJson(val.toObject());
        if (p.id >= mgr.nextPlaneId_) mgr.nextPlaneId_ = p.id + 1;
        mgr.refPlanes_.append(p);
    }

    mgr.linkedParts_.clear();
    const auto linkArr = obj[QStringLiteral("linkedParts")].toArray();
    for (const auto &val : linkArr)
        mgr.linkedParts_.append(LinkedPartRef::fromJson(val.toObject()));

    return mgr;
}

} // namespace laserapp
