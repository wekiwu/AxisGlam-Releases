#include "pch.h"
#include "mainwindow.h"
#include "profiles_manager.h"
#include "gcode_export.h"
#include "gcode_parser.h"
#include "gcode_preview_view.h"
#include "machine_profile_dialog.h"
#include "machine_helpers.h"
#include "laser_controller.h"
#include "grbl_controller.h"
#include "ruida_controller.h"
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QSettings>
#include <QToolButton>

void MainWindow::refreshRunJobDock(bool recompute) {

		if (!runJobSummaryLabel_ || !runJobIssuesBox_ || !runJobEstimateLabel_ || !runJobBoundsLabel_ || !runJobSetupLabel_) {

			return;

		}



		QStringList issues;

		QString nextActionId;

		QString nextActionLabel;

		// Build status line based on active machine's preferred controller
		const SendMethod sendMethod = activeMachinePreferredSendMethod();
		QString connectionStatus;
		
		if (sendMethod == SendMethod::XtoolWifi) {
			// Extract Wi-Fi status from status label
			QString wifiStatus = QStringLiteral("-");
			if (xtoolWifiStatusLabel_ && xtoolWifiStatusLabel_->isVisible()) {
				const QString fullText = xtoolWifiStatusLabel_->text();
				const int colonPos = fullText.indexOf(':');
				if (colonPos >= 0 && colonPos + 1 < fullText.length()) {
					wifiStatus = fullText.mid(colonPos + 1).trimmed();
				}
			}
			connectionStatus = QStringLiteral("Wi‑Fi: %1").arg(wifiStatus);
		} else if (sendMethod == SendMethod::Ruida) {
			// Show Ruida controller status
			if (ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected) {
				connectionStatus = QStringLiteral("Ruida: Connected");
			} else {
				connectionStatus = QStringLiteral("Ruida: Not connected");
			}
		} else {
			// GRBL or other - show GRBL connection with transport type
			if (grbl_.isConnected()) {
				// Determine if Serial or TCP based on baud rate (0 = TCP mode)
				const auto session = activeGrblSession();
				const bool isTcp = (session.baudRate == 0);
				connectionStatus = isTcp ? QStringLiteral("GRBL: Connected (TCP)") 
				                         : QStringLiteral("GRBL: Connected (Serial)");
			} else {
				connectionStatus = QStringLiteral("GRBL: Not connected");
			}
		}
		
		runJobSummaryLabel_->setText(QStringLiteral("Machine: %1    %2")

						.arg(machineTypeDisplayName(machineType_))

						.arg(connectionStatus));

		const bool hasDoc = structuredDoc_.has_value();

		const bool hasShapes = hasDoc && !structuredDoc_->shapes.isEmpty();

		bool anyOutputEnabled = false;

		if (hasDoc) {

			for (const auto &sh : structuredDoc_->shapes) {

				if (sh.outputEnabled) {

					anyOutputEnabled = true;

					break;

				}

			}

		}



		// Machine/material selection status (used for guided next-steps).

		const QString activeMachineName = ProfilesManager::instance().activeMachineName().trimmed();

		const QString activeMaterialName = ProfilesManager::instance().activeMaterialName().trimmed();

		const bool hasMachineProfile = !activeMachineName.isEmpty();

		const bool hasMaterial = !activeMaterialName.isEmpty();



		// Job Setup summary (confidence surface).

		QString matLine = QStringLiteral("Material: --");

		if (hasMaterial) {

			const auto m = ProfilesManager::instance().materialByName(activeMaterialName);

			if (!m.name.trimmed().isEmpty()) {

				matLine = QStringLiteral("Material: -%1 (%2 mm)").arg(m.name.trimmed()).arg(m.thicknessMm, 0, 'f', 2);

			} else {

				matLine = QStringLiteral("Material: -%1").arg(activeMaterialName);

			}

		}

		const QString machineLine = hasMachineProfile

			? QStringLiteral("Machine profile: %1").arg(activeMachineName)

			: QStringLiteral("Machine profile: -");

		const QString workspaceLine = QStringLiteral("Work area: %1×%2 mm").arg(lastGcodeSettings_.canvasWidthMm, 0, 'f', 0).arg(lastGcodeSettings_.canvasHeightMm, 0, 'f', 0);

		const QString opticsLine = QStringLiteral("Beam: %1 mm    Kerf: %2 mm").arg(lastGcodeSettings_.beamWidthMm, 0, 'f', 3).arg(lastGcodeSettings_.kerfWidthMm, 0, 'f', 3);

		const QString unitsLine = QStringLiteral("Units: %1 mm per SVG unit").arg(lastGcodeSettings_.mmPerSvgUnit, 0, 'f', 4);

		runJobSetupLabel_->setText(QStringLiteral("%1\n%2\n%3\n%4")

							.arg(machineLine)

							.arg(matLine)

							.arg(workspaceLine)

							.arg(opticsLine + QStringLiteral("    •    ") + unitsLine));



		auto checklistLine = [](bool ok, const QString &label, const QString &linkHtml) {

			const QString mark = ok ? QStringLiteral("[OK]") : QStringLiteral("[ ]");

			if (linkHtml.isEmpty()) return QStringLiteral("<li>%1 %2</li>").arg(mark, label);

			return QStringLiteral("<li>%1 %2 - %3</li>").arg(mark, label, linkHtml);

		};



		// Check if auto-mapping is recommended (layer op doesn't match content).

		bool autoMapRecommended = false;

		int autoMapRecommendationCount = 0;

		if (hasShapes) {

			QVector<bool> layerHasImage(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasFill(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasText(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasStrokeOnly(structuredDoc_->layers.size(), false);

			QVector<double> layerMaxStrokeWidth(structuredDoc_->layers.size(), 0.0);

			QSettings s;

			double scoreStrokeWidth = s.value(QStringLiteral("AutoMap/scoreStrokeWidthMm"), 0.35).toDouble();

			if (!std::isfinite(scoreStrokeWidth)) scoreStrokeWidth = 0.35;

			scoreStrokeWidth = std::clamp(scoreStrokeWidth, 0.01, 5.0);

			for (const auto &sh : structuredDoc_->shapes) {

				if (!sh.outputEnabled) continue;

				if (sh.layerIndex < 0 || sh.layerIndex >= structuredDoc_->layers.size()) continue;

				if (sh.type == laserapp::SvgShapeType::Image) layerHasImage[sh.layerIndex] = true;

				if (sh.type == laserapp::SvgShapeType::Text) layerHasText[sh.layerIndex] = true;

				if (!sh.style.fillNone) layerHasFill[sh.layerIndex] = true;

				const bool strokePresent = (sh.style.strokeStyle != Qt::NoPen) && (sh.style.strokeWidth > 0.0);

				if (strokePresent && sh.style.fillNone) layerHasStrokeOnly[sh.layerIndex] = true;

				if (strokePresent) layerMaxStrokeWidth[sh.layerIndex] = std::max(layerMaxStrokeWidth[sh.layerIndex], sh.style.strokeWidth);

			}

			for (int i = 0; i < structuredDoc_->layers.size(); ++i) {

				const auto &layer = structuredDoc_->layers[i];

				bool wantsEngraveFill = layerHasImage[i] || layerHasFill[i];

				bool wantsEngraveLine = layerHasText[i] || (layerHasStrokeOnly[i] && layerMaxStrokeWidth[i] > 0.0 && layerMaxStrokeWidth[i] <= scoreStrokeWidth);

				bool mismatch = false;

				if (wantsEngraveFill) {

					mismatch = !(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill);

				} else if (wantsEngraveLine) {

					mismatch = !(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Line);

				}

				if (mismatch) {

					autoMapRecommendationCount++;

				}

			}

			autoMapRecommended = (autoMapRecommendationCount > 0);

		}



		// Required gates.

		if (!hasDoc) {

			issues << QStringLiteral("No document loaded.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("open");

				nextActionLabel = QStringLiteral("Open…");

			}

		} else if (!hasShapes) {

			issues << QStringLiteral("Document has no shapes.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("import-svg");

				nextActionLabel = QStringLiteral("Import SVG…");

			}

		} else if (!anyOutputEnabled) {

			issues << QStringLiteral("All shapes are disabled for output.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("show-cuts");

				nextActionLabel = QStringLiteral("Show Cuts && Layers");

			}

		}



		// Strongly recommended (pro feel).

		if (hasShapes && !hasMachineProfile) {

			issues << QStringLiteral("No machine profile selected (bed size/power/speeds)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("select-machine");

				nextActionLabel = QStringLiteral("Select Machine…");

			}

		}

		if (hasShapes && !hasMaterial) {

			issues << QStringLiteral("No material selected (speeds/power defaults may be wrong)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("show-materials");

				nextActionLabel = QStringLiteral("Show Materials");

			}

		}

		if (hasShapes && autoMapRecommended) {

			issues << QStringLiteral("Layer operations may not match the content (auto-map recommended)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("auto-map-apply");

				nextActionLabel = QStringLiteral("Auto Map + Apply");

			}

		}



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

				// Show immediate feedback.

				runJobEstimateLabel_->setText(QStringLiteral("Computing…"));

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

					// Copy necessary values to avoid capturing 'this' in the worker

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

					// Capture fw via QPointer to safely handle the case where fw gets deleted

					// before fw2 finishes (e.g., if refreshRunJobDock is called again quickly).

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

						// Update preview bounds on GUI thread.

						if (self->preview_) {

							const bool showOverlay = (self->runJobDock_ && self->runJobDock_->isVisible() && !self->suppressJobBoundsOverlay_);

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

						// Trigger UI refresh for labels below (will use new runJobLastEstimate_ etc.).

					});

					fw2->setFuture(fut2);

					// NOTE: Do NOT delete fw here - it will be deleted from within fw2's

					// finished handler after fw2 completes. Deleting fw prematurely causes

					// a use-after-free crash when fw2's lambda accesses the captured fw pointer.

				});

				fw->setFuture(fut);

			}

		}



		if (runJobLastHasEstimate_) {

			const auto &est = runJobLastEstimate_;

			QString line = QStringLiteral("Estimated runtime: %1").arg(formatDurationHms(est.totalTimeSec));

			if (machineType_ == laserapp::MachineType::GrblLaser) {

				line += QStringLiteral("    Laser-on: %1").arg(formatDurationHms(est.totalLaserOnTimeSec));

			}

			line += QStringLiteral("    Travel: %1 mm").arg(est.totalTravelMm, 0, 'f', 0);

			runJobEstimateLabel_->setText(line);

		} else {

			runJobEstimateLabel_->setText(QStringLiteral("Estimated runtime: -"));

		}



		if (runJobLastHasBounds_) {

			const QRectF b = runJobLastBounds_;

			runJobBoundsLabel_->setText(QStringLiteral("Job bounds: %1×%2 mm").arg(b.width(), 0, 'f', 1).arg(b.height(), 0, 'f', 1));

		} else {

			runJobBoundsLabel_->setText(QStringLiteral("Job bounds: -"));

		}



		// Bounds overlay in the main preview.

		if (preview_) {

			preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));

			const bool showOverlay = (runJobDock_ && runJobDock_->isVisible() && !suppressJobBoundsOverlay_);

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



		if (!runJobLastWarnings_.trimmed().isEmpty()) {

			issues << QStringLiteral("Warnings:\n%1").arg(runJobLastWarnings_.trimmed());

		}

		if (!runJobLastHasEstimate_ && structuredDoc_.has_value() && !structuredDoc_->shapes.isEmpty()) {

			issues << QStringLiteral("Click 'Update' to compute an estimate.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("update");

				nextActionLabel = QStringLiteral("Update");

			}

		}



		// Bounds vs canvas check (requires a computed estimate/bounds).

		if (runJobLastHasBounds_) {

			const QRectF canvas(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

			if (canvas.isValid() && !canvas.isEmpty()) {

				const QRectF b = runJobLastBounds_;

				if (!canvas.contains(b)) {

					const bool fitsSize = (b.width() <= canvas.width() + 1e-6) && (b.height() <= canvas.height() + 1e-6);

					issues << QStringLiteral("Job is outside the work area.");

					if (nextActionId.isEmpty()) {

						if (fitsSize) {

							nextActionId = QStringLiteral("center-job");

							nextActionLabel = QStringLiteral("Center Job");

						} else {

							nextActionId = QStringLiteral("gcode-settings");

							nextActionLabel = QStringLiteral("G-code Settings…");

						}

					}

				}

			}

		}



		// Confidence step: when ready, encourage framing the computed job bounds.

		if (nextActionId.isEmpty() && grbl_.isConnected() && !grbl_.isSending() && runJobLastHasBounds_) {

			nextActionId = QStringLiteral("frame-job");

			nextActionLabel = QStringLiteral("Frame Job Bounds");

		}



		// Render as a guided checklist with links.

		QString html;

		html += QStringLiteral("<div style='font-size: 10pt;'>");

		html += QStringLiteral("<b>Ready to Run</b>");

		html += QStringLiteral("<ul>");

		html += checklistLine(hasDoc, QStringLiteral("Load a project"), QStringLiteral("<a href='runjob:open'>Open…</a> or <a href='runjob:import-svg'>Import SVG…</a>"));

		html += checklistLine(hasShapes, QStringLiteral("Has shapes to output"), QString());

		html += checklistLine(anyOutputEnabled, QStringLiteral("Output enabled"), QStringLiteral("<a href='runjob:show-cuts'>Show Cuts && Layers</a>"));

		html += checklistLine(hasMachineProfile, QStringLiteral("Machine profile selected"), QStringLiteral("<a href='runjob:select-machine'>Select Machine…</a>"));

		html += checklistLine(hasMaterial, QStringLiteral("Material selected"), QStringLiteral("<a href='runjob:show-materials'>Show Materials</a>"));

		html += checklistLine(!autoMapRecommended, QStringLiteral("Layer ops match content"), QStringLiteral("<a href='runjob:auto-map-apply'>Auto Map + Apply</a>"));

		html += checklistLine(runJobLastHasEstimate_, QStringLiteral("Estimate computed"), QStringLiteral("<a href='runjob:update'>Update</a>"));

		{

			const QRectF canvas(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

			// For CurrentPosition mode, bounds are relative to the laser head
			// position (G92 origin), not to the machine origin. The job will fit
			// as long as its dimensions don't exceed the canvas — the canvas check
			// against absolute position doesn't apply.
			bool inside = false;
			if (lastGcodeSettings_.startFrom == laserapp::StartFrom::CurrentPosition) {
				inside = runJobLastHasBounds_
					&& runJobLastBounds_.width() <= lastGcodeSettings_.canvasWidthMm + 0.1
					&& runJobLastBounds_.height() <= lastGcodeSettings_.canvasHeightMm + 0.1;
			} else {
				inside = runJobLastHasBounds_ && canvas.isValid() && !canvas.isEmpty() && canvas.contains(runJobLastBounds_);
			}

			const QString link = runJobLastHasBounds_ ? QStringLiteral("<a href='runjob:center-job'>Center Job</a>")

									  : QStringLiteral("<a href='runjob:update'>Update</a>");

			html += checklistLine(inside, QStringLiteral("Job inside work area"), link);

		}

		// Speed/power sanity checks across enabled layers.
		if (hasShapes) {
			bool hasPowerIssue = false;
			QStringList powerNotes;
			for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
				const auto &layer = structuredDoc_->layers[i];
				if (layer.opType == laserapp::LayerOperationType::Label) continue;
				// Check if layer has any enabled shapes.
				bool layerUsed = false;
				for (const auto &sh : structuredDoc_->shapes) {
					if (sh.outputEnabled && sh.layerIndex == i) { layerUsed = true; break; }
				}
				if (!layerUsed) continue;
				const QString ln = layer.name.isEmpty() ? QStringLiteral("Layer %1").arg(i) : layer.name;
				if (layer.powerS >= 1000) {
					hasPowerIssue = true;
					powerNotes << QStringLiteral("%1: 100%% power").arg(ln);
				}
				if (layer.powerS <= 0) {
					hasPowerIssue = true;
					powerNotes << QStringLiteral("%1: 0%% power (won't cut)").arg(ln);
				}
				if (layer.feedRateMmPerMin <= 0.0) {
					hasPowerIssue = true;
					powerNotes << QStringLiteral("%1: 0 speed").arg(ln);
				}
			}
			const QString powerLink = QStringLiteral("<a href='runjob:show-cuts'>Review Layers</a>");
			html += checklistLine(!hasPowerIssue, QStringLiteral("Speed/power look safe"), powerLink);
			if (hasPowerIssue) {
				for (const auto &note : powerNotes)
					issues << QStringLiteral("⚠ %1").arg(note);
			}
		}

		html += QStringLiteral("</ul>");

		if (!issues.isEmpty()) {

			html += QStringLiteral("<b>Notes</b><br/>");

			for (const auto &it : issues) {

				html += QStringLiteral("• %1<br/>").arg(it.toHtmlEscaped());

			}

		}

		if (runJobLastHasBounds_) {

			html += QStringLiteral("<div style='margin-top:6px;'>");

			if (grbl_.isConnected() && !grbl_.isSending()) {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · <a href='runjob:frame-job'>Frame Job Bounds</a>");

			} else if (!grbl_.isConnected()) {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · Frame Job Bounds (connect GRBL)");

			} else {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · Frame Job Bounds (busy)");

			}

			html += QStringLiteral("</div>");

		}

		html += QStringLiteral("</div>");

		runJobIssuesBox_->setHtml(html);



		runJobNextActionId_ = nextActionId;

		if (runJobFixNextBtn_) {

			if (nextActionId.isEmpty()) {

				runJobFixNextBtn_->setText(QStringLiteral("Fix Next"));

				runJobFixNextBtn_->setEnabled(false);

			} else {

				runJobFixNextBtn_->setText(QStringLiteral("Fix Next: %1").arg(nextActionLabel));

				runJobFixNextBtn_->setEnabled(true);

			}

		}



		// Gentle auto-open (non-modal only) when shown, once per next-action change.

		if (runJobDock_ && runJobDock_->isVisible() && !nextActionId.isEmpty() && runJobLastAutoOpenedActionId_ != nextActionId) {

			if (nextActionId == QStringLiteral("show-materials")) {

				showMaterialsLibrary(true);

				runJobLastAutoOpenedActionId_ = nextActionId;

			} else if (nextActionId == QStringLiteral("show-cuts")) {

				if (toggleOperationsDockAction_) toggleOperationsDockAction_->setChecked(true);

				if (operationsDock_) operationsDock_->raise();

				runJobLastAutoOpenedActionId_ = nextActionId;

			}

		}

		// --- Enable/disable send actions based on connection state & machine type ---
		// Reuse sendMethod from earlier in this function
		const bool hasQueuedGcode = runJobLastHasEstimate_ && !runJobLastGcode_.trimmed().isEmpty();
		const bool grblReady = grbl_.isConnected() && !grbl_.isSending() && hasQueuedGcode;
		const bool wifiReady = xtoolWifiHostConfigured_ && !xtoolWifiHost_.isEmpty() && hasQueuedGcode;
		const bool ruidaReady = ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected;
		
		// Enable actions based on what's available for this machine type
		if (runJobSendGrblAction_) runJobSendGrblAction_->setEnabled(grblReady && sendMethod == SendMethod::GrblSerial);
		if (runJobQueueGrblAction_) runJobQueueGrblAction_->setEnabled(grblReady && sendMethod == SendMethod::GrblSerial);
		if (runJobSendWifiAction_) runJobSendWifiAction_->setEnabled(wifiReady && sendMethod == SendMethod::XtoolWifi);

		if (runJobQueueBtn_) {
			auto *sendBtn = qobject_cast<QToolButton *>(runJobQueueBtn_);
			if (sendBtn) {
				// Auto-switch default action based on machine type
				if (sendMethod == SendMethod::XtoolWifi && wifiReady && runJobSendWifiAction_) {
					sendBtn->setDefaultAction(runJobSendWifiAction_);
					sendBtn->setEnabled(true);
					sendBtn->setToolTip(QStringLiteral("Send job to xTool via Wi-Fi"));
				} else if (sendMethod == SendMethod::GrblSerial && grblReady && runJobSendGrblAction_) {
					sendBtn->setDefaultAction(runJobSendGrblAction_);
					sendBtn->setEnabled(true);
					sendBtn->setToolTip(QStringLiteral("Send job to GRBL controller"));
				} else if (sendMethod == SendMethod::Ruida) {
					// For Ruida: explain that direct G-code send isn't available (needs .rd file)
					if (!ruidaReady) {
						sendBtn->setToolTip(QStringLiteral("Connect to Ruida controller first (Machine → Connect)"));
					} else {
						sendBtn->setToolTip(QStringLiteral("Ruida: Use Process Job to generate and send, or export .rd via RDWorks"));
					}
					sendBtn->setEnabled(false);
				} else if (sendMethod == SendMethod::GcodeController) {
					// Non-GRBL streaming controller (Smoothie, etc.)
					auto *ctrl = getActiveController();
					const bool ctrlReady = ctrl
						&& ctrl->connectionState() == laserapp::ConnectionState::Connected
						&& !ctrl->isSending() && hasQueuedGcode;
					if (ctrlReady) {
						if (runJobSendGrblAction_) sendBtn->setDefaultAction(runJobSendGrblAction_);
						sendBtn->setEnabled(true);
						sendBtn->setToolTip(QString(QStringLiteral("Send job to %1")).arg(ctrl->displayName()));
					} else {
						sendBtn->setEnabled(false);
						sendBtn->setToolTip(ctrl ? QString(QStringLiteral("Connect to %1 first")).arg(ctrl->displayName())
						                         : QStringLiteral("No controller available"));
					}
				} else if (sendMethod == SendMethod::Unsupported) {
					sendBtn->setToolTip(QStringLiteral("This controller type requires Process Job or manual export"));
					sendBtn->setEnabled(false);
				} else {
					// No controller ready
					sendBtn->setEnabled(false);
					sendBtn->setToolTip(QStringLiteral("Connect to machine controller first"));
				}
			} else {
				// Fallback if not a QToolButton
				runJobQueueBtn_->setEnabled(grblReady || wifiReady);
			}
		}

		if (runJobCenterBtn_) {

			const bool unitsOk = std::isfinite(lastGcodeSettings_.mmPerSvgUnit) && lastGcodeSettings_.mmPerSvgUnit > 1e-12;

			const bool canvasOk = std::isfinite(lastGcodeSettings_.canvasWidthMm) && std::isfinite(lastGcodeSettings_.canvasHeightMm)

							&& lastGcodeSettings_.canvasWidthMm > 0.0 && lastGcodeSettings_.canvasHeightMm > 0.0;

			runJobCenterBtn_->setEnabled(hasShapes && unitsOk && canvasOk);

		}

		if (runJobFrameBoundsBtn_) {
			// Check for any connected controller: GRBL, xTool WiFi, or other controllers
			auto *activeCtrl = getActiveController();
			const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
			const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();
			const bool anyConnected = grbl_.isConnected() || ctrlConnected || wifiConnected;
			const bool anySending = grbl_.isSending() || (activeCtrl && activeCtrl->isSending());
			runJobFrameBoundsBtn_->setEnabled(hasShapes && anyConnected && !anySending);
		}

		if (runJobDryRunBtn_) {
			auto *activeCtrl = getActiveController();
			const bool ctrlCanRun = activeCtrl
				&& activeCtrl->connectionState() == laserapp::ConnectionState::Connected
				&& activeCtrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)
				&& !activeCtrl->isSending();
			const bool grblReady = grbl_.isConnected() && !grbl_.isSending();
			runJobDryRunBtn_->setEnabled(hasShapes && (grblReady || ctrlCanRun));
		}

	}
