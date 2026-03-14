// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QVector3D>

namespace laserapp {

enum class SketchPlanePreset3d {
    XY,
    XZ,
    YZ,
};

enum class SketchEntityType3d {
    Line,
    Circle,
    Arc,
    Point,
};

struct SketchEntity3d {
    int id = -1;
    SketchEntityType3d type = SketchEntityType3d::Line;
    QVector3D a{0, 0, 0};
    QVector3D b{0, 0, 0};
    double radius = 0.0;
};

struct SketchConstraint3d {
    int id = -1;
    QString type;
    QVector<int> entityIds;
    double value = 0.0;
};

struct SketchDimension3d {
    int id = -1;
    QString type;
    QVector<int> entityIds;
    double value = 0.0;
    QString label;
};

struct SketchPlane3d {
    int id = -1;
    QString name;
    QVector3D origin{0, 0, 0};
    QVector3D normal{0, 0, 1};
    QVector3D xAxis{1, 0, 0};
    QVector3D yAxis{0, 1, 0};
    QVector<SketchEntity3d> entities;
    QVector<SketchConstraint3d> constraints;
    QVector<SketchDimension3d> dimensions;
};

class Sketch3dDocument {
public:
    int addPlane(const SketchPlane3d &plane);
    const QVector<SketchPlane3d> &planes() const;
    QVector<SketchPlane3d> &planes();

    int activePlaneId() const;
    int activePlaneIndex() const;
    bool setActivePlaneId(int planeId);
    bool setActivePlaneByIndex(int planeIndex);

    int ensureStandardPlane(SketchPlanePreset3d preset);
    int ensureDefaultPlanes();

    int addEntityToPlaneById(int planeId, const SketchEntity3d &entity);
    int addPointOnActivePlane(const QVector3D &point);
    int addLineOnActivePlane(const QVector3D &a, const QVector3D &b);
    const SketchEntity3d *entityById(int entityId) const;
    SketchEntity3d *entityById(int entityId);
    int planeIdForEntity(int entityId) const;
    bool removeEntityById(int entityId);

    int nextPlaneId() const;
    int nextEntityId() const;
    QJsonObject toJson() const;
    static Sketch3dDocument fromJson(const QJsonObject &obj);

private:
    QVector<SketchPlane3d> planes_;
    int nextPlaneId_ = 1;
    int nextEntityId_ = 1;
    int activePlaneId_ = -1;
};

} // namespace laserapp
