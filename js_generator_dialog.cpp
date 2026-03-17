// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
#include "pch.h"
#include "js_generator_dialog.h"

#ifdef LASERAPP_USE_QT_QML

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QSplitter>
#include <QScrollArea>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QSlider>
#include <QSettings>
#include <QShortcut>
#include <QSvgGenerator>

namespace laserapp {

// ─── SVG export helper ────────────────────────────────────────────────────────
static void replayDrawCommands(QPainter &p, const QVector<JsDrawCmd> &cmds)
{
    for (const JsDrawCmd &cmd : cmds) {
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
}

// ─── Built-in templates ───────────────────────────────────────────────────────

static const char kTmplPolygon[] = R"JS(
params({
    sides:  { label: 'Sides',     type: 'int',    value: 6,    min: 3,   max: 64 },
    radius: { label: 'Radius',    type: 'number', value: 80,   min: 5,   max: 148, step: 0.5 },
    rotate: { label: 'Rotation°', type: 'number', value: 0,    min: 0,   max: 360, step: 1 },
    thick:  { label: 'Thickness', type: 'number', value: 1.5,  min: 0.1, max: 10,  step: 0.1 },
    color:  { label: 'Color',     type: 'choice', value: '#e05530',
              choices: ['#e05530','#2288dd','#22aa66','#aa44cc','#ddaa22'] }
});

function draw(t) {
    clear();
    strokeStyle(p.color);
    lineWidth(p.thick);

    var cx  = canvasWidth()  / 2;
    var cy  = canvasHeight() / 2;
    var a0  = p.rotate * Math.PI / 180;

    beginPath();
    for (var i = 0; i <= p.sides; i++) {
        var a = a0 + (i / p.sides) * 2 * Math.PI;
        var x = cx + p.radius * Math.cos(a);
        var y = cy + p.radius * Math.sin(a);
        if (i === 0) moveTo(x, y); else lineTo(x, y);
    }
    closePath();
    stroke();
}
)JS";

static const char kTmplGear[] = R"JS(
params({
    teeth:  { label: 'Teeth',        type: 'int',    value: 16,  min: 4,  max: 120 },
    outer:  { label: 'Outer R',      type: 'number', value: 80,  min: 10, max: 148, step: 0.5 },
    inner:  { label: 'Inner R',      type: 'number', value: 60,  min: 5,  max: 145, step: 0.5 },
    hole:   { label: 'Bore R',       type: 'number', value: 10,  min: 0,  max: 50,  step: 0.5 },
    thick:  { label: 'Thickness',    type: 'number', value: 1.0, min: 0.1,max: 8,   step: 0.1 }
});

function draw(t) {
    clear();
    strokeStyle('#44aadd');
    lineWidth(p.thick);

    var cx = canvasWidth()  / 2;
    var cy = canvasHeight() / 2;
    var n  = p.teeth;

    beginPath();
    for (var i = 0; i < n * 2; i++) {
        var a = (i / (n * 2)) * 2 * Math.PI;
        var r = (i % 2 === 0) ? p.outer : p.inner;
        var x = cx + r * Math.cos(a);
        var y = cy + r * Math.sin(a);
        if (i === 0) moveTo(x, y); else lineTo(x, y);
    }
    closePath();
    stroke();

    if (p.hole > 0) {
        beginPath(); circle(cx, cy, p.hole); stroke();
    }
}
)JS";

static const char kTmplSpiral[] = R"JS(
params({
    turns:  { label: 'Turns',    type: 'number', value: 5,    min: 0.5, max: 30,  step: 0.5 },
    r0:     { label: 'Inner R',  type: 'number', value: 8,    min: 1,   max: 100, step: 1 },
    r1:     { label: 'Outer R',  type: 'number', value: 110,  min: 10,  max: 148, step: 1 },
    thick:  { label: 'Thickness',type: 'number', value: 1.0,  min: 0.1, max: 8,   step: 0.1 },
    speed:  { label: 'Anim speed',type:'number', value: 0.3,  min: 0,   max: 3,   step: 0.05 }
});

function draw(t) {
    clear();
    strokeStyle('#55cc88');
    lineWidth(p.thick);

    var cx     = canvasWidth()  / 2;
    var cy     = canvasHeight() / 2;
    var steps  = 600;
    var offset = t * p.speed;

    beginPath();
    for (var i = 0; i <= steps; i++) {
        var f = i / steps;
        var a = offset + f * p.turns * 2 * Math.PI;
        var r = p.r0 + (p.r1 - p.r0) * f;
        var x = cx + r * Math.cos(a);
        var y = cy + r * Math.sin(a);
        if (i === 0) moveTo(x, y); else lineTo(x, y);
    }
    stroke();
}
)JS";

static const char kTmplWave[] = R"JS(
params({
    lines:  { label: 'Lines',      type: 'int',    value: 6,   min: 1, max: 40 },
    freq:   { label: 'Frequency',  type: 'number', value: 3,   min: 0.2, max: 20, step: 0.1 },
    amp:    { label: 'Amplitude',  type: 'number', value: 18,  min: 1, max: 100, step: 1 },
    thick:  { label: 'Thickness',  type: 'number', value: 0.8, min: 0.1, max: 5, step: 0.1 },
    speed:  { label: 'Anim speed', type: 'number', value: 0.8, min: 0, max: 5, step: 0.1 }
});

function draw(t) {
    clear();
    var w = canvasWidth();
    var h = canvasHeight();

    for (var ln = 0; ln < p.lines; ln++) {
        var y0    = h * (ln + 1) / (p.lines + 1);
        var phase = t * p.speed + ln * 0.5;
        var hue   = Math.round(240 * ln / Math.max(1, p.lines - 1));
        strokeStyle('hsl(' + hue + ',70%,55%)');
        lineWidth(p.thick);
        beginPath();
        for (var i = 0; i <= 300; i++) {
            var x = (i / 300) * w;
            var y = y0 + p.amp * Math.sin(p.freq * (x / w) * 2 * Math.PI + phase);
            if (i === 0) moveTo(x, y); else lineTo(x, y);
        }
        stroke();
    }
}
)JS";

// ─── Style helpers ────────────────────────────────────────────────────────────
static const char kPanelBg[]    = "background:rgba(14,20,36,0.95);";
static const char kCompartHdr[] =
    "QPushButton { text-align:left; color:#8aaccc; background:rgba(20,30,52,0.9);"
    "  border:none; border-bottom:1px solid rgba(40,60,100,0.5);"
    "  padding:5px 8px; font-size:10px; font-weight:700; letter-spacing:0.5px; }"
    "QPushButton:hover { color:#b0d0f0; }";
static const char kBtnStyle[] =
    "QPushButton { color:#9ab8d8; background:rgba(18,26,42,0.85);"
    "  border:1px solid rgba(52,72,108,0.6); border-radius:5px;"
    "  padding:4px 10px; font-size:10px; }"
    "QPushButton:hover { color:#c8e0f8; border-color:#6080c0; }"
    "QPushButton:checked { color:#60d0a0; border-color:#40b080; }"
    "QPushButton:disabled { color:#445566; border-color:#303850; }";

// ─── JsGeneratorDialog ────────────────────────────────────────────────────────
JsGeneratorDialog::JsGeneratorDialog(QWidget *parent)
    : QDialog(parent, Qt::Window | Qt::WindowTitleHint |
              Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint |
              Qt::WindowCloseButtonHint)
{
    setWindowTitle(tr("Script Generator"));
    setMinimumSize(880, 580);
    resize(1100, 680);
    setStyleSheet(QStringLiteral("QDialog { background:rgb(14,20,36); color:#c0d8f0; }"));

    canvas_ = new JsCanvasWidget(this);
    canvas_->setMinimumSize(400, 400);

    connect(canvas_, &JsCanvasWidget::paramsDeclared,
            this,    &JsGeneratorDialog::onParamsDeclared);
    connect(canvas_, &JsCanvasWidget::errorOccurred,
            this,    &JsGeneratorDialog::onError);
    connect(canvas_, &JsCanvasWidget::drawReady,
            this,    &JsGeneratorDialog::onDrawReady);
    connect(canvas_, &JsCanvasWidget::animStateChanged,
            this, [this](bool running) {
                animBtn_->setChecked(running);
                animBtn_->setText(running ? tr("■ Stop") : tr("▶ Animate"));                if (running) {
                    statusLabel_->setText(tr("\u25cf Animating"));
                    statusLabel_->setStyleSheet(QStringLiteral(
                        "QLabel { color:#88d8a0; background:rgba(10,15,28,0.9);"
                        "  padding:3px 10px; font-size:9px; }"));
                }            });

    auto *main = new QVBoxLayout(this);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);

    main->addWidget(buildToolbar());

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setHandleWidth(4);
    splitter->addWidget(buildLeftPanel());
    splitter->addWidget(canvas_);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({ 260, 800 });
    main->addWidget(splitter, 1);

    // Status bar
    statusLabel_ = new QLabel(this);
    statusLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color:#7090b0; background:rgba(10,15,28,0.9);"
        "  padding:3px 10px; font-size:9px; }"));
    statusLabel_->setFixedHeight(22);
    main->addWidget(statusLabel_);

    // Initialise canvas dimensions to match toolbar spinbox defaults (200 × 200 mm)
    canvas_->setCanvasSize(200.0, 200.0);

    // Ctrl+Return immediately runs the current script, bypassing the 350 ms debounce.
    auto *runSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    connect(runSc, &QShortcut::activated, canvas_, &JsCanvasWidget::runOnce);

    // Load first template
    onTemplateChanged(0);

    // Restore canvas dimensions from previous session (overrides defaults if user changed them).
    // blockSignals prevents triggering setCanvasSize before the engine is ready.
    {
        QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("JsGenerator"));
        const double w = s.value(QStringLiteral("canvasW"), 200.0).toDouble();
        const double h = s.value(QStringLiteral("canvasH"), 200.0).toDouble();
        if (w != 200.0 || h != 200.0) {
            wSpin_->blockSignals(true);  hSpin_->blockSignals(true);
            wSpin_->setValue(w);        hSpin_->setValue(h);
            wSpin_->blockSignals(false); hSpin_->blockSignals(false);
            canvas_->setCanvasSize(w, h);
        }
    }
}

QWidget *JsGeneratorDialog::buildToolbar()
{
    auto *bar = new QWidget(this);
    bar->setFixedHeight(40);
    bar->setStyleSheet(QStringLiteral(
        "QWidget { background:rgba(18,26,44,0.98); border-bottom:1px solid rgba(40,60,100,0.5); }"));

    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(8, 0, 8, 0);
    layout->setSpacing(6);

    // Template selector
    auto *tmplLbl = new QLabel(tr("Template:"), bar);
    tmplLbl->setStyleSheet(QStringLiteral("color:#6888a8; font-size:10px; background:transparent;"));

    auto *tmplBox = new QComboBox(bar);
    tmplBox->setStyleSheet(QStringLiteral(
        "QComboBox { color:#9ab8d8; background:rgba(22,32,54,0.9);"
        "  border:1px solid rgba(52,72,108,0.6); border-radius:4px; padding:2px 6px; font-size:10px; }"
        "QComboBox::drop-down { border:none; }"
        "QComboBox QAbstractItemView { background:rgb(22,32,54); color:#9ab8d8; }"));
    tmplBox->addItems({ tr("Regular Polygon"), tr("Gear Profile"),
                        tr("Animated Spiral"), tr("Wave Pattern") });
    connect(tmplBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this,    &JsGeneratorDialog::onTemplateChanged);
    tmplBox_ = tmplBox;

    layout->addWidget(tmplLbl);
    layout->addWidget(tmplBox);
    layout->addSpacing(12);

    // Canvas size controls (W × H in mm)
    const QString spinStyle = QStringLiteral(
        "QDoubleSpinBox { color:#9ab8d8; background:rgba(22,32,54,0.9);"
        "  border:1px solid rgba(52,72,108,0.6); border-radius:4px;"
        "  padding:2px 4px; font-size:10px; }"
        "QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width:14px; }");

    auto *sizeLbl = new QLabel(tr("Canvas:"), bar);
    sizeLbl->setStyleSheet(QStringLiteral("color:#6888a8; font-size:10px; background:transparent;"));

    wSpin_ = new QDoubleSpinBox(bar);
    wSpin_->setRange(1.0, 5000.0);
    wSpin_->setValue(200.0);
    wSpin_->setDecimals(0);
    wSpin_->setSuffix(QStringLiteral(" W"));
    wSpin_->setFixedWidth(76);
    wSpin_->setToolTip(tr("Canvas width in mm"));
    wSpin_->setStyleSheet(spinStyle);

    auto *xLbl = new QLabel(QStringLiteral("×"), bar);
    xLbl->setStyleSheet(QStringLiteral("color:#557090; font-size:10px; background:transparent;"));

    hSpin_ = new QDoubleSpinBox(bar);
    hSpin_->setRange(1.0, 5000.0);
    hSpin_->setValue(200.0);
    hSpin_->setDecimals(0);
    hSpin_->setSuffix(QStringLiteral(" H"));
    hSpin_->setFixedWidth(76);
    hSpin_->setToolTip(tr("Canvas height in mm"));
    hSpin_->setStyleSheet(spinStyle);

    auto *mmLbl = new QLabel(tr("mm"), bar);
    mmLbl->setStyleSheet(QStringLiteral("color:#4a6680; font-size:9px; background:transparent;"));

    connect(wSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { canvas_->setCanvasSize(v, hSpin_->value()); });
    connect(hSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { canvas_->setCanvasSize(wSpin_->value(), v); });

    layout->addWidget(sizeLbl);
    layout->addWidget(wSpin_);
    layout->addWidget(xLbl);
    layout->addWidget(hSpin_);
    layout->addWidget(mmLbl);
    layout->addSpacing(12);
    // Run button — executes the current script immediately without waiting for the debounce timer.
    auto *runBtn = new QPushButton(tr("\u25b6  Run"), bar);
    runBtn->setToolTip(tr("Execute script now (Ctrl+Return)"));
    runBtn->setFixedHeight(28);
    runBtn->setStyleSheet(QLatin1String(kBtnStyle));
    connect(runBtn, &QPushButton::clicked, canvas_, &JsCanvasWidget::runOnce);
    layout->addWidget(runBtn);
    layout->addSpacing(8);
    // Animate toggle
    animBtn_ = new QPushButton(tr("▶ Animate"), bar);
    animBtn_->setCheckable(true);
    animBtn_->setStyleSheet(QLatin1String(kBtnStyle));
    animBtn_->setFixedHeight(28);
    connect(animBtn_, &QPushButton::clicked, this, &JsGeneratorDialog::onAnimateToggled);
    layout->addWidget(animBtn_);
    layout->addSpacing(8);

    // Copy canvas as PNG to clipboard
    auto *copyBtn = new QPushButton(tr("📋 Copy"), bar);
    copyBtn->setFixedHeight(28);
    copyBtn->setToolTip(tr("Copy canvas as PNG to clipboard"));
    copyBtn->setStyleSheet(QLatin1String(kBtnStyle));
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setImage(canvas_->grab().toImage());
    });
    layout->addWidget(copyBtn);

    // Export canvas as SVG file
    auto *svgBtn = new QPushButton(tr("↓ SVG…"), bar);
    svgBtn->setFixedHeight(28);
    svgBtn->setToolTip(tr("Export canvas as SVG file"));
    svgBtn->setStyleSheet(QLatin1String(kBtnStyle));
    connect(svgBtn, &QPushButton::clicked, this, &JsGeneratorDialog::onExportSvg);
    layout->addWidget(svgBtn);

    // Canvas API reference
    auto *helpBtn = new QPushButton(tr("?"), bar);
    helpBtn->setFixedSize(28, 28);
    helpBtn->setToolTip(tr("Canvas 2D API reference"));
    helpBtn->setStyleSheet(QLatin1String(kBtnStyle));
    connect(helpBtn, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, tr("Canvas 2D API Reference"),
            tr("Available functions:\n\n"
               "Setup:     params({ key: { label, type, value, min, max } })\n"
               "               type: 'float' | 'int' | 'bool' | 'choice'\n"
               "               access values via p.key inside draw(t)\n\n"
               "State:     save()  restore()  clear()  resetTransform()\n"
               "Transform: translate(x,y)  rotate(radians)  scale(sx,sy)\n"
               "Paths:     beginPath()  closePath()  moveTo(x,y)  lineTo(x,y)\n"
               "           arc(cx,cy,r,start,end[,ccw])  arcTo(x1,y1,x2,y2,r)\n"
               "           bezierCurveTo(c1x,c1y,c2x,c2y,x,y)\n"
               "           quadraticCurveTo(cpx,cpy,x,y)\n"
               "Shapes:    rect(x,y,w,h)  circle(cx,cy,r)\n"
               "           ellipse(cx,cy,rx,ry,rotation,startA,endA)\n"
               "           strokeRect/fillRect(x,y,w,h)\n"
               "           strokeCircle/fillCircle(cx,cy,r)\n"
               "Render:    stroke()  fill()\n"
               "Style:     strokeStyle(color)  fillStyle(color)\n"
               "           lineWidth(w)  setLineDash([...])\n"
               "           lineCap('butt'|'round'|'square')\n"
               "           lineJoin('miter'|'round'|'bevel')\n"
               "           globalAlpha(0..1)\n"
               "Text:      font('size family')  fillText(t,x,y)  strokeText(t,x,y)\n"
               "Size:      canvasWidth()  canvasHeight()\n\n"
               "Animation: draw(t) receives elapsed seconds when Animate is on."));
    });
    layout->addWidget(helpBtn);
    layout->addSpacing(4);

    layout->addStretch();

    // Insert button
    insertBtn_ = new QPushButton(tr("⬇ Insert into Document"), bar);
    insertBtn_->setEnabled(false);
    insertBtn_->setFixedHeight(28);
    insertBtn_->setStyleSheet(QStringLiteral(
        "QPushButton { color:#60d8a0; background:rgba(20,50,36,0.85);"
        "  border:1px solid rgba(40,120,80,0.7); border-radius:5px;"
        "  padding:4px 14px; font-size:10px; font-weight:700; }"
        "QPushButton:hover { color:#90f0c0; border-color:#60c890; }"
        "QPushButton:disabled { color:#304840; border-color:#253830; }"));
    connect(insertBtn_, &QPushButton::clicked, this, &JsGeneratorDialog::onInsert);
    layout->addWidget(insertBtn_);

    return bar;
}

QWidget *JsGeneratorDialog::buildLeftPanel()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFixedWidth(268);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background:rgba(14,20,36,0.95); border:none; }"
        "QScrollBar:vertical { width:6px; background:rgba(20,30,50,0.5); }"
        "QScrollBar::handle:vertical { background:rgba(60,90,140,0.6); border-radius:3px; }"));

    auto *container = new QWidget;
    container->setStyleSheet(QLatin1String(kPanelBg));
    auto *vl = new QVBoxLayout(container);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    vl->addWidget(buildCompartment(tr("SCRIPT"),     buildScriptSection(),  true));
    vl->addWidget(buildCompartment(tr("PARAMETERS"), buildParamsSection(),  true));
    vl->addWidget(buildCompartment(tr("CONSOLE"),    buildConsoleSection(), false));
    vl->addStretch();

    scroll->setWidget(container);
    return scroll;
}

QWidget *JsGeneratorDialog::buildCompartment(const QString &title,
                                               QWidget *content, bool open)
{
    auto *box   = new QWidget;
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *btn = new QPushButton(
        (open ? QStringLiteral("▼  ") : QStringLiteral("▶  ")) + title, box);
    btn->setCheckable(true);
    btn->setChecked(open);
    btn->setFlat(true);
    btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn->setFixedHeight(28);
    btn->setStyleSheet(QLatin1String(kCompartHdr));

    content->setVisible(open);
    connect(btn, &QPushButton::toggled, [btn, content, title](bool on) {
        content->setVisible(on);
        btn->setText((on ? QStringLiteral("▼  ") : QStringLiteral("▶  ")) + title);
    });

    layout->addWidget(btn);
    layout->addWidget(content);
    return box;
}

QWidget *JsGeneratorDialog::buildScriptSection()
{
    auto *w  = new QWidget;
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(4, 4, 4, 4);
    vl->setSpacing(0);

    editor_ = new QPlainTextEdit(w);
    editor_->setMinimumHeight(220);
    QFont mono(QStringLiteral("Consolas"), 9);
    mono.setFixedPitch(true);
    editor_->setFont(mono);
    editor_->setTabStopDistance(QFontMetrics(mono).horizontalAdvance(QLatin1Char(' ')) * 4);
    editor_->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background:rgba(10,15,28,0.95); color:#c8e0f8;"
        "  border:1px solid rgba(40,60,100,0.4); border-radius:4px; }"));
    new JsHighlighter(editor_->document());
    connect(editor_, &QPlainTextEdit::textChanged, this, &JsGeneratorDialog::onScriptChanged);

    vl->addWidget(editor_);
    return w;
}

QWidget *JsGeneratorDialog::buildParamsSection()
{
    paramsContent_ = new QWidget;
    auto *vl = new QVBoxLayout(paramsContent_);
    vl->setContentsMargins(8, 6, 8, 8);
    vl->setSpacing(4);

    // Reset-to-defaults button (right-aligned in the section header area)
    auto *resetRow = new QHBoxLayout;
    resetRow->setContentsMargins(0, 0, 0, 2);
    auto *resetBtn = new QPushButton(tr("↺ Reset to defaults"), paramsContent_);
    resetBtn->setFixedHeight(20);
    resetBtn->setStyleSheet(QStringLiteral(
        "QPushButton { color:#607890; background:rgba(18,26,44,0.7);"
        "  border:1px solid rgba(40,60,100,0.4); border-radius:3px;"
        "  padding:1px 8px; font-size:8px; }"
        "QPushButton:hover { color:#8ab0d0; border-color:rgba(60,90,140,0.6); }"));
    connect(resetBtn, &QPushButton::clicked, paramsContent_, [this]() {
        rebuildParamControls(paramDefs_);  // rebuild with script defaults, skipping QSettings
    });
    resetRow->addStretch();
    resetRow->addWidget(resetBtn);
    vl->addLayout(resetRow);

    paramsLayout_ = new QFormLayout;
    paramsLayout_->setContentsMargins(0, 0, 0, 0);
    paramsLayout_->setSpacing(5);
    paramsLayout_->setRowWrapPolicy(QFormLayout::WrapLongRows);
    vl->addLayout(paramsLayout_);

    auto *hint = new QLabel(tr("Call params({…}) in your script"), paramsContent_);
    hint->setObjectName(QStringLiteral("paramsHint"));
    hint->setStyleSheet(QStringLiteral("color:#4a6880; font-size:9px; font-style:italic;"));
    hint->setWordWrap(true);
    paramsLayout_->addRow(hint);

    return paramsContent_;
}

QWidget *JsGeneratorDialog::buildConsoleSection()
{
    auto *w  = new QWidget;
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(4, 4, 4, 4);

    consoleOut_ = new QPlainTextEdit(w);
    consoleOut_->setReadOnly(true);
    consoleOut_->setMaximumBlockCount(200);
    consoleOut_->setMinimumHeight(80);
    consoleOut_->setMaximumHeight(160);
    QFont mono(QStringLiteral("Consolas"), 8);
    consoleOut_->setFont(mono);
    consoleOut_->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background:rgba(8,12,24,0.95); color:#7090b0;"
        "  border:1px solid rgba(40,60,100,0.3); border-radius:4px; }"));
    vl->addWidget(consoleOut_);
    return w;
}

void JsGeneratorDialog::rebuildParamControls(const QJsonObject &defs)
{
    paramWidgets_.clear();
    // Remove all existing rows
    while (paramsLayout_->rowCount() > 0)
        paramsLayout_->removeRow(0);

    if (defs.isEmpty()) {
        auto *hint = new QLabel(tr("Call params({…}) in your script"), paramsContent_);
        hint->setStyleSheet(QStringLiteral("color:#4a6880; font-size:9px; font-style:italic;"));
        paramsLayout_->addRow(hint);
        return;
    }

    const QString labelStyle = QStringLiteral("color:#8aaccc; font-size:9px;");
    const QString spinStyle  = QStringLiteral(
        "QDoubleSpinBox, QSpinBox { background:rgba(18,26,44,0.9); color:#c0d8f0;"
        "  border:1px solid rgba(52,72,108,0.5); border-radius:3px; padding:1px 4px; font-size:9px; }"
        "QDoubleSpinBox::up-button, QSpinBox::up-button,"
        "QDoubleSpinBox::down-button, QSpinBox::down-button { width:14px; }");
    const QString sliderStyle = QStringLiteral(
        "QSlider::groove:horizontal { height:4px; background:rgba(40,60,100,0.5); border-radius:2px; }"
        "QSlider::handle:horizontal { width:10px; height:10px; margin:-3px 0;"
        "  background:#5080c0; border-radius:5px; }"
        "QSlider::sub-page:horizontal { background:#4070b0; border-radius:2px; }");
    const QString checkStyle = QStringLiteral(
        "QCheckBox { color:#9ab8d8; font-size:9px; }"
        "QCheckBox::indicator { width:14px; height:14px; }");
    const QString comboStyle = QStringLiteral(
        "QComboBox { background:rgba(18,26,44,0.9); color:#c0d8f0;"
        "  border:1px solid rgba(52,72,108,0.5); border-radius:3px; font-size:9px; }"
        "QComboBox QAbstractItemView { background:rgb(22,32,54); color:#c0d8f0; }");

    for (auto it = defs.begin(); it != defs.end(); ++it) {
        const QString key  = it.key();
        const QJsonObject entry = it.value().toObject();
        const QString type  = entry.value(QStringLiteral("type")).toString();
        const QString label = entry.value(QStringLiteral("label")).toString(key);

        auto *lbl = new QLabel(label, paramsContent_);
        lbl->setStyleSheet(labelStyle);

        if (type == QLatin1String("bool")) {
            auto *cb = new QCheckBox(paramsContent_);
            cb->setChecked(entry.value(QStringLiteral("value")).toBool());
            cb->setStyleSheet(checkStyle);
            connect(cb, &QCheckBox::toggled, this, [this, key](bool v) {
                canvas_->setParamValue(key, v);
            });
            paramWidgets_[key] = cb;
            paramsLayout_->addRow(lbl, cb);

        } else if (type == QLatin1String("choice")) {
            auto *cb = new QComboBox(paramsContent_);
            cb->setStyleSheet(comboStyle);
            const QJsonArray choices = entry.value(QStringLiteral("choices")).toArray();
            for (const auto &c : choices) cb->addItem(c.toString());
            const QString cur = entry.value(QStringLiteral("value")).toString();
            cb->setCurrentIndex(std::max(0, cb->findText(cur)));
            connect(cb, &QComboBox::currentTextChanged, this, [this, key](const QString &v) {
                canvas_->setParamValue(key, v);
            });
            paramWidgets_[key] = cb;
            paramsLayout_->addRow(lbl, cb);

        } else if (type == QLatin1String("int")) {
            const int valI  = int(entry.value(QStringLiteral("value")).toDouble(0));
            const int minI  = int(entry.value(QStringLiteral("min")).toDouble(0));
            const int maxI  = int(entry.value(QStringLiteral("max")).toDouble(100));

            auto *row = new QWidget(paramsContent_);
            auto *rl  = new QHBoxLayout(row);
            rl->setContentsMargins(0, 0, 0, 0);
            rl->setSpacing(4);

            auto *spin   = new QSpinBox(row);
            spin->setRange(minI, maxI);
            spin->setValue(valI);
            spin->setFixedWidth(60);
            spin->setStyleSheet(spinStyle);

            auto *slider = new QSlider(Qt::Horizontal, row);
            slider->setRange(minI, maxI);
            slider->setValue(valI);
            slider->setStyleSheet(sliderStyle);

            connect(spin,   QOverload<int>::of(&QSpinBox::valueChanged),
                    slider, &QSlider::setValue);
            connect(slider, &QSlider::valueChanged,
                    spin,   &QSpinBox::setValue);
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged),
                    this, [this, key](int v) { canvas_->setParamValue(key, double(v)); });

            paramWidgets_[key] = spin;
            rl->addWidget(spin);
            rl->addWidget(slider, 1);
            paramsLayout_->addRow(lbl, row);

        } else {
            // number (default)
            const double valD  = entry.value(QStringLiteral("value")).toDouble(0.0);
            const double minD  = entry.value(QStringLiteral("min")).toDouble(0.0);
            const double maxD  = entry.value(QStringLiteral("max")).toDouble(1000.0);
            const double stepD = entry.value(QStringLiteral("step")).toDouble(1.0);
            const int    decimals = (stepD < 0.1) ? 3 : (stepD < 1.0) ? 2 : 1;

            auto *row = new QWidget(paramsContent_);
            auto *rl  = new QHBoxLayout(row);
            rl->setContentsMargins(0, 0, 0, 0);
            rl->setSpacing(4);

            auto *spin = new QDoubleSpinBox(row);
            spin->setRange(minD, maxD);
            spin->setSingleStep(stepD);
            spin->setDecimals(decimals);
            spin->setValue(valD);
            spin->setFixedWidth(72);
            spin->setStyleSheet(spinStyle);

            const int sliderMax  = int((maxD - minD) / stepD);
            const int sliderInit = int((valD - minD) / stepD);
            auto *slider = new QSlider(Qt::Horizontal, row);
            slider->setRange(0, sliderMax);
            slider->setValue(sliderInit);
            slider->setStyleSheet(sliderStyle);

            // Link spin → slider (avoid feedback loop using a flag)
            auto *updating = new bool(false);
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                    this, [this, key, slider, minD, stepD, updating](double v) {
                if (*updating) return;
                *updating = true;
                slider->setValue(int((v - minD) / stepD));
                *updating = false;
                canvas_->setParamValue(key, v);
            });
            connect(slider, &QSlider::valueChanged,
                    this, [spin, minD, stepD, updating](int sv) {
                if (*updating) return;
                *updating = true;
                spin->setValue(minD + sv * stepD);
                *updating = false;
            });

            rl->addWidget(spin);
            rl->addWidget(slider, 1);
            paramsLayout_->addRow(lbl, row);
            paramWidgets_[key] = spin;
        }
    }
    restoreParamsFromSettings();
}

// ─── Shape extraction ─────────────────────────────────────────────────────────
QVector<SvgShape> JsGeneratorDialog::extractShapes() const
{
    QVector<SvgShape> shapes;
    if (!canvas_) return shapes;

    for (const JsDrawCmd &cmd : canvas_->drawList()) {
        if (cmd.type == JsDrawCmd::Type::Text) continue;
        if (cmd.path.isEmpty()) continue;

        SvgShape shape;
        shape.type = SvgShapeType::Path;
        shape.path = cmd.path;

        if (cmd.type == JsDrawCmd::Type::Stroke) {
            shape.style.stroke      = cmd.color;
            shape.style.strokeWidth = cmd.lineWidth;
            shape.style.fillNone    = true;
            shape.style.fill        = Qt::transparent;
            if (!cmd.dash.isEmpty())
                shape.style.strokeStyle = Qt::DashLine;
        } else {
            shape.style.fill        = cmd.color;
            shape.style.fillNone    = false;
            shape.style.stroke      = Qt::transparent;
            shape.style.strokeWidth = 0.0;
        }
        shapes.push_back(shape);
    }
    return shapes;
}

// ─── Slots ────────────────────────────────────────────────────────────────────
void JsGeneratorDialog::onScriptChanged()
{
    canvas_->setScript(editor_->toPlainText());
    // setScript() fires drawReady(false) synchronously, which sets the error fallback text.
    // Override with "Pending" — the debounce hasn't fired yet; no real error has occurred.
    statusLabel_->setText(tr("\u23f3  Pending\u2026"));
    statusLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color:#6888a8; background:rgba(10,15,28,0.9); padding:3px 10px; font-size:9px; }"));
}

void JsGeneratorDialog::onExportSvg()
{
    const auto &cmds = canvas_->drawList();
    if (cmds.isEmpty()) return;
    const double cw = canvas_->canvasW(), ch = canvas_->canvasH();
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Canvas as SVG"), QString(), tr("SVG Image (*.svg)"));
    if (path.isEmpty()) return;
    QSvgGenerator gen;
    gen.setFileName(path);
    gen.setSize(QSize(qRound(cw), qRound(ch)));
    gen.setViewBox(QRectF(0, 0, cw, ch));
    gen.setTitle(tr("JS Generator Canvas Export"));
    QPainter p(&gen);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, cw, ch), Qt::white);
    replayDrawCommands(p, cmds);
    p.end();
    statusLabel_->setText(tr("Exported: %1").arg(QFileInfo(path).fileName()));
    statusLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color:#60b080; background:rgba(10,15,28,0.9); padding:3px 10px; font-size:9px; }"));
}

void JsGeneratorDialog::onAnimateToggled()
{
    if (canvas_->isAnimating()) canvas_->stopAnimation();
    else                         canvas_->startAnimation();
}

void JsGeneratorDialog::onTemplateChanged(int index)
{
    currentTemplateIdx_ = index;
    const char *src = nullptr;
    switch (index) {
    case 0: src = kTmplPolygon; break;
    case 1: src = kTmplGear;    break;
    case 2: src = kTmplSpiral;  break;
    case 3: src = kTmplWave;    break;
    default: return;
    }
    editor_->setPlainText(QString::fromLatin1(src).trimmed());
}

void JsGeneratorDialog::onInsert()
{
    const QVector<SvgShape> shapes = extractShapes();
    if (!shapes.isEmpty())
        emit shapesGenerated(shapes);
}

void JsGeneratorDialog::onParamsDeclared(const QJsonObject &defs)
{
    paramDefs_ = defs;
    rebuildParamControls(defs);
}

void JsGeneratorDialog::restoreParamsFromSettings()
{
    QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("JsGenerator"));
    for (auto it = paramWidgets_.begin(); it != paramWidgets_.end(); ++it) {
        const QString k = QStringLiteral("tmpl%1/%2").arg(currentTemplateIdx_).arg(it.key());
        if (!s.contains(k)) continue;
        const QVariant val = s.value(k);
        if (auto *sp = qobject_cast<QDoubleSpinBox*>(it.value()))
            sp->setValue(val.toDouble());
        else if (auto *sp = qobject_cast<QSpinBox*>(it.value()))
            sp->setValue(val.toInt());
        else if (auto *cb = qobject_cast<QCheckBox*>(it.value()))
            cb->setChecked(val.toBool());
        else if (auto *cb = qobject_cast<QComboBox*>(it.value())) {
            const int idx = cb->findText(val.toString());
            if (idx >= 0) cb->setCurrentIndex(idx);
        }
    }
}

void JsGeneratorDialog::onError(const QString &msg)
{
    if (!msg.isEmpty()) {
        consoleOut_->appendPlainText(msg);
        statusLabel_->setText(QStringLiteral("⚠  ") + msg);
        statusLabel_->setStyleSheet(QStringLiteral(
            "QLabel { color:#e05030; background:rgba(10,15,28,0.9); padding:3px 10px; font-size:9px; }"));
    }
}

void JsGeneratorDialog::onDrawReady(bool ok)
{
    insertBtn_->setEnabled(ok);
    if (ok) {
        // Autosave canvas dimensions and param values so they survive dialog close/reopen.
        {
            QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("JsGenerator"));
            s.setValue(QStringLiteral("canvasW"), wSpin_->value());
            s.setValue(QStringLiteral("canvasH"), hSpin_->value());
            const QJsonObject vals = canvas_->currentParamValues();
            for (auto it = vals.begin(); it != vals.end(); ++it)
                s.setValue(QStringLiteral("tmpl%1/%2").arg(currentTemplateIdx_).arg(it.key()),
                           it.value().toVariant());
        }
        statusLabel_->setText(tr("Ready — %1 shape(s)")
                                  .arg(canvas_->drawList().size()));
        statusLabel_->setStyleSheet(QStringLiteral(
            "QLabel { color:#60b080; background:rgba(10,15,28,0.9); padding:3px 10px; font-size:9px; }"));
        consoleOut_->clear();
    } else if (!statusLabel_->text().startsWith(QStringLiteral("\u26a0"))) {
        // onError may have already written a specific message; only set the generic
        // fallback when it hasn't (avoids clobbering a more informative error string).
        statusLabel_->setText(tr("\u26a0  Script error \u2014 see console"));
        statusLabel_->setStyleSheet(QStringLiteral(
            "QLabel { color:#e05030; background:rgba(10,15,28,0.9); padding:3px 10px; font-size:9px; }"));
    }
}

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
