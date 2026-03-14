// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "blueprint_types.h"

#include <QFile>
#include <QJsonDocument>

namespace blueprint {

// ═══════════════════════════════════════════════════════════════
//  Entity helpers
// ═══════════════════════════════════════════════════════════════

QString entityId(const SketchEntity &e)
{
    return std::visit([](const auto &v) { return v.id; }, e);
}

bool entityIsConstruction(const SketchEntity &e)
{
    return std::visit([](const auto &v) { return v.isConstruction; }, e);
}

// ═══════════════════════════════════════════════════════════════
//  Parameter serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject Parameter::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("group")] = group;
    o[QStringLiteral("type")] = static_cast<int>(type);
    o[QStringLiteral("value")] = value;
    o[QStringLiteral("min")] = minVal;
    o[QStringLiteral("max")] = maxVal;
    o[QStringLiteral("step")] = step;
    if (!unit.isEmpty()) o[QStringLiteral("unit")] = unit;
    if (!expression.isEmpty()) o[QStringLiteral("expr")] = expression;
    if (!choices.isEmpty()) {
        QJsonArray arr;
        for (const auto &c : choices) arr.append(c);
        o[QStringLiteral("choices")] = arr;
        o[QStringLiteral("choiceIndex")] = choiceIndex;
    }
    o[QStringLiteral("bool")] = boolValue;
    return o;
}

Parameter Parameter::fromJson(const QJsonObject &obj)
{
    Parameter p;
    p.id = obj[QStringLiteral("id")].toString();
    p.name = obj[QStringLiteral("name")].toString();
    p.group = obj[QStringLiteral("group")].toString();
    p.type = static_cast<ParamType>(obj[QStringLiteral("type")].toInt());
    p.value = obj[QStringLiteral("value")].toDouble();
    p.minVal = obj[QStringLiteral("min")].toDouble();
    p.maxVal = obj[QStringLiteral("max")].toDouble(1000.0);
    p.step = obj[QStringLiteral("step")].toDouble(1.0);
    p.unit = obj[QStringLiteral("unit")].toString();
    p.expression = obj[QStringLiteral("expr")].toString();
    const auto arr = obj[QStringLiteral("choices")].toArray();
    for (const auto &v : arr) p.choices.append(v.toString());
    p.choiceIndex = obj[QStringLiteral("choiceIndex")].toInt();
    p.boolValue = obj[QStringLiteral("bool")].toBool();
    return p;
}

// ═══════════════════════════════════════════════════════════════
//  Constraint serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject Constraint::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("type")] = static_cast<int>(type);
    o[QStringLiteral("entityA")] = entityA;
    if (!entityB.isEmpty()) o[QStringLiteral("entityB")] = entityB;
    o[QStringLiteral("dimValue")] = dimValue;
    if (!dimExpr.isEmpty()) o[QStringLiteral("dimExpr")] = dimExpr;
    return o;
}

Constraint Constraint::fromJson(const QJsonObject &obj)
{
    Constraint c;
    c.id = obj[QStringLiteral("id")].toString();
    c.type = static_cast<ConstraintType>(obj[QStringLiteral("type")].toInt());
    c.entityA = obj[QStringLiteral("entityA")].toString();
    c.entityB = obj[QStringLiteral("entityB")].toString();
    c.dimValue = obj[QStringLiteral("dimValue")].toDouble();
    c.dimExpr = obj[QStringLiteral("dimExpr")].toString();
    return c;
}

// ═══════════════════════════════════════════════════════════════
//  Entity serialization helpers
// ═══════════════════════════════════════════════════════════════

static QJsonObject pointToJson(const SketchPoint &p)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("point");
    o[QStringLiteral("id")] = p.id;
    o[QStringLiteral("x")] = p.x;
    o[QStringLiteral("y")] = p.y;
    if (!p.xExpr.isEmpty()) o[QStringLiteral("xExpr")] = p.xExpr;
    if (!p.yExpr.isEmpty()) o[QStringLiteral("yExpr")] = p.yExpr;
    o[QStringLiteral("construction")] = p.isConstruction;
    return o;
}

static QJsonObject lineToJson(const SketchLine &l)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("line");
    o[QStringLiteral("id")] = l.id;
    o[QStringLiteral("start")] = l.startPointId;
    o[QStringLiteral("end")] = l.endPointId;
    o[QStringLiteral("construction")] = l.isConstruction;
    return o;
}

static QJsonObject circleToJson(const SketchCircle &c)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("circle");
    o[QStringLiteral("id")] = c.id;
    o[QStringLiteral("center")] = c.centerPointId;
    o[QStringLiteral("radius")] = c.radius;
    if (!c.radiusExpr.isEmpty()) o[QStringLiteral("radiusExpr")] = c.radiusExpr;
    o[QStringLiteral("construction")] = c.isConstruction;
    return o;
}

static QJsonObject arcToJson(const SketchArc &a)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("arc");
    o[QStringLiteral("id")] = a.id;
    o[QStringLiteral("center")] = a.centerPointId;
    o[QStringLiteral("radius")] = a.radius;
    o[QStringLiteral("startAngle")] = a.startAngleDeg;
    o[QStringLiteral("sweepAngle")] = a.sweepAngleDeg;
    if (!a.radiusExpr.isEmpty()) o[QStringLiteral("radiusExpr")] = a.radiusExpr;
    if (!a.startAngleExpr.isEmpty()) o[QStringLiteral("startAngleExpr")] = a.startAngleExpr;
    if (!a.sweepAngleExpr.isEmpty()) o[QStringLiteral("sweepAngleExpr")] = a.sweepAngleExpr;
    o[QStringLiteral("construction")] = a.isConstruction;
    return o;
}

static QJsonObject rectToJson(const SketchRect &r)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("rect");
    o[QStringLiteral("id")] = r.id;
    o[QStringLiteral("origin")] = r.originPointId;
    o[QStringLiteral("w")] = r.width;
    o[QStringLiteral("h")] = r.height;
    if (!r.widthExpr.isEmpty()) o[QStringLiteral("widthExpr")] = r.widthExpr;
    if (!r.heightExpr.isEmpty()) o[QStringLiteral("heightExpr")] = r.heightExpr;
    o[QStringLiteral("cornerRadius")] = r.cornerRadius;
    if (!r.cornerRadiusExpr.isEmpty()) o[QStringLiteral("cornerRadiusExpr")] = r.cornerRadiusExpr;
    o[QStringLiteral("construction")] = r.isConstruction;
    return o;
}

static QJsonObject splineToJson(const SketchSpline &s)
{
    QJsonObject o;
    o[QStringLiteral("etype")] = QStringLiteral("spline");
    o[QStringLiteral("id")] = s.id;
    QJsonArray pts;
    for (const auto &pid : s.controlPointIds) pts.append(pid);
    o[QStringLiteral("controlPoints")] = pts;
    o[QStringLiteral("closed")] = s.closed;
    o[QStringLiteral("construction")] = s.isConstruction;
    return o;
}

static QJsonObject entityToJson(const SketchEntity &e)
{
    return std::visit([](const auto &v) -> QJsonObject {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, SketchPoint>) return pointToJson(v);
        else if constexpr (std::is_same_v<T, SketchLine>) return lineToJson(v);
        else if constexpr (std::is_same_v<T, SketchCircle>) return circleToJson(v);
        else if constexpr (std::is_same_v<T, SketchArc>) return arcToJson(v);
        else if constexpr (std::is_same_v<T, SketchRect>) return rectToJson(v);
        else if constexpr (std::is_same_v<T, SketchSpline>) return splineToJson(v);
        else return {};
    }, e);
}

static SketchEntity entityFromJson(const QJsonObject &obj)
{
    const auto etype = obj[QStringLiteral("etype")].toString();

    if (etype == QStringLiteral("point")) {
        SketchPoint p;
        p.id = obj[QStringLiteral("id")].toString();
        p.x = obj[QStringLiteral("x")].toDouble();
        p.y = obj[QStringLiteral("y")].toDouble();
        p.xExpr = obj[QStringLiteral("xExpr")].toString();
        p.yExpr = obj[QStringLiteral("yExpr")].toString();
        p.isConstruction = obj[QStringLiteral("construction")].toBool();
        return p;
    }
    if (etype == QStringLiteral("line")) {
        SketchLine l;
        l.id = obj[QStringLiteral("id")].toString();
        l.startPointId = obj[QStringLiteral("start")].toString();
        l.endPointId = obj[QStringLiteral("end")].toString();
        l.isConstruction = obj[QStringLiteral("construction")].toBool();
        return l;
    }
    if (etype == QStringLiteral("circle")) {
        SketchCircle c;
        c.id = obj[QStringLiteral("id")].toString();
        c.centerPointId = obj[QStringLiteral("center")].toString();
        c.radius = obj[QStringLiteral("radius")].toDouble(10);
        c.radiusExpr = obj[QStringLiteral("radiusExpr")].toString();
        c.isConstruction = obj[QStringLiteral("construction")].toBool();
        return c;
    }
    if (etype == QStringLiteral("arc")) {
        SketchArc a;
        a.id = obj[QStringLiteral("id")].toString();
        a.centerPointId = obj[QStringLiteral("center")].toString();
        a.radius = obj[QStringLiteral("radius")].toDouble(10);
        a.startAngleDeg = obj[QStringLiteral("startAngle")].toDouble();
        a.sweepAngleDeg = obj[QStringLiteral("sweepAngle")].toDouble(90);
        a.radiusExpr = obj[QStringLiteral("radiusExpr")].toString();
        a.startAngleExpr = obj[QStringLiteral("startAngleExpr")].toString();
        a.sweepAngleExpr = obj[QStringLiteral("sweepAngleExpr")].toString();
        a.isConstruction = obj[QStringLiteral("construction")].toBool();
        return a;
    }
    if (etype == QStringLiteral("rect")) {
        SketchRect r;
        r.id = obj[QStringLiteral("id")].toString();
        r.originPointId = obj[QStringLiteral("origin")].toString();
        r.width = obj[QStringLiteral("w")].toDouble(20);
        r.height = obj[QStringLiteral("h")].toDouble(10);
        r.widthExpr = obj[QStringLiteral("widthExpr")].toString();
        r.heightExpr = obj[QStringLiteral("heightExpr")].toString();
        r.cornerRadius = obj[QStringLiteral("cornerRadius")].toDouble();
        r.cornerRadiusExpr = obj[QStringLiteral("cornerRadiusExpr")].toString();
        r.isConstruction = obj[QStringLiteral("construction")].toBool();
        return r;
    }
    if (etype == QStringLiteral("spline")) {
        SketchSpline s;
        s.id = obj[QStringLiteral("id")].toString();
        const auto arr = obj[QStringLiteral("controlPoints")].toArray();
        for (const auto &v : arr) s.controlPointIds.append(v.toString());
        s.closed = obj[QStringLiteral("closed")].toBool();
        s.isConstruction = obj[QStringLiteral("construction")].toBool();
        return s;
    }
    // Fallback: empty point
    return SketchPoint{};
}

// ═══════════════════════════════════════════════════════════════
//  Blueprint serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject Blueprint::toJson() const
{
    QJsonObject root;
    root[QStringLiteral("format")] = QStringLiteral("axisglam-blueprint");
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("id")] = id;
    root[QStringLiteral("name")] = name;
    root[QStringLiteral("description")] = description;
    root[QStringLiteral("author")] = author;
    root[QStringLiteral("category")] = category;
    if (!tags.isEmpty()) {
        QJsonArray tagArr;
        for (const auto &t : tags) tagArr.append(t);
        root[QStringLiteral("tags")] = tagArr;
    }
    if (!thumbnailBase64.isEmpty())
        root[QStringLiteral("thumbnail")] = thumbnailBase64;

    // Parameters
    QJsonArray paramArr;
    for (const auto &p : parameters) paramArr.append(p.toJson());
    root[QStringLiteral("parameters")] = paramArr;

    // Entities
    QJsonArray entArr;
    for (const auto &e : entities) entArr.append(entityToJson(e));
    root[QStringLiteral("entities")] = entArr;

    // Constraints
    QJsonArray conArr;
    for (const auto &c : constraints) conArr.append(c.toJson());
    root[QStringLiteral("constraints")] = conArr;

    root[QStringLiteral("closedProfiles")] = closedProfiles;
    root[QStringLiteral("defaultLayers")] = defaultLayers;

    return root;
}

Blueprint Blueprint::fromJson(const QJsonObject &root)
{
    Blueprint bp;
    bp.id = root[QStringLiteral("id")].toString();
    bp.name = root[QStringLiteral("name")].toString();
    bp.description = root[QStringLiteral("description")].toString();
    bp.author = root[QStringLiteral("author")].toString();
    bp.category = root[QStringLiteral("category")].toString();
    const auto tagArr = root[QStringLiteral("tags")].toArray();
    for (const auto &v : tagArr) bp.tags.append(v.toString());
    bp.thumbnailBase64 = root[QStringLiteral("thumbnail")].toString();

    const auto paramArr = root[QStringLiteral("parameters")].toArray();
    for (const auto &v : paramArr) bp.parameters.append(Parameter::fromJson(v.toObject()));

    const auto entArr = root[QStringLiteral("entities")].toArray();
    for (const auto &v : entArr) bp.entities.append(entityFromJson(v.toObject()));

    const auto conArr = root[QStringLiteral("constraints")].toArray();
    for (const auto &v : conArr) bp.constraints.append(Constraint::fromJson(v.toObject()));

    bp.closedProfiles = root[QStringLiteral("closedProfiles")].toBool(true);
    bp.defaultLayers = root[QStringLiteral("defaultLayers")].toInt(1);

    return bp;
}

QByteArray Blueprint::toJsonBytes() const
{
    return QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
}

Blueprint Blueprint::fromJsonBytes(const QByteArray &data)
{
    const auto doc = QJsonDocument::fromJson(data);
    return fromJson(doc.object());
}

bool Blueprint::saveToFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

std::optional<Blueprint> Blueprint::loadFromFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (doc.isNull()) return std::nullopt;
    return fromJson(doc.object());
}

// ═══════════════════════════════════════════════════════════════
//  Blueprint helpers
// ═══════════════════════════════════════════════════════════════

const Parameter *Blueprint::findParam(const QString &pid) const
{
    for (const auto &p : parameters)
        if (p.id == pid) return &p;
    return nullptr;
}

Parameter *Blueprint::findParam(const QString &pid)
{
    for (auto &p : parameters)
        if (p.id == pid) return &p;
    return nullptr;
}

SketchPoint *Blueprint::findPoint(const QString &pid)
{
    for (auto &e : entities) {
        if (auto *pt = std::get_if<SketchPoint>(&e)) {
            if (pt->id == pid) return pt;
        }
    }
    return nullptr;
}

const SketchPoint *Blueprint::findPoint(const QString &pid) const
{
    for (const auto &e : entities) {
        if (const auto *pt = std::get_if<SketchPoint>(&e)) {
            if (pt->id == pid) return pt;
        }
    }
    return nullptr;
}

// ═══════════════════════════════════════════════════════════════
//  Geometry generation — resolve entities to painter paths
// ═══════════════════════════════════════════════════════════════

QVector<QPainterPath> Blueprint::generatePaths() const
{
    QVector<QPainterPath> paths;

    for (const auto &e : entities) {
        if (entityIsConstruction(e)) continue;

        std::visit([&](const auto &v) {
            using T = std::decay_t<decltype(v)>;

            if constexpr (std::is_same_v<T, SketchPoint>) {
                // Points don't produce output paths
            }
            else if constexpr (std::is_same_v<T, SketchLine>) {
                const auto *p1 = findPoint(v.startPointId);
                const auto *p2 = findPoint(v.endPointId);
                if (p1 && p2) {
                    QPainterPath p;
                    p.moveTo(p1->x, p1->y);
                    p.lineTo(p2->x, p2->y);
                    paths.append(p);
                }
            }
            else if constexpr (std::is_same_v<T, SketchCircle>) {
                const auto *c = findPoint(v.centerPointId);
                if (c) {
                    QPainterPath p;
                    p.addEllipse(QPointF(c->x, c->y), v.radius, v.radius);
                    paths.append(p);
                }
            }
            else if constexpr (std::is_same_v<T, SketchArc>) {
                const auto *c = findPoint(v.centerPointId);
                if (c) {
                    QPainterPath p;
                    QRectF arcRect(c->x - v.radius, c->y - v.radius,
                                   v.radius * 2, v.radius * 2);
                    p.arcMoveTo(arcRect, v.startAngleDeg);
                    p.arcTo(arcRect, v.startAngleDeg, v.sweepAngleDeg);
                    paths.append(p);
                }
            }
            else if constexpr (std::is_same_v<T, SketchRect>) {
                const auto *o = findPoint(v.originPointId);
                if (o) {
                    QPainterPath p;
                    if (v.cornerRadius > 0)
                        p.addRoundedRect(o->x, o->y, v.width, v.height,
                                          v.cornerRadius, v.cornerRadius);
                    else
                        p.addRect(o->x, o->y, v.width, v.height);
                    paths.append(p);
                }
            }
            else if constexpr (std::is_same_v<T, SketchSpline>) {
                if (v.controlPointIds.size() >= 2) {
                    QVector<QPointF> pts;
                    for (const auto &pid : v.controlPointIds) {
                        const auto *pt = findPoint(pid);
                        if (pt) pts.append(QPointF(pt->x, pt->y));
                    }
                    if (pts.size() >= 2) {
                        QPainterPath p;
                        p.moveTo(pts[0]);
                        // Catmull-Rom-like through points
                        for (int i = 1; i < pts.size(); ++i)
                            p.lineTo(pts[i]);
                        if (v.closed) p.closeSubpath();
                        paths.append(p);
                    }
                }
            }
        }, e);
    }
    return paths;
}

} // namespace blueprint
