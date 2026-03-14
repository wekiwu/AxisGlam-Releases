// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QVector3D>
#include <QDateTime>

namespace laserapp {

class ParametricFeatureEngine;
class GlobalParameterTable;
struct Scene3dDocument;

// ═══════════════════════════════════════════════════════════════════
// Design Variant (Onshape-style configurations)
// ═══════════════════════════════════════════════════════════════════

struct DesignVariant {
    QString name;
    QHash<QString, double> paramOverrides;
    QHash<int, bool> featureSuppressions; // featureId -> suppressed
    QString description;
    QDateTime created;

    QJsonObject toJson() const;
    static DesignVariant fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Reference Plane (sketch plane selection)
// ═══════════════════════════════════════════════════════════════════

struct ReferencePlane {
    int id = -1;
    QString name;
    QVector3D origin{0, 0, 0};
    QVector3D normal{0, 0, 1};
    bool isDefault = false;
    double offset = 0.0;
    int parentPlaneId = -1; // for offset planes
    bool visible = true;

    QJsonObject toJson() const;
    static ReferencePlane fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Linked Part Reference (cross-document references)
// ═══════════════════════════════════════════════════════════════════

struct LinkedPartRef {
    QString sourceFilePath;
    QString partName;
    QVector3D position{0, 0, 0};
    QVector3D rotation{0, 0, 0};
    bool autoUpdate = true;
    QDateTime lastSync;
    QString checksum; // content hash for change detection

    QJsonObject toJson() const;
    static LinkedPartRef fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Design Configuration Manager
// ═══════════════════════════════════════════════════════════════════

class DesignConfigurationManager {
public:
    DesignConfigurationManager();

    // ── Variant management ──────────────────────────────────────
    void addVariant(const DesignVariant &v);
    bool removeVariant(const QString &name);
    bool setActiveVariant(const QString &name);
    QString activeVariant() const;
    QStringList variantNames() const;
    const DesignVariant *variant(const QString &name) const;
    DesignVariant *variant(const QString &name);
    int variantCount() const;

    /// Apply the active variant's overrides to the feature engine
    void applyToEngine(ParametricFeatureEngine &engine,
                       GlobalParameterTable &params) const;

    // ── Feature rollback ────────────────────────────────────────
    /// Rebuild only features up to (and including) featureId.
    /// Features after featureId are temporarily suppressed.
    /// Returns number of features rebuilt.
    static int rollbackTo(ParametricFeatureEngine &engine,
                          Scene3dDocument &scene, int featureId);

    // ── Reference planes ────────────────────────────────────────
    int addReferencePlane(ReferencePlane plane);
    bool removeReferencePlane(int id);
    const ReferencePlane *referencePlane(int id) const;
    QVector<ReferencePlane> referencePlanes() const;
    void initDefaultPlanes();

    /// Create an offset plane from an existing plane
    int addOffsetPlane(int parentPlaneId, double offset, const QString &name);

    /// Create a plane through 3 points
    int addPlaneThrough3Points(const QVector3D &p1, const QVector3D &p2,
                               const QVector3D &p3, const QString &name);

    // ── Linked parts ────────────────────────────────────────────
    void addLinkedPart(const LinkedPartRef &ref);
    bool removeLinkedPart(const QString &sourceFilePath);
    const QVector<LinkedPartRef> &linkedParts() const;
    bool hasOutdatedLinks() const;

    // ── Serialization ───────────────────────────────────────────
    QJsonObject toJson() const;
    static DesignConfigurationManager fromJson(const QJsonObject &obj);

private:
    QVector<DesignVariant> variants_;
    QString activeVariant_ = QStringLiteral("Default");
    QVector<ReferencePlane> refPlanes_;
    int nextPlaneId_ = 1;
    QVector<LinkedPartRef> linkedParts_;
};

} // namespace laserapp
