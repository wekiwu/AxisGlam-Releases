// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tool_3d_compartment.h"
#include "compartment_style.h"
#include "tool_icon_for.h"
#include "icons_helpers.h"

#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QMenu>
#include <QAction>
#include <QGraphicsDropShadowEffect>
#include <QApplication>
#include <QSlider>
#include <QCheckBox>

namespace laserapp {

// ============================================================================
// Constructor
// ============================================================================

Tool3dCompartment::Tool3dCompartment(QWidget *parent)
    : QWidget(parent) {
    buildUi();
}

// ============================================================================
// Build UI — matches 2D compartment look with group labels
// ============================================================================

static QLabel *makeGroupLabel(const QString &text, QWidget *parent, int /*fontPx*/, int /*padPx*/) {
    auto *lbl = new QLabel(text, parent);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setStyleSheet(compartment_style::kGroupLabelStyle);
    return lbl;
}

static QFrame *makeDivider(QWidget *parent, int /*marginV*/, int /*marginH*/) {
    auto *div = new QFrame(parent);
    div->setFixedHeight(1);
    div->setStyleSheet(compartment_style::kDividerStyle);
    return div;
}

void Tool3dCompartment::buildUi() {
    uiScale_ = 1.0;
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };

    setFixedWidth(S(compartment_style::kCompartmentWidth));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    setStyleSheet(QStringLiteral(
        "Tool3dCompartment {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 rgba(14, 18, 28, 0.92), stop:0.5 rgba(10, 14, 22, 0.90),"
        "    stop:1 rgba(8, 10, 18, 0.88));"
        "  border: 1px solid rgba(64, 180, 255, 0.16);"
        "  border-top: 1px solid rgba(100, 200, 255, 0.22);"
        "  border-radius: 10px;"
        "}"
    ));

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(compartment_style::kShadowBlurRadius);
    shadow->setOffset(compartment_style::kShadowOffsetX,
                      compartment_style::kShadowOffsetY);
    shadow->setColor(QColor(20, 100, 200, 60));
    setGraphicsEffect(shadow);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(
        S(compartment_style::kMarginLeft),
        S(compartment_style::kMarginTop),
        S(compartment_style::kMarginRight),
        S(compartment_style::kMarginBottom));
    mainLayout->setSpacing(S(compartment_style::kSpacing));

    struct ToolDef {
        Tool3d tool;
        QString icon;
        QString tooltip;
        QString shortcut;
    };

    // --- Hamburger menu button at top (matches 2D compartment) ---
    menuHamburgerBtn_ = new QToolButton(this);
    menuHamburgerBtn_->setToolTip(QStringLiteral("Menu"));
    menuHamburgerBtn_->setIcon(makeHamburgerIcon(QColor(64, 180, 255), QColor(245, 245, 255)));
    menuHamburgerBtn_->setIconSize(QSize(18, 18));
    menuHamburgerBtn_->setFixedSize(40, 40);
    menuHamburgerBtn_->setCheckable(true);
    menuHamburgerBtn_->setCursor(Qt::PointingHandCursor);
    menuHamburgerBtn_->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(64, 180, 255, 0.05);"
        "  border: 1px solid rgba(64, 180, 255, 0.15);"
        "  border-radius: 6px;"
        "  padding: 2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.12);"
        "  border: 1px solid rgba(64, 180, 255, 0.35);"
        "}"
        "QToolButton:checked {"
        "  background: rgba(64, 180, 255, 0.22);"
        "  border: 1px solid rgba(64, 180, 255, 0.60);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.30);"
        "}")
    );
    mainLayout->addWidget(menuHamburgerBtn_, 0, Qt::AlignHCenter);
    connect(menuHamburgerBtn_, &QToolButton::toggled, this, &Tool3dCompartment::menuToggled);

    auto *menuDivider = new QFrame(this);
    menuDivider->setFixedHeight(1);
    menuDivider->setStyleSheet(compartment_style::kDividerStyle);
    mainLayout->addWidget(menuDivider);
    mainLayout->addSpacing(S(2));

    // --- Create group ---
    createGroup_ = new QWidget(this);
    auto *createLayout = new QVBoxLayout(createGroup_);
    createLayout->setContentsMargins(0, 0, 0, 0);
    createLayout->setSpacing(S(2));
    createLayout->addWidget(makeGroupLabel(QStringLiteral("CREATE"), this, S(9), S(3)));
    createLayout->addSpacing(S(2));

    primitiveButton_ = addCommandButton(createLayout, QStringLiteral("rect"),
        QStringLiteral("Add Primitive (click = Box, arrow = choose)"));

    primitiveMenu_ = new QMenu(primitiveButton_);
    primitiveMenu_->setStyleSheet(QStringLiteral(
        "QMenu {"
        "  background: rgba(12, 18, 28, 0.95);"
        "  border: 1px solid rgba(64, 180, 255, 0.25);"
        "  border-radius: 6px;"
        "  padding: 4px 0;"
        "  color: #e2e8f0;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px;"
        "  font-size: 13px;"
        "}"
        "QMenu::item:selected {"
        "  background: rgba(64, 180, 255, 0.18);"
        "  color: #38bdf8;"
        "}"
    ));
    auto addPrimitiveAction = [this](const QString &label, Primitive3dKind kind) {
        QAction *action = primitiveMenu_->addAction(label);
        connect(action, &QAction::triggered, this, [this, kind]() {
            emitPrimitive(kind);
        });
    };
    addPrimitiveAction(QStringLiteral("Box"), Primitive3dKind::Box);
    addPrimitiveAction(QStringLiteral("Cylinder"), Primitive3dKind::Cylinder);
    addPrimitiveAction(QStringLiteral("Sphere"), Primitive3dKind::Sphere);
    addPrimitiveAction(QStringLiteral("Cone"), Primitive3dKind::Cone);
    addPrimitiveAction(QStringLiteral("Torus"), Primitive3dKind::Torus);
    addPrimitiveAction(QStringLiteral("Plane"), Primitive3dKind::Plane);

    primitiveButton_->setMenu(primitiveMenu_);
    primitiveButton_->setPopupMode(QToolButton::MenuButtonPopup);
    // Override the style to make the dropdown arrow visible and the split clear
    primitiveButton_->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(12, 18, 28, 0.45);"
        "  border: 1px solid rgba(64, 180, 255, 0.14);"
        "  border-radius: %1px;"
        "  padding: %2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.12);"
        "  border: 1px solid rgba(64, 180, 255, 0.30);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.26);"
        "}"
        "QToolButton::menu-button {"
        "  border-left: 1px solid rgba(64, 180, 255, 0.20);"
        "  width: %3px;"
        "  border-top-right-radius: %1px;"
        "  border-bottom-right-radius: %1px;"
        "}"
        "QToolButton::menu-button:hover {"
        "  background: rgba(64, 180, 255, 0.18);"
        "}"
        "QToolButton::menu-arrow {"
        "  subcontrol-origin: padding;"
        "  subcontrol-position: center;"
        "  width: 8px; height: 8px;"
        "}"
    ).arg(S(8)).arg(S(2)).arg(S(14)));
    // Widen the button slightly to accommodate the dropdown arrow area
    primitiveButton_->setFixedSize(S(52), S(40));
    connect(primitiveButton_, &QToolButton::clicked, this, [this]() {
        emitPrimitive(Primitive3dKind::Box);
    });

    auto *selectBtn = addToolButton(createLayout, QStringLiteral("select"),
        QStringLiteral("Select Object (V)"), QStringLiteral("V"));
    toolButtons_.append({selectBtn, Tool3d::Select});

    mainLayout->addWidget(createGroup_);

    createEditDivider_ = makeDivider(this, S(4), S(7));
    mainLayout->addWidget(createEditDivider_);

    // --- Edit group ---
    editGroup_ = new QWidget(this);
    auto *editLayout = new QVBoxLayout(editGroup_);
    editLayout->setContentsMargins(0, 0, 0, 0);
    editLayout->setSpacing(S(2));
    editLayout->addWidget(makeGroupLabel(QStringLiteral("EDIT"), this, S(9), S(3)));
    editLayout->addSpacing(S(2));

    editObjectGroup_ = new QWidget(editGroup_);
    auto *editObjectLayout = new QVBoxLayout(editObjectGroup_);
    editObjectLayout->setContentsMargins(0, 0, 0, 0);
    editObjectLayout->setSpacing(S(2));

    QVector<ToolDef> objectTools = {
        {Tool3d::Move,       QStringLiteral("move"),         QStringLiteral("Move"),                QStringLiteral("G")},
        {Tool3d::Rotate,     QStringLiteral("rotate"),       QStringLiteral("Rotate"),              QStringLiteral("R")},
        {Tool3d::Scale,      QStringLiteral("scale"),        QStringLiteral("Scale"),               QStringLiteral("S")},
    };

    for (const auto &td : objectTools) {
        auto *btn = addToolButton(editObjectLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editLayout->addWidget(editObjectGroup_);

    editObjectFaceDivider_ = makeDivider(this, S(3), S(7));
    editLayout->addWidget(editObjectFaceDivider_);

    editFaceGroup_ = new QWidget(editGroup_);
    auto *editFaceLayout = new QVBoxLayout(editFaceGroup_);
    editFaceLayout->setContentsMargins(0, 0, 0, 0);
    editFaceLayout->setSpacing(S(2));

    editFaceLayout->addWidget(makeGroupLabel(QStringLiteral("FACE"), this, S(9), S(3)));
    editFaceLayout->addSpacing(S(2));

    QVector<ToolDef> faceTools = {
        {Tool3d::VertexSelect, QStringLiteral("vertexselect"), QStringLiteral("Select Vertex"),      QStringLiteral("4")},
        {Tool3d::EdgeSelect,   QStringLiteral("edgeselect"),   QStringLiteral("Select Edge"),        QStringLiteral("2")},
        {Tool3d::FaceSelect,   QStringLiteral("faceselect"),   QStringLiteral("Select Face"),        QStringLiteral("F")},
        {Tool3d::Extrude,      QStringLiteral("extrude"),      QStringLiteral("Extrude Face"),       QStringLiteral("E")},
        {Tool3d::Inset,        QStringLiteral("inset"),        QStringLiteral("Inset Face"),         QStringLiteral("I")},
    };

    for (const auto &td : faceTools) {
        auto *btn = addToolButton(editFaceLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editFaceLayout->addSpacing(S(3));
    editFaceLayout->addWidget(makeDivider(this, S(4), S(7)));
    editFaceLayout->addSpacing(S(1));
    editFaceLayout->addWidget(makeGroupLabel(QStringLiteral("TOPO"), this, S(9), S(3)));
    editFaceLayout->addSpacing(S(2));

    QVector<ToolDef> topoTools = {
        {Tool3d::LoopCut,    QStringLiteral("loopcut"),      QStringLiteral("Loop Cut"),            QStringLiteral("Ctrl+R")},
        {Tool3d::Knife,      QStringLiteral("knife"),        QStringLiteral("Subdivide"),           QStringLiteral("K")},
        {Tool3d::Bevel,      QStringLiteral("bevel"),        QStringLiteral("Bevel"),               QStringLiteral("B")},
    };

    for (const auto &td : topoTools) {
        auto *btn = addToolButton(editFaceLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editLayout->addWidget(editFaceGroup_);

    mainLayout->addWidget(editGroup_);

    editBooleanDivider_ = makeDivider(this, S(4), S(7));
    mainLayout->addWidget(editBooleanDivider_);

    // --- Boolean group ---
    booleanGroup_ = new QWidget(this);
    auto *booleanLayout = new QVBoxLayout(booleanGroup_);
    booleanLayout->setContentsMargins(0, 0, 0, 0);
    booleanLayout->setSpacing(S(2));
    booleanLayout->addWidget(makeGroupLabel(QStringLiteral("BOOLEAN"), this, S(9), S(3)));
    booleanLayout->addSpacing(S(2));

    booleanButton_ = addCommandButton(booleanLayout, QStringLiteral("boolean_union"),
        QStringLiteral("Boolean Operations"));

    booleanMenu_ = new QMenu(booleanButton_);
    booleanMenu_->setStyleSheet(QStringLiteral(
        "QMenu {"
        "  background: rgba(12, 18, 28, 0.95);"
        "  border: 1px solid rgba(64, 180, 255, 0.25);"
        "  border-radius: 6px;"
        "  padding: 4px 0;"
        "  color: #e2e8f0;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px;"
        "  font-size: 13px;"
        "}"
        "QMenu::item:selected {"
        "  background: rgba(64, 180, 255, 0.18);"
        "  color: #38bdf8;"
        "}"
    ));
    auto addBooleanAction = [this](const QString &label, Boolean3dOp op) {
        QAction *action = booleanMenu_->addAction(label);
        connect(action, &QAction::triggered, this, [this, op]() {
            emitBoolean(op);
        });
    };
    addBooleanAction(QStringLiteral("Union"), Boolean3dOp::Union);
    addBooleanAction(QStringLiteral("Difference"), Boolean3dOp::Difference);
    addBooleanAction(QStringLiteral("Intersection"), Boolean3dOp::Intersection);

    booleanButton_->setMenu(booleanMenu_);
    booleanButton_->setPopupMode(QToolButton::InstantPopup);
    mainLayout->addWidget(booleanGroup_);

    booleanSculptDivider_ = makeDivider(this, S(4), S(7));
    mainLayout->addWidget(booleanSculptDivider_);

    // --- Sculpt group ---
    sculptGroup_ = new QWidget(this);
    auto *sculptLayout = new QVBoxLayout(sculptGroup_);
    sculptLayout->setContentsMargins(0, 0, 0, 0);
    sculptLayout->setSpacing(S(2));
    sculptLayout->addWidget(makeGroupLabel(QStringLiteral("SCULPT"), this, S(9), S(3)));
    sculptLayout->addSpacing(S(2));

    QVector<ToolDef> sculptTools = {
        {Tool3d::SculptGrab,    QStringLiteral("move"),      QStringLiteral("Grab Brush (1)"),     QStringLiteral("1")},
        {Tool3d::SculptSmooth,  QStringLiteral("smooth"),    QStringLiteral("Smooth Brush (2)"),   QStringLiteral("2")},
        {Tool3d::SculptInflate, QStringLiteral("inflate"),   QStringLiteral("Inflate Brush (3)"),  QStringLiteral("3")},
        {Tool3d::SculptFlatten, QStringLiteral("flatten"),   QStringLiteral("Flatten Brush (4)"),  QStringLiteral("4")},
        {Tool3d::SculptCrease,  QStringLiteral("crease"),    QStringLiteral("Crease Brush (5)"),   QStringLiteral("5")},
        {Tool3d::SculptPinch,   QStringLiteral("pinch"),     QStringLiteral("Pinch Brush (6)"),    QStringLiteral("6")},
        {Tool3d::SculptClay,    QStringLiteral("clay"),      QStringLiteral("Clay Brush (7)"),     QStringLiteral("7")},
        {Tool3d::SculptScrape,  QStringLiteral("scrape"),    QStringLiteral("Scrape Brush (8)"),   QStringLiteral("8")},
    };

    for (const auto &td : sculptTools) {
        auto *btn = addToolButton(sculptLayout, td.icon,
            td.tooltip, td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    // --- Sculpt brush parameters (visible when sculpt tool is active) ---
    sculptParamsGroup_ = new QWidget(this);
    auto *sculptParamsLayout = new QVBoxLayout(sculptParamsGroup_);
    sculptParamsLayout->setContentsMargins(0, S(4), 0, 0);
    sculptParamsLayout->setSpacing(S(2));

    auto makeMiniLabel = [&](const QString &text) {
        auto *lbl = new QLabel(text, sculptParamsGroup_);
        lbl->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(180, 200, 220, 0.7); font-size: %1px; }"
        ).arg(S(9)));
        return lbl;
    };

    auto makeSlider = [&](int min, int max, int value) {
        auto *slider = new QSlider(Qt::Horizontal, sculptParamsGroup_);
        slider->setRange(min, max);
        slider->setValue(value);
        slider->setFixedHeight(S(16));
        slider->setStyleSheet(QStringLiteral(
            "QSlider::groove:horizontal { background: rgba(40,60,80,0.6); height: %1px; border-radius: %2px; }"
            "QSlider::handle:horizontal { background: rgba(64,180,255,0.8); width: %3px; margin: -%4px 0; border-radius: %5px; }"
        ).arg(S(4)).arg(S(2)).arg(S(10)).arg(S(2)).arg(S(5)));
        return slider;
    };

    sculptParamsLayout->addWidget(makeMiniLabel(QStringLiteral("Radius")));
    auto *radiusRow = new QHBoxLayout();
    radiusRow->setContentsMargins(0, 0, 0, 0);
    radiusRow->setSpacing(S(2));
    radiusSlider_ = makeSlider(5, 2000, 100); // 0.5 to 200.0 mapped
    radiusValueLabel_ = new QLabel(QStringLiteral("10.0"), sculptParamsGroup_);
    radiusValueLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(130,200,245,0.9); font-size: %1px; min-width: %2px; }"
    ).arg(S(8)).arg(S(24)));
    radiusValueLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(radiusSlider_, &QSlider::valueChanged, this, [this](int v) {
        const float radius = float(v) * 0.1f;
        radiusValueLabel_->setText(QString::number(radius, 'f', 1));
        emit sculptBrushRadiusChanged(radius);
    });
    radiusRow->addWidget(radiusSlider_, 1);
    radiusRow->addWidget(radiusValueLabel_);
    sculptParamsLayout->addLayout(radiusRow);

    sculptParamsLayout->addWidget(makeMiniLabel(QStringLiteral("Strength")));
    auto *strengthRow = new QHBoxLayout();
    strengthRow->setContentsMargins(0, 0, 0, 0);
    strengthRow->setSpacing(S(2));
    strengthSlider_ = makeSlider(1, 100, 30); // 0.01 to 1.0 mapped
    strengthValueLabel_ = new QLabel(QStringLiteral("0.30"), sculptParamsGroup_);
    strengthValueLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(130,200,245,0.9); font-size: %1px; min-width: %2px; }"
    ).arg(S(8)).arg(S(24)));
    strengthValueLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(strengthSlider_, &QSlider::valueChanged, this, [this](int v) {
        const float strength = float(v) * 0.01f;
        strengthValueLabel_->setText(QString::number(strength, 'f', 2));
        emit sculptBrushStrengthChanged(strength);
    });
    strengthRow->addWidget(strengthSlider_, 1);
    strengthRow->addWidget(strengthValueLabel_);
    sculptParamsLayout->addLayout(strengthRow);

    // Symmetry checkboxes
    sculptParamsLayout->addWidget(makeMiniLabel(QStringLiteral("Mirror")));
    auto *mirrorRow = new QHBoxLayout();
    mirrorRow->setContentsMargins(0, 0, 0, 0);
    mirrorRow->setSpacing(S(2));
    auto cbStyle = QStringLiteral(
        "QCheckBox { color: rgba(180,200,220,0.8); font-size: %1px; spacing: %2px; }"
        "QCheckBox::indicator { width: %3px; height: %3px; }"
    ).arg(S(8)).arg(S(1)).arg(S(12));
    auto *mirrorX = new QCheckBox(QStringLiteral("X"), sculptParamsGroup_);
    auto *mirrorY = new QCheckBox(QStringLiteral("Y"), sculptParamsGroup_);
    auto *mirrorZ = new QCheckBox(QStringLiteral("Z"), sculptParamsGroup_);
    mirrorX->setStyleSheet(cbStyle);
    mirrorY->setStyleSheet(cbStyle);
    mirrorZ->setStyleSheet(cbStyle);
    connect(mirrorX, &QCheckBox::toggled, this, &Tool3dCompartment::sculptMirrorXChanged);
    connect(mirrorY, &QCheckBox::toggled, this, &Tool3dCompartment::sculptMirrorYChanged);
    connect(mirrorZ, &QCheckBox::toggled, this, &Tool3dCompartment::sculptMirrorZChanged);
    mirrorRow->addWidget(mirrorX);
    mirrorRow->addWidget(mirrorY);
    mirrorRow->addWidget(mirrorZ);
    sculptParamsLayout->addLayout(mirrorRow);

    // Dynamic topology toggle
    auto *dyntopoCheck = new QCheckBox(QStringLiteral("Dyntopo"), sculptParamsGroup_);
    dyntopoCheck->setStyleSheet(cbStyle);
    dyntopoCheck->setToolTip(QStringLiteral("Dynamic topology: adaptively add/remove detail while sculpting"));
    connect(dyntopoCheck, &QCheckBox::toggled, this, &Tool3dCompartment::sculptDyntopoChanged);
    sculptParamsLayout->addWidget(dyntopoCheck);

    sculptParamsGroup_->setVisible(false);
    sculptLayout->addWidget(sculptParamsGroup_);

    mainLayout->addWidget(sculptGroup_);

    mainLayout->addStretch(1);
    updateButtonStates();
    updateContextStates();
}

QToolButton *Tool3dCompartment::addToolButton(QVBoxLayout *layout,
    const QString &iconName, const QString &tooltip, const QString &shortcut) {
    Q_UNUSED(shortcut)

    auto *btn = new QToolButton(this);
    btn->setIcon(toolIconFor(iconName, qApp->palette()));
    btn->setToolTip(tooltip);
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };
    btn->setIconSize(QSize(S(20), S(20)));
    btn->setFixedSize(S(40), S(40));
    btn->setCheckable(false);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(12, 18, 28, 0.45);"
        "  border: 1px solid rgba(64, 180, 255, 0.14);"
        "  border-radius: %1px;"
        "  padding: %2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.12);"
        "  border-top: 1px solid rgba(64, 180, 255, 0.30);"
        "  border-right: 1px solid rgba(64, 180, 255, 0.30);"
        "  border-bottom: 1px solid rgba(64, 180, 255, 0.30);"
        "  border-left: 2px solid rgba(64, 180, 255, 0.5);"
        "}"
        "QToolButton[active=\"true\"] {"
        "  background: rgba(64, 180, 255, 0.20);"
        "  border-top: 1px solid rgba(64, 180, 255, 0.50);"
        "  border-right: 1px solid rgba(64, 180, 255, 0.50);"
        "  border-bottom: 1px solid rgba(64, 180, 255, 0.50);"
        "  border-left: 2px solid rgba(64, 180, 255, 0.9);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.26);"
        "}"
    ).arg(S(8)).arg(S(2)));

    layout->addWidget(btn, 0, Qt::AlignHCenter);

    connect(btn, &QToolButton::clicked, this, [this, btn]() {
        for (const auto &entry : toolButtons_) {
            if (entry.button == btn) {
                setActiveTool(entry.tool);
                break;
            }
        }
    });

    return btn;
}

QToolButton *Tool3dCompartment::addCommandButton(QVBoxLayout *layout,
    const QString &iconName, const QString &tooltip) {
    auto *btn = new QToolButton(this);
    btn->setIcon(toolIconFor(iconName, qApp->palette()));
    btn->setToolTip(tooltip);
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };
    btn->setIconSize(QSize(S(20), S(20)));
    btn->setFixedSize(S(40), S(40));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(12, 18, 28, 0.45);"
        "  border: 1px solid rgba(64, 180, 255, 0.14);"
        "  border-radius: %1px;"
        "  padding: %2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.12);"
        "  border: 1px solid rgba(64, 180, 255, 0.30);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.26);"
        "}"
    ).arg(S(8)).arg(S(2)));

    layout->addWidget(btn, 0, Qt::AlignHCenter);
    return btn;
}

// ============================================================================
// Tool State
// ============================================================================

void Tool3dCompartment::setActiveTool(Tool3d tool) {
    if (activeTool_ == tool) return;
    activeTool_ = tool;
    updateButtonStates();
    emit toolChanged(tool);
}

bool Tool3dCompartment::isSculptTool() const {
    switch (activeTool_) {
    case Tool3d::SculptGrab:
    case Tool3d::SculptSmooth:
    case Tool3d::SculptInflate:
    case Tool3d::SculptFlatten:
    case Tool3d::SculptCrease:
    case Tool3d::SculptPinch:
    case Tool3d::SculptClay:
    case Tool3d::SculptScrape:
        return true;
    default:
        return false;
    }
}

void Tool3dCompartment::setContext(int selectedCount, bool inFaceMode, bool inSculptMode) {
    selectedCount_ = qMax(0, selectedCount);
    inFaceMode_ = inFaceMode;
    inSculptMode_ = inSculptMode;
    updateContextStates();
}

void Tool3dCompartment::updateButtonStates() {
    for (const auto &entry : toolButtons_) {
        bool active = (entry.tool == activeTool_);
        entry.button->setProperty("active", active);
        entry.button->style()->unpolish(entry.button);
        entry.button->style()->polish(entry.button);
    }
}

void Tool3dCompartment::emitPrimitive(Primitive3dKind primitive) {
    emit primitiveRequested(primitive);
}

void Tool3dCompartment::emitBoolean(Boolean3dOp op) {
    emit booleanRequested(op);
}

void Tool3dCompartment::updateContextStates() {
    const bool hasSelection = selectedCount_ >= 1;
    const bool multiSelection = selectedCount_ >= 2;
    const bool singleSelection = selectedCount_ == 1;

    // ── Mode-based group visibility ──
    // No object: CREATE only
    // Object mode (has selection): CREATE + EDIT(object) + BOOLEAN + SCULPT entry
    // Face mode: EDIT(face) only
    // Sculpt mode: SCULPT tools + params only
    const bool showCreate = !inFaceMode_ && !inSculptMode_;
    const bool showEditObject = !inFaceMode_ && !inSculptMode_ && hasSelection;
    const bool showEditFace = inFaceMode_ && !inSculptMode_;
    const bool showEdit = showEditObject || showEditFace;
    const bool showBoolean = !inFaceMode_ && !inSculptMode_ && multiSelection;
    const bool showSculpt = inSculptMode_;

    if (createGroup_) createGroup_->setVisible(showCreate);
    if (editGroup_) editGroup_->setVisible(showEdit);
    if (editObjectGroup_) editObjectGroup_->setVisible(showEditObject);
    if (editObjectFaceDivider_) editObjectFaceDivider_->setVisible(showEditObject && showEditFace);
    if (editFaceGroup_) editFaceGroup_->setVisible(showEditFace);
    if (booleanGroup_) booleanGroup_->setVisible(showBoolean);
    if (sculptGroup_) sculptGroup_->setVisible(showSculpt);
    if (createEditDivider_) createEditDivider_->setVisible(showCreate && showEdit);
    if (editBooleanDivider_) editBooleanDivider_->setVisible(showEdit && showBoolean);
    if (booleanSculptDivider_) booleanSculptDivider_->setVisible((showBoolean || showEdit) && showSculpt);

    // Show sculpt parameters when in sculpt mode or a sculpt tool is active
    if (sculptParamsGroup_) {
        sculptParamsGroup_->setVisible(inSculptMode_ || isSculptTool());
    }

    if (primitiveButton_) {
        primitiveButton_->setEnabled(!inFaceMode_);
    }
    if (booleanButton_) {
        booleanButton_->setEnabled(!inFaceMode_ && multiSelection);
        booleanButton_->setToolTip((!inFaceMode_ && multiSelection)
            ? QStringLiteral("Boolean Operations")
            : (inFaceMode_
                ? QStringLiteral("Exit Face Mode to use Boolean operations")
                : QStringLiteral("Boolean Operations (requires 2+ selected objects)")));
    }

    bool activeToolStillValid = false;

    for (const auto &entry : toolButtons_) {
        bool enabled = true;
        QString baseTooltip;
        QString lockReason;
        switch (entry.tool) {
        case Tool3d::Select:
            baseTooltip = QStringLiteral("Select Object (V)");
            enabled = !inFaceMode_;
            if (!enabled) {
                lockReason = QStringLiteral("Exit Face Mode to use object selection");
            }
            break;
        case Tool3d::Move:
            baseTooltip = QStringLiteral("Move (G)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::Rotate:
            baseTooltip = QStringLiteral("Rotate (R)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::Scale:
            baseTooltip = QStringLiteral("Scale (S)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::FaceSelect:
            baseTooltip = inFaceMode_
                ? QStringLiteral("Select Face (F)")
                : QStringLiteral("Enter Face Mode (F)");
            enabled = inFaceMode_ || singleSelection;
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        case Tool3d::Extrude:
            baseTooltip = QStringLiteral("Extrude Face (E)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::Inset:
            baseTooltip = QStringLiteral("Inset Face (I)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::LoopCut:
            baseTooltip = QStringLiteral("Loop Cut (Ctrl+R)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::Knife:
            baseTooltip = QStringLiteral("Subdivide (K)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::VertexSelect:
            baseTooltip = QStringLiteral("Select Vertex (4)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::EdgeSelect:
            baseTooltip = QStringLiteral("Select Edge (2)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::Bevel:
            baseTooltip = QStringLiteral("Bevel (B)");
            enabled = inFaceMode_;
            if (!enabled) {
                lockReason = singleSelection
                    ? QStringLiteral("Enter Face Mode first (press F)")
                    : QStringLiteral("Select exactly 1 object, then enter Face Mode (F)");
            }
            break;
        case Tool3d::SculptGrab:
        case Tool3d::SculptSmooth:
        case Tool3d::SculptInflate:
        case Tool3d::SculptFlatten:
        case Tool3d::SculptCrease:
        case Tool3d::SculptPinch:
        case Tool3d::SculptClay:
        case Tool3d::SculptScrape:
            baseTooltip = entry.button->toolTip();
            enabled = inSculptMode_;
            if (!enabled) {
                lockReason = QStringLiteral("Enter Sculpt Mode first (Ctrl+Tab)");
            }
            break;
        }
        entry.button->setEnabled(enabled);
        entry.button->setToolTip(!enabled && !lockReason.isEmpty() ? lockReason : baseTooltip);
        if (entry.tool == activeTool_ && enabled) {
            activeToolStillValid = true;
        }
    }

    if (!activeToolStillValid) {
        setActiveTool(inFaceMode_ ? Tool3d::FaceSelect : Tool3d::Select);
    }
}

// ============================================================================
// Sculpt Slider Sync (from canvas bracket keys / external changes)
// ============================================================================

void Tool3dCompartment::setSculptBrushRadius(float radius) {
    if (!radiusSlider_) return;
    const int val = qBound(radiusSlider_->minimum(), int(radius * 10.0f), radiusSlider_->maximum());
    QSignalBlocker blocker(radiusSlider_);
    radiusSlider_->setValue(val);
    if (radiusValueLabel_)
        radiusValueLabel_->setText(QString::number(radius, 'f', 1));
}

void Tool3dCompartment::setSculptBrushStrength(float strength) {
    if (!strengthSlider_) return;
    const int val = qBound(strengthSlider_->minimum(), int(strength * 100.0f), strengthSlider_->maximum());
    QSignalBlocker blocker(strengthSlider_);
    strengthSlider_->setValue(val);
    if (strengthValueLabel_)
        strengthValueLabel_->setText(QString::number(strength, 'f', 2));
}

} // namespace laserapp
