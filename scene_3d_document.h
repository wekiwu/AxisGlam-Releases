// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"
#include "sketch_3d_document.h"
#include <QByteArray>
#include <QColor>
#include <QList>
#include <QHash>
#include <QString>
#include <QVector>
#include <QVector3D>

namespace laserapp {

// ── Scene Object ────────────────────────────────────────────────

/// Represents one object in the 3D design scene.
struct SceneObject3d {
    int objectId = -1;             ///< Persistent object id used by timeline links
    QString name;                  ///< Display name (e.g. "Box 1")
    QString primitiveType;         ///< "box", "cylinder", "sphere", "cone", "torus", "imported"
    TriangleMesh originalMesh;     ///< Mesh before transform (in local coords)
    TriangleMesh transformedMesh;  ///< Mesh after position/rotation/scale
    QColor color{180, 180, 220};   ///< Display color
    bool visible = true;           ///< Visible in viewport
    bool locked = false;           ///< Locked (cannot select/move)

    // Transform
    QVector3D position{0, 0, 0};
    QVector3D rotation{0, 0, 0};   ///< Euler angles in degrees
    QVector3D scaleFactors{1, 1, 1};

    // Primitive parameters (for re-generation)
    double paramA = 10.0;   ///< Box: width,   Cyl: height,   Sphere: radius, Cone: height,   Torus: majorR
    double paramB = 10.0;   ///< Box: depth,   Cyl: radius,   —,              Cone: rBottom,  Torus: minorR
    double paramC = 10.0;   ///< Box: height,  —,              —,              Cone: rTop
    int    segments = 32;   ///< Circular segments
    int stressMaterialPreset = 1; ///< 0=Acrylic, 1=Aluminum, 2=Steel
    int infillPercent = 20; ///< 0..100
    int infillPattern = 0;  ///< 0=Grid, 1=Triangles, 2=Gyroid-like

    // Subdivision & shading
    int subdivisionLevel = 0;   ///< Loop subdivision iterations (0=none, 1-5)
    bool smoothShading = false; ///< Use smooth (per-vertex) normals instead of flat
};

struct SceneFeature3d {
    int featureId = -1;     ///< Persistent feature id for dependency graph
    QString kind;           ///< create, transform, boolean, delete, duplicate
    QString label;          ///< user-visible timeline label
    int objectIndex = -1;   ///< derived/legacy linked object index (runtime convenience)
    int objectId = -1;      ///< optional linked object id (preferred over objectIndex)
    QVector<int> dependsOnFeatureIds; ///< Features that must execute before this one
    bool suppressed = false;
    QString detailJson;     ///< serialized parameters for replay/edit
};

// ── Scene Document ──────────────────────────────────────────────

/// A complete 3D design scene (equivalent of SvgDocument for 2D laser tabs).
class Scene3dDocument {
public:
    Scene3dDocument();

    // ── Object Management ──
    int addObject(SceneObject3d obj);
    void removeObject(int index);
    void removeObjects(QList<int> indices);
    SceneObject3d &object(int index);
    const SceneObject3d &object(int index) const;
    int objectCount() const;
    const QVector<SceneObject3d> &objects() const;
    void setObjects(const QVector<SceneObject3d> &objs);
    int objectIdForIndex(int index) const;
    int indexForObjectId(int objectId) const;

    // ── Selection ──
    QList<int> selectedIndices() const;
    void setSelectedIndices(const QList<int> &indices);
    void clearSelection();
    bool isSelected(int index) const;

    // ── Build plate ──
    QVector3D buildPlateSize() const;
    void setBuildPlateSize(const QVector3D &size);

    // ── Camera state (for tab restore) ──
    float cameraDistance() const;
    void setCameraDistance(float d);
    float cameraYaw() const;
    void setCameraYaw(float y);
    float cameraPitch() const;
    void setCameraPitch(float p);
    QVector3D cameraTarget() const;
    void setCameraTarget(const QVector3D &t);

    // ── Serialization ──
    QByteArray serialize() const;
    static Scene3dDocument deserialize(const QByteArray &data);

    // ── Helpers ──
    /// Merge all visible objects into a single mesh for preview/export.
    TriangleMesh mergeAllVisible() const;

    /// Merge selected objects into a single mesh.
    TriangleMesh mergeSelected() const;

    /// Deep copy.
    Scene3dDocument clone() const;

    // ── Feature Timeline ──
    int addFeature(const SceneFeature3d &feature);
    int addFeature(const QString &kind, const QString &label, int objectIndex = -1,
                   const QString &detailJson = QString(), int objectId = -1,
                   const QVector<int> &dependsOnFeatureIds = {});
    const QVector<SceneFeature3d> &features() const;
    SceneFeature3d *feature(int featureIndex);
    const SceneFeature3d *feature(int featureIndex) const;
    QString featureMoveBlockReason(int fromIndex, int toIndex) const;
    bool canMoveFeature(int fromIndex, int toIndex) const;
    bool moveFeature(int fromIndex, int toIndex);
    bool setFeatureSuppressed(int featureIndex, bool suppressed);
    bool setFeatureLabel(int featureIndex, const QString &label);
    bool setFeatureDetailJson(int featureIndex, const QString &detailJson);
    bool repairFeatureDependencies();
    QHash<int, QString> featureReplayStatuses() const;

    // ── Sketch Workspace ──
    const Sketch3dDocument &sketches() const;
    Sketch3dDocument &sketches();
    void setSketches(const Sketch3dDocument &sketches);
    int ensureDefaultSketchPlanes();
    int addSketchPlane(const QString &name,
                       const QVector3D &origin,
                       const QVector3D &normal,
                       const QVector3D &xAxis,
                       const QVector3D &yAxis,
                       bool makeActive = true);
    int activeSketchPlaneId() const;
    bool setActiveSketchPlaneId(int planeId);
    int addSketchPointOnActivePlane(const QVector3D &point = QVector3D(0, 0, 0));
    int addSketchLineOnActivePlane(const QVector3D &a, const QVector3D &b);
    const SketchEntity3d *sketchEntityById(int entityId) const;
    int sketchPlaneIdForEntity(int entityId) const;
    bool removeSketchEntityById(int entityId);
    bool setSketchEntityEndpoints(int entityId, const QVector3D &a, const QVector3D &b);
    int selectedSketchEntityId() const;
    void setSelectedSketchEntityId(int entityId);

private:
    QVector<SceneObject3d> objects_;
    QVector<SceneFeature3d> features_;
    QList<int> selectedIndices_;
    int nextObjectId_ = 1;
    int nextFeatureId_ = 1;
    Sketch3dDocument sketches_;
    int selectedSketchEntityId_ = -1;
    QVector3D buildPlateSize_{220, 220, 250}; ///< Default build plate (mm)

    // Camera state
    float cameraDistance_ = 300.0f;
    float cameraYaw_ = 45.0f;
    float cameraPitch_ = 30.0f;
    QVector3D cameraTarget_{0, 0, 0};
};

} // namespace laserapp
