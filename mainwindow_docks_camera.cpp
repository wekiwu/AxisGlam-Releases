// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "camera_dock_widget.h"
#include "camera_manager.h"
#include "ai/ai_model_runner.h"

#include <QFuture>
#include <QFutureWatcher>
#include <QtConcurrent>

void MainWindow::createCameraDock() {

	// Multi-camera dock widget – floats on canvas
	cameraDockWidget_ = new CameraDockWidget(cameraManager_, preview_, canvasContainer_);
	cameraDockWidget_->setObjectName(QStringLiteral("CameraDockWidget"));
	cameraDockWidget_->setAttribute(Qt::WA_StyledBackground, true);
	cameraDockWidget_->setStyleSheet(
		"QWidget#CameraDockWidget { background: rgba(0,0,0,0.6); "
		"border: 1px solid rgba(79,170,255,0.25); border-radius: 10px; }");
	cameraDockWidget_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

	// Alias for toggle action compatibility
	cameraDock_ = cameraDockWidget_;

	// Floating child — NOT in the grid layout (prevents crect corruption).
	cameraDockWidget_->raise();
	cameraDockWidget_->hide();

	if (toggleCameraDockAction_) {

		QSignalBlocker b(toggleCameraDockAction_);

		toggleCameraDockAction_->setChecked(false);

		connect(toggleCameraDockAction_, &QAction::toggled, this, [this](bool visible) {

			if (cameraDockWidget_) {

				cameraDockWidget_->setVisible(visible);

				if (visible) {
					repositionCanvasOverlays();
					cameraDockWidget_->raise();
				}

			}

		});

	}

	// AI tool signal connections
	connect(cameraDockWidget_, &CameraDockWidget::traceToCanvasRequested,
			this, &MainWindow::onCameraTraceRequested);
	connect(cameraDockWidget_, &CameraDockWidget::materialDetectRequested,
			this, &MainWindow::onCameraDetectMaterial);
	connect(cameraDockWidget_, &CameraDockWidget::cameraLinkedToMachine,
			this, [this](const QString &cameraSourceId, const QString &machineLabel) {
				// Clear previous session that had this camera.
				for (auto &session : grblSessions_) {
					if (session->preferredCameraSourceId == cameraSourceId)
						session->preferredCameraSourceId.clear();
				}
				// Assign the camera to the matching session.
				if (!machineLabel.isEmpty()) {
					for (auto &session : grblSessions_) {
						const QString label = session->label.isEmpty()
							? QStringLiteral("Controller %1").arg(session->id)
							: session->label;
						if (label.compare(machineLabel, Qt::CaseInsensitive) == 0) {
							session->preferredCameraSourceId = cameraSourceId;
							break;
						}
					}
				}
			});

}

// ─── Camera AI handlers ───────────────────────────────────────────────────────

void MainWindow::onCameraTraceRequested(const QString &sourceId,
										const QImage &frame,
										const QTransform &imageToScene)
{
	if (!structuredDoc_.has_value()) return;

	statusBar()->showMessage(tr("Tracing camera frame…"));

	// Run vectorisation on a worker thread to avoid blocking the UI
	const QImage frameCopy = frame;
	auto *watcher = new QFutureWatcher<QPainterPath>(this);
	connect(watcher, &QFutureWatcher<QPainterPath>::finished, this,
			[this, watcher, imageToScene, sourceId]() {
				watcher->deleteLater();

				const QPainterPath rawPath = watcher->result();
				if (rawPath.isEmpty()) {
					statusBar()->showMessage(tr("Camera trace: no contours found."), 5000);
					return;
				}

				// Transform from image-pixel coords to scene (mm) coords
				const QPainterPath scenePath = imageToScene.map(rawPath);

				if (!structuredDoc_.has_value()) return;

				laserapp::SvgDocument before = *structuredDoc_;
				laserapp::SvgDocument after  = *structuredDoc_;

				laserapp::SvgShape shape;
				shape.type              = laserapp::SvgShapeType::Path;
				shape.path              = scenePath;
				shape.style.stroke      = Qt::black;
				shape.style.strokeWidth = 0.2;
				shape.style.fillNone    = true;
				shape.layerIndex        = activeLayerIndex_;
				after.shapes.push_back(shape);

				undoStack_.push(new ReplaceDocumentCommand(
					this,
					tr("Trace from Camera (%1)").arg(sourceId),
					before, after));

				statusBar()->showMessage(tr("Camera trace placed on canvas."), 5000);
			});

	watcher->setFuture(QtConcurrent::run([frameCopy]() -> QPainterPath {
		try {
			return laserapp::ai::AiModelRunner::instance().vectorizeImage(frameCopy);
		} catch (...) {
			return QPainterPath();
		}
	}));
}

void MainWindow::onCameraDetectMaterial(const QString &sourceId, const QImage &frame)
{
	(void)sourceId;

	const QImage frameCopy = frame;
	auto *watcher = new QFutureWatcher<QVector<laserapp::ai::MaterialResult>>(this);
	connect(watcher,
			&QFutureWatcher<QVector<laserapp::ai::MaterialResult>>::finished, this,
			[this, watcher]() {
				watcher->deleteLater();
				const auto results = watcher->result();
				if (results.isEmpty()) {
					statusBar()->showMessage(tr("Material detection: no result."), 5000);
					return;
				}
				const auto &top = results.first();
				statusBar()->showMessage(
					tr("Material: %1 (%2%) — %3 mm/min @ %4%")
						.arg(top.material)
						.arg(qRound(top.confidence * 100.0))
						.arg(top.suggestedSpeedMmPerMin)
						.arg(top.suggestedPowerPercent),
					8000);
			});

	watcher->setFuture(QtConcurrent::run([frameCopy]() -> QVector<laserapp::ai::MaterialResult> {
		try {
			return laserapp::ai::AiModelRunner::instance().classifyMaterial(frameCopy);
		} catch (...) {
			return {};
		}
	}));
}
