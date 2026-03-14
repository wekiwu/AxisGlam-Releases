// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sheet_metal_ops.h"

#include <QtMath>
#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  SheetMetalMaterial serialization
// ══════════════════════════════════════════════════════════════

QJsonObject SheetMetalMaterial::toJson() const
{
    return QJsonObject{
        {QStringLiteral("name"),  name},
        {QStringLiteral("t"),     thickness},
        {QStringLiteral("k"),     kFactor},
        {QStringLiteral("minR"),  minBendRadius},
        {QStringLiteral("ys"),    yieldStrength},
        {QStringLiteral("ts"),    tensileStrength},
    };
}

SheetMetalMaterial SheetMetalMaterial::fromJson(const QJsonObject &obj)
{
    SheetMetalMaterial m;
    m.name            = obj[QStringLiteral("name")].toString();
    m.thickness       = obj[QStringLiteral("t")].toDouble(1.0);
    m.kFactor         = obj[QStringLiteral("k")].toDouble(0.44);
    m.minBendRadius   = obj[QStringLiteral("minR")].toDouble(0.5);
    m.yieldStrength   = obj[QStringLiteral("ys")].toDouble(250);
    m.tensileStrength = obj[QStringLiteral("ts")].toDouble(370);
    return m;
}

// ══════════════════════════════════════════════════════════════
//  FlatPattern serialization
// ══════════════════════════════════════════════════════════════

QJsonObject FlatPattern::toJson() const
{
    QJsonArray bl;
    for (int i = 0; i < bendLines.size(); ++i) {
        bl.append(QJsonObject{
            {QStringLiteral("x1"), bendLines[i].x1()},
            {QStringLiteral("y1"), bendLines[i].y1()},
            {QStringLiteral("x2"), bendLines[i].x2()},
            {QStringLiteral("y2"), bendLines[i].y2()},
            {QStringLiteral("a"),  bendAngles.value(i)},
        });
    }
    return QJsonObject{
        {QStringLiteral("w"),     totalWidth},
        {QStringLiteral("h"),     totalHeight},
        {QStringLiteral("valid"), valid},
        {QStringLiteral("bends"), bl},
    };
}

FlatPattern FlatPattern::fromJson(const QJsonObject &obj)
{
    FlatPattern fp;
    fp.totalWidth  = obj[QStringLiteral("w")].toDouble();
    fp.totalHeight = obj[QStringLiteral("h")].toDouble();
    fp.valid       = obj[QStringLiteral("valid")].toBool();
    for (const auto &v : obj[QStringLiteral("bends")].toArray()) {
        auto o = v.toObject();
        fp.bendLines.append(QLineF(o[QStringLiteral("x1")].toDouble(),
                                   o[QStringLiteral("y1")].toDouble(),
                                   o[QStringLiteral("x2")].toDouble(),
                                   o[QStringLiteral("y2")].toDouble()));
        fp.bendAngles.append(o[QStringLiteral("a")].toDouble());
    }
    return fp;
}

// ══════════════════════════════════════════════════════════════
//  Built-in materials
// ══════════════════════════════════════════════════════════════

QVector<SheetMetalMaterial> SheetMetalEngine::builtInMaterials()
{
    return {
        {QStringLiteral("Mild Steel"),        1.0,  0.44, 1.0,  250,  370},
        {QStringLiteral("Mild Steel (2mm)"),  2.0,  0.44, 2.0,  250,  370},
        {QStringLiteral("Mild Steel (3mm)"),  3.0,  0.44, 3.0,  250,  370},
        {QStringLiteral("Stainless 304"),     1.0,  0.45, 1.0,  215,  505},
        {QStringLiteral("Stainless 304 (2mm)"),2.0, 0.45, 2.0,  215,  505},
        {QStringLiteral("Aluminum 5052"),     1.0,  0.44, 1.0,  193,  228},
        {QStringLiteral("Aluminum 5052 (2mm)"),2.0, 0.44, 2.0,  193,  228},
        {QStringLiteral("Aluminum 6061-T6"),  1.6,  0.44, 1.6,  276,  310},
        {QStringLiteral("Copper"),            1.0,  0.44, 1.5,   70,  220},
        {QStringLiteral("Brass"),             1.0,  0.44, 1.0,  200,  360},
        {QStringLiteral("Galvanized Steel"),  1.2,  0.44, 1.2,  250,  370},
        {QStringLiteral("Titanium Grade 2"),  1.0,  0.42, 2.0,  275,  345},
    };
}

// ══════════════════════════════════════════════════════════════
//  Bend formulas (ISO 7438 / DIN 6935)
// ══════════════════════════════════════════════════════════════

double SheetMetalEngine::bendAllowance(double angleDeg, double radius,
                                        double thickness, double kFactor)
{
    double angleRad = qDegreesToRadians(std::abs(angleDeg));
    return angleRad * (radius + kFactor * thickness);
}

double SheetMetalEngine::bendDeduction(double angleDeg, double radius,
                                        double thickness, double kFactor)
{
    double osb = outsideSetback(angleDeg, radius, thickness);
    double ba  = bendAllowance(angleDeg, radius, thickness, kFactor);
    return 2.0 * osb - ba;
}

double SheetMetalEngine::minimumBendRadius(double thickness, double kFactor)
{
    // Simplified: min inside bend radius ≈ thickness × (1/(2k) – 1)
    if (kFactor <= 0 || kFactor > 0.5) return thickness;
    return thickness * (1.0 / (2.0 * kFactor) - 1.0);
}

double SheetMetalEngine::outsideSetback(double angleDeg, double radius,
                                         double thickness)
{
    double halfAngle = qDegreesToRadians(std::abs(angleDeg) / 2.0);
    return (radius + thickness) * std::tan(halfAngle);
}

// ══════════════════════════════════════════════════════════════
//  Bend management
// ══════════════════════════════════════════════════════════════

void SheetMetalEngine::addBend(const BendLine &bend)
{
    bends_.append(bend);
}

void SheetMetalEngine::removeBend(int id)
{
    bends_.removeIf([id](const BendLine &b) { return b.id == id; });
}

void SheetMetalEngine::reorderBends(const QVector<int> &idOrder)
{
    QVector<BendLine> reordered;
    reordered.reserve(bends_.size());
    for (int id : idOrder) {
        for (const auto &b : bends_) {
            if (b.id == id) { reordered.append(b); break; }
        }
    }
    // Append any bends not in idOrder at the end
    for (const auto &b : bends_) {
        if (!idOrder.contains(b.id)) reordered.append(b);
    }
    bends_ = std::move(reordered);
    // Reassign bend order
    for (int i = 0; i < bends_.size(); ++i)
        bends_[i].bendOrder = i;
}

void SheetMetalEngine::addFlange(const FlangeSpec &flange)
{
    flanges_.append(flange);
}

// ══════════════════════════════════════════════════════════════
//  Flat-pattern unfold
// ══════════════════════════════════════════════════════════════

FlatPattern SheetMetalEngine::unfold() const
{
    FlatPattern result;
    if (bends_.isEmpty()) {
        result.valid = false;
        return result;
    }

    // Sort bends by bendOrder
    auto sorted = bends_;
    std::sort(sorted.begin(), sorted.end(),
              [](const BendLine &a, const BendLine &b) {
                  return a.bendOrder < b.bendOrder;
              });

    double cursor = 0; // horizontal accumulator for flat development
    QPainterPath outline;

    double totalH = 0;
    for (const auto &bend : sorted) {
        double r = (bend.insideRadius < 0) ? material_.minBendRadius
                                            : bend.insideRadius;
        double ba = bendAllowance(bend.angle, r, material_.thickness,
                                  material_.kFactor);

        // Compute flange length from bend start/end 3-D points
        double seg = bend.startPt.distanceToPoint(bend.endPt);
        if (seg < 1e-6) seg = 20.0; // fallback

        totalH = std::max(totalH, seg);

        // Bend line in 2-D flat space
        result.bendLines.append(QLineF(cursor + ba * 0.5, 0,
                                       cursor + ba * 0.5, seg));
        result.bendAngles.append(bend.angle);

        cursor += ba;
    }

    // Add a nominal flange width before first bend and after last
    const double flangeW = 20.0;
    double fullWidth = flangeW + cursor + flangeW;
    outline.addRect(0, 0, fullWidth, totalH);

    // Shift bend lines by flangeW offset
    for (auto &bl : result.bendLines) {
        bl.translate(flangeW, 0);
    }

    // Process explicit flanges as additional rectangles
    for (const auto &fl : flanges_) {
        double r = material_.minBendRadius;
        double ba = bendAllowance(fl.bendAngle, r, material_.thickness,
                                  material_.kFactor);
        QLineF flBendLine(fullWidth, 0, fullWidth, totalH);
        result.bendLines.append(flBendLine);
        result.bendAngles.append(fl.bendAngle);
        fullWidth += ba + fl.flangeHeight;
        outline.addRect(fullWidth - fl.flangeHeight, 0, fl.flangeHeight, totalH);
    }

    result.outline     = outline;
    result.totalWidth  = fullWidth;
    result.totalHeight = totalH;
    result.valid       = true;
    return result;
}

// ══════════════════════════════════════════════════════════════
//  Tab-and-slot generation
// ══════════════════════════════════════════════════════════════

QVector<QRectF> SheetMetalEngine::generateTabSlots(
    const QLineF &edge, const TabSlotParams &params, double thickness)
{
    QVector<QRectF> tabs;
    double edgeLen = edge.length();
    if (edgeLen < params.tabWidth * 2) return tabs;

    int count = params.tabCount;
    if (count <= 0)
        count = static_cast<int>(edgeLen / (params.tabWidth * 3));
    count = std::max(1, count);

    double spacing = edgeLen / (count * 2.0 + 1.0);
    double tw = params.tabWidth;
    double th = thickness;
    double extra = params.slotExtra;

    QPointF dir = (edge.p2() - edge.p1());
    dir /= edgeLen; // unit vector along edge
    QPointF normal(-dir.y(), dir.x());

    for (int i = 0; i < count; ++i) {
        double t = spacing * (2 * i + 1);
        QPointF center = edge.p1() + dir * (t + tw * 0.5);
        QRectF tab(center.x() - (tw + extra) * 0.5,
                   center.y() - th * 0.5,
                   tw + extra, th);
        tabs.append(tab);
    }
    return tabs;
}

// ══════════════════════════════════════════════════════════════
//  Serialization
// ══════════════════════════════════════════════════════════════

QJsonObject SheetMetalEngine::toJson() const
{
    QJsonArray bendArr;
    for (const auto &b : bends_) {
        bendArr.append(QJsonObject{
            {QStringLiteral("id"), b.id},
            {QStringLiteral("sx"), b.startPt.x()},
            {QStringLiteral("sy"), b.startPt.y()},
            {QStringLiteral("sz"), b.startPt.z()},
            {QStringLiteral("ex"), b.endPt.x()},
            {QStringLiteral("ey"), b.endPt.y()},
            {QStringLiteral("ez"), b.endPt.z()},
            {QStringLiteral("angle"), b.angle},
            {QStringLiteral("r"),  b.insideRadius},
            {QStringLiteral("dir"), static_cast<int>(b.direction)},
            {QStringLiteral("relief"), static_cast<int>(b.relief)},
            {QStringLiteral("rw"), b.reliefWidth},
            {QStringLiteral("rd"), b.reliefDepth},
            {QStringLiteral("order"), b.bendOrder},
        });
    }
    QJsonArray flangeArr;
    for (const auto &f : flanges_) {
        flangeArr.append(QJsonObject{
            {QStringLiteral("edge"),   f.attachEdgeId},
            {QStringLiteral("h"),      f.flangeHeight},
            {QStringLiteral("a"),      f.bendAngle},
            {QStringLiteral("offset"), f.offset},
            {QStringLiteral("miter"),  f.mitered},
            {QStringLiteral("gap"),    f.miterGap},
        });
    }
    return QJsonObject{
        {QStringLiteral("material"), material_.toJson()},
        {QStringLiteral("bends"),    bendArr},
        {QStringLiteral("flanges"),  flangeArr},
    };
}

SheetMetalEngine SheetMetalEngine::fromJson(const QJsonObject &obj)
{
    SheetMetalEngine engine;
    engine.material_ = SheetMetalMaterial::fromJson(
        obj[QStringLiteral("material")].toObject());

    for (const auto &v : obj[QStringLiteral("bends")].toArray()) {
        auto o = v.toObject();
        BendLine b;
        b.id          = o[QStringLiteral("id")].toInt(-1);
        b.startPt     = QVector3D(o[QStringLiteral("sx")].toDouble(),
                                  o[QStringLiteral("sy")].toDouble(),
                                  o[QStringLiteral("sz")].toDouble());
        b.endPt       = QVector3D(o[QStringLiteral("ex")].toDouble(),
                                  o[QStringLiteral("ey")].toDouble(),
                                  o[QStringLiteral("ez")].toDouble());
        b.angle       = o[QStringLiteral("angle")].toDouble(90);
        b.insideRadius= o[QStringLiteral("r")].toDouble(-1);
        b.direction   = static_cast<BendDirection>(o[QStringLiteral("dir")].toInt());
        b.relief      = static_cast<BendReliefType>(o[QStringLiteral("relief")].toInt());
        b.reliefWidth = o[QStringLiteral("rw")].toDouble(1);
        b.reliefDepth = o[QStringLiteral("rd")].toDouble(1);
        b.bendOrder   = o[QStringLiteral("order")].toInt();
        engine.bends_.append(b);
    }
    for (const auto &v : obj[QStringLiteral("flanges")].toArray()) {
        auto o = v.toObject();
        FlangeSpec f;
        f.attachEdgeId = o[QStringLiteral("edge")].toInt(-1);
        f.flangeHeight = o[QStringLiteral("h")].toDouble(10);
        f.bendAngle    = o[QStringLiteral("a")].toDouble(90);
        f.offset       = o[QStringLiteral("offset")].toDouble();
        f.mitered      = o[QStringLiteral("miter")].toBool();
        f.miterGap     = o[QStringLiteral("gap")].toDouble(1);
        engine.flanges_.append(f);
    }
    return engine;
}

} // namespace laserapp
