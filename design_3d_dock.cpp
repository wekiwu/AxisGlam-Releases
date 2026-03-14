// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_dock.h"
#include "design_3d_timeline_helpers.h"
#include "design_3d_timeline_widget.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "mesh_ops.h"
#include "mesh_import.h"
#include "primitive_params_dialog.h"
#include "extrude_ops.h"
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QComboBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QMatrix4x4>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QTextEdit>
#include <QTextStream>
#include <QDataStream>
#include <QSpinBox>

namespace laserapp {

static QVector3D meshLocalExtents(const TriangleMesh &mesh) {
    if (mesh.vertices.isEmpty()) return QVector3D(1.0f, 1.0f, 1.0f);

    QVector3D mn(1e9f, 1e9f, 1e9f);
    QVector3D mx(-1e9f, -1e9f, -1e9f);
    for (const auto &v : mesh.vertices) {
        mn.setX(qMin(mn.x(), v.x()));
        mn.setY(qMin(mn.y(), v.y()));
        mn.setZ(qMin(mn.z(), v.z()));
        mx.setX(qMax(mx.x(), v.x()));
        mx.setY(qMax(mx.y(), v.y()));
        mx.setZ(qMax(mx.z(), v.z()));
    }

    QVector3D ext = mx - mn;
    ext.setX(qMax(ext.x(), 1e-6f));
    ext.setY(qMax(ext.y(), 1e-6f));
    ext.setZ(qMax(ext.z(), 1e-6f));
    return ext;
}

static bool isReplayableTimelineFeature(const QString &kind) {
    return kind == QStringLiteral("create")
        || kind == QStringLiteral("transform");
}

static QVector<int> explicitReplayableDependenciesForObject(const Scene3dDocument *scene, int objectId) {
    QVector<int> deps;
    if (!scene || objectId < 0) return deps;
    const auto &features = scene->features();
    for (int i = features.size() - 1; i >= 0; --i) {
        const auto &feature = features[i];
        if (feature.objectId != objectId) continue;
        if (!isReplayableTimelineFeature(feature.kind)) continue;
        if (feature.featureId < 0) continue;
        deps.append(feature.featureId);
        break;
    }
    return deps;
}

static int featureObjectIndex(const Scene3dDocument *scene, const SceneFeature3d &feature) {
    if (!scene) return -1;
    if (feature.objectId < 0) return -1;
    return scene->indexForObjectId(feature.objectId);
}

Design3dDock::Design3dDock(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("Design3dToolsDock"));
    buildUi();
}

Design3dDock::~Design3dDock() = default;

void Design3dDock::setScene(Scene3dDocument *scene) {
    scene_ = scene;
    if (scene_) {
        scene_->ensureDefaultSketchPlanes();
    }
    applyTimelineToScene();
    refreshObjectTree();
    updateTransformUi();
    refreshTimelineUi();
    syncSceneSectionForContext();
}

void Design3dDock::setCanvas(Canvas3dWidget *canvas) {
    if (canvas_ == canvas) return;
    if (canvas_) disconnect(canvas_, nullptr, this, nullptr);
    canvas_ = canvas;
    if (!canvas_) return;

    connect(canvas_, &Canvas3dWidget::selectionChanged, this, [this](const QList<int> &) {
        refreshSketchUi();
        updateTransformUi();
        syncSceneSectionForContext();
    });

    connect(canvas_, &Canvas3dWidget::sceneModified, this, [this]() {
        refreshSketchUi();
        refreshTimelineUi();
        updateTransformUi();
    });

    connect(canvas_, &Canvas3dWidget::statusMessage, this, [this](const QString &msg) {
        if (statusLabel_) {
            statusLabel_->setText(msg);
            // Auto-clear after 4 seconds
            QTimer::singleShot(4000, statusLabel_, [label = statusLabel_]() {
                if (label) label->clear();
            });
        }
    });

    refreshSketchUi();
}

void Design3dDock::buildUi() {
    auto *container = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(container);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    tabs_ = new QTabWidget(container);

    // ── Tab 1: Scene (Object Tree) ──
    {
        auto *sceneTab = new QWidget();
        auto *sceneLayout = new QVBoxLayout(sceneTab);
        sceneLayout->setContentsMargins(4, 4, 4, 4);

        sceneSectionsTabs_ = new QTabWidget(sceneTab);
        sceneSectionsTabs_->setObjectName(QStringLiteral("Design3dSceneSectionsTabs"));
        sceneSectionsTabs_->setTabPosition(QTabWidget::North);

        auto *objectPage = new QWidget(sceneSectionsTabs_);
        auto *objectLayout = new QVBoxLayout(objectPage);
        objectLayout->setContentsMargins(4, 4, 4, 4);
        objectLayout->setSpacing(6);

        objectTree_ = new QTreeWidget(objectPage);
        objectTree_->setHeaderLabels({QStringLiteral("Object"), QStringLiteral("Type"), QStringLiteral("\xF0\x9F\x91\x81")});
        objectTree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        objectTree_->setRootIsDecorated(false);
        objectTree_->setColumnWidth(2, 30);
        connect(objectTree_, &QTreeWidget::itemSelectionChanged, this, &Design3dDock::onTreeSelectionChanged);
        connect(objectTree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
            if (!scene_) return;
            const int idx = item->data(0, Qt::UserRole).toInt();
            if (idx < 0 || idx >= scene_->objectCount()) return;
            if (column == 0) {
                scene_->object(idx).name = item->text(0);
                emit sceneModified();
            } else if (column == 2) {
                // Visibility toggle via checkbox
                const bool visible = (item->checkState(2) == Qt::Checked);
                scene_->object(idx).visible = visible;
                if (!visible)
                    item->setForeground(0, QColor(90, 90, 100));
                else
                    item->setForeground(0, QColor(210, 215, 225));
                if (canvas_) canvas_->rebuildFromScene();
                emit sceneModified();
            }
        });
        objectLayout->addWidget(objectTree_, 1);

        auto *btnRow = new QHBoxLayout();
        auto *delBtn = new QPushButton(QStringLiteral("Delete"));
        auto *dupBtn = new QPushButton(QStringLiteral("Duplicate"));
        auto *exportBtn = new QPushButton(QStringLiteral("Export STL"));
        exportBtn->setToolTip(QStringLiteral("Export selected object as binary STL file"));
        connect(delBtn, &QPushButton::clicked, this, &Design3dDock::deleteSelected);
        connect(dupBtn, &QPushButton::clicked, this, &Design3dDock::duplicateSelected);
        connect(exportBtn, &QPushButton::clicked, this, [this]() {
            exportSelectedAsStl();
        });
        btnRow->addWidget(delBtn);
        btnRow->addWidget(dupBtn);
        btnRow->addWidget(exportBtn);
        btnRow->addStretch();
        objectLayout->addLayout(btnRow);

        // Transform section
        auto *txGroup = new QGroupBox(QStringLiteral("Transform"));
        auto *txForm = new QFormLayout(txGroup);

        auto makeSpin = [](double mn, double mx, double val, int dec = 2) {
            auto *s = new QDoubleSpinBox();
            s->setRange(mn, mx);
            s->setDecimals(dec);
            s->setValue(val);
            s->setSingleStep(1.0);
            return s;
        };

        auto makeAxisLabel = [](const QString &axis, const QColor &color) {
            auto *lbl = new QLabel(axis);
            lbl->setStyleSheet(QStringLiteral(
                "QLabel { color: %1; font-weight: bold; font-size: 11px; min-width: 12px; }"
            ).arg(color.name()));
            lbl->setAlignment(Qt::AlignCenter);
            return lbl;
        };

        const QColor axisRed(220, 80, 80);
        const QColor axisGreen(80, 200, 80);
        const QColor axisBlue(90, 140, 245);

        auto *posRow = new QHBoxLayout();
        posX_ = makeSpin(-9999, 9999, 0);
        posY_ = makeSpin(-9999, 9999, 0);
        posZ_ = makeSpin(-9999, 9999, 0);
        posRow->addWidget(makeAxisLabel(QStringLiteral("X"), axisRed));
        posRow->addWidget(posX_);
        posRow->addWidget(makeAxisLabel(QStringLiteral("Y"), axisGreen));
        posRow->addWidget(posY_);
        posRow->addWidget(makeAxisLabel(QStringLiteral("Z"), axisBlue));
        posRow->addWidget(posZ_);
        txForm->addRow(QStringLiteral("Position"), posRow);

        auto *rotRow = new QHBoxLayout();
        rotX_ = makeSpin(-360, 360, 0, 1);
        rotY_ = makeSpin(-360, 360, 0, 1);
        rotZ_ = makeSpin(-360, 360, 0, 1);
        rotRow->addWidget(makeAxisLabel(QStringLiteral("X"), axisRed));
        rotRow->addWidget(rotX_);
        rotRow->addWidget(makeAxisLabel(QStringLiteral("Y"), axisGreen));
        rotRow->addWidget(rotY_);
        rotRow->addWidget(makeAxisLabel(QStringLiteral("Z"), axisBlue));
        rotRow->addWidget(rotZ_);
        txForm->addRow(QStringLiteral("Rotation"), rotRow);

        auto *sclRow = new QHBoxLayout();
        sclX_ = makeSpin(0.01, 100, 1, 3);
        sclY_ = makeSpin(0.01, 100, 1, 3);
        sclZ_ = makeSpin(0.01, 100, 1, 3);
        sclRow->addWidget(makeAxisLabel(QStringLiteral("X"), axisRed));
        sclRow->addWidget(sclX_);
        sclRow->addWidget(makeAxisLabel(QStringLiteral("Y"), axisGreen));
        sclRow->addWidget(sclY_);
        sclRow->addWidget(makeAxisLabel(QStringLiteral("Z"), axisBlue));
        sclRow->addWidget(sclZ_);
        txForm->addRow(QStringLiteral("Scale"), sclRow);

        auto *sizeRow = new QHBoxLayout();
        sizeX_ = makeSpin(0.01, 99999, 1, 3);
        sizeY_ = makeSpin(0.01, 99999, 1, 3);
        sizeZ_ = makeSpin(0.01, 99999, 1, 3);
        sizeRow->addWidget(makeAxisLabel(QStringLiteral("X"), axisRed));
        sizeRow->addWidget(sizeX_);
        sizeRow->addWidget(makeAxisLabel(QStringLiteral("Y"), axisGreen));
        sizeRow->addWidget(sizeY_);
        sizeRow->addWidget(makeAxisLabel(QStringLiteral("Z"), axisBlue));
        sizeRow->addWidget(sizeZ_);
        txForm->addRow(QStringLiteral("Size (mm)"), sizeRow);

        stressPreset_ = new QComboBox(txGroup);
        stressPreset_->addItem(QStringLiteral("Acrylic"));
        stressPreset_->addItem(QStringLiteral("Aluminum"));
        stressPreset_->addItem(QStringLiteral("Steel"));
        connect(stressPreset_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &Design3dDock::onStressPresetChanged);
        txForm->addRow(QStringLiteral("Stress Material"), stressPreset_);

        infillPercent_ = new QSpinBox(txGroup);
        infillPercent_->setRange(0, 100);
        infillPercent_->setSingleStep(5);
        infillPercent_->setSuffix(QStringLiteral(" %"));
        infillPercent_->setValue(20);
        connect(infillPercent_, qOverload<int>(&QSpinBox::valueChanged),
            this, &Design3dDock::onInfillPercentChanged);
        txForm->addRow(QStringLiteral("Infill"), infillPercent_);

        infillPattern_ = new QComboBox(txGroup);
        infillPattern_->addItem(QStringLiteral("Grid"));
        infillPattern_->addItem(QStringLiteral("Triangles"));
        infillPattern_->addItem(QStringLiteral("Gyroid-like"));
        connect(infillPattern_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &Design3dDock::onInfillPatternChanged);
        txForm->addRow(QStringLiteral("Pattern"), infillPattern_);

        for (auto *s : {posX_, posY_, posZ_, rotX_, rotY_, rotZ_, sclX_, sclY_, sclZ_, sizeX_, sizeY_, sizeZ_}) {
            connect(s, &QDoubleSpinBox::valueChanged, this, &Design3dDock::onTransformChanged);
        }

        // Apply Transform button — bakes position/rotation/scale into vertices
        auto *applyTxBtn = new QPushButton(QStringLiteral("Apply Transform"));
        applyTxBtn->setToolTip(QStringLiteral("Bake position, rotation, and scale into mesh vertices and reset transform to identity"));
        applyTxBtn->setStyleSheet(QStringLiteral(
            "QPushButton { padding: 3px 10px; font-size: 10px; }"));
        connect(applyTxBtn, &QPushButton::clicked, this, [this]() {
            const int idx = selectedIndex();
            if (!scene_ || idx < 0 || idx >= scene_->objectCount()) return;
            auto &obj = scene_->object(idx);
            // Bake current transform into originalMesh
            applyTransformToObject(obj);
            obj.originalMesh = obj.transformedMesh;
            obj.position = QVector3D(0, 0, 0);
            obj.rotation = QVector3D(0, 0, 0);
            obj.scaleFactors = QVector3D(1, 1, 1);
            applyTransformToObject(obj);
            updateTransformUi();
            if (canvas_) canvas_->rebuildFromScene();
            emit sceneModified();
        });
        txForm->addRow(applyTxBtn);

        objectLayout->addWidget(txGroup);

        // ── Modeling group ──
        auto *modelGroup = new QGroupBox(QStringLiteral("Modeling"), objectPage);
        auto *modelForm = new QFormLayout(modelGroup);
        modelForm->setContentsMargins(6, 6, 6, 6);
        modelForm->setSpacing(4);

        subdivisionLevel_ = new QSpinBox(modelGroup);
        subdivisionLevel_->setRange(0, 5);
        subdivisionLevel_->setValue(0);
        subdivisionLevel_->setToolTip(QStringLiteral("Loop subdivision level (0 = none)"));
        connect(subdivisionLevel_, qOverload<int>(&QSpinBox::valueChanged),
            this, &Design3dDock::onSubdivisionLevelChanged);
        modelForm->addRow(QStringLiteral("Subdivision"), subdivisionLevel_);

        smoothShading_ = new QCheckBox(QStringLiteral("Smooth Shading"), modelGroup);
        connect(smoothShading_, &QCheckBox::toggled,
            this, &Design3dDock::onSmoothShadingChanged);
        modelForm->addRow(smoothShading_);

        matcapPreset_ = new QComboBox(modelGroup);
        matcapPreset_->addItem(QStringLiteral("Clay"));
        matcapPreset_->addItem(QStringLiteral("Silver"));
        matcapPreset_->addItem(QStringLiteral("Gold"));
        matcapPreset_->addItem(QStringLiteral("Jade"));
        matcapPreset_->addItem(QStringLiteral("Red Wax"));
        matcapPreset_->addItem(QStringLiteral("Blue Metal"));
        matcapPreset_->addItem(QStringLiteral("Pearl"));
        matcapPreset_->addItem(QStringLiteral("Dark Steel"));
        matcapPreset_->addItem(QStringLiteral("Copper"));
        matcapPreset_->addItem(QStringLiteral("Matte White"));
        connect(matcapPreset_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &Design3dDock::onMatcapPresetChanged);
        modelForm->addRow(QStringLiteral("Matcap"), matcapPreset_);

        auto *noiseBtn = new QPushButton(QStringLiteral("Noise Displacement…"), modelGroup);
        noiseBtn->setToolTip(QStringLiteral("Apply procedural noise displacement to selected object"));
        connect(noiseBtn, &QPushButton::clicked, this, &Design3dDock::applyNoiseDisplacement);
        modelForm->addRow(noiseBtn);

        auto *sculptBtn = new QPushButton(QStringLiteral("Enter Sculpt Mode"), modelGroup);
        sculptBtn->setToolTip(QStringLiteral("Enter interactive sculpt mode on selected object"));
        connect(sculptBtn, &QPushButton::clicked, this, &Design3dDock::enterSculptMode);
        modelForm->addRow(sculptBtn);

        objectLayout->addWidget(modelGroup);

        // ── Viewport Settings group ──
        auto *viewportGroup = new QGroupBox(QStringLiteral("Viewport"), objectPage);
        auto *viewportForm = new QFormLayout(viewportGroup);
        viewportForm->setContentsMargins(6, 6, 6, 6);
        viewportForm->setSpacing(4);

        auto *gridStepSpin = new QDoubleSpinBox(viewportGroup);
        gridStepSpin->setRange(0.5, 100.0);
        gridStepSpin->setSingleStep(1.0);
        gridStepSpin->setDecimals(1);
        gridStepSpin->setSuffix(QStringLiteral(" mm"));
        gridStepSpin->setValue(5.0);
        gridStepSpin->setToolTip(QStringLiteral("Grid snap step size for 3D transform snapping"));
        connect(gridStepSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double val) {
            if (canvas_) canvas_->setSketchGridSnapStep(val);
        });
        viewportForm->addRow(QStringLiteral("Grid Step"), gridStepSpin);

        auto *fovSlider = new QSpinBox(viewportGroup);
        fovSlider->setRange(10, 120);
        fovSlider->setSingleStep(5);
        fovSlider->setSuffix(QStringLiteral("\xC2\xB0"));
        fovSlider->setValue(45);
        fovSlider->setToolTip(QStringLiteral("Camera field of view (perspective mode)"));
        connect(fovSlider, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
            if (canvas_) canvas_->setCameraFov(float(val));
        });
        viewportForm->addRow(QStringLiteral("FOV"), fovSlider);

        objectLayout->addWidget(viewportGroup);

        objectLayout->addStretch();

        auto *sketchPage = new QWidget(sceneSectionsTabs_);
        auto *sketchLayout = new QVBoxLayout(sketchPage);
        sketchLayout->setContentsMargins(4, 4, 4, 4);
        sketchLayout->setSpacing(6);
        buildSketchUi(sketchLayout, sketchPage);
        sketchLayout->addStretch();

        auto *timelinePage = new QWidget(sceneSectionsTabs_);
        auto *timelinePageLayout = new QVBoxLayout(timelinePage);
        timelinePageLayout->setContentsMargins(4, 4, 4, 4);
        timelinePageLayout->setSpacing(6);

        auto *timelineGroup = new QGroupBox(QStringLiteral("Feature Timeline"), timelinePage);
        auto *timelineLayout = new QVBoxLayout(timelineGroup);
        timelineLayout->setContentsMargins(6, 6, 6, 6);
        timelineLayout->setSpacing(4);

        timelineWidget_ = new Design3dTimelineWidget(timelineGroup);
        connect(timelineWidget_, &Design3dTimelineWidget::featureSuppressionChanged, this, &Design3dDock::onTimelineSuppressionChanged);
        connect(timelineWidget_, &Design3dTimelineWidget::featureLabelChanged, this, &Design3dDock::onTimelineLabelChanged);
        connect(timelineWidget_, &Design3dTimelineWidget::featureActivated, this, &Design3dDock::onTimelineFeatureActivated);
        connect(timelineWidget_, &Design3dTimelineWidget::featureToggleSuppressionRequested, this, [this](int featureIndex) {
                if (!scene_) return; const auto *feature = scene_->feature(featureIndex); if (!feature) return;
                onTimelineSuppressionChanged(featureIndex, !feature->suppressed);
            });
        connect(timelineWidget_, &Design3dTimelineWidget::featureJumpToObjectRequested, this, [this](int featureIndex) {
                if (!scene_) return; const auto *feature = scene_->feature(featureIndex); if (!feature) return;
                const int objectIndex = featureObjectIndex(scene_, *feature);
                if (objectIndex < 0 || objectIndex >= scene_->objectCount()) return;
                scene_->setSelectedIndices({objectIndex}); refreshObjectTree(); showPropertiesTab(); if (canvas_) canvas_->update();
            });
        connect(timelineWidget_, &Design3dTimelineWidget::featureIsolateRequested, this, [this](int featureIndex) {
                if (!scene_) return; const auto *feature = scene_->feature(featureIndex); if (!feature) return;
                const int objectIndex = featureObjectIndex(scene_, *feature);
                if (objectIndex < 0 || objectIndex >= scene_->objectCount()) return;
                int visibleCount = 0; int visibleIndex = -1;
                for (int i = 0; i < scene_->objectCount(); ++i) if (scene_->object(i).visible) { ++visibleCount; visibleIndex = i; }
                const bool clearIsolation = (visibleCount == 1 && visibleIndex == objectIndex);
                for (int i = 0; i < scene_->objectCount(); ++i) scene_->object(i).visible = clearIsolation ? true : (i == objectIndex);
                scene_->setSelectedIndices({objectIndex}); refreshObjectTree(); showPropertiesTab();
                if (canvas_) canvas_->rebuildFromScene(); emit sceneModified();
            });
        connect(timelineWidget_, &Design3dTimelineWidget::featureMoveUpRequested, this, [this](int featureIndex) {
                if (!scene_ || !scene_->moveFeature(featureIndex, featureIndex - 1)) return;
                applyTimelineToScene(); refreshObjectTree(); updateTransformUi(); refreshTimelineUi();
                if (canvas_) canvas_->rebuildFromScene(); emit sceneModified();
            });
        connect(timelineWidget_, &Design3dTimelineWidget::featureMoveDownRequested, this, [this](int featureIndex) {
                if (!scene_ || !scene_->moveFeature(featureIndex, featureIndex + 1)) return;
                applyTimelineToScene(); refreshObjectTree(); updateTransformUi(); refreshTimelineUi();
                if (canvas_) canvas_->rebuildFromScene(); emit sceneModified();
            });
        connect(timelineWidget_, &Design3dTimelineWidget::repairTimelineRequested, this, [this]() {
                if (!scene_ || !scene_->repairFeatureDependencies()) return;
                applyTimelineToScene(); refreshObjectTree(); updateTransformUi(); refreshTimelineUi();
                if (canvas_) canvas_->rebuildFromScene(); emit sceneModified();
            });
        timelineLayout->addWidget(timelineWidget_);

        auto *timelineActions = new QHBoxLayout(); auto *editFeatureBtn = new QPushButton(QStringLiteral("Edit Feature"), timelineGroup);
        connect(editFeatureBtn, &QPushButton::clicked, this, &Design3dDock::onTimelineEditRequested);
        timelineActions->addWidget(editFeatureBtn); timelineActions->addStretch();
        timelineLayout->addLayout(timelineActions);

        timelinePageLayout->addWidget(timelineGroup, 1);

        sceneSectionsTabs_->addTab(objectPage, QStringLiteral("Object"));
        sceneSectionsTabs_->addTab(sketchPage, QStringLiteral("Sketch"));
        sceneSectionsTabs_->addTab(timelinePage, QStringLiteral("Timeline"));
        sceneSectionsTabs_->setCurrentIndex(0);
        sceneLayout->addWidget(sceneSectionsTabs_, 1);

        tabs_->addTab(sceneTab, QStringLiteral("Scene"));
    }

    mainLayout->addWidget(tabs_);
    if (tabs_->tabBar()) tabs_->tabBar()->hide();

    infoLabel_ = new QLabel(container);
    infoLabel_->setObjectName(QStringLiteral("Design3dInfoLabel"));
    infoLabel_->setWordWrap(true);
    mainLayout->addWidget(infoLabel_);

    statusLabel_ = new QLabel(container);
    statusLabel_->setObjectName(QStringLiteral("Design3dStatusLabel"));
    statusLabel_->setWordWrap(true);
    statusLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(100, 200, 255, 0.9); font-size: 11px; padding: 2px 4px; }"));
    mainLayout->addWidget(statusLabel_);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(container);

    // ── Dark Theme Styling ──
    container->setStyleSheet(QStringLiteral(R"(
        QWidget {
            background-color: #1e2028;
            color: #c8ccd4;
            font-size: 11px;
        }
        QTabWidget::pane {
            border: 1px solid #2a2d38;
            border-top: none;
            background: #1e2028;
        }
        QTabBar::tab {
            background: #252830;
            color: #8890a0;
            padding: 5px 10px;
            border: 1px solid #2a2d38;
            border-bottom: none;
            border-top-left-radius: 6px;
            border-top-right-radius: 6px;
            margin-right: 3px;
            min-width: 56px;
        }
        QTabBar::tab:selected {
            background: #1e2028;
            color: #e0e4ec;
            border-bottom: 2px solid #4a90d9;
        }
        QTabBar::tab:hover:!selected {
            background: #2e3140;
            color: #b0b8c8;
        }
        QTreeWidget {
            background: #1a1c24;
            border: 1px solid #2a2d38;
            border-radius: 6px;
            alternate-background-color: #1e2028;
            selection-background-color: rgba(70, 130, 210, 0.35);
            selection-color: #e0e8f0;
        }
        QTreeWidget::item {
            padding: 3px 4px;
            border-bottom: 1px solid #22252e;
        }
        QTreeWidget::item:hover {
            background: rgba(70, 130, 210, 0.15);
        }
        QHeaderView::section {
            background: #252830;
            color: #9aa8c2;
            padding: 4px 8px;
            border: none;
            border-bottom: 1px solid #2a2d38;
            font-weight: 600;
            font-size: 11px;
            text-transform: uppercase;
        }
        QPushButton {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #3a3f50, stop:1 #2e3240);
            color: #c8ccd4;
            border: 1px solid #3a3f50;
            border-radius: 6px;
            padding: 5px 10px;
            font-weight: 500;
        }
        QPushButton:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #4a5068, stop:1 #3a4058);
            border-color: #4a6090;
            color: #e0e8f0;
        }
        QPushButton:pressed {
            background: #2a2e3a;
            border-color: #4a90d9;
        }
        QGroupBox {
            font-weight: 600;
            font-size: 11px;
            color: #9eabbe;
            border: 1px solid #2a2d38;
            border-radius: 8px;
            margin-top: 12px;
            padding-top: 16px;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            padding: 2px 8px;
            background: #252830;
            border-radius: 4px;
            color: #b8c5db;
            font-weight: 700;
        }
        QDoubleSpinBox, QSpinBox {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            border-radius: 4px;
            padding: 2px 5px;
            selection-background-color: rgba(70, 130, 210, 0.4);
        }
        QDoubleSpinBox:focus, QSpinBox:focus {
            border-color: #4a90d9;
        }
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button,
        QSpinBox::up-button, QSpinBox::down-button {
            background: #2e3240;
            border: none;
            width: 14px;
        }
        QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover,
        QSpinBox::up-button:hover, QSpinBox::down-button:hover {
            background: #3a4058;
        }
        QComboBox {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            border-radius: 4px;
            padding: 3px 7px;
        }
        QComboBox:hover {
            border-color: #3a5080;
        }
        QComboBox::drop-down {
            background: #2e3240;
            border: none;
            width: 20px;
        }
        QComboBox QAbstractItemView {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            selection-background-color: rgba(70, 130, 210, 0.35);
        }
        QLabel {
            background: transparent;
            color: #95a3bb;
        }
        QLabel#Design3dInfoLabel {
            color: #a9b6cb;
            font-size: 10px;
            line-height: 1.25em;
            padding: 2px 2px 0px 2px;
        }
        QScrollBar:vertical {
            background: #1a1c24;
            width: 9px;
            border: none;
        }
        QScrollBar::handle:vertical {
            background: #3a3f50;
            border-radius: 5px;
            min-height: 24px;
        }
        QScrollBar::handle:vertical:hover {
            background: #4a5068;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
    )"));
}

void Design3dDock::refreshObjectTree() {
    if (!objectTree_) return;
    objectTree_->blockSignals(true);
    objectTree_->clear();

    if (scene_) {
        for (int i = 0; i < scene_->objectCount(); ++i) {
            const auto &obj = scene_->object(i);
            auto *item = new QTreeWidgetItem(objectTree_);
            item->setText(0, obj.name);
            item->setText(1, obj.primitiveType);
            item->setData(0, Qt::UserRole, i);
            item->setFlags(item->flags() | Qt::ItemIsEditable);
            // Color swatch icon
            QPixmap swatch(12, 12);
            swatch.fill(Qt::transparent);
            QPainter sp(&swatch);
            sp.setRenderHint(QPainter::Antialiasing);
            sp.setPen(Qt::NoPen);
            sp.setBrush(obj.color);
            sp.drawRoundedRect(1, 1, 10, 10, 2, 2);
            sp.end();
            item->setIcon(0, QIcon(swatch));
            // Visibility checkbox in column 2
            item->setCheckState(2, obj.visible ? Qt::Checked : Qt::Unchecked);
            if (!obj.visible)
                item->setForeground(0, QColor(90, 90, 100));
            if (scene_->isSelected(i)) {
                item->setSelected(true);
            }
        }
    }
    objectTree_->blockSignals(false);
    refreshSketchUi();
    updateTransformUi();
    refreshTimelineUi();
}

void Design3dDock::onTreeSelectionChanged() {
    if (!scene_) return;
    QList<int> sel;
    for (auto *item : objectTree_->selectedItems()) {
        sel.append(item->data(0, Qt::UserRole).toInt());
    }
    scene_->setSelectedIndices(sel);
    if (!sel.isEmpty()) {
        showPropertiesTab();
    }
    syncSceneSectionForContext();
    updateTransformUi();
    if (canvas_) canvas_->update();
}

void Design3dDock::syncSceneSectionForContext() {
    if (!sceneSectionsTabs_ || !scene_) return;

    int targetIndex = 0;
    if (scene_->selectedSketchEntityId() >= 0) {
        targetIndex = 1;
    }

    if (sceneSectionsTabs_->currentIndex() != targetIndex) {
        sceneSectionsTabs_->setCurrentIndex(targetIndex);
    }
}

int Design3dDock::selectedIndex() const {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return -1;
    return scene_->selectedIndices().first();
}

QList<int> Design3dDock::selectedIndices() const {
    return scene_ ? scene_->selectedIndices() : QList<int>{};
}

void Design3dDock::refreshTimelineUi() {
    if (!timelineWidget_) return;
    if (!scene_) { timelineWidget_->setFeatures({}); timelineWidget_->setMoveBlockReasons({}, {}); timelineWidget_->setReplayStatuses({}); return; }
    timelineWidget_->setReplayStatuses(scene_->featureReplayStatuses());
    timelineWidget_->setFeatures(scene_->features());
    QHash<int, QString> moveUpReasons;
    QHash<int, QString> moveDownReasons;
    const int featureCount = scene_->features().size();
    for (int i = 0; i < featureCount; ++i) {
        const QString upReason = scene_->featureMoveBlockReason(i, i - 1);
        const QString downReason = scene_->featureMoveBlockReason(i, i + 1);
        if (!upReason.isEmpty()) moveUpReasons.insert(i, upReason);
        if (!downReason.isEmpty()) moveDownReasons.insert(i, downReason);
    }
    timelineWidget_->setMoveBlockReasons(moveUpReasons, moveDownReasons);
}

void Design3dDock::logFeature(const QString &kind, const QString &label, int objectIndex) {
    if (!scene_) return;
    QString detailJson; int objectId = -1;
    QVector<int> dependencyIds;
    if (objectIndex >= 0 && objectIndex < scene_->objectCount()) {
        const auto &obj = scene_->object(objectIndex);
        objectId = obj.objectId;
        if (kind == QStringLiteral("create")) detailJson = design_3d_timeline_helpers::createFeatureDetailJson(obj);
        else if (kind == QStringLiteral("transform")) detailJson = design_3d_timeline_helpers::transformFeatureDetailJson(obj);
        if (isReplayableTimelineFeature(kind)) dependencyIds = explicitReplayableDependenciesForObject(scene_, objectId);
    }

    scene_->addFeature(kind, label, objectIndex, detailJson, objectId, dependencyIds);
    refreshTimelineUi();
}

void Design3dDock::applyTimelineToScene() {
    if (!scene_) return;

    QSet<int> blockedObjectIds;
    const auto replayStatuses = scene_->featureReplayStatuses();
    const auto &features = scene_->features();
    for (int i = 0; i < features.size(); ++i) {
        const auto &feature = features[i];
        const QString replayStatus = replayStatuses.value(i);
        if (replayStatus != QStringLiteral("Active")) {
            if (replayStatus == QStringLiteral("Boundary") && feature.objectId >= 0) {
                blockedObjectIds.insert(feature.objectId);
            }
            continue;
        }

        const int objectIndex = featureObjectIndex(scene_, feature);
        if (objectIndex < 0 || objectIndex >= scene_->objectCount()) continue;
        const int objectId = scene_->objectIdForIndex(objectIndex);
        if (objectId < 0) continue;
        if (blockedObjectIds.contains(objectId)) continue;

        auto &obj = scene_->object(objectIndex);
        if (!design_3d_timeline_helpers::applyFeatureToObject(feature, obj)) {
            blockedObjectIds.insert(objectId);
        }
    }
}

void Design3dDock::onTimelineSuppressionChanged(int featureIndex, bool suppressed) {
    if (!scene_) return;
    if (!scene_->setFeatureSuppressed(featureIndex, suppressed)) return;
    applyTimelineToScene();
    refreshObjectTree();
    updateTransformUi();
    refreshTimelineUi();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::onTimelineLabelChanged(int featureIndex, const QString &label) {
    if (!scene_) return;
    if (!scene_->setFeatureLabel(featureIndex, label)) return;
    refreshTimelineUi();
    emit sceneModified();
}

void Design3dDock::onTimelineFeatureActivated(int featureIndex) {
    if (!scene_) return;

    auto *feature = scene_->feature(featureIndex);
    if (!feature) return;
    const int objectIndex = featureObjectIndex(scene_, *feature);
    if (objectIndex < 0 || objectIndex >= scene_->objectCount()) return;

    auto &obj = scene_->object(objectIndex);
    if (!design_3d_timeline_helpers::editFeatureParameters(this, *feature, obj)) return;

    scene_->setFeatureDetailJson(featureIndex, feature->detailJson);
    applyTimelineToScene();
    refreshObjectTree();
    updateTransformUi();
    refreshTimelineUi();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::onTimelineEditRequested() {
    if (!timelineWidget_) return;
    const int featureIndex = timelineWidget_->selectedFeatureIndex();
    if (featureIndex < 0) return;
    onTimelineFeatureActivated(featureIndex);
}

void Design3dDock::updateTransformUi() {
    blockTransformSignals_ = true;
    int idx = selectedIndex();
    bool hasSelection = (idx >= 0 && scene_ && idx < scene_->objectCount());

    for (auto *s : {posX_, posY_, posZ_, rotX_, rotY_, rotZ_, sclX_, sclY_, sclZ_, sizeX_, sizeY_, sizeZ_}) {
        if (s) s->setEnabled(hasSelection);
    }
    if (stressPreset_) {
        stressPreset_->setEnabled(hasSelection);
    }
    if (infillPercent_) {
        infillPercent_->setEnabled(hasSelection);
    }
    if (infillPattern_) {
        infillPattern_->setEnabled(hasSelection);
    }
    if (subdivisionLevel_) {
        subdivisionLevel_->setEnabled(hasSelection);
    }
    if (smoothShading_) {
        smoothShading_->setEnabled(hasSelection);
    }

    if (hasSelection) {
        const auto &obj = scene_->object(idx);
        posX_->setValue(obj.position.x());
        posY_->setValue(obj.position.y());
        posZ_->setValue(obj.position.z());
        rotX_->setValue(obj.rotation.x());
        rotY_->setValue(obj.rotation.y());
        rotZ_->setValue(obj.rotation.z());
        sclX_->setValue(obj.scaleFactors.x());
        sclY_->setValue(obj.scaleFactors.y());
        sclZ_->setValue(obj.scaleFactors.z());

        const QVector3D baseExt = meshLocalExtents(obj.originalMesh);
        sizeX_->setValue(baseExt.x() * qAbs(obj.scaleFactors.x()));
        sizeY_->setValue(baseExt.y() * qAbs(obj.scaleFactors.y()));
        sizeZ_->setValue(baseExt.z() * qAbs(obj.scaleFactors.z()));
        if (stressPreset_) {
            const int preset = qBound(0, obj.stressMaterialPreset, 2);
            stressPreset_->setCurrentIndex(preset);
        }
        if (infillPercent_) {
            infillPercent_->setValue(qBound(0, obj.infillPercent, 100));
        }
        if (infillPattern_) {
            infillPattern_->setCurrentIndex(qBound(0, obj.infillPattern, 2));
        }
        if (subdivisionLevel_) {
            subdivisionLevel_->setValue(qBound(0, obj.subdivisionLevel, 5));
        }
        if (smoothShading_) {
            smoothShading_->setChecked(obj.smoothShading);
        }
    }
    blockTransformSignals_ = false;

    // Update info label
    if (infoLabel_ && scene_) {
        int total = 0;
        for (int i = 0; i < scene_->objectCount(); ++i) {
            total += scene_->object(i).originalMesh.triangleCount();
        }
        const int sketchPlanes = scene_->sketches().planes().size();
        const int activeSketchPlaneId = scene_->activeSketchPlaneId();
        int activeSketchEntityCount = 0;
        for (const auto &plane : scene_->sketches().planes()) {
            if (plane.id != activeSketchPlaneId) continue;
            activeSketchEntityCount = plane.entities.size();
            break;
        }
        QString selectedSketchInfo = QStringLiteral("none");
        const int selectedSketchEntityId = scene_->selectedSketchEntityId();
        if (selectedSketchEntityId >= 0) {
            const auto *entity = scene_->sketchEntityById(selectedSketchEntityId);
            if (entity) {
                QString typeLabel = QStringLiteral("Unknown");
                switch (entity->type) {
                case SketchEntityType3d::Point: typeLabel = QStringLiteral("Point"); break;
                case SketchEntityType3d::Line: typeLabel = QStringLiteral("Line"); break;
                case SketchEntityType3d::Circle: typeLabel = QStringLiteral("Circle"); break;
                case SketchEntityType3d::Arc: typeLabel = QStringLiteral("Arc"); break;
                }
                selectedSketchInfo = QStringLiteral("#%1 %2").arg(selectedSketchEntityId).arg(typeLabel);
            }
        }
        const int selectedObjectCount = scene_->selectedIndices().size();
        infoLabel_->setText(QStringLiteral(
            "Objects: %1  •  Triangles: %2  •  Selected: %3\n"
            "Sketch Planes: %4  •  Active Sketch: #%5  •  Entities: %6  •  Selected Sketch: %7")
            .arg(scene_->objectCount())
            .arg(total)
            .arg(selectedObjectCount)
            .arg(sketchPlanes)
            .arg(activeSketchPlaneId)
            .arg(activeSketchEntityCount)
            .arg(selectedSketchInfo));
        infoLabel_->setToolTip(QStringLiteral(
            "3D sketch undo tip:\n"
            "After a committed sketch edit, the status bar shows 'Next Undo: <label>'.\n"
            "Press Ctrl+Z and confirm the undone action matches that label."));
    }
}

void Design3dDock::onTransformChanged() {
    if (blockTransformSignals_) return;
    int idx = selectedIndex();
    if (!scene_ || idx < 0 || idx >= scene_->objectCount()) return;

    auto &obj = scene_->object(idx);
    obj.position = QVector3D(posX_->value(), posY_->value(), posZ_->value());
    obj.rotation = QVector3D(rotX_->value(), rotY_->value(), rotZ_->value());

    const bool sizeEdited = (sender() == sizeX_ || sender() == sizeY_ || sender() == sizeZ_);
    if (sizeEdited) {
        const QVector3D baseExt = meshLocalExtents(obj.originalMesh);
        auto signedScale = [](float oldScale, float sizeValue, float baseExtent) -> float {
            if (baseExtent <= 1e-6f) return oldScale;
            const float sign = oldScale < 0.0f ? -1.0f : 1.0f;
            return sign * (sizeValue / baseExtent);
        };

        obj.scaleFactors = QVector3D(
            signedScale(obj.scaleFactors.x(), float(sizeX_->value()), baseExt.x()),
            signedScale(obj.scaleFactors.y(), float(sizeY_->value()), baseExt.y()),
            signedScale(obj.scaleFactors.z(), float(sizeZ_->value()), baseExt.z())
        );
    } else {
        obj.scaleFactors = QVector3D(sclX_->value(), sclY_->value(), sclZ_->value());
    }

    applyTransformToObject(obj);

    if (sizeEdited) {
        updateTransformUi();
    }

    if (canvas_) {
        canvas_->rebuildFromScene();
    }

    if (!transformFeatureTimer_.isValid()) {
        transformFeatureTimer_.start();
    }
    const qint64 nowMs = transformFeatureTimer_.elapsed();
    if (nowMs - lastTransformFeatureMs_ > 1200) {
        logFeature(QStringLiteral("transform"), QStringLiteral("Transform %1").arg(obj.name), idx);
        lastTransformFeatureMs_ = nowMs;
    }

    emit sceneModified();
}

void Design3dDock::onStressPresetChanged(int index) {
    if (blockTransformSignals_ || !scene_) return;
    const int preset = qBound(0, index, 2);
    const auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    for (int idx : sel) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        scene_->object(idx).stressMaterialPreset = preset;
    }

    if (canvas_) {
        canvas_->update();
    }
    emit sceneModified();
}

void Design3dDock::onInfillPercentChanged(int value) {
    if (blockTransformSignals_ || !scene_) return;
    const int infill = qBound(0, value, 100);
    const auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    for (int idx : sel) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        scene_->object(idx).infillPercent = infill;
    }

    if (canvas_) {
        canvas_->update();
    }
    emit sceneModified();
}

void Design3dDock::onInfillPatternChanged(int index) {
    if (blockTransformSignals_ || !scene_) return;
    const int pattern = qBound(0, index, 2);
    const auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    for (int idx : sel) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        scene_->object(idx).infillPattern = pattern;
    }

    if (canvas_) {
        canvas_->update();
    }
    emit sceneModified();
}

void Design3dDock::applyTransformToObject(SceneObject3d &obj) {
    QMatrix4x4 mat;
    mat.translate(obj.position);
    mat.rotate(obj.rotation.x(), 1, 0, 0);
    mat.rotate(obj.rotation.y(), 0, 1, 0);
    mat.rotate(obj.rotation.z(), 0, 0, 1);
    mat.scale(obj.scaleFactors);

    obj.transformedMesh.vertices.clear();
    obj.transformedMesh.vertices.reserve(obj.originalMesh.vertices.size());
    for (const auto &v : obj.originalMesh.vertices) {
        obj.transformedMesh.vertices.append(mat.map(v));
    }
    obj.transformedMesh.indices = obj.originalMesh.indices;
}

void Design3dDock::createPrimitive(Primitive3dKind primitive) {
    PrimitiveParamsDialog dlg(primitive, this);
    if (dlg.exec() != QDialog::Accepted) return;

    SceneObject3d obj;
    switch (primitive) {
    case Primitive3dKind::Box:
        obj.name = QStringLiteral("Box %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("box");
        obj.paramA = dlg.paramA(); obj.paramB = dlg.paramB(); obj.paramC = dlg.paramC();
        obj.originalMesh = mesh_ops::createBox(QVector3D(obj.paramA, obj.paramB, obj.paramC));
        break;
    case Primitive3dKind::Cylinder:
        obj.name = QStringLiteral("Cylinder %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("cylinder");
        obj.paramA = dlg.paramA(); obj.paramB = dlg.paramB(); obj.segments = dlg.segments();
        obj.originalMesh = mesh_ops::createCylinder(obj.paramA, obj.paramB, obj.segments);
        break;
    case Primitive3dKind::Sphere:
        obj.name = QStringLiteral("Sphere %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("sphere");
        obj.paramA = dlg.paramA(); obj.segments = dlg.segments();
        obj.originalMesh = mesh_ops::createSphere(obj.paramA, obj.segments);
        break;
    case Primitive3dKind::Cone:
        obj.name = QStringLiteral("Cone %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("cone");
        obj.paramA = dlg.paramA(); obj.paramB = dlg.paramB(); obj.paramC = dlg.paramC();
        obj.segments = dlg.segments();
        obj.originalMesh = mesh_ops::createCone(obj.paramA, obj.paramB, obj.paramC, obj.segments);
        break;
    case Primitive3dKind::Torus:
        obj.name = QStringLiteral("Torus %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("torus");
        obj.paramA = dlg.paramA(); obj.paramB = dlg.paramB(); obj.segments = dlg.segments();
        obj.originalMesh = mesh_ops::createTorus(obj.paramA, obj.paramB, obj.segments, obj.segments / 2);
        break;
    case Primitive3dKind::Plane:
        obj.name = QStringLiteral("Plane %1").arg(++nameCounter_);
        obj.primitiveType = QStringLiteral("plane");
        obj.paramA = dlg.paramA(); obj.paramB = dlg.paramB();
        obj.originalMesh = mesh_ops::createPlane(obj.paramA, obj.paramB);
        break;
    }
    addObject(std::move(obj));
    showPropertiesTab();
}

void Design3dDock::applyBooleanOperation(Boolean3dOp op) {
    switch (op) {
    case Boolean3dOp::Union:
        boolUnion();
        break;
    case Boolean3dOp::Difference:
        boolDifference();
        break;
    case Boolean3dOp::Intersection:
        boolIntersection();
        break;
    }
}

void Design3dDock::showPropertiesTab() {
    if (tabs_) {
        tabs_->setCurrentIndex(0);
    }
}

void Design3dDock::showSketchTab() {
    if (tabs_) {
        tabs_->setCurrentIndex(0);
    }
    if (sceneSectionsTabs_ && sceneSectionsTabs_->count() > 1) {
        sceneSectionsTabs_->setCurrentIndex(1);
    }
}

void Design3dDock::addObject(SceneObject3d obj) {
    if (!scene_) return;
    if (canvas_) {
        obj.stressMaterialPreset = static_cast<int>(canvas_->stressMaterialPreset());
    }
    applyTransformToObject(obj);
    int idx = scene_->addObject(std::move(obj));
    logFeature(QStringLiteral("create"), QStringLiteral("Create %1").arg(scene_->object(idx).name), idx);
    scene_->setSelectedIndices({idx});
    showPropertiesTab();
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::addBox() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Box %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("box");
    obj.paramA = 20;
    obj.paramB = 20;
    obj.paramC = 20;
    obj.originalMesh = mesh_ops::createBox(QVector3D(obj.paramA, obj.paramB, obj.paramC));
    addObject(std::move(obj));
}

void Design3dDock::addCylinder() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Cylinder %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("cylinder");
    obj.paramA = 20;
    obj.paramB = 10;
    obj.segments = 32;
    obj.originalMesh = mesh_ops::createCylinder(obj.paramA, obj.paramB, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addSphere() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Sphere %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("sphere");
    obj.paramA = 10;
    obj.segments = 32;
    obj.originalMesh = mesh_ops::createSphere(obj.paramA, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addCone() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Cone %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("cone");
    obj.paramA = 20;
    obj.paramB = 10;
    obj.paramC = 0;
    obj.segments = 32;
    obj.originalMesh = mesh_ops::createCone(obj.paramA, obj.paramB, obj.paramC, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addTorus() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Torus %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("torus");
    obj.paramA = 15;
    obj.paramB = 5;
    obj.segments = 32;
    obj.originalMesh = mesh_ops::createTorus(obj.paramA, obj.paramB, obj.segments, obj.segments / 2);
    addObject(std::move(obj));
}

void Design3dDock::addPlane() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Plane %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("plane");
    obj.paramA = 20;
    obj.paramB = 20;
    obj.segments = 4;
    obj.originalMesh = mesh_ops::createPlane(obj.paramA, obj.paramB, obj.segments, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::importMesh() {
    if (!scene_) return;
    QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Import 3D Mesh"),
        QString(), QStringLiteral("3D Files (*.stl *.obj);;All Files (*)"));
    if (path.isEmpty()) return;

    auto result = importTriangleMesh(path);
    if (!result.ok()) {
        QMessageBox::warning(this, QStringLiteral("Import Error"), result.error);
        return;
    }

    SceneObject3d obj;
    obj.name = QFileInfo(path).baseName();
    obj.primitiveType = QStringLiteral("imported");
    obj.originalMesh = std::move(result.mesh);
    addObject(std::move(obj));
}

void Design3dDock::deleteSelected() {
    if (!scene_) return;
    auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    const int count = sel.size();
    const QString msg = count == 1
        ? QStringLiteral("Delete \"%1\"?").arg(scene_->object(sel.first()).name)
        : QStringLiteral("Delete %1 objects?").arg(count);
    if (QMessageBox::question(this, QStringLiteral("Delete"), msg,
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    const int removedCount = sel.size();
    scene_->removeObjects(sel);
    logFeature(QStringLiteral("delete"), QStringLiteral("Delete %1 object(s)").arg(removedCount));
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::duplicateSelected() {
    if (!scene_) return;
    auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    QList<int> newIndices;
    for (int idx : sel) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        SceneObject3d copy = scene_->object(idx);
        copy.name = QStringLiteral("%1 Copy").arg(copy.name);
        copy.position += QVector3D(10, 10, 0); // Offset so it's visible
        applyTransformToObject(copy);
        int newIdx = scene_->addObject(std::move(copy));
        logFeature(QStringLiteral("duplicate"), QStringLiteral("Duplicate %1").arg(scene_->object(newIdx).name), newIdx);
        newIndices.append(newIdx);
    }
    scene_->setSelectedIndices(newIndices);
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

static void performBoolean(Scene3dDocument *scene, Canvas3dWidget *canvas,
                            Design3dDock *dock,
                            TriangleMesh (*op)(const TriangleMesh&, const TriangleMesh&),
                            const QString &resultName) {
    if (!scene) return;
    auto sel = scene->selectedIndices();
    if (sel.size() < 2) {
        QMessageBox::information(dock, QStringLiteral("Boolean"),
            QStringLiteral("Select at least two objects to perform a boolean operation."));
        return;
    }

    std::sort(sel.begin(), sel.end());
    TriangleMesh result = scene->object(sel[0]).transformedMesh;
    for (int i = 1; i < sel.size(); ++i) {
        result = op(result, scene->object(sel[i]).transformedMesh);
    }

    if (!result.isValid()) {
        QMessageBox::warning(dock, QStringLiteral("Boolean"),
            QStringLiteral("Boolean operation failed. Ensure meshes are valid and overlapping."));
        return;
    }

    // Remove old objects (reverse order)
    scene->removeObjects(sel);

    SceneObject3d obj;
    obj.name = resultName;
    obj.primitiveType = QStringLiteral("boolean");
    obj.originalMesh = result;
    obj.transformedMesh = result;
    int idx = scene->addObject(std::move(obj));
    scene->addFeature(QStringLiteral("boolean"), QStringLiteral("Boolean %1").arg(resultName), idx,
                      QString(), scene->objectIdForIndex(idx), {});
    scene->setSelectedIndices({idx});
    dock->showPropertiesTab();

    dock->refreshObjectTree();
    if (canvas) canvas->rebuildFromScene();
    emit dock->sceneModified();
}

void Design3dDock::boolUnion() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshUnion, QStringLiteral("Union"));
}

void Design3dDock::boolDifference() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshDifference, QStringLiteral("Difference"));
}

void Design3dDock::boolIntersection() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshIntersection, QStringLiteral("Intersection"));
}

void Design3dDock::exportSelectedAsStl() {
    if (!scene_) return;
    const int idx = selectedIndex();
    if (idx < 0 || idx >= scene_->objectCount()) {
        QMessageBox::information(this, QStringLiteral("Export STL"),
            QStringLiteral("Please select an object to export."));
        return;
    }
    const auto &obj = scene_->object(idx);
    const auto &mesh = obj.transformedMesh;
    if (!mesh.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Export STL"),
            QStringLiteral("Selected object has no valid mesh."));
        return;
    }

    const QString defaultName = obj.name.isEmpty() ? QStringLiteral("mesh") : obj.name;
    const QString filePath = QFileDialog::getSaveFileName(this,
        QStringLiteral("Export STL"),
        defaultName + QStringLiteral(".stl"),
        QStringLiteral("STL Files (*.stl);;OBJ Files (*.obj)"));
    if (filePath.isEmpty()) return;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(this, QStringLiteral("Export"),
            QStringLiteral("Could not open file for writing."));
        return;
    }

    if (filePath.endsWith(QStringLiteral(".obj"), Qt::CaseInsensitive)) {
        // OBJ export (text)
        QTextStream ts(&file);
        ts << "# Exported from AxisGlam\n";
        ts << "# Object: " << obj.name << "\n";
        for (const auto &v : mesh.vertices)
            ts << "v " << v.x() << ' ' << v.y() << ' ' << v.z() << '\n';
        for (int i = 0; i < mesh.indices.size(); i += 3)
            ts << "f " << (mesh.indices[i] + 1) << ' ' << (mesh.indices[i+1] + 1)
               << ' ' << (mesh.indices[i+2] + 1) << '\n';
    } else {
        // Binary STL export
        QDataStream ds(&file);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.setFloatingPointPrecision(QDataStream::SinglePrecision);

        // 80-byte header
        QByteArray header(80, '\0');
        const QByteArray title = QStringLiteral("AxisGlam Export").toLatin1();
        memcpy(header.data(), title.constData(), qMin(title.size(), 80));
        file.write(header);

        // Triangle count
        quint32 triCount = quint32(mesh.triangleCount());
        ds << triCount;

        // Triangles
        for (int i = 0; i < mesh.indices.size(); i += 3) {
            const QVector3D &a = mesh.vertices[mesh.indices[i]];
            const QVector3D &b = mesh.vertices[mesh.indices[i+1]];
            const QVector3D &c = mesh.vertices[mesh.indices[i+2]];
            // Compute face normal
            QVector3D n = QVector3D::crossProduct(b - a, c - a).normalized();
            ds << n.x() << n.y() << n.z();
            ds << a.x() << a.y() << a.z();
            ds << b.x() << b.y() << b.z();
            ds << c.x() << c.y() << c.z();
            quint16 attrByteCount = 0;
            ds << attrByteCount;
        }
    }

    file.close();
    QMessageBox::information(this, QStringLiteral("Export Complete"),
        QStringLiteral("Exported %1 triangles to:\n%2").arg(mesh.triangleCount()).arg(filePath));
}

} // namespace laserapp

