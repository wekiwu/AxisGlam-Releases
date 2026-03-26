// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "camera_dock_widget.h"
#include "camera_manager.h"
#include "camera_config_dialog.h"
#include "fiducial_detector.h"
#include "svg_view.h"

#include <QTabWidget>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QSlider>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QDateTime>

// ─── Construction ─────────────────────────────────────────────────────────────

CameraDockWidget::CameraDockWidget(laserapp::CameraManager *mgr,
								   SvgView *svgView,
								   QWidget *parent)
	: QWidget(parent), mgr_(mgr), svgView_(svgView)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(4);

	tabWidget_ = new QTabWidget(this);
	tabWidget_->setTabsClosable(false);
	root->addWidget(tabWidget_);

	addCameraBtn_ = new QPushButton(tr("Add Camera..."), this);
	root->addWidget(addCameraBtn_);
	connect(addCameraBtn_, &QPushButton::clicked, this, &CameraDockWidget::onAddCamera);

	// Wire up manager signals
	connect(mgr_, &laserapp::CameraManager::sourceAdded,
			this, &CameraDockWidget::onSourceAdded);
	connect(mgr_, &laserapp::CameraManager::sourceRemoved,
			this, &CameraDockWidget::onSourceRemoved);

	// Build tabs for any sources that already exist
	for (auto *src : mgr_->allSources())
		onSourceAdded(src->info().id);
}

void CameraDockWidget::setRegistrationScenePoints(const QVector<QPointF> &pts) {
	registrationScenePts_ = pts;
}

void CameraDockWidget::updateMachineList(const QStringList &connectedMachineLabels) {
	for (auto it = tabs_.begin(); it != tabs_.end(); ++it) {
		QComboBox *combo = it.value().machineCombo;
		if (!combo) continue;
		const QString prev = combo->currentText();
		combo->blockSignals(true);
		combo->clear();
		combo->addItem(tr("(Auto)"));
		for (const QString &label : connectedMachineLabels)
			combo->addItem(label);
		const int idx = combo->findText(prev);
		combo->setCurrentIndex(idx >= 0 ? idx : 0);
		combo->blockSignals(false);
	}
}

bool CameraDockWidget::preferredRegisteredCamera(const QString &preferredSourceId, QString *sourceId, QImage *frame, QTransform *imageToScene) const {
	AlignmentCameraSnapshot snapshot;
	if (!preferredRegisteredCameraSnapshot(preferredSourceId, &snapshot)) {
		return false;
	}
	if (sourceId) {
		*sourceId = snapshot.sourceId;
	}
	if (frame) {
		*frame = snapshot.frame;
	}
	if (imageToScene) {
		*imageToScene = snapshot.imageToScene;
	}
	return true;
}

bool CameraDockWidget::preferredRegisteredCameraSnapshot(const QString &preferredSourceId, AlignmentCameraSnapshot *snapshot) const {
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	auto fillFromTab = [&](const QString &id) -> bool {
		auto it = tabs_.constFind(id);
		if (it == tabs_.cend()) {
			return false;
		}
		const CameraTabState &tab = it.value();
		if (!tab.hasRegistration || tab.lastFrame.isNull()) {
			return false;
		}
		if (snapshot) {
			snapshot->sourceId = id;
			snapshot->displayName = id;
			if (auto *source = mgr_ ? mgr_->source(id) : nullptr) {
				const QString displayName = source->info().displayName.trimmed();
				if (!displayName.isEmpty()) {
					snapshot->displayName = displayName;
				}
			}
			snapshot->frame = tab.lastFrame;
			snapshot->imageToScene = tab.imageToScene;
			snapshot->sourceState = tab.sourceState;
			snapshot->frameAgeMs = tab.lastFrameTimestampMs > 0 ? std::max<qint64>(0, nowMs - tab.lastFrameTimestampMs) : -1;
			snapshot->registrationAgeMs = tab.lastRegistrationTimestampMs > 0 ? std::max<qint64>(0, nowMs - tab.lastRegistrationTimestampMs) : -1;
			snapshot->hasFreshFrame = snapshot->frameAgeMs >= 0 && snapshot->frameAgeMs <= 2500;
			snapshot->hasRecentRegistration = snapshot->registrationAgeMs >= 0 && snapshot->registrationAgeMs <= (15 * 60 * 1000);
		}
		return true;
	};

	if (!preferredSourceId.trimmed().isEmpty()) {
		return fillFromTab(preferredSourceId.trimmed());
	}

	const laserapp::CameraRole preferredRoles[] = {
		laserapp::CameraRole::Alignment,
		laserapp::CameraRole::Overview,
		laserapp::CameraRole::CloseUp,
		laserapp::CameraRole::Auxiliary,
	};

	for (laserapp::CameraRole role : preferredRoles) {
		for (auto *src : mgr_->sourcesByRole(role)) {
			if (src && fillFromTab(src->info().id)) {
				return true;
			}
		}
	}

	for (auto it = tabs_.cbegin(); it != tabs_.cend(); ++it) {
		if (fillFromTab(it.key())) {
			return true;
		}
	}

	return false;
}

// ─── Tab creation ─────────────────────────────────────────────────────────────

QWidget *CameraDockWidget::createTab(const QString &id) {
	auto *src = mgr_->source(id);
	if (!src) return nullptr;

	CameraTabState ts;
	ts.sourceId = id;

	auto *page = new QWidget();
	auto *vbox = new QVBoxLayout(page);
	vbox->setContentsMargins(6, 6, 6, 6);
	vbox->setSpacing(4);

	// Preview label
	ts.previewLabel = new QLabel(page);
	ts.previewLabel->setMinimumSize(240, 180);
	ts.previewLabel->setAlignment(Qt::AlignCenter);
	ts.previewLabel->setStyleSheet(
		QStringLiteral("QLabel { background: #111; border: 1px solid #333; }"));
	ts.previewLabel->setText(tr("No frame"));
	vbox->addWidget(ts.previewLabel);

	// Status
	ts.statusLabel = new QLabel(tr("Disconnected"), page);
	ts.statusLabel->setStyleSheet(
		QStringLiteral("QLabel { color: #aaa; font-size: 10px; }"));
	vbox->addWidget(ts.statusLabel);

	// Start / Stop row
	auto *ctrlRow = new QHBoxLayout();
	ts.startStopBtn = new QPushButton(tr("Start"), page);
	ctrlRow->addWidget(ts.startStopBtn);
	connect(ts.startStopBtn, &QPushButton::clicked, this,
			[this, id]() { onStartStop(id); });
	vbox->addLayout(ctrlRow);

	// Fiducial detection row
	auto *fidRow = new QHBoxLayout();
	ts.detectBtn = new QPushButton(tr("Detect"), page);
	ts.registerBtn = new QPushButton(tr("Register"), page);
	ts.clearRegBtn = new QPushButton(tr("Clear Reg."), page);
	ts.registerBtn->setEnabled(false);
	ts.clearRegBtn->setEnabled(false);
	fidRow->addWidget(ts.detectBtn);
	fidRow->addWidget(ts.registerBtn);
	fidRow->addWidget(ts.clearRegBtn);
	connect(ts.detectBtn, &QPushButton::clicked, this,
			[this, id]() { onDetectFiducials(id); });
	connect(ts.registerBtn, &QPushButton::clicked, this,
			[this, id]() { onRegister(id); });
	connect(ts.clearRegBtn, &QPushButton::clicked, this,
			[this, id]() { onClearRegistration(id); });
	vbox->addLayout(fidRow);

	// AI tools row (scan-to-cut + material detection)
	auto *aiRow = new QHBoxLayout();
	ts.traceBtn = new QPushButton(tr("Trace to Canvas"), page);
	ts.traceBtn->setEnabled(false);
	ts.traceBtn->setToolTip(tr("Vectorise the current frame and place the result on the canvas. Requires registration."));
	ts.detectMaterialBtn = new QPushButton(tr("Detect Material"), page);
	ts.detectMaterialBtn->setEnabled(false);
	ts.detectMaterialBtn->setToolTip(tr("Use AI to identify the material and suggest laser settings."));
	aiRow->addWidget(ts.traceBtn);
	aiRow->addWidget(ts.detectMaterialBtn);
	connect(ts.traceBtn, &QPushButton::clicked, this,
			[this, id]() { onTraceToCanvas(id); });
	connect(ts.detectMaterialBtn, &QPushButton::clicked, this,
			[this, id]() { onDetectMaterial(id); });
	vbox->addLayout(aiRow);

	// Overlay controls
	auto *ovRow = new QHBoxLayout();
	ts.overlayCheck = new QCheckBox(tr("Overlay"), page);
	ts.editableCheck = new QCheckBox(tr("Editable"), page);
	ts.editableCheck->setEnabled(false);
	ovRow->addWidget(ts.overlayCheck);
	ovRow->addWidget(ts.editableCheck);
	connect(ts.overlayCheck, &QCheckBox::toggled, this,
			[this, id](bool v) { onOverlayToggled(id, v); });
	connect(ts.editableCheck, &QCheckBox::toggled, this,
			[this, id](bool v) { onEditableToggled(id, v); });
	vbox->addLayout(ovRow);

	// Opacity slider
	auto *opRow = new QHBoxLayout();
	opRow->addWidget(new QLabel(tr("Opacity:"), page));
	ts.opacitySlider = new QSlider(Qt::Horizontal, page);
	ts.opacitySlider->setRange(0, 100);
	ts.opacitySlider->setValue(60);
	opRow->addWidget(ts.opacitySlider);
	connect(ts.opacitySlider, &QSlider::valueChanged, this,
			[this, id](int v) { onOpacityChanged(id, v); });
	vbox->addLayout(opRow);

	// Linked Machine combo
	auto *machineRow = new QHBoxLayout();
	machineRow->addWidget(new QLabel(tr("Machine:"), page));
	ts.machineCombo = new QComboBox(page);
	ts.machineCombo->addItem(tr("(Auto)"));
	ts.machineCombo->setToolTip(tr("Link this camera to a specific connected machine for per-machine alignment.\n(Auto) uses the global preferred camera preference."));
	machineRow->addWidget(ts.machineCombo, 1);
	connect(ts.machineCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
			[this, id](int idx) {
				auto it = tabs_.find(id);
				if (it == tabs_.end()) return;
				const QString machine = (idx <= 0) ? QString() : it.value().machineCombo->currentText();
				emit cameraLinkedToMachine(id, machine);
			});
	vbox->addLayout(machineRow);

	vbox->addStretch();

	// Connect frame & state signals from the source
	connect(src, &laserapp::CameraSource::frameReady, this,
			[this, id](const QImage &f) { onFrameReady(id, f); });
	connect(src, &laserapp::CameraSource::stateChanged, this,
			[this, id](laserapp::CameraSource::State st) { onStateChanged(id, st); });
	connect(src, &laserapp::CameraSource::errorOccurred, this,
			[this, id](const QString &msg) {
				auto it = tabs_.find(id);
				if (it != tabs_.end() && it.value().statusLabel)
					it.value().statusLabel->setText(msg);
			});

	tabs_.insert(id, ts);

	// Register a named overlay slot in the view so this camera can be
	// displayed simultaneously with other cameras.
	if (svgView_)
		svgView_->addCameraOverlaySlot(id);

	return page;
}

// ─── Manager signal handlers ──────────────────────────────────────────────────

void CameraDockWidget::onSourceAdded(const QString &id) {
	if (tabs_.contains(id)) return;
	auto *page = createTab(id);
	if (!page) return;
	auto *src = mgr_->source(id);
	const QString label = src ? src->info().displayName : id;
	tabWidget_->addTab(page, label);
}

void CameraDockWidget::onSourceRemoved(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;

	// Remove named overlay slot from the view
	if (svgView_)
		svgView_->removeCameraOverlaySlot(id);

	// Remove tab page
	for (int i = 0; i < tabWidget_->count(); ++i) {
		// Find the tab whose sourceId matches
		if (tabWidget_->tabText(i) == id ||
			tabs_.value(id).previewLabel->parentWidget() == tabWidget_->widget(i)) {
			tabWidget_->removeTab(i);
			break;
		}
	}
	tabs_.erase(it);
}

void CameraDockWidget::onFrameReady(const QString &id, const QImage &frame) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	it.value().lastFrameTimestampMs = QDateTime::currentMSecsSinceEpoch();
	updatePreview(it.value(), frame);
}

void CameraDockWidget::onStateChanged(const QString &id,
									   laserapp::CameraSource::State state) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	it.value().sourceState = state;
	updateStatusLabel(it.value(), state);
}

// ─── Button handlers ──────────────────────────────────────────────────────────

void CameraDockWidget::onStartStop(const QString &id) {
	auto *src = mgr_->source(id);
	if (!src) return;
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;

	if (src->state() == laserapp::CameraSource::State::Connected) {
		src->stop();
		it.value().startStopBtn->setText(tr("Start"));
	} else {
		src->start();
		it.value().startStopBtn->setText(tr("Stop"));
	}
}

void CameraDockWidget::onDetectFiducials(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	auto &tab = it.value();

	if (tab.lastFrame.isNull()) {
		tab.statusLabel->setText(tr("No frame for detection"));
		return;
	}

	tab.detectedFiducials = detectDarkBlobFiducials(tab.lastFrame, 4);
	const int n = tab.detectedFiducials.size();
	tab.statusLabel->setText(tr("Detected %1 fiducial(s)").arg(n));
	tab.registerBtn->setEnabled(n >= 2);
}

void CameraDockWidget::onRegister(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	auto &tab = it.value();

	if (tab.detectedFiducials.size() < 2 || registrationScenePts_.size() < 2) {
		tab.statusLabel->setText(tr("Need >= 2 fiducials + scene points"));
		return;
	}

	// Build image points from detected fiducials
	QVector<QPointF> imgPts;
	imgPts.reserve(tab.detectedFiducials.size());
	for (const auto &f : tab.detectedFiducials)
		imgPts.push_back(f.centerPx);

	QString errMsg;
	if (!computeImageToSceneTransform(imgPts, registrationScenePts_,
									  tab.imageToScene, &errMsg)) {
		tab.statusLabel->setText(tr("Registration failed: %1").arg(errMsg));
		return;
	}

	tab.hasRegistration = true;
	tab.lastRegistrationTimestampMs = QDateTime::currentMSecsSinceEpoch();
	tab.clearRegBtn->setEnabled(true);
	tab.statusLabel->setText(tr("Registered (%1 points)").arg(imgPts.size()));

	// Enable trace button now that we have a registration
	if (tab.traceBtn)
		tab.traceBtn->setEnabled(!tab.lastFrame.isNull());

	// Push overlay to canvas if enabled
	if (tab.overlayCheck->isChecked())
		pushOverlayToView(tab);
}

void CameraDockWidget::onClearRegistration(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	auto &tab = it.value();
	tab.hasRegistration = false;
	tab.imageToScene.reset();
	tab.lastRegistrationTimestampMs = 0;
	tab.clearRegBtn->setEnabled(false);
	tab.statusLabel->setText(tr("Registration cleared"));
}

void CameraDockWidget::onOverlayToggled(const QString &id, bool enabled) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	auto &tab = it.value();
	tab.editableCheck->setEnabled(enabled);

	if (svgView_) {
		svgView_->setCameraOverlaySlotEnabled(id, enabled);
		if (enabled && tab.hasRegistration)
			pushOverlayToView(tab);
	}
}

void CameraDockWidget::onEditableToggled(const QString &id, bool editable) {
	if (svgView_)
		svgView_->setCameraOverlaySlotEditable(id, editable);
}

void CameraDockWidget::onOpacityChanged(const QString &id, int value) {
	if (svgView_)
		svgView_->setCameraOverlaySlotOpacity(id, value / 100.0);
}

void CameraDockWidget::onAddCamera() {
	CameraConfigDialog dlg(mgr_, this);
	if (dlg.exec() == QDialog::Accepted) {
		auto src = dlg.createSource();
		if (src)
			mgr_->addSource(std::move(src));
	}
}

// ─── Helpers ──────────────────────────────────────────────────────────────────

void CameraDockWidget::updatePreview(CameraTabState &tab, const QImage &frame) {
	tab.lastFrame = frame;
	if (!tab.previewLabel) return;
	const QPixmap pm = QPixmap::fromImage(frame).scaled(
		tab.previewLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
	tab.previewLabel->setPixmap(pm);

	// Enable trace button once we have a frame and a registered transform
	if (tab.traceBtn && tab.hasRegistration)
		tab.traceBtn->setEnabled(true);
	// Detect Material only needs a frame (no registration required)
	if (tab.detectMaterialBtn)
		tab.detectMaterialBtn->setEnabled(true);

	// If overlay is live, push frame to canvas
	if (tab.overlayCheck && tab.overlayCheck->isChecked())
		pushOverlayToView(tab);
}

void CameraDockWidget::updateStatusLabel(CameraTabState &tab,
										  laserapp::CameraSource::State state) {
	if (!tab.statusLabel) return;
	switch (state) {
	case laserapp::CameraSource::State::Disconnected:
		tab.statusLabel->setText(tr("Disconnected"));
		tab.startStopBtn->setText(tr("Start"));
		break;
	case laserapp::CameraSource::State::Connecting:
		tab.statusLabel->setText(tr("Connecting..."));
		break;
	case laserapp::CameraSource::State::Connected:
		tab.statusLabel->setText(tr("Connected"));
		tab.startStopBtn->setText(tr("Stop"));
		break;
	case laserapp::CameraSource::State::Error:
		tab.statusLabel->setText(tr("Error"));
		tab.startStopBtn->setText(tr("Start"));
		break;
	}
}

void CameraDockWidget::pushOverlayToView(const CameraTabState &tab) {
	if (!svgView_) return;
	if (!tab.lastFrame.isNull())
		svgView_->setCameraOverlaySlotImage(tab.sourceId, tab.lastFrame);
	if (tab.hasRegistration)
		svgView_->setCameraOverlaySlotTransform(tab.sourceId, tab.imageToScene);
}

// ─── AI tool handlers ─────────────────────────────────────────────────────────

void CameraDockWidget::onTraceToCanvas(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	const auto &tab = it.value();
	if (tab.lastFrame.isNull() || !tab.hasRegistration) return;
	emit traceToCanvasRequested(id, tab.lastFrame, tab.imageToScene);
}

void CameraDockWidget::onDetectMaterial(const QString &id) {
	auto it = tabs_.find(id);
	if (it == tabs_.end()) return;
	const auto &tab = it.value();
	if (tab.lastFrame.isNull()) return;
	emit materialDetectRequested(id, tab.lastFrame);
}
