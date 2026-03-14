// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_dialog.h"


#include "gl_3d_preview.h"
#include "mesh_ops.h"

#include <QSplitter>
#include <QTreeWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QHeaderView>
#include <QScrollArea>

namespace laserapp {

// Helper: create a styled push button.
static QPushButton *makeBtn(const QString &text, const QString &tooltip = {})
{
    auto *btn = new QPushButton(text);
    btn->setMinimumHeight(32);
    if (!tooltip.isEmpty())
        btn->setToolTip(tooltip);
    return btn;
}

// Helper: create a double spin box with range and suffix.
static QDoubleSpinBox *makeSpin(double min, double max, double val,
                                const QString &suffix = QStringLiteral(" mm"))
{
    auto *sb = new QDoubleSpinBox;
    sb->setRange(min, max);
    sb->setValue(val);
    sb->setSuffix(suffix);
    sb->setDecimals(2);
    sb->setSingleStep(1.0);
    return sb;
}

void Design3dDialog::buildUi()
{
    setWindowTitle(QStringLiteral("3D Design — AxisGlam"));
    setWindowFlags(Qt::Window);
    setMinimumSize(900, 600);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(6, 6, 6, 6);

    splitter_ = new QSplitter(Qt::Horizontal, this);

    // ════════════════════════════════════════════════════════════
    // LEFT SIDE — 3D Preview
    // ════════════════════════════════════════════════════════════
    auto *leftWidget = new QWidget;
    auto *leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    preview3d_ = new Gl3DPreviewWidget(leftWidget);
    preview3d_->setMinimumSize(400, 300);
    leftLayout->addWidget(preview3d_, 1);

    auto *hintLabel = new QLabel(QStringLiteral("LMB: orbit • Scroll: zoom"));
    hintLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
    leftLayout->addWidget(hintLabel);

    splitter_->addWidget(leftWidget);

    // ════════════════════════════════════════════════════════════
    // RIGHT SIDE — Tabs (Objects, Create, Boolean, Export)
    // ════════════════════════════════════════════════════════════
    auto *rightWidget = new QWidget;
    auto *rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    rightTabs_ = new QTabWidget;
    rightLayout->addWidget(rightTabs_);

    // ── Tab 1: Scene ─────────────────────────────────────────
    auto *sceneTab = new QWidget;
    auto *sceneLayout = new QVBoxLayout(sceneTab);

    // Object tree
    objectTree_ = new QTreeWidget;
    objectTree_->setHeaderLabels({QStringLiteral("Object"), QStringLiteral("Type")});
    objectTree_->setSelectionMode(QTreeWidget::ExtendedSelection);
    objectTree_->header()->setStretchLastSection(true);
    objectTree_->setRootIsDecorated(false);
    objectTree_->setAlternatingRowColors(true);
    sceneLayout->addWidget(objectTree_, 1);

    // Object actions
    auto *objBtnLayout = new QHBoxLayout;
    auto *btnDuplicate = makeBtn(QStringLiteral("Duplicate"));
    auto *btnDelete = makeBtn(QStringLiteral("Delete"));
    btnDelete->setStyleSheet(QStringLiteral("color: #ff6b6b;"));
    objBtnLayout->addWidget(btnDuplicate);
    objBtnLayout->addWidget(btnDelete);
    sceneLayout->addLayout(objBtnLayout);

    // Transform group
    auto *txGroup = new QGroupBox(QStringLiteral("Transform"));
    auto *txForm = new QFormLayout(txGroup);

    posX_ = makeSpin(-1000, 1000, 0);
    posY_ = makeSpin(-1000, 1000, 0);
    posZ_ = makeSpin(-1000, 1000, 0);
    auto *posRow = new QHBoxLayout;
    posRow->addWidget(new QLabel(QStringLiteral("X"))); posRow->addWidget(posX_);
    posRow->addWidget(new QLabel(QStringLiteral("Y"))); posRow->addWidget(posY_);
    posRow->addWidget(new QLabel(QStringLiteral("Z"))); posRow->addWidget(posZ_);
    txForm->addRow(QStringLiteral("Position"), posRow);

    rotX_ = makeSpin(-360, 360, 0, QStringLiteral("°"));
    rotY_ = makeSpin(-360, 360, 0, QStringLiteral("°"));
    rotZ_ = makeSpin(-360, 360, 0, QStringLiteral("°"));
    auto *rotRow = new QHBoxLayout;
    rotRow->addWidget(new QLabel(QStringLiteral("X"))); rotRow->addWidget(rotX_);
    rotRow->addWidget(new QLabel(QStringLiteral("Y"))); rotRow->addWidget(rotY_);
    rotRow->addWidget(new QLabel(QStringLiteral("Z"))); rotRow->addWidget(rotZ_);
    txForm->addRow(QStringLiteral("Rotation"), rotRow);

    sclX_ = makeSpin(0.01, 100, 1, QStringLiteral("x"));
    sclY_ = makeSpin(0.01, 100, 1, QStringLiteral("x"));
    sclZ_ = makeSpin(0.01, 100, 1, QStringLiteral("x"));
    auto *sclRow = new QHBoxLayout;
    sclRow->addWidget(new QLabel(QStringLiteral("X"))); sclRow->addWidget(sclX_);
    sclRow->addWidget(new QLabel(QStringLiteral("Y"))); sclRow->addWidget(sclY_);
    sclRow->addWidget(new QLabel(QStringLiteral("Z"))); sclRow->addWidget(sclZ_);
    txForm->addRow(QStringLiteral("Scale"), sclRow);

    sceneLayout->addWidget(txGroup);

    // Info label
    infoLabel_ = new QLabel;
    infoLabel_->setWordWrap(true);
    infoLabel_->setStyleSheet(QStringLiteral("color: #aaa; font-size: 11px;"));
    sceneLayout->addWidget(infoLabel_);

    rightTabs_->addTab(sceneTab, QStringLiteral("Scene"));

    // ── Tab 2: Create ────────────────────────────────────────
    auto *createScroll = new QScrollArea;
    createScroll->setWidgetResizable(true);
    auto *createTab = new QWidget;
    auto *createLayout = new QVBoxLayout(createTab);

    // Primitive type selector
    primTypeCombo_ = new QComboBox;
    primTypeCombo_->addItems({QStringLiteral("Box"), QStringLiteral("Cylinder"),
                              QStringLiteral("Sphere"), QStringLiteral("Cone"),
                              QStringLiteral("Torus")});
    createLayout->addWidget(primTypeCombo_);

    // Primitive parameters
    auto *paramGroup = new QGroupBox(QStringLiteral("Parameters"));
    auto *paramForm = new QFormLayout(paramGroup);

    primParamA_ = makeSpin(0.1, 500, 20);
    primParamB_ = makeSpin(0.1, 500, 20);
    primParamC_ = makeSpin(0.0, 500, 20);
    primSegments_ = new QSpinBox;
    primSegments_->setRange(6, 128);
    primSegments_->setValue(32);

    primLabelA_ = new QLabel(QStringLiteral("Width"));
    primLabelB_ = new QLabel(QStringLiteral("Depth"));
    primLabelC_ = new QLabel(QStringLiteral("Height"));

    paramForm->addRow(primLabelA_, primParamA_);
    paramForm->addRow(primLabelB_, primParamB_);
    paramForm->addRow(primLabelC_, primParamC_);
    paramForm->addRow(QStringLiteral("Segments"), primSegments_);
    createLayout->addWidget(paramGroup);

    auto *btnAddPrimitive = makeBtn(QStringLiteral("+ Add Primitive"));
    btnAddPrimitive->setStyleSheet(QStringLiteral(
        "QPushButton { background: #2d7d46; color: white; font-weight: bold; "
        "border-radius: 4px; padding: 8px; }"));
    createLayout->addWidget(btnAddPrimitive);

    auto *btnImport = makeBtn(QStringLiteral("Import STL / OBJ..."));
    createLayout->addWidget(btnImport);

    createLayout->addStretch(1);
    createScroll->setWidget(createTab);
    rightTabs_->addTab(createScroll, QStringLiteral("Create"));

    // ── Tab 3: Boolean ───────────────────────────────────────
    auto *boolTab = new QWidget;
    auto *boolLayout = new QVBoxLayout(boolTab);

    auto *boolInfo = new QLabel(QStringLiteral(
        "Select exactly 2 objects in the Scene tab,\n"
        "then apply a boolean operation.\n\n"
        "The first selected object is A,\n"
        "the second is B."));
    boolInfo->setWordWrap(true);
    boolInfo->setStyleSheet(QStringLiteral("color: #aaa; font-size: 12px; margin-bottom: 12px;"));
    boolLayout->addWidget(boolInfo);

    auto *btnUnion = makeBtn(QStringLiteral("Union (A + B)"));
    btnUnion->setToolTip(QStringLiteral("Combine two objects into one"));
    auto *btnDiff = makeBtn(QStringLiteral("Difference (A − B)"));
    btnDiff->setToolTip(QStringLiteral("Subtract B from A"));
    auto *btnIntersect = makeBtn(QStringLiteral("Intersection (A ∩ B)"));
    btnIntersect->setToolTip(QStringLiteral("Keep only the overlapping region"));

    boolLayout->addWidget(btnUnion);
    boolLayout->addWidget(btnDiff);
    boolLayout->addWidget(btnIntersect);
    boolLayout->addStretch(1);

    auto *csgLabel = new QLabel;
    if (mesh_ops::isManifoldAvailable())
        csgLabel->setText(QStringLiteral("✓ Manifold CSG engine available"));
    else
        csgLabel->setText(QStringLiteral("⚠ Manifold not available — booleans disabled"));
    csgLabel->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
    boolLayout->addWidget(csgLabel);

    rightTabs_->addTab(boolTab, QStringLiteral("Boolean"));

    // ── Tab 4: Export ────────────────────────────────────────
    auto *exportTab = new QWidget;
    auto *exportLayout = new QVBoxLayout(exportTab);

    auto *btnExportStl = makeBtn(QStringLiteral("Export as STL..."));
    btnExportStl->setStyleSheet(QStringLiteral(
        "QPushButton { background: #2b6cb0; color: white; font-weight: bold; "
        "border-radius: 4px; padding: 8px; }"));
    exportLayout->addWidget(btnExportStl);

    auto *btnSendPrinter = makeBtn(QStringLiteral("Send to 3D Printer..."));
    btnSendPrinter->setStyleSheet(QStringLiteral(
        "QPushButton { background: #805ad5; color: white; font-weight: bold; "
        "border-radius: 4px; padding: 8px; }"));
    exportLayout->addWidget(btnSendPrinter);

    exportLayout->addStretch(1);
    rightTabs_->addTab(exportTab, QStringLiteral("Export"));

    // ── Splitter setup ───────────────────────────────────────
    splitter_->addWidget(rightWidget);
    splitter_->setStretchFactor(0, 3); // preview gets 60%
    splitter_->setStretchFactor(1, 2); // controls get 40%
    rootLayout->addWidget(splitter_);

    // ════════════════════════════════════════════════════════════
    // Connections
    // ════════════════════════════════════════════════════════════

    // Primitive combo → update labels
    connect(primTypeCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
        switch (idx) {
        case 0: // Box
            primLabelA_->setText(QStringLiteral("Width"));
            primLabelB_->setText(QStringLiteral("Depth"));
            primLabelC_->setText(QStringLiteral("Height"));
            primLabelC_->setVisible(true); primParamC_->setVisible(true);
            break;
        case 1: // Cylinder
            primLabelA_->setText(QStringLiteral("Height"));
            primLabelB_->setText(QStringLiteral("Radius"));
            primLabelC_->setVisible(false); primParamC_->setVisible(false);
            break;
        case 2: // Sphere
            primLabelA_->setText(QStringLiteral("Radius"));
            primLabelB_->setVisible(false); primParamB_->setVisible(false);
            primLabelC_->setVisible(false); primParamC_->setVisible(false);
            break;
        case 3: // Cone
            primLabelA_->setText(QStringLiteral("Height"));
            primLabelB_->setText(QStringLiteral("Bottom Radius"));
            primLabelC_->setText(QStringLiteral("Top Radius"));
            primLabelB_->setVisible(true); primParamB_->setVisible(true);
            primLabelC_->setVisible(true); primParamC_->setVisible(true);
            break;
        case 4: // Torus
            primLabelA_->setText(QStringLiteral("Major Radius"));
            primLabelB_->setText(QStringLiteral("Minor Radius"));
            primLabelB_->setVisible(true); primParamB_->setVisible(true);
            primLabelC_->setVisible(false); primParamC_->setVisible(false);
            break;
        }
    });

    // Add primitive button
    connect(btnAddPrimitive, &QPushButton::clicked, this, [this]() {
        switch (primTypeCombo_->currentIndex()) {
        case 0: addBox(); break;
        case 1: addCylinder(); break;
        case 2: addSphere(); break;
        case 3: addCone(); break;
        case 4: addTorus(); break;
        }
    });

    connect(btnImport, &QPushButton::clicked, this, &Design3dDialog::importMesh);
    connect(btnDelete, &QPushButton::clicked, this, &Design3dDialog::deleteSelected);
    connect(btnDuplicate, &QPushButton::clicked, this, &Design3dDialog::duplicateSelected);

    // Booleans
    connect(btnUnion, &QPushButton::clicked, this, &Design3dDialog::boolUnion);
    connect(btnDiff, &QPushButton::clicked, this, &Design3dDialog::boolDifference);
    connect(btnIntersect, &QPushButton::clicked, this, &Design3dDialog::boolIntersection);

    // Export
    connect(btnExportStl, &QPushButton::clicked, this, &Design3dDialog::exportStl);
    connect(btnSendPrinter, &QPushButton::clicked, this, &Design3dDialog::sendToPrinter);

    // Selection
    connect(objectTree_, &QTreeWidget::itemSelectionChanged,
            this, &Design3dDialog::onSelectionChanged);

    // Transform spin boxes
    auto connectTransform = [this](QDoubleSpinBox *sb) {
        connect(sb, &QDoubleSpinBox::valueChanged,
                this, &Design3dDialog::onTransformChanged);
    };
    connectTransform(posX_); connectTransform(posY_); connectTransform(posZ_);
    connectTransform(rotX_); connectTransform(rotY_); connectTransform(rotZ_);
    connectTransform(sclX_); connectTransform(sclY_); connectTransform(sclZ_);

    // Apply dark theme
    setStyleSheet(QStringLiteral(
        "QDialog { background: #1e1e2e; color: #cdd6f4; }"
        "QGroupBox { border: 1px solid #45475a; border-radius: 4px; margin-top: 8px; "
        "            padding-top: 16px; font-weight: bold; color: #cdd6f4; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; }"
        "QTabWidget::pane { border: 1px solid #45475a; background: #1e1e2e; }"
        "QTabBar::tab { background: #313244; color: #cdd6f4; padding: 6px 14px; "
        "              border: 1px solid #45475a; border-bottom: none; border-top-left-radius: 4px; "
        "              border-top-right-radius: 4px; margin-right: 2px; }"
        "QTabBar::tab:selected { background: #1e1e2e; }"
        "QTreeWidget { background: #181825; color: #cdd6f4; border: 1px solid #45475a; "
        "              alternate-background-color: #1e1e2e; }"
        "QTreeWidget::item:selected { background: #45475a; }"
        "QDoubleSpinBox, QSpinBox, QComboBox { background: #313244; color: #cdd6f4; "
        "              border: 1px solid #45475a; border-radius: 3px; padding: 3px; }"
        "QPushButton { background: #313244; color: #cdd6f4; border: 1px solid #45475a; "
        "              border-radius: 4px; padding: 6px 12px; }"
        "QPushButton:hover { background: #45475a; }"
        "QScrollArea { border: none; }"
        "QLabel { color: #cdd6f4; }"));

    // Trigger initial label state
    emit primTypeCombo_->currentIndexChanged(0);
}

} // namespace laserapp

