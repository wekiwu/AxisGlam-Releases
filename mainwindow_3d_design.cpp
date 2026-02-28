#include "pch.h"
#include "mainwindow.h"
#include "design_3d_dialog.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "design_3d_dock.h"
#include "design_3d_manufacture_widget.h"
#include "menu_compartment.h"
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
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QTimer>
#include <QToolButton>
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

void MainWindow::syncUnifiedWorkspaceModeButtons() {
    const bool showOverlayModeButtons = true;
    if (workspaceOverlay2dButton_) {
        workspaceOverlay2dButton_->setVisible(showOverlayModeButtons);
    }
    if (workspaceOverlay3dButton_) {
        workspaceOverlay3dButton_->setVisible(showOverlayModeButtons);
    }
    if (workspaceOverlayManufactureButton_) {
        workspaceOverlayManufactureButton_->setVisible(showOverlayModeButtons);
    }

    if (projectTabsOverlay_) {
        projectTabsOverlay_->adjustSize();
        projectTabsOverlay_->setFixedSize(projectTabsOverlay_->sizeHint());
    }

    const bool cut2dActive = (unifiedWorkspaceMode_ == UnifiedWorkspaceMode::Laser2D);
    const bool design3dActive = (unifiedWorkspaceMode_ == UnifiedWorkspaceMode::Design3D);
    const bool manufactureActive = (unifiedWorkspaceMode_ == UnifiedWorkspaceMode::Manufacture);

    if (preview_) {
        preview_->setWorkspaceModeIndex(static_cast<int>(unifiedWorkspaceMode_));
        preview_->setWorkspaceModeButtonsVisible(false);
    }

    if (workspaceMode2dButton_) {
        workspaceMode2dButton_->setVisible(false);
        workspaceMode2dButton_->setChecked(cut2dActive);
        workspaceMode2dButton_->setEnabled(!cut2dActive);
    }
    if (workspaceMode3dButton_) {
        workspaceMode3dButton_->setVisible(false);
        workspaceMode3dButton_->setChecked(design3dActive);
        workspaceMode3dButton_->setEnabled(!design3dActive);
    }
    if (workspaceModeManufactureButton_) {
        workspaceModeManufactureButton_->setVisible(false);
        workspaceModeManufactureButton_->setChecked(manufactureActive);
        workspaceModeManufactureButton_->setEnabled(!manufactureActive);
    }

    if (workspaceOverlay2dButton_) {
        workspaceOverlay2dButton_->setChecked(cut2dActive);
        workspaceOverlay2dButton_->setEnabled(!cut2dActive);
    }
    if (workspaceOverlay3dButton_) {
        workspaceOverlay3dButton_->setChecked(design3dActive);
        workspaceOverlay3dButton_->setEnabled(!design3dActive);
    }
    if (workspaceOverlayManufactureButton_) {
        workspaceOverlayManufactureButton_->setChecked(manufactureActive);
        workspaceOverlayManufactureButton_->setEnabled(!manufactureActive);
    }

    // Keep bottom status strip focused: only show high-signal chips per workspace.
    if (snapStatusLabel_) {
        snapStatusLabel_->setVisible(cut2dActive);
    }
    if (gridStatusLabel_) {
        gridStatusLabel_->setVisible(cut2dActive || design3dActive);
    }
    if (cameraStatusChip_) {
        cameraStatusChip_->setVisible(manufactureActive);
    }

    if (zoomStatusLabel_) {
        setChipActive(zoomStatusLabel_, true, QColor(59, 130, 246));
    }
    if (docStatusLabel_) {
        setChipActive(docStatusLabel_, true, QColor(59, 130, 246));
    }
    if (gridStatusLabel_) {
        setChipActive(gridStatusLabel_, design3dActive || cut2dActive, QColor(34, 197, 94));
    }
    if (snapStatusLabel_) {
        setChipActive(snapStatusLabel_, cut2dActive, QColor(168, 85, 247));
    }
    if (cameraStatusChip_) {
        setChipActive(cameraStatusChip_, manufactureActive, QColor(245, 158, 11));
    }

    updateWorkspaceModeActionGating();
}

void MainWindow::updateWorkspaceModeActionGating() {
    const bool cut2dMode = (unifiedWorkspaceMode_ == UnifiedWorkspaceMode::Laser2D);

    setToolActionsEnabled(cut2dMode);

    auto setActionEnabled = [](QAction *action, bool enabled) {
        if (action) {
            action->setEnabled(enabled);
        }
    };

    setActionEnabled(toolSelectAction_, cut2dMode);
    setActionEnabled(toolCropAction_, cut2dMode);
    setActionEnabled(toolOffsetAction_, cut2dMode);
    setActionEnabled(toolTraceAction_, cut2dMode);
    setActionEnabled(toolImageToolsAction_, cut2dMode);

    setActionEnabled(boolUnionAction_, cut2dMode);
    setActionEnabled(boolSubtractAction_, cut2dMode);
    setActionEnabled(boolIntersectAction_, cut2dMode);
    setActionEnabled(cropToShapeAction_, cut2dMode);

    setActionEnabled(textOnPathAction_, cut2dMode);
    setActionEnabled(textToOutlineAction_, cut2dMode);
    setActionEnabled(variableTextAction_, cut2dMode);
    setActionEnabled(dataMergeCsvAction_, cut2dMode);

    setActionEnabled(offsetSelectionAction_, cut2dMode);
    setActionEnabled(addTabsAction_, cut2dMode);
    setActionEnabled(traceImageAction_, cut2dMode);
    setActionEnabled(alphaOutlineAction_, cut2dMode);

    setActionEnabled(print3dAction_, !cut2dMode);

    if (lastGatedWorkspaceMode_ != unifiedWorkspaceMode_) {
        if (QStatusBar *sb = statusBar()) {
            if (cut2dMode) {
                sb->showMessage(QStringLiteral("Cut 2D tab active. Full vector/raster editing enabled."), 2200);
            } else {
                sb->showMessage(QStringLiteral("3D Design tab active. Use the tab bar to switch back to 2D."), 3200);
            }
        }
        lastGatedWorkspaceMode_ = unifiedWorkspaceMode_;
    }
}

void MainWindow::setUnifiedWorkspaceMode(UnifiedWorkspaceMode mode) {
    unifiedWorkspaceMode_ = mode;

    if (toggle3dViewAction_ && toggle3dViewAction_->isChecked()) {
        toggle3dViewAction_->setChecked(false);
    }

    auto isValidPairedTab = [this](int index, TabType expectedType) -> bool {
        return index >= 0
            && index < projectTabs_.size()
            && projectTabs_[index].tabType == expectedType;
    };

    auto findPreferredTab = [this](TabType type, int preferredIndex) -> int {
        if (preferredIndex >= 0 && preferredIndex < projectTabs_.size()
            && projectTabs_[preferredIndex].tabType == type) {
            return preferredIndex;
        }
        for (int i = 0; i < projectTabs_.size(); ++i) {
            if (projectTabs_[i].tabType == type) {
                return i;
            }
        }
        return -1;
    };

    switch (mode) {
    case UnifiedWorkspaceMode::Laser2D: {
        const int sourceIndex = currentTabIndex_;
        const bool sourceIs3d = (sourceIndex >= 0 && sourceIndex < projectTabs_.size()
            && projectTabs_[sourceIndex].tabType == TabType::Design3D);

        bool switchedTab = false;
        int target2d = -1;

        if (sourceIs3d) {
            const int paired = projectTabs_[sourceIndex].pairedTabIndex;
            if (isValidPairedTab(paired, TabType::Laser2D)) {
                target2d = paired;
            }
        }

        if (target2d < 0) {
            target2d = findPreferredTab(TabType::Laser2D, lastLaser2dTabIndex_);
        }

        if (target2d >= 0) {
            if (target2d != currentTabIndex_) {
                switchToTab(target2d);
                switchedTab = true;
            }

            if (sourceIs3d && sourceIndex >= 0 && sourceIndex < projectTabs_.size()) {
                projectTabs_[sourceIndex].pairedTabIndex = target2d;
                if (target2d >= 0 && target2d < projectTabs_.size()) {
                    projectTabs_[target2d].pairedTabIndex = sourceIndex;
                }
            }
        } else {
            const int previousIndex = sourceIndex;
            createNewTab();
            switchedTab = true;

            if (sourceIs3d
                && previousIndex >= 0 && previousIndex < projectTabs_.size()
                && currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()) {
                projectTabs_[previousIndex].pairedTabIndex = currentTabIndex_;
                projectTabs_[currentTabIndex_].pairedTabIndex = previousIndex;
            }
        }

        if (design3dManufactureCompartment_) {
            design3dManufactureCompartment_->setVisible(false);
        }
        break;
    }

    case UnifiedWorkspaceMode::Design3D:
    case UnifiedWorkspaceMode::Manufacture: {
        const int sourceIndex = currentTabIndex_;
        const bool sourceIs2d = (sourceIndex >= 0 && sourceIndex < projectTabs_.size()
            && projectTabs_[sourceIndex].tabType == TabType::Laser2D);

        bool switchedTab = false;
        int target3d = -1;

        if (sourceIs2d) {
            const int paired = projectTabs_[sourceIndex].pairedTabIndex;
            if (isValidPairedTab(paired, TabType::Design3D)) {
                target3d = paired;
            }
        }

        if (target3d < 0) {
            target3d = findPreferredTab(TabType::Design3D, lastDesign3dTabIndex_);
        }

        if (target3d >= 0) {
            if (target3d != currentTabIndex_) {
                switchToTab(target3d);
                switchedTab = true;
            }

            if (sourceIs2d && sourceIndex >= 0 && sourceIndex < projectTabs_.size()) {
                projectTabs_[sourceIndex].pairedTabIndex = target3d;
                if (target3d >= 0 && target3d < projectTabs_.size()) {
                    projectTabs_[target3d].pairedTabIndex = sourceIndex;
                }
            }
        } else {
            const QString titleHint = (mode == UnifiedWorkspaceMode::Manufacture)
                ? QStringLiteral("Manufacture")
                : QString();
            const int new3dIndex = createNew3dTab(titleHint, mode);
            switchedTab = true;

            if (sourceIs2d
                && sourceIndex >= 0 && sourceIndex < projectTabs_.size()
                && new3dIndex >= 0 && new3dIndex < projectTabs_.size()) {
                projectTabs_[sourceIndex].pairedTabIndex = new3dIndex;
                projectTabs_[new3dIndex].pairedTabIndex = sourceIndex;
            }
        }

        if (design3dManufactureCompartment_) {
            const bool showManufacture = (mode == UnifiedWorkspaceMode::Manufacture);
            design3dManufactureCompartment_->setVisible(showManufacture);
            if (showManufacture) {
                position3dManufactureCompartment();
                design3dManufactureCompartment_->raise();
            }
        }
        break;
    }
    }

    unifiedWorkspaceMode_ = mode;
    if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()) {
        projectTabs_[currentTabIndex_].unifiedWorkspaceMode = static_cast<int>(mode);
    }

    sync3dHudReservedMargins();
    syncUnifiedWorkspaceModeButtons();
}

void MainWindow::sync3dHudReservedMargins() {
    if (!designCanvas3d_) return;

    if (!designCanvas3dContainer_) {
        designCanvas3d_->setHudReservedMargins(0, 0, 0, 0);
        return;
    }

    // --- Top: reserve space for the tab bar overlay so the 3D viewport
    //     toolbar (view/shading buttons) is drawn below the tabs. ---
    int reserveTop = 0;
    if (projectTabsOverlay_ && projectTabsOverlay_->isVisible()
        && projectTabsOverlay_->parentWidget() == designCanvas3dContainer_) {
        reserveTop = projectTabsOverlay_->y() + projectTabsOverlay_->height();
    }

    // --- Left: reserve space for the left tool compartment. ---
    int reserveLeft = 0;
    if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()
        && leftToolCompartmentContainer_->parentWidget() == designCanvas3dContainer_) {
        reserveLeft = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 4;
    }

    // --- Right: reserve space for the 3D scene / manufacture panels. ---
    int leftMostVisible = designCanvas3dContainer_->width();
    auto considerCompartment = [&](QWidget *w) {
        if (w && w->isVisible()) {
            leftMostVisible = qMin(leftMostVisible, w->x());
        }
    };
    considerCompartment(design3dToolsCompartment_);
    considerCompartment(design3dManufactureCompartment_);

    const int gutter = 8;
    int reserveRight = 0;
    if (leftMostVisible < designCanvas3dContainer_->width()) {
        reserveRight = qMax(0, designCanvas3dContainer_->width() - leftMostVisible + gutter);
    }

    designCanvas3d_->setHudReservedMargins(reserveLeft, reserveTop, reserveRight, 0);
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
    const bool isShowingManufacture = (design3dManufactureCompartment_ && design3dManufactureCompartment_->isVisible());
    setUnifiedWorkspaceMode(isShowingManufacture ? UnifiedWorkspaceMode::Design3D
                                                 : UnifiedWorkspaceMode::Manufacture);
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
            store3dTabState();
        }
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::sceneModified, this, [this]() {
        record3dSceneChangeForUndo(QString(), QStringLiteral("canvas"));
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::manufactureOverlayRequested, this, [this]() {
        setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Manufacture);
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::sceneOverlayRequested, this, [this]() {
        if (!design3dSceneCompartmentOpen_) {
            toggle3dSceneCompartment();
        }
        if (design3dToolsDock_) {
            design3dToolsDock_->showPropertiesTab();
        }
        if (design3dToolsCompartment_ && design3dSceneCompartmentOpen_) {
            design3dToolsCompartment_->raise();
        }
    });

    connect(designCanvas3d_, &laserapp::Canvas3dWidget::sketchOverlayRequested, this, [this]() {
        if (!design3dSceneCompartmentOpen_) {
            toggle3dSceneCompartment();
        }
        if (design3dToolsDock_) {
            design3dToolsDock_->showSketchTab();
        }
        if (design3dToolsCompartment_ && design3dSceneCompartmentOpen_) {
            design3dToolsCompartment_->raise();
        }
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
        "   stop:0 rgba(18, 22, 32, 0.92), stop:0.5 rgba(12, 16, 24, 0.90),"
        "   stop:1 rgba(8, 10, 18, 0.87));"
        " border: 1px solid rgba(64, 180, 255, 0.14);"
        " border-top: 1px solid rgba(100, 200, 255, 0.20);"
        " border-radius: 10px;"
        "}"
    ));

    {
        auto *shadow = new QGraphicsDropShadowEffect(design3dToolsCompartment_);
        shadow->setBlurRadius(16);
        shadow->setOffset(0, 3);
        shadow->setColor(QColor(0, 0, 0, 78));
        design3dToolsCompartment_->setGraphicsEffect(shadow);
    }

    auto *compLayout = new QVBoxLayout(design3dToolsCompartment_);
    compLayout->setContentsMargins(2, 2, 2, 2);
    compLayout->setSpacing(6);

    auto *workspaceModeRow = new QWidget(design3dToolsCompartment_);
    auto *workspaceModeLayout = new QHBoxLayout(workspaceModeRow);
    workspaceModeLayout->setContentsMargins(8, 6, 8, 1);
    workspaceModeLayout->setSpacing(5);

    auto makeModeButton = [this]() {
        auto *btn = new QToolButton(design3dToolsCompartment_);
        btn->setCheckable(true);
        btn->setAutoExclusive(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setMinimumHeight(24);
        btn->setStyleSheet(QStringLiteral(
            "QToolButton {"
            "  color: rgba(155, 172, 200, 0.95);"
            "  background: rgba(14, 20, 30, 0.70);"
            "  border: 1px solid rgba(64, 180, 255, 0.22);"
            "  border-radius: 6px;"
            "  padding: 3px 8px;"
            "  font-size: 10px;"
            "  font-weight: 600;"
            "}"
            "QToolButton:hover {"
            "  background: rgba(24, 34, 52, 0.78);"
            "  border: 1px solid rgba(96, 198, 255, 0.40);"
            "}"
            "QToolButton:checked {"
            "  color: rgba(214, 236, 255, 0.98);"
            "  background: rgba(40, 86, 132, 0.68);"
            "  border: 1px solid rgba(112, 210, 255, 0.66);"
            "}"
            "QToolButton:disabled {"
            "  color: rgba(126, 138, 156, 0.78);"
            "  background: rgba(12, 16, 24, 0.48);"
            "  border: 1px solid rgba(72, 96, 126, 0.22);"
            "}"
        ));
        return btn;
    };

    workspaceMode2dButton_ = makeModeButton();
    workspaceMode2dButton_->setText(QStringLiteral("Cut 2D"));
    workspaceMode2dButton_->setToolTip(QStringLiteral("2D editing workspace (laser/cutter)"));

    workspaceMode3dButton_ = makeModeButton();
    workspaceMode3dButton_->setText(QStringLiteral("Design 3D"));
    workspaceMode3dButton_->setToolTip(QStringLiteral("3D modeling workspace"));

    workspaceModeManufactureButton_ = makeModeButton();
    workspaceModeManufactureButton_->setText(QStringLiteral("Manufacture"));
    workspaceModeManufactureButton_->setToolTip(QStringLiteral("Manufacturing workspace (print/CNC/laser output)"));

    workspaceModeLayout->addWidget(workspaceMode2dButton_);
    workspaceModeLayout->addWidget(workspaceMode3dButton_);
    workspaceModeLayout->addWidget(workspaceModeManufactureButton_);
    compLayout->addWidget(workspaceModeRow);

    connect(workspaceMode2dButton_, &QToolButton::clicked, this, [this]() {
        setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Laser2D);
    });
    connect(workspaceMode3dButton_, &QToolButton::clicked, this, [this]() {
        setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Design3D);
    });
    connect(workspaceModeManufactureButton_, &QToolButton::clicked, this, [this]() {
        setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Manufacture);
    });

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
    manufactureShadow->setBlurRadius(16);
    manufactureShadow->setOffset(0, 3);
    manufactureShadow->setColor(QColor(0, 0, 0, 78));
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
        syncUnifiedWorkspaceModeButtons();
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
        record3dSceneChangeForUndo(QString(), QStringLiteral("dock"));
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

int MainWindow::createNew3dTab(const QString &titleHint, UnifiedWorkspaceMode initialMode) {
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
    state.unifiedWorkspaceMode = static_cast<int>(initialMode);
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
    lastDesign3dTabIndex_ = currentTabIndex_;
    liveDesign3dTabIndex_ = currentTabIndex_;

    if (projectTabsBar_) {
        const QSignalBlocker blocker(projectTabsBar_);
        ensurePlusTab();
        const int insertAt = plusTabIndex() >= 0 ? plusTabIndex() : projectTabsBar_->count();
        projectTabsBar_->insertTab(insertAt, tabTitleForState(state));
        setTabIconForType(insertAt, TabType::Design3D);
        projectTabsBar_->setCurrentIndex(insertAt);
    }

    // Apply the new 3D tab state
    scene3dDoc_ = doc;
    undoStack_.clear();
    lastScene3dSnapshot_ = doc.serialize();
    switchCanvasForTabType(TabType::Design3D);
    unifiedWorkspaceMode_ = initialMode;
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

    state.unifiedWorkspaceMode = static_cast<int>(unifiedWorkspaceMode_);

    if (scene3dDoc_.has_value()) {
        // Save camera state from canvas
        if (designCanvas3d_) {
            scene3dDoc_->setCameraDistance(designCanvas3d_->cameraDistance());
            scene3dDoc_->setCameraYaw(designCanvas3d_->cameraYaw());
            scene3dDoc_->setCameraPitch(designCanvas3d_->cameraPitch());
            scene3dDoc_->setCameraTarget(designCanvas3d_->cameraTarget());
        }
        state.payload = scene3dDoc_->serialize();
        lastScene3dSnapshot_ = state.payload;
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
    undoStack_.clear();

    const bool canReuseLive3d = (currentTabIndex_ >= 0
        && currentTabIndex_ == liveDesign3dTabIndex_
        && scene3dDoc_.has_value()
        && lastScene3dSnapshot_ == state.payload);

    if (!canReuseLive3d) {
        scene3dDoc_ = laserapp::Scene3dDocument::deserialize(state.payload);
        lastScene3dSnapshot_ = state.payload;
    }

    currentPath_ = state.path;
    setDirty(state.dirty);

    switchCanvasForTabType(TabType::Design3D);
    update3dCanvasFromScene();

    UnifiedWorkspaceMode targetMode = UnifiedWorkspaceMode::Design3D;
    if (state.unifiedWorkspaceMode == static_cast<int>(UnifiedWorkspaceMode::Manufacture)) {
        targetMode = UnifiedWorkspaceMode::Manufacture;
    }

    if (targetMode == UnifiedWorkspaceMode::Manufacture) {
        if (design3dManufactureCompartment_) {
            design3dManufactureCompartment_->setVisible(true);
            position3dManufactureCompartment();
            design3dManufactureCompartment_->raise();
        }
    } else {
        if (design3dManufactureCompartment_) {
            design3dManufactureCompartment_->setVisible(false);
        }
    }

    unifiedWorkspaceMode_ = targetMode;
    liveDesign3dTabIndex_ = currentTabIndex_;
    sync3dHudReservedMargins();
    syncUnifiedWorkspaceModeButtons();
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

void MainWindow::record3dSceneChangeForUndo(const QString &sourceLabel, const QString &sourceKey) {
    if (!scene3dDoc_.has_value()) return;

    const QByteArray afterSnapshot = scene3dDoc_->serialize();
    if (scene3dUndoApplying_) {
        lastScene3dSnapshot_ = afterSnapshot;
        setDirty(true);
        store3dTabState();
        syncCurrentTabInfo();
        return;
    }

    if (lastScene3dSnapshot_.isEmpty()) {
        lastScene3dSnapshot_ = afterSnapshot;
        setDirty(true);
        store3dTabState();
        syncCurrentTabInfo();
        return;
    }

    if (afterSnapshot != lastScene3dSnapshot_) {
        QString effectiveLabel;
        QString mergeKey = sourceKey.trimmed();

        auto sourcePrefixFor = [&](const QString &featureLabel, const QString &kind) {
            const QString explicitLabel = sourceLabel.trimmed();
            if (!explicitLabel.isEmpty()) return explicitLabel;

            const QString key = sourceKey.trimmed().toLower();
            if (key == QStringLiteral("canvas")) {
                if (featureLabel.startsWith(QStringLiteral("Move Sketch"), Qt::CaseInsensitive)) {
                    return QStringLiteral("Canvas Drag");
                }
                if (featureLabel.contains(QStringLiteral("Delete Sketch"), Qt::CaseInsensitive)) {
                    return QStringLiteral("Canvas Delete");
                }
                if (kind == QStringLiteral("sketch")) {
                    return QStringLiteral("Canvas Sketch");
                }
                return QStringLiteral("Canvas");
            }

            if (key == QStringLiteral("dock")) {
                if (featureLabel.startsWith(QStringLiteral("Edit Sketch"), Qt::CaseInsensitive)) {
                    return QStringLiteral("Dock Numeric");
                }
                if (featureLabel.startsWith(QStringLiteral("Add Sketch"), Qt::CaseInsensitive)
                    || featureLabel.contains(QStringLiteral("Set Active Sketch Plane"), Qt::CaseInsensitive)
                    || kind == QStringLiteral("sketch")) {
                    return QStringLiteral("Dock Sketch");
                }
                return QStringLiteral("Dock");
            }

            return QStringLiteral("Edit 3D");
        };

        const auto &features = scene3dDoc_->features();
        if (!features.isEmpty()) {
            const auto &lastFeature = features.constLast();

            QString featureLabel = lastFeature.label.trimmed();
            if (featureLabel.isEmpty()) {
                if (lastFeature.kind == QStringLiteral("sketch")) {
                    featureLabel = QStringLiteral("Edit Sketch");
                } else if (lastFeature.kind == QStringLiteral("transform")) {
                    featureLabel = QStringLiteral("Transform Object");
                } else if (lastFeature.kind == QStringLiteral("create")) {
                    featureLabel = QStringLiteral("Create Object");
                } else if (lastFeature.kind == QStringLiteral("boolean")) {
                    featureLabel = QStringLiteral("Boolean Operation");
                } else {
                    featureLabel = QStringLiteral("Edit 3D Scene");
                }
            }

            const QString sourcePrefix = sourcePrefixFor(featureLabel, lastFeature.kind.trimmed());
            effectiveLabel = sourcePrefix.isEmpty()
                ? featureLabel
                : QStringLiteral("%1: %2").arg(sourcePrefix, featureLabel);

            int objectId = lastFeature.objectId;
            int entityId = -1;
            int planeId = -1;
            QString featureKind = lastFeature.kind.trimmed();

            if (!lastFeature.detailJson.trimmed().isEmpty()) {
                const QJsonDocument detailDoc = QJsonDocument::fromJson(lastFeature.detailJson.toUtf8());
                if (detailDoc.isObject()) {
                    const QJsonObject detail = detailDoc.object();
                    if (detail.contains(QStringLiteral("objectId"))) objectId = detail.value(QStringLiteral("objectId")).toInt(objectId);
                    if (detail.contains(QStringLiteral("entityId"))) entityId = detail.value(QStringLiteral("entityId")).toInt(-1);
                    if (detail.contains(QStringLiteral("planeId"))) planeId = detail.value(QStringLiteral("planeId")).toInt(-1);
                }
            }

            mergeKey = QStringLiteral("%1|%2|obj:%3|ent:%4|pln:%5")
                .arg(mergeKey,
                     featureKind.isEmpty() ? QStringLiteral("scene") : featureKind,
                     QString::number(objectId),
                     QString::number(entityId),
                     QString::number(planeId));
        } else {
            const QString sourcePrefix = sourcePrefixFor(QStringLiteral("Edit 3D Scene"), QString());
            effectiveLabel = sourcePrefix.isEmpty() ? QStringLiteral("Edit 3D Scene")
                                                    : QStringLiteral("%1: Edit 3D Scene").arg(sourcePrefix);
            if (mergeKey.isEmpty()) mergeKey = QStringLiteral("scene");
            mergeKey = QStringLiteral("%1|scene").arg(mergeKey);
        }

        undoStack_.push(new ReplaceScene3dCommand(this,
                                                  effectiveLabel,
                                                  lastScene3dSnapshot_,
                                                  afterSnapshot,
                                                  mergeKey));

        if (QStatusBar *sb = statusBar()) {
            sb->showMessage(QStringLiteral("Next Undo: %1").arg(effectiveLabel), 2200);
        }
        return;
    }

    setDirty(true);
    store3dTabState();
    syncCurrentTabInfo();
}

// ---------------------------------------------------------------------------
// switchCanvasForTabType — Swap the central widget between 2D and 3D
// ---------------------------------------------------------------------------

void MainWindow::switchCanvasForTabType(TabType type) {
    if (!centralStack_) return;

    // Helper: reparent a floating overlay to a new host, preserving position.
    auto migrateOverlay = [](QWidget *overlay, QWidget *targetHost) {
        if (!overlay || !targetHost) return;
        const QPoint lastPos = overlay->pos();
        if (overlay->parentWidget() != targetHost) {
            overlay->setParent(targetHost);
            overlay->move(lastPos);
        }
        overlay->show();
        overlay->raise();
    };

    // Helper: remove a widget from any layout it belongs to (does NOT delete).
    auto removeFromLayout = [](QWidget *w) {
        if (!w) return;
        QWidget *parent = w->parentWidget();
        if (parent && parent->layout()) {
            parent->layout()->removeWidget(w);
        }
    };

    if (type == TabType::Design3D) {
        setup3dCanvasContainer();

        // --- Migrate shared overlays to the 3D container so they stay visible ---

        // 1) Tab bar overlay
        migrateOverlay(projectTabsOverlay_, designCanvas3dContainer_);

        // 2) Left tool strip: hide it in 3D mode because Canvas3dWidget has
        //    its own Tool3dCompartment ("CREATE" panel) on the left.
        //    We keep it parented to canvasContainer_ but just hide it.
        if (leftToolCompartmentContainer_) {
            removeFromLayout(leftToolCompartmentContainer_);
            leftToolCompartmentContainer_->hide();
        }

        // 3) Menu compartment (hamburger menu popup) – migrate to 3D container
        //    so the hamburger button in the tab bar overlay still works.
        if (menuCompartment_ && designCanvas3dContainer_) {
            const QPoint pos = menuCompartment_->pos();
            if (menuCompartment_->parentWidget() != designCanvas3dContainer_) {
                menuCompartment_->setParent(designCanvas3dContainer_);
                menuCompartment_->move(pos);
            }
            // Keep current visibility (only shown when hamburger is checked)
            menuCompartment_->raise();
        }

        // Layer palette doesn't apply in 3D mode — just hide it
        if (layerPaletteOverlay_) {
            layerPaletteOverlay_->hide();
        }

        // Swap the stacked widget to the 3D canvas
        if (centralStack_->currentWidget() != designCanvas3dContainer_) {
            centralStack_->setCurrentWidget(designCanvas3dContainer_);
        }

        // Ensure overlays are visible and on top after the swap
        if (projectTabsOverlay_) {
            projectTabsOverlay_->show();
            projectTabsOverlay_->raise();
        }

        update3dDockVisibility(true);

        // Auto-open the 3D scene properties panel on first switch so the user
        // sees a proper workspace instead of a bare canvas.
        if (!design3dSceneCompartmentOpen_ && design3dToolsCompartment_) {
            design3dSceneCompartmentOpen_ = true;
            design3dToolsCompartment_->setVisible(true);
        }

        // Deferred: reposition overlays once the layout has settled (sizes are
        // 0 on first show until a layout pass completes).
        QTimer::singleShot(0, this, [this]() {
            if (!designCanvas3dContainer_) return;
            // Center the tab bar
            if (projectTabsOverlay_) {
                projectTabsOverlay_->adjustSize();
                const int cx = (designCanvas3dContainer_->width() - projectTabsOverlay_->width()) / 2;
                projectTabsOverlay_->move(qMax(0, cx), 12);
                projectTabsOverlay_->show();
                projectTabsOverlay_->raise();
            }
            // Position the 3D scene panel
            if (design3dToolsCompartment_ && design3dSceneCompartmentOpen_) {
                design3dToolsCompartment_->adjustSize();
                const int margin = 12;
                const int x = qMax(margin,
                    designCanvas3dContainer_->width() - design3dToolsCompartment_->width() - margin);
                design3dToolsCompartment_->move(x, 52);
                design3dToolsCompartment_->raise();
            }
            sync3dHudReservedMargins();
        });
    } else {
        // --- Returning to 2D: migrate overlays back to canvasContainer_ ---

        migrateOverlay(projectTabsOverlay_, canvasContainer_);
        migrateOverlay(layerPaletteOverlay_, canvasContainer_);

        // Restore the 2D left tool strip (hidden during 3D mode) back into
        // canvasContainer_'s grid layout.
        if (leftToolCompartmentContainer_ && canvasContainer_) {
            if (leftToolCompartmentContainer_->parentWidget() != canvasContainer_) {
                leftToolCompartmentContainer_->setParent(canvasContainer_);
            }
            if (auto *grid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
                grid->addWidget(leftToolCompartmentContainer_, 1, 1,
                                Qt::AlignLeft | Qt::AlignTop);
            }
            leftToolCompartmentContainer_->show();
            leftToolCompartmentContainer_->raise();
        }

        // Put menu compartment back on 2D container
        if (menuCompartment_ && canvasContainer_) {
            const QPoint pos = menuCompartment_->pos();
            if (menuCompartment_->parentWidget() != canvasContainer_) {
                menuCompartment_->setParent(canvasContainer_);
                menuCompartment_->move(pos);
            }
            menuCompartment_->raise();
        }

        // Swap the stacked widget back to the 2D canvas
        if (centralStack_->currentWidget() != canvasContainer_) {
            centralStack_->setCurrentWidget(canvasContainer_);
        }

        // Ensure overlays are visible after swap
        if (projectTabsOverlay_) {
            projectTabsOverlay_->show();
            projectTabsOverlay_->raise();
        }

        update3dDockVisibility(false);
        unifiedWorkspaceMode_ = UnifiedWorkspaceMode::Laser2D;
        if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()
            && projectTabs_[currentTabIndex_].tabType == TabType::Laser2D) {
            lastLaser2dTabIndex_ = currentTabIndex_;
        }
    }

    syncUnifiedWorkspaceModeButtons();

    // Brief status bar feedback so users know which workspace mode is active
    statusBar()->showMessage(
        type == TabType::Design3D
            ? QStringLiteral("\u25A6  3D Design Workspace")
            : QStringLiteral("\u25A1  2D Laser Workspace"),
        2500);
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
        }

        if (design3dManufactureCompartment_) {
            const bool showManufacture = show3d && (unifiedWorkspaceMode_ == UnifiedWorkspaceMode::Manufacture);
            design3dManufactureCompartment_->setVisible(showManufacture);
            if (showManufacture) {
                position3dManufactureCompartment();
                design3dManufactureCompartment_->raise();
            }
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

