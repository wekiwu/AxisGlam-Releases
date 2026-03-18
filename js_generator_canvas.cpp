// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
#include "pch.h"
#include "js_generator_canvas.h"

#ifdef LASERAPP_USE_QT_QML

#include <QPainter>
#include <QJSValueIterator>
#include <QRegularExpression>
#include <cmath>

namespace laserapp {

// ─── Bootstrap script ─────────────────────────────────────────────────────────
// Exposes the C++ JsCanvasApi as flat global JS functions. The user's script
// calls these directly (no `c.` prefix) matching the familiar Canvas 2D API.
static const char kBootstrap[] = R"JS(
var p = {};
var _paramDefs = {};

function params(defs) {
    _paramDefs = defs;
    _c.setParamDefs(defs);
    for (var k in defs) {
        var e = defs[k];
        var t = e.type;
        if (t !== 'float' && t !== 'number' && t !== 'int' &&
            t !== 'bool' && t !== 'choice' && typeof t !== 'undefined') {
            console.warn('params(): unknown type "' + t + '" for key "' + k + '"');
        }
        if (!(k in p)) {
            p[k] = (typeof e.value !== 'undefined') ? e.value : 0;
        }
    }
}

function clear()                                { _c.clear(); }
function save()                                 { _c.save(); }
function restore()                              { _c.restore(); }
function translate(x, y)                        { _c.translate(x, y); }
function rotate(a)                              { _c.rotate(a); }
function scale(sx, sy)                          { _c.scale(sx, sy); }
function resetTransform()                       { _c.resetTransform(); }
function beginPath()                            { _c.beginPath(); }
function closePath()                            { _c.closePath(); }
function moveTo(x, y)                           { _c.moveTo(x, y); }
function lineTo(x, y)                           { _c.lineTo(x, y); }
function arc(cx,cy,r,s,e,ccw)                   { _c.arc(cx,cy,r,s,e,!!ccw); }
function arcTo(x1,y1,x2,y2,r)                  { _c.arcTo(x1,y1,x2,y2,r); }
function bezierCurveTo(c1x,c1y,c2x,c2y,x,y)   { _c.bezierCurveTo(c1x,c1y,c2x,c2y,x,y); }
function quadraticCurveTo(cpx,cpy,x,y)         { _c.quadraticCurveTo(cpx,cpy,x,y); }
function rect(x,y,w,h)                          { _c.rect(x,y,w,h); }
function ellipse(cx,cy,rx,ry,rot,s,e) {
    _c.ellipse(cx,cy,rx,ry,rot||0,s||0,e||(2*Math.PI));
}
function circle(cx,cy,r)                        { _c.circle(cx,cy,r); }
function stroke()                               { _c.stroke(); }
function fill()                                 { _c.fill(); }
function strokeRect(x,y,w,h)                   { _c.strokeRect(x,y,w,h); }
function fillRect(x,y,w,h)                     { _c.fillRect(x,y,w,h); }
function strokeCircle(cx,cy,r)                  { _c.strokeCircle(cx,cy,r); }
function fillCircle(cx,cy,r)                    { _c.fillCircle(cx,cy,r); }
function strokeStyle(c)                         { _c.strokeStyle(c); }
function fillStyle(c)                           { _c.fillStyle(c); }
function lineWidth(w)                           { _c.setLineWidth(w); }
function setLineDash(d)                         { _c.setLineDash(d); }
function lineCap(c)                             { _c.setLineCap(c); }
function lineJoin(j)                            { _c.setLineJoin(j); }
function globalAlpha(a)                         { _c.setGlobalAlpha(a); }
function font(f)                                { _c.font(f); }
function fillText(t,x,y)                        { _c.fillText(t,x,y); }
function strokeText(t,x,y)                      { _c.strokeText(t,x,y); }
function canvasWidth()                          { return _c.width(); }
function canvasHeight()                         { return _c.height(); }
)JS";

// ─── JS→JSON helper ────────────────────────────────────────────────────────────
static QJsonObject jsToJson(const QJSValue &val, int depth = 0)
{
    if (depth > 8) return {};   // prevent infinite recursion on circular references
    QJsonObject result;
    QJSValueIterator it(const_cast<QJSValue &>(val));
    while (it.hasNext()) {
        it.next();
        const QJSValue v = it.value();
        if (v.isObject() && !v.isArray())
            result[it.name()] = jsToJson(v, depth + 1);
        else if (v.isString())
            result[it.name()] = v.toString();
        else if (v.isNumber())
            result[it.name()] = v.toNumber();
        else if (v.isBool())
            result[it.name()] = v.toBool();
        else if (v.isArray()) {
            QJsonArray arr;
            const quint32 len = std::min(v.property(QStringLiteral("length")).toUInt(), quint32(1000));
            for (quint32 i = 0; i < len; ++i) {
                const QJSValue e = v.property(i);
                if (e.isNumber())      arr.append(e.toNumber());
                else if (e.isString()) arr.append(e.toString());
            }
            result[it.name()] = arr;
        }
    }
    return result;
}

// ─── JsCanvasApi ──────────────────────────────────────────────────────────────
JsCanvasApi::JsCanvasApi(QObject *parent) : QObject(parent) {}

QPointF JsCanvasApi::mapPt(double x, double y) const
{
    if (std::isnan(x) || std::isinf(x)) x = 0.0;
    if (std::isnan(y) || std::isinf(y)) y = 0.0;
    return state_.xform.map(QPointF(x, y));
}

void JsCanvasApi::resetFrame()
{
    drawList_.clear();
    state_       = {};
    stateStack_.clear();
    currentPath_ = {};
    pathClosed_  = false;
    limitsExceeded_ = false;
}

void JsCanvasApi::clear()   { resetFrame(); }
void JsCanvasApi::save()    {
    if (stateStack_.size() < kMaxStateDepth) stateStack_.push_back(state_);
}
void JsCanvasApi::restore() {
    if (!stateStack_.isEmpty()) { state_ = stateStack_.back(); stateStack_.pop_back(); }
}

void JsCanvasApi::translate(double x, double y) {
    if (std::isnan(x) || std::isinf(x) || std::isnan(y) || std::isinf(y)) return;
    state_.xform.translate(x, y);
}
void JsCanvasApi::rotate(double r) {
    if (std::isnan(r) || std::isinf(r)) return;
    state_.xform.rotateRadians(r);
}
void JsCanvasApi::scale(double sx, double sy) {
    if (std::isnan(sx) || std::isinf(sx) || std::isnan(sy) || std::isinf(sy)) return;
    state_.xform.scale(sx, sy);
}
void JsCanvasApi::resetTransform()               { state_.xform = QTransform(); }
void JsCanvasApi::setSize(double w, double h)    { canvasW_ = w; canvasH_ = h; }

void JsCanvasApi::beginPath() { currentPath_ = QPainterPath(); pathClosed_ = false; }
void JsCanvasApi::closePath() { currentPath_.closeSubpath(); pathClosed_ = true; }
void JsCanvasApi::moveTo(double x, double y) {
    if (currentPath_.elementCount() >= kMaxPathElements) { limitsExceeded_ = true; return; }
    currentPath_.moveTo(mapPt(x, y));
}
void JsCanvasApi::lineTo(double x, double y) {
    if (currentPath_.elementCount() >= kMaxPathElements) { limitsExceeded_ = true; return; }
    currentPath_.lineTo(mapPt(x, y));
}

void JsCanvasApi::arc(double cx, double cy, double r,
                       double startAngle, double endAngle, bool ccw)
{
    if (std::isnan(r) || std::isinf(r) || r <= 0.0) return;
    if (std::isnan(startAngle) || std::isinf(startAngle)) return;
    if (std::isnan(endAngle)   || std::isinf(endAngle))   return;

    // Normalize sweep to at most one full revolution.
    double sweep = endAngle - startAngle;
    if (!ccw) { if (sweep < 0.0) sweep += 2.0 * M_PI; }
    else      { if (sweep > 0.0) sweep -= 2.0 * M_PI; }
    // Clamp to [-2π, 2π] to prevent huge step counts.
    sweep = std::max(-2.0 * M_PI, std::min(2.0 * M_PI, sweep));

    const int steps = std::clamp(static_cast<int>(std::abs(sweep) * (180.0 / M_PI)), 4, kMaxArcSteps);
    for (int i = 0; i <= steps; ++i) {
        if (currentPath_.elementCount() >= kMaxPathElements) { limitsExceeded_ = true; return; }
        const double   a  = startAngle + sweep * double(i) / steps;
        const QPointF mp  = mapPt(cx + r * std::cos(a), cy + r * std::sin(a));
        if (i == 0) {
            if (currentPath_.elementCount() == 0) currentPath_.moveTo(mp);
            else                                   currentPath_.lineTo(mp);
        } else {
            currentPath_.lineTo(mp);
        }
    }
}

void JsCanvasApi::arcTo(double x1, double y1, double x2, double y2, double r)
{
    // Full Canvas 2D arcTo: draw arc of radius r tangent to lines p0→p1 and p1→p2.
    if (currentPath_.isEmpty()) { currentPath_.moveTo(mapPt(x1, y1)); return; }
    bool invertOk = false;
    const QTransform inv = state_.xform.inverted(&invertOk);
    if (!invertOk || r <= 0.0) { currentPath_.lineTo(mapPt(x1, y1)); return; }
    // Back-transform current position to canvas (pre-transform) space.
    const QPointF p0 = inv.map(currentPath_.currentPosition());
    const QPointF p1(x1, y1), p2(x2, y2);
    const double d0x = p0.x()-p1.x(), d0y = p0.y()-p1.y();
    const double d2x = p2.x()-p1.x(), d2y = p2.y()-p1.y();
    const double len0 = std::sqrt(d0x*d0x + d0y*d0y);
    const double len2 = std::sqrt(d2x*d2x + d2y*d2y);
    if (len0 < 1e-10 || len2 < 1e-10) { currentPath_.lineTo(mapPt(x1, y1)); return; }
    const double u0x = d0x/len0, u0y = d0y/len0;
    const double u2x = d2x/len2, u2y = d2y/len2;
    const double cosA = std::max(-1.0, std::min(1.0, u0x*u2x + u0y*u2y));
    const double angle = std::acos(cosA);
    if (angle < 1e-6 || angle > M_PI - 1e-6) { currentPath_.lineTo(mapPt(x1, y1)); return; }
    const double tanH = std::tan(angle * 0.5);
    const double dist = r / tanH;
    const QPointF t0(p1.x() + u0x*dist, p1.y() + u0y*dist);  // tangent on p0→p1 side
    const QPointF t2(p1.x() + u2x*dist, p1.y() + u2y*dist);  // tangent on p1→p2 side
    currentPath_.lineTo(mapPt(t0.x(), t0.y()));
    // Arc center: perpendicular from t0 (sign depends on which side of line p1 is on)
    const double cross = u0x*u2y - u0y*u2x;
    const double sign  = (cross < 0) ? 1.0 : -1.0;
    const double cx = t0.x() + sign * u0y * r;
    const double cy = t0.y() - sign * u0x * r;
    const double sa = std::atan2(t0.y()-cy, t0.x()-cx);
    const double ea = std::atan2(t2.y()-cy, t2.x()-cx);
    arc(cx, cy, r, sa, ea, cross > 0);
}

void JsCanvasApi::bezierCurveTo(double cp1x, double cp1y,
                                  double cp2x, double cp2y,
                                  double x,    double y)
{
    currentPath_.cubicTo(mapPt(cp1x, cp1y), mapPt(cp2x, cp2y), mapPt(x, y));
}

void JsCanvasApi::quadraticCurveTo(double cpx, double cpy, double x, double y)
{
    currentPath_.quadTo(mapPt(cpx, cpy), mapPt(x, y));
}

void JsCanvasApi::rect(double x, double y, double w, double h)
{
    currentPath_.moveTo(mapPt(x,   y));
    currentPath_.lineTo(mapPt(x+w, y));
    currentPath_.lineTo(mapPt(x+w, y+h));
    currentPath_.lineTo(mapPt(x,   y+h));
    currentPath_.closeSubpath();
}

void JsCanvasApi::ellipse(double cx, double cy, double rx, double ry,
                            double rotation, double startAngle, double endAngle)
{
    if (std::isnan(rx) || std::isinf(rx) || rx <= 0.0) return;
    if (std::isnan(ry) || std::isinf(ry) || ry <= 0.0) return;

    double total = endAngle - startAngle;
    // Clamp sweep to one full revolution.
    total = std::max(-2.0 * M_PI, std::min(2.0 * M_PI, total));
    if (total < 0) total += 2.0 * M_PI;

    const int    steps = std::clamp(static_cast<int>(total * (180.0 / M_PI)), 4, kMaxArcSteps);
    const double cosR  = std::cos(rotation), sinR = std::sin(rotation);
    const bool   first = (currentPath_.elementCount() == 0);
    for (int i = 0; i <= steps; ++i) {
        if (currentPath_.elementCount() >= kMaxPathElements) { limitsExceeded_ = true; return; }
        const double a  = startAngle + total * double(i) / steps;
        const double lx = rx * std::cos(a);
        const double ly = ry * std::sin(a);
        const QPointF mp = mapPt(cx + lx * cosR - ly * sinR,
                                  cy + lx * sinR + ly * cosR);
        if (i == 0) { if (first) currentPath_.moveTo(mp); else currentPath_.lineTo(mp); }
        else          currentPath_.lineTo(mp);
    }
}

void JsCanvasApi::circle(double cx, double cy, double r)
{
    arc(cx, cy, r, 0.0, 2.0 * M_PI, false);
    currentPath_.closeSubpath();
    pathClosed_ = true;
}

void JsCanvasApi::emitStroke()
{
    if (currentPath_.isEmpty()) return;
    if (drawList_.size() >= kMaxDrawCmds) { limitsExceeded_ = true; return; }
    JsDrawCmd cmd;
    cmd.type       = JsDrawCmd::Type::Stroke;
    cmd.path       = currentPath_;
    cmd.pathClosed = pathClosed_;
    cmd.lineWidth  = state_.lineWidth;
    cmd.dash       = state_.dash;
    cmd.lineCap    = state_.capStyle;
    cmd.lineJoin   = state_.joinStyle;
    QColor c       = state_.strokeColor;
    if (state_.globalAlpha < 1.0)
        c.setAlphaF(c.alphaF() * state_.globalAlpha);
    cmd.color = c;
    drawList_.push_back(std::move(cmd));
}

void JsCanvasApi::emitFill()
{
    if (currentPath_.isEmpty()) return;
    if (drawList_.size() >= kMaxDrawCmds) { limitsExceeded_ = true; return; }
    JsDrawCmd cmd;
    cmd.type  = JsDrawCmd::Type::Fill;
    cmd.path  = currentPath_;
    QColor c  = state_.fillColor;
    if (state_.globalAlpha < 1.0)
        c.setAlphaF(c.alphaF() * state_.globalAlpha);
    cmd.color = c;
    drawList_.push_back(std::move(cmd));
}

void JsCanvasApi::stroke() { emitStroke(); }
void JsCanvasApi::fill()   { emitFill(); }

void JsCanvasApi::strokeRect(double x, double y, double w, double h)
    { beginPath(); rect(x,y,w,h); emitStroke(); }
void JsCanvasApi::fillRect(double x, double y, double w, double h)
    { beginPath(); rect(x,y,w,h); emitFill(); }
void JsCanvasApi::strokeCircle(double cx, double cy, double r)
    { beginPath(); circle(cx,cy,r); emitStroke(); }
void JsCanvasApi::fillCircle(double cx, double cy, double r)
    { beginPath(); circle(cx,cy,r); emitFill(); }

void JsCanvasApi::strokeStyle(const QString &c) { state_.strokeColor = QColor(c); }
void JsCanvasApi::fillStyle(const QString &c)   { state_.fillColor   = QColor(c); }
void JsCanvasApi::setLineWidth(double w)          {
    if (std::isnan(w) || std::isinf(w)) return;
    state_.lineWidth = std::max(0.01, w);
}

void JsCanvasApi::setLineDash(const QJSValue &segs)
{
    state_.dash.clear();
    if (segs.isArray()) {
        const quint32 len = std::min(segs.property(QStringLiteral("length")).toUInt(), quint32(100));
        for (quint32 i = 0; i < len; ++i)
            state_.dash.push_back(segs.property(i).toNumber());
    }
}

void JsCanvasApi::setLineCap(const QString &cap)
{
    if      (cap == QLatin1String("round"))  state_.capStyle = Qt::RoundCap;
    else if (cap == QLatin1String("square")) state_.capStyle = Qt::SquareCap;
    else                                     state_.capStyle = Qt::FlatCap;  // "butt"
}

void JsCanvasApi::setLineJoin(const QString &join)
{
    if      (join == QLatin1String("round")) state_.joinStyle = Qt::RoundJoin;
    else if (join == QLatin1String("bevel")) state_.joinStyle = Qt::BevelJoin;
    else                                     state_.joinStyle = Qt::MiterJoin;  // "miter"
}

void JsCanvasApi::setGlobalAlpha(double alpha)
{
    state_.globalAlpha = std::max(0.0, std::min(1.0, alpha));
}

void JsCanvasApi::font(const QString &desc)
{
    static const QRegularExpression kRx(
        QStringLiteral(R"((?:(bold)\s+)?(\d+)(?:px|pt)\s+(.+))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = kRx.match(desc);
    if (m.hasMatch()) {
        state_.fontBold   = m.captured(1).compare(QStringLiteral("bold"), Qt::CaseInsensitive) == 0;
        state_.fontSize   = std::max(4, m.captured(2).toInt());
        state_.fontFamily = m.captured(3).trimmed();
    }
}

void JsCanvasApi::fillText(const QString &text, double x, double y)
{
    JsDrawCmd cmd;
    cmd.type       = JsDrawCmd::Type::Text;
    cmd.color      = state_.fillColor.alpha() > 0 ? state_.fillColor : state_.strokeColor;
    cmd.text       = text;
    cmd.textPos    = mapPt(x, y);
    cmd.fontFamily = state_.fontFamily;
    cmd.fontSize   = state_.fontSize;
    cmd.fontBold   = state_.fontBold;
    drawList_.push_back(std::move(cmd));
}

void JsCanvasApi::strokeText(const QString &text, double x, double y)
{
    fillText(text, x, y);  // same render path; stroke-as-fill for simplicity
}

void JsCanvasApi::setParamDefs(const QJSValue &defs)
{
    const QJsonObject obj = jsToJson(defs);
    if (obj != lastDefs_) {
        lastDefs_ = obj;
        emit paramDefsChanged(obj);
    }
}

// ─── JsCanvasWidget ───────────────────────────────────────────────────────────
JsCanvasWidget::JsCanvasWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(200, 200);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    animTimer_.setInterval(33);   // ~30 fps
    connect(&animTimer_, &QTimer::timeout, this, &JsCanvasWidget::onAnimTick);

    debounce_.setSingleShot(true);
    debounce_.setInterval(350);
    connect(&debounce_, &QTimer::timeout, this, &JsCanvasWidget::onDebounce);
}

JsCanvasWidget::~JsCanvasWidget()
{
    cancelWatchdog();   // ensure background thread is joined before members are destroyed
}

bool JsCanvasWidget::setupEngine()
{
    engine_.reset();
    delete api_;
    api_ = nullptr;

    engine_ = std::make_unique<QJSEngine>();
    engine_->installExtensions(QJSEngine::ConsoleExtension);

    api_ = new JsCanvasApi(this);
    connect(api_, &JsCanvasApi::paramDefsChanged,
            this, &JsCanvasWidget::paramsDeclared);

    engine_->globalObject().setProperty(
        QStringLiteral("_c"),
        engine_->newQObject(api_));

    const QJSValue r = engine_->evaluate(
        QString::fromLatin1(kBootstrap), QStringLiteral("<bootstrap>"));
    if (r.isError()) {
        emit errorOccurred(tr("Bootstrap error: %1").arg(r.toString()));
        return false;
    }
    return true;
}

bool JsCanvasWidget::execUserScript()
{
    if (!engine_) return false;
    startWatchdog();
    const QJSValue r = engine_->evaluate(script_, QStringLiteral("<script>"));
    cancelWatchdog();
    if (r.isError()) {
        const QString msg = wdFired_
            ? tr("Script timed out (exceeded 3 s)")
            : tr("Line %1: %2")
                  .arg(r.property(QStringLiteral("lineNumber")).toInt())
                  .arg(r.property(QStringLiteral("message")).toString());
        engine_->setInterrupted(false);
        emit errorOccurred(msg);
        return false;
    }
    return true;
}

bool JsCanvasWidget::callDraw(double t)
{
    if (!engine_) return false;
    api_->resetFrame();

    const QJSValue drawFn = engine_->globalObject().property(QStringLiteral("draw"));
    if (!drawFn.isCallable()) {
        emit errorOccurred(tr("Script must define: function draw(t) { ... }"));
        return false;
    }

    startWatchdog();
    const QJSValue r = drawFn.call({ t });
    cancelWatchdog();

    if (r.isError()) {
        const QString msg = wdFired_
            ? tr("draw() timed out (exceeded 3 s)")
            : tr("draw() error — Line %1: %2")
                  .arg(r.property(QStringLiteral("lineNumber")).toInt())
                  .arg(r.property(QStringLiteral("message")).toString());
        engine_->setInterrupted(false);
        emit errorOccurred(msg);
        return false;
    }

    if (api_->limitsExceeded()) {
        emit errorOccurred(tr("Warning: drawing limits reached — output truncated"));
    }
    return true;
}

void JsCanvasWidget::setScript(const QString &js)
{
    if (js == script_) return;   // no-op if script unchanged
    script_ = js;
    engineOk_ = false;
    emit drawReady(false);   // immediately disable Insert button while debouncing
    debounce_.start();
}

void JsCanvasWidget::setParamValue(const QString &name, double value)
{
    if (!engine_ || !engineOk_) return;
    engine_->globalObject().property(QStringLiteral("p")).setProperty(name, value);
    if (!animating_) { api_->resetFrame(); callDraw(0.0); update(); }
}

void JsCanvasWidget::setParamValue(const QString &name, bool value)
{
    if (!engine_ || !engineOk_) return;
    engine_->globalObject().property(QStringLiteral("p")).setProperty(name, value);
    if (!animating_) { api_->resetFrame(); callDraw(0.0); update(); }
}

void JsCanvasWidget::setParamValue(const QString &name, const QString &value)
{
    if (!engine_ || !engineOk_) return;
    engine_->globalObject().property(QStringLiteral("p")).setProperty(name, value);
    if (!animating_) { api_->resetFrame(); callDraw(0.0); update(); }
}

void JsCanvasWidget::runOnce() { onDebounce(); }

void JsCanvasWidget::setCanvasSize(double w, double h)
{
    pendingW_ = std::max(1.0, w);
    pendingH_ = std::max(1.0, h);
    if (api_) {
        api_->setSize(pendingW_, pendingH_);
        if (engineOk_) {
            // Engine already compiled — canvas size is an API property, not a script change.
            // Skip full engine rebuild so user-tweaked p.* parameter values are preserved.
            if (!animating_) {
                api_->resetFrame();
                const bool ok = callDraw(0.0);
                emit drawReady(ok);  // always emit — keeps Insert button state consistent
                update();
            }
            // When animating, the size is already applied to api_; next tick redraws correctly.
            return;
        }
    }
    debounce_.start();  // engine not yet set up — fall back to full init
}

void JsCanvasWidget::startAnimation()
{
    if (animating_) return;
    animating_ = true;
    elapsed_.start();
    animTimer_.start();
    emit animStateChanged(true);
}

void JsCanvasWidget::stopAnimation()
{
    if (!animating_) return;
    animating_ = false;
    animTimer_.stop();
    emit animStateChanged(false);
}

void JsCanvasWidget::onDebounce()
{
    engineOk_ = setupEngine();
    if (engineOk_) {
        api_->setSize(pendingW_, pendingH_);   // apply canvas dimensions before script runs
        engineOk_ = execUserScript();
    }
    bool ok = false;
    if (engineOk_) ok = callDraw(0.0);
    emit drawReady(ok);
    update();
}

void JsCanvasWidget::onAnimTick()
{
    if (!engineOk_) return;
    if (callDraw(elapsed_.elapsed() / 1000.0)) update();
}

void JsCanvasWidget::startWatchdog()
{
    // Join any prior watchdog thread (should already be done, but be safe).
    if (wdThread_.joinable()) wdThread_.join();

    // Spawn a background thread that sleeps for 3 s then interrupts the engine.
    // QJSEngine::setInterrupted() is thread-safe and must be called from another
    // thread because evaluate()/call() block the caller's event loop.
    {
        std::lock_guard lk(wdMtx_);
        wdCancel_ = false;
        wdFired_  = false;
    }
    auto *eng = engine_.get();
    wdThread_ = std::thread([this, eng]() {
        std::unique_lock lk(wdMtx_);
        if (!wdCv_.wait_for(lk, std::chrono::seconds(3), [this]{ return wdCancel_; })) {
            // Timed out — interrupt the script.
            wdFired_ = true;
            if (eng) eng->setInterrupted(true);
        }
    });
}

void JsCanvasWidget::cancelWatchdog()
{
    {
        std::lock_guard lk(wdMtx_);
        wdCancel_ = true;
    }
    wdCv_.notify_one();
    if (wdThread_.joinable()) wdThread_.join();
}

const QVector<JsDrawCmd> &JsCanvasWidget::drawList() const
{
    static const QVector<JsDrawCmd> kEmpty;
    return api_ ? api_->drawList() : kEmpty;
}

double JsCanvasWidget::canvasW() const { return api_ ? api_->canvasW() : 300.0; }
double JsCanvasWidget::canvasH() const { return api_ ? api_->canvasH() : 300.0; }

QJsonObject JsCanvasWidget::currentParamValues() const
{
    if (!engine_ || !engineOk_) return {};
    return jsToJson(engine_->globalObject().property(QStringLiteral("p")));
}

void JsCanvasWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(16, 22, 38));

    if (!api_ || !engineOk_) {
        p.setPen(QColor(80, 100, 140));
        p.drawText(rect(), Qt::AlignCenter,
                   tr("Waiting for script…"));
        return;
    }

    const double cw = api_->canvasW(), ch = api_->canvasH();
    const double s  = std::max(0.01, std::min((width()  - 32.0) / cw,
                                               (height() - 32.0) / ch));
    const double ox = (width()  - cw * s) * 0.5;
    const double oy = (height() - ch * s) * 0.5;

    p.translate(ox, oy);
    p.scale(s, s);

    // Canvas background
    p.fillRect(QRectF(0, 0, cw, ch), Qt::white);
    p.setPen(QPen(QColor(55, 75, 115), 0.8 / s));
    p.drawRect(QRectF(0, 0, cw, ch));

    // Draw commands
    for (const JsDrawCmd &cmd : api_->drawList()) {
        switch (cmd.type) {
        case JsDrawCmd::Type::Stroke: {
            QPen pen(cmd.color, cmd.lineWidth);
            pen.setCapStyle(cmd.lineCap);
            pen.setJoinStyle(cmd.lineJoin);
            if (!cmd.dash.isEmpty()) {
                QVector<qreal> d;
                d.reserve(cmd.dash.size());
                for (double v : cmd.dash) d.push_back(v);
                pen.setDashPattern(d);
            }
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPath(cmd.path);
            break;
        }
        case JsDrawCmd::Type::Fill:
            p.setPen(Qt::NoPen);
            p.setBrush(cmd.color);
            p.drawPath(cmd.path);
            break;
        case JsDrawCmd::Type::Text: {
            QFont f(cmd.fontFamily, cmd.fontSize);
            f.setBold(cmd.fontBold);
            p.setFont(f);
            p.setPen(cmd.color);
            p.setBrush(Qt::NoBrush);
            p.drawText(cmd.textPos, cmd.text);
            break;
        }
        }
    }

    // ── Scale indicator overlay (widget coordinates) ─────────────────────────────
    p.resetTransform();
    {
        const double niceMm = cw >= 500.0 ? 100.0 : cw >= 200.0 ? 50.0
                                           : cw >= 50.0  ? 10.0  : 5.0;
        const double barPx  = niceMm * s;
        const double bx1    = ox + cw * s - 10.0;
        const double bx0    = bx1 - barPx;
        const double by     = oy + ch * s - 10.0;
        p.setPen(QPen(QColor(120, 160, 220, 160), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QLineF(bx0, by - 4, bx0, by + 4));
        p.drawLine(QLineF(bx1, by - 4, bx1, by + 4));
        p.drawLine(QLineF(bx0, by,     bx1, by));
        QFont sf;
        sf.setPixelSize(9);
        p.setFont(sf);
        p.setPen(QColor(120, 160, 220, 200));
        p.drawText(QRectF(bx0, by - 16.0, barPx, 12.0),
                   Qt::AlignHCenter | Qt::AlignBottom,
                   QStringLiteral("%1 mm").arg(int(niceMm)));
    }
}

// ─── JsHighlighter ────────────────────────────────────────────────────────────
JsHighlighter::JsHighlighter(QTextDocument *parent) : QSyntaxHighlighter(parent)
{
    auto add = [&](const QString &pat, const QTextCharFormat &fmt) {
        rules_.push_back({ QRegularExpression(pat), fmt });
    };

    QTextCharFormat kw;
    kw.setForeground(QColor(100, 160, 240));
    kw.setFontWeight(QFont::Bold);
    add(QStringLiteral("\\b(var|let|const|function|return|if|else|for|while|do|"
                        "break|continue|new|this|true|false|null|undefined|"
                        "typeof|instanceof|in|of)\\b"), kw);

    QTextCharFormat builtin;
    builtin.setForeground(QColor(130, 210, 170));
    add(QStringLiteral("\\b(params|clear|save|restore|translate|rotate|scale|"
                        "beginPath|closePath|moveTo|lineTo|arc|arcTo|"
                        "bezierCurveTo|quadraticCurveTo|rect|ellipse|circle|"
                        "stroke|fill|strokeRect|fillRect|strokeCircle|fillCircle|"
                        "strokeStyle|fillStyle|lineWidth|setLineDash|font|"
                        "fillText|strokeText|canvasWidth|canvasHeight|"
                        "p|Math|console)\\b"), builtin);

    QTextCharFormat num;
    num.setForeground(QColor(210, 170, 110));
    add(QStringLiteral("\\b[0-9]+\\.?[0-9]*([eE][+-]?[0-9]+)?\\b"), num);

    QTextCharFormat str;
    str.setForeground(QColor(200, 140, 100));
    add(QStringLiteral(R"("([^"\\]|\\.)*"|'([^'\\]|\\.)*')"), str);

    QTextCharFormat comment;
    comment.setForeground(QColor(80, 110, 80));
    comment.setFontItalic(true);
    add(QStringLiteral("//[^\n]*"), comment);
}

void JsHighlighter::highlightBlock(const QString &text)
{
    for (const Rule &rule : rules_) {
        auto it = rule.rx.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), rule.fmt);
        }
    }
}

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
