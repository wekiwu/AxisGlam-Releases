#pragma once
// Copyright (c) 2024-2026 AxisGlam. All rights reserved.

#ifdef LASERAPP_USE_QT_QML

#include <QWidget>
#include <QJSEngine>
#include <QJSValue>
#include <QPainterPath>
#include <QColor>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <thread>

namespace laserapp {

// ─── JsDrawCmd ────────────────────────────────────────────────────────────────
/// One paint instruction emitted by the JS canvas API.
struct JsDrawCmd {
    enum class Type { Stroke, Fill, Text };
    Type         type       { Type::Stroke };
    QPainterPath path;
    bool         pathClosed { false };
    QColor       color      { Qt::black };
    double       lineWidth  { 1.0 };
    QVector<double> dash;           ///< dash/gap pattern in canvas units; empty = solid
    Qt::PenCapStyle  lineCap    { Qt::FlatCap   };
    Qt::PenJoinStyle lineJoin   { Qt::MiterJoin };
    // Text fields (Type::Text only)
    QString      text;
    QPointF      textPos;
    QString      fontFamily { QStringLiteral("Arial") };
    int          fontSize   { 12 };
    bool         fontBold   { false };
};

// ─── JsCanvasApi ──────────────────────────────────────────────────────────────
/// HTML Canvas 2D–compatible QObject exposed to the JS engine's global scope.
/// All Q_INVOKABLE methods become callable JS global functions via bootstrap script.
class JsCanvasApi : public QObject {
    Q_OBJECT
public:
    explicit JsCanvasApi(QObject *parent = nullptr);

    // State
    Q_INVOKABLE void clear();
    Q_INVOKABLE void save();
    Q_INVOKABLE void restore();

    // Transform
    Q_INVOKABLE void translate(double x, double y);
    Q_INVOKABLE void rotate(double radians);
    Q_INVOKABLE void scale(double sx, double sy);
    Q_INVOKABLE void resetTransform();

    // Path building
    Q_INVOKABLE void beginPath();
    Q_INVOKABLE void closePath();
    Q_INVOKABLE void moveTo(double x, double y);
    Q_INVOKABLE void lineTo(double x, double y);
    Q_INVOKABLE void arc(double cx, double cy, double r,
                         double startAngle, double endAngle, bool ccw = false);
    Q_INVOKABLE void arcTo(double x1, double y1, double x2, double y2, double r);
    Q_INVOKABLE void bezierCurveTo(double cp1x, double cp1y,
                                    double cp2x, double cp2y,
                                    double x,    double y);
    Q_INVOKABLE void quadraticCurveTo(double cpx, double cpy, double x, double y);
    Q_INVOKABLE void rect(double x, double y, double w, double h);
    Q_INVOKABLE void ellipse(double cx, double cy, double rx, double ry,
                              double rotation   = 0.0,
                              double startAngle = 0.0,
                              double endAngle   = 6.283185307179586);
    Q_INVOKABLE void circle(double cx, double cy, double r);

    // Render
    Q_INVOKABLE void stroke();
    Q_INVOKABLE void fill();
    Q_INVOKABLE void strokeRect(double x, double y, double w, double h);
    Q_INVOKABLE void fillRect(double x, double y, double w, double h);
    Q_INVOKABLE void strokeCircle(double cx, double cy, double r);
    Q_INVOKABLE void fillCircle(double cx, double cy, double r);

    // Style
    Q_INVOKABLE void strokeStyle(const QString &css);
    Q_INVOKABLE void fillStyle(const QString &css);
    Q_INVOKABLE void setLineWidth(double w);
    Q_INVOKABLE void setLineDash(const QJSValue &segments);
    Q_INVOKABLE void setLineCap(const QString &cap);    // "butt" | "round" | "square"
    Q_INVOKABLE void setLineJoin(const QString &join);  // "miter" | "round" | "bevel"
    Q_INVOKABLE void setGlobalAlpha(double alpha);      // [0..1]
    Q_INVOKABLE void font(const QString &descriptor);  // "bold 14px Arial"

    // Text
    Q_INVOKABLE void fillText(const QString &text, double x, double y);
    Q_INVOKABLE void strokeText(const QString &text, double x, double y);

    // Canvas dimensions
    Q_INVOKABLE double width()  const { return canvasW_; }
    Q_INVOKABLE double height() const { return canvasH_; }
    Q_INVOKABLE void   setSize(double w, double h);

    // Called by JS params() bootstrap to notify C++ of parameter declarations
    Q_INVOKABLE void setParamDefs(const QJSValue &defs);

    // C++ accessors
    const QVector<JsDrawCmd> &drawList() const { return drawList_; }
    void resetFrame();
    double canvasW() const { return canvasW_; }
    double canvasH() const { return canvasH_; }

    // Resource limits to prevent runaway scripts from exhausting memory.
    static constexpr int kMaxDrawCmds     = 50000;
    static constexpr int kMaxStateDepth   = 100;
    static constexpr int kMaxPathElements = 500000;
    static constexpr int kMaxArcSteps     = 3600;   // 10 samples per degree
    bool limitsExceeded() const { return limitsExceeded_; }

signals:
    void paramDefsChanged(const QJsonObject &defs);

private:
    struct DrawState {
        QTransform  xform;
        QColor      strokeColor { Qt::black };
        QColor      fillColor   { Qt::transparent };
        double      lineWidth   { 1.0 };
        QVector<double> dash;
        QString          fontFamily  { QStringLiteral("Arial") };
        int              fontSize    { 12 };
        bool             fontBold    { false };
        Qt::PenCapStyle  capStyle    { Qt::FlatCap   };
        Qt::PenJoinStyle joinStyle   { Qt::MiterJoin };
        double           globalAlpha { 1.0 };
    };

    DrawState           state_;
    QVector<DrawState>  stateStack_;
    QPainterPath        currentPath_;
    bool                pathClosed_  { false };
    QVector<JsDrawCmd>  drawList_;
    double              canvasW_     { 300.0 };
    double              canvasH_     { 300.0 };
    QJsonObject         lastDefs_;
    bool                limitsExceeded_ { false };

    QPointF mapPt(double x, double y) const;
    void    emitStroke();
    void    emitFill();
};

// ─── JsCanvasWidget ───────────────────────────────────────────────────────────
/// Preview widget: hosts a QJSEngine, renders draw commands via QPainter.
/// Script execution is debounced 350 ms on text changes; param changes redraw immediately.
class JsCanvasWidget : public QWidget {
    Q_OBJECT
public:
    explicit JsCanvasWidget(QWidget *parent = nullptr);
    ~JsCanvasWidget() override;

    void setScript(const QString &js);
    void setParamValue(const QString &name, double value);
    void setParamValue(const QString &name, bool value);
    void setParamValue(const QString &name, const QString &value);
    void setCanvasSize(double w, double h);

    void startAnimation();
    void stopAnimation();
    bool isAnimating() const { return animating_; }
    void runOnce();

    const QVector<JsDrawCmd> &drawList() const;
    double canvasW() const;
    double canvasH() const;
    // Returns p.* values from the live JS engine; empty if engine not ready.
    QJsonObject currentParamValues() const;

signals:
    void paramsDeclared(const QJsonObject &defs);
    void errorOccurred(const QString &msg);
    void drawReady(bool ok);
    void animStateChanged(bool running);

protected:
    void paintEvent(QPaintEvent *) override;

private slots:
    void onAnimTick();
    void onDebounce();

private:
    bool setupEngine();
    bool execUserScript();
    bool callDraw(double t);

    // Watchdog: interrupts a QJSEngine script from a background thread.
    // QJSEngine::setInterrupted is thread-safe; it must be called from another
    // thread because evaluate()/call() block the event loop on the calling thread.
    void startWatchdog();
    void cancelWatchdog();
    std::mutex           wdMtx_;
    std::condition_variable wdCv_;
    std::thread          wdThread_;
    bool                 wdCancel_  = false;
    bool                 wdFired_   = false;

    std::unique_ptr<QJSEngine> engine_;
    JsCanvasApi *api_       = nullptr;
    QString      script_;
    QTimer       animTimer_;
    QTimer       debounce_;
    QElapsedTimer elapsed_;
    bool         engineOk_  = false;
    bool         animating_ = false;
    double       pendingW_  = 200.0;
    double       pendingH_  = 200.0;
};

// ─── JsHighlighter ────────────────────────────────────────────────────────────
/// Minimal JS syntax highlighter for the script editor.
class JsHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit JsHighlighter(QTextDocument *parent = nullptr);
protected:
    void highlightBlock(const QString &text) override;
private:
    struct Rule { QRegularExpression rx; QTextCharFormat fmt; };
    QVector<Rule> rules_;
};

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
