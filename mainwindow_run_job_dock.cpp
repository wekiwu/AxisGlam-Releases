// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "gcode_export.h"
#include "gcode_parser.h"
#include "gcode_preview_view.h"
#include "machine_profile_dialog.h"
#include <QtConcurrent>
#include <QFutureWatcher>

// ---------------------------------------------------------------------------
// refreshRunJobDock  –  background G-code computation + bounds/toolpath overlay
//
// All Run Job *UI* has been removed (the main window is the design window;
// the Process Job dialog is the workhorse).  This function now only:
//   1. Recomputes G-code / estimate / bounds in a background thread.
//   2. Updates the canvas bounds and toolpath overlays.
// ---------------------------------------------------------------------------

void MainWindow::refreshRunJobDock(bool recompute) {

	if (recompute) {
		runJobLastHasEstimate_ = false;
		runJobLastHasBounds_ = false;
		runJobLastGcode_.clear();
		runJobLastWarnings_.clear();

		// Compute G-code in a background thread to avoid blocking the UI.
		if (structuredDoc_.has_value() && !structuredDoc_->shapes.isEmpty()) {
			const auto docCopy = *structuredDoc_;
			const auto settingsCopy = lastGcodeSettings_;

#ifdef QT_DEBUG
			qDebug() << "[refreshRunJobDock] startFrom=" << int(settingsCopy.startFrom)
				<< "useAbsolute=" << settingsCopy.useAbsolute
				<< "jobOrigin=" << int(settingsCopy.jobOrigin);
#endif

			QFuture<laserapp::GcodeResult> fut = QtConcurrent::run([docCopy, settingsCopy]() {
				return laserapp::generateGrblLaserGcode(docCopy, settingsCopy);
			});
			QFutureWatcher<laserapp::GcodeResult> *fw = new QFutureWatcher<laserapp::GcodeResult>(this);
			// Use QPointer to guard against MainWindow being destroyed during async operation
			QPointer<MainWindow> self = this;
			connect(fw, &QFutureWatcher<laserapp::GcodeResult>::finished, this, [self, fw, settingsCopy]() {
				if (!self) {
					// MainWindow was destroyed; just clean up
					fw->deleteLater();
					return;
				}
				const laserapp::GcodeResult res = fw->future().result();
				self->runJobLastWarnings_ = res.warnings;
				self->runJobLastGcode_ = res.gcode;
				// Estimate and preview parsing can be expensive; run them in a worker too.
				const auto machineType = self->machineType_;
				const int laserWatts = self->machineLaserWatts_;
				QFuture<EstimateResult> fut2 = QtConcurrent::run([res, settingsCopy, machineType, laserWatts]() {
					EstimateResult er;
					const int wattsForEstimate = (machineType == laserapp::MachineType::GrblLaser) ? laserWatts : 0;
					er.estimate = estimateGcode(res.gcode, settingsCopy, wattsForEstimate);
					er.segs = parseGcodeForPreview(res.gcode, 120000, 200000, nullptr);
					// compute bounds
					QRectF bAll; bool anyAll = false; QRectF bLaser; bool anyLaser = false;
					for (const auto &s : er.segs) {
						const QRectF segB = QRectF(s.a, s.b).normalized();
						bAll = anyAll ? (bAll | segB) : segB; anyAll = true;
						if (!s.rapid && s.laserOn && s.powerS > 0) { bLaser = anyLaser ? (bLaser | segB) : segB; anyLaser = true; }
					}
					if (anyLaser && bLaser.isValid() && !bLaser.isEmpty()) { er.bounds = bLaser; er.hasBounds = true; }
					else if (anyAll && bAll.isValid() && !bAll.isEmpty()) { er.bounds = bAll; er.hasBounds = true; }
					return er;
				});
				QFutureWatcher<EstimateResult> *fw2 = new QFutureWatcher<EstimateResult>(self);
				QPointer<QFutureWatcher<laserapp::GcodeResult>> fwGuard(fw);
				connect(fw2, &QFutureWatcher<EstimateResult>::finished, self, [self, fw2, fwGuard]() {
					if (!self) {
						// MainWindow destroyed; clean up
						if (fwGuard) fwGuard.data()->deleteLater();
						fw2->deleteLater();
						return;
					}
					const EstimateResult er = fw2->future().result();
					self->runJobLastEstimate_ = er.estimate;
					self->runJobLastHasEstimate_ = true;
					self->runJobLastHasBounds_ = er.hasBounds;
					self->runJobLastBounds_ = er.bounds;
					// Update preview bounds overlay.
					if (self->preview_) {
						const bool showOverlay = !self->suppressJobBoundsOverlay_;
						if (showOverlay && er.hasBounds) self->preview_->setJobBoundsRect(er.bounds);
						else self->preview_->clearJobBoundsRect();
					}
					// Toolpath overlay on main canvas.
					if (self->showToolpathPreview_ && self->preview_ && !er.segs.isEmpty()) {
						QPainterPath rapidPath, cutPath, engravePath;
						const bool invertY = self->lastGcodeSettings_.invertY;
						const double canvasH = self->lastGcodeSettings_.canvasHeightMm;
						auto mapPt = [invertY, canvasH](const QPointF &p) -> QPointF {
							return invertY ? QPointF(p.x(), canvasH - p.y()) : p;
						};
						for (const auto &seg : er.segs) {
							const QPointF a = mapPt(seg.a);
							const QPointF b = mapPt(seg.b);
							if (seg.rapid) {
								rapidPath.moveTo(a);
								rapidPath.lineTo(b);
							} else if (seg.laserOn && seg.powerS > 0) {
								if (seg.layerOp == GcodeLayerOp::Cut) {
									cutPath.moveTo(a);
									cutPath.lineTo(b);
								} else {
									engravePath.moveTo(a);
									engravePath.lineTo(b);
								}
							}
						}
						QVector<QPainterPath> paths;
						QVector<QColor> colors;
						if (!rapidPath.isEmpty())  { paths << rapidPath;   colors << QColor(0, 200, 220, 120); }
						if (!engravePath.isEmpty()){ paths << engravePath;  colors << QColor(0, 180,  60, 160); }
						if (!cutPath.isEmpty())    { paths << cutPath;      colors << QColor(220, 40,  40, 160); }
						self->preview_->setExternalPreview(self, QStringLiteral("toolpath"), paths, colors, false);
					} else if (self->preview_) {
						self->preview_->clearExternalPreview(self, QStringLiteral("toolpath"));
					}

					// Safely schedule deletion of the watchers.
					if (fwGuard) {
						fwGuard.data()->deleteLater();
					}
					fw2->deleteLater();
				});
				fw2->setFuture(fut2);
				// NOTE: Do NOT delete fw here - it will be deleted from within fw2's
				// finished handler after fw2 completes.
			});
			fw->setFuture(fut);
		}
	}

	// Bounds overlay in the main preview (always refresh, not just on recompute).
	if (preview_) {
		preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));
		const bool showOverlay = !suppressJobBoundsOverlay_;
		if (showOverlay && runJobLastHasBounds_) {
			auto mapGcodeToScene = [&](const QPointF &pMm) -> QPointF {
				// SvgView scene is +Y down with origin at top-left.
				if (lastGcodeSettings_.invertY) {
					// G-code is +Y up from bottom edge.
					return QPointF(pMm.x(), lastGcodeSettings_.canvasHeightMm - pMm.y());
				}
				// G-code is +Y down from top edge.
				return QPointF(pMm.x(), pMm.y());
			};
			const QRectF b = runJobLastBounds_;
			const QPointF p0 = mapGcodeToScene(QPointF(b.left(), b.top()));
			const QPointF p1 = mapGcodeToScene(QPointF(b.right(), b.bottom()));
			preview_->setJobBoundsRect(QRectF(p0, p1).normalized());
		} else {
			preview_->clearJobBoundsRect();
		}
	}
}
