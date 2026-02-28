// mainwindow_tabs.cpp - Tab management functions for MainWindow
#include "mainwindow.h"
#include "profiles_manager.h"
#include "project_serializer.h"
#include "svg_view.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "design_3d_dock.h"
#include <QFileInfo>
#include <QTimer>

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
		if (metadata.viewportScale > 0.0) {
			QTransform t = preview_->transform();
			t.setMatrix(metadata.viewportScale, t.m12(), t.m13(),
						t.m21(), metadata.viewportScale, t.m23(),
						t.m31(), t.m32(), t.m33());
			preview_->setTransform(t);
		}

		if (!metadata.viewportCenter.isNull()) {
			preview_->centerOn(metadata.viewportCenter);
		}

		preview_->setSelectedShapeIndices(metadata.selectedShapeIndices);
		preview_->setTool(static_cast<SvgView::Tool>(metadata.activeTool));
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
}

// ============================================================================
// Tab State Management
// ============================================================================

MainWindow::ProjectTabState MainWindow::buildCurrentTabState() const {
	MainWindow::ProjectTabState state;

	if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()) {
		state.title = projectTabs_[currentTabIndex_].title;
		state.tabType = projectTabs_[currentTabIndex_].tabType;
		state.unifiedWorkspaceMode = projectTabs_[currentTabIndex_].unifiedWorkspaceMode;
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
			state.payload = docCopy.serialize();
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
	} else {
		if (editor_) {
			editor_->blockSignals(true);
			editor_->setPlainText(QString::fromUtf8(state.payload));
			editor_->blockSignals(false);
		}

		setDirty(state.dirty);
		refreshPreview();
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
	storeCurrentTabState();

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
	}

	applyTabState(projectTabs_[index]);
	syncCurrentTabInfo();
	updateWindowTitleFromTab();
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

	if (projectTabs_.isEmpty()) {
		currentTabIndex_ = -1;
		createNewTab();
		return;
	}

	const int nextIndex = qBound(0, index, projectTabs_.size() - 1);
	currentTabIndex_ = -1;
	switchToTab(nextIndex);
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
	}
	projectTabsBar_->addTab(tabTitleForState(state));
	ensurePlusTab();
	projectTabsBar_->setCurrentIndex(0);
	updateWindowTitleFromTab();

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
