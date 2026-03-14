// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "js_scripting_engine.h"
#include "mainwindow.h"
#include "commands.h"
#include "svg_structured.h"

#if defined(LASERAPP_USE_QT_QML)
#include <QJSEngine>
#include <QJSValue>
#endif

// ─── DesignScriptBridge::Impl ────────────────────────────────────────────────

struct DesignScriptBridge::Impl {
    laserapp::SvgDocument doc;
};

// ─── SVG path 'd' → QPainterPath parser ─────────────────────────────────────

namespace {

// Tokenise a run of whitespace/comma-separated numbers from src starting at *pos.
static bool readNum(const QString &src, int &pos, double &out) {
    // skip whitespace and commas
    while (pos < src.size() && (src[pos].isSpace() || src[pos] == ','))
        ++pos;
    if (pos >= src.size()) return false;
    // optional sign
    int start = pos;
    if (src[pos] == '-' || src[pos] == '+') ++pos;
    bool hasDigit = false;
    while (pos < src.size() && src[pos].isDigit()) { ++pos; hasDigit = true; }
    if (pos < src.size() && src[pos] == '.') {
        ++pos;
        while (pos < src.size() && src[pos].isDigit()) { ++pos; hasDigit = true; }
    }
    if (!hasDigit) return false;
    if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
        ++pos;
        if (pos < src.size() && (src[pos] == '-' || src[pos] == '+')) ++pos;
        while (pos < src.size() && src[pos].isDigit()) ++pos;
    }
    out = src.mid(start, pos - start).toDouble();
    return true;
}

static QPainterPath parseSvgPathD(const QString &d) {
    QPainterPath pp;
    int i = 0;
    QChar cmd = 'M';
    double cx = 0, cy = 0;    // current point
    double sx = 0, sy = 0;    // sub-path start
    double qx = 0, qy = 0;    // prev quadratic ctrl (for smooth Q)
    double bx = 0, by = 0;    // prev cubic ctrl (for smooth C)

    auto skipWs = [&]() {
        while (i < d.size() && (d[i].isSpace() || d[i] == ',')) ++i;
    };

    while (i < d.size()) {
        skipWs();
        if (i >= d.size()) break;
        if (d[i].isLetter()) {
            cmd = d[i++];
        }
        bool rel = cmd.isLower();
        QChar lc = cmd.toLower();
        double a[7];

        auto R = [&](int n) -> bool {
            for (int k = 0; k < n; ++k) if (!readNum(d, i, a[k])) return false;
            return true;
        };

        if (lc == 'm') {
            if (!R(2)) break;
            double x = rel ? cx + a[0] : a[0];
            double y = rel ? cy + a[1] : a[1];
            pp.moveTo(x, y);
            cx = sx = x; cy = sy = y;
            // subsequent coords are implicit l/L
            cmd = rel ? 'l' : 'L';
        } else if (lc == 'z') {
            pp.closeSubpath();
            cx = sx; cy = sy;
            // cmd stays z so next iteration re-reads it as letter
        } else if (lc == 'l') {
            if (!R(2)) break;
            double x = rel ? cx + a[0] : a[0];
            double y = rel ? cy + a[1] : a[1];
            pp.lineTo(x, y);
            cx = x; cy = y;
        } else if (lc == 'h') {
            if (!R(1)) break;
            double x = rel ? cx + a[0] : a[0];
            pp.lineTo(x, cy);
            cx = x;
        } else if (lc == 'v') {
            if (!R(1)) break;
            double y = rel ? cy + a[0] : a[0];
            pp.lineTo(cx, y);
            cy = y;
        } else if (lc == 'c') {
            if (!R(6)) break;
            double x1 = rel ? cx+a[0] : a[0], y1 = rel ? cy+a[1] : a[1];
            double x2 = rel ? cx+a[2] : a[2], y2 = rel ? cy+a[3] : a[3];
            double  x = rel ? cx+a[4] : a[4],  y = rel ? cy+a[5] : a[5];
            pp.cubicTo(x1, y1, x2, y2, x, y);
            bx = x2; by = y2;
            cx = x; cy = y;
        } else if (lc == 's') {
            if (!R(4)) break;
            double x1 = 2*cx - bx, y1 = 2*cy - by;
            double x2 = rel ? cx+a[0] : a[0], y2 = rel ? cy+a[1] : a[1];
            double  x = rel ? cx+a[2] : a[2],  y = rel ? cy+a[3] : a[3];
            pp.cubicTo(x1, y1, x2, y2, x, y);
            bx = x2; by = y2;
            cx = x; cy = y;
        } else if (lc == 'q') {
            if (!R(4)) break;
            double x1 = rel ? cx+a[0] : a[0], y1 = rel ? cy+a[1] : a[1];
            double  x = rel ? cx+a[2] : a[2],  y = rel ? cy+a[3] : a[3];
            pp.quadTo(x1, y1, x, y);
            qx = x1; qy = y1;
            cx = x; cy = y;
        } else if (lc == 't') {
            if (!R(2)) break;
            double x1 = 2*cx - qx, y1 = 2*cy - qy;
            double  x = rel ? cx+a[0] : a[0],  y = rel ? cy+a[1] : a[1];
            pp.quadTo(x1, y1, x, y);
            qx = x1; qy = y1;
            cx = x; cy = y;
        } else if (lc == 'a') {
            // Arc — approximate with a cubic for the common case.
            if (!R(7)) break;
            double rx = std::abs(a[0]), ry = std::abs(a[1]);
            // a[2]=x-rotation, a[3]=large-arc, a[4]=sweep, a[5]=dx, a[6]=dy
            double ex = rel ? cx + a[5] : a[5], ey = rel ? cy + a[6] : a[6];
            if (rx < 1e-9 || ry < 1e-9) {
                pp.lineTo(ex, ey);
            } else {
                // Simple midpoint approximation via two cubics.
                double mx = (cx + ex) * 0.5, my = (cy + ey) * 0.5;
                double t = (a[4] != 0) ? 1 : -1;
                double cpx = mx - t * (ey - cy) * 0.4;
                double cpy = my + t * (ex - cx) * 0.4;
                pp.quadTo(cpx, cpy, ex, ey);
            }
            cx = ex; cy = ey;
        } else {
            ++i; // skip unknown command
        }
    }
    return pp;
}

} // namespace

// ─── DesignScriptBridge ──────────────────────────────────────────────────────

DesignScriptBridge::DesignScriptBridge(MainWindow *mw,
                                        const laserapp::SvgDocument &startDoc,
                                        QObject *parent)
    : QObject(parent)
    , mainWindow_(mw)
    , impl_(std::make_unique<Impl>())
{
    impl_->doc = startDoc;
}

DesignScriptBridge::~DesignScriptBridge() = default;

const laserapp::SvgDocument &DesignScriptBridge::resultDocument() const {
    return impl_->doc;
}

double DesignScriptBridge::documentWidth() const {
    return impl_->doc.width.toDouble();
}

double DesignScriptBridge::documentHeight() const {
    return impl_->doc.height.toDouble();
}

int DesignScriptBridge::layerCount() const {
    return impl_->doc.layers.size();
}

QString DesignScriptBridge::layerName(int i) const {
    if (i < 0 || i >= impl_->doc.layers.size()) return {};
    return impl_->doc.layers[i].name;
}

QString DesignScriptBridge::layerColor(int i) const {
    if (i < 0 || i >= impl_->doc.layers.size()) return {};
    return impl_->doc.layers[i].color.name();
}

int DesignScriptBridge::shapeCount() const {
    return impl_->doc.shapes.size();
}

QVariantMap DesignScriptBridge::shapeAt(int i) const {
    if (i < 0 || i >= impl_->doc.shapes.size()) return {};
    const auto &s = impl_->doc.shapes[i];
    QVariantMap m;
    m[QStringLiteral("index")]      = i;
    m[QStringLiteral("id")]         = s.id;
    m[QStringLiteral("layerIndex")] = s.layerIndex;
    switch (s.type) {
    case laserapp::SvgShapeType::Rect:
        m[QStringLiteral("type")]   = QStringLiteral("rect");
        m[QStringLiteral("x")]      = s.translate.x() + s.rect.x();
        m[QStringLiteral("y")]      = s.translate.y() + s.rect.y();
        m[QStringLiteral("width")]  = s.rect.width();
        m[QStringLiteral("height")] = s.rect.height();
        break;
    case laserapp::SvgShapeType::Circle:
        m[QStringLiteral("type")] = QStringLiteral("circle");
        m[QStringLiteral("cx")]   = s.translate.x() + s.p1.x();
        m[QStringLiteral("cy")]   = s.translate.y() + s.p1.y();
        m[QStringLiteral("r")]    = s.rect.width(); // radius stored in rect.width
        break;
    case laserapp::SvgShapeType::Ellipse:
        m[QStringLiteral("type")] = QStringLiteral("ellipse");
        m[QStringLiteral("cx")]   = s.translate.x() + s.p1.x();
        m[QStringLiteral("cy")]   = s.translate.y() + s.p1.y();
        m[QStringLiteral("rx")]   = s.rect.width();
        m[QStringLiteral("ry")]   = s.rect.height();
        break;
    case laserapp::SvgShapeType::Line:
        m[QStringLiteral("type")] = QStringLiteral("line");
        m[QStringLiteral("x1")]   = s.translate.x() + s.p1.x();
        m[QStringLiteral("y1")]   = s.translate.y() + s.p1.y();
        m[QStringLiteral("x2")]   = s.translate.x() + s.p2.x();
        m[QStringLiteral("y2")]   = s.translate.y() + s.p2.y();
        break;
    case laserapp::SvgShapeType::Text:
        m[QStringLiteral("type")]     = QStringLiteral("text");
        m[QStringLiteral("x")]        = s.translate.x();
        m[QStringLiteral("y")]        = s.translate.y();
        m[QStringLiteral("text")]     = s.text;
        m[QStringLiteral("fontSize")] = s.fontSize;
        break;
    default:
        m[QStringLiteral("type")] = QStringLiteral("path");
        m[QStringLiteral("x")]    = s.translate.x();
        m[QStringLiteral("y")]    = s.translate.y();
        break;
    }
    return m;
}

void DesignScriptBridge::addRect(double x, double y, double w, double h, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type = laserapp::SvgShapeType::Rect;
    shape.rect = QRectF(x, y, w, h);
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addRect(%1, %2, %3\xd7%4) \u2192 layer %5")
                    .arg(x).arg(y).arg(w).arg(h).arg(layerIndex));
}

void DesignScriptBridge::addCircle(double cx, double cy, double r, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type = laserapp::SvgShapeType::Circle;
    shape.p1   = QPointF(cx, cy);
    shape.rect = QRectF(0, 0, r, r); // radius stored in rect.width
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addCircle(%1, %2, r=%3) \u2192 layer %4")
                    .arg(cx).arg(cy).arg(r).arg(layerIndex));
}

void DesignScriptBridge::addEllipse(double cx, double cy, double rx, double ry, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type = laserapp::SvgShapeType::Ellipse;
    shape.p1   = QPointF(cx, cy);
    shape.rect = QRectF(0, 0, rx, ry); // rx/ry stored in rect width/height
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addEllipse(%1, %2, rx=%3, ry=%4) \u2192 layer %5")
                    .arg(cx).arg(cy).arg(rx).arg(ry).arg(layerIndex));
}

void DesignScriptBridge::addLine(double x1, double y1, double x2, double y2, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type = laserapp::SvgShapeType::Line;
    shape.p1   = QPointF(x1, y1);
    shape.p2   = QPointF(x2, y2);
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addLine((%1,%2)\u2192(%3,%4)) \u2192 layer %5")
                    .arg(x1).arg(y1).arg(x2).arg(y2).arg(layerIndex));
}

void DesignScriptBridge::addPath(const QString &svgD, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type = laserapp::SvgShapeType::Path;
    shape.path = parseSvgPathD(svgD);
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addPath('%1\u2026') \u2192 layer %2")
                    .arg(svgD.left(40)).arg(layerIndex));
}

void DesignScriptBridge::addText(double x, double y, const QString &text,
                                  double fontSize, int layerIndex) {
    laserapp::SvgShape shape;
    shape.type     = laserapp::SvgShapeType::Text;
    shape.translate = QPointF(x, y);
    shape.text     = text;
    shape.fontSize = fontSize;
    shape.layerIndex = qBound(0, layerIndex, qMax(0, impl_->doc.layers.size() - 1));
    impl_->doc.shapes.append(shape);
    dirty_ = true;
    emit outputLine(QStringLiteral("addText('%1') at (%2,%3) \u2192 layer %4")
                    .arg(text).arg(x).arg(y).arg(layerIndex));
}

void DesignScriptBridge::translateShape(int i, double dx, double dy) {
    if (i < 0 || i >= impl_->doc.shapes.size()) {
        emit outputLine(QStringLiteral("translateShape: index %1 out of range (0\u2013%2)")
                        .arg(i).arg(impl_->doc.shapes.size() - 1));
        return;
    }
    impl_->doc.shapes[i].translate += QPointF(dx, dy);
    dirty_ = true;
    emit outputLine(QStringLiteral("translateShape(%1, %2, %3)").arg(i).arg(dx).arg(dy));
}

void DesignScriptBridge::deleteShape(int i) {
    if (i < 0 || i >= impl_->doc.shapes.size()) {
        emit outputLine(QStringLiteral("deleteShape: index %1 out of range").arg(i));
        return;
    }
    impl_->doc.shapes.removeAt(i);
    dirty_ = true;
    emit outputLine(QStringLiteral("deleteShape(%1)").arg(i));
}

void DesignScriptBridge::duplicateShape(int i) {
    if (i < 0 || i >= impl_->doc.shapes.size()) {
        emit outputLine(QStringLiteral("duplicateShape: index %1 out of range").arg(i));
        return;
    }
    laserapp::SvgShape copy = impl_->doc.shapes[i];
    copy.id.clear();
    copy.translate += QPointF(5.0, 5.0);
    impl_->doc.shapes.append(copy);
    dirty_ = true;
    emit outputLine(QStringLiteral("duplicateShape(%1) \u2192 index %2")
                    .arg(i).arg(impl_->doc.shapes.size() - 1));
}

void DesignScriptBridge::log(const QString &msg) {
    emit outputLine(msg);
}

void DesignScriptBridge::alert(const QString &msg) {
    QMessageBox::information(nullptr, QStringLiteral("Script"), msg);
}

// ─── DesignScriptEngine ──────────────────────────────────────────────────────

DesignScriptEngine::DesignScriptEngine(MainWindow *mw, QObject *parent)
    : QObject(parent), mainWindow_(mw) {}

void DesignScriptEngine::runScript(const QString &code) {
#if defined(LASERAPP_USE_QT_QML)
    const laserapp::SvgDocument before = mainWindow_->currentDocument();
    auto *bridge = new DesignScriptBridge(mainWindow_, before, this);
    connect(bridge, &DesignScriptBridge::outputLine,
            this,   &DesignScriptEngine::outputLine);

    QJSEngine engine;
    engine.installExtensions(QJSEngine::ConsoleExtension);

    QJSValue bridgeValue = engine.newQObject(bridge);
    engine.globalObject().setProperty(QStringLiteral("axisglam"), bridgeValue);

    // Convenience shorthands so scripts can call log()/alert() directly.
    engine.evaluate(QStringLiteral(
        "var log   = function(m){ axisglam.log(String(m)); };\n"
        "var print = log;\n"
        "var alert = function(m){ axisglam.alert(String(m)); };\n"
    ));

    QJSValue result = engine.evaluate(code, QStringLiteral("<script>"));
    if (result.isError()) {
        const QString err = QStringLiteral("Error at line %1: %2")
                            .arg(result.property(QStringLiteral("lineNumber")).toInt())
                            .arg(result.toString());
        emit outputLine(err);
        emit scriptFinished(false, err);
        return;
    }

    if (bridge->hasChanges()) {
        mainWindow_->commitScriptDocument(before, bridge->resultDocument(),
                                          QStringLiteral("Run Script"));
        emit outputLine(QStringLiteral("\u2713 Document updated."));
    } else {
        emit outputLine(QStringLiteral("\u2713 Script complete (no document changes)."));
    }
    emit scriptFinished(true, {});
#else
    Q_UNUSED(code)
    emit outputLine(QStringLiteral(
        "JS scripting requires the Qt Qml module, which was not found at build time."));
    emit scriptFinished(false, QStringLiteral("Qt Qml module unavailable"));
#endif
}
