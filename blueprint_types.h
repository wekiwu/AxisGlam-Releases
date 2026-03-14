// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QJsonObject>
#include <QJsonArray>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QUuid>
#include <QVector>
#include <QColor>

#include <cmath>
#include <optional>
#include <variant>

namespace blueprint {

// ═══════════════════════════════════════════════════════════════
//  Parameters — named variables with type, range, and expression
// ═══════════════════════════════════════════════════════════════

enum class ParamType { Double, Int, Bool, Choice };

struct Parameter {
    QString id;           // Unique key, e.g. "width"
    QString name;         // Display name, e.g. "Width"
    QString group;        // UI grouping, e.g. "Dimensions"
    ParamType type = ParamType::Double;

    // Value + range (Double/Int)
    double value = 0.0;
    double minVal = 0.0;
    double maxVal = 1000.0;
    double step = 1.0;
    QString unit;         // e.g. "mm", "deg", "" (empty = unitless)

    // Expression (optional formula referencing other params)
    // e.g. "width / 2" or "teeth * module"
    QString expression;

    // Choice options (for ParamType::Choice)
    QStringList choices;
    int choiceIndex = 0;

    // Bool value
    bool boolValue = false;

    double resolvedValue() const {
        if (type == ParamType::Bool) return boolValue ? 1.0 : 0.0;
        if (type == ParamType::Choice) return choiceIndex;
        return value;
    }

    QJsonObject toJson() const;
    static Parameter fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Sketch Entities — geometric primitives in the blueprint
// ═══════════════════════════════════════════════════════════════

enum class EntityType {
    Point,
    Line,
    Circle,
    Arc,
    Rectangle,
    Spline,
    Construction  // Construction geometry (non-output reference lines)
};

struct SketchPoint {
    QString id;
    double x = 0, y = 0;
    // Parameter bindings: "x" or "y" can reference a param expression
    QString xExpr, yExpr;
    bool isConstruction = false;
};

struct SketchLine {
    QString id;
    QString startPointId, endPointId;
    bool isConstruction = false;
};

struct SketchCircle {
    QString id;
    QString centerPointId;
    double radius = 10.0;
    QString radiusExpr;
    bool isConstruction = false;
};

struct SketchArc {
    QString id;
    QString centerPointId;
    double radius = 10.0;
    double startAngleDeg = 0.0;
    double sweepAngleDeg = 90.0;
    QString radiusExpr, startAngleExpr, sweepAngleExpr;
    bool isConstruction = false;
};

struct SketchRect {
    QString id;
    QString originPointId;  // Top-left corner point
    double width = 20.0, height = 10.0;
    QString widthExpr, heightExpr;
    double cornerRadius = 0.0;
    QString cornerRadiusExpr;
    bool isConstruction = false;
};

struct SketchSpline {
    QString id;
    QStringList controlPointIds;
    bool closed = false;
    bool isConstruction = false;
};

using SketchEntity = std::variant<
    SketchPoint, SketchLine, SketchCircle,
    SketchArc, SketchRect, SketchSpline
>;

QString entityId(const SketchEntity &e);
bool entityIsConstruction(const SketchEntity &e);

// ═══════════════════════════════════════════════════════════════
//  Constraints — geometric relationships between entities
// ═══════════════════════════════════════════════════════════════

enum class ConstraintType {
    // Unary
    Horizontal,       // Line is horizontal
    Vertical,         // Line is vertical
    Fixed,            // Point/entity is locked in place

    // Binary
    Coincident,       // Two points share same location
    Parallel,         // Two lines are parallel
    Perpendicular,    // Two lines are perpendicular
    Tangent,          // Line tangent to circle/arc
    Equal,            // Two lines have equal length, or circles equal radius
    Symmetric,        // Two points symmetric about a line
    Collinear,        // Two lines are collinear
    Concentric,       // Two circles/arcs share center

    // Dimensional
    Distance,         // Distance between two points or point-to-line
    Angle,            // Angle between two lines
    Radius,           // Radius of circle/arc
    DiameterDim,      // Diameter display (= 2*radius)
    HorizontalDist,   // Horizontal distance between two points
    VerticalDist,     // Vertical distance between two points
};

struct Constraint {
    QString id;
    ConstraintType type = ConstraintType::Coincident;

    // Entity/point references (1 or 2 depending on type)
    QString entityA;   // Entity or point ID
    QString entityB;   // Second entity/point (if binary or dimensional)

    // Dimensional value + expression
    double dimValue = 0.0;
    QString dimExpr;   // e.g. "width" or "teeth * 2.5"

    bool isSatisfied = true;

    QJsonObject toJson() const;
    static Constraint fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Blueprint — the full parametric design
// ═══════════════════════════════════════════════════════════════

struct Blueprint {
    // Metadata
    QString id;
    QString name;           // e.g. "Finger Joint Box"
    QString description;
    QString author;
    QString category;       // e.g. "Boxes", "Mechanical"
    QStringList tags;
    QString thumbnailBase64;

    // Parameters exposed to the user
    QVector<Parameter> parameters;

    // Sketch geometry
    QVector<SketchEntity> entities;

    // Constraints binding geometry together
    QVector<Constraint> constraints;

    // Output configuration
    bool closedProfiles = true;  // Auto-close output paths
    int defaultLayers = 1;       // How many output layers to create

    // Serialization
    QJsonObject toJson() const;
    static Blueprint fromJson(const QJsonObject &obj);
    QByteArray toJsonBytes() const;
    static Blueprint fromJsonBytes(const QByteArray &data);

    // File I/O (.axblueprint extension)
    bool saveToFile(const QString &path) const;
    static std::optional<Blueprint> loadFromFile(const QString &path);

    // Geometry generation
    QVector<QPainterPath> generatePaths() const;

    // Helpers
    const Parameter *findParam(const QString &id) const;
    Parameter *findParam(const QString &id);
    SketchPoint *findPoint(const QString &id);
    const SketchPoint *findPoint(const QString &id) const;

    static QString newId() { return QUuid::createUuid().toString(QUuid::Id128).left(8); }
};

} // namespace blueprint
