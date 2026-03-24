// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "grbl_controller.h"
#include "laser_controller.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLabel>
#include <QDialogButtonBox>

void MainWindow::frameActiveMachine() {
	const SendMethod method = activeMachinePreferredSendMethod();
	if (method == SendMethod::XtoolWifi) {
		if (structuredDoc_.has_value()) {
			laserapp::SvgDocument alignedDoc = *structuredDoc_;
			prepareAutomaticPartAlignment(*structuredDoc_, &alignedDoc, nullptr);
			const QRectF alignedBounds = documentBoundsInScene(alignedDoc);
			if (alignedBounds.isValid() && !alignedBounds.isEmpty()) {
				frameXtoolWifiBounds(alignedBounds);
				return;
			}
		}
		frameXtoolWifi();
		return;
	}

	// Try active controller with document bounds
	if (auto *ctrl = getActiveController()) {
		if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
			if (!structuredDoc_.has_value()) {
				statusBar()->showMessage("No document available.", 5000);
				return;
			}
			laserapp::SvgDocument alignedDoc = *structuredDoc_;
			const bool aligned = prepareAutomaticPartAlignment(*structuredDoc_, &alignedDoc, nullptr);
			const QRectF docBounds = documentBoundsInScene(alignedDoc);
			if (docBounds.isEmpty()) {
				statusBar()->showMessage("No shapes to frame.", 5000);
				return;
			}
			if (ctrl->frame(docBounds, 1000.0)) {
				statusBar()->showMessage(
					aligned ? QString("%1: Framing camera-aligned job...").arg(ctrl->displayName())
							 : QString("%1: Framing...").arg(ctrl->displayName()),
					5000);
			} else {
				statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 5000);
			}
			return;
		}
	}

	// Fallback to GRBL job bounds method
	enqueueFrameJobBounds();
}



bool MainWindow::centerJobInWorkspace(QString *outReason) {

	if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

		if (outReason) *outReason = QStringLiteral("No document loaded.");

		return false;

	}

	const double mmPerUnit = lastGcodeSettings_.mmPerSvgUnit;

	if (!std::isfinite(mmPerUnit) || mmPerUnit <= 1e-12) {

		if (outReason) *outReason = QStringLiteral("Invalid units (mmPerSvgUnit). Check G-code settings.");

		return false;

	}



	// Ensure bounds are current.

	refreshRunJobDock(true);

	if (!runJobLastHasBounds_) {

		if (outReason) *outReason = QStringLiteral("No job bounds available.");

		return false;

	}

	const QRectF canvasMm(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

	if (!canvasMm.isValid() || canvasMm.isEmpty()) {

		if (outReason) *outReason = QStringLiteral("Invalid work area size.");

		return false;

	}



	const QRectF bMm = runJobLastBounds_;

	double dxMm = canvasMm.center().x() - bMm.center().x();

	double dyMm = canvasMm.center().y() - bMm.center().y();



	// If the job fits in an axis, clamp so it lands fully inside the canvas.

	if (bMm.width() <= canvasMm.width() + 1e-6) {

		const double minDx = 0.0 - bMm.left();

		const double maxDx = canvasMm.width() - bMm.right();

		dxMm = std::clamp(dxMm, minDx, maxDx);

	}

	if (bMm.height() <= canvasMm.height() + 1e-6) {

		const double minDy = 0.0 - bMm.top();

		const double maxDy = canvasMm.height() - bMm.bottom();

		dyMm = std::clamp(dyMm, minDy, maxDy);

	}



	const QPointF deltaSvg = QPointF(dxMm / mmPerUnit, dyMm / mmPerUnit);

	if (QLineF(QPointF(0, 0), deltaSvg).length() < 1e-6) {

		if (outReason) *outReason = QStringLiteral("Already centered.");

		return false;

	}



	const auto before = *structuredDoc_;

	auto after = before;

	for (auto &sh : after.shapes) {

		sh.translate += deltaSvg;

	}

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Center Job"), before, after));

	refreshRunJobDock(true);

	return true;

}
void MainWindow::enqueueFrameSelectionJob() {
		// For selection framing, we need to compute bounds from the scene
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 5000);
			return;
		}

		// Get selection bounds from preview
		const QVector<int> selected = (preview_ && preview_->isStructuredMode()) ? preview_->selectedShapeIndices() : QVector<int>();
		QRectF bounds;
		if (selected.isEmpty() || !selectionBounds(selected, bounds)) {
			statusBar()->showMessage("No selection to frame.", 5000);
			return;
		}

		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			frameXtoolWifiBounds(bounds);
			return;
		}

		// Try active controller next with direct frame command if available
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (ctrl->frame(bounds, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing selection...").arg(ctrl->displayName()), 5000);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 5000);
				}
				return;
			}
		}

		// Fallback to GRBL G-code method
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 5000);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 5000);
			return;
		}
		QString warnings;

		const QString gcode = buildFrameGcodeForSelection(false, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 5000);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Selection", gcode, true);

	}



void MainWindow::enqueueFrameRectJob() {
		// For rectangular framing, check if there's a bounding rect we can use
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 5000);
			return;
		}

		laserapp::SvgDocument alignedDoc = *structuredDoc_;
		prepareAutomaticPartAlignment(*structuredDoc_, &alignedDoc, nullptr);

		// Compute full document bounds from scene paths
		const QRectF docBounds = documentBoundsInScene(alignedDoc);
		if (docBounds.isEmpty()) {
			statusBar()->showMessage("No shapes to frame.", 5000);
			return;
		}

		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			frameXtoolWifiBounds(docBounds);
			return;
		}

		// Try active controller next with direct frame command if available
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (ctrl->frame(docBounds, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing rectangle...").arg(ctrl->displayName()), 5000);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 5000);
				}
				return;
			}
		}

		// Fallback to GRBL G-code method
		if (!grbl_.isConnected()) {

			statusBar()->showMessage("Connect to GRBL first.", 5000);

			return;

		}

		if (grbl_.isSending()) {

			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 5000);

			return;

		}

		QString warnings;

		const QString gcode = buildFrameGcodeForSelection(true, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 5000);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Rect", gcode, true);

	}



void MainWindow::showFrameSettingsDialog() {

		QDialog dlg(this);

		dlg.setWindowTitle("Frame Settings");

		dlg.setMinimumWidth(280);

		

		auto *layout = new QVBoxLayout(&dlg);

		auto *form = new QFormLayout();

		

		auto *speedSpin = new QDoubleSpinBox(&dlg);

		speedSpin->setRange(100, 30000);

		speedSpin->setSuffix(" mm/min");

		speedSpin->setDecimals(0);

		speedSpin->setValue(grblFrameSpeedMmPerMin_);

		speedSpin->setToolTip("Speed for frame travel moves");

		form->addRow("Frame Speed:", speedSpin);

		

		auto *powerSpin = new QSpinBox(&dlg);

		powerSpin->setRange(0, 1000);

		powerSpin->setValue(grblFramePowerS_);

		powerSpin->setToolTip("Laser power (S value) during framing.\n0 = laser off, low values for visible spot.");

		form->addRow("Laser Power (S):", powerSpin);

		

		auto *infoLabel = new QLabel("Power 0 = laser off during frame\nUse low power (10-50) for visible dot", &dlg);

		infoLabel->setStyleSheet("color: #888; font-size: 10px;");

		form->addRow(infoLabel);

		

		layout->addLayout(form);

		

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		layout->addWidget(buttons);

		

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		

		if (dlg.exec() == QDialog::Accepted) {

			grblFrameSpeedMmPerMin_ = speedSpin->value();

			grblFramePowerS_ = powerSpin->value();

			saveMachineType();

			statusBar()->showMessage(QString("Frame settings: %1 mm/min, S%2")

				.arg(grblFrameSpeedMmPerMin_, 0, 'f', 0)

				.arg(grblFramePowerS_), 5000);

		}

	}



void MainWindow::enqueueFrameJobBounds() {
		const QRectF frameBounds = automaticPartAlignment_.active ? automaticPartAlignment_.alignedBounds : QRectF();
		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
				refreshRunJobDock(true);
			}
			if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
				statusBar()->showMessage("No job bounds available. Click Update first.", 5000);
				return;
			}
			frameXtoolWifiBounds(frameBounds.isEmpty() ? runJobLastBounds_ : frameBounds);
			return;
		}

		// Try active controller next
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
					refreshRunJobDock(true);
				}
				if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
					statusBar()->showMessage("No job bounds available. Click Update first.", 5000);
					return;
				}
				if (ctrl->frame(frameBounds.isEmpty() ? runJobLastBounds_ : frameBounds, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing job bounds...").arg(ctrl->displayName()), 5000);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 5000);
				}
				return;
			}
		}

		// Fallback to GRBL
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 5000);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 5000);
			return;
		}
		if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
			refreshRunJobDock(true);
		}
		if (frameBounds.isEmpty() && !runJobLastHasBounds_) {

			statusBar()->showMessage("No job bounds available. Click Update first.", 5000);

			return;

		}

		QString warnings;

		const QString gcode = buildFrameGcodeForBoundsMm(frameBounds.isEmpty() ? runJobLastBounds_ : frameBounds, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 5000);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Job Bounds", gcode, true);

	}
void MainWindow::enqueueFrameOutline() {
		// Frame the actual shape outlines (silhouettes) instead of bounding box
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 5000);
			return;
		}

		// Check for xTool Wi-Fi first - fall back to bounds frame for outlines
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			const QRectF frameBounds = automaticPartAlignment_.active ? automaticPartAlignment_.alignedBounds : QRectF();
			if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
				refreshRunJobDock(true);
			}
			if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
				statusBar()->showMessage("No job bounds available. Click Update first.", 5000);
				return;
			}
			frameXtoolWifiBounds(frameBounds.isEmpty() ? runJobLastBounds_ : frameBounds);
			return;
		}

		// Try active controller next
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				// Check if controller supports G-code streaming for outline framing
				if (ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					// Controllers like Smoothie can stream G-code for actual outline
					if (ctrl->isSending()) {
						statusBar()->showMessage(QString("%1: Already sending. Cancel or wait.").arg(ctrl->displayName()), 5000);
						return;
					}
					QString warnings;
					const QString gcode = buildFrameOutlineGcode(&warnings);
					if (gcode.isEmpty()) {
						statusBar()->showMessage(warnings.isEmpty() ? "No frame outline G-code." : warnings, 5000);
						return;
					}
					if (!warnings.isEmpty()) {
						qWarning() << QString("[%1 frame outline warning] %2").arg(ctrl->displayName(), warnings);
					}
					if (ctrl->sendProgram(gcode, 0)) {
						statusBar()->showMessage(QString("%1: Framing outline...").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Failed to start outline frame").arg(ctrl->displayName()), 5000);
					}
					return;
				} else {
					// For non-streaming controllers (Ruida, Galvo, etc.), fall back to bounds frame
					// (these controllers don't support arbitrary path streaming)
					const QRectF frameBounds = automaticPartAlignment_.active ? automaticPartAlignment_.alignedBounds : QRectF();
					if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
						refreshRunJobDock(true);
					}
					if (frameBounds.isEmpty() && !runJobLastHasBounds_) {
						statusBar()->showMessage("No job bounds available. Click Update first.", 5000);
						return;
					}
					if (ctrl->frame(frameBounds.isEmpty() ? runJobLastBounds_ : frameBounds, 1000.0)) {
						statusBar()->showMessage(QString("%1: Framing bounds (outline not supported)").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 5000);
					}
					return;
				}
			}
		}

		// GRBL fallback: generate G-code for actual outline
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 5000);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 5000);
			return;
		}

		QString warnings;
		const QString gcode = buildFrameOutlineGcode(&warnings);
		if (gcode.isEmpty()) {
			statusBar()->showMessage(warnings.isEmpty() ? "No frame outline G-code." : warnings, 5000);
			return;
		}
		if (!warnings.isEmpty()) {
			grbl_.onLogLine(QString("[frame outline warning] %1").arg(warnings));
		}

		enqueueGrblGcodeJob("Frame: Outline", gcode, true);
	}
