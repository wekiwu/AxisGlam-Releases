// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "feature_script_engine.h"

#ifdef LASERAPP_USE_QT_QML

#include "svg_structured.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <cmath>

// ─── SVG path 'd' attribute → QPainterPath (minimal parser) ─────────────────
namespace {
static bool fs_readNum(const QString &src, int &pos, double &out) {
    while (pos < src.size() && (src[pos].isSpace() || src[pos] == ',')) ++pos;
    if (pos >= src.size()) return false;
    int start = pos;
    if (src[pos] == '-' || src[pos] == '+') ++pos;
    bool hasDigit = false;
    while (pos < src.size() && src[pos].isDigit()) { ++pos; hasDigit = true; }
    if (pos < src.size() && src[pos] == '.') { ++pos; while (pos < src.size() && src[pos].isDigit()) { ++pos; hasDigit = true; } }
    if (!hasDigit) return false;
    if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) { ++pos; if (pos < src.size() && (src[pos]=='-'||src[pos]=='+')) ++pos; while (pos < src.size() && src[pos].isDigit()) ++pos; }
    out = src.mid(start, pos - start).toDouble();
    return true;
}
static QPainterPath fs_parseSvgPathD(const QString &d) {
    QPainterPath pp;
    int i = 0; QChar cmd = 'M';
    double cx = 0, cy = 0, sx = 0, sy = 0;
    auto skipWs = [&]() { while (i < d.size() && (d[i].isSpace() || d[i] == ',')) ++i; };
    while (i < d.size()) {
        skipWs(); if (i >= d.size()) break;
        if (d[i].isLetter()) cmd = d[i++];
        bool rel = cmd.isLower(); QChar lc = cmd.toLower(); double a[7];
        auto R = [&](int n) -> bool { for (int k=0;k<n;++k) if (!fs_readNum(d,i,a[k])) return false; return true; };
        if (lc=='m') { if(!R(2))break; double x=rel?cx+a[0]:a[0],y=rel?cy+a[1]:a[1]; pp.moveTo(x,y); cx=sx=x;cy=sy=y; cmd=rel?'l':'L'; }
        else if (lc=='z') { pp.closeSubpath(); cx=sx;cy=sy; }
        else if (lc=='l') { if(!R(2))break; double x=rel?cx+a[0]:a[0],y=rel?cy+a[1]:a[1]; pp.lineTo(x,y); cx=x;cy=y; }
        else if (lc=='h') { if(!R(1))break; double x=rel?cx+a[0]:a[0]; pp.lineTo(x,cy); cx=x; }
        else if (lc=='v') { if(!R(1))break; double y=rel?cy+a[0]:a[0]; pp.lineTo(cx,y); cy=y; }
        else if (lc=='c') { if(!R(6))break; double x1=rel?cx+a[0]:a[0],y1=rel?cy+a[1]:a[1],x2=rel?cx+a[2]:a[2],y2=rel?cy+a[3]:a[3],x=rel?cx+a[4]:a[4],y=rel?cy+a[5]:a[5]; pp.cubicTo(x1,y1,x2,y2,x,y); cx=x;cy=y; }
        else if (lc=='q') { if(!R(4))break; double x1=rel?cx+a[0]:a[0],y1=rel?cy+a[1]:a[1],x=rel?cx+a[2]:a[2],y=rel?cy+a[3]:a[3]; pp.quadTo(x1,y1,x,y); cx=x;cy=y; }
        else if (lc=='a') { if(!R(7))break; double ex=rel?cx+a[5]:a[5],ey=rel?cy+a[6]:a[6]; pp.lineTo(ex,ey); cx=ex;cy=ey; }
        else ++i;
    }
    return pp;
}
} // namespace

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  FeatureParam serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject FeatureParam::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")]  = name;
    o[QStringLiteral("label")] = label;
    o[QStringLiteral("type")]  = static_cast<int>(type);
    o[QStringLiteral("desc")]  = description;
    if (defaultValue.isValid())
        o[QStringLiteral("default")] = QJsonValue::fromVariant(defaultValue);
    if (minValue.isValid())
        o[QStringLiteral("min")] = QJsonValue::fromVariant(minValue);
    if (maxValue.isValid())
        o[QStringLiteral("max")] = QJsonValue::fromVariant(maxValue);
    if (!enumValues.isEmpty()) {
        QJsonArray ea;
        for (const auto &v : enumValues) ea.append(v);
        o[QStringLiteral("enums")] = ea;
    }
    return o;
}

FeatureParam FeatureParam::fromJson(const QJsonObject &obj)
{
    FeatureParam p;
    p.name        = obj[QStringLiteral("name")].toString();
    p.label       = obj[QStringLiteral("label")].toString();
    p.type        = static_cast<FeatureParamType>(obj[QStringLiteral("type")].toInt());
    p.description = obj[QStringLiteral("desc")].toString();
    p.defaultValue = obj[QStringLiteral("default")].toVariant();
    p.minValue     = obj[QStringLiteral("min")].toVariant();
    p.maxValue     = obj[QStringLiteral("max")].toVariant();
    for (const auto &v : obj[QStringLiteral("enums")].toArray())
        p.enumValues.append(v.toString());
    return p;
}

// ═══════════════════════════════════════════════════════════════
//  FeatureDefinition serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject FeatureDefinition::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")]       = id;
    o[QStringLiteral("name")]     = name;
    o[QStringLiteral("author")]   = author;
    o[QStringLiteral("desc")]     = description;
    o[QStringLiteral("cat")]      = category;
    o[QStringLiteral("code")]     = sourceCode;
    o[QStringLiteral("icon")]     = iconPath;
    o[QStringLiteral("ver")]      = version;
    o[QStringLiteral("builtin")]  = builtIn;
    o[QStringLiteral("depr")]     = deprecated;
    QJsonArray pa;
    for (const auto &p : parameters) pa.append(p.toJson());
    o[QStringLiteral("params")] = pa;
    return o;
}

FeatureDefinition FeatureDefinition::fromJson(const QJsonObject &obj)
{
    FeatureDefinition d;
    d.id          = obj[QStringLiteral("id")].toString();
    d.name        = obj[QStringLiteral("name")].toString();
    d.author      = obj[QStringLiteral("author")].toString();
    d.description = obj[QStringLiteral("desc")].toString();
    d.category    = obj[QStringLiteral("cat")].toString();
    d.sourceCode  = obj[QStringLiteral("code")].toString();
    d.iconPath    = obj[QStringLiteral("icon")].toString();
    d.version     = obj[QStringLiteral("ver")].toInt(1);
    d.builtIn     = obj[QStringLiteral("builtin")].toBool();
    d.deprecated  = obj[QStringLiteral("depr")].toBool();
    for (const auto &v : obj[QStringLiteral("params")].toArray())
        d.parameters.append(FeatureParam::fromJson(v.toObject()));
    return d;
}

// ═══════════════════════════════════════════════════════════════
//  FeatureInstance serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject FeatureInstance::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("defId")] = definitionId;
    o[QStringLiteral("supp")]  = suppressed;
    o[QStringLiteral("idx")]   = insertionIndex;
    QJsonObject pv;
    for (auto it = paramValues.cbegin(); it != paramValues.cend(); ++it)
        pv[it.key()] = QJsonValue::fromVariant(it.value());
    o[QStringLiteral("vals")] = pv;
    return o;
}

FeatureInstance FeatureInstance::fromJson(const QJsonObject &obj)
{
    FeatureInstance inst;
    inst.definitionId   = obj[QStringLiteral("defId")].toString();
    inst.suppressed     = obj[QStringLiteral("supp")].toBool();
    inst.insertionIndex = obj[QStringLiteral("idx")].toInt(-1);
    const auto pv = obj[QStringLiteral("vals")].toObject();
    for (auto it = pv.constBegin(); it != pv.constEnd(); ++it)
        inst.paramValues[it.key()] = it.value().toVariant();
    return inst;
}

// ═══════════════════════════════════════════════════════════════
//  FeatureScriptBridge
// ═══════════════════════════════════════════════════════════════

FeatureScriptBridge::FeatureScriptBridge(QObject *parent) : QObject(parent) {}

void FeatureScriptBridge::setDocument(SvgDocument *doc) { doc_ = doc; }

void FeatureScriptBridge::resetCounters() { result_ = FeatureExecResult{}; }

FeatureExecResult FeatureScriptBridge::result() const { return result_; }

int FeatureScriptBridge::addRect(double x, double y, double w, double h)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Rect;
    s.rect = QRectF(x, y, w, h);
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addCircle(double cx, double cy, double r)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Circle;
    s.rect = QRectF(cx - r, cy - r, 2 * r, 2 * r);
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addEllipse(double cx, double cy, double rx, double ry)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Ellipse;
    s.rect = QRectF(cx - rx, cy - ry, 2 * rx, 2 * ry);
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addLine(double x1, double y1, double x2, double y2)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Line;
    s.p1 = QPointF(x1, y1);
    s.p2 = QPointF(x2, y2);
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addPath(const QString &svgD)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Path;
    s.path = fs_parseSvgPathD(svgD);
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addText(const QString &text, double x, double y,
                                  double fontSize, const QString &fontFamily)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Text;
    s.text = text;
    s.rect = QRectF(x, y, 0, 0);
    s.fontSize = fontSize;
    s.fontFamily = fontFamily;
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

int FeatureScriptBridge::addPolygon(const QVariantList &points)
{
    if (!doc_) return -1;
    SvgShape s;
    s.type = SvgShapeType::Polygon;
    for (int i = 0; i + 1 < points.size(); i += 2) {
        s.points.append(QPointF(points[i].toDouble(),
                                points[i + 1].toDouble()));
    }
    doc_->shapes.append(s);
    ++result_.shapesAdded;
    return doc_->shapes.size() - 1;
}

bool FeatureScriptBridge::translateShape(int idx, double dx, double dy)
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return false;
    doc_->shapes[idx].translate += QPointF(dx, dy);
    ++result_.shapesModified;
    return true;
}

bool FeatureScriptBridge::rotateShape(int idx, double degrees)
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return false;
    doc_->shapes[idx].rotationDeg += degrees;
    ++result_.shapesModified;
    return true;
}

bool FeatureScriptBridge::scaleShape(int idx, double sx, double sy)
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return false;
    auto &shape = doc_->shapes[idx];
    shape.rect = QRectF(shape.rect.x() * sx, shape.rect.y() * sy,
                        shape.rect.width() * sx, shape.rect.height() * sy);
    ++result_.shapesModified;
    return true;
}

bool FeatureScriptBridge::setShapeStyle(int idx, const QString &stroke,
                                         double strokeWidth, const QString &fill)
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return false;
    auto &s = doc_->shapes[idx].style;
    if (!stroke.isEmpty()) s.stroke = QColor(stroke);
    if (strokeWidth >= 0) s.strokeWidth = strokeWidth;
    if (!fill.isEmpty()) {
        s.fill = QColor(fill);
        s.fillNone = false;
    }
    ++result_.shapesModified;
    return true;
}

bool FeatureScriptBridge::deleteShape(int idx)
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return false;
    doc_->shapes.removeAt(idx);
    ++result_.shapesRemoved;
    return true;
}

int     FeatureScriptBridge::shapeCount() const { return doc_ ? doc_->shapes.size() : 0; }
double  FeatureScriptBridge::shapeX(int idx) const { return (doc_ && idx >= 0 && idx < doc_->shapes.size()) ? doc_->shapes[idx].rect.x() : 0; }
double  FeatureScriptBridge::shapeY(int idx) const { return (doc_ && idx >= 0 && idx < doc_->shapes.size()) ? doc_->shapes[idx].rect.y() : 0; }
double  FeatureScriptBridge::shapeWidth(int idx) const { return (doc_ && idx >= 0 && idx < doc_->shapes.size()) ? doc_->shapes[idx].rect.width() : 0; }
double  FeatureScriptBridge::shapeHeight(int idx) const { return (doc_ && idx >= 0 && idx < doc_->shapes.size()) ? doc_->shapes[idx].rect.height() : 0; }

QString FeatureScriptBridge::shapeType(int idx) const
{
    if (!doc_ || idx < 0 || idx >= doc_->shapes.size()) return {};
    switch (doc_->shapes[idx].type) {
    case SvgShapeType::Rect:      return QStringLiteral("rect");
    case SvgShapeType::Circle:    return QStringLiteral("circle");
    case SvgShapeType::Ellipse:   return QStringLiteral("ellipse");
    case SvgShapeType::Line:      return QStringLiteral("line");
    case SvgShapeType::Polyline:  return QStringLiteral("polyline");
    case SvgShapeType::Polygon:   return QStringLiteral("polygon");
    case SvgShapeType::Path:      return QStringLiteral("path");
    case SvgShapeType::Text:      return QStringLiteral("text");
    case SvgShapeType::Image:     return QStringLiteral("image");
    }
    return {};
}

double FeatureScriptBridge::docWidth() const  { return doc_ ? doc_->width.toDouble() : 0; }
double FeatureScriptBridge::docHeight() const { return doc_ ? doc_->height.toDouble() : 0; }

double FeatureScriptBridge::lerp(double a, double b, double t) const { return a + (b - a) * t; }
double FeatureScriptBridge::clamp(double v, double lo, double hi) const { return std::max(lo, std::min(hi, v)); }
double FeatureScriptBridge::mapRange(double v, double inMin, double inMax, double outMin, double outMax) const
{
    if (std::abs(inMax - inMin) < 1e-12) return outMin;
    return outMin + (v - inMin) / (inMax - inMin) * (outMax - outMin);
}
double FeatureScriptBridge::degToRad(double deg) const { return deg * M_PI / 180.0; }
double FeatureScriptBridge::radToDeg(double rad) const { return rad * 180.0 / M_PI; }

void FeatureScriptBridge::circularPattern(int shapeIdx, double cx, double cy,
                                           int count, double startAngle)
{
    if (!doc_ || shapeIdx < 0 || shapeIdx >= doc_->shapes.size() || count < 2)
        return;
    const auto &base = doc_->shapes[shapeIdx];
    const double step = 360.0 / count;
    for (int i = 1; i < count; ++i) {
        SvgShape copy = base;
        double angle = degToRad(startAngle + step * i);
        double bx = base.rect.center().x();
        double by = base.rect.center().y();
        double dx = cx + (bx - cx) * std::cos(angle) - (by - cy) * std::sin(angle) - bx;
        double dy = cy + (bx - cx) * std::sin(angle) + (by - cy) * std::cos(angle) - by;
        copy.translate += QPointF(dx, dy);
        copy.rotationDeg += step * i;
        doc_->shapes.append(copy);
        ++result_.shapesAdded;
    }
}

void FeatureScriptBridge::linearPattern(int shapeIdx, double dx, double dy,
                                         int countX, int countY)
{
    if (!doc_ || shapeIdx < 0 || shapeIdx >= doc_->shapes.size()) return;
    const auto &base = doc_->shapes[shapeIdx];
    for (int iy = 0; iy < countY; ++iy) {
        for (int ix = 0; ix < countX; ++ix) {
            if (ix == 0 && iy == 0) continue;
            SvgShape copy = base;
            copy.translate += QPointF(dx * ix, dy * iy);
            doc_->shapes.append(copy);
            ++result_.shapesAdded;
        }
    }
}

void FeatureScriptBridge::mirrorPattern(int shapeIdx, double axisX, double axisY,
                                         double axisAngle)
{
    if (!doc_ || shapeIdx < 0 || shapeIdx >= doc_->shapes.size()) return;
    const auto &base = doc_->shapes[shapeIdx];
    SvgShape copy = base;
    double rad = degToRad(axisAngle);
    double cosA = std::cos(2 * rad), sinA = std::sin(2 * rad);
    double bx = base.rect.center().x() - axisX;
    double by = base.rect.center().y() - axisY;
    double mx = axisX + bx * cosA + by * sinA;
    double my = axisY + bx * sinA - by * cosA;
    copy.translate += QPointF(mx - base.rect.center().x(),
                              my - base.rect.center().y());
    doc_->shapes.append(copy);
    ++result_.shapesAdded;
}

void FeatureScriptBridge::log(const QString &msg)  { emit logMessage(QStringLiteral("info"), msg); }
void FeatureScriptBridge::warn(const QString &msg) { emit logMessage(QStringLiteral("warn"), msg); }
void FeatureScriptBridge::error(const QString &msg) { emit logMessage(QStringLiteral("error"), msg); }

// ═══════════════════════════════════════════════════════════════
//  FeatureScriptEngine
// ═══════════════════════════════════════════════════════════════

FeatureScriptEngine::FeatureScriptEngine(QObject *parent)
    : QObject(parent)
{
    registerBuiltIns();
}

FeatureScriptEngine::~FeatureScriptEngine() = default;

void FeatureScriptEngine::addDefinition(const FeatureDefinition &def)
{
    definitions_[def.id] = def;
    emit definitionAdded(def.id);
}

void FeatureScriptEngine::removeDefinition(const QString &id)
{
    if (definitions_.remove(id))
        emit definitionRemoved(id);
}

const FeatureDefinition *FeatureScriptEngine::definition(const QString &id) const
{
    auto it = definitions_.constFind(id);
    return (it != definitions_.constEnd()) ? &it.value() : nullptr;
}

QVector<FeatureDefinition> FeatureScriptEngine::allDefinitions() const
{
    QVector<FeatureDefinition> result;
    result.reserve(definitions_.size());
    for (const auto &d : definitions_) result.append(d);
    return result;
}

QVector<FeatureDefinition> FeatureScriptEngine::builtInFeatures() const
{
    QVector<FeatureDefinition> result;
    for (const auto &d : definitions_)
        if (d.builtIn) result.append(d);
    return result;
}

QVector<FeatureDefinition> FeatureScriptEngine::definitionsByCategory(const QString &cat) const
{
    QVector<FeatureDefinition> result;
    for (const auto &d : definitions_)
        if (d.category == cat) result.append(d);
    return result;
}

void FeatureScriptEngine::setupJsEnvironment(QJSEngine &engine,
                                               FeatureScriptBridge &bridge)
{
    auto api = engine.newQObject(&bridge);
    engine.globalObject().setProperty(QStringLiteral("FeatureAPI"), api);

    // Expose Math constants
    engine.evaluate(QStringLiteral(
        "var PI = Math.PI; var TAU = 2 * Math.PI;"
        "var sin = Math.sin; var cos = Math.cos; var tan = Math.tan;"
        "var sqrt = Math.sqrt; var abs = Math.abs;"
        "var min = Math.min; var max = Math.max;"
        "var floor = Math.floor; var ceil = Math.ceil; var round = Math.round;"
    ));
}

FeatureExecResult FeatureScriptEngine::executeFeature(const QString &definitionId,
                                                       const QHash<QString, QVariant> &params,
                                                       SvgDocument &doc)
{
    auto it = definitions_.constFind(definitionId);
    if (it == definitions_.constEnd())
        return {false, QStringLiteral("Feature '%1' not found").arg(definitionId)};

    // Inject parameter values as globals
    QString paramPreamble;
    for (const auto &p : it->parameters) {
        QVariant val = params.value(p.name, p.defaultValue);
        if (p.type == FeatureParamType::String || p.type == FeatureParamType::Enum)
            paramPreamble += QStringLiteral("var %1 = \"%2\";\n").arg(p.name, val.toString());
        else if (p.type == FeatureParamType::Boolean)
            paramPreamble += QStringLiteral("var %1 = %2;\n").arg(p.name, val.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
        else
            paramPreamble += QStringLiteral("var %1 = %2;\n").arg(p.name).arg(val.toDouble());
    }

    return executeCode(paramPreamble + it->sourceCode, doc);
}

FeatureExecResult FeatureScriptEngine::executeCode(const QString &code,
                                                    SvgDocument &doc)
{
    QJSEngine engine;
    FeatureScriptBridge bridge;
    bridge.setDocument(&doc);
    bridge.resetCounters();
    setupJsEnvironment(engine, bridge);

    QElapsedTimer timer;
    timer.start();

    QJSValue result = engine.evaluate(code);
    auto execResult = bridge.result();
    execResult.executionMs = timer.elapsed();

    if (result.isError()) {
        execResult.success = false;
        execResult.error = QStringLiteral("Line %1: %2")
            .arg(result.property(QStringLiteral("lineNumber")).toInt())
            .arg(result.toString());
    } else {
        execResult.success = true;
    }

    emit featureExecuted(QStringLiteral("inline"), execResult.success);
    return execResult;
}

int FeatureScriptEngine::addFeatureInstance(const FeatureInstance &inst)
{
    timeline_.append(inst);
    emit timelineChanged();
    return timeline_.size() - 1;
}

void FeatureScriptEngine::removeFeatureInstance(int index)
{
    if (index >= 0 && index < timeline_.size()) {
        timeline_.removeAt(index);
        emit timelineChanged();
    }
}

void FeatureScriptEngine::moveFeatureInstance(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= timeline_.size()) return;
    if (toIndex < 0 || toIndex >= timeline_.size()) return;
    auto inst = timeline_.takeAt(fromIndex);
    timeline_.insert(toIndex, inst);
    emit timelineChanged();
}

void FeatureScriptEngine::suppressFeatureInstance(int index, bool suppress)
{
    if (index >= 0 && index < timeline_.size()) {
        timeline_[index].suppressed = suppress;
        emit timelineChanged();
    }
}

const QVector<FeatureInstance> &FeatureScriptEngine::featureTimeline() const
{
    return timeline_;
}

FeatureExecResult FeatureScriptEngine::replayTimeline(SvgDocument &baseDoc)
{
    FeatureExecResult total;
    total.success = true;

    for (const auto &inst : timeline_) {
        if (inst.suppressed) continue;
        auto r = executeFeature(inst.definitionId, inst.paramValues, baseDoc);
        total.shapesAdded    += r.shapesAdded;
        total.shapesModified += r.shapesModified;
        total.shapesRemoved  += r.shapesRemoved;
        total.executionMs    += r.executionMs;
        if (!r.success) {
            total.success = false;
            total.error = QStringLiteral("Feature '%1': %2")
                .arg(inst.definitionId, r.error);
            break;
        }
    }
    return total;
}

QStringList FeatureScriptEngine::validateCode(const QString &code)
{
    QStringList errors;
    QJSEngine engine;
    FeatureScriptBridge bridge;
    setupJsEnvironment(engine, bridge);
    QJSValue result = engine.evaluate(QStringLiteral("(function() { %1 })").arg(code));
    if (result.isError())
        errors.append(result.toString());
    return errors;
}

QJsonObject FeatureScriptEngine::toJson() const
{
    QJsonObject o;
    QJsonArray da;
    for (const auto &d : definitions_)
        if (!d.builtIn) da.append(d.toJson());
    o[QStringLiteral("defs")] = da;
    QJsonArray ta;
    for (const auto &t : timeline_) ta.append(t.toJson());
    o[QStringLiteral("timeline")] = ta;
    return o;
}

FeatureScriptEngine *FeatureScriptEngine::fromJson(const QJsonObject &obj,
                                                     QObject *parent)
{
    auto *e = new FeatureScriptEngine(parent);
    for (const auto &v : obj[QStringLiteral("defs")].toArray())
        e->addDefinition(FeatureDefinition::fromJson(v.toObject()));
    for (const auto &v : obj[QStringLiteral("timeline")].toArray())
        e->timeline_.append(FeatureInstance::fromJson(v.toObject()));
    return e;
}

// ── Built-in feature definitions ───────────────────────────────
void FeatureScriptEngine::registerBuiltIns()
{
    // Dovetail joint generator
    {
        FeatureDefinition def;
        def.id       = QStringLiteral("builtin_dovetail");
        def.name     = QStringLiteral("Dovetail Joint");
        def.author   = QStringLiteral("AxisGlam");
        def.category = QStringLiteral("Joint");
        def.builtIn  = true;
        def.description = QStringLiteral("Generates interlocking dovetail pins and tails");
        def.parameters = {
            {QStringLiteral("boardWidth"),  QStringLiteral("Board Width (mm)"),  FeatureParamType::Length, 100.0, 10.0, 1000.0, {}, {}},
            {QStringLiteral("thickness"),   QStringLiteral("Thickness (mm)"),    FeatureParamType::Length,   6.0,  1.0,   50.0, {}, {}},
            {QStringLiteral("numTails"),    QStringLiteral("Number of Tails"),   FeatureParamType::Number,   3.0,  1.0,   20.0, {}, {}},
            {QStringLiteral("tailAngle"),   QStringLiteral("Tail Angle (deg)"),  FeatureParamType::Angle,   14.0,  5.0,   30.0, {}, {}},
        };
        def.sourceCode = QStringLiteral(
            "var tailW = boardWidth / (numTails * 2 + 1);\n"
            "var pinW = tailW * 0.7;\n"
            "var tanA = Math.tan(FeatureAPI.degToRad(tailAngle));\n"
            "var offset = thickness * tanA;\n"
            "for (var i = 0; i < numTails; i++) {\n"
            "  var cx = tailW + i * tailW * 2;\n"
            "  var x1 = cx - tailW/2 + offset;\n"
            "  var x2 = cx + tailW/2 - offset;\n"
            "  var pts = [x1,0, x2,0, cx+tailW/2,thickness, cx-tailW/2,thickness];\n"
            "  FeatureAPI.addPolygon(pts);\n"
            "}\n"
        );
        definitions_[def.id] = def;
    }

    // Finger joint / box joint generator
    {
        FeatureDefinition def;
        def.id       = QStringLiteral("builtin_finger_joint");
        def.name     = QStringLiteral("Finger Joint (Box Joint)");
        def.author   = QStringLiteral("AxisGlam");
        def.category = QStringLiteral("Joint");
        def.builtIn  = true;
        def.description = QStringLiteral("Generates alternating finger joint teeth");
        def.parameters = {
            {QStringLiteral("length"),     QStringLiteral("Edge Length (mm)"),  FeatureParamType::Length, 120.0, 10.0, 2000.0, {}, {}},
            {QStringLiteral("thickness"),  QStringLiteral("Material (mm)"),    FeatureParamType::Length,   3.0,  0.5,   50.0, {}, {}},
            {QStringLiteral("fingerCount"),QStringLiteral("Finger Count"),     FeatureParamType::Number,   6.0,  2.0,   50.0, {}, {}},
        };
        def.sourceCode = QStringLiteral(
            "var fw = length / fingerCount;\n"
            "for (var i = 0; i < fingerCount; i += 2) {\n"
            "  FeatureAPI.addRect(i * fw, 0, fw, thickness);\n"
            "}\n"
        );
        definitions_[def.id] = def;
    }

    // Living hinge generator
    {
        FeatureDefinition def;
        def.id       = QStringLiteral("builtin_living_hinge");
        def.name     = QStringLiteral("Living Hinge Pattern");
        def.author   = QStringLiteral("AxisGlam");
        def.category = QStringLiteral("Structural");
        def.builtIn  = true;
        def.description = QStringLiteral("Generates lattice cuts for bending flat material");
        def.parameters = {
            {QStringLiteral("width"),    QStringLiteral("Hinge Width (mm)"),   FeatureParamType::Length, 80.0, 10.0, 500.0, {}, {}},
            {QStringLiteral("height"),   QStringLiteral("Hinge Height (mm)"),  FeatureParamType::Length, 40.0, 10.0, 300.0, {}, {}},
            {QStringLiteral("rows"),     QStringLiteral("Row Count"),          FeatureParamType::Number, 8.0,   2.0,  60.0, {}, {}},
            {QStringLiteral("slitGap"),  QStringLiteral("Slit Gap (mm)"),      FeatureParamType::Length, 2.0,   0.5,  10.0, {}, {}},
        };
        def.sourceCode = QStringLiteral(
            "var rowH = height / rows;\n"
            "var slitLen = width * 0.8;\n"
            "var margin = (width - slitLen) / 2;\n"
            "for (var r = 0; r < rows; r++) {\n"
            "  var y = r * rowH;\n"
            "  var offset = (r % 2 === 0) ? 0 : slitLen / 2;\n"
            "  for (var x = margin + offset; x < width - margin; x += slitLen) {\n"
            "    var len = min(slitLen * 0.9, width - margin - x);\n"
            "    if (len > slitGap) FeatureAPI.addLine(x, y, x + len, y);\n"
            "  }\n"
            "}\n"
        );
        definitions_[def.id] = def;
    }

    // Grid / array pattern
    {
        FeatureDefinition def;
        def.id       = QStringLiteral("builtin_grid_array");
        def.name     = QStringLiteral("Grid Array");
        def.author   = QStringLiteral("AxisGlam");
        def.category = QStringLiteral("Pattern");
        def.builtIn  = true;
        def.description = QStringLiteral("Generates a grid of circles or squares");
        def.parameters = {
            {QStringLiteral("cols"),     QStringLiteral("Columns"),      FeatureParamType::Number, 5.0, 1.0, 100.0, {}, {}},
            {QStringLiteral("gridRows"), QStringLiteral("Rows"),         FeatureParamType::Number, 5.0, 1.0, 100.0, {}, {}},
            {QStringLiteral("spacing"),  QStringLiteral("Spacing (mm)"), FeatureParamType::Length, 10.0, 1.0, 200.0, {}, {}},
            {QStringLiteral("radius"),   QStringLiteral("Radius (mm)"),  FeatureParamType::Length,  3.0, 0.5,  50.0, {}, {}},
            {QStringLiteral("shape"),    QStringLiteral("Shape"),        FeatureParamType::Enum,  QStringLiteral("circle"), {}, {}, {QStringLiteral("circle"), QStringLiteral("square")}, {}},
        };
        def.sourceCode = QStringLiteral(
            "for (var r = 0; r < gridRows; r++) {\n"
            "  for (var c = 0; c < cols; c++) {\n"
            "    var cx = c * spacing; var cy = r * spacing;\n"
            "    if (shape === 'circle') FeatureAPI.addCircle(cx, cy, radius);\n"
            "    else FeatureAPI.addRect(cx - radius, cy - radius, radius*2, radius*2);\n"
            "  }\n"
            "}\n"
        );
        definitions_[def.id] = def;
    }
}

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
