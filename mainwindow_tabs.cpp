// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// mainwindow_tabs.cpp - Tab management functions for MainWindow
#include "mainwindow.h"
#include "profiles_manager.h"
#include "project_serializer.h"
#include "svg_view.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "design_3d_dock.h"
#include <QFileInfo>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QTimer>

// ---------------------------------------------------------------------------
// Tab-type icon helpers (small 14×14 painted indicators)
// ---------------------------------------------------------------------------

static QIcon make2dTabIcon() {
	QPixmap pm(14, 14);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	// Cyan square outline — represents 2D vector workspace
	p.setPen(QPen(QColor(0, 200, 220), 1.6));
	p.setBrush(QColor(0, 200, 220, 40));
	p.drawRoundedRect(QRectF(2, 2, 10, 10), 2, 2);
	p.end();
	return QIcon(pm);
}

static QIcon make3dTabIcon() {
	QPixmap pm(14, 14);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	// Orange cube outline — represents 3D modeling workspace
	p.setPen(QPen(QColor(255, 160, 40), 1.6));
	p.setBrush(QColor(255, 160, 40, 50));
	// Front face
	p.drawRoundedRect(QRectF(2, 4, 8, 8), 1.5, 1.5);
	// Top face (parallelogram hint)
	const QPointF top[] = {
		{2, 4}, {5, 1.5}, {13, 1.5}, {10, 4}
	};
	p.drawPolygon(top, 4);
	// Right face
	const QPointF right[] = {
		{10, 4}, {13, 1.5}, {13, 9.5}, {10, 12}
	};
	p.drawPolygon(right, 4);
	p.end();
	return QIcon(pm);
}

// ============================================================================
// Tab Title and Window Title Management
// ============================================================================

void MainWindow::updateWindowTitleFromTab() {
	QString name = QStringLiteral("Untitled");
	bool dirty = dirty_;

	if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()) {
		const auto &state = projectTabs_[currentTabIndex_];
		name = state.path.isEmpty() ? state.title : QFileInfo(state.path).fileName();
		dirty = state.dirty;
	}

	if (name.isEmpty()) name = QStringLiteral("Untitled");

	setWindowTitle(QStringLiteral("AxisGlam - %1%2").arg(name, dirty ? QStringLiteral("*") : QString()));
}

void MainWindow::syncCurrentTabInfo() {
	if (currentTabIndex_ < 0 || currentTabIndex_ >= projectTabs_.size()) {
		return;
	}

	auto &state = projectTabs_[currentTabIndex_];
	state.path = currentPath_;
	state.dirty = dirty_;

	if (!currentPath_.isEmpty()) {
		state.title = QFileInfo(currentPath_).fileName();
	} else if (state.title.isEmpty()) {
		state.title = QStringLiteral("Untitled %1").arg(qMax(1, untitledCounter_));
	}

	if (projectTabsBar_) {
		projectTabsBar_->setTabText(currentTabIndex_, tabTitleForState(state));
	}
}

QString MainWindow::tabTitleForState(const ProjectTabState &state) const {
	QString base = state.path.isEmpty() ? state.title : QFileInfo(state.path).fileName();

	if (base.isEmpty()) {
		base = QStringLiteral("Untitled");
	}

	return state.dirty ? QStringLiteral("%1*").arg(base) : base;
}

// Set the correct colour-coded icon on a tab so 2D and 3D are instantly
// distinguishable without needing Unicode prefixes in the title text.
void MainWindow::setTabIconForType(int index, TabType type) {
	if (!projectTabsBar_ || index < 0 || index >= projectTabsBar_->count()) return;

	static const QIcon icon2d = make2dTabIcon();
	static const QIcon icon3d = make3dTabIcon();

	projectTabsBar_->setTabIcon(index, type == TabType::Design3D ? icon3d : icon2d);
}

// ============================================================================
// Plus Tab Management
// ============================================================================

int MainWindow::plusTabIndex() const {
	if (!projectTabsBar_) return -1;
	return projectTabsBar_->count() - 1;
}

bool MainWindow::isPlusTabIndex(int idx) const {
	return projectTabsBar_ && idx >= 0 && idx == plusTabIndex();
}

void MainWindow::ensurePlusTab() {
	if (!projectTabsBar_) return;

	const QSignalBlocker blocker(projectTabsBar_);

	if (projectTabsBar_->count() == 0) {
		projectTabsBar_->addTab(QStringLiteral("+"));
	} else if (projectTabsBar_->tabText(plusTabIndex()) != QLatin1String("+")) {
		projectTabsBar_->addTab(QStringLiteral("+"));
	}

	const int idx = plusTabIndex();
	if (idx >= 0) {
		projectTabsBar_->setTabToolTip(idx, QStringLiteral("New Tab"));
		projectTabsBar_->setTabWhatsThis(idx, QStringLiteral("New Tab"));
		// Hide close button on the "+" tab
		projectTabsBar_->setTabButton(idx, QTabBar::RightSide, nullptr);
		projectTabsBar_->setTabButton(idx, QTabBar::LeftSide, nullptr);
	}
}

// ============================================================================
// Project Metadata Management
// ============================================================================

laserapp::ProjectMetadata MainWindow::buildProjectMetadataForCurrent(const laserapp::SvgDocument &doc) const {
	laserapp::ProjectMetadata metadata = laserapp::createDefaultMetadata();

	metadata.documentUnits = (documentUnits_ == DocumentUnits::Inches) ? QStringLiteral("inches") : QStringLiteral("mm");
	metadata.activeLayerIndex = activeLayerIndex_;
	metadata.showPropertiesPanel = showPropertiesPanel_;

	if (preview_) {
		metadata.viewportCenter = preview_->mapToScene(preview_->viewport()->rect().center());
		metadata.viewportScale = preview_->transform().m11();
		metadata.selectedShapeIndices = preview_->selectedShapeIndices();
		metadata.activeTool = static_cast<int>(preview_->tool());
		metadata.snapEnabled = snapAction_ ? snapAction_->isChecked() : snapEnabled_;
		metadata.snapToObjectsEnabled = preview_->isSnapToObjectsEnabled();
		metadata.snapDistanceMm = preview_->snapDistanceMm();
		metadata.snapDiagnosticsEnabled = preview_->isSnapDiagnosticsEnabled();
		metadata.gridEnabled = preview_->isGridEnabled();
		metadata.gridStepMm = preview_->gridStep();
		metadata.gridStyle = preview_->gridStyle();
		metadata.gridOpacity = preview_->gridOpacity();
		metadata.gridGlowIntensity = preview_->gridGlowIntensity();
		metadata.gridColor = preview_->gridColor();
		metadata.kerfPreviewEnabled = preview_->isKerfPreviewEnabled();
		metadata.pathOrderVisible = preview_->isPathOrderVisible();
	}

	return metadata;
}

void MainWindow::applyProjectMetadataToCurrent(const laserapp::ProjectMetadata &metadata) {
	if (metadata.documentUnits == QLatin1String("inches")) {
		setDocumentUnits(DocumentUnits::Inches);
	} else {
		setDocumentUnits(DocumentUnits::Millimeters);
	}

	activeLayerIndex_ = metadata.activeLayerIndex;
	showPropertiesPanel_ = metadata.showPropertiesPanel;

	if (preview_) {
		const double minReasonableViewportScale = 0.35; // 35%
		const double maxReasonableViewportScale = 64.0; // 6400%
		bool appliedStoredScale = false;

		if (metadata.viewportScale > 0.0) {
			if (metadata.viewportScale >= minReasonableViewportScale) {
				const double clampedScale = qBound(minReasonableViewportScale,
					metadata.viewportScale,
					maxReasonableViewportScale);
				QTransform t = preview_->transform();
				t.setMatrix(clampedScale, t.m12(), t.m13(),
							t.m21(), clampedScale, t.m23(),
							t.m31(), t.m32(), t.m33());
				preview_->setTransform(t);
				appliedStoredScale = true;
			}
		}

		if (!appliedStoredScale) {
			// Best default UX for unknown/corrupted scale is to frame content to viewport.
			preview_->fitToView();
		}

		if (!metadata.viewportCenter.isNull()) {
			preview_->centerOn(metadata.viewportCenter);
		}

		preview_->setSelectedShapeIndices(metadata.selectedShapeIndices);
		preview_->setTool(static_cast<SvgView::Tool>(metadata.activeTool));
		preview_->setSnapEnabled(metadata.snapEnabled);
		preview_->setSnapToObjectsEnabled(metadata.snapToObjectsEnabled);
		preview_->setSnapDistanceMm(metadata.snapDistanceMm);
		preview_->setSnapDiagnosticsEnabled(metadata.snapDiagnosticsEnabled);
		preview_->setGridEnabled(metadata.gridEnabled);
		preview_->setGridStep(metadata.gridStepMm);
		preview_->setGridStyle(metadata.gridStyle);
		preview_->setGridOpacity(metadata.gridOpacity);
		preview_->setGridGlowIntensity(metadata.gridGlowIntensity);
		preview_->setGridColor(metadata.gridColor);
		preview_->setKerfPreviewEnabled(metadata.kerfPreviewEnabled);
		preview_->setPathOrderVisible(metadata.pathOrderVisible);
	}

	snapEnabled_ = metadata.snapEnabled;
	snapToObjectsEnabled_ = metadata.snapToObjectsEnabled;

	if (snapAction_) {
		QSignalBlocker blockSnap(snapAction_);
		snapAction_->setChecked(snapEnabled_);
	}
	if (snapToObjectsAction_) {
		QSignalBlocker blockObj(snapToObjectsAction_);
		snapToObjectsAction_->setChecked(snapToObjectsEnabled_);
	}
}

// ============================================================================
// Tab State Management
// ============================================================================

MainWindow::ProjectTabState MainWindow::buildCurrentTabState() const {
	MainWindow::ProjectTabState state;

	if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()) {
		state.title = projectTabs_[currentTabIndex_].title;
		state.tabType = projectTabs_[currentTabIndex_].tabType;
		state.design3dCanvasSlot = projectTabs_[currentTabIndex_].design3dCanvasSlot;
		state.design3dUndoSlot = projectTabs_[currentTabIndex_].design3dUndoSlot;
		state.pairedTabIndex = projectTabs_[currentTabIndex_].pairedTabIndex;
		state.unifiedWorkspaceMode = projectTabs_[currentTabIndex_].unifiedWorkspaceMode;
		state.liveScene3dDoc = projectTabs_[currentTabIndex_].liveScene3dDoc;
		state.liveScene3dSnapshot = projectTabs_[currentTabIndex_].liveScene3dSnapshot;
	}

	state.path = currentPath_;
	state.dirty = dirty_;
	state.gcodeSettings = lastGcodeSettings_;
	state.machineType = machineType_;
	state.activeMachine = ProfilesManager::instance().activeMachineName();
	state.activeMaterial = ProfilesManager::instance().activeMaterialName();

#if !defined(__ANDROID__)
	if (state.tabType == TabType::Laser2D) {
		state.unifiedWorkspaceMode = 0;
	}

	// 3D design tabs serialize differently
	if (state.tabType == TabType::Design3D) {
		state.unifiedWorkspaceMode = static_cast<int>(unifiedWorkspaceMode_);
		if (scene3dDoc_.has_value()) {
			laserapp::Scene3dDocument docCopy = scene3dDoc_->clone();
			if (designCanvas3d_) {
				docCopy.setCameraDistance(designCanvas3d_->cameraDistance());
				docCopy.setCameraYaw(designCanvas3d_->cameraYaw());
				docCopy.setCameraPitch(designCanvas3d_->cameraPitch());
				docCopy.setCameraTarget(designCanvas3d_->cameraTarget());
			}
			state.liveScene3dDoc = docCopy;
			state.payload = docCopy.serialize();
			state.liveScene3dSnapshot = state.payload;
		}
		if (state.title.isEmpty()) {
			state.title = QStringLiteral("3D Design");
		}
		return state;
	}
#endif

	if (structuredDoc_.has_value()) {
		laserapp::SvgDocument doc = *structuredDoc_;

		if (doc.width.isEmpty() || doc.height.isEmpty()) {
			const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

			if (doc.width.isEmpty()) doc.width = QString::number(wa.width(), 'g', 12) + QStringLiteral("mm");
			if (doc.height.isEmpty()) doc.height = QString::number(wa.height(), 'g', 12) + QStringLiteral("mm");

			if (doc.viewBox.isEmpty()) {
				doc.viewBox = QStringLiteral("0 0 %1 %2")
							 .arg(QString::number(wa.width(), 'g', 12))
							 .arg(QString::number(wa.height(), 'g', 12));
			}
		}

		state.payload = laserapp::serializeProject(doc, buildProjectMetadataForCurrent(doc));
		state.payloadIsProject = true;
	} else if (editor_) {
		state.payload = editor_->toPlainText().toUtf8();
		state.payloadIsProject = false;
	}

	if (state.title.isEmpty()) {
		state.title = QStringLiteral("Untitled %1").arg(qMax(1, untitledCounter_));
	}

	return state;
}

void MainWindow::storeCurrentTabState() {
	if (currentTabIndex_ < 0 || currentTabIndex_ >= projectTabs_.size()) {
		return;
	}

	projectTabs_[currentTabIndex_] = buildCurrentTabState();
}

bool MainWindow::applyTabState(const ProjectTabState &state) {
	switchingTabs_ = true;

	lastGcodeSettings_ = state.gcodeSettings;
	machineType_ = state.machineType;

#if !defined(__ANDROID__)
	// 3D design tabs need different restoration
	if (state.tabType == TabType::Design3D) {
		apply3dTabState(state);
		updateMachineStatus();
		updateClipboardActionEnabled();
		switchingTabs_ = false;
		return true;
	}

	// Switching to a 2D tab — ensure 2D canvas is visible
	switchCanvasForTabType(TabType::Laser2D);

	const bool canReuseLive2d = (currentTabIndex_ >= 0
		&& currentTabIndex_ == liveLaser2dTabIndex_
		&& structuredDoc_.has_value()
		&& state.payloadIsProject);
	if (canReuseLive2d) {
		currentPath_ = state.path;
		setDirty(state.dirty);
		promptFitOnNextPreview_ = false;
		undoStack_.clear();
		updateMachineStatus();
		updateClipboardActionEnabled();
		switchingTabs_ = false;
		return true;
	}
#endif

	if (preview_) {
		preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));
	}

	currentPath_ = state.path;
	promptFitOnNextPreview_ = false;
	undoStack_.clear();

	if (state.payloadIsProject) {
		auto result = laserapp::deserializeProject(state.payload);

		if (!result.success()) {
			switchingTabs_ = false;
			return false;
		}

		laserapp::SvgDocument doc = *result.doc;
		const QString svgText = laserapp::documentToSvg(doc);

		if (editor_) {
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);
		}

		setDirty(state.dirty);
		// Use the deserialized document directly instead of re-parsing
		// SVG text via refreshPreview(). Re-parsing bakes transforms into
		// geometry which can cause shape size drift on every tab switch.
		showStructuredDoc(doc);
		applyProjectMetadataToCurrent(result.metadata);
		liveLaser2dTabIndex_ = currentTabIndex_;
	} else {
		if (editor_) {
			editor_->blockSignals(true);
			editor_->setPlainText(QString::fromUtf8(state.payload));
			editor_->blockSignals(false);
		}

		setDirty(state.dirty);
		refreshPreview();
		liveLaser2dTabIndex_ = currentTabIndex_;
	}

	if (!state.activeMaterial.trimmed().isEmpty()) {
		ProfilesManager::instance().setActiveMaterial(state.activeMaterial);
	}

	if (!state.activeMachine.trimmed().isEmpty()) {
		ProfilesManager::instance().setActiveMachine(state.activeMachine);
	}

	updateMachineStatus();
	updateClipboardActionEnabled();

	switchingTabs_ = false;
	return true;
}

// ============================================================================
// Tab Creation and Switching
// ============================================================================

int MainWindow::createNewTab(const QString &titleHint) {
	storeCurrentTabState();

	ProjectTabState state;
	state.title = titleHint.isEmpty() ? QStringLiteral("Untitled %1").arg(++untitledCounter_) : titleHint;
	state.unifiedWorkspaceMode = 0;
	state.gcodeSettings = lastGcodeSettings_;
	state.machineType = machineType_;
	state.activeMachine = ProfilesManager::instance().activeMachineName();
	state.activeMaterial = ProfilesManager::instance().activeMaterialName();

	projectTabs_.push_back(state);
	currentTabIndex_ = projectTabs_.size() - 1;
	lastLaser2dTabIndex_ = currentTabIndex_;

	if (projectTabsBar_) {
		const QSignalBlocker blocker(projectTabsBar_);
		ensurePlusTab();

		const int insertAt = plusTabIndex() >= 0 ? plusTabIndex() : projectTabsBar_->count();
		projectTabsBar_->insertTab(insertAt, tabTitleForState(state));
		setTabIconForType(insertAt, TabType::Laser2D);
		projectTabsBar_->setCurrentIndex(insertAt);
	}

	undoStack_.clear();

	if (editor_) {
		editor_->blockSignals(true);
		editor_->setPlainText(defaultSvgTemplate());
		editor_->blockSignals(false);
	}

	currentPath_.clear();
	promptFitOnNextPreview_ = false;
	setDirty(false);
	refreshPreview();
	liveLaser2dTabIndex_ = currentTabIndex_;
	storeCurrentTabState();
	refreshCrossTabViewerPane();

	return currentTabIndex_;
}

void MainWindow::switchToTab(int index) {
	if (switchingTabs_) return;
	if (index < 0 || index >= projectTabs_.size()) return;
	if (index == currentTabIndex_) return;

	storeCurrentTabState();
	currentTabIndex_ = index;

	if (projectTabsBar_ && projectTabsBar_->currentIndex() != index) {
		const QSignalBlocker blocker(projectTabsBar_);
		projectTabsBar_->setCurrentIndex(index);
	}

	if (projectTabs_[index].tabType == TabType::Laser2D) {
		lastLaser2dTabIndex_ = index;
	} else if (projectTabs_[index].tabType == TabType::Design3D) {
		lastDesign3dTabIndex_ = index;
	}

	applyTabState(projectTabs_[index]);
	syncCurrentTabInfo();
	updateWindowTitleFromTab();
	refreshCrossTabViewerPane();
}

void MainWindow::closeTab(int index, bool forceDiscard) {
	if (index < 0 || index >= projectTabs_.size()) return;

	if (!forceDiscard) {
		switchToTab(index);
		if (!maybeSave()) {
			return;
		}
	}

	if (projectTabsBar_) {
		projectTabsBar_->removeTab(index);
	}

	projectTabs_.removeAt(index);

	if (lastLaser2dTabIndex_ == index) {
		lastLaser2dTabIndex_ = -1;
		for (int i = 0; i < projectTabs_.size(); ++i) {
			if (projectTabs_[i].tabType == TabType::Laser2D) {
				lastLaser2dTabIndex_ = i;
				break;
			}
		}
	} else if (lastLaser2dTabIndex_ > index) {
		lastLaser2dTabIndex_ -= 1;
	}

	if (liveLaser2dTabIndex_ == index) {
		liveLaser2dTabIndex_ = -1;
	} else if (liveLaser2dTabIndex_ > index) {
		liveLaser2dTabIndex_ -= 1;
	}

	if (lastDesign3dTabIndex_ == index) {
		lastDesign3dTabIndex_ = -1;
		for (int i = 0; i < projectTabs_.size(); ++i) {
			if (projectTabs_[i].tabType == TabType::Design3D) {
				lastDesign3dTabIndex_ = i;
				break;
			}
		}
	} else if (lastDesign3dTabIndex_ > index) {
		lastDesign3dTabIndex_ -= 1;
	}

	if (liveDesign3dTabIndex_ == index) {
		liveDesign3dTabIndex_ = -1;
	} else if (liveDesign3dTabIndex_ > index) {
		liveDesign3dTabIndex_ -= 1;
	}

	for (auto &state : projectTabs_) {
		if (state.pairedTabIndex == index) {
			state.pairedTabIndex = -1;
		} else if (state.pairedTabIndex > index) {
			state.pairedTabIndex -= 1;
		}
	}

	if (projectTabs_.isEmpty()) {
		currentTabIndex_ = -1;
		createNewTab();
		refreshCrossTabViewerPane();
		return;
	}

	const int nextIndex = qBound(0, index, projectTabs_.size() - 1);
	currentTabIndex_ = -1;
	switchToTab(nextIndex);
	refreshCrossTabViewerPane();
}

bool MainWindow::maybeSaveAllTabs() {
	if (projectTabs_.isEmpty()) {
		return maybeSave();
	}

	const int original = currentTabIndex_;

	for (int i = 0; i < projectTabs_.size(); ++i) {
		switchToTab(i);

		if (!maybeSave()) {
			if (original >= 0 && original < projectTabs_.size()) {
				switchToTab(original);
			}
			return false;
		}

		storeCurrentTabState();
	}

	if (original >= 0 && original < projectTabs_.size()) {
		switchToTab(original);
	}

	return true;
}

void MainWindow::initProjectTabs() {
	if (!projectTabsBar_ || !projectTabs_.isEmpty()) return;

	switchingTabs_ = true;
	const QSignalBlocker blocker(projectTabsBar_);

	ProjectTabState state = buildCurrentTabState();

	if (state.title.startsWith(QStringLiteral("Untitled")) && untitledCounter_ < 1) {
		untitledCounter_ = 1;
	}

	while (projectTabsBar_->count() > 0) {
		projectTabsBar_->removeTab(0);
	}

	projectTabs_.push_back(state);
	currentTabIndex_ = 0;
	if (state.tabType == TabType::Laser2D) {
		lastLaser2dTabIndex_ = 0;
		liveLaser2dTabIndex_ = 0;
	} else if (state.tabType == TabType::Design3D) {
		lastDesign3dTabIndex_ = 0;
		liveDesign3dTabIndex_ = 0;
	}
	projectTabsBar_->addTab(tabTitleForState(state));
	setTabIconForType(0, state.tabType);
	ensurePlusTab();
	projectTabsBar_->setCurrentIndex(0);
	updateWindowTitleFromTab();
	refreshCrossTabViewerPane();

	switchingTabs_ = false;
}

bool MainWindow::openFileInNewTab(const QString &path) {
	if (path.trimmed().isEmpty()) return false;

	const int newIndex = createNewTab();
	if (newIndex < 0) return false;

	if (!openFilePath(path)) {
		closeTab(newIndex, true);
		return false;
	}

	syncCurrentTabInfo();
	updateWindowTitleFromTab();

	return true;
}
