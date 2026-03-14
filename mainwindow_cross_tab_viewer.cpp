// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "canvas_3d_widget.h"
#include "project_serializer.h"

#include <QComboBox>
#include <QDockWidget>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {

QString crossTabDisplayTitle(const MainWindow::ProjectTabState &state, int index) {
    const QString type = (state.tabType == MainWindow::TabType::Design3D)
        ? QStringLiteral("3D")
        : QStringLiteral("2D");
    const QString title = state.title.trimmed().isEmpty()
        ? QStringLiteral("Untitled")
        : state.title;
    return QStringLiteral("%1 · Tab %2 · %3").arg(type).arg(index + 1).arg(title);
}

} // namespace

void MainWindow::ensureCrossTabViewerDock() {
    if (crossTabViewerDock_) return;

    crossTabViewerDock_ = new QDockWidget(QStringLiteral("Cross-Tab Viewer"), this);
    crossTabViewerDock_->setObjectName(QStringLiteral("CrossTabViewerDock"));
    crossTabViewerDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto *host = new QWidget(crossTabViewerDock_);
    auto *layout = new QVBoxLayout(host);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    auto *titleLabel = new QLabel(QStringLiteral("Cross-tab pairing scaffold"), host);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    layout->addWidget(titleLabel);

    auto *primaryLabel = new QLabel(QStringLiteral("Current tab"), host);
    layout->addWidget(primaryLabel);

    crossTabViewerPrimaryCombo_ = new QComboBox(host);
    crossTabViewerPrimaryCombo_->setEnabled(false);
    layout->addWidget(crossTabViewerPrimaryCombo_);

    auto *secondaryLabel = new QLabel(QStringLiteral("Compatible target tab"), host);
    layout->addWidget(secondaryLabel);

    crossTabViewerSecondaryCombo_ = new QComboBox(host);
    layout->addWidget(crossTabViewerSecondaryCombo_);

    auto *buttonsRow = new QWidget(host);
    auto *buttonsLayout = new QHBoxLayout(buttonsRow);
    buttonsLayout->setContentsMargins(0, 0, 0, 0);
    buttonsLayout->setSpacing(6);

    auto *openTargetButton = new QPushButton(QStringLiteral("Open Target"), buttonsRow);
    auto *linkPairButton = new QPushButton(QStringLiteral("Link Pair"), buttonsRow);

    buttonsLayout->addWidget(openTargetButton);
    buttonsLayout->addWidget(linkPairButton);
    layout->addWidget(buttonsRow);

    crossTabViewerRenderHost_ = new QWidget(host);
    auto *renderLayout = new QVBoxLayout(crossTabViewerRenderHost_);
    renderLayout->setContentsMargins(0, 2, 0, 0);
    renderLayout->setSpacing(0);

    crossTabViewer2dView_ = new SvgView(crossTabViewerRenderHost_);
    crossTabViewer2dView_->setObjectName(QStringLiteral("CrossTabViewer2dView"));
    crossTabViewer2dView_->setInteractive(false);
    crossTabViewer2dView_->setDragMode(QGraphicsView::NoDrag);
    crossTabViewer2dView_->setTool(SvgView::Tool::Select);
    crossTabViewer2dView_->setWorkspaceModeButtonsVisible(false);
    crossTabViewer2dView_->setProcessButtonVisible(false);
    crossTabViewer2dView_->setMinimumHeight(220);
    crossTabViewer2dView_->hide();
    renderLayout->addWidget(crossTabViewer2dView_);

    crossTabViewer3dView_ = new laserapp::Canvas3dWidget(crossTabViewerRenderHost_);
    crossTabViewer3dView_->setObjectName(QStringLiteral("CrossTabViewer3dView"));
    crossTabViewer3dView_->setHudReservedMargins(0, 0, 0, 0);
    crossTabViewer3dView_->setMinimumHeight(220);
    crossTabViewer3dView_->hide();
    renderLayout->addWidget(crossTabViewer3dView_);

    layout->addWidget(crossTabViewerRenderHost_, 1);

    crossTabViewerHintLabel_ = new QLabel(host);
    crossTabViewerHintLabel_->setWordWrap(true);
    layout->addWidget(crossTabViewerHintLabel_);

    connect(crossTabViewerSecondaryCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        refreshCrossTabViewerPane();
    });

    connect(openTargetButton, &QPushButton::clicked, this, [this]() {
        if (!crossTabViewerSecondaryCombo_) return;
        const int target = crossTabViewerSecondaryCombo_->currentData().toInt();
        if (target >= 0 && target < projectTabs_.size() && target != currentTabIndex_) {
            switchToTab(target);
        }
    });

    connect(linkPairButton, &QPushButton::clicked, this, [this]() {
        if (!crossTabViewerSecondaryCombo_) return;
        if (currentTabIndex_ < 0 || currentTabIndex_ >= projectTabs_.size()) return;

        const int target = crossTabViewerSecondaryCombo_->currentData().toInt();
        if (target < 0 || target >= projectTabs_.size() || target == currentTabIndex_) return;

        projectTabs_[currentTabIndex_].pairedTabIndex = target;
        projectTabs_[target].pairedTabIndex = currentTabIndex_;
        refreshCrossTabViewerPane();

        if (statusBar()) {
            statusBar()->showMessage(QStringLiteral("Linked tab %1 with tab %2")
                .arg(currentTabIndex_ + 1)
                .arg(target + 1), 2200);
        }
    });

    connect(crossTabViewerDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (toggleCrossTabViewerPaneAction_ && toggleCrossTabViewerPaneAction_->isChecked() != visible) {
            const QSignalBlocker blocker(toggleCrossTabViewerPaneAction_);
            toggleCrossTabViewerPaneAction_->setChecked(visible);
        }
        if (visible) {
            refreshCrossTabViewerPane();
        }
    });

    crossTabViewerDock_->setWidget(host);
    // Hide before addDockWidget — same rationale as operationsDock_.
    crossTabViewerDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, crossTabViewerDock_);
}

void MainWindow::refreshCrossTabViewerPane() {
    if (!crossTabViewerDock_ || !crossTabViewerPrimaryCombo_ || !crossTabViewerSecondaryCombo_ || !crossTabViewerHintLabel_) {
        return;
    }

    const QSignalBlocker blockerPrimary(crossTabViewerPrimaryCombo_);
    const QSignalBlocker blockerSecondary(crossTabViewerSecondaryCombo_);

    crossTabViewerPrimaryCombo_->clear();
    crossTabViewerSecondaryCombo_->clear();

    auto clearDockViews = [this]() {
        if (crossTabViewer2dView_) crossTabViewer2dView_->hide();
        if (crossTabViewer3dView_) {
            crossTabViewer3dView_->setScene(nullptr);
            crossTabViewer3dView_->hide();
        }
        crossTabViewerScene3dDoc_.reset();
        crossTabViewer3dSourceTabIndex_ = -1;
    };

    auto clearWorkspaceViews = [this]() {
        if (centralWorkspaceCompanion2dView_) centralWorkspaceCompanion2dView_->hide();
        if (centralWorkspaceCompanion3dView_) {
            centralWorkspaceCompanion3dView_->setScene(nullptr);
            centralWorkspaceCompanion3dView_->hide();
        }
        centralWorkspaceCompanionScene3dDoc_.reset();
        centralWorkspaceCompanion3dSourceTabIndex_ = -1;
    };

    auto setWorkspacePaneVisible = [this](bool visible) {
        if (!centralWorkspaceCompanionPane_ || !centralWorkspaceSplitter_) return;
        if (visible) {
            if (!centralWorkspaceCompanionPane_->isVisible()) {
                centralWorkspaceCompanionPane_->show();
            }
            const int total = qMax(1, centralWorkspaceSplitter_->width());
            const double ratio = qBound(0.20, centralWorkspaceCompanionRatio_, 0.60);
            const int right = qMax(320, int(double(total) * ratio));
            centralWorkspaceSplitter_->setSizes({qMax(1, total - right), right});
        } else {
            const QList<int> sizes = centralWorkspaceSplitter_->sizes();
            if (sizes.size() >= 2) {
                const int total = sizes.at(0) + sizes.at(1);
                if (total > 0 && sizes.at(1) > 0) {
                    centralWorkspaceCompanionRatio_ = qBound(0.20, double(sizes.at(1)) / double(total), 0.60);
                    QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
                    settings.setValue(QStringLiteral("ui/centralWorkspaceCompanionRatio"), centralWorkspaceCompanionRatio_);
                }
            }
            centralWorkspaceCompanionPane_->hide();
            centralWorkspaceSplitter_->setSizes({1, 0});
        }
    };

    const bool workspaceSplitEnabled = toggleCrossTabViewerPaneAction_ && toggleCrossTabViewerPaneAction_->isChecked();

    if (currentTabIndex_ < 0 || currentTabIndex_ >= projectTabs_.size()) {
        crossTabViewerHintLabel_->setText(QStringLiteral("No active tab available."));
        crossTabViewerSecondaryCombo_->setEnabled(false);
        clearDockViews();
        clearWorkspaceViews();
        setWorkspacePaneVisible(false);
        return;
    }

    const auto &current = projectTabs_[currentTabIndex_];
    crossTabViewerPrimaryCombo_->addItem(crossTabDisplayTitle(current, currentTabIndex_), currentTabIndex_);

    const TabType desiredType = (current.tabType == TabType::Design3D)
        ? TabType::Laser2D
        : TabType::Design3D;

    int preferredTargetRow = -1;
    for (int i = 0; i < projectTabs_.size(); ++i) {
        if (i == currentTabIndex_) continue;
        const auto &state = projectTabs_[i];
        if (state.tabType != desiredType) continue;

        if (i == current.pairedTabIndex) {
            preferredTargetRow = crossTabViewerSecondaryCombo_->count();
        }
        crossTabViewerSecondaryCombo_->addItem(crossTabDisplayTitle(state, i), i);
    }

    const bool hasTargets = crossTabViewerSecondaryCombo_->count() > 0;
    crossTabViewerSecondaryCombo_->setEnabled(hasTargets);

    if (hasTargets && preferredTargetRow >= 0) {
        crossTabViewerSecondaryCombo_->setCurrentIndex(preferredTargetRow);
    }

    if (!hasTargets) {
        crossTabViewerHintLabel_->setText(QStringLiteral("No compatible target tab found. Create a %1 tab to pair with this one.")
            .arg(desiredType == TabType::Design3D ? QStringLiteral("3D") : QStringLiteral("2D")));
        clearDockViews();
        clearWorkspaceViews();
        setWorkspacePaneVisible(false);
        return;
    }

    const int currentTarget = crossTabViewerSecondaryCombo_->currentData().toInt();
    if (currentTarget < 0 || currentTarget >= projectTabs_.size()) {
        crossTabViewerHintLabel_->setText(QStringLiteral("Select a target tab to pair."));
        clearDockViews();
        clearWorkspaceViews();
        setWorkspacePaneVisible(false);
        return;
    }

    const auto &targetState = projectTabs_[currentTarget];
    if (targetState.tabType == TabType::Design3D) {
        std::optional<laserapp::Scene3dDocument> doc;
        if (targetState.liveScene3dDoc.has_value()) {
            doc = targetState.liveScene3dDoc->clone();
        } else if (!targetState.payload.isEmpty()) {
            doc = laserapp::Scene3dDocument::deserialize(targetState.payload);
        }

        if (doc.has_value() && crossTabViewer3dView_) {
            crossTabViewerScene3dDoc_ = doc->clone();
            crossTabViewer3dView_->setScene(&(*crossTabViewerScene3dDoc_));
            crossTabViewer3dView_->rebuildFromScene();
            crossTabViewer3dView_->show();
            crossTabViewer3dSourceTabIndex_ = currentTarget;
            if (crossTabViewer2dView_) crossTabViewer2dView_->hide();

            if (centralWorkspaceCompanion3dView_) {
                centralWorkspaceCompanionScene3dDoc_ = doc->clone();
                centralWorkspaceCompanion3dView_->setScene(&(*centralWorkspaceCompanionScene3dDoc_));
                centralWorkspaceCompanion3dView_->rebuildFromScene();
                centralWorkspaceCompanion3dView_->show();
                centralWorkspaceCompanion3dSourceTabIndex_ = currentTarget;
            }
            if (centralWorkspaceCompanion2dView_) centralWorkspaceCompanion2dView_->hide();
            setWorkspacePaneVisible(workspaceSplitEnabled);
            syncCompanion3dCameraFromActiveCanvas();

            crossTabViewerHintLabel_->setText(QStringLiteral("Side-by-side active: viewing 3D companion from tab %1 while editing this tab.")
                .arg(currentTarget + 1));
        } else {
            clearDockViews();
            clearWorkspaceViews();
            setWorkspacePaneVisible(false);
            crossTabViewerHintLabel_->setText(QStringLiteral("Paired 3D tab %1 has no renderable scene yet.")
                .arg(currentTarget + 1));
        }
        return;
    }

    std::optional<laserapp::SvgDocument> doc2d;
    if (currentTarget == currentTabIndex_ && structuredDoc_.has_value()) {
        doc2d = structuredDoc_;
    } else if (currentTarget == liveLaser2dTabIndex_ && structuredDoc_.has_value()) {
        doc2d = structuredDoc_;
    } else if (targetState.payloadIsProject && !targetState.payload.isEmpty()) {
        auto result = laserapp::deserializeProject(targetState.payload);
        if (result.success()) {
            doc2d = result.doc;
        }
    }

    if (doc2d.has_value() && crossTabViewer2dView_) {
        crossTabViewer2dView_->showStructured(*doc2d,
            [](int, QPointF, QPointF) {},
            false);
        crossTabViewer2dView_->fitToView();
        crossTabViewer2dView_->show();
        if (crossTabViewer3dView_) {
            crossTabViewer3dView_->setScene(nullptr);
            crossTabViewer3dView_->hide();
        }
        crossTabViewerScene3dDoc_.reset();
        crossTabViewer3dSourceTabIndex_ = -1;

        if (centralWorkspaceCompanion2dView_) {
            centralWorkspaceCompanion2dView_->showStructured(*doc2d,
                [](int, QPointF, QPointF) {},
                false);
            centralWorkspaceCompanion2dView_->fitToView();
            centralWorkspaceCompanion2dView_->show();
        }
        if (centralWorkspaceCompanion3dView_) {
            centralWorkspaceCompanion3dView_->setScene(nullptr);
            centralWorkspaceCompanion3dView_->hide();
        }
        centralWorkspaceCompanionScene3dDoc_.reset();
        centralWorkspaceCompanion3dSourceTabIndex_ = -1;
        setWorkspacePaneVisible(workspaceSplitEnabled);

        crossTabViewerHintLabel_->setText(QStringLiteral("Side-by-side active: viewing 2D companion from tab %1 while editing this tab.")
            .arg(currentTarget + 1));
    } else {
        clearDockViews();
        clearWorkspaceViews();
        setWorkspacePaneVisible(false);
        crossTabViewerHintLabel_->setText(QStringLiteral("Paired 2D tab %1 could not be rendered in companion view.")
            .arg(currentTarget + 1));
    }
}

void MainWindow::toggleCrossTabViewerPane(bool on) {
    ensureCrossTabViewerDock();

    if (!crossTabViewerDock_) return;

    if (on) {
        refreshCrossTabViewerPane();
        crossTabViewerDock_->show();
        crossTabViewerDock_->raise();
    } else {
        crossTabViewerDock_->hide();
        if (centralWorkspaceCompanionPane_ && centralWorkspaceSplitter_) {
            centralWorkspaceCompanionPane_->hide();
            centralWorkspaceSplitter_->setSizes({1, 0});
        }
        if (centralWorkspaceCompanion2dView_) centralWorkspaceCompanion2dView_->hide();
        if (centralWorkspaceCompanion3dView_) {
            centralWorkspaceCompanion3dView_->setScene(nullptr);
            centralWorkspaceCompanion3dView_->hide();
        }
        centralWorkspaceCompanionScene3dDoc_.reset();
        centralWorkspaceCompanion3dSourceTabIndex_ = -1;
    }
}

void MainWindow::syncCompanion3dCameraFromActiveCanvas() {
    if (!designCanvas3d_) return;
    if (liveDesign3dTabIndex_ < 0 || liveDesign3dTabIndex_ >= projectTabs_.size()) return;

    auto syncTarget = [this](laserapp::Canvas3dWidget *target,
                             std::optional<laserapp::Scene3dDocument> *doc,
                             int sourceTabIndex) {
        if (!target || !doc || !doc->has_value()) return;
        if (sourceTabIndex != liveDesign3dTabIndex_) return;

        const float camDist = designCanvas3d_->cameraDistance();
        const float camYaw = designCanvas3d_->cameraYaw();
        const float camPitch = designCanvas3d_->cameraPitch();
        const QVector3D camTarget = designCanvas3d_->cameraTarget();

        target->setCameraDistance(camDist);
        target->setCameraYaw(camYaw);
        target->setCameraPitch(camPitch);
        target->setCameraTarget(camTarget);

        doc->value().setCameraDistance(camDist);
        doc->value().setCameraYaw(camYaw);
        doc->value().setCameraPitch(camPitch);
        doc->value().setCameraTarget(camTarget);
    };

    syncTarget(crossTabViewer3dView_,
               &crossTabViewerScene3dDoc_,
               crossTabViewer3dSourceTabIndex_);
    syncTarget(centralWorkspaceCompanion3dView_,
               &centralWorkspaceCompanionScene3dDoc_,
               centralWorkspaceCompanion3dSourceTabIndex_);
}
