// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "blueprint_editor_overlay.h"
#include "blueprint_constraint_solver.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsSceneMouseEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPen>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QUndoCommand>
#include <QUndoStack>
#include <QVBoxLayout>

using namespace blueprint;

// ═══════════════════════════════════════════════════════════════
//  Undo command — stores full blueprint snapshots
// ═══════════════════════════════════════════════════════════════

namespace {
class BlueprintSnapshotCommand : public QUndoCommand {
    std::function<void(const blueprint::Blueprint &)> apply_;
    blueprint::Blueprint before_, after_;
public:
    BlueprintSnapshotCommand(
        std::function<void(const blueprint::Blueprint &)> apply,
        blueprint::Blueprint before,
        blueprint::Blueprint after,
        const QString &text)
        : QUndoCommand(text)
        , apply_(std::move(apply))
        , before_(std::move(before))
        , after_(std::move(after))
    {}
    void undo() override { apply_(before_); }
    void redo() override { apply_(after_); }
};
} // namespace

// ═══════════════════════════════════════════════════════════════
//  Scene subclass for mouse events
// ═══════════════════════════════════════════════════════════════

class BlueprintScene : public QGraphicsScene {
public:
    using QGraphicsScene::QGraphicsScene;
    std::function<void(QPointF)> onPress, onMove, onRelease;

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override {
        if (onPress) onPress(e->scenePos());
        QGraphicsScene::mousePressEvent(e);
    }
    void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override {
        if (onMove) onMove(e->scenePos());
        QGraphicsScene::mouseMoveEvent(e);
    }
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override {
        if (onRelease) onRelease(e->scenePos());
        QGraphicsScene::mouseReleaseEvent(e);
    }
};

// ═══════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════

BlueprintEditorOverlay::BlueprintEditorOverlay(
    GeneratorOverlayHost *host,
    QWidget *canvasContainer,
    QWidget *parent)
    : GeneratorOverlay(host, canvasContainer, parent)
{
    blueprint_.id = Blueprint::newId();
    blueprint_.name = QStringLiteral("New Blueprint");
    blueprint_.category = QStringLiteral("Custom");

    undoStack_ = new QUndoStack(this);
    undoStack_->setUndoLimit(50);

    paramUndoTimer_ = new QTimer(this);
    paramUndoTimer_->setSingleShot(true);
    connect(paramUndoTimer_, &QTimer::timeout,
            this, &BlueprintEditorOverlay::onParamUndoTimeout);
}

BlueprintEditorOverlay::~BlueprintEditorOverlay() = default;

void BlueprintEditorOverlay::loadBlueprint(const Blueprint &bp)
{
    blueprint_ = bp;
    if (nameEdit_) nameEdit_->setText(bp.name);
    if (categoryEdit_) categoryEdit_->setText(bp.category);
    if (descEdit_) descEdit_->setPlainText(bp.description);
    syncParameterTable();
    syncConstraintList();
    resolveExpressions();
    refreshSketchCanvas();
    if (sketchView_ && sketchScene_) {
        QRectF br = sketchScene_->itemsBoundingRect();
        if (!br.isEmpty()) {
            br.adjust(-20, -20, 20, 20);
            sketchView_->fitInView(br, Qt::KeepAspectRatio);
        }
    }
    schedulePreviewUpdate();
}

// ═══════════════════════════════════════════════════════════════
//  GeneratorOverlay interface
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::activate()
{
    GeneratorOverlay::activate();
    if (!canvasContainer_) return;
    // Remove fixed-size constraints set by setCompartmentStyle so we can fill the canvas
    setMinimumSize(0, 0);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    // Fill the full canvas with a small border margin
    const int margin = 8;
    resize(canvasContainer_->width() - margin * 2,
           canvasContainer_->height() - margin * 2);
    move(margin, margin);
    // Fit view after layout settles
    if (sketchView_) {
        QTimer::singleShot(50, this, [this]() {
            if (!sketchScene_ || !sketchView_) return;
            QRectF br = sketchScene_->itemsBoundingRect();
            if (br.isEmpty()) br = QRectF(-200, -200, 400, 400);
            br.adjust(-30, -30, 30, 30);
            sketchView_->fitInView(br, Qt::KeepAspectRatio);
        });
    }
}

QString BlueprintEditorOverlay::generatorTitle() const
{
    return QStringLiteral("BLUEPRINT EDITOR");
}

QString BlueprintEditorOverlay::settingsKeyBase() const
{
    return QStringLiteral("Blueprints/Editor/");
}

void BlueprintEditorOverlay::buildForm(QFormLayout *form)
{
    buildEditorUi(form);
}

void BlueprintEditorOverlay::loadSettings(QSettings &)
{
    // Blueprint state is self-contained, not persisted via QSettings
}

void BlueprintEditorOverlay::saveSettings(QSettings &)
{
    // Nothing to persist
}

QVector<QPainterPath> BlueprintEditorOverlay::generatePreviewPaths()
{
    resolveExpressions();
    ConstraintSolver::solve(blueprint_);
    return blueprint_.generatePaths();
}

void BlueprintEditorOverlay::commitToCanvas()
{
    auto paths = blueprint_.generatePaths();
    if (paths.isEmpty()) return;

    auto doc = host()->currentDocument();
    auto layers = host()->ensureGenLayers(doc, blueprint_.defaultLayers,
                                           blueprint_.name);

    QVector<int> newIndices;
    for (const auto &path : paths) {
        laserapp::SvgShape shape;
        shape.type = laserapp::SvgShapeType::Path;
        shape.path = centerInWorkArea(path);
        shape.layerIndex = layers.isEmpty() ? 0 : layers[0];
        shape.style.stroke = QColor(QStringLiteral("#38bdf8"));
        shape.style.strokeWidth = 0.5;
        shape.style.fillNone = true;
        shape.style.fill = Qt::transparent;
        newIndices.append(doc.shapes.size());
        doc.shapes.append(shape);
    }

    host()->pushGeneratorCommand(
        QStringLiteral("Blueprint: ") + blueprint_.name,
        host()->currentDocument(), doc, newIndices);
}

// ═══════════════════════════════════════════════════════════════
//  UI building
// ═══════════════════════════════════════════════════════════════

static const QColor kAccentBlue(56, 189, 248);
static const QColor kAccentPurple(167, 139, 250);
static const QColor kConstructionColor(255, 165, 0, 120);
static const QColor kConstraintColor(34, 197, 94, 180);
static const QColor kSelectedColor(248, 113, 113);
static const QColor kGridColor(30, 40, 60);

void BlueprintEditorOverlay::buildEditorUi(QFormLayout *form)
{
    auto *root = new QVBoxLayout;
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    // ── Toolbar row ──
    root->addWidget(buildToolbar());

    // ── Main split: canvas | params ──
    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);

    splitter->addWidget(buildSketchCanvas());

    // Right side: tabbed params + constraints + metadata
    auto *rightTabs = new QTabWidget;
    rightTabs->setDocumentMode(true);
    rightTabs->setMinimumWidth(280);
    rightTabs->addTab(buildParameterPanel(), QStringLiteral("Parameters"));
    rightTabs->addTab(buildConstraintPanel(), QStringLiteral("Constraints"));
    rightTabs->addTab(buildMetadataPanel(), QStringLiteral("Info"));
    splitter->addWidget(rightTabs);

    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    root->addWidget(splitter, 1);

    // ── Status + coordinate bar ──
    auto *statusRow = new QHBoxLayout;
    statusRow->setContentsMargins(0, 0, 0, 0);
    statusRow->setSpacing(4);
    statusLabel_ = new QLabel(QStringLiteral("Select a tool to start drawing"));
    statusLabel_->setStyleSheet(QStringLiteral(
        "color: #94a3b8; font-size: 11px; padding: 2px 6px;"
        "background: #0a0f1a; border: 1px solid #1e293b; border-radius: 3px;"));
    statusRow->addWidget(statusLabel_, 1);
    coordLabel_ = new QLabel(QStringLiteral("x: 0.0   y: 0.0"));
    coordLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    coordLabel_->setStyleSheet(QStringLiteral(
        "color: #475569; font-size: 11px; font-family: monospace; padding: 2px 10px;"
        "background: #0a0f1a; border: 1px solid #1e293b; border-radius: 3px;"));
    statusRow->addWidget(coordLabel_);
    root->addLayout(statusRow);

    // ── Bottom buttons ──
    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(6);

    auto *newBtn = new QPushButton(QStringLiteral("New"));
    newBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #64748b; border: 1px solid #33415540;"
        "padding: 6px 12px; border-radius: 4px; font-weight: 600;"));
    connect(newBtn, &QPushButton::clicked, this, [this]() {
        captureUndoBefore(QStringLiteral("New Blueprint"));
        blueprint_ = Blueprint{};
        blueprint_.id = Blueprint::newId();
        blueprint_.name = QStringLiteral("New Blueprint");
        blueprint_.category = QStringLiteral("Custom");
        if (nameEdit_) nameEdit_->setText(blueprint_.name);
        if (categoryEdit_) categoryEdit_->setText(blueprint_.category);
        if (descEdit_) descEdit_->clear();
        selectedEntityId_.clear();
        isDrawing_ = false;
        pendingStartPoint_.clear();
        syncParameterTable();
        syncConstraintList();
        refreshSketchCanvas();
        schedulePreviewUpdate();
        commitUndo();
        if (statusLabel_) statusLabel_->setText(QStringLiteral("New blueprint started"));
    });

    auto *loadBtn = new QPushButton(QStringLiteral("Load..."));
    loadBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #38bdf8; border: 1px solid #38bdf840;"
        "padding: 6px 12px; border-radius: 4px; font-weight: 600;"));
    connect(loadBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onLoadBlueprint);

    auto *saveBtn = new QPushButton(QStringLiteral("Save..."));
    saveBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #a78bfa; border: 1px solid #a78bfa40;"
        "padding: 6px 12px; border-radius: 4px; font-weight: 600;"));
    connect(saveBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onSaveBlueprint);

    auto *publishBtn = new QPushButton(QStringLiteral("\u2b06 Publish..."));
    publishBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #f59e0b; border: 1px solid #f59e0b40;"
        "padding: 6px 12px; border-radius: 4px; font-weight: 600;"));
    connect(publishBtn, &QPushButton::clicked,
            this, &BlueprintEditorOverlay::onPublishToMarketplace);

    auto *commitBtn = new QPushButton(QStringLiteral("\u2713 Add to Canvas"));
    commitBtn->setStyleSheet(QStringLiteral(
        "background: #14532d; color: #4ade80; border: 1px solid #4ade8060;"
        "padding: 6px 20px; border-radius: 4px; font-weight: 700; font-size: 12px;"));
    connect(commitBtn, &QPushButton::clicked, this, [this]() { commitAndClose(); });

    btnRow->addWidget(newBtn);
    btnRow->addSpacing(8);
    btnRow->addWidget(loadBtn);
    btnRow->addWidget(saveBtn);
    btnRow->addWidget(publishBtn);
    btnRow->addStretch();
    btnRow->addWidget(commitBtn);
    root->addLayout(btnRow);

    auto *container = new QWidget;
    container->setLayout(root);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    form->addRow(container);
}

QWidget *BlueprintEditorOverlay::buildToolbar()
{
    auto *bar = new QWidget;
    auto *lay = new QHBoxLayout(bar);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(2);

    struct ToolDef {
        QString label;
        BlueprintTool tool;
        QString tip;
    };
    const QVector<ToolDef> tools = {
        {QStringLiteral("\u25C7"), BlueprintTool::Select, QStringLiteral("Select (V)")},
        {QStringLiteral("\u2571"), BlueprintTool::DrawLine, QStringLiteral("Line (L)")},
        {QStringLiteral("\u25AD"), BlueprintTool::DrawRect, QStringLiteral("Rectangle (R)")},
        {QStringLiteral("\u25EF"), BlueprintTool::DrawCircle, QStringLiteral("Circle (C)")},
        {QStringLiteral("\u25DC"), BlueprintTool::DrawArc, QStringLiteral("Arc (A)")},
        {QStringLiteral("\u223F"), BlueprintTool::DrawSpline, QStringLiteral("Spline (S)")},
        {QStringLiteral("\u2504"), BlueprintTool::ConstructionLine, QStringLiteral("Construction Line (X)")},

        {QStringLiteral("\u2194"), BlueprintTool::AddDimension, QStringLiteral("Dimension (D)")},
        {QStringLiteral("\u22A5"), BlueprintTool::AddConstraint, QStringLiteral("Constraint (K)")},
    };

    for (int i = 0; i < tools.size(); ++i) {
        auto *btn = new QToolButton;
        btn->setText(tools[i].label);
        btn->setToolTip(tools[i].tip);
        btn->setCheckable(true);
        btn->setChecked(i == 0);
        btn->setFixedSize(32, 28);
        btn->setStyleSheet(QStringLiteral(
            "QToolButton { background: #0f172a; color: #94a3b8; border: 1px solid #1e293b;"
            "  border-radius: 4px; font-size: 14px; }"
            "QToolButton:hover { background: #1e293b; color: #e2e8f0; }"
            "QToolButton:checked { background: #1e3a5f; color: #38bdf8;"
            "  border-color: #38bdf860; }"));
        toolBtns_.append(btn);
        connect(btn, &QToolButton::clicked, this, [this, i]() {
            onToolChanged(i);
        });
        lay->addWidget(btn);
    }

    lay->addStretch();

    // Undo button
    auto *undoBtn = new QToolButton;
    undoBtn->setText(QStringLiteral("\u21B6"));
    undoBtn->setToolTip(QStringLiteral("Undo (Ctrl+Z)"));
    undoBtn->setFixedSize(28, 28);
    undoBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #0f172a; color: #475569; border: 1px solid #1e293b;"
        "  border-radius: 4px; font-size: 14px; }"
        "QToolButton:hover { color: #94a3b8; border-color: #334155; }"
        "QToolButton:disabled { color: #1e293b; }"));
    connect(undoBtn, &QToolButton::clicked, this, [this]() { undoStack_->undo(); });
    connect(undoStack_, &QUndoStack::canUndoChanged, undoBtn, &QToolButton::setEnabled);
    undoBtn->setEnabled(false);
    lay->addWidget(undoBtn);

    // Redo button
    auto *redoBtn = new QToolButton;
    redoBtn->setText(QStringLiteral("\u21B7"));
    redoBtn->setToolTip(QStringLiteral("Redo (Ctrl+Y)"));
    redoBtn->setFixedSize(28, 28);
    redoBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #0f172a; color: #475569; border: 1px solid #1e293b;"
        "  border-radius: 4px; font-size: 14px; }"
        "QToolButton:hover { color: #94a3b8; border-color: #334155; }"
        "QToolButton:disabled { color: #1e293b; }"));
    connect(redoBtn, &QToolButton::clicked, this, [this]() { undoStack_->redo(); });
    connect(undoStack_, &QUndoStack::canRedoChanged, redoBtn, &QToolButton::setEnabled);
    redoBtn->setEnabled(false);
    lay->addWidget(redoBtn);

    lay->addSpacing(6);

    // Fit view button
    auto *fitBtn = new QToolButton;
    fitBtn->setText(QStringLiteral("\u229E")); // ⊞
    fitBtn->setToolTip(QStringLiteral("Fit view to content (F)"));
    fitBtn->setFixedSize(32, 28);
    fitBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #0f172a; color: #475569; border: 1px solid #1e293b;"
        "  border-radius: 4px; font-size: 13px; }"
        "QToolButton:hover { color: #38bdf8; border-color: #38bdf830; }"));
    connect(fitBtn, &QToolButton::clicked, this, [this]() {
        if (!sketchView_) return;
        QRectF br = sketchScene_ ? sketchScene_->itemsBoundingRect() : QRectF();
        if (br.isEmpty()) br = QRectF(-200, -200, 400, 400);
        br.adjust(-30, -30, 30, 30);
        sketchView_->fitInView(br, Qt::KeepAspectRatio);
    });
    lay->addWidget(fitBtn);

    // Grid toggle
    auto *gridBtn = new QToolButton;
    gridBtn->setText(QStringLiteral("#"));
    gridBtn->setToolTip(QStringLiteral("Toggle Grid"));
    gridBtn->setCheckable(true);
    gridBtn->setChecked(true);
    gridBtn->setFixedSize(28, 28);
    gridBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #0f172a; color: #475569; border: 1px solid #1e293b;"
        "  border-radius: 4px; font-size: 12px; font-weight: bold; }"
        "QToolButton:checked { color: #38bdf8; border-color: #38bdf830; }"));
    connect(gridBtn, &QToolButton::toggled, this, [this](bool on) {
        gridVisible_ = on;
        refreshSketchCanvas();
    });
    lay->addWidget(gridBtn);

    lay->addSpacing(6);

    // Close button
    auto *closeBtn = new QToolButton;
    closeBtn->setText(QStringLiteral("\u00D7"));
    closeBtn->setToolTip(QStringLiteral("Close Blueprint Editor (Esc)"));
    closeBtn->setFixedSize(28, 28);
    closeBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: #0f172a; color: #475569; border: 1px solid #1e293b;"
        "  border-radius: 4px; font-size: 16px; font-weight: bold; }"
        "QToolButton:hover { background: #450a0a; color: #f87171; border-color: #f8717140; }"));
    connect(closeBtn, &QToolButton::clicked, this, [this]() { deactivate(); });
    lay->addWidget(closeBtn);

    return bar;
}

QWidget *BlueprintEditorOverlay::buildSketchCanvas()
{
    auto scene = new BlueprintScene(-500, -500, 1000, 1000);
    scene->setBackgroundBrush(QColor(8, 12, 24));
    scene->onPress = [this](QPointF p) { canvasMousePress(p); };
    scene->onMove = [this](QPointF p) { canvasMouseMove(p); };
    scene->onRelease = [this](QPointF p) { canvasMouseRelease(p); };
    sketchScene_ = scene;

    sketchView_ = new QGraphicsView(scene);
    sketchView_->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    sketchView_->setDragMode(QGraphicsView::NoDrag);
    sketchView_->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    sketchView_->setFocusPolicy(Qt::StrongFocus);
    sketchView_->setStyleSheet(QStringLiteral(
        "QGraphicsView { border: 1px solid #1e293b; border-radius: 4px; }"));
    sketchView_->installEventFilter(this);
    sketchView_->viewport()->installEventFilter(this);

    // Draw origin crosshair + grid
    refreshSketchCanvas();

    return sketchView_;
}

QWidget *BlueprintEditorOverlay::buildParameterPanel()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    // Add/remove buttons
    auto *btnRow = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("+ Add"));
    addBtn->setStyleSheet(QStringLiteral(
        "background: #0f172a; color: #22d3ee; border: 1px solid #22d3ee30;"
        "padding: 3px 10px; border-radius: 3px; font-size: 11px; font-weight: 600;"));
    connect(addBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onAddParameter);

    auto *rmBtn = new QPushButton(QStringLiteral("- Remove"));
    rmBtn->setStyleSheet(QStringLiteral(
        "background: #0f172a; color: #f87171; border: 1px solid #f8717130;"
        "padding: 3px 10px; border-radius: 3px; font-size: 11px; font-weight: 600;"));
    connect(rmBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onRemoveParameter);

    btnRow->addWidget(addBtn);
    btnRow->addWidget(rmBtn);
    btnRow->addStretch();
    lay->addLayout(btnRow);

    // Parameter table
    paramTable_ = new QTableWidget(0, 5);
    paramTable_->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Value"),
         QStringLiteral("Min"), QStringLiteral("Max"),
         QStringLiteral("Expression")});
    paramTable_->horizontalHeader()->setStretchLastSection(true);
    paramTable_->horizontalHeader()->setDefaultSectionSize(55);
    paramTable_->setColumnWidth(0, 90);
    paramTable_->setColumnWidth(1, 65);
    paramTable_->verticalHeader()->setDefaultSectionSize(24);
    paramTable_->setStyleSheet(QStringLiteral(
        "QTableWidget { background: #0a0f1a; color: #e2e8f0;"
        "  border: 1px solid #1e293b; font-size: 11px; gridline-color: #1e293b; }"
        "QHeaderView::section { background: #0f172a; color: #94a3b8;"
        "  border: 1px solid #1e293b; font-size: 10px; font-weight: 600;"
        "  padding: 2px; }"));
    connect(paramTable_, &QTableWidget::cellChanged,
            this, &BlueprintEditorOverlay::onParameterChanged);
    lay->addWidget(paramTable_, 1);

    // Help text
    auto *help = new QLabel(QStringLiteral(
        "Use expressions like <b>width * 2</b> or <b>sqrt(a^2 + b^2)</b><br>"
        "Functions: sin, cos, sqrt, abs, min, max, floor, ceil<br>"
        "Constants: pi, tau, e"));
    help->setWordWrap(true);
    help->setStyleSheet(QStringLiteral(
        "color: #64748b; font-size: 10px; padding: 4px;"));
    lay->addWidget(help);

    return w;
}

QWidget *BlueprintEditorOverlay::buildConstraintPanel()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    // Constraint buttons
    auto *grid = new QGridLayout;
    grid->setSpacing(2);

    struct CBtn {
        QString label;
        ConstraintType type;
    };
    const QVector<CBtn> cbtns = {
        {QStringLiteral("Horizontal"), ConstraintType::Horizontal},
        {QStringLiteral("Vertical"), ConstraintType::Vertical},
        {QStringLiteral("Coincident"), ConstraintType::Coincident},
        {QStringLiteral("Parallel"), ConstraintType::Parallel},
        {QStringLiteral("Perpendicular"), ConstraintType::Perpendicular},
        {QStringLiteral("Equal"), ConstraintType::Equal},
        {QStringLiteral("Tangent"), ConstraintType::Tangent},
        {QStringLiteral("Symmetric"), ConstraintType::Symmetric},
        {QStringLiteral("Fixed"), ConstraintType::Fixed},
        {QStringLiteral("Distance"), ConstraintType::Distance},
        {QStringLiteral("Angle"), ConstraintType::Angle},
        {QStringLiteral("Radius"), ConstraintType::Radius},
    };

    for (int i = 0; i < cbtns.size(); ++i) {
        auto *btn = new QPushButton(cbtns[i].label);
        btn->setFixedHeight(24);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background: #0f172a; color: #94a3b8;"
            "  border: 1px solid #1e293b; border-radius: 3px;"
            "  font-size: 10px; font-weight: 600; padding: 0 6px; }"
            "QPushButton:hover { color: #22c55e; border-color: #22c55e40; }"));
        auto ctype = cbtns[i].type;
        connect(btn, &QPushButton::clicked, this, [this, ctype]() {
            if (selectedEntityId_.isEmpty()) {
                statusLabel_->setText(QStringLiteral("Select an entity first, then add constraint"));
                return;
            }
            captureUndoBefore(QStringLiteral("Add Constraint"));
            Constraint c;
            c.id = Blueprint::newId();
            c.type = ctype;
            c.entityA = selectedEntityId_;
            blueprint_.constraints.append(c);
            syncConstraintList();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
        });
        grid->addWidget(btn, i / 3, i % 3);
    }
    lay->addLayout(grid);

    // Constraint list
    constraintList_ = new QListWidget;
    constraintList_->setStyleSheet(QStringLiteral(
        "QListWidget { background: #0a0f1a; color: #e2e8f0;"
        "  border: 1px solid #1e293b; font-size: 11px; }"
        "QListWidget::item { padding: 3px; }"
        "QListWidget::item:selected { background: #1e3a5f; }"));
    lay->addWidget(constraintList_, 1);

    // Delete constraint button
    auto *delBtn = new QPushButton(QStringLiteral("Delete Selected"));
    delBtn->setStyleSheet(QStringLiteral(
        "background: #0f172a; color: #f87171; border: 1px solid #f8717130;"
        "padding: 4px 10px; border-radius: 3px; font-size: 11px;"));
    connect(delBtn, &QPushButton::clicked, this, [this]() {
        int row = constraintList_->currentRow();
        if (row >= 0 && row < blueprint_.constraints.size()) {
            captureUndoBefore(QStringLiteral("Delete Constraint"));
            blueprint_.constraints.removeAt(row);
            syncConstraintList();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
        }
    });
    lay->addWidget(delBtn);

    return w;
}

QWidget *BlueprintEditorOverlay::buildMetadataPanel()
{
    auto *w = new QWidget;
    auto *lay = new QFormLayout(w);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(6);
    lay->setLabelAlignment(Qt::AlignRight);

    const auto editStyle = QStringLiteral(
        "background: #0f172a; color: #e2e8f0; border: 1px solid #1e293b;"
        "border-radius: 3px; padding: 4px 6px; font-size: 11px;");

    nameEdit_ = new QLineEdit(blueprint_.name);
    nameEdit_->setStyleSheet(editStyle);
    connect(nameEdit_, &QLineEdit::textChanged, this, [this](const QString &t) {
        blueprint_.name = t;
    });
    lay->addRow(QStringLiteral("Name:"), nameEdit_);

    categoryEdit_ = new QLineEdit(blueprint_.category);
    categoryEdit_->setStyleSheet(editStyle);
    connect(categoryEdit_, &QLineEdit::textChanged, this, [this](const QString &t) {
        blueprint_.category = t;
    });
    lay->addRow(QStringLiteral("Category:"), categoryEdit_);

    descEdit_ = new QPlainTextEdit;
    descEdit_->setStyleSheet(editStyle);
    descEdit_->setPlaceholderText(QStringLiteral("Description..."));
    descEdit_->setFixedHeight(62);
    connect(descEdit_, &QPlainTextEdit::textChanged, this, [this]() {
        blueprint_.description = descEdit_->toPlainText();
    });
    lay->addRow(QStringLiteral("Description:"), descEdit_);

    auto *tagsEdit = new QLineEdit;
    tagsEdit->setStyleSheet(editStyle);
    tagsEdit->setPlaceholderText(QStringLiteral("laser, box, parametric"));
    connect(tagsEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        blueprint_.tags = t.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (auto &tag : blueprint_.tags) tag = tag.trimmed();
    });
    lay->addRow(QStringLiteral("Tags:"), tagsEdit);

    auto *layersSpin = new QSpinBox;
    layersSpin->setRange(1, 20);
    layersSpin->setValue(blueprint_.defaultLayers);
    layersSpin->setStyleSheet(editStyle);
    connect(layersSpin, &QSpinBox::valueChanged, this, [this](int v) {
        blueprint_.defaultLayers = v;
    });
    lay->addRow(QStringLiteral("Output layers:"), layersSpin);

    lay->addItem(new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding));

    return w;
}

// ═══════════════════════════════════════════════════════════════
//  Tool switching
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::onToolChanged(int toolIndex)
{
    // If a multi-step draw was in progress, discard its pending undo capture
    if (undoCaptured_) discardUndoBefore();

    currentTool_ = static_cast<BlueprintTool>(toolIndex);
    isDrawing_ = false;
    pendingStartPoint_.clear();
    // Discard any in-progress spline control points when switching tools
    for (const auto &pid : splinePoints_) {
        blueprint_.entities.erase(
            std::remove_if(blueprint_.entities.begin(), blueprint_.entities.end(),
                [&](const SketchEntity &ent) { return entityId(ent) == pid; }),
            blueprint_.entities.end());
    }
    splinePoints_.clear();
    // Sync toolbar button checked states
    for (int i = 0; i < toolBtns_.size(); ++i)
        toolBtns_[i]->setChecked(i == toolIndex);

    const QStringList toolNames = {
        QStringLiteral("Select — click entities to select"),
        QStringLiteral("Line — click start point, click end point"),
        QStringLiteral("Rectangle — click origin, drag to set size"),
        QStringLiteral("Circle — click center, drag to set radius"),
        QStringLiteral("Arc — click center, set radius and angles"),
        QStringLiteral("Spline — click points, double-click to finish"),
        QStringLiteral("Construction Line — dashed reference line"),
        QStringLiteral("Dimension — click entity to add measurement"),
        QStringLiteral("Constraint — click entity then choose constraint"),
    };
    if (toolIndex >= 0 && toolIndex < toolNames.size())
        statusLabel_->setText(toolNames[toolIndex]);
}

// ═══════════════════════════════════════════════════════════════
//  Canvas mouse interaction
// ═══════════════════════════════════════════════════════════════

static QPointF snapToGrid(QPointF p, double grid = 5.0)
{
    return QPointF(std::round(p.x() / grid) * grid,
                   std::round(p.y() / grid) * grid);
}

void BlueprintEditorOverlay::canvasMousePress(QPointF scenePos)
{
    auto sp = snapToGrid(scenePos);

    switch (currentTool_) {
    case BlueprintTool::Select: {
        selectedEntityId_.clear();
        double bestDist = 12.0;
        for (const auto &e : blueprint_.entities) {
            const QString eid = entityId(e);
            double d = std::numeric_limits<double>::max();
            std::visit([&](const auto &v) {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, SketchPoint>) {
                    d = QLineF(sp, QPointF(v.x, v.y)).length();
                } else if constexpr (std::is_same_v<T, SketchLine>) {
                    const auto *p1 = blueprint_.findPoint(v.startPointId);
                    const auto *p2 = blueprint_.findPoint(v.endPointId);
                    if (p1 && p2) {
                        const double dx = p2->x - p1->x, dy = p2->y - p1->y;
                        const double lenSq = dx*dx + dy*dy;
                        if (lenSq > 0) {
                            const double t = std::clamp(((sp.x()-p1->x)*dx + (sp.y()-p1->y)*dy) / lenSq, 0.0, 1.0);
                            d = QLineF(sp, QPointF(p1->x + t*dx, p1->y + t*dy)).length();
                        }
                    }
                } else if constexpr (std::is_same_v<T, SketchCircle>) {
                    const auto *c = blueprint_.findPoint(v.centerPointId);
                    if (c) d = std::abs(QLineF(sp, QPointF(c->x, c->y)).length() - v.radius);
                } else if constexpr (std::is_same_v<T, SketchArc>) {
                    const auto *c = blueprint_.findPoint(v.centerPointId);
                    if (c) d = std::abs(QLineF(sp, QPointF(c->x, c->y)).length() - v.radius);
                } else if constexpr (std::is_same_v<T, SketchRect>) {
                    const auto *o = blueprint_.findPoint(v.originPointId);
                    if (o) {
                        const QRectF r(o->x, o->y, v.width, v.height);
                        const bool inX = sp.x() >= r.left() && sp.x() <= r.right();
                        const bool inY = sp.y() >= r.top()  && sp.y() <= r.bottom();
                        if (inX && inY) {
                            d = std::min({std::abs(sp.x()-r.left()), std::abs(sp.x()-r.right()),
                                          std::abs(sp.y()-r.top()),  std::abs(sp.y()-r.bottom())});
                        } else if (inX) {
                            d = std::min(std::abs(sp.y()-r.top()), std::abs(sp.y()-r.bottom()));
                        } else if (inY) {
                            d = std::min(std::abs(sp.x()-r.left()), std::abs(sp.x()-r.right()));
                        } else {
                            d = std::min({QLineF(sp,r.topLeft()).length(), QLineF(sp,r.topRight()).length(),
                                          QLineF(sp,r.bottomLeft()).length(), QLineF(sp,r.bottomRight()).length()});
                        }
                    }
                }
            }, e);
            if (d < bestDist) { bestDist = d; selectedEntityId_ = eid; }
        }
        onEntitySelected(selectedEntityId_);
        refreshSketchCanvas();
        break;
    }
    case BlueprintTool::DrawLine:
    case BlueprintTool::ConstructionLine: {
        if (!isDrawing_) {
            captureUndoBefore(currentTool_ == BlueprintTool::ConstructionLine
                ? QStringLiteral("Draw Construction Line")
                : QStringLiteral("Draw Line"));
            pendingStartPoint_ = addPoint(sp.x(), sp.y());
            isDrawing_ = true;
            statusLabel_->setText(QStringLiteral("Click end point for line"));
        } else {
            auto endPt = addPoint(sp.x(), sp.y());
            bool constr = (currentTool_ == BlueprintTool::ConstructionLine);
            addLine(pendingStartPoint_, endPt, constr);
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
            statusLabel_->setText(QStringLiteral("Line created. Click to start another."));
        }
        break;
    }
    case BlueprintTool::DrawRect: {
        captureUndoBefore(QStringLiteral("Draw Rectangle"));
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set rectangle size"));
        break;
    }
    case BlueprintTool::DrawCircle: {
        captureUndoBefore(QStringLiteral("Draw Circle"));
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set radius"));
        break;
    }
    case BlueprintTool::DrawArc: {
        captureUndoBefore(QStringLiteral("Draw Arc"));
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set arc radius and sweep"));
        break;
    }
    case BlueprintTool::DrawSpline: {
        // Double-click (second click very close to last) finishes the spline
        const bool closeEnough = !splinePoints_.isEmpty() &&
            [&]() {
                const auto *last = blueprint_.findPoint(splinePoints_.last());
                return last && QLineF(sp, QPointF(last->x, last->y)).length() < 8.0;
            }();
        if (closeEnough && splinePoints_.size() >= 2) {
            // Finish: add the spline entity from accumulated control points
            addSpline(splinePoints_);
            splinePoints_.clear();
            isDrawing_ = false;
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
            statusLabel_->setText(QStringLiteral("Spline created — click to start another"));
        } else {
            if (splinePoints_.isEmpty())
                captureUndoBefore(QStringLiteral("Draw Spline"));
            // Add a new control point
            const QString ptId = addPoint(sp.x(), sp.y(), true);
            splinePoints_.append(ptId);
            isDrawing_ = true;
            const int n = splinePoints_.size();
            statusLabel_->setText(
                QStringLiteral("Spline: %1 point(s) — click again or double-click near last point to finish").arg(n));
        }
        break;
    }
    case BlueprintTool::AddDimension: {
        // Find entity under cursor
        selectedEntityId_.clear();
        double bestDist = 16.0;
        for (const auto &e : blueprint_.entities) {
            const QString eid = entityId(e);
            double d = std::numeric_limits<double>::max();
            std::visit([&](const auto &v) {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, SketchPoint>) {
                    d = QLineF(sp, QPointF(v.x, v.y)).length();
                } else if constexpr (std::is_same_v<T, SketchLine>) {
                    const auto *p1 = blueprint_.findPoint(v.startPointId);
                    const auto *p2 = blueprint_.findPoint(v.endPointId);
                    if (p1 && p2) {
                        const double dx = p2->x - p1->x, dy = p2->y - p1->y;
                        const double lenSq = dx*dx + dy*dy;
                        if (lenSq > 0) {
                            const double t = std::clamp(((sp.x()-p1->x)*dx + (sp.y()-p1->y)*dy) / lenSq, 0.0, 1.0);
                            d = QLineF(sp, QPointF(p1->x + t*dx, p1->y + t*dy)).length();
                        }
                    }
                } else if constexpr (std::is_same_v<T, SketchCircle> || std::is_same_v<T, SketchArc>) {
                    const auto *c = blueprint_.findPoint(v.centerPointId);
                    if (c) d = std::abs(QLineF(sp, QPointF(c->x, c->y)).length() - v.radius);
                }
            }, e);
            if (d < bestDist) { bestDist = d; selectedEntityId_ = eid; }
        }
        if (selectedEntityId_.isEmpty()) {
            statusLabel_->setText(QStringLiteral("Dimension: click a line or circle/arc to add a measurement"));
            break;
        }
        // Determine dimension type from entity type
        ConstraintType dimType = ConstraintType::Distance;
        double defaultVal = 50.0;
        for (const auto &e : blueprint_.entities) {
            if (entityId(e) != selectedEntityId_) continue;
            std::visit([&](const auto &v) {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, SketchLine>) {
                    dimType = ConstraintType::Distance;
                    const auto *p1 = blueprint_.findPoint(v.startPointId);
                    const auto *p2 = blueprint_.findPoint(v.endPointId);
                    if (p1 && p2)
                        defaultVal = QLineF(p1->x, p1->y, p2->x, p2->y).length();
                } else if constexpr (std::is_same_v<T, SketchCircle>) {
                    dimType = ConstraintType::Radius;
                    defaultVal = v.radius;
                } else if constexpr (std::is_same_v<T, SketchArc>) {
                    dimType = ConstraintType::Radius;
                    defaultVal = v.radius;
                }
            }, e);
            break;
        }
        bool ok = false;
        const double val = QInputDialog::getDouble(
            this,
            QStringLiteral("Add Dimension"),
            dimType == ConstraintType::Radius
                ? QStringLiteral("Radius (mm):")
                : QStringLiteral("Length (mm):"),
            defaultVal, 0.01, 100000.0, 2, &ok);
        if (!ok) { selectedEntityId_.clear(); break; }
        captureUndoBefore(QStringLiteral("Add Dimension"));
        Constraint c;
        c.id = Blueprint::newId();
        c.type = dimType;
        c.entityA = selectedEntityId_;
        c.dimValue = val;
        blueprint_.constraints.append(c);
        onEntitySelected(selectedEntityId_);
        syncConstraintList();
        refreshSketchCanvas();
        schedulePreviewUpdate();
        commitUndo();
        statusLabel_->setText(
            QStringLiteral("Dimension %1 mm added").arg(val, 0, 'f', 2));
        break;
    }
    default:
        break;
    }

    lastMousePos_ = sp;
}

void BlueprintEditorOverlay::canvasMouseMove(QPointF scenePos)
{
    lastMousePos_ = snapToGrid(scenePos);

    // Update coordinate display
    if (coordLabel_)
        coordLabel_->setText(QStringLiteral("x: %1   y: %2")
            .arg(lastMousePos_.x(), 6, 'f', 1)
            .arg(lastMousePos_.y(), 6, 'f', 1));

    // Always show snap dot at grid-snapped cursor position
    updateSnapIndicator(lastMousePos_);

    if (!isDrawing_ && splinePoints_.isEmpty()) return;
    if (!sketchScene_) return;

    // For Spline: rubber-band from last control point to cursor
    if (currentTool_ == BlueprintTool::DrawSpline && !splinePoints_.isEmpty()) {
        if (tempPreviewItem_) {
            sketchScene_->removeItem(tempPreviewItem_);
            delete tempPreviewItem_;
            tempPreviewItem_ = nullptr;
        }
        // Draw a polyline through all control points then to current cursor
        QPainterPath poly;
        bool first = true;
        for (const auto &pid : splinePoints_) {
            const auto *pt = blueprint_.findPoint(pid);
            if (!pt) continue;
            if (first) { poly.moveTo(pt->x, pt->y); first = false; }
            else poly.lineTo(pt->x, pt->y);
        }
        poly.lineTo(lastMousePos_.x(), lastMousePos_.y());
        const QPen dashPen(kAccentPurple, 1.0, Qt::DashLine);
        tempPreviewItem_ = sketchScene_->addPath(poly, dashPen);
        return;
    }

    if (!isDrawing_ || pendingStartPoint_.isEmpty()) return;

    const auto *startPt = blueprint_.findPoint(pendingStartPoint_);
    if (!startPt) return;

    // Remove stale rubber-band item
    if (tempPreviewItem_) {
        sketchScene_->removeItem(tempPreviewItem_);
        delete tempPreviewItem_;
        tempPreviewItem_ = nullptr;
    }

    const QPen dashPen(kAccentBlue, 1.0, Qt::DashLine);
    const QPen constrPen(kConstructionColor, 1.0, Qt::DashLine);

    switch (currentTool_) {
    case BlueprintTool::DrawLine:
        tempPreviewItem_ = sketchScene_->addLine(
            startPt->x, startPt->y,
            lastMousePos_.x(), lastMousePos_.y(), dashPen);
        break;
    case BlueprintTool::ConstructionLine:
        tempPreviewItem_ = sketchScene_->addLine(
            startPt->x, startPt->y,
            lastMousePos_.x(), lastMousePos_.y(), constrPen);
        break;
    case BlueprintTool::DrawRect: {
        const double x1 = std::min(startPt->x, lastMousePos_.x());
        const double y1 = std::min(startPt->y, lastMousePos_.y());
        const double rw = std::abs(lastMousePos_.x() - startPt->x);
        const double rh = std::abs(lastMousePos_.y() - startPt->y);
        tempPreviewItem_ = sketchScene_->addRect(x1, y1, rw, rh, dashPen);
        break;
    }
    case BlueprintTool::DrawCircle: {
        const double r = QLineF(QPointF(startPt->x, startPt->y), lastMousePos_).length();
        tempPreviewItem_ = sketchScene_->addEllipse(
            startPt->x - r, startPt->y - r, r * 2, r * 2, dashPen);
        break;
    }
    default:
        break;
    }
}

void BlueprintEditorOverlay::canvasMouseRelease(QPointF scenePos)
{
    auto sp = snapToGrid(scenePos);

    switch (currentTool_) {
    case BlueprintTool::DrawRect: {
        if (isDrawing_ && !pendingStartPoint_.isEmpty()) {
            auto *origin = blueprint_.findPoint(pendingStartPoint_);
            if (origin) {
                double w = std::abs(sp.x() - origin->x);
                double h = std::abs(sp.y() - origin->y);
                if (w > 1 && h > 1) {
                    // Adjust origin to top-left
                    origin->x = std::min(origin->x, sp.x());
                    origin->y = std::min(origin->y, sp.y());
                    addRect(pendingStartPoint_, w, h);
                    statusLabel_->setText(
                        QStringLiteral("Rectangle %1 x %2 created").arg(w).arg(h));
                } else {
                    discardUndoBefore(); // too small — discard
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo(); // no-op if discarded above
        }
        break;
    }
    case BlueprintTool::DrawCircle: {
        if (isDrawing_ && !pendingStartPoint_.isEmpty()) {
            auto *center = blueprint_.findPoint(pendingStartPoint_);
            if (center) {
                double r = QLineF(QPointF(center->x, center->y), sp).length();
                if (r > 1) {
                    addCircle(pendingStartPoint_, r);
                    statusLabel_->setText(
                        QStringLiteral("Circle r=%1 created").arg(r, 0, 'f', 1));
                } else {
                    discardUndoBefore();
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
        }
        break;
    }
    case BlueprintTool::DrawArc: {
        if (isDrawing_ && !pendingStartPoint_.isEmpty()) {
            auto *center = blueprint_.findPoint(pendingStartPoint_);
            if (center) {
                double r = QLineF(QPointF(center->x, center->y), sp).length();
                if (r > 1) {
                    double angle = std::atan2(sp.y() - center->y,
                                              sp.x() - center->x) * 180.0 / M_PI;
                    addArc(pendingStartPoint_, r, angle, 90.0);
                    statusLabel_->setText(QStringLiteral("Arc created"));
                } else {
                    discardUndoBefore();
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
        }
        break;
    }
    default:
        break;
    }
}

// ═══════════════════════════════════════════════════════════════
//  Entity creation helpers
// ═══════════════════════════════════════════════════════════════

QString BlueprintEditorOverlay::addPoint(double x, double y, bool construction)
{
    SketchPoint pt;
    pt.id = Blueprint::newId();
    pt.x = x;
    pt.y = y;
    pt.isConstruction = construction;
    blueprint_.entities.append(pt);
    return pt.id;
}

QString BlueprintEditorOverlay::addLine(const QString &startPt, const QString &endPt,
                                         bool construction)
{
    SketchLine ln;
    ln.id = Blueprint::newId();
    ln.startPointId = startPt;
    ln.endPointId = endPt;
    ln.isConstruction = construction;
    blueprint_.entities.append(ln);
    return ln.id;
}

QString BlueprintEditorOverlay::addRect(const QString &originPt, double w, double h)
{
    SketchRect r;
    r.id = Blueprint::newId();
    r.originPointId = originPt;
    r.width = w;
    r.height = h;
    blueprint_.entities.append(r);
    return r.id;
}

QString BlueprintEditorOverlay::addCircle(const QString &centerPt, double radius)
{
    SketchCircle c;
    c.id = Blueprint::newId();
    c.centerPointId = centerPt;
    c.radius = radius;
    blueprint_.entities.append(c);
    return c.id;
}

QString BlueprintEditorOverlay::addArc(const QString &centerPt, double radius,
                                        double startDeg, double sweepDeg)
{
    SketchArc a;
    a.id = Blueprint::newId();
    a.centerPointId = centerPt;
    a.radius = radius;
    a.startAngleDeg = startDeg;
    a.sweepAngleDeg = sweepDeg;
    blueprint_.entities.append(a);
    return a.id;
}

QString BlueprintEditorOverlay::addSpline(const QStringList &ctrlPtIds, bool closed)
{
    SketchSpline s;
    s.id = Blueprint::newId();
    s.controlPointIds = ctrlPtIds;
    s.closed = closed;
    blueprint_.entities.append(s);
    return s.id;
}

// ═══════════════════════════════════════════════════════════════
//  Expression resolution
// ═══════════════════════════════════════════════════════════════

blueprint::ExpressionEvaluator::VarMap BlueprintEditorOverlay::buildVarMap() const
{
    VarMap vars;
    for (const auto &p : blueprint_.parameters)
        vars[p.id] = p.value;
    return vars;
}

void BlueprintEditorOverlay::resolveExpressions()
{
    auto vars = buildVarMap();

    // Resolve parameter expressions (topological order would be ideal,
    // but simple multi-pass works for small graphs)
    for (int pass = 0; pass < 5; ++pass) {
        bool changed = false;
        for (auto &p : blueprint_.parameters) {
            if (p.expression.isEmpty()) continue;
            auto result = blueprint::ExpressionEvaluator::evaluate(p.expression, vars);
            if (result.has_value() && std::abs(result.value() - p.value) > 1e-12) {
                p.value = std::clamp(result.value(), p.minVal, p.maxVal);
                vars[p.id] = p.value;
                changed = true;
            }
        }
        if (!changed) break;
    }

    // Resolve entity expressions
    for (auto &entity : blueprint_.entities) {
        std::visit([&](auto &v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, SketchPoint>) {
                if (!v.xExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.xExpr, vars);
                    if (r) v.x = r.value();
                }
                if (!v.yExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.yExpr, vars);
                    if (r) v.y = r.value();
                }
            }
            else if constexpr (std::is_same_v<T, SketchCircle>) {
                if (!v.radiusExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.radiusExpr, vars);
                    if (r) v.radius = r.value();
                }
            }
            else if constexpr (std::is_same_v<T, SketchRect>) {
                if (!v.widthExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.widthExpr, vars);
                    if (r) v.width = r.value();
                }
                if (!v.heightExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.heightExpr, vars);
                    if (r) v.height = r.value();
                }
                if (!v.cornerRadiusExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.cornerRadiusExpr, vars);
                    if (r) v.cornerRadius = r.value();
                }
            }
            else if constexpr (std::is_same_v<T, SketchArc>) {
                if (!v.radiusExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.radiusExpr, vars);
                    if (r) v.radius = r.value();
                }
                if (!v.startAngleExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.startAngleExpr, vars);
                    if (r) v.startAngleDeg = r.value();
                }
                if (!v.sweepAngleExpr.isEmpty()) {
                    auto r = blueprint::ExpressionEvaluator::evaluate(v.sweepAngleExpr, vars);
                    if (r) v.sweepAngleDeg = r.value();
                }
            }
        }, entity);
    }

    // Resolve dimensional constraints
    for (auto &c : blueprint_.constraints) {
        if (!c.dimExpr.isEmpty()) {
            auto result = blueprint::ExpressionEvaluator::evaluate(c.dimExpr, vars);
            if (result) c.dimValue = result.value();
        }
    }
}

// ═══════════════════════════════════════════════════════════════
//  Canvas rendering
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::refreshSketchCanvas()
{
    if (!sketchScene_) return;
    sketchScene_->clear();
    tempPreviewItem_ = nullptr; // items destroyed with scene
    snapDot_ = nullptr;         // also destroyed with scene
    entityItems_.clear();
    constraintItems_.clear();

    // Grid
    if (gridVisible_) {
        QPen gridPen(kGridColor, 0.5);
        for (double x = -500; x <= 500; x += 10)
            sketchScene_->addLine(x, -500, x, 500, gridPen);
        for (double y = -500; y <= 500; y += 10)
            sketchScene_->addLine(-500, y, 500, y, gridPen);
    }

    // Origin axes
    QPen axisXPen(QColor(248, 113, 113, 80), 1);
    QPen axisYPen(QColor(74, 222, 128, 80), 1);
    sketchScene_->addLine(-500, 0, 500, 0, axisXPen);
    sketchScene_->addLine(0, -500, 0, 500, axisYPen);

    // Draw entities
    for (const auto &e : blueprint_.entities)
        drawEntity(e);

    // Draw constraint annotations
    drawConstraintAnnotations();

    // Restore snap indicator at last known cursor position
    if (sketchView_ && sketchView_->underMouse())
        updateSnapIndicator(lastMousePos_);
}

void BlueprintEditorOverlay::drawEntity(const SketchEntity &entity)
{
    bool isSelected = (entityId(entity) == selectedEntityId_);
    bool isConstr = entityIsConstruction(entity);

    QColor color = isSelected ? kSelectedColor
                   : isConstr ? kConstructionColor
                              : kAccentBlue;
    QPen pen(color, isConstr ? 1.0 : 1.5);
    if (isConstr) pen.setStyle(Qt::DashLine);

    std::visit([&](const auto &v) {
        using T = std::decay_t<decltype(v)>;
        QGraphicsItem *item = nullptr;

        if constexpr (std::is_same_v<T, SketchPoint>) {
            auto *dot = sketchScene_->addEllipse(
                v.x - 3, v.y - 3, 6, 6,
                QPen(color, 1), QBrush(color));
            item = dot;
        }
        else if constexpr (std::is_same_v<T, SketchLine>) {
            const auto *p1 = blueprint_.findPoint(v.startPointId);
            const auto *p2 = blueprint_.findPoint(v.endPointId);
            if (p1 && p2) {
                auto *line = sketchScene_->addLine(
                    p1->x, p1->y, p2->x, p2->y, pen);
                item = line;
            }
        }
        else if constexpr (std::is_same_v<T, SketchCircle>) {
            const auto *c = blueprint_.findPoint(v.centerPointId);
            if (c) {
                auto *circ = sketchScene_->addEllipse(
                    c->x - v.radius, c->y - v.radius,
                    v.radius * 2, v.radius * 2,
                    pen, QBrush(Qt::NoBrush));
                item = circ;
            }
        }
        else if constexpr (std::is_same_v<T, SketchArc>) {
            const auto *c = blueprint_.findPoint(v.centerPointId);
            if (c) {
                QPainterPath arcPath;
                QRectF arcRect(c->x - v.radius, c->y - v.radius,
                                v.radius * 2, v.radius * 2);
                arcPath.arcMoveTo(arcRect, v.startAngleDeg);
                arcPath.arcTo(arcRect, v.startAngleDeg, v.sweepAngleDeg);
                auto *pathItem = sketchScene_->addPath(arcPath, pen);
                item = pathItem;
            }
        }
        else if constexpr (std::is_same_v<T, SketchRect>) {
            const auto *o = blueprint_.findPoint(v.originPointId);
            if (o) {
                QPainterPath rectPath;
                if (v.cornerRadius > 0)
                    rectPath.addRoundedRect(o->x, o->y, v.width, v.height,
                                             v.cornerRadius, v.cornerRadius);
                else
                    rectPath.addRect(o->x, o->y, v.width, v.height);
                auto *pathItem = sketchScene_->addPath(rectPath, pen);
                item = pathItem;
            }
        }
        else if constexpr (std::is_same_v<T, SketchSpline>) {
            if (v.controlPointIds.size() >= 2) {
                QPainterPath splinePath;
                bool first = true;
                for (const auto &pid : v.controlPointIds) {
                    const auto *pt = blueprint_.findPoint(pid);
                    if (!pt) continue;
                    if (first) { splinePath.moveTo(pt->x, pt->y); first = false; }
                    else splinePath.lineTo(pt->x, pt->y);
                }
                if (v.closed) splinePath.closeSubpath();
                auto *pathItem = sketchScene_->addPath(splinePath, pen);
                item = pathItem;
            }
        }

        if (item)
            entityItems_[entityId(entity)] = item;
    }, entity);
}

void BlueprintEditorOverlay::drawConstraintAnnotations()
{
    for (const auto &c : blueprint_.constraints) {
        // Draw small green badge near entityA
        for (const auto &e : blueprint_.entities) {
            if (entityId(e) != c.entityA) continue;
            double cx = 0, cy = 0;
            std::visit([&](const auto &v) {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, SketchPoint>) {
                    cx = v.x; cy = v.y;
                } else if constexpr (std::is_same_v<T, SketchLine>) {
                    const auto *p1 = blueprint_.findPoint(v.startPointId);
                    const auto *p2 = blueprint_.findPoint(v.endPointId);
                    if (p1 && p2) { cx = (p1->x + p2->x) / 2; cy = (p1->y + p2->y) / 2; }
                } else if constexpr (std::is_same_v<T, SketchCircle> || std::is_same_v<T, SketchArc>) {
                    const auto *cpt = blueprint_.findPoint(v.centerPointId);
                    if (cpt) { cx = cpt->x; cy = cpt->y; }
                } else if constexpr (std::is_same_v<T, SketchRect>) {
                    const auto *o = blueprint_.findPoint(v.originPointId);
                    if (o) { cx = o->x + v.width / 2; cy = o->y + v.height / 2; }
                }
            }, e);
            // Constraint icon
            auto *text = sketchScene_->addSimpleText(
                QStringLiteral("\u2713"),
                QFont(QStringLiteral("sans-serif"), 8));
            text->setPos(cx + 8, cy - 12);
            text->setBrush(kConstraintColor);
            constraintItems_.append(text);
            break;
        }
    }
}

void BlueprintEditorOverlay::highlightEntity(const QString &id, bool selected)
{
    Q_UNUSED(id);
    Q_UNUSED(selected);
    refreshSketchCanvas();
}

// ═══════════════════════════════════════════════════════════════
//  Undo helpers
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::reloadBlueprintState(const blueprint::Blueprint &bp)
{
    blueprint_ = bp;
    if (nameEdit_)     nameEdit_->setText(bp.name);
    if (categoryEdit_) categoryEdit_->setText(bp.category);
    if (descEdit_)     descEdit_->setPlainText(bp.description);
    selectedEntityId_.clear();
    isDrawing_ = false;
    pendingStartPoint_.clear();
    splinePoints_.clear();
    syncParameterTable();
    syncConstraintList();
    resolveExpressions();
    refreshSketchCanvas();
    schedulePreviewUpdate();
    if (statusLabel_) statusLabel_->setText(QStringLiteral("State restored"));
}

void BlueprintEditorOverlay::captureUndoBefore(const QString &desc)
{
    if (undoCaptured_) return; // no nested captures
    undoBefore_ = blueprint_;
    undoDesc_   = desc;
    undoCaptured_ = true;
}

void BlueprintEditorOverlay::commitUndo()
{
    if (!undoCaptured_) return;
    undoCaptured_ = false;
    blueprint::Blueprint after = blueprint_;
    auto applyFn = [this](const blueprint::Blueprint &bp) { reloadBlueprintState(bp); };
    undoStack_->push(new BlueprintSnapshotCommand(
        applyFn, std::move(undoBefore_), std::move(after), undoDesc_));
}

void BlueprintEditorOverlay::discardUndoBefore()
{
    undoCaptured_ = false;
    undoBefore_ = {};
    undoDesc_.clear();
}

void BlueprintEditorOverlay::onParamUndoTimeout()
{
    paramUndoDirty_ = false;
    commitUndo();
}

void BlueprintEditorOverlay::updateSnapIndicator(QPointF scenePos)
{
    if (!sketchScene_) return;
    // Create or move the snap dot — it must survive scene refreshes,
    // so we re-add it after every refreshSketchCanvas() by calling this.
    // Here we just position it; it is added fresh after each canvas refresh.
    if (!snapDot_) {
        QPen dotPen(QColor(148, 163, 184, 120), 1.0);
        snapDot_ = sketchScene_->addEllipse(
            -4, -4, 8, 8, dotPen, QBrush(QColor(148, 163, 184, 40)));
        snapDot_->setZValue(100);
    }
    snapDot_->setPos(scenePos);
}

void BlueprintEditorOverlay::removeSnapIndicator()
{
    if (snapDot_ && sketchScene_) {
        sketchScene_->removeItem(snapDot_);
        delete snapDot_;
    }
    snapDot_ = nullptr;
}

// ═══════════════════════════════════════════════════════════════
//  Parameter table
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::syncParameterTable()
{
    if (!paramTable_) return;
    paramTable_->blockSignals(true);
    paramTable_->setRowCount(blueprint_.parameters.size());
    for (int i = 0; i < blueprint_.parameters.size(); ++i) {
        const auto &p = blueprint_.parameters[i];
        paramTable_->setItem(i, 0, new QTableWidgetItem(p.name));
        paramTable_->setItem(i, 1, new QTableWidgetItem(
            QString::number(p.value, 'f', 2)));
        paramTable_->setItem(i, 2, new QTableWidgetItem(
            QString::number(p.minVal, 'f', 1)));
        paramTable_->setItem(i, 3, new QTableWidgetItem(
            QString::number(p.maxVal, 'f', 1)));
        paramTable_->setItem(i, 4, new QTableWidgetItem(p.expression));
    }
    paramTable_->blockSignals(false);
}

void BlueprintEditorOverlay::syncConstraintList()
{
    if (!constraintList_) return;
    constraintList_->clear();
    static const QStringList cNames = {
        QStringLiteral("Horizontal"), QStringLiteral("Vertical"),
        QStringLiteral("Fixed"),
        QStringLiteral("Coincident"), QStringLiteral("Parallel"),
        QStringLiteral("Perpendicular"), QStringLiteral("Tangent"),
        QStringLiteral("Equal"), QStringLiteral("Symmetric"),
        QStringLiteral("Collinear"), QStringLiteral("Concentric"),
        QStringLiteral("Distance"), QStringLiteral("Angle"),
        QStringLiteral("Radius"), QStringLiteral("Diameter"),
        QStringLiteral("H-Distance"), QStringLiteral("V-Distance"),
    };
    for (const auto &c : blueprint_.constraints) {
        int idx = static_cast<int>(c.type);
        QString label = (idx >= 0 && idx < cNames.size()) ? cNames[idx]
                                                           : QStringLiteral("Unknown");
        label += QStringLiteral(" [") + c.entityA.left(4) + QStringLiteral("]");
        if (!c.entityB.isEmpty())
            label += QStringLiteral(" — [") + c.entityB.left(4) + QStringLiteral("]");
        if (!c.dimExpr.isEmpty())
            label += QStringLiteral(" = ") + c.dimExpr;
        else if (c.dimValue != 0)
            label += QStringLiteral(" = ") + QString::number(c.dimValue, 'f', 1);
        constraintList_->addItem(label);
    }
}

void BlueprintEditorOverlay::onEntitySelected(const QString &eid)
{
    selectedEntityId_ = eid;
    if (eid.isEmpty()) {
        statusLabel_->setText(QStringLiteral("No entity selected"));
        return;
    }
    QString typeName = QStringLiteral("Entity");
    for (const auto &e : blueprint_.entities) {
        if (entityId(e) != eid) continue;
        std::visit([&](const auto &v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, SketchPoint>)   typeName = QStringLiteral("Point");
            else if constexpr (std::is_same_v<T, SketchLine>)   typeName = QStringLiteral("Line");
            else if constexpr (std::is_same_v<T, SketchCircle>) typeName = QStringLiteral("Circle");
            else if constexpr (std::is_same_v<T, SketchArc>)    typeName = QStringLiteral("Arc");
            else if constexpr (std::is_same_v<T, SketchRect>)   typeName = QStringLiteral("Rectangle");
            else if constexpr (std::is_same_v<T, SketchSpline>) typeName = QStringLiteral("Spline");
        }, e);
        break;
    }
    statusLabel_->setText(QStringLiteral("Selected: ") + typeName
                          + QStringLiteral("  \u2014 add constraint or Delete to remove"));
}

void BlueprintEditorOverlay::onAddParameter()
{
    captureUndoBefore(QStringLiteral("Add Parameter"));
    Parameter p;
    p.id = QStringLiteral("param") + QString::number(blueprint_.parameters.size() + 1);
    p.name = p.id;
    p.value = 10.0;
    p.minVal = 0;
    p.maxVal = 1000;
    p.step = 1;
    p.unit = QStringLiteral("mm");
    blueprint_.parameters.append(p);
    syncParameterTable();
    commitUndo();
    const int newRow = blueprint_.parameters.size() - 1;
    paramTable_->scrollToItem(paramTable_->item(newRow, 0));
    paramTable_->setCurrentCell(newRow, 0);
    paramTable_->editItem(paramTable_->item(newRow, 0));
    schedulePreviewUpdate();
}

void BlueprintEditorOverlay::onRemoveParameter()
{
    int row = paramTable_->currentRow();
    if (row >= 0 && row < blueprint_.parameters.size()) {
        // Flush any pending param-edit undo first
        if (paramUndoDirty_) {
            paramUndoTimer_->stop();
            paramUndoDirty_ = false;
            discardUndoBefore();
        }
        captureUndoBefore(QStringLiteral("Remove Parameter"));
        blueprint_.parameters.removeAt(row);
        syncParameterTable();
        resolveExpressions();
        refreshSketchCanvas();
        schedulePreviewUpdate();
        commitUndo();
    }
}

void BlueprintEditorOverlay::onParameterChanged()
{
    // Debounced undo: capture before-state on the first keystroke of an edit session
    if (!paramUndoDirty_) {
        captureUndoBefore(QStringLiteral("Edit Parameter"));
        paramUndoDirty_ = true;
    }
    paramUndoTimer_->start(800);

    for (int i = 0; i < paramTable_->rowCount() && i < blueprint_.parameters.size(); ++i) {
        auto &p = blueprint_.parameters[i];
        if (paramTable_->item(i, 0)) p.name = paramTable_->item(i, 0)->text();
        if (paramTable_->item(i, 0)) p.id = p.name.toLower().replace(QLatin1Char(' '), QLatin1Char('_'));
        if (paramTable_->item(i, 1)) p.value = paramTable_->item(i, 1)->text().toDouble();
        if (paramTable_->item(i, 2)) p.minVal = paramTable_->item(i, 2)->text().toDouble();
        if (paramTable_->item(i, 3)) p.maxVal = paramTable_->item(i, 3)->text().toDouble();
        if (paramTable_->item(i, 4)) p.expression = paramTable_->item(i, 4)->text();
    }
    resolveExpressions();
    refreshSketchCanvas();
    schedulePreviewUpdate();
}

// ═══════════════════════════════════════════════════════════════
//  Save / Load
// ═══════════════════════════════════════════════════════════════

void BlueprintEditorOverlay::onSaveBlueprint()
{
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save Blueprint"),
        blueprint_.name + QStringLiteral(".axblueprint"),
        QStringLiteral("AxisGlam Blueprint (*.axblueprint)"));
    if (path.isEmpty()) return;

    if (blueprint_.saveToFile(path)) {
        statusLabel_->setText(QStringLiteral("Blueprint saved: ") + path);
        emit blueprintSaved(blueprint_);
    } else {
        statusLabel_->setText(QStringLiteral("Failed to save blueprint"));
    }
}

void BlueprintEditorOverlay::onLoadBlueprint()
{
    QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open Blueprint"), QString(),
        QStringLiteral("AxisGlam Blueprint (*.axblueprint);;All Files (*)"));
    if (path.isEmpty()) return;

    auto bp = Blueprint::loadFromFile(path);
    if (bp.has_value()) {
        loadBlueprint(bp.value());
        statusLabel_->setText(QStringLiteral("Loaded: ") + bp->name);
    } else {
        statusLabel_->setText(QStringLiteral("Failed to load blueprint file"));
    }
}

void BlueprintEditorOverlay::onPublishToMarketplace()
{
    if (blueprint_.name.isEmpty()) {
        if (statusLabel_)
            statusLabel_->setText(QStringLiteral(
                "Enter a name in the Info tab before publishing"));
        return;
    }

    // Ask the user where to save their blueprint — they'll upload that file
    const QString suggestedName = blueprint_.name + QStringLiteral(".axblueprint");
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Save Blueprint for Publishing"),
        QDir::homePath() + QLatin1Char('/') + suggestedName,
        QStringLiteral("AxisGlam Blueprint (*.axblueprint)"));
    if (path.isEmpty()) return;

    if (!blueprint_.saveToFile(path)) {
        if (statusLabel_)
            statusLabel_->setText(QStringLiteral("Save failed \u2014 check disk space"));
        return;
    }

    // Open the marketplace submit page; user uploads the file there
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("https://www.axisglam.com/marketplace?action=submit")));

    if (statusLabel_)
        statusLabel_->setText(
            QStringLiteral("Saved \u2192 upload ")
            + QFileInfo(path).fileName()
            + QStringLiteral(" on the marketplace page"));
}

// ═══════════════════════════════════════════════════════════════
//  Event filter — wheel zoom on sketch canvas
// ═══════════════════════════════════════════════════════════════

bool BlueprintEditorOverlay::eventFilter(QObject *obj, QEvent *ev)
{
    if (sketchView_ && ev->type() == QEvent::KeyPress
        && (obj == sketchView_ || obj == sketchView_->viewport())) {
        keyPressEvent(static_cast<QKeyEvent *>(ev));
        return true;
    }
    if (sketchView_ && obj == sketchView_->viewport()
        && ev->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(ev);
        const double factor = we->angleDelta().y() > 0 ? 1.15 : (1.0 / 1.15);
        sketchView_->scale(factor, factor);
        return true;
    }
    return QObject::eventFilter(obj, ev);
}

void BlueprintEditorOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        if (e->key() == Qt::Key_S) { onSaveBlueprint(); return; }
        if (e->key() == Qt::Key_Z) {
            if (e->modifiers() & Qt::ShiftModifier) undoStack_->redo();
            else undoStack_->undo();
            return;
        }
        if (e->key() == Qt::Key_Y) { undoStack_->redo(); return; }
        QWidget::keyPressEvent(e);
        return;
    }
    switch (e->key()) {
    case Qt::Key_Escape:
        if (isDrawing_ || !splinePoints_.isEmpty()) {
            // Cancel current drawing — remove the pending start point
            if (!pendingStartPoint_.isEmpty()) {
                blueprint_.entities.erase(
                    std::remove_if(blueprint_.entities.begin(), blueprint_.entities.end(),
                        [&](const SketchEntity &ent) { return entityId(ent) == pendingStartPoint_; }),
                    blueprint_.entities.end());
                pendingStartPoint_.clear();
            }
            // Cancel in-progress spline — remove accumulated control points
            for (const auto &pid : splinePoints_) {
                blueprint_.entities.erase(
                    std::remove_if(blueprint_.entities.begin(), blueprint_.entities.end(),
                        [&](const SketchEntity &ent) { return entityId(ent) == pid; }),
                    blueprint_.entities.end());
            }
            splinePoints_.clear();
            if (tempPreviewItem_) {
                sketchScene_->removeItem(tempPreviewItem_);
                delete tempPreviewItem_;
                tempPreviewItem_ = nullptr;
            }
            isDrawing_ = false;
            discardUndoBefore(); // cancel, don't push undo for an aborted draw
            refreshSketchCanvas();
            if (statusLabel_) statusLabel_->setText(QStringLiteral("Drawing cancelled — press Esc again to close"));
        } else {
            deactivate();
        }
        break;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (!selectedEntityId_.isEmpty()) {
            captureUndoBefore(QStringLiteral("Delete Entity"));
            // Remove entity
            blueprint_.entities.erase(
                std::remove_if(blueprint_.entities.begin(), blueprint_.entities.end(),
                    [&](const SketchEntity &ent) { return entityId(ent) == selectedEntityId_; }),
                blueprint_.entities.end());
            // Remove any constraints referencing this entity
            blueprint_.constraints.erase(
                std::remove_if(blueprint_.constraints.begin(), blueprint_.constraints.end(),
                    [&](const Constraint &c) {
                        return c.entityA == selectedEntityId_ || c.entityB == selectedEntityId_;
                    }),
                blueprint_.constraints.end());
            selectedEntityId_.clear();
            syncConstraintList();
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
            if (statusLabel_) statusLabel_->setText(QStringLiteral("Entity deleted"));
        }
        break;
    case Qt::Key_F:
        if (sketchView_) {
            QRectF br = sketchScene_ ? sketchScene_->itemsBoundingRect() : QRectF();
            if (br.isEmpty()) br = QRectF(-200, -200, 400, 400);
            br.adjust(-30, -30, 30, 30);
            sketchView_->fitInView(br, Qt::KeepAspectRatio);
        }
        break;
    case Qt::Key_V: onToolChanged(0); break; // Select
    case Qt::Key_L: onToolChanged(1); break; // Line
    case Qt::Key_R: onToolChanged(2); break; // Rectangle
    case Qt::Key_C: onToolChanged(3); break; // Circle
    case Qt::Key_A: onToolChanged(4); break; // Arc
    case Qt::Key_S: onToolChanged(5); break; // Spline
    case Qt::Key_X: onToolChanged(6); break; // Construction Line
    case Qt::Key_D: onToolChanged(7); break; // Dimension
    case Qt::Key_K: onToolChanged(8); break; // Constraint
    case Qt::Key_Return:
    case Qt::Key_Enter:
        // Finish spline on Enter key (alternative to double-click)
        if (currentTool_ == BlueprintTool::DrawSpline && splinePoints_.size() >= 2) {
            addSpline(splinePoints_);
            splinePoints_.clear();
            isDrawing_ = false;
            refreshSketchCanvas();
            schedulePreviewUpdate();
            commitUndo();
            if (statusLabel_) statusLabel_->setText(QStringLiteral("Spline created — click to start another"));
        }
        break;
    default:
        QWidget::keyPressEvent(e);
        break;
    }
}
