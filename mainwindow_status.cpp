// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Status update functions for MainWindow
// Extracted from main.cpp to improve compilation performance

#include "mainwindow.h"
#include "profiles_manager.h"
#include "grbl_controller.h"

#include <QLabel>
#include <QString>
#include <QVector>
#include <QRectF>
#include <QPointF>
#include <QTransform>
#include <QColor>
#include <QPalette>

// ============================================================
// HELPER FUNCTIONS
// ============================================================

void MainWindow::setChipActive(QLabel *label, bool active, const QColor &accent) {

	if (!label) return;
	const bool darkUi = label->palette().color(QPalette::Window).lightness() < 128;

	const QString base = active
		? (darkUi
			? QString("QLabel { color: #e6edf3; background-color: rgba(%1,%2,%3,0.25); border: 1px solid rgba(%1,%2,%3,0.62); border-radius: 10px; padding: 2px 8px; font-size: 11px; }")
				.arg(accent.red()).arg(accent.green()).arg(accent.blue())
			: QString("QLabel { color: #1a2b42; background-color: rgba(%1,%2,%3,0.22); border: 1px solid rgba(%1,%2,%3,0.64); border-radius: 10px; padding: 2px 8px; font-size: 11px; }")
				.arg(accent.red()).arg(accent.green()).arg(accent.blue()))
		: (darkUi
			? QStringLiteral("QLabel { color: rgba(188, 200, 214, 0.72); background-color: rgba(18, 24, 34, 140); border: 1px solid rgba(98, 120, 146, 0.34); border-radius: 10px; padding: 2px 8px; font-size: 11px; }")
			: QStringLiteral("QLabel { color: rgba(52, 72, 98, 0.88); background-color: rgba(224, 232, 242, 0.95); border: 1px solid rgba(120, 150, 182, 0.52); border-radius: 10px; padding: 2px 8px; font-size: 11px; }"));

	label->setStyleSheet(base);

}

void MainWindow::refreshStatusChipThemes() {
	// Re-apply theme-sensitive styles to every status-bar chip.
	// updateSnapGridStatus() handles snap / grid / canvas-background pills.
	updateSnapGridStatus();

	// Info pills (always active, neutral blue accent)
	const QColor infoAccent(79, 170, 255);
	setChipActive(docStatusLabel_, true, infoAccent);
	setChipActive(zoomStatusLabel_, true, infoAccent);

	// Mode pill
	if (modeStatusLabel_ && preview_)
		updateToolModeStatus(preview_->tool());
	else
		setChipActive(modeStatusLabel_, true, QColor(168, 85, 247));

	// Machine pill
	updateMachineStatus();

	// Material pill
	if (materialLibraryStatusLabel_) {
		const QString name = ProfilesManager::instance().activeMaterialName().trimmed();
		setChipActive(materialLibraryStatusLabel_, !name.isEmpty());
	}
}

QString MainWindow::statusUnitSuffix() const {

	return (documentUnits_ == DocumentUnits::Inches) ? QStringLiteral("in") : QStringLiteral("mm");

}

double MainWindow::toDocumentUnits(double mm) const {

	return (documentUnits_ == DocumentUnits::Inches) ? (mm / 25.4) : mm;

}

// ============================================================
// ZOOM STATUS
// ============================================================

void MainWindow::updateZoomStatus() {

	if (!zoomStatusLabel_ || !preview_) return;

	const QTransform t = preview_->transform();

	const double zoom = t.m11();

	zoomStatusLabel_->setText(QString("Zoom: %1%")

		.arg(QString::number(zoom * 100.0, 'f', 0)));

	zoomStatusLabel_->setToolTip("Click for zoom presets\n25%, 50%, 100%, 200%\nOr use Ctrl++ / Ctrl+-");

}

// ============================================================
// SELECTION STATUS
// ============================================================

void MainWindow::updateSelectionStatus(const QVector<int> &indices, const QRectF &bounds) {
	// Store selection info for display in selection overlay
	if (indices.isEmpty()) {
		lastSelectionInfo_ = QString();
	} else {
		const int count = indices.size();
		const QString itemLabel = (count == 1) ? QStringLiteral("item") : QStringLiteral("items");
		if (bounds.isValid() && bounds.width() > 1e-9 && bounds.height() > 1e-9) {
			const double w = toDocumentUnits(bounds.width());
			const double h = toDocumentUnits(bounds.height());
			lastSelectionInfo_ = QString("%1 %2 selected | %3×%4 %5")
				.arg(count)
				.arg(itemLabel)
				.arg(QString::number(w, 'f', 2))
				.arg(QString::number(h, 'f', 2))
				.arg(statusUnitSuffix());
		} else {
			lastSelectionInfo_ = QString("%1 %2 selected").arg(count).arg(itemLabel);
		}
	}
	updateSelectionOverlayInfo();
}

void MainWindow::updateToolModeStatus(SvgView::Tool tool) {
	if (!modeStatusLabel_) return;

	QString label = QStringLiteral("Mode: Select");
	QColor accent(168, 85, 247);
	QString hint = QStringLiteral("Select objects and edit them.");

	switch (tool) {
	case SvgView::Tool::Select:
		label = QStringLiteral("Mode: Select");
		accent = QColor(59, 130, 246);
		hint = QStringLiteral("Click to select. Drag to marquee-select.");
		break;
	case SvgView::Tool::Crop:
		label = QStringLiteral("Mode: Crop");
		accent = QColor(245, 158, 11);
		hint = QStringLiteral("Drag a rectangle to define crop bounds.");
		break;
	case SvgView::Tool::EditNodes:
		label = QStringLiteral("Mode: Edit Nodes");
		accent = QColor(14, 165, 233);
		hint = QStringLiteral("Select a path and drag anchors/handles.");
		break;
	case SvgView::Tool::Rect:
		label = QStringLiteral("Mode: Rectangle");
		accent = QColor(34, 197, 94);
		hint = QStringLiteral("Click and drag to draw a rectangle.");
		break;
	case SvgView::Tool::Circle:
		label = QStringLiteral("Mode: Ellipse");
		accent = QColor(16, 185, 129);
		hint = QStringLiteral("Click and drag to draw an ellipse.");
		break;
	case SvgView::Tool::Line:
		label = QStringLiteral("Mode: Line");
		accent = QColor(99, 102, 241);
		hint = QStringLiteral("Click and drag to draw a line.");
		break;
	case SvgView::Tool::Pencil:
		label = QStringLiteral("Mode: Pencil");
		accent = QColor(217, 119, 6);
		hint = QStringLiteral("Drag to freehand draw.");
		break;
	case SvgView::Tool::BezierPen:
		label = QStringLiteral("Mode: Pen");
		accent = QColor(236, 72, 153);
		hint = QStringLiteral("Click points, drag for curves, Enter to finish.");
		break;
	case SvgView::Tool::Text:
		label = QStringLiteral("Mode: Text");
		accent = QColor(168, 85, 247);
		hint = QStringLiteral("Click canvas to place text.");
		break;
	case SvgView::Tool::Measure:
		label = QStringLiteral("Mode: Measure");
		accent = QColor(244, 63, 94);
		hint = QStringLiteral("Click and drag between two points.");
		break;
	}

	modeStatusLabel_->setText(label);
	modeStatusLabel_->setToolTip(QString("%1\n%2").arg(label, hint));
	setChipActive(modeStatusLabel_, true, accent);
}

// ============================================================
// SNAP AND GRID STATUS
// ============================================================

void MainWindow::updateSnapGridStatus() {

	if (snapStatusLabel_) {

		const bool snapGrid = snapAction_ ? snapAction_->isChecked() : snapEnabled_;

		const bool snapObj = snapToObjectsAction_ ? snapToObjectsAction_->isChecked() : snapToObjectsEnabled_;

		snapEnabled_ = snapGrid;
		snapToObjectsEnabled_ = snapObj;

		QString label = "Snap: Off";

		if (snapGrid && snapObj) label = "Snap: Grid + Objects";

		else if (snapGrid) label = "Snap: Grid";

		else if (snapObj) label = "Snap: Objects";

		snapStatusLabel_->setText(label);

		setChipActive(snapStatusLabel_, snapGrid || snapObj, QColor(59, 130, 246));

	}

	if (gridStatusLabel_ && preview_) {

		const bool gridOn = preview_->isGridEnabled();

		gridStatusLabel_->setText(gridOn ? "Grid: On" : "Grid: Off");

		setChipActive(gridStatusLabel_, gridOn, QColor(56, 189, 248));

	}

	if (canvasBackgroundStatusLabel_ && preview_) {

		const bool lightCanvas = preview_->isCanvasBackgroundLight();

		canvasBackgroundStatusLabel_->setText(lightCanvas ? "Light" : "Dark");

		setChipActive(canvasBackgroundStatusLabel_, lightCanvas, QColor(251, 146, 60));

	}

#ifdef Q_OS_ANDROID
	// Sync tool compartment toggle buttons with actual state
	if (snapToggleBtn_) {
		QSignalBlocker b(snapToggleBtn_);
		snapToggleBtn_->setChecked(snapEnabled_);
	}
	if (gridToggleBtn_ && preview_) {
		QSignalBlocker b(gridToggleBtn_);
		gridToggleBtn_->setChecked(preview_->isGridEnabled());
	}
	if (bgToggleBtn_ && preview_) {
		QSignalBlocker b(bgToggleBtn_);
		bgToggleBtn_->setChecked(preview_->isCanvasBackgroundLight());
	}
#endif

}

// ============================================================
// MACHINE STATUS
// ============================================================

namespace {
constexpr int kMachineResponseFreshMs = 10000;
}

void MainWindow::noteGrblResponseEvidence(const QString &line) {
	const QString trimmed = line.trimmed();
	if (!trimmed.startsWith(QStringLiteral("< "))) {
		return;
	}
	grblHasResponseEvidence_ = true;
	grblLastResponseElapsed_.restart();
	QTimer::singleShot(kMachineResponseFreshMs + 100, this, [this]() {
		updateMachineManagerConnectionStatus();
		updateMachineStatus();
	});
}

void MainWindow::clearGrblResponseEvidence() {
	grblHasResponseEvidence_ = false;
	grblLastResponseElapsed_.invalidate();
}

void MainWindow::noteXtoolWifiResponseEvidence() {
	xtoolWifiHasResponseEvidence_ = true;
	xtoolWifiLastResponseElapsed_.restart();
	QTimer::singleShot(kMachineResponseFreshMs + 100, this, [this]() {
		updateMachineManagerConnectionStatus();
		updateMachineStatus();
	});
}

void MainWindow::clearXtoolWifiResponseEvidence() {
	xtoolWifiHasResponseEvidence_ = false;
	xtoolWifiLastResponseElapsed_.invalidate();
}

bool MainWindow::hasFreshGrblResponseEvidence() const {
	if (!grblHasResponseEvidence_ || !grblLastResponseElapsed_.isValid()) {
		return false;
	}
	return grblLastResponseElapsed_.elapsed() <= kMachineResponseFreshMs;
}

bool MainWindow::hasFreshXtoolWifiResponseEvidence() const {
	if (!xtoolWifiHasResponseEvidence_ || !xtoolWifiLastResponseElapsed_.isValid()) {
		return false;
	}
	return xtoolWifiLastResponseElapsed_.elapsed() <= kMachineResponseFreshMs;
}

void MainWindow::updateMachineStatus() {

	if (!machineStatusLabel_) return;

	const QString activeMachine = ProfilesManager::instance().activeMachineName();

	const bool configured = !activeMachine.trimmed().isEmpty();

	if (configured) {
		// Show connection status along with machine name
		const bool grblConn = grbl_.isConnected() && hasFreshGrblResponseEvidence();
		const bool wifiConn = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty() && hasFreshXtoolWifiResponseEvidence();
		const bool connected = grblConn || wifiConn;
		const QString shortName = activeMachine.left(14);
		const QString stateText = connected ? QStringLiteral("Connected") : QStringLiteral("Offline");
		machineStatusLabel_->setText(QString("%1 • %2").arg(stateText, shortName));
		setChipActive(machineStatusLabel_, connected, connected ? QColor(34, 197, 94) : QColor(100, 116, 139));
		machineStatusLabel_->setToolTip(connected
			? QString("Connected to %1%2\nConfirmed by machine response\nClick to change machine").arg(activeMachine, wifiConn ? QStringLiteral(" (WiFi)") : QString())
			: QString("%1 (No recent machine response)\nClick to change machine").arg(activeMachine));

	} else {

		machineStatusLabel_->setText("No CNC");

		setChipActive(machineStatusLabel_, true, QColor(239, 68, 68));
		machineStatusLabel_->setToolTip("No machine configured\nClick to select machine profile");

	}

}

// ============================================================
// STATUS STRIP UPDATE
// ============================================================

void MainWindow::updateStatusStrip() {

	updateWorkspaceStatus();

	updateZoomStatus();

	updateSelectionStatus(lastSelectionIndices_, lastSelectionBounds_);

	updateSnapGridStatus();

}

void MainWindow::updateWorkspaceStatus() {

	if (!docStatusLabel_ || !preview_) return;

	const QRectF r = preview_->workAreaRect();

	const double w = toDocumentUnits(r.width());

	const double h = toDocumentUnits(r.height());

	// Add layer and shape count for better context
	int layerCount = 0;
	int shapeCount = 0;
	if (structuredDoc_) {
		layerCount = structuredDoc_->layers.size();
		shapeCount = structuredDoc_->shapes.size();
	}

	if (layerCount > 0 || shapeCount > 0) {
	docStatusLabel_->setText(QString("%1×%2%3 | Layers: %4  Shapes: %5")
		.arg(QString::number(w, 'f', 1))
		.arg(QString::number(h, 'f', 1))
		.arg(statusUnitSuffix())
		.arg(layerCount)
		.arg(shapeCount));
} else {
	docStatusLabel_->setText(QString("%1×%2%3")
		.arg(QString::number(w, 'f', 1))
			.arg(QString::number(h, 'f', 1))
			.arg(statusUnitSuffix()));
	}

	docStatusLabel_->setToolTip(QString("Canvas: %1 × %2 %3\nLayers: %4\nShapes: %5")
		.arg(QString::number(w, 'f', 1))
		.arg(QString::number(h, 'f', 1))
		.arg(statusUnitSuffix())
		.arg(layerCount)
		.arg(shapeCount));

}

void MainWindow::updateSelectionOverlayInfo() {
	if (!selectionInfoLabel_) return;

	QStringList parts;
	if (!lastSelectionInfo_.isEmpty()) {
		parts << lastSelectionInfo_;
	}
	if (!lastCursorPos_.isEmpty()) {
		parts << QString("\u2022 Cursor: %1").arg(lastCursorPos_);
	}

	if (parts.isEmpty()) {
		selectionInfoLabel_->setText("No selection");
	} else {
		selectionInfoLabel_->setText(parts.join(" "));
	}
}

// ============================================================
// Cursor Status Updates (Extracted from main.cpp)
// ============================================================

void MainWindow::updateCursorStatus(const QPointF &scenePos, bool valid) {
	// Store cursor position for display in selection overlay
	if (valid) {
		const double x = toDocumentUnits(scenePos.x());
		const double y = toDocumentUnits(scenePos.y());
		lastCursorPos_ = QString("%1, %2 %3")
			.arg(QString::number(x, 'f', 2))
			.arg(QString::number(y, 'f', 2))
			.arg(statusUnitSuffix());
	} else {
		lastCursorPos_ = QString();
	}
	updateSelectionOverlayInfo();
}
