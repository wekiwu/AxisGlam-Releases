#include "pch.h"
#include "mainwindow.h"
#include "design_3d_dialog.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "design_3d_dock.h"
#include "design_3d_manufacture_widget.h"
#include "mesh_ops.h"
#include "extrude_ops.h"
#include "profiles_manager.h"
#include "svg_view.h"
#include "print_3d_dialog.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsDropShadowEffect>
#include <QMessageBox>
#include <QTimer>
#include <QVBoxLayout>

// ============================================================================
// 3D Canvas Tab Management (mainwindow_3d_canvas.cpp equivalent, in this file)
// ============================================================================

#if !defined(__ANDROID__)

// ---------------------------------------------------------------------------
// show3dDesignDialog — kept for backward compat (now creates a 3D tab instead)
// ---------------------------------------------------------------------------

void MainWindow::show3dDesignDialog() {
    createNew3dTab();
}

void MainWindow::sync3dHudReservedMargins() {
    if (!designCanvas3d_) return;

    if (!designCanvas3dContainer_) {
        designCanvas3d_->setHudReservedMargins(0, 0, 0, 0);
        return;
    }

    int leftMostVisible = designCanvas3dContainer_->width();
    auto considerCompartment = [&](QWidget *w) {
        if (w && w->isVisible()) {
            leftMostVisible = qMin(leftMostVisible, w->x());
        }
    };
    considerCompartment(design3dToolsCompartment_);
    considerCompartment(design3dManufactureCompartment_);

    if (leftMostVisible >= designCanvas3dContainer_->width()) {
        designCanvas3d_->setHudReservedMargins(0, 0, 0, 0);
        return;
    }

    const int gutter = 8;
    const int reserveRight = qMax(0, designCanvas3dContainer_->width() - leftMostVisible + gutter);
    designCanvas3d_->setHudReservedMargins(0, 0, reserveRight, 0);
}

void MainWindow::toggle3dSceneCompartment() {
    if (!design3dToolsCompartment_) return;

    design3dSceneCompartmentOpen_ = !design3dSceneCompartmentOpen_;
    design3dToolsCompartment_->setVisible(design3dSceneCompartmentOpen_);
    if (design3dSceneCompartmentOpen_ && designCanvas3dContainer_) {
        design3dToolsCompartment_->adjustSize();
        const int margin = 12;
        const int x = qMax(margin, designCanvas3dContainer_->width() - design3dToolsCompartment_->width() - margin);
        design3dToolsCompartment_->move(x, 52);
        design3dToolsCompartment_->raise();
        if (design3dManufactureCompartment_ && design3dManufactureCompartment_->isVisible()) {
            position3dManufactureCompartment();
            design3dManufactureCompartment_->raise();
        }
    }
    sync3dHudReservedMargins();
}

void MainWindow::position3dManufactureCompartment() {
    if (!designCanvas3dContainer_ || !design3dManufactureCompartment_) return;

    design3dManufactureCompartment_->adjustSize();
    const int margin = 12;
    const int x = qMax(margin, designCanvas3dContainer_->width() - design3dManufactureCompartment_->width() - margin);

    int y = 72;
    if (design3dToolsCompartment_ && design3dToolsCompartment_->isVisible()) {
        y = design3dToolsCompartment_->y() + design3dToolsCompartment_->height() + 10;
    }
    const int maxY = qMax(margin, designCanvas3dContainer_->height() - design3dManufactureCompartment_->height() - margin);
    y = qBound(margin, y, maxY);

    design3dManufactureCompartment_->move(x, y);
}

void MainWindow::toggle3dManufactureCompartment() {
    if (!design3dManufactureCompartment_) return;

    const bool show = !design3dManufactureCompartment_->isVisible();
    design3dManufactureCompartment_->setVisible(show);
    if (show) {
        position3dManufactureCompartment();
        design3dManufactureCompartment_->raise();
    }
    sync3dHudReservedMargins();
}

// ---------------------------------------------------------------------------
// setup3dCanvasContainer — Create the 3D design canvas and add to centralStack_
// ---------------------------------------------------------------------------

void MainWindow::setup3dCanvasContainer() {
    if (designCanvas3dContainer_) return; // Already set up

    designCanvas3dContainer_ = new QWidget(this);
    auto *layout = new QVBoxLayout(designCanvas3dContainer_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    designCanvas3d_ = new laserapp::Canvas3dWidget(designCanvas3dContainer_);
    layout->addWidget(designCanvas3d_);

    centralStack_->addWidget(designCanvas3dContainer_);

    // Connect canvas signals
    connect(designCanvas3d_, &laserapp::Canvas3dWidget::selectionChanged, this, [this](QList<int> sel) {
        if (design3dToolsDock_) {
            design3dToolsDock_->refreshObjectTree();
            if (!sel.isEmpty() && design3dSceneCompartmentOpen_) {
                design3dToolsDock_->showPropertiesTab();
            }
        }
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::cameraChanged, this, [this]() {
        if (scene3dDoc_.has_value() && designCanvas3d_) {
            scene3dDoc_->setCameraDistance(designCanvas3d_->cameraDistance());
            scene3dDoc_->setCameraYaw(designCanvas3d_->cameraYaw());
            scene3dDoc_->setCameraPitch(designCanvas3d_->cameraPitch());
            scene3dDoc_->setCameraTarget(designCanvas3d_->cameraTarget());
        }
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::manufactureOverlayRequested, this, [this]() {
        toggle3dManufactureCompartment();
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::sceneOverlayRequested, this, [this]() {
        toggle3dSceneCompartment();
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::primitiveRequested, this, [this](laserapp::Primitive3dKind primitive) {
        if (!design3dToolsDock_) return;

        design3dToolsDock_->createPrimitive(primitive);

        if (design3dSceneCompartmentOpen_ && design3dToolsCompartment_) {
            design3dToolsCompartment_->raise();
        }
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::booleanRequested, this, [this](laserapp::Boolean3dOp op) {
        if (!design3dToolsDock_) return;

        design3dToolsDock_->applyBooleanOperation(op);

        if (design3dSceneCompartmentOpen_ && design3dToolsCompartment_) {
            design3dToolsCompartment_->raise();
        }
    });

    // Create floating 3D tools compartment (overlay, same visual family as 2D compartments)
    design3dToolsCompartment_ = new QWidget(designCanvas3dContainer_);
    design3dToolsCompartment_->setObjectName(QStringLiteral("Design3dToolsCompartment"));
    design3dToolsCompartment_->setAttribute(Qt::WA_StyledBackground, true);
    design3dToolsCompartment_->setProperty("compartmentDragAll", true);
    design3dToolsCompartment_->setProperty("compartmentIgnoreDismiss", true);
    design3dToolsCompartment_->setStyleSheet(QStringLiteral(
        "QWidget#Design3dToolsCompartment {"
        " background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "   stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(12, 16, 24, 0.93),"
        "   stop:1 rgba(8, 10, 18, 0.90));"
        " border: 1px solid rgba(64, 180, 255, 0.18);"
        " border-top: 1px solid rgba(100, 200, 255, 0.25);"
        " border-radius: 12px;"
        "}"
    ));

    {
        auto *shadow = new QGraphicsDropShadowEffect(design3dToolsCompartment_);
        shadow->setBlurRadius(20);
        shadow->setOffset(0, 3);
        shadow->setColor(QColor(0, 0, 0, 95));
        design3dToolsCompartment_->setGraphicsEffect(shadow);
    }

    auto *compLayout = new QVBoxLayout(design3dToolsCompartment_);
    compLayout->setContentsMargins(2, 2, 2, 2);
    compLayout->setSpacing(0);

    auto *dock = new laserapp::Design3dDock(design3dToolsCompartment_);
    design3dToolsDock_ = dock;
    compLayout->addWidget(dock);
    design3dToolsCompartment_->setMinimumWidth(290);
    design3dToolsCompartment_->setMaximumWidth(360);
    design3dToolsCompartment_->setVisible(false);
    design3dSceneCompartmentOpen_ = false;
    design3dToolsCompartment_->installEventFilter(this);
    designCanvas3dContainer_->installEventFilter(this);

    design3dManufactureCompartment_ = new QWidget(designCanvas3dContainer_);
    design3dManufactureCompartment_->setObjectName(QStringLiteral("Design3dManufactureCompartment"));
    design3dManufactureCompartment_->setAttribute(Qt::WA_StyledBackground, true);
    design3dManufactureCompartment_->setProperty("compartmentDragAll", true);
    design3dManufactureCompartment_->setProperty("compartmentIgnoreDismiss", true);
    design3dManufactureCompartment_->setStyleSheet(design3dToolsCompartment_->styleSheet());

    auto *manufactureShadow = new QGraphicsDropShadowEffect(design3dManufactureCompartment_);
    manufactureShadow->setBlurRadius(20);
    manufactureShadow->setOffset(0, 3);
    manufactureShadow->setColor(QColor(0, 0, 0, 95));
    design3dManufactureCompartment_->setGraphicsEffect(manufactureShadow);

    auto *manLayout = new QVBoxLayout(design3dManufactureCompartment_);
    manLayout->setContentsMargins(2, 2, 2, 2);
    manLayout->setSpacing(0);
    design3dManufactureWidget_ = new laserapp::Design3dManufactureWidget(design3dManufactureCompartment_);
    manLayout->addWidget(design3dManufactureWidget_);
    design3dManufactureCompartment_->setMinimumWidth(300);
    design3dManufactureCompartment_->setMaximumWidth(380);
    design3dManufactureCompartment_->setVisible(false);
    design3dManufactureCompartment_->installEventFilter(this);

    QTimer::singleShot(0, this, [this]() {
        if (!designCanvas3dContainer_ || !design3dToolsCompartment_) return;
        design3dToolsCompartment_->adjustSize();
        const int margin = 12;
        const int x = qMax(margin, designCanvas3dContainer_->width() - design3dToolsCompartment_->width() - margin);
        design3dToolsCompartment_->move(x, 52);
        position3dManufactureCompartment();
        sync3dHudReservedMargins();
    });

    connect(design3dManufactureWidget_, &laserapp::Design3dManufactureWidget::exportStlRequested,
            this, [this]() {
        if (!scene3dDoc_.has_value()) return;
        auto mesh = scene3dDoc_->mergeAllVisible();
        if (!mesh.isValid()) {
            QMessageBox::warning(this, QStringLiteral("Export"), QStringLiteral("No valid mesh to export."));
            return;
        }
        QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export STL"),
            QString(), QStringLiteral("STL Files (*.stl)"));
        if (path.isEmpty()) return;
        laserapp::exportStlBinary(path, mesh);
    });

    connect(design3dManufactureWidget_, &laserapp::Design3dManufactureWidget::sendToPrinterRequested,
            this, [this]() {
        if (!scene3dDoc_.has_value()) return;
        auto mesh = scene3dDoc_->mergeAllVisible();
        if (!mesh.isValid()) {
            QMessageBox::warning(this, QStringLiteral("Print"), QStringLiteral("No valid mesh to print."));
            return;
        }

        QString tmpPath = QDir::tempPath() + QStringLiteral("/axisglam_3d_design.stl");
        laserapp::exportStlBinary(tmpPath, mesh);

        auto *dlg = new laserapp::Print3dDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        if (!dlg->loadModelPath(tmpPath)) {
            dlg->deleteLater();
            QMessageBox::warning(this, QStringLiteral("Print"),
                QStringLiteral("Failed to load temporary STL into the print dialog."));
            return;
        }
        dlg->showMaximized();
    });

    connect(dock, &laserapp::Design3dDock::sceneModified, this, [this]() {
        setDirty(true);
        syncCurrentTabInfo();
    });

    connect(dock, &laserapp::Design3dDock::exportStlRequested, this, [this]() {
        if (!scene3dDoc_.has_value()) return;
        auto mesh = scene3dDoc_->mergeAllVisible();
        if (!mesh.isValid()) {
            QMessageBox::warning(this, QStringLiteral("Export"), QStringLiteral("No valid mesh to export."));
            return;
        }
        QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export STL"),
            QString(), QStringLiteral("STL Files (*.stl)"));
        if (path.isEmpty()) return;
        laserapp::exportStlBinary(path, mesh);
    });

    connect(dock, &laserapp::Design3dDock::sendToPrinterRequested, this, [this]() {
        if (!scene3dDoc_.has_value()) return;
        auto mesh = scene3dDoc_->mergeAllVisible();
        if (!mesh.isValid()) {
            QMessageBox::warning(this, QStringLiteral("Print"), QStringLiteral("No valid mesh to print."));
            return;
        }

        // Save to temp STL and open print dialog with preloaded model
        QString tmpPath = QDir::tempPath() + QStringLiteral("/axisglam_3d_design.stl");
        laserapp::exportStlBinary(tmpPath, mesh);

        auto *dlg = new laserapp::Print3dDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        if (!dlg->loadModelPath(tmpPath)) {
            dlg->deleteLater();
            QMessageBox::warning(this, QStringLiteral("Print"),
                QStringLiteral("Failed to load temporary STL into the print dialog."));
            return;
        }
        dlg->showMaximized();
    });
}

// ---------------------------------------------------------------------------
// createNew3dTab — Create a new 3D design tab
// ---------------------------------------------------------------------------

int MainWindow::createNew3dTab(const QString &titleHint) {
    // Ensure 3D canvas infrastructure exists
    setup3dCanvasContainer();

    // Store current tab
    storeCurrentTabState();

    // Create a new ProjectTabState for 3D
    ProjectTabState state;
    state.title = titleHint.isEmpty()
        ? QStringLiteral("3D Design %1").arg(++design3dNameCounter_)
        : titleHint;
    state.tabType = TabType::Design3D;
    state.gcodeSettings = lastGcodeSettings_;
    state.machineType = machineType_;
    state.activeMachine = ProfilesManager::instance().activeMachineName();
    state.activeMaterial = ProfilesManager::instance().activeMaterialName();

    // Create a fresh Scene3dDocument
    laserapp::Scene3dDocument doc;
    state.payload = doc.serialize();
    state.payloadIsProject = false; // 3D uses its own format

    projectTabs_.push_back(state);
    currentTabIndex_ = projectTabs_.size() - 1;

    if (projectTabsBar_) {
        const QSignalBlocker blocker(projectTabsBar_);
        ensurePlusTab();
        const int insertAt = plusTabIndex() >= 0 ? plusTabIndex() : projectTabsBar_->count();
        projectTabsBar_->insertTab(insertAt, tabTitleForState(state));
        projectTabsBar_->setCurrentIndex(insertAt);
    }

    // Apply the new 3D tab state
    scene3dDoc_ = doc;
    switchCanvasForTabType(TabType::Design3D);
    update3dCanvasFromScene();
    setDirty(false);
    syncCurrentTabInfo();
    updateWindowTitleFromTab();

    return currentTabIndex_;
}

// ---------------------------------------------------------------------------
// store3dTabState — Serialize current 3D scene into the tab's payload
// ---------------------------------------------------------------------------

void MainWindow::store3dTabState() {
    if (currentTabIndex_ < 0 || currentTabIndex_ >= projectTabs_.size()) return;
    auto &state = projectTabs_[currentTabIndex_];
    if (state.tabType != TabType::Design3D) return;

    if (scene3dDoc_.has_value()) {
        // Save camera state from canvas
        if (designCanvas3d_) {
            scene3dDoc_->setCameraDistance(designCanvas3d_->cameraDistance());
            scene3dDoc_->setCameraYaw(designCanvas3d_->cameraYaw());
            scene3dDoc_->setCameraPitch(designCanvas3d_->cameraPitch());
            scene3dDoc_->setCameraTarget(designCanvas3d_->cameraTarget());
        }
        state.payload = scene3dDoc_->serialize();
    }

    state.path = currentPath_;
    state.dirty = dirty_;
    state.title = state.title.isEmpty()
        ? QStringLiteral("3D Design %1").arg(design3dNameCounter_)
        : state.title;

    if (projectTabsBar_) {
        projectTabsBar_->setTabText(currentTabIndex_, tabTitleForState(state));
    }
}

// ---------------------------------------------------------------------------
// apply3dTabState — Restore a 3D scene from a tab's payload
// ---------------------------------------------------------------------------

void MainWindow::apply3dTabState(const ProjectTabState &state) {
    scene3dDoc_ = laserapp::Scene3dDocument::deserialize(state.payload);
    currentPath_ = state.path;
    setDirty(state.dirty);

    switchCanvasForTabType(TabType::Design3D);
    update3dCanvasFromScene();
}

// ---------------------------------------------------------------------------
// update3dCanvasFromScene — Push current scene to the 3D viewport and dock
// ---------------------------------------------------------------------------

void MainWindow::update3dCanvasFromScene() {
    if (!designCanvas3d_ || !scene3dDoc_.has_value()) return;

    designCanvas3d_->setScene(&scene3dDoc_.value());

    if (design3dToolsDock_) {
        design3dToolsDock_->setScene(&scene3dDoc_.value());
        design3dToolsDock_->setCanvas(designCanvas3d_);
    }
    if (design3dManufactureWidget_) {
        design3dManufactureWidget_->setScene(&scene3dDoc_.value());
    }
}

// ---------------------------------------------------------------------------
// switchCanvasForTabType — Swap the central widget between 2D and 3D
// ---------------------------------------------------------------------------

void MainWindow::switchCanvasForTabType(TabType type) {
    if (!centralStack_) return;

    if (type == TabType::Design3D) {
        setup3dCanvasContainer();
        centralStack_->setCurrentWidget(designCanvas3dContainer_);
        update3dDockVisibility(true);
    } else {
        centralStack_->setCurrentWidget(canvasContainer_);
        update3dDockVisibility(false);
    }
}

// ---------------------------------------------------------------------------
// update3dDockVisibility — Show/hide 3D-specific docks
// ---------------------------------------------------------------------------

void MainWindow::update3dDockVisibility(bool show3d) {
    if (design3dToolsCompartment_) {
        design3dToolsCompartment_->setVisible(show3d && design3dSceneCompartmentOpen_);
        if (show3d && design3dSceneCompartmentOpen_ && designCanvas3dContainer_) {
            design3dToolsCompartment_->adjustSize();
            const int margin = 12;
            const int x = qMax(margin, designCanvas3dContainer_->width() - design3dToolsCompartment_->width() - margin);
            const int y = 52;
            design3dToolsCompartment_->move(x, y);
            design3dToolsCompartment_->raise();
            if (design3dManufactureCompartment_ && design3dManufactureCompartment_->isVisible()) {
                position3dManufactureCompartment();
                design3dManufactureCompartment_->raise();
            }
        } else if (design3dManufactureCompartment_) {
            design3dManufactureCompartment_->setVisible(false);
        }
        sync3dHudReservedMargins();
    }
}

// ---------------------------------------------------------------------------
// extrudeSelectedShapesTo3d — Extrude 2D SVG shapes into 3D solids
// ---------------------------------------------------------------------------

void MainWindow::extrudeSelectedShapesTo3d() {
    if (!structuredDoc_.has_value() || !preview_) return;

    auto indices = preview_->selectedShapeIndices();
    if (indices.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Extrude to 3D"),
            QStringLiteral("Please select one or more shapes to extrude."));
        return;
    }

    // --- Parameter dialog ---
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Extrude to 3D"));
    dlg.setMinimumWidth(320);
    auto *form = new QFormLayout(&dlg);

    auto *heightSpin = new QDoubleSpinBox;
    heightSpin->setRange(0.1, 500.0);
    heightSpin->setValue(10.0);
    heightSpin->setSuffix(QStringLiteral(" mm"));
    heightSpin->setDecimals(2);
    form->addRow(QStringLiteral("Height:"), heightSpin);

    auto *twistSpin = new QDoubleSpinBox;
    twistSpin->setRange(-360.0, 360.0);
    twistSpin->setValue(0.0);
    twistSpin->setSuffix(QStringLiteral("\u00B0"));
    form->addRow(QStringLiteral("Twist:"), twistSpin);

    auto *scaleSpin = new QDoubleSpinBox;
    scaleSpin->setRange(0.01, 10.0);
    scaleSpin->setValue(1.0);
    scaleSpin->setSingleStep(0.1);
    form->addRow(QStringLiteral("Scale Top:"), scaleSpin);

    auto *divSpin = new QDoubleSpinBox;
    divSpin->setRange(0, 100);
    divSpin->setDecimals(0);
    divSpin->setValue(0);
    divSpin->setToolTip(QStringLiteral("0 = automatic"));
    form->addRow(QStringLiteral("Divisions:"), divSpin);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    laserapp::ExtrudeParams params;
    params.height = static_cast<float>(heightSpin->value());
    params.twistDegrees = static_cast<float>(twistSpin->value());
    params.scaleTop = static_cast<float>(scaleSpin->value());
    params.divisions = static_cast<int>(divSpin->value());
    params.centerZ = true;

    // --- Extrude each selected shape ---
    const auto &doc = *structuredDoc_;
    QVector<laserapp::SceneObject3d> newObjects;

    for (int idx : indices) {
        if (idx < 0 || idx >= doc.shapes.size()) continue;
        const auto &shape = doc.shapes[idx];
        auto mesh = laserapp::extrudeShape(shape, params);
        if (mesh.isValid()) {
            laserapp::SceneObject3d obj;
            obj.name = shape.id.isEmpty()
                ? QStringLiteral("Extruded Shape %1").arg(idx + 1)
                : shape.id;
            obj.primitiveType = QStringLiteral("extruded");
            obj.originalMesh = mesh;
            obj.transformedMesh = mesh;
            obj.paramA = params.height;
            newObjects.append(obj);
        }
    }

    if (newObjects.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Extrude to 3D"),
            QStringLiteral("Could not extrude any of the selected shapes.\n"
                           "Ensure shapes have a valid path or geometry."));
        return;
    }

    // --- Create a new 3D tab with the extruded objects ---
    int tabIdx = createNew3dTab(QStringLiteral("Extruded"));
    Q_UNUSED(tabIdx)

    if (scene3dDoc_.has_value()) {
        for (const auto &obj : newObjects) {
            scene3dDoc_->addObject(obj);
        }
        update3dCanvasFromScene();
    }
}

#endif // !defined(__ANDROID__)

