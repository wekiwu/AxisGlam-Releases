// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "blueprint_editor_overlay.h"
#include "blueprint_constraint_solver.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPen>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

using namespace blueprint;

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
}

BlueprintEditorOverlay::~BlueprintEditorOverlay() = default;

void BlueprintEditorOverlay::loadBlueprint(const Blueprint &bp)
{
    blueprint_ = bp;
    if (nameEdit_) nameEdit_->setText(bp.name);
    if (categoryEdit_) categoryEdit_->setText(bp.category);
    syncParameterTable();
    syncConstraintList();
    resolveExpressions();
    refreshSketchCanvas();
    schedulePreviewUpdate();
}

// ═══════════════════════════════════════════════════════════════
//  GeneratorOverlay interface
// ═══════════════════════════════════════════════════════════════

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
    rightTabs->setMaximumWidth(260);
    rightTabs->addTab(buildParameterPanel(), QStringLiteral("Parameters"));
    rightTabs->addTab(buildConstraintPanel(), QStringLiteral("Constraints"));
    rightTabs->addTab(buildMetadataPanel(), QStringLiteral("Info"));
    splitter->addWidget(rightTabs);

    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    root->addWidget(splitter, 1);

    // ── Status bar ──
    statusLabel_ = new QLabel(QStringLiteral("Select a tool to start drawing"));
    statusLabel_->setStyleSheet(QStringLiteral(
        "color: #94a3b8; font-size: 11px; padding: 2px 4px;"));
    root->addWidget(statusLabel_);

    // ── Bottom buttons ──
    auto *btnRow = new QHBoxLayout;
    auto *saveBtn = new QPushButton(QStringLiteral("Save Blueprint..."));
    saveBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #a78bfa; border: 1px solid #a78bfa40;"
        "padding: 6px 14px; border-radius: 4px; font-weight: 600;"));
    connect(saveBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onSaveBlueprint);

    auto *loadBtn = new QPushButton(QStringLiteral("Load Blueprint..."));
    loadBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #38bdf8; border: 1px solid #38bdf840;"
        "padding: 6px 14px; border-radius: 4px; font-weight: 600;"));
    connect(loadBtn, &QPushButton::clicked, this, &BlueprintEditorOverlay::onLoadBlueprint);

    auto *publishBtn = new QPushButton(QStringLiteral("\u2b06 Publish to Marketplace..."));
    publishBtn->setStyleSheet(QStringLiteral(
        "background: #1e293b; color: #f59e0b; border: 1px solid #f59e0b40;"
        "padding: 6px 14px; border-radius: 4px; font-weight: 600;"));
    connect(publishBtn, &QPushButton::clicked,
            this, &BlueprintEditorOverlay::onPublishToMarketplace);

    btnRow->addWidget(loadBtn);
    btnRow->addWidget(saveBtn);
    btnRow->addWidget(publishBtn);
    btnRow->addStretch();
    root->addLayout(btnRow);

    auto *container = new QWidget;
    container->setLayout(root);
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
        {QStringLiteral("\u2504"), BlueprintTool::ConstructionLine, QStringLiteral("Construction Line")},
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
        connect(btn, &QToolButton::clicked, this, [this, i, tools, btn]() {
            // Uncheck siblings
            for (auto *sib : btn->parentWidget()->findChildren<QToolButton *>())
                sib->setChecked(false);
            btn->setChecked(true);
            onToolChanged(i);
        });
        lay->addWidget(btn);
    }

    lay->addStretch();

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
    lay->addWidget(gridBtn);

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
    sketchView_->setMinimumSize(300, 250);
    sketchView_->setStyleSheet(QStringLiteral(
        "QGraphicsView { border: 1px solid #1e293b; border-radius: 4px; }"));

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
    paramTable_->horizontalHeader()->setDefaultSectionSize(50);
    paramTable_->setColumnWidth(0, 70);
    paramTable_->setColumnWidth(1, 50);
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
            Constraint c;
            c.id = Blueprint::newId();
            c.type = ctype;
            c.entityA = selectedEntityId_;
            blueprint_.constraints.append(c);
            syncConstraintList();
            refreshSketchCanvas();
            schedulePreviewUpdate();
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
            blueprint_.constraints.removeAt(row);
            syncConstraintList();
            refreshSketchCanvas();
            schedulePreviewUpdate();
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

    auto *descEdit = new QLineEdit;
    descEdit->setStyleSheet(editStyle);
    descEdit->setPlaceholderText(QStringLiteral("Description..."));
    connect(descEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        blueprint_.description = t;
    });
    lay->addRow(QStringLiteral("Description:"), descEdit);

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
    currentTool_ = static_cast<BlueprintTool>(toolIndex);
    isDrawing_ = false;
    pendingStartPoint_.clear();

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
        // Find nearest entity
        selectedEntityId_.clear();
        double bestDist = 15.0;
        for (const auto &e : blueprint_.entities) {
            QString eid = entityId(e);
            if (auto *pt = std::get_if<SketchPoint>(&e)) {
                double d = QLineF(sp, QPointF(pt->x, pt->y)).length();
                if (d < bestDist) { bestDist = d; selectedEntityId_ = eid; }
            }
        }
        onEntitySelected(selectedEntityId_);
        refreshSketchCanvas();
        break;
    }
    case BlueprintTool::DrawLine:
    case BlueprintTool::ConstructionLine: {
        if (!isDrawing_) {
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
            statusLabel_->setText(QStringLiteral("Line created. Click to start another."));
        }
        break;
    }
    case BlueprintTool::DrawRect: {
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set rectangle size"));
        break;
    }
    case BlueprintTool::DrawCircle: {
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set radius"));
        break;
    }
    case BlueprintTool::DrawArc: {
        pendingStartPoint_ = addPoint(sp.x(), sp.y());
        isDrawing_ = true;
        statusLabel_->setText(QStringLiteral("Drag to set arc radius and sweep"));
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
    // Rubber-band preview could be drawn here in the future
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
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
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
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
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
                }
            }
            isDrawing_ = false;
            pendingStartPoint_.clear();
            refreshSketchCanvas();
            schedulePreviewUpdate();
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
    entityItems_.clear();
    constraintItems_.clear();

    // Grid
    QPen gridPen(kGridColor, 0.5);
    for (double x = -500; x <= 500; x += 10)
        sketchScene_->addLine(x, -500, x, 500, gridPen);
    for (double y = -500; y <= 500; y += 10)
        sketchScene_->addLine(-500, y, 500, y, gridPen);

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
            if (auto *pt = std::get_if<SketchPoint>(&e)) {
                cx = pt->x; cy = pt->y;
            }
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
    if (eid.isEmpty())
        statusLabel_->setText(QStringLiteral("No entity selected"));
    else
        statusLabel_->setText(QStringLiteral("Selected: ") + eid.left(8));
}

void BlueprintEditorOverlay::onAddParameter()
{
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
}

void BlueprintEditorOverlay::onRemoveParameter()
{
    int row = paramTable_->currentRow();
    if (row >= 0 && row < blueprint_.parameters.size()) {
        blueprint_.parameters.removeAt(row);
        syncParameterTable();
        resolveExpressions();
        refreshSketchCanvas();
        schedulePreviewUpdate();
    }
}

void BlueprintEditorOverlay::onParameterChanged()
{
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
