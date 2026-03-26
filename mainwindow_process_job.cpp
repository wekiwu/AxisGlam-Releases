// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"

#include "camera_dock_widget.h"
#include "camera_manager.h"
#include "grbl_controller.h"
#include "grbl_auto_detector.h"
#include "machine_manager_compartment.h"
#include "android_usb_bridge.h"
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
#include <QSerialPortInfo>
#endif
#include "laser_controller.h"
#include "machine_helpers.h"
#include "machine_profile_editor.h"
#include "ruida_controller.h"
#include "smoothie_controller.h"
#include "controller_registry.h"
#include "gcode_parser.h"
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QGraphicsDropShadowEffect>
#include "galvo_controller.h"
#include <QScrollBar>
#include <QActionGroup>
#include "network_helpers.h"
#include "industrial_controller.h"
#include "fleet_manager.h"
#include "machine_session.h"
#include "load_image_from_href.h"
#include "raster_toolchain.h"
#include "data_uri_utils.h"
#include "machine_profile_dialog.h"
#include "main_helpers.h"
#include <QDir>
#include <QStandardPaths>
#include <QMessageBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QSettings>
#include <QTextStream>
#include <QRegularExpression>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QGroupBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QDateTime>
#include <QFormLayout>
#include <QRadioButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QApplication>
#include <QClipboard>
#include "profiles_manager.h"

// ---------------------------------------------------------------------------
// Helper: split an SvgDocument into per-machine sub-documents based on
// SvgLayer::machineAssignment.  Layers with an empty assignment are grouped
// under activeMachineName (the default / active machine).
// ---------------------------------------------------------------------------
static QMap<QString, laserapp::SvgDocument> splitDocByMachineAssignment(
		const laserapp::SvgDocument &doc, const QString &activeMachineName)
{
	// Build layer-index → machine name mapping.
	QMap<int, QString> layerMachine;
	bool hasAssignment = false;
	for (int i = 0; i < doc.layers.size(); ++i) {
		QString m = doc.layers[i].machineAssignment.trimmed();
		if (m.isEmpty())
			m = activeMachineName;
		else
			hasAssignment = true;
		layerMachine[i] = m;
	}

	// Fast path: if no layer has a non-default assignment return a single-entry map.
	if (!hasAssignment) {
		QMap<QString, laserapp::SvgDocument> result;
		result[activeMachineName] = doc;
		return result;
	}

	// Collect unique machine names preserving layer order.
	QStringList machineOrder;
	QSet<QString> seen;
	for (int i = 0; i < doc.layers.size(); ++i) {
		const QString &m = layerMachine[i];
		if (!seen.contains(m)) {
			machineOrder.append(m);
			seen.insert(m);
		}
	}

	QMap<QString, laserapp::SvgDocument> result;
	for (const QString &machineName : machineOrder) {
		laserapp::SvgDocument sub;
		sub.width = doc.width;
		sub.height = doc.height;
		sub.viewBox = doc.viewBox;

		// Map from original layer index → new layer index in the sub-document.
		QMap<int, int> layerRemap;
		for (int i = 0; i < doc.layers.size(); ++i) {
			if (layerMachine[i] == machineName) {
				layerRemap[i] = sub.layers.size();
				sub.layers.append(doc.layers[i]);
			}
		}

		// Copy shapes whose layerIndex belongs to this machine.
		for (const auto &shape : doc.shapes) {
			if (layerRemap.contains(shape.layerIndex)) {
				laserapp::SvgShape s = shape;
				s.layerIndex = layerRemap[shape.layerIndex];
				sub.shapes.append(s);
			}
		}

		result[machineName] = sub;
	}
	return result;
}

void MainWindow::processJob(bool pauseAtEnd) {

		lastGcodeSettings_.machineType = machineType_;

		const bool usingExternalGcode = !externalProcessGcode_.isEmpty();

		QString warnings;

		QString gcode;

		laserapp::SvgDocument exportDoc;
		laserapp::SvgDocument exportDocSource;
		AutomaticPartAlignmentState detectedAutomaticAlignment;

		bool hasExportDoc = false;
		bool automaticAlignmentApplied = false;
		QString automaticAlignmentStatus;

		// Per-machine gcode map: machine profile name → gcode.
		// Populated when layers have machineAssignment set; otherwise empty
		// (meaning the single 'gcode' string covers everything).
		QMap<QString, QString> perMachineGcode;
		QMap<QString, QString> perMachineWarnings;

		laserapp::GcodeSettings exportSettings = lastGcodeSettings_;

		if (usingExternalGcode) {
			clearAutomaticPartAlignment();

			gcode = externalProcessGcode_;

			warnings = externalProcessWarnings_;

			externalProcessGcode_.clear();

			externalProcessWarnings_.clear();

		} else {

			if (!structuredDoc_.has_value()) {

				statusBar()->showMessage("Process requires structured edit (simple SVG).", 5000);

				return;

			}

			// Skip G-code settings prompt and go directly to Process Job dialog

			// if (!promptGcodeSettings(lastGcodeSettings_)) {

			// 	return;

			// }

			// Sync rotary settings before G-code generation.

			lastGcodeSettings_.rotaryEnabled = (machineSurfaceMode_ == MachineSurfaceMode::Rotary);

			lastGcodeSettings_.rotaryObjectDiameterMm = rotaryObjectDiameterMm_;

			lastGcodeSettings_.rotaryRollerDiameterMm = rotaryRollerDiameterMm_;

			lastGcodeSettings_.rotaryIsChuck = rotaryIsChuck_;

			lastGcodeSettings_.rotaryMirrorOutput = rotaryMirrorOutput_;

			lastGcodeSettings_.rotaryAxis = rotaryAxis_;

			// Sync cylinder correction settings
			lastGcodeSettings_.cylinderCorrectionEnabled = cylinderCorrectionEnabled_;
			lastGcodeSettings_.cylinderDiameterMm = cylinderCorrectionDiameterMm_;
			lastGcodeSettings_.cylinderCorrectionXAxis = cylinderCorrectionXAxis_;

			exportSettings = lastGcodeSettings_;

			int serialUsed = 0;

			exportDocSource = buildExportDocWithVariableText(&serialUsed);
			exportDoc = exportDocSource;
			automaticAlignmentApplied = prepareAutomaticPartAlignment(exportDocSource, &exportDoc, &automaticAlignmentStatus);
			if (automaticAlignmentApplied) {
				detectedAutomaticAlignment = automaticPartAlignment_;
			}

			hasExportDoc = true;

#ifdef QT_DEBUG
			qDebug() << "[processJob] startFrom=" << int(exportSettings.startFrom)
				<< "useAbsolute=" << exportSettings.useAbsolute
				<< "jobOrigin=" << int(exportSettings.jobOrigin);
#endif

			// Check if any layers have a non-default machineAssignment.
			bool hasPerMachineAssignment = false;
			for (const auto &layer : exportDoc.layers) {
				if (!layer.machineAssignment.trimmed().isEmpty()) {
					hasPerMachineAssignment = true;
					break;
				}
			}

			if (hasPerMachineAssignment) {
				// Split the document by machine assignment and generate gcode per machine.
				// Use the active GRBL session's label as the default machine name, since
				// machineAssignment stores session labels (from the layer table combo).
				const QString activeName = (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblSessions_.size())
					? (grblSessions_[grblActiveIndex_]->label.isEmpty()
						? QStringLiteral("Controller %1").arg(grblSessions_[grblActiveIndex_]->id)
						: grblSessions_[grblActiveIndex_]->label)
					: ProfilesManager::instance().activeMachineName();

				// Split from the UNALIGNED source so each sub-doc gets its own alignment.
				QMap<QString, laserapp::SvgDocument> subDocs = splitDocByMachineAssignment(exportDocSource, activeName);

				for (auto it = subDocs.begin(); it != subDocs.end(); ++it) {
					laserapp::SvgDocument &subDoc = it.value();

					// Find the session for this machine to get its preferred camera.
					QString cameraId;
					for (int si = 0; si < grblSessions_.size(); ++si) {
						if (grblSessions_[si]->label.compare(it.key(), Qt::CaseInsensitive) == 0) {
							cameraId = grblSessions_[si]->preferredCameraSourceId;
							break;
						}
					}

					// Apply per-machine camera alignment if the session has a camera,
					// otherwise fall back to the global alignment result.
					if (!cameraId.isEmpty() && automaticPartAlignmentEnabled()) {
						AutomaticPartAlignmentState machineAlignment;
						if (computeAlignmentForMachine(subDoc, cameraId, machineAlignment, nullptr)) {
							applyGlobalTransformToDocument(subDoc, machineAlignment.jobTransform);
						}
					} else if (automaticAlignmentApplied) {
						applyGlobalTransformToDocument(subDoc, detectedAutomaticAlignment.jobTransform);
					}

					laserapp::GcodeResult subRes = laserapp::generateGrblLaserGcode(subDoc, exportSettings);
					if (!subRes.gcode.isEmpty()) {
						perMachineGcode[it.key()] = subRes.gcode;
						perMachineWarnings[it.key()] = subRes.warnings;
					}
				}

				// Use the active machine's gcode (or the first available) for the preview/dialog.
				if (perMachineGcode.contains(activeName)) {
					gcode = perMachineGcode[activeName];
					warnings = perMachineWarnings[activeName];
				} else if (!perMachineGcode.isEmpty()) {
					gcode = perMachineGcode.first();
					warnings = perMachineWarnings.first();
				}
			} else {
				// Single machine — generate gcode for the full document.
				laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, exportSettings);
				gcode = res.gcode;
				warnings = res.warnings;
			}

			if (gcode.isEmpty()) {

				QMessageBox::information(this, "Process", "No G-code was generated (no shapes?).");

				return;

			}

		}



		const int wattsForEstimate = (machineType_ == laserapp::MachineType::GrblLaser) ? machineLaserWatts_ : 0;

		QString gcodeActive = gcode;

		QString warningsActive = warnings;

		QString gcodeBase = gcode;

		QString warningsBase = warnings;

		double previewCanvasWidthMm = lastGcodeSettings_.canvasWidthMm;

		double previewCanvasHeightMm = lastGcodeSettings_.canvasHeightMm;

		bool previewInvertY = lastGcodeSettings_.invertY;

		auto isHugeGcode = [](const QString &code) {

			const int charCount = code.size();

			const int lineCount = code.count('\n') + 1;

			return (charCount > 2000000) || (lineCount > 200000);

		};

		bool hugeGcode = isHugeGcode(gcodeActive);



		// Save machine control dock visibility state and embed in dialog

		const QByteArray dockStateBefore = saveState();

		struct DockEmbedState {

			QDockWidget *dock = nullptr;

			QDockWidget::DockWidgetFeatures features = QDockWidget::NoDockWidgetFeatures;

			bool wasVisible = false;

			bool wasFloating = false;

		};

		auto embedDock = [&](QDockWidget *dock, QWidget *newParent) -> DockEmbedState {

			DockEmbedState state;

			if (!dock) return state;

			state.dock = dock;

			state.features = dock->features();

			state.wasVisible = dock->isVisible();

			state.wasFloating = dock->isFloating();

			removeDockWidget(dock);

			dock->setParent(newParent);

			dock->setFloating(false);

			dock->setFeatures(QDockWidget::NoDockWidgetFeatures);

			dock->setVisible(true);

			return state;

		};

		QVector<DockEmbedState> embeddedDocks;

		const bool grblConnectionWasVisible = grblConnectionDock_ ? grblConnectionDock_->isVisible() : false;

		if (grblConnectionDock_) grblConnectionDock_->setVisible(false);



		QDialog dlg(this);

		dlg.setWindowTitle("Process Job");

		dlg.setObjectName(QStringLiteral("processJobDialog"));

		dlg.setWindowFlags(Qt::Dialog
			| Qt::WindowTitleHint
			| Qt::WindowSystemMenuHint
			| Qt::WindowMinimizeButtonHint
			| Qt::WindowMaximizeButtonHint
			| Qt::WindowCloseButtonHint);

		dlg.setWindowState(Qt::WindowMaximized);

		{

			QScreen *screen = QGuiApplication::primaryScreen();

			QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);

#ifdef Q_OS_ANDROID
		// Android: use full screen
		dlg.resize(avail.width(), avail.height());
		dlg.setMinimumSize(0, 0);
#else
		const int targetW = std::min(1280, int(avail.width() * 0.98));

		const int targetH = std::min(740, int(avail.height() * 0.92));

		dlg.resize(std::max(900, targetW), std::max(620, targetH));

		dlg.setMinimumHeight(std::max(600, int(avail.height() * 0.70)));
#endif

	}

	auto *layout = new QVBoxLayout(&dlg);

#ifdef Q_OS_ANDROID
	layout->setContentsMargins(2, 2, 2, 2);
	layout->setSpacing(2);
#else
	layout->setContentsMargins(8, 8, 8, 4);

	layout->setSpacing(8);
#endif



		// Main body with embedded machine panels

		auto *processBody = new QWidget(&dlg);

		auto *grid = new QGridLayout(processBody);

		grid->setContentsMargins(0, 0, 0, 0);
#ifdef Q_OS_ANDROID
		grid->setSpacing(2);
#else
		grid->setSpacing(12);
#endif



		auto applyCardShadow = [](QWidget *w) {

			if (!w) return;

			auto *shadow = new QGraphicsDropShadowEffect(w);

			shadow->setBlurRadius(22);

			shadow->setOffset(0, 6);

			shadow->setColor(QColor(0, 0, 0, 110));

			w->setGraphicsEffect(shadow);

		};



	std::function<void()> positionFloatingOverlays; // Forward declare so updateWarningsUi can use it
	std::function<void()> updateWarningsUi;

	QToolButton *warningsBtn = nullptr;

	QLabel *warningsSummary = nullptr;

	auto *warnRow = new QWidget(&dlg);

	warnRow->setObjectName(QStringLiteral("processJobWarnings"));

	auto *wl = new QHBoxLayout(warnRow);

	wl->setContentsMargins(0, 0, 0, 0);

	wl->setSpacing(6);

	warningsBtn = new QToolButton(warnRow);


		updateWarningsUi = [warningsBtn, warningsSummary, warnRow, &warningsActive, &positionFloatingOverlays]() {

			const QString trimmed = warningsActive.trimmed();

			const bool hasWarn = !trimmed.isEmpty();

			warnRow->setVisible(hasWarn);

			if (warningsBtn) {

				const int warnCount = trimmed.split('\n', Qt::SkipEmptyParts).size();

				warningsBtn->setText(QStringLiteral("Warnings (%1)").arg(warnCount));

			}

			if (warningsSummary) {

				const QStringList lines = trimmed.split('\n', Qt::SkipEmptyParts);

				const int maxLines = std::min(3, int(lines.size()));

				QStringList summaryLines;

				for (int i = 0; i < maxLines; ++i) summaryLines << lines[i].trimmed();

				warningsSummary->setText(summaryLines.join(QStringLiteral(" • ")));

			}

			// Reposition after visibility change
			if (positionFloatingOverlays) {
				QTimer::singleShot(0, [&positionFloatingOverlays]() {
					positionFloatingOverlays();
				});
			}

		};

		updateWarningsUi();

		QObject::connect(warningsBtn, &QToolButton::clicked, &dlg, [this, &warningsActive]() {

			const QString trimmed = warningsActive.trimmed();

			if (trimmed.isEmpty()) return;

			QDialog wdlg(this);

			wdlg.setWindowTitle(QStringLiteral("Warnings"));

			wdlg.resize(700, 400);

			auto *wlay = new QVBoxLayout(&wdlg);

			auto *box = new QTextBrowser(&wdlg);

			box->setPlainText(trimmed);

			wlay->addWidget(box, 1);

			auto *wbuttons = new QDialogButtonBox(QDialogButtonBox::Close, &wdlg);

			QObject::connect(wbuttons, &QDialogButtonBox::rejected, &wdlg, &QDialog::reject);

			wlay->addWidget(wbuttons);

			wdlg.exec();

		});



		const bool tilingAvailable = (!usingExternalGcode && hasExportDoc);

		QGroupBox *tilingBox = new QGroupBox(QStringLiteral("Tiling (Oversized Jobs)"), &dlg);

		tilingBox->setCheckable(true);

		tilingBox->setChecked(false);

		tilingBox->setVisible(false);

		tilingBox->setToolTip(QStringLiteral("Split the job into tiles sized to your work area so you can reposition material between passes."));

		applyCardShadow(tilingBox);

		auto *tileLayout = new QHBoxLayout(tilingBox);

		tileLayout->setContentsMargins(12, 8, 12, 8);

		tileLayout->setSpacing(16);



		// Spin boxes for tile configuration

		QDoubleSpinBox *tileWidthSpin = new QDoubleSpinBox(tilingBox);

		tileWidthSpin->setRange(10.0, 100000.0);

		tileWidthSpin->setDecimals(1);

		tileWidthSpin->setSuffix(QStringLiteral(" mm"));

		tileWidthSpin->setValue(lastGcodeSettings_.canvasWidthMm);

		tileWidthSpin->setFixedWidth(90);

		QDoubleSpinBox *tileHeightSpin = new QDoubleSpinBox(tilingBox);

		tileHeightSpin->setRange(10.0, 100000.0);

		tileHeightSpin->setDecimals(1);

		tileHeightSpin->setSuffix(QStringLiteral(" mm"));

		tileHeightSpin->setValue(lastGcodeSettings_.canvasHeightMm);

		tileHeightSpin->setFixedWidth(90);

		QDoubleSpinBox *tileOverlapSpin = new QDoubleSpinBox(tilingBox);

		tileOverlapSpin->setRange(0.0, 5000.0);

		tileOverlapSpin->setDecimals(1);

		tileOverlapSpin->setSuffix(QStringLiteral(" mm"));

		tileOverlapSpin->setValue(0.0);

		tileOverlapSpin->setFixedWidth(80);

		QCheckBox *tileMarksCheck = new QCheckBox(QStringLiteral("Marks"), tilingBox);

		tileMarksCheck->setToolTip(QStringLiteral("Add registration marks for alignment"));

		QDoubleSpinBox *tileMarkSizeSpin = new QDoubleSpinBox(tilingBox);

		tileMarkSizeSpin->setRange(1.0, 200.0);

		tileMarkSizeSpin->setDecimals(1);

		tileMarkSizeSpin->setSuffix(QStringLiteral(" mm"));

		tileMarkSizeSpin->setValue(6.0);

		tileMarkSizeSpin->setVisible(false); // Hidden, use default

		QDoubleSpinBox *tileMarkOffsetSpin = new QDoubleSpinBox(tilingBox);

		tileMarkOffsetSpin->setRange(0.0, 200.0);

		tileMarkOffsetSpin->setDecimals(1);

		tileMarkOffsetSpin->setSuffix(QStringLiteral(" mm"));

		tileMarkOffsetSpin->setValue(5.0);

		tileMarkOffsetSpin->setVisible(false); // Hidden, use default

		QSpinBox *tileColSpin = new QSpinBox(tilingBox);

		tileColSpin->setRange(1, 1);

		tileColSpin->setFixedWidth(50);

		QSpinBox *tileRowSpin = new QSpinBox(tilingBox);

		tileRowSpin->setRange(1, 1);

		tileRowSpin->setFixedWidth(50);

		auto *tilePrevBtn = new QToolButton(tilingBox);

		tilePrevBtn->setText(QStringLiteral("◀"));

		tilePrevBtn->setToolTip(QStringLiteral("Previous tile"));

		tilePrevBtn->setFixedSize(28, 28);

		auto *tileNextBtn = new QToolButton(tilingBox);

		tileNextBtn->setText(QStringLiteral("▶"));

		tileNextBtn->setToolTip(QStringLiteral("Next tile"));

		tileNextBtn->setFixedSize(28, 28);

		auto *tileExportAllBtn = new QPushButton(QStringLiteral("Export All…"), tilingBox);

		tileExportAllBtn->setFixedWidth(90);



		// Labels for info display

		QLabel *tileGridLabel = new QLabel(tilingBox);

		tileGridLabel->setStyleSheet(QStringLiteral("color: #9db3d8;"));

		QLabel *tileOffsetLabel = new QLabel(tilingBox);

		tileOffsetLabel->setStyleSheet(QStringLiteral("color: #9db3d8;"));

		tileOffsetLabel->setVisible(false); // Too verbose for compact layout

		// Long Material (Passthrough) mode: tile only in Y
		auto *longMaterialCheck = new QCheckBox(QStringLiteral("Long Material"), tilingBox);
		longMaterialCheck->setToolTip(QStringLiteral(
			"Long material passthrough mode: tiles only in the Y (feed) direction.\n"
			"Width is locked to the machine work area.\n"
			"Shows the advance distance you need to feed the material between passes."));
		QSettings tileS("AxisGlam", "AxisGlam");
		longMaterialCheck->setChecked(tileS.value("tiling/longMaterial", false).toBool());

		auto *longAdvanceLabel = new QLabel(tilingBox);
		longAdvanceLabel->setStyleSheet(QStringLiteral("color: #9db3d8;"));
		longAdvanceLabel->setVisible(false);



		// Build compact horizontal layout: Size | Overlap | Marks | Tile Nav | Grid Info | Export

		tileLayout->addWidget(new QLabel(QStringLiteral("Size:"), tilingBox));

		tileLayout->addWidget(tileWidthSpin);

		tileLayout->addWidget(new QLabel(QStringLiteral("×"), tilingBox));

		tileLayout->addWidget(tileHeightSpin);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(new QLabel(QStringLiteral("Overlap:"), tilingBox));

		tileLayout->addWidget(tileOverlapSpin);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(tileMarksCheck);

		tileLayout->addWidget(longMaterialCheck);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(new QLabel(QStringLiteral("Tile:"), tilingBox));

		tileLayout->addWidget(tileColSpin);

		tileLayout->addWidget(new QLabel(QStringLiteral(","), tilingBox));

		tileLayout->addWidget(tileRowSpin);

		tileLayout->addWidget(tilePrevBtn);

		tileLayout->addWidget(tileNextBtn);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(tileGridLabel);

		tileLayout->addWidget(longAdvanceLabel);

		tileLayout->addStretch(1);

		tileLayout->addWidget(tileExportAllBtn);



		// Tiling box is now added to grid layout instead (see grid layout section below)



		auto computeTileRectScene = [&](int colIndex, int rowIndex, double tileWidthMm, double tileHeightMm, double overlapMm) {

			if (!tilingAvailable) return QRectF();

			const QRectF bounds = documentBoundsInScene(exportDoc);

			if (!bounds.isValid() || bounds.isEmpty()) return QRectF();

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			const double tileWScene = tileWidthMm / unit;

			const double tileHScene = tileHeightMm / unit;

			const double overlapScene = overlapMm / unit;

			const double stepX = std::max(1e-6, tileWScene - overlapScene);

			const double stepY = std::max(1e-6, tileHScene - overlapScene);

			const double x = bounds.left() + stepX * colIndex;

			const double y = bounds.top() + stepY * rowIndex;

			return QRectF(x, y, tileWScene, tileHScene);

		};



		auto buildTiledExportDoc = [&](const QRectF &tileRectScene, bool addMarks, double markSizeMm, double markOffsetMm) {

			laserapp::SvgDocument tiled = exportDoc;

			tiled.shapes.clear();

			QPainterPath tileClip;

			tileClip.addRect(tileRectScene);

			const QTransform toTile = QTransform::fromTranslate(-tileRectScene.left(), -tileRectScene.top());

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			for (const auto &shape : exportDoc.shapes) {

				if (!shape.outputEnabled) continue;

				if (shape.type == laserapp::SvgShapeType::Image) {

					QRectF rectScene = shape.rect.translated(shape.translate);

					if (!shape.transform.isIdentity()) {

						rectScene = shape.transform.mapRect(rectScene);

					}

					const QRectF clipRect = rectScene.intersected(tileRectScene);

					if (!clipRect.isValid() || clipRect.isEmpty()) continue;

					laserapp::SvgShape s = shape;

					s.translate = QPointF(0, 0);

					s.transform = QTransform();

					if (rectScene.width() > 1e-9 && rectScene.height() > 1e-9) {

						QRectF tileCrop01(

							(clipRect.left() - rectScene.left()) / rectScene.width(),

							(clipRect.top() - rectScene.top()) / rectScene.height(),

							clipRect.width() / rectScene.width(),

							clipRect.height() / rectScene.height());

						if (s.cropEnabled) {

							s.cropRect01 = s.cropRect01.intersected(tileCrop01);

						} else {

							s.cropRect01 = tileCrop01;

						}

						s.cropEnabled = true;

						s.cropPreset = 99;

					}

					s.rect = toTile.mapRect(clipRect);

					tiled.shapes.push_back(s);

					continue;

				}

				QPainterPath scenePath = shapeToScenePath(shape);

				if (scenePath.isEmpty()) continue;

				QPainterPath clipped = main_helpers::safeIntersect(scenePath, tileClip);

				if (clipped.isEmpty()) continue;

				clipped = toTile.map(clipped);

				laserapp::SvgShape s;

				s.type = laserapp::SvgShapeType::Path;

				s.id = shape.id;

				s.style = shape.style;

				s.layerIndex = shape.layerIndex;

				s.groupId = shape.groupId;

				s.outputEnabled = shape.outputEnabled;

				s.translate = QPointF(0, 0);

				s.transform = QTransform();

				s.path = clipped;

				s.path.setFillRule(shape.style.fillRule);

				tiled.shapes.push_back(std::move(s));

			}



			if (addMarks) {

				int regLayerIndex = -1;

				for (int i = 0; i < tiled.layers.size(); ++i) {

					if (tiled.layers[i].name == QStringLiteral("Registration Marks")) {

						regLayerIndex = i;

						break;

					}

				}

				if (regLayerIndex < 0) {

					laserapp::SvgLayer regLayer;

					regLayer.name = QStringLiteral("Registration Marks");

					regLayer.opType = laserapp::LayerOperationType::Engrave;

					regLayer.engraveMode = laserapp::EngraveMode::Line;

					regLayer.feedRateMmPerMin = 800.0;

					regLayer.powerS = 200;

					regLayer.color = QColor(0, 200, 220);

					regLayerIndex = tiled.layers.size();

					tiled.layers.push_back(regLayer);

				}

				const double sizeScene = markSizeMm / unit;

				const double offsetScene = markOffsetMm / unit;

				const double half = sizeScene * 0.5;

				const double maxX = std::max(0.0, tileRectScene.width());

				const double maxY = std::max(0.0, tileRectScene.height());

				auto clampPoint = [&](double x, double y) {

					const double cx = std::clamp(x, half, std::max(half, maxX - half));

					const double cy = std::clamp(y, half, std::max(half, maxY - half));

					return QPointF(cx, cy);

				};

				QVector<QPointF> centers;

				centers.push_back(clampPoint(offsetScene, offsetScene));

				centers.push_back(clampPoint(maxX - offsetScene, maxY - offsetScene));

				for (const auto &c : centers) {

					laserapp::SvgShape mark;

					mark.type = laserapp::SvgShapeType::Path;

					mark.layerIndex = regLayerIndex;

					mark.outputEnabled = true;

					mark.style.stroke = QColor(0, 200, 220);

					mark.style.strokeWidth = 0.3;

					mark.style.fillNone = true;

					mark.style.fill = Qt::transparent;

					QPainterPath cross;

					cross.moveTo(c.x() - half, c.y());

					cross.lineTo(c.x() + half, c.y());

					cross.moveTo(c.x(), c.y() - half);

					cross.lineTo(c.x(), c.y() + half);

					mark.path = cross;

					mark.path.setFillRule(Qt::WindingFill);

					tiled.shapes.push_back(mark);

				}

			}

			return tiled;

		};



		auto updateTilingUi = [&]() {

			if (!tilingAvailable) {

				tilingBox->setChecked(false);

				tilingBox->setEnabled(false);

				return;

			}

			const QRectF bounds = documentBoundsInScene(exportDoc);

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			// Long material mode: lock width to document width, no X tiling
			const bool longMode = longMaterialCheck->isChecked();
			if (longMode && bounds.isValid() && !bounds.isEmpty()) {
				tileWidthSpin->setValue(bounds.width() * unit);
			}
			tileWidthSpin->setEnabled(!longMode);

			const double tileWScene = tileWidthSpin->value() / unit;

			const double tileHScene = tileHeightSpin->value() / unit;

			const double overlapScene = tileOverlapSpin->value() / unit;

			const double stepX = std::max(1e-6, tileWScene - overlapScene);

			const double stepY = std::max(1e-6, tileHScene - overlapScene);

			int cols = 1;

			int rows = 1;

			if (bounds.isValid() && !bounds.isEmpty()) {

				cols = longMode ? 1 : std::max(1, int(std::ceil(bounds.width() / stepX)));

				rows = std::max(1, int(std::ceil(bounds.height() / stepY)));

			}

			tileColSpin->setMaximum(cols);

			tileRowSpin->setMaximum(rows);

			tileGridLabel->setText(QStringLiteral("Grid: %1 \xc3\x97 %2").arg(cols).arg(rows));

			const int col = tileColSpin->value() - 1;

			const int row = tileRowSpin->value() - 1;

			const double offsetXmm = col * stepX * unit;

			const double offsetYmm = row * stepY * unit;

			tileOffsetLabel->setText(QStringLiteral("Tile offset from first: X %1 mm, Y %2 mm").arg(offsetXmm, 0, 'f', 1).arg(offsetYmm, 0, 'f', 1));

			// Long material advance display
			if (longMode) {
				const double advanceYmm = stepY * unit;
				longAdvanceLabel->setText(QStringLiteral("Advance: %1 mm").arg(advanceYmm, 0, 'f', 1));
				longAdvanceLabel->setVisible(true);
			} else {
				longAdvanceLabel->setVisible(false);
			}

			// Lock col spinner in long mode
			tileColSpin->setEnabled(!longMode);

			const bool enabled = tilingBox->isChecked();

			QWidget *tileWidgets[] = {tileHeightSpin, tileOverlapSpin, tileMarksCheck, tileMarkSizeSpin, tileMarkOffsetSpin, tileRowSpin, tilePrevBtn, tileNextBtn, tileExportAllBtn};

			for (QWidget *w : tileWidgets) {

				if (w) w->setEnabled(enabled);

			}

		};

		updateTilingUi();

		std::function<void()> refreshTiledGcode;

		std::function<void()> regenerateBaseGcode;

		bool preserveViewOnRefresh = true;  // reset to false for major mode changes



		QLabel *summaryTimeLabel = nullptr;

		QLabel *summaryLaserLabel = nullptr;

		QLabel *summaryTravelLabel = nullptr;



		// Estimates panel - hidden since Run Job panel shows this info

		{

			auto *box = new QGroupBox("Estimates", &dlg);

			auto *bl = new QVBoxLayout(box);

			bl->setContentsMargins(8, 8, 8, 8);

			bl->setSpacing(6);



			auto *summaryLabel = new QLabel(QStringLiteral("Estimated runtime: computing…"), box);

			summaryLabel->setWordWrap(true);

			bl->addWidget(summaryLabel);



			auto *table = new QTableWidget(box);

		table->setColumnCount(6);

			table->setHorizontalHeaderLabels({"Layer", "Time", "Laser-on", "Travel (mm)", "Laser (mm)", "Energy (kJ)"});

			table->verticalHeader()->setVisible(false);

			table->setEditTriggers(QAbstractItemView::NoEditTriggers);

			table->setSelectionMode(QAbstractItemView::NoSelection);

			table->setFocusPolicy(Qt::NoFocus);

			table->setShowGrid(false);

			table->setAlternatingRowColors(true);

			table->horizontalHeader()->setStretchLastSection(true);

			table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);

			for (int c = 1; c < table->columnCount(); ++c) {

				table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

			}

			table->setRowCount(0);

			bl->addWidget(table);

			box->setVisible(false);

			// Don't add to layout - hidden

			// layout->addWidget(box);



			// Compute estimates in a worker to keep the dialog snappy.

			QPointer<QDialog> dlgGuard(&dlg);

			QFuture<GcodeEstimate> fut = QtConcurrent::run([gcodeActive, settings = lastGcodeSettings_, wattsForEstimate]() {

				return estimateGcode(gcodeActive, settings, wattsForEstimate);

			});

			auto *fw = new QFutureWatcher<GcodeEstimate>(&dlg);

			const auto machineType = machineType_;

			connect(fw, &QFutureWatcher<GcodeEstimate>::finished, &dlg, [this, dlgGuard, fw, summaryLabel, table, wattsForEstimate, machineType, summaryTimeLabel, summaryLaserLabel, summaryTravelLabel]() {

				if (!dlgGuard) {

					fw->deleteLater();

					return;

				}

				const GcodeEstimate estimate = fw->future().result();

				QString summary = QStringLiteral("Estimated runtime: %1").arg(formatDurationHms(estimate.totalTimeSec));

				if (machineType == laserapp::MachineType::GrblLaser) {

					summary += QStringLiteral("    Laser-on: %1").arg(formatDurationHms(estimate.totalLaserOnTimeSec));

				}

				summary += QStringLiteral("    Travel: %1 mm").arg(estimate.totalTravelMm, 0, 'f', 0);

				if (machineType == laserapp::MachineType::GrblLaser) {

					summary += QStringLiteral("    Laser distance: %1 mm").arg(estimate.totalLaserOnMm, 0, 'f', 0);

					if (wattsForEstimate > 0) {

						summary += QStringLiteral("    Energy: %1 kJ").arg(estimate.totalEnergyJ / 1000.0, 0, 'f', 1);

					}

				}

				summaryLabel->setText(summary);

				if (summaryTimeLabel) {

					summaryTimeLabel->setText(QStringLiteral("Est. time: %1").arg(formatDurationHms(estimate.totalTimeSec)));

				}

				if (summaryLaserLabel && machineType == laserapp::MachineType::GrblLaser) {

					summaryLaserLabel->setText(QStringLiteral("Laser-on: %1").arg(formatDurationHms(estimate.totalLaserOnTimeSec)));

				}

				if (summaryTravelLabel) {

					summaryTravelLabel->setText(QStringLiteral("Travel: %1 mm").arg(estimate.totalTravelMm, 0, 'f', 0));

				}

				table->setRowCount(estimate.layers.size());

				for (int r = 0; r < estimate.layers.size(); ++r) {

					const auto &ls = estimate.layers[r];

					table->setItem(r, 0, new QTableWidgetItem(ls.name));

					table->setItem(r, 1, new QTableWidgetItem(formatDurationHms(ls.timeSec)));

					table->setItem(r, 2, new QTableWidgetItem(formatDurationHms(ls.laserOnTimeSec)));

					table->setItem(r, 3, new QTableWidgetItem(QString::number(ls.travelMm, 'f', 0)));

					table->setItem(r, 4, new QTableWidgetItem(QString::number(ls.laserOnMm, 'f', 0)));

					table->setItem(r, 5, new QTableWidgetItem(QString::number(ls.energyJ / 1000.0, 'f', 1)));

				}

				fw->deleteLater();

			});

			fw->setFuture(fut);

		}



		std::function<void()> updateGcodeUi;
		std::function<void()> updateAutomaticAlignmentUi;
		std::function<void(bool)> rebuildAutomaticAlignmentForJob;

		QPushButton *fitChip = nullptr;  // Forward declaration for overlay Fit button

		// Preview panel (top, large)

		auto *previewContainer = new QWidget(processBody);

		previewContainer->setObjectName(QStringLiteral("processJobPreview"));
		// No shadow here to avoid overlapping footer frame
#ifdef Q_OS_ANDROID
		previewContainer->setMinimumWidth(0);
		previewContainer->setMinimumHeight(0);
#else
		previewContainer->setMinimumWidth(600);
		previewContainer->setMinimumHeight(250);
#endif
		previewContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

		auto *previewLayout = new QVBoxLayout(previewContainer);

		previewLayout->setContentsMargins(0, 0, 0, 0);

		previewLayout->setSpacing(0);

		// Mode toggle state: 0=Laser only, 1=Toolpath

		int previewModeIndex = 0;
		int alignmentPreviewModeIndex = 0;
		QString alignmentDialogNote;

		QPushButton *modePillBtn = nullptr;

		auto *previewInfo = new QLabel(previewContainer);

		previewInfo->setWordWrap(true);

		previewInfo->setVisible(false);

		previewLayout->addWidget(previewInfo);

		auto *alignmentPanel = new QWidget(previewContainer);
		auto *alignmentPanelLayout = new QVBoxLayout(alignmentPanel);
		alignmentPanelLayout->setContentsMargins(0, 6, 0, 4);
		alignmentPanelLayout->setSpacing(6);

		auto *alignmentTopRow = new QWidget(alignmentPanel);
		auto *alignmentTopLayout = new QHBoxLayout(alignmentTopRow);
		alignmentTopLayout->setContentsMargins(0, 0, 0, 0);
		alignmentTopLayout->setSpacing(8);

		auto *autoAlignCheck = new QCheckBox(QStringLiteral("Auto-align"), alignmentTopRow);
		autoAlignCheck->setChecked(automaticPartAlignmentEnabled());
		autoAlignCheck->setToolTip(QStringLiteral("Detect the part in the registered camera view and align the job before sending it."));
		alignmentTopLayout->addWidget(autoAlignCheck);

		auto *alignCameraLabel = new QLabel(QStringLiteral("Camera"), alignmentTopRow);
		alignmentTopLayout->addWidget(alignCameraLabel);

		auto *alignCameraCombo = new QComboBox(alignmentTopRow);
		alignCameraCombo->setMinimumContentsLength(18);
		alignCameraCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
		alignCameraCombo->setToolTip(QStringLiteral("Preferred camera for automatic alignment."));
		alignCameraCombo->addItem(QStringLiteral("Auto camera"), QString());
		if (cameraManager_) {
			for (auto *source : cameraManager_->allSources()) {
				if (!source) {
					continue;
				}
				const auto info = source->info();
				QString roleLabel;
				switch (info.role) {
				case laserapp::CameraRole::Alignment:
					roleLabel = QStringLiteral("Alignment");
					break;
				case laserapp::CameraRole::Overview:
					roleLabel = QStringLiteral("Overview");
					break;
				case laserapp::CameraRole::CloseUp:
					roleLabel = QStringLiteral("Close-up");
					break;
				case laserapp::CameraRole::Auxiliary:
					roleLabel = QStringLiteral("Auxiliary");
					break;
				}
				alignCameraCombo->addItem(QStringLiteral("%1 (%2)").arg(info.displayName, roleLabel), info.id);
			}
		}
		const QString preferredAlignCameraId = preferredAutomaticPartAlignmentCamera();
		if (!preferredAlignCameraId.isEmpty() && alignCameraCombo->findData(preferredAlignCameraId) < 0) {
			alignCameraCombo->addItem(QStringLiteral("%1 (saved)").arg(preferredAlignCameraId), preferredAlignCameraId);
		}
		alignCameraCombo->setCurrentIndex(std::max(0, alignCameraCombo->findData(preferredAlignCameraId)));
		alignmentTopLayout->addWidget(alignCameraCombo);

		auto *alignConfidenceLabel = new QLabel(QStringLiteral("Align: --"), alignmentTopRow);
		alignConfidenceLabel->setMinimumWidth(110);
		alignmentTopLayout->addWidget(alignConfidenceLabel);

		auto *alignRetryBtn = new QToolButton(alignmentTopRow);
		alignRetryBtn->setText(QStringLiteral("Retry"));
		alignRetryBtn->setToolTip(QStringLiteral("Capture the latest frame and retry part detection."));
		alignmentTopLayout->addWidget(alignRetryBtn);

		auto *alignAcceptBtn = new QToolButton(alignmentTopRow);
		alignAcceptBtn->setText(QStringLiteral("Accept"));
		alignAcceptBtn->setToolTip(QStringLiteral("Approve this alignment for sending."));
		alignmentTopLayout->addWidget(alignAcceptBtn);

		auto *alignRejectBtn = new QToolButton(alignmentTopRow);
		alignRejectBtn->setText(QStringLiteral("Use Original"));
		alignRejectBtn->setToolTip(QStringLiteral("Ignore this reviewed alignment and keep the original job for this run."));
		alignmentTopLayout->addWidget(alignRejectBtn);

		auto *alignPreviewModeLabel = new QLabel(QStringLiteral("Preview"), alignmentTopRow);
		alignmentTopLayout->addWidget(alignPreviewModeLabel);

		auto *alignPreviewModeCombo = new QComboBox(alignmentTopRow);
		alignPreviewModeCombo->addItem(QStringLiteral("Overlay"), 0);
		alignPreviewModeCombo->addItem(QStringLiteral("Before/After"), 1);
		alignPreviewModeCombo->addItem(QStringLiteral("Detected"), 2);
		alignPreviewModeCombo->addItem(QStringLiteral("Camera"), 3);
		alignPreviewModeCombo->setToolTip(QStringLiteral("Choose how the auto-alignment evidence is shown in the preview."));
		alignmentTopLayout->addWidget(alignPreviewModeCombo);
		alignmentTopLayout->addStretch(1);
		alignmentPanelLayout->addWidget(alignmentTopRow);

		auto *alignmentBottomRow = new QWidget(alignmentPanel);
		auto *alignmentBottomLayout = new QHBoxLayout(alignmentBottomRow);
		alignmentBottomLayout->setContentsMargins(0, 0, 0, 0);
		alignmentBottomLayout->setSpacing(8);

		auto *alignmentInfoCard = new QFrame(alignmentBottomRow);
		alignmentInfoCard->setObjectName(QStringLiteral("processJobAlignmentInfoCard"));
		auto *alignmentInfoLayout = new QHBoxLayout(alignmentInfoCard);
		alignmentInfoLayout->setContentsMargins(10, 8, 10, 8);
		alignmentInfoLayout->setSpacing(10);

		auto *alignmentCameraThumb = new QLabel(alignmentInfoCard);
		alignmentCameraThumb->setFixedSize(92, 64);
		alignmentCameraThumb->setAlignment(Qt::AlignCenter);
		alignmentCameraThumb->setStyleSheet(QStringLiteral("border: 1px solid rgba(148, 163, 184, 0.30); border-radius: 8px; background: rgba(15, 23, 42, 0.55); color: rgba(191, 205, 219, 0.72);"));
		alignmentCameraThumb->setText(QStringLiteral("No frame"));
		alignmentInfoLayout->addWidget(alignmentCameraThumb, 0, Qt::AlignTop);

		auto *alignmentTextColumn = new QWidget(alignmentInfoCard);
		auto *alignmentTextLayout = new QVBoxLayout(alignmentTextColumn);
		alignmentTextLayout->setContentsMargins(0, 0, 0, 0);
		alignmentTextLayout->setSpacing(4);

		auto *alignmentCameraBadge = new QLabel(QStringLiteral("Camera: Auto"), alignmentTextColumn);
		alignmentCameraBadge->setStyleSheet(QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(148, 163, 184, 0.18); color: rgba(226, 232, 240, 0.95); font-size: 11px; font-weight: 600;"));
		alignmentTextLayout->addWidget(alignmentCameraBadge, 0, Qt::AlignLeft);

		auto *alignmentHealthLabel = new QLabel(alignmentTextColumn);
		alignmentHealthLabel->setStyleSheet(QStringLiteral("color: rgba(191, 205, 219, 0.82); font-size: 10px;"));
		alignmentTextLayout->addWidget(alignmentHealthLabel, 0, Qt::AlignLeft);

		auto *alignmentHintLabel = new QLabel(alignmentTextColumn);
		alignmentHintLabel->setWordWrap(true);
		alignmentHintLabel->setMinimumWidth(240);
		alignmentHintLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
		alignmentTextLayout->addWidget(alignmentHintLabel, 1);
		alignmentInfoLayout->addWidget(alignmentTextColumn, 1);
		alignmentBottomLayout->addWidget(alignmentInfoCard, 1);

		alignmentBottomLayout->addWidget(new QLabel(QStringLiteral("Nudge X"), alignmentBottomRow));
		auto *alignOffsetXSpin = new QDoubleSpinBox(alignmentBottomRow);
		alignOffsetXSpin->setRange(-1000.0, 1000.0);
		alignOffsetXSpin->setDecimals(1);
		alignOffsetXSpin->setSingleStep(0.5);
		alignOffsetXSpin->setSuffix(QStringLiteral(" mm"));
		alignOffsetXSpin->setFixedWidth(84);
		alignmentBottomLayout->addWidget(alignOffsetXSpin);

		alignmentBottomLayout->addWidget(new QLabel(QStringLiteral("Y"), alignmentBottomRow));
		auto *alignOffsetYSpin = new QDoubleSpinBox(alignmentBottomRow);
		alignOffsetYSpin->setRange(-1000.0, 1000.0);
		alignOffsetYSpin->setDecimals(1);
		alignOffsetYSpin->setSingleStep(0.5);
		alignOffsetYSpin->setSuffix(QStringLiteral(" mm"));
		alignOffsetYSpin->setFixedWidth(84);
		alignmentBottomLayout->addWidget(alignOffsetYSpin);

		alignmentBottomLayout->addWidget(new QLabel(QStringLiteral("Rot"), alignmentBottomRow));
		auto *alignRotationSpin = new QDoubleSpinBox(alignmentBottomRow);
		alignRotationSpin->setRange(-180.0, 180.0);
		alignRotationSpin->setDecimals(1);
		alignRotationSpin->setSingleStep(0.5);
		alignRotationSpin->setSuffix(QStringLiteral(" deg"));
		alignRotationSpin->setFixedWidth(88);
		alignmentBottomLayout->addWidget(alignRotationSpin);

		alignmentPanelLayout->addWidget(alignmentBottomRow);
		previewLayout->addWidget(alignmentPanel);

		auto *jobSummaryRow = new QWidget(previewContainer);

		auto *jobSummaryLayout = new QHBoxLayout(jobSummaryRow);

		jobSummaryLayout->setContentsMargins(0, 0, 0, 0);

		jobSummaryLayout->setSpacing(14);

		summaryTimeLabel = new QLabel(QStringLiteral("Est. time: -"), jobSummaryRow);

		summaryLaserLabel = new QLabel(QStringLiteral("Laser-on: -"), jobSummaryRow);

		summaryTravelLabel = new QLabel(QStringLiteral("Travel: -"), jobSummaryRow);

		summaryTimeLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		summaryLaserLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		summaryTravelLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		jobSummaryLayout->addWidget(summaryTimeLabel);

		jobSummaryLayout->addWidget(summaryLaserLabel);

		jobSummaryLayout->addWidget(summaryTravelLabel);

		jobSummaryLayout->addStretch(1);

		jobSummaryRow->setVisible(false);

		previewLayout->addWidget(jobSummaryRow);

		// Legend row removed - legend info available via tooltips on preview

		// Start From / Job Origin row (above the preview canvas)
		auto *originRow = new QWidget(previewContainer);
		auto *originRowLayout = new QHBoxLayout(originRow);
		originRowLayout->setContentsMargins(4, 2, 4, 2);
		originRowLayout->setSpacing(8);

		auto *startFromLabel = new QLabel(QStringLiteral("Start from:"), originRow);
		startFromLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(startFromLabel);

		auto *startFromCombo = new QComboBox(originRow);
		startFromCombo->addItem(QStringLiteral("Absolute Coords"), int(laserapp::StartFrom::AbsoluteCoords));
		startFromCombo->addItem(QStringLiteral("Current Position"), int(laserapp::StartFrom::CurrentPosition));
		startFromCombo->addItem(QStringLiteral("User Origin"), int(laserapp::StartFrom::UserOrigin));
		startFromCombo->setCurrentIndex(startFromCombo->findData(int(exportSettings.startFrom)));
		startFromCombo->setToolTip(QStringLiteral("Absolute: use machine coordinates.\nCurrent Position: laser head position is job origin (uses G92).\nUser Origin: custom origin point."));
		originRowLayout->addWidget(startFromCombo);

		auto *jobOriginLabel = new QLabel(QStringLiteral("Job origin:"), originRow);
		jobOriginLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(jobOriginLabel);

		auto *jobOriginCombo = new QComboBox(originRow);
		jobOriginCombo->addItem(QStringLiteral("Top-Left"), int(laserapp::JobOrigin::TopLeft));
		jobOriginCombo->addItem(QStringLiteral("Top"), int(laserapp::JobOrigin::Top));
		jobOriginCombo->addItem(QStringLiteral("Top-Right"), int(laserapp::JobOrigin::TopRight));
		jobOriginCombo->addItem(QStringLiteral("Left"), int(laserapp::JobOrigin::Left));
		jobOriginCombo->addItem(QStringLiteral("Center"), int(laserapp::JobOrigin::Center));
		jobOriginCombo->addItem(QStringLiteral("Right"), int(laserapp::JobOrigin::Right));
		jobOriginCombo->addItem(QStringLiteral("Bottom-Left"), int(laserapp::JobOrigin::BottomLeft));
		jobOriginCombo->addItem(QStringLiteral("Bottom"), int(laserapp::JobOrigin::Bottom));
		jobOriginCombo->addItem(QStringLiteral("Bottom-Right"), int(laserapp::JobOrigin::BottomRight));
		jobOriginCombo->setCurrentIndex(jobOriginCombo->findData(int(exportSettings.jobOrigin)));
		jobOriginCombo->setToolTip(QStringLiteral("Job origin: which point of the job bounds is the reference"));
		originRowLayout->addWidget(jobOriginCombo);

		const bool showOriginInit = (exportSettings.startFrom != laserapp::StartFrom::AbsoluteCoords);
		jobOriginLabel->setVisible(showOriginInit);
		jobOriginCombo->setVisible(showOriginInit);

		originRowLayout->addSpacing(16);

		auto *pathOptLabel = new QLabel(QStringLiteral("Path opt:"), originRow);
		pathOptLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(pathOptLabel);

		auto *pathOptCombo = new QComboBox(originRow);
		pathOptCombo->addItem(QStringLiteral("Off"), int(laserapp::PathOptimizeMode::Off));
		pathOptCombo->addItem(QStringLiteral("Greedy"), int(laserapp::PathOptimizeMode::Greedy));
		pathOptCombo->addItem(QStringLiteral("Greedy + 2-opt"), int(laserapp::PathOptimizeMode::GreedyTwoOpt));
		pathOptCombo->addItem(QStringLiteral("Multi-start + 2-opt"), int(laserapp::PathOptimizeMode::MultiStartTwoOpt));
		pathOptCombo->addItem(QStringLiteral("Exact TSP"), int(laserapp::PathOptimizeMode::ExactTsp));
		pathOptCombo->addItem(QStringLiteral("Greedy look-ahead"), int(laserapp::PathOptimizeMode::GreedyLookahead));
		pathOptCombo->setCurrentIndex(pathOptCombo->findData(int(exportSettings.pathOptimizeMode)));
		pathOptCombo->setToolTip(QStringLiteral("Path optimization for vector cut ordering.\n"
			"Off: shapes in original order.\n"
			"Greedy: nearest-neighbor (fast).\n"
			"Greedy + 2-opt: better optimization with Or-opt.\n"
			"Multi-start + 2-opt: best optimization with Or-opt.\n"
			"Exact TSP: optimal for small jobs.\n"
			"Greedy look-ahead: evaluates next k moves (slower)."));
		originRowLayout->addWidget(pathOptCombo);

		auto *scanStratLabel = new QLabel(QStringLiteral("Scan strategy:"), originRow);
		scanStratLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(scanStratLabel);

		auto *scanStratCombo = new QComboBox(originRow);
		scanStratCombo->addItem(QStringLiteral("Standard"), int(laserapp::RasterScanStrategy::Standard));
		scanStratCombo->addItem(QStringLiteral("Skip Blanks"), int(laserapp::RasterScanStrategy::SkipBlanks));
		scanStratCombo->addItem(QStringLiteral("Islands"), int(laserapp::RasterScanStrategy::Islands));
		scanStratCombo->setCurrentIndex(scanStratCombo->findData(int(exportSettings.rasterScanStrategy)));
		scanStratCombo->setToolTip(QStringLiteral("Controls how the laser traverses blank regions during raster engraving.\n"
			"Standard: G1 S0 across blank gaps.\n"
			"Skip Blanks: G0 rapid over blank gaps.\n"
			"Islands: per-island scanning with gap skipping."));
		originRowLayout->addWidget(scanStratCombo);

		auto *fastBlankCheck = new QCheckBox(QStringLiteral("Fast blank travel"), originRow);
		fastBlankCheck->setChecked(exportSettings.rasterFastBlankTravel);
		fastBlankCheck->setToolTip(QStringLiteral("Use G0 rapid for blank pixel runs within scanlines.\n"
			"Faster engraving but may cause vibration on some machines.\n"
			"Disable if you see banding artifacts at blank-to-engrave transitions."));
		fastBlankCheck->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(fastBlankCheck);

		originRowLayout->addStretch(1);
		previewLayout->addWidget(originRow);

		auto *previewView = new GcodePreviewView(previewContainer);

#ifdef Q_OS_ANDROID
		previewView->setToolTip("Pinch to zoom. Drag to pan.");
#else
		previewView->setToolTip("Mouse wheel to zoom. Drag to pan.");
#endif

		previewView->setShowMaterialBounds(false);

		previewView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

		previewView->setStyleSheet(QStringLiteral(

			"QGraphicsView { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(8,13,20,0.98), stop:1 rgba(4,8,12,0.98)); "

			"border: 1px solid rgba(120,200,255,0.25); border-radius: 14px; }"));

		auto *previewScene = new QGraphicsScene(previewView);

		previewView->setScene(previewScene);



		// Overlay controls as view children so they stay fixed while panning

		auto *overlayParent = previewView;



		auto applyChipProps = [](QPushButton *btn, bool active) {

			if (!btn) return;

			btn->setProperty("chip", true);

			btn->setProperty("chipActive", active);

			btn->style()->unpolish(btn);

			btn->style()->polish(btn);

			btn->update();

		};



		modePillBtn = new QPushButton("Laser Only", overlayParent);

		modePillBtn->setFixedHeight(24);

		modePillBtn->setMinimumWidth(90);

		modePillBtn->setCursor(Qt::PointingHandCursor);

		modePillBtn->setFocusPolicy(Qt::NoFocus);

		modePillBtn->setCheckable(true);

		modePillBtn->setChecked(false);

		modePillBtn->setToolTip("Click to toggle Toolpath vs Laser Only");

		modePillBtn->setAttribute(Qt::WA_NoMousePropagation, true);

		applyChipProps(modePillBtn, false);



		auto *machineChip = new QPushButton(machineTypeDisplayName(machineType_), overlayParent);

		machineChip->setToolTip("Machine type");

		machineChip->setFixedHeight(24);

		machineChip->setCursor(Qt::ArrowCursor);

		machineChip->setFocusPolicy(Qt::NoFocus);

		machineChip->setAttribute(Qt::WA_TransparentForMouseEvents, true);

		applyChipProps(machineChip, false);



		auto *areaChip = new QPushButton(

			QStringLiteral("%1 × %2 mm").arg(lastGcodeSettings_.canvasWidthMm, 0, 'f', 0).arg(lastGcodeSettings_.canvasHeightMm, 0, 'f', 0),

			overlayParent);

		areaChip->setToolTip("Work area");

		areaChip->setFixedHeight(24);

		areaChip->setCursor(Qt::ArrowCursor);

		areaChip->setFocusPolicy(Qt::NoFocus);

		areaChip->setAttribute(Qt::WA_TransparentForMouseEvents, true);

		applyChipProps(areaChip, false);



		fitChip = new QPushButton("Fit", overlayParent);

		fitChip->setFixedHeight(24);

		fitChip->setCursor(Qt::PointingHandCursor);

		fitChip->setFocusPolicy(Qt::NoFocus);

		fitChip->setToolTip("Fit preview to view");

		applyChipProps(fitChip, false);



		auto repositionOverlay = [previewView, modePillBtn, machineChip, areaChip, fitChip]() {

			if (!previewView) return;

			const QRect viewRect = previewView->viewport()->rect();

			const QPoint viewPos = previewView->viewport()->pos();

			const int margin = 8;

			const int spacing = 6;

			const int baseX = viewPos.x();

			const int baseY = viewPos.y();

			modePillBtn->move(baseX + margin, baseY + margin);

			int x = baseX + viewRect.width() - margin;

			fitChip->adjustSize();

			x -= fitChip->width();

			fitChip->move(x, baseY + margin);



			x -= spacing;

			areaChip->adjustSize();

			x -= areaChip->width();

			areaChip->move(x, baseY + margin);



			x -= spacing;

			machineChip->adjustSize();

			x -= machineChip->width();

			machineChip->move(x, baseY + margin);

		};



		QTimer::singleShot(0, &dlg, [repositionOverlay]() { repositionOverlay(); });

		auto *overlayTimer = new QTimer(&dlg);

		overlayTimer->setInterval(200);

		connect(overlayTimer, &QTimer::timeout, &dlg, repositionOverlay);

		overlayTimer->start();



		previewLayout->addWidget(previewView, 1);



		// Store reference for position tracking

		currentGcodePreviewView_ = previewView;



		// Don't set an initial position - wait for GRBL updates or the user will see a stray dot

		// previewView->setCurrentPosition(previewCanvasWidthMm * 0.5, -previewCanvasHeightMm * 0.5);

		grbl_.onPositionUpdate = [this, &previewInvertY, &previewCanvasHeightMm](double x, double y, double z) {

			if (!currentGcodePreviewView_) return;

			// Transform GRBL position to preview coordinates

			QPointF grblPos(x, y);

			QPointF previewPos = grblPos;

			if (previewInvertY) {

				previewPos.setY(-grblPos.y());

			} else {

				previewPos.setY(grblPos.y() - previewCanvasHeightMm);

			}

			currentGcodePreviewView_->setCurrentPosition(previewPos.x(), previewPos.y());

		};



		// Detect whether the G-code file explicitly sets absolute mode (G90).

		static const QRegularExpression reG90(QStringLiteral("(?:^|\\s)G90(?:\\s|$)"), QRegularExpression::CaseInsensitiveOption);
		const bool fileIsAbsolute = reG90.match(gcodeActive).hasMatch();

		QVector<GcodePreviewSegment> segs;

		bool previewTruncated = false;

		bool previewBuilt = false;

		int maxS = 1;

		const int kPreviewMaxSegments = 2000000;

		const int kPreviewMaxLines = 2000000;

		auto buildPreviewData = [&]() {

			if (previewBuilt) return;

			previewBuilt = true;

			segs = parseGcodeForPreview(gcodeActive, kPreviewMaxSegments, kPreviewMaxLines, &previewTruncated);

			// Clean up preview segments: drop extremely short segments and

			// stitch contiguous collinear segments with identical flags.

			{

				const double minLen = 0.05; // mm

				const double eps = 1e-6;

				QVector<GcodePreviewSegment> tmp;

				tmp.reserve(segs.size());

				auto vec = [](const QPointF &p0, const QPointF &p1) { return QPointF(p1.x() - p0.x(), p1.y() - p0.y()); };

				auto len = [&](const QPointF &v) { return std::hypot(v.x(), v.y()); };

				auto cross = [&](const QPointF &a, const QPointF &b) { return a.x() * b.y() - a.y() * b.x(); };

				for (const auto &s : segs) {

					const QPointF a = s.a;

					const QPointF b = s.b;

					const double L = QLineF(a, b).length();

					if (!(L > minLen)) continue; // drop tiny noise segments

					if (!tmp.isEmpty()) {

						GcodePreviewSegment &last = tmp.back();

						if (last.rapid == s.rapid && last.laserOn == s.laserOn && last.powerS == s.powerS) {

							// check contiguous

							if (QLineF(last.b, a).length() < 1e-6) {

								// check collinearity: (last.b-last.a) x (b-a) ~= 0

								const QPointF v1 = vec(last.a, last.b);

								const QPointF v2 = vec(a, b);

								const double L1 = len(v1);

								const double L2 = len(v2);

								if (L1 > eps && L2 > eps) {

									const double cr = std::abs(cross(v1, v2)) / (L1 * L2);

									if (cr < 1e-3) {

										// stitch by extending last.b

										last.b = b;

										continue;

									}

								}

							}

						}

					}

					tmp.push_back(s);

				}

				segs.swap(tmp);

			}

			// Temp diagnostic: dump parsed preview segments to AppData
			{
				const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
				QDir().mkpath(logDir);
				QFile dump(logDir + "/preview_segs_dump.txt");
				if (dump.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
					QTextStream ts(&dump);
					ts << "=== Preview segments: " << segs.size() << " ===\n";
					ts << "gcodeActive length: " << gcodeActive.size() << " chars\n\n";
					for (int i = 0; i < segs.size(); ++i) {
						const auto &s = segs[i];
						ts << QString("[%1] a(%2,%3)->b(%4,%5) rapid=%6 laserOn=%7 S=%8 layer=%9 op=%10\n")
							.arg(i)
							.arg(s.a.x(), 0, 'f', 3).arg(s.a.y(), 0, 'f', 3)
							.arg(s.b.x(), 0, 'f', 3).arg(s.b.y(), 0, 'f', 3)
							.arg(s.rapid).arg(s.laserOn).arg(s.powerS)
							.arg(s.layer)
							.arg(int(s.layerOp));
					}
					dump.close();
				}
			}

			// Anchor handling: if the first segment is a rapid move starting at

			// machine origin (0,0), collapse it so the preview does not draw

			// a travel line from home into the job - independent of absolute

			// vs relative flag (covers cases where settings may not reflect

			// the G-code file content exactly).

			if (!segs.isEmpty()) {

				const double eps = 1e-6;

				auto &first = segs[0];

				// Consider several plausible machine-home locations:

				// - (0,0)

				// - (0, canvasHeightMm) (top-left in some coordinate conventions)

				// - (0, -canvasHeightMm) (other mapping variants)

				const double ch = std::abs(previewCanvasHeightMm);

				const bool atOrigin = (std::abs(first.a.x()) < eps && std::abs(first.a.y()) < eps);

				const bool atTopLeft = (std::abs(first.a.x()) < eps && std::abs(first.a.y() - ch) < 1e-3);

				const bool atNegTopLeft = (std::abs(first.a.x()) < eps && std::abs(first.a.y() + ch) < 1e-3);

				// Only collapse the initial rapid->job travel when the G-code is

				// not in absolute mode. In absolute mode users expect to see the

				// toolpath from machine origin (0,0) to the first coordinate.

				if (first.rapid && (atOrigin || atTopLeft || atNegTopLeft) && !fileIsAbsolute) {

					first.a = first.b; // collapse initial rapid so it won't render

				}

			}

			maxS = 0;

			for (const auto &s : segs) {

				if (!s.rapid && s.laserOn && s.powerS > 0) {

					maxS = std::max(maxS, s.powerS);

				}

			}

			maxS = std::max(1, maxS);

		};



		auto mapPt = [&](const QPointF &p) -> QPointF {

			// Display in a machine-like view where +Y is up and the canvas spans y=[-H..0].

			// If the generated G-code is already in +Y-up coordinates (invertY=true), map (x,y)->(x,-y).

			// If invertY=false, the G-code is in +Y-down coordinates with y=0 at the top edge; map it

			// into the same view by shifting: yDisp = y - H.

			if (previewInvertY) {

				return QPointF(p.x(), -p.y());

			}

			return QPointF(p.x(), p.y() - previewCanvasHeightMm);

		};

		const QTransform previewSceneTransform = previewInvertY
			? QTransform::fromScale(1.0, -1.0)
			: QTransform::fromTranslate(0.0, -previewCanvasHeightMm);



		const QRectF canvasRect(0, -previewCanvasHeightMm, previewCanvasWidthMm, previewCanvasHeightMm);

		updateAutomaticAlignmentUi = [&]() {
			const bool autoAlignEnabledForDialog = autoAlignCheck && autoAlignCheck->isChecked();
			const bool canEditNudge = autoAlignEnabledForDialog && detectedAutomaticAlignment.active;
			AlignmentCameraSnapshot activeCameraSnapshot;
			const bool cameraReady = cameraDockWidget_ && cameraDockWidget_->preferredRegisteredCameraSnapshot(
				alignCameraCombo->currentData().toString(),
				&activeCameraSnapshot);
			const QString detail = automaticAlignmentStatus.trimmed();
			QString cameraBadgeText = QStringLiteral("Camera: Auto");
			if (automaticAlignmentApplied && automaticPartAlignment_.active) {
				activeCameraSnapshot.sourceId = automaticPartAlignment_.cameraSourceId;
				activeCameraSnapshot.displayName = automaticPartAlignment_.cameraDisplayName;
				activeCameraSnapshot.frame = automaticPartAlignment_.frame;
				activeCameraSnapshot.frameAgeMs = automaticPartAlignment_.frameAgeMs;
				activeCameraSnapshot.registrationAgeMs = automaticPartAlignment_.registrationAgeMs;
			}
			if (!activeCameraSnapshot.sourceId.trimmed().isEmpty()) {
				QString displayName = activeCameraSnapshot.displayName.trimmed();
				if (displayName.isEmpty()) {
					displayName = activeCameraSnapshot.sourceId;
				}
				cameraBadgeText = QStringLiteral("Camera: %1").arg(displayName);
			} else if (!alignCameraCombo->currentData().toString().trimmed().isEmpty()) {
				cameraBadgeText = QStringLiteral("Camera: %1").arg(alignCameraCombo->currentText());
			}
			alignmentCameraBadge->setText(cameraBadgeText);
			if (!activeCameraSnapshot.frame.isNull()) {
				const QPixmap thumb = QPixmap::fromImage(activeCameraSnapshot.frame.scaled(
					alignmentCameraThumb->size(),
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation));
				alignmentCameraThumb->setPixmap(thumb);
				alignmentCameraThumb->setText(QString());
			} else {
				alignmentCameraThumb->setPixmap(QPixmap());
				alignmentCameraThumb->setText(QStringLiteral("No frame"));
			}

			auto describeAge = [](qint64 ageMs, double divisor, const QString &unit) {
				if (ageMs < 0) {
					return QString();
				}
				const double value = ageMs / divisor;
				const int decimals = value < 10.0 ? 1 : 0;
				return QStringLiteral("%1 %2 old").arg(value, 0, 'f', decimals).arg(unit);
			};
			QStringList healthParts;
			const qint64 frameAgeMs = automaticAlignmentApplied && automaticPartAlignment_.active
				? automaticPartAlignment_.frameAgeMs
				: activeCameraSnapshot.frameAgeMs;
			const qint64 registrationAgeMs = automaticAlignmentApplied && automaticPartAlignment_.active
				? automaticPartAlignment_.registrationAgeMs
				: activeCameraSnapshot.registrationAgeMs;
			const QString frameAgeText = describeAge(frameAgeMs, 1000.0, QStringLiteral("s"));
			const QString registrationAgeText = describeAge(registrationAgeMs, 60000.0, QStringLiteral("m"));
			const bool cameraHealthy = cameraReady && activeCameraSnapshot.hasFreshFrame && activeCameraSnapshot.hasRecentRegistration;
			if (!frameAgeText.isEmpty()) {
				healthParts << QStringLiteral("Frame %1").arg(frameAgeText);
			}
			if (!registrationAgeText.isEmpty()) {
				healthParts << QStringLiteral("Registration %1").arg(registrationAgeText);
			}
			alignmentHealthLabel->setText(healthParts.isEmpty()
				? QStringLiteral("Waiting for a registered live frame")
				: healthParts.join(QStringLiteral("  •  ")));

			auto applyHintSeverity = [&](const QColor &accent, const QString &hintTextColor, const QString &badgeStyle) {
				alignmentInfoCard->setStyleSheet(QStringLiteral(
					"QFrame#processJobAlignmentInfoCard { background: rgba(%1,%2,%3,0.10); border: 1px solid rgba(%1,%2,%3,0.36); border-radius: 12px; }")
					.arg(accent.red()).arg(accent.green()).arg(accent.blue()));
				alignmentHintLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(hintTextColor));
				alignmentCameraBadge->setStyleSheet(badgeStyle);
			};

			alignCameraCombo->setEnabled(autoAlignEnabledForDialog);
			alignCameraLabel->setEnabled(autoAlignEnabledForDialog);
			alignPreviewModeCombo->setEnabled(autoAlignEnabledForDialog);
			alignPreviewModeLabel->setEnabled(autoAlignEnabledForDialog);
			alignRetryBtn->setEnabled(autoAlignEnabledForDialog && hasExportDoc);
			alignAcceptBtn->setEnabled(autoAlignEnabledForDialog && automaticAlignmentApplied && automaticPartAlignment_.active
				&& automaticPartAlignment_.reviewRequired && !automaticPartAlignment_.accepted);
			alignRejectBtn->setEnabled(autoAlignEnabledForDialog && automaticAlignmentApplied && automaticPartAlignment_.active
				&& automaticPartAlignment_.reviewRequired && !automaticPartAlignment_.accepted);
			alignOffsetXSpin->setEnabled(canEditNudge);
			alignOffsetYSpin->setEnabled(canEditNudge);
			alignRotationSpin->setEnabled(canEditNudge);

			if (!autoAlignEnabledForDialog) {
				alignConfidenceLabel->setText(QStringLiteral("Align: Off"));
				alignConfidenceLabel->setToolTip(QStringLiteral("Automatic camera alignment is disabled."));
				alignmentHintLabel->setText(alignmentDialogNote.isEmpty()
					? QStringLiteral("Enable Auto-align to detect the part from a registered camera before sending the job.")
					: alignmentDialogNote);
				applyHintSeverity(QColor(100, 116, 139), QStringLiteral("rgba(191, 205, 219, 0.92)"),
					QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(148, 163, 184, 0.18); color: rgba(226, 232, 240, 0.95); font-size: 11px; font-weight: 600;"));
				setChipActive(alignConfidenceLabel, false, QColor(148, 163, 184));
				return;
			}

			if (automaticAlignmentApplied && automaticPartAlignment_.active) {
				const bool pendingReview = automaticPartAlignment_.reviewRequired && !automaticPartAlignment_.accepted;
				const QString tooltip = pendingReview
					? QStringLiteral("%1\n%2").arg(automaticPartAlignment_.summary, automaticPartAlignment_.reviewReason)
					: automaticPartAlignment_.summary;
				alignConfidenceLabel->setText(pendingReview
					? QStringLiteral("Align: Review")
					: QStringLiteral("Align: %1%%").arg(qRound(automaticPartAlignment_.confidence * 100.0)));
				alignConfidenceLabel->setToolTip(tooltip);
				alignmentHintLabel->setText(pendingReview
					? QStringLiteral("%1 Accept to lock this pose, Retry to take a newer reading, or Use Original for this run.")
						.arg(automaticPartAlignment_.reviewReason)
					: (canEditNudge
						? QStringLiteral("Alignment locked. Use the nudge controls only for small operator corrections before sending.")
						: QStringLiteral("Alignment locked from the live camera frame. Retry if the part has moved.")));
				applyHintSeverity(pendingReview ? QColor(245, 158, 11) : QColor(56, 189, 248),
					pendingReview ? QStringLiteral("rgba(255, 206, 131, 0.96)") : QStringLiteral("rgba(148, 219, 255, 0.96)"),
					pendingReview
						? QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(245, 158, 11, 0.18); color: rgba(255, 237, 213, 0.98); font-size: 11px; font-weight: 600;")
						: QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(56, 189, 248, 0.18); color: rgba(224, 242, 254, 0.98); font-size: 11px; font-weight: 600;"));
				setChipActive(alignConfidenceLabel, true, pendingReview ? QColor(245, 158, 11) : QColor(56, 189, 248));
				return;
			}

			if (!detail.isEmpty()) {
				alignConfidenceLabel->setText(QStringLiteral("Align: Review"));
				alignConfidenceLabel->setToolTip(detail);
				alignmentHintLabel->setText(detail);
				applyHintSeverity(QColor(245, 158, 11), QStringLiteral("rgba(255, 206, 131, 0.96)"),
					QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(245, 158, 11, 0.18); color: rgba(255, 237, 213, 0.98); font-size: 11px; font-weight: 600;"));
				setChipActive(alignConfidenceLabel, true, QColor(245, 158, 11));
				return;
			}

			alignConfidenceLabel->setText(cameraReady
				? (cameraHealthy ? QStringLiteral("Align: Ready") : QStringLiteral("Align: Review"))
				: QStringLiteral("Align: Waiting"));
			alignConfidenceLabel->setToolTip(cameraReady
				? (cameraHealthy
					? QStringLiteral("A registered alignment camera is ready for this job.")
					: QStringLiteral("A registered alignment camera is available, but its frame or registration is stale."))
				: QStringLiteral("Automatic alignment is armed and waiting for a registered camera frame."));
			alignmentHintLabel->setText(cameraReady
				? (cameraHealthy
					? QStringLiteral("Registered camera is ready. Retry to refresh the detection against the latest frame before sending.")
					: QStringLiteral("Registered camera is available, but the evidence is stale. Retry before sending so alignment can be reviewed from a fresh frame."))
				: QStringLiteral("No registered live frame is ready yet. Start a camera feed, detect fiducials, and click Register in the Camera panel."));
			applyHintSeverity(
				cameraReady ? (cameraHealthy ? QColor(34, 197, 94) : QColor(245, 158, 11)) : QColor(100, 116, 139),
				cameraReady ? (cameraHealthy ? QStringLiteral("rgba(187, 247, 208, 0.96)") : QStringLiteral("rgba(255, 206, 131, 0.96)")) : QStringLiteral("rgba(191, 205, 219, 0.92)"),
				cameraReady
					? (cameraHealthy
						? QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(34, 197, 94, 0.18); color: rgba(220, 252, 231, 0.98); font-size: 11px; font-weight: 600;")
						: QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(245, 158, 11, 0.18); color: rgba(255, 237, 213, 0.98); font-size: 11px; font-weight: 600;"))
					: QStringLiteral("padding: 2px 8px; border-radius: 9px; background: rgba(148, 163, 184, 0.18); color: rgba(226, 232, 240, 0.95); font-size: 11px; font-weight: 600;"));
			setChipActive(alignConfidenceLabel, true, cameraReady ? (cameraHealthy ? QColor(34, 197, 94) : QColor(245, 158, 11)) : QColor(245, 158, 11));
		};

		rebuildAutomaticAlignmentForJob = [&](bool recomputeDetection) {
			if (!hasExportDoc) {
				return;
			}

			exportDoc = exportDocSource;
			automaticAlignmentApplied = false;
			automaticAlignmentStatus.clear();

			if (!autoAlignCheck->isChecked()) {
				detectedAutomaticAlignment = AutomaticPartAlignmentState{};
				clearAutomaticPartAlignment();
				updateAutomaticAlignmentUi();
				return;
			}
			alignmentDialogNote.clear();

			if (recomputeDetection || !detectedAutomaticAlignment.active) {
				laserapp::SvgDocument alignedCandidate = exportDocSource;
				automaticAlignmentApplied = prepareAutomaticPartAlignment(exportDocSource, &alignedCandidate, &automaticAlignmentStatus, true);
				if (!automaticAlignmentApplied || !automaticPartAlignment_.active) {
					detectedAutomaticAlignment = AutomaticPartAlignmentState{};
					updateAutomaticAlignmentUi();
					return;
				}
				detectedAutomaticAlignment = automaticPartAlignment_;
			} else {
				automaticPartAlignment_ = detectedAutomaticAlignment;
			}

			AutomaticPartAlignmentState adjustedAlignment = detectedAutomaticAlignment;
			const QPointF manualTranslation(alignOffsetXSpin->value(), alignOffsetYSpin->value());
			const double manualRotationDeg = alignRotationSpin->value();
			if (std::abs(manualTranslation.x()) > 1e-6 || std::abs(manualTranslation.y()) > 1e-6 || std::abs(manualRotationDeg) > 1e-6) {
				const QPointF pivot = detectedAutomaticAlignment.alignedBounds.center();
				QTransform tweak;
				tweak.translate(pivot.x() + manualTranslation.x(), pivot.y() + manualTranslation.y());
				tweak.rotate(manualRotationDeg);
				tweak.translate(-pivot.x(), -pivot.y());
				adjustedAlignment.jobTransform = tweak * detectedAutomaticAlignment.jobTransform;
				adjustedAlignment.alignedJobPath = tweak.map(detectedAutomaticAlignment.alignedJobPath);
				adjustedAlignment.alignedBounds = adjustedAlignment.alignedJobPath.boundingRect();
				adjustedAlignment.translationMm = detectedAutomaticAlignment.translationMm + manualTranslation;
				adjustedAlignment.rotationDeg = detectedAutomaticAlignment.rotationDeg + manualRotationDeg;
			}

			QString cameraLabel = adjustedAlignment.cameraSourceId;
			if (!adjustedAlignment.cameraDisplayName.trimmed().isEmpty()) {
				cameraLabel = adjustedAlignment.cameraDisplayName.trimmed();
			} else if (cameraManager_) {
				if (auto *source = cameraManager_->source(adjustedAlignment.cameraSourceId)) {
					const QString displayName = source->info().displayName.trimmed();
					if (!displayName.isEmpty()) {
						cameraLabel = displayName;
					}
				}
			}
			adjustedAlignment.summary = QStringLiteral("Aligned via %1 · %2%% confidence · %3° · X %4 mm · Y %5 mm")
				.arg(cameraLabel)
				.arg(qRound(adjustedAlignment.confidence * 100.0))
				.arg(adjustedAlignment.rotationDeg, 0, 'f', 1)
				.arg(adjustedAlignment.translationMm.x(), 0, 'f', 1)
				.arg(adjustedAlignment.translationMm.y(), 0, 'f', 1);
			if (adjustedAlignment.frameAgeMs >= 0) {
				adjustedAlignment.summary += QStringLiteral(" · frame %1s old")
					.arg(adjustedAlignment.frameAgeMs / 1000.0, 0, 'f', adjustedAlignment.frameAgeMs < 10000 ? 1 : 0);
			}
			if (adjustedAlignment.registrationAgeMs >= 0) {
				adjustedAlignment.summary += QStringLiteral(" · registration %1m old")
					.arg(adjustedAlignment.registrationAgeMs / 60000.0, 0, 'f', adjustedAlignment.registrationAgeMs < (10 * 60000) ? 1 : 0);
			}
			if (std::abs(manualTranslation.x()) > 0.05 || std::abs(manualTranslation.y()) > 0.05 || std::abs(manualRotationDeg) > 0.05) {
				adjustedAlignment.summary += QStringLiteral(" · Manual nudge X %1 mm Y %2 mm Rot %3°")
					.arg(manualTranslation.x(), 0, 'f', 1)
					.arg(manualTranslation.y(), 0, 'f', 1)
					.arg(manualRotationDeg, 0, 'f', 1);
			}

			automaticPartAlignment_ = adjustedAlignment;
			automaticAlignmentApplied = true;
			automaticAlignmentStatus = adjustedAlignment.reviewRequired
				? QStringLiteral("%1\n%2").arg(adjustedAlignment.summary, adjustedAlignment.reviewReason)
				: adjustedAlignment.summary;
			refreshAutomaticPartAlignmentCanvasPreview();
			updateAutomaticPartAlignmentStatusChip();
			exportDoc = applyAutomaticPartAlignment(exportDocSource);
			updateAutomaticAlignmentUi();
		};

		updateAutomaticAlignmentUi();



			auto updatePreviewInfo = [&]() {

				if (!previewInfo) return;

				if (!previewBuilt && automaticAlignmentStatus.isEmpty()) {

					previewInfo->setVisible(false);

					return;

				}

				QStringList notes;
				if (!automaticAlignmentStatus.isEmpty()) {
					notes << automaticAlignmentStatus;
				}

				if (previewTruncated) {

					notes << QStringLiteral("Preview truncated for performance. Zoomed view is approximate.");
					previewInfo->setText(notes.join('\n'));

					previewInfo->setVisible(true);

					return;

				}

				if (!notes.isEmpty()) {
					previewInfo->setText(notes.join('\n'));
					previewInfo->setVisible(true);
					return;
				}

				previewInfo->setVisible(false);

			};



			auto renderPreview = [&](bool laserOnly, bool preserveView) {

				buildPreviewData();

				updatePreviewInfo();

			QTransform oldTransform;

			QPointF oldCenter;

			if (preserveView) {

				oldTransform = previewView->transform();

				oldCenter = previewView->mapToScene(previewView->viewport()->rect().center());

			}



			previewScene->clear();

			if (automaticAlignmentApplied && automaticPartAlignment_.active) {
				const bool showCameraOverlay = alignmentPreviewModeIndex == 0 || alignmentPreviewModeIndex == 3;
				const bool showDetectedOverlay = alignmentPreviewModeIndex == 0 || alignmentPreviewModeIndex == 2;
				const bool showAlignedOverlay = alignmentPreviewModeIndex == 0 || alignmentPreviewModeIndex == 1;
				const bool showSourceOverlay = alignmentPreviewModeIndex == 1;

				if (showCameraOverlay) {
					auto *cameraItem = previewScene->addPixmap(QPixmap::fromImage(automaticPartAlignment_.frame));
					cameraItem->setOpacity(alignmentPreviewModeIndex == 3 ? 0.72 : 0.34);
					cameraItem->setZValue(-100.0);
					cameraItem->setTransformationMode(Qt::SmoothTransformation);
					cameraItem->setTransform(previewSceneTransform * automaticPartAlignment_.imageToScene);
				}

				if (showSourceOverlay) {
					QPen sourcePen(QColor(148, 163, 184, 210));
					sourcePen.setWidthF(0.0);
					sourcePen.setStyle(Qt::DotLine);
					previewScene->addPath(previewSceneTransform.map(automaticPartAlignment_.sourceJobPath), sourcePen);
				}

				if (showDetectedOverlay) {
					QPen detectedPen(QColor(255, 176, 59, 220));
					detectedPen.setWidthF(0.0);
					detectedPen.setStyle(Qt::DashLine);
					previewScene->addPath(previewSceneTransform.map(automaticPartAlignment_.detectedPartPath), detectedPen);
				}

				if (showAlignedOverlay) {
					QPen alignedPen(QColor(56, 189, 248, 220));
					alignedPen.setWidthF(0.0);
					alignedPen.setStyle(Qt::DashLine);
					previewScene->addPath(previewSceneTransform.map(automaticPartAlignment_.alignedJobPath), alignedPen);
				}
			}



			// Canvas border removed from preview to avoid drawing a large

			// rectangular path that confuses users (was previously added

			// as a dashed background rectangle).



			QVector<QLineF> rapidLines;

			static constexpr int kBuckets = 16;

			QVector<QPainterPath> cutBuckets(kBuckets);



				QRectF boundsAll;

				bool anyAll = false;

				QRectF boundsLaser;

				bool anyLaser = false;

			// Threshold to ignore extremely long segments (likely invalid travel/cut).

			const double maxLenThresh = std::hypot(previewCanvasWidthMm, previewCanvasHeightMm) * 1.5;

			for (const auto &s : segs) {

				const QPointF a = mapPt(s.a);

				const QPointF b = mapPt(s.b);

				const QRectF segB = QRectF(a, b).normalized();

					boundsAll = anyAll ? (boundsAll | segB) : segB;

					anyAll = true;

				// Skip segments that are ridiculously long compared to the canvas.

				if (QLineF(a, b).length() > maxLenThresh) {

					continue;

				}

					// Job bounds: prefer segments that are actually drawn (laser-on with S>0).

					// This avoids invisible S0 moves (common in raster) blowing up the bounds.

					if (!s.rapid && s.laserOn && s.powerS > 0) {

						boundsLaser = anyLaser ? (boundsLaser | segB) : segB;

						anyLaser = true;

					}



				// Preview rule:

				// - Rapid moves or laser-off moves => dashed travel (unless Laser-only)

				// - Laser-on with S>0 => colored cut buckets

				// - Laser-on with S==0 (common in raster) => don't draw (otherwise it overwhelms the preview)

				auto maybeAddTravel = [&](const QPointF &p0, const QPointF &p1) {

					if (laserOnly) return;

					if (QLineF(p0, p1).length() <= 1e-9) return;

					rapidLines.push_back(QLineF(p0, p1));

				};

				if (s.rapid || !s.laserOn) {

					maybeAddTravel(a, b);

					continue;

				}

				if (s.powerS <= 0) {

					// In Toolpath mode, show S0 moves as travel lines.

					maybeAddTravel(a, b);

					continue;

				}



				const double t = std::clamp(double(s.powerS) / double(maxS), 0.0, 1.0);

				const int bucket = std::clamp(int(std::floor(t * (kBuckets - 1) + 1e-9)), 0, kBuckets - 1);

				QPainterPath &p = cutBuckets[bucket];

				// IMPORTANT: Each preview segment is independent. Do not connect them within a power bucket,

				// otherwise the preview draws fake diagonal "cuts" between unrelated segments.

				p.moveTo(a);

				p.lineTo(b);

			}



			if (!laserOnly) {

				// Render rapid moves as cyan dashed lines

				QPen rapidPen(QColor(0, 191, 255));  // Cyan

				rapidPen.setWidthF(0.0);

				rapidPen.setStyle(Qt::DashLine);

				for (const QLineF &ln : rapidLines) {

					previewScene->addLine(ln, rapidPen);

				}

			}

			{

				// Render paths with layer operation-based color coding

				// Cut = Red (as in legend)

				// Engrave = Green (as in legend)

				// Fallback for unknown: use power to determine

				QPainterPath cutPath;     // Red

				QPainterPath engravePath; // Green

				

				for (const auto &s : segs) {

					if (s.rapid || !s.laserOn || s.powerS <= 0) continue;

					const QPointF a = mapPt(s.a);

					const QPointF b = mapPt(s.b);

					if (QLineF(a, b).length() > maxLenThresh) continue;

					

					// Use getSegmentColor() logic: layer op takes priority over power heuristic
					bool isCut = false;
					if (s.layerOp == GcodeLayerOp::Cut) {
						isCut = true;
					} else if (s.layerOp == GcodeLayerOp::Engrave) {
						isCut = false;
					} else if (s.layerOp == GcodeLayerOp::Tool) {
						isCut = false;
					} else {
						// Fallback for unknown op: guess from power level
						isCut = (s.powerS >= 900) || (s.powerS > 200);
					}

					

					if (isCut) {

						cutPath.moveTo(a);

						cutPath.lineTo(b);

					} else {

						engravePath.moveTo(a);

						engravePath.lineTo(b);

					}

				}

				

				// Render cut paths (Red as per legend)

				if (!cutPath.isEmpty()) {

					QPen cutPen(QColor(255, 60, 60));  // Red

					cutPen.setWidthF(0.0);

					cutPen.setStyle(Qt::SolidLine);

					previewScene->addPath(cutPath, cutPen);

				}

				

				// Render engrave paths (Green as per legend)

				if (!engravePath.isEmpty()) {

					QPen engravePen(QColor(0, 255, 120));  // Green

					engravePen.setWidthF(0.0);

					engravePen.setStyle(Qt::SolidLine);

					previewScene->addPath(engravePath, engravePen);

				}

			}



			// If nothing was drawn, at least show the canvas bounds so it's visible
			if (previewScene->items().isEmpty()) {
				QPen canvasPen(QColor(100, 150, 180, 200));
				canvasPen.setWidthF(0.0);
				previewScene->addRect(canvasRect, canvasPen);
			}

			// Default zoom: fit to the generated toolpath bounds.

			// (Do NOT force-fit the full canvas, otherwise small jobs look tiny.)

			QRectF viewRect = canvasRect;

			if (anyLaser && boundsLaser.isValid()) {

				viewRect = boundsLaser;

			} else if (anyAll && boundsAll.isValid()) {

				viewRect = boundsAll;

			}

			if (!viewRect.isValid()) viewRect = canvasRect;

			const double cw = std::max(1.0, canvasRect.width());

			const double ch = std::max(1.0, canvasRect.height());

			if ((viewRect.width() < cw * 0.25) && (viewRect.height() < ch * 0.25)) {

				viewRect = canvasRect;

			}



			// Safety: if a stray outlier coordinate blows up the bounds, clamp to the machine canvas.

			// This prevents extreme zoom-out that makes the preview look tiny.

			const QRectF canvasPad = canvasRect.adjusted(-5, -5, 5, 5);

			if ((viewRect.width() > cw * 1.05) || (viewRect.height() > ch * 1.05) || !canvasPad.contains(viewRect)) {

				const QRectF inter = viewRect.intersected(canvasPad);

				if (inter.isValid() && !inter.isEmpty()) {

					viewRect = inter;

				}

			}



			const double pad = std::max(5.0, std::min(cw, ch) * 0.04);

			viewRect = viewRect.adjusted(-pad, -pad, pad, pad);

			// Prefer fitting to what is actually drawn in the scene.
			// This avoids off-screen initial views when parsed segment bounds are
			// distorted by outlier travel coordinates or mode-detection edge cases.
			const QRectF drawnBounds = previewScene->itemsBoundingRect();
			if (drawnBounds.isValid() && !drawnBounds.isEmpty()) {
				QRectF drawnView = drawnBounds.adjusted(-pad, -pad, pad, pad);
				// Use the actual drawn content bounds, not the canvas bounds,
				// to ensure content is visible even if outside the canvas coordinate range
				viewRect = drawnView;
			}

			if (preserveView) {

			// Expand scene rect to allow free panning
			const QPointF center = canvasRect.center();
			const double expandFactor = 10.0;
			const double expandedW = canvasRect.width() * expandFactor;
			const double expandedH = canvasRect.height() * expandFactor;
			const QRectF expandedSceneRect(center.x() - expandedW / 2, center.y() - expandedH / 2, expandedW, expandedH);
			previewScene->setSceneRect(expandedSceneRect);

			previewView->setTransform(oldTransform);

			previewView->centerOn(oldCenter);

		} else {

			// Set scene rect to encompass both canvas and actual content
			// Expand it significantly to allow free panning
			QRectF sceneRect = canvasRect;
			if (viewRect.isValid() && !viewRect.isEmpty()) {
				sceneRect = canvasRect.united(viewRect);
			}
			// Expand scene rect to allow free panning around the entire screen
			const QPointF center = sceneRect.center();
			const double expandFactor = 10.0;
			const double expandedW = sceneRect.width() * expandFactor;
			const double expandedH = sceneRect.height() * expandFactor;
			const QRectF expandedSceneRect(center.x() - expandedW / 2, center.y() - expandedH / 2, expandedW, expandedH);
			previewScene->setSceneRect(expandedSceneRect);
				// This is more reliable and predictable
				previewView->resetTransform();
				
				// Calculate scale to fit the actual content (viewRect) into viewport with some margin
				const QSizeF vpSize = previewView->viewport()->size();
				if (vpSize.width() > 10 && vpSize.height() > 10) {
					const QSizeF sceneSize = viewRect.size();
					if (sceneSize.width() > 1e-6 && sceneSize.height() > 1e-6) {
						// Calculate zoom to fit viewRect (actual content bounds)
						double scaleX = vpSize.width() / sceneSize.width();
						double scaleY = vpSize.height() / sceneSize.height();
						double scale = std::min(scaleX, scaleY) * 0.95; // 95% to leave margin
						
						// Apply scale
						previewView->scale(scale, scale);
						
						// Center on the actual content bounds, not the full canvas
						previewView->centerOn(viewRect.center());
					}
				}

			}

		};



		// IMPORTANT: Defer the initial fit until the dialog is shown and layouts have

		// produced a real viewport size. Calling fitInView too early can lock in an

		// overly zoomed-out transform, making the preview appear tiny.

		// Default mode: Laser Only

		previewModeIndex = 0;  // 0=Laser, 1=Toolpath

		

		// Helper to update pill button style based on mode - match status chips

		auto updateModePillBtnStyle = [&modePillBtn, &applyChipProps](bool toolpathMode) {

			if (!modePillBtn) return;

			if (toolpathMode) {

				modePillBtn->setText("Toolpath");

				modePillBtn->setToolTip("Toolpath view (laser + travel)");

				applyChipProps(modePillBtn, true);

			} else {

				modePillBtn->setText("Laser Only");

				modePillBtn->setToolTip("Laser-only view (no travel)");

				applyChipProps(modePillBtn, false);

			}

			modePillBtn->setChecked(toolpathMode);

		};

		updateModePillBtnStyle(previewModeIndex == 1);

		

		// Trigger initial render - with the fallback drawing, it should work even with a short delay
		QTimer::singleShot(50, &dlg, [&renderPreview, &previewModeIndex]() {
			renderPreview(previewModeIndex == 0, false);
		});

		// Connect pill button to toggle modes

		if (modePillBtn) {

			QObject::connect(modePillBtn, &QPushButton::clicked, &dlg, [&, updateModePillBtnStyle]() {

				previewModeIndex = (previewModeIndex == 0) ? 1 : 0;

				const bool toolpathMode = (previewModeIndex == 1);

				modePillBtn->setChecked(toolpathMode);

				updateModePillBtnStyle(toolpathMode);

				renderPreview(!toolpathMode, true);

			});

		}

		// Connect overlay Fit button to reset view

		if (fitChip) {

			QObject::connect(fitChip, &QPushButton::clicked, &dlg, [&]() {

				renderPreview(previewModeIndex == 0, false);

			});

		}



		// G-code panel (middle) - hidden, used by updateGcodeUi

		auto *gcodeContainerHidden = new QWidget(processBody);

		auto *gcodeLayout = new QVBoxLayout(gcodeContainerHidden);

		gcodeLayout->setContentsMargins(0, 0, 0, 0);

		gcodeLayout->setSpacing(6);

		auto *gcodeHeader = new QWidget(gcodeContainerHidden);

		auto *gcodeHeaderLayout = new QHBoxLayout(gcodeHeader);

		gcodeHeaderLayout->setContentsMargins(0, 0, 0, 0);

		gcodeHeaderLayout->setSpacing(6);

		gcodeHeaderLayout->addWidget(new QLabel("Generated G-code:", gcodeHeader));

		gcodeHeaderLayout->addStretch(1);

		auto *loadFullGcodeBtn = new QToolButton(gcodeHeader);

		loadFullGcodeBtn->setText("Load full G-code");

		loadFullGcodeBtn->setToolTip("Load the full G-code into the editor (may be slow for large files).");

		loadFullGcodeBtn->setVisible(false);

		gcodeHeaderLayout->addWidget(loadFullGcodeBtn);

		gcodeLayout->addWidget(gcodeHeader);

		auto *gcodeEdit = new QTextEdit(gcodeContainerHidden);

		gcodeEdit->setReadOnly(true);

		gcodeEdit->setLineWrapMode(QTextEdit::NoWrap);

		gcodeEdit->setPlainText("Loading G-code…");

		gcodeLayout->addWidget(gcodeEdit, 1);

		gcodeContainerHidden->setVisible(false);

		QObject::connect(loadFullGcodeBtn, &QToolButton::clicked, &dlg, [gcodeEdit, loadFullGcodeBtn, &gcodeActive]() {

			gcodeEdit->setPlainText(gcodeActive);

			loadFullGcodeBtn->setVisible(false);

		});

		updateGcodeUi = [gcodeEdit, loadFullGcodeBtn, &gcodeActive, &hugeGcode]() {

			if (hugeGcode) {

				gcodeEdit->setPlainText("G-code is large and was not loaded into the viewer. Click 'Load full G-code' to display it.");

				loadFullGcodeBtn->setVisible(true);

				return;

			}

			gcodeEdit->setPlainText(gcodeActive);

			loadFullGcodeBtn->setVisible(false);

		};

		QTimer::singleShot(0, &dlg, [updateGcodeUi]() {

			updateGcodeUi();

		});



		refreshTiledGcode = [&, updateGcodeUi]() {

			if (!tilingAvailable || !tilingBox->isChecked()) {

				gcodeActive = gcodeBase;

				warningsActive = warningsBase;

				previewCanvasWidthMm = lastGcodeSettings_.canvasWidthMm;

				previewCanvasHeightMm = lastGcodeSettings_.canvasHeightMm;

				previewInvertY = lastGcodeSettings_.invertY;

				hugeGcode = isHugeGcode(gcodeActive);

				if (updateWarningsUi) updateWarningsUi();

				if (updateGcodeUi) updateGcodeUi();

				previewBuilt = false;

				previewTruncated = false;

				segs.clear();

				const bool laserOnly = (previewModeIndex == 0);

				renderPreview(laserOnly, preserveViewOnRefresh);
				preserveViewOnRefresh = true;  // reset to default

				return;

			}

			const int col = std::max(0, tileColSpin->value() - 1);

			const int row = std::max(0, tileRowSpin->value() - 1);

			const QRectF tileRectScene = computeTileRectScene(col, row, tileWidthSpin->value(), tileHeightSpin->value(), tileOverlapSpin->value());

			laserapp::SvgDocument tileDoc = buildTiledExportDoc(tileRectScene, tileMarksCheck->isChecked(), tileMarkSizeSpin->value(), tileMarkOffsetSpin->value());

			laserapp::GcodeSettings tileSettings = exportSettings;

			tileSettings.canvasWidthMm = tileWidthSpin->value();

			tileSettings.canvasHeightMm = tileHeightSpin->value();

			laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(tileDoc, tileSettings);

			gcodeActive = res.gcode;

			warningsActive = res.warnings;

			previewCanvasWidthMm = tileSettings.canvasWidthMm;

			previewCanvasHeightMm = tileSettings.canvasHeightMm;

			previewInvertY = tileSettings.invertY;

			hugeGcode = isHugeGcode(gcodeActive);

			if (updateWarningsUi) updateWarningsUi();

			if (updateGcodeUi) updateGcodeUi();

			previewBuilt = false;

			previewTruncated = false;

			segs.clear();

			const bool laserOnly = (previewModeIndex == 0);

			renderPreview(laserOnly, false);

		};

		// Regenerate base G-code when Start From / Job Origin changes
		regenerateBaseGcode = [&]() {
			if (!hasExportDoc) return;
#ifdef QT_DEBUG
			qDebug() << "[regenerateBaseGcode] startFrom=" << int(exportSettings.startFrom)
				<< "useAbsolute=" << exportSettings.useAbsolute
				<< "jobOrigin=" << int(exportSettings.jobOrigin);
#endif

			// Show progress for optimization
			if (previewInfo && exportSettings.pathOptimizeMode != laserapp::PathOptimizeMode::Off) {
				previewInfo->setText("Optimizing G-code...");
				QCoreApplication::processEvents();  // Update UI immediately
			}

			laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, exportSettings);
			gcodeBase = res.gcode;
			warningsBase = res.warnings;
			lastGcodeSettings_.startFrom = exportSettings.startFrom;
			lastGcodeSettings_.jobOrigin = exportSettings.jobOrigin;
			lastGcodeSettings_.useAbsolute = true;
			lastGcodeSettings_.pathOptimizeMode = exportSettings.pathOptimizeMode;
			lastGcodeSettings_.rasterScanStrategy = exportSettings.rasterScanStrategy;
			lastGcodeSettings_.rasterFastBlankTravel = exportSettings.rasterFastBlankTravel;
			saveMachineType();
			preserveViewOnRefresh = false;  // fit view to new content after mode change

			// Clear progress message
			if (previewInfo) {
				previewInfo->setText("");
			}

			refreshTiledGcode();
		};

		QObject::connect(autoAlignCheck, &QCheckBox::toggled, &dlg, [&](bool checked) {
			if (checked) {
				alignmentDialogNote.clear();
			}
			rebuildAutomaticAlignmentForJob(true);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(alignCameraCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) {
			alignmentDialogNote.clear();
			setPreferredAutomaticPartAlignmentCamera(alignCameraCombo->currentData().toString());
			if (!autoAlignCheck->isChecked()) {
				updateAutomaticAlignmentUi();
				return;
			}
			rebuildAutomaticAlignmentForJob(true);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(alignRetryBtn, &QToolButton::clicked, &dlg, [&]() {
			alignmentDialogNote.clear();
			rebuildAutomaticAlignmentForJob(true);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(alignAcceptBtn, &QToolButton::clicked, &dlg, [&]() {
			if (!automaticAlignmentApplied || !automaticPartAlignment_.active) {
				return;
			}
			automaticPartAlignment_.accepted = true;
			automaticPartAlignment_.reviewRequired = false;
			detectedAutomaticAlignment = automaticPartAlignment_;
			automaticAlignmentStatus = automaticPartAlignment_.summary;
			alignmentDialogNote.clear();
			updateAutomaticPartAlignmentStatusChip();
			updateAutomaticAlignmentUi();
			renderPreview(previewModeIndex == 0, true);
		});

		QObject::connect(alignRejectBtn, &QToolButton::clicked, &dlg, [&]() {
			alignmentDialogNote = QStringLiteral("Alignment review rejected. Send will use the original job until you retry or re-enable Auto-align.");
			autoAlignCheck->setChecked(false);
		});

		QObject::connect(alignPreviewModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) {
			alignmentPreviewModeIndex = alignPreviewModeCombo->currentData().toInt();
			renderPreview(previewModeIndex == 0, true);
		});

		QObject::connect(alignOffsetXSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) {
			if (!autoAlignCheck->isChecked() || !detectedAutomaticAlignment.active) {
				return;
			}
			rebuildAutomaticAlignmentForJob(false);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(alignOffsetYSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) {
			if (!autoAlignCheck->isChecked() || !detectedAutomaticAlignment.active) {
				return;
			}
			rebuildAutomaticAlignmentForJob(false);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(alignRotationSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) {
			if (!autoAlignCheck->isChecked() || !detectedAutomaticAlignment.active) {
				return;
			}
			rebuildAutomaticAlignmentForJob(false);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		// Connect Start From / Job Origin combo signals for live regeneration
		QObject::connect(startFromCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.startFrom = laserapp::StartFrom(startFromCombo->currentData().toInt());
			exportSettings.useAbsolute = true;
			const bool showOrigin = (exportSettings.startFrom != laserapp::StartFrom::AbsoluteCoords);
			jobOriginLabel->setVisible(showOrigin);
			jobOriginCombo->setVisible(showOrigin);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(jobOriginCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.jobOrigin = laserapp::JobOrigin(jobOriginCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(pathOptCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.pathOptimizeMode = laserapp::PathOptimizeMode(pathOptCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(scanStratCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.rasterScanStrategy = laserapp::RasterScanStrategy(scanStratCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(fastBlankCheck, &QCheckBox::toggled, &dlg, [&](bool checked) {
			exportSettings.rasterFastBlankTravel = checked;
			if (regenerateBaseGcode) regenerateBaseGcode();
		});



		if (tilingAvailable) {

			QObject::connect(tilingBox, &QGroupBox::toggled, &dlg, [&, updateTilingUi]() {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileOverlapSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarksCheck, &QCheckBox::toggled, &dlg, [&, updateTilingUi](bool) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(longMaterialCheck, &QCheckBox::toggled, &dlg, [&, updateTilingUi](bool checked) {

				QSettings s2("AxisGlam", "AxisGlam");

				s2.setValue("tiling/longMaterial", checked);

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarkSizeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarkOffsetSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&, updateTilingUi](int) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&, updateTilingUi](int) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tilePrevBtn, &QToolButton::clicked, &dlg, [&, updateTilingUi]() {

				int col = tileColSpin->value();

				int row = tileRowSpin->value();

				if (col > 1) {

					col -= 1;

				} else if (row > 1) {

					row -= 1;

					col = tileColSpin->maximum();

				}

				tileColSpin->setValue(col);

				tileRowSpin->setValue(row);

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileNextBtn, &QToolButton::clicked, &dlg, [&, updateTilingUi]() {

				int col = tileColSpin->value();

				int row = tileRowSpin->value();

				if (col < tileColSpin->maximum()) {

					col += 1;

				} else if (row < tileRowSpin->maximum()) {

					row += 1;

					col = 1;

				}

				tileColSpin->setValue(col);

				tileRowSpin->setValue(row);

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileExportAllBtn, &QPushButton::clicked, &dlg, [&, updateTilingUi]() {

				updateTilingUi();

				const QString basePath = QFileDialog::getSaveFileName(

					this,

					QStringLiteral("Export Tiled G-code"),

					QFileInfo(currentPath_).absolutePath(),

					QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

				if (basePath.isEmpty()) return;

				QFileInfo baseFi(basePath);

				const QString dirPath = baseFi.absolutePath();

				const QString baseName = baseFi.completeBaseName();

				const QString ext = baseFi.suffix().trimmed().isEmpty() ? QStringLiteral("gcode") : baseFi.suffix();

				const int cols = tileColSpin->maximum();

				const int rows = tileRowSpin->maximum();

				int exported = 0;

				for (int r = 0; r < rows; ++r) {

					for (int c = 0; c < cols; ++c) {

						const QRectF tileRectScene = computeTileRectScene(c, r, tileWidthSpin->value(), tileHeightSpin->value(), tileOverlapSpin->value());

						laserapp::SvgDocument tileDoc = buildTiledExportDoc(tileRectScene, tileMarksCheck->isChecked(), tileMarkSizeSpin->value(), tileMarkOffsetSpin->value());

						laserapp::GcodeSettings tileSettings = exportSettings;

						tileSettings.canvasWidthMm = tileWidthSpin->value();

						tileSettings.canvasHeightMm = tileHeightSpin->value();

						const laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(tileDoc, tileSettings);

						const QString outPath = QDir(dirPath).filePath(QStringLiteral("%1_r%2_c%3.%4").arg(baseName).arg(r + 1).arg(c + 1).arg(ext));

						QSaveFile file(outPath);

						if (!file.open(QIODevice::WriteOnly)) {

							QMessageBox::critical(this, QStringLiteral("Export Tiled G-code"), QStringLiteral("Failed to write file:\n%1").arg(outPath));

							return;

						}

						const QByteArray bytes = res.gcode.toUtf8();

						if (file.write(bytes) != bytes.size() || !file.commit()) {

							QMessageBox::critical(this, QStringLiteral("Export Tiled G-code"), QStringLiteral("Failed while writing file:\n%1").arg(outPath));

							return;

						}

						++exported;

					}

				}

				statusBar()->showMessage(QStringLiteral("Exported %1 tile(s).").arg(exported), 3000);

			});

		}



		// Helper functions for icons and button styling

		const QColor kIconIdle(0xCF, 0xD6, 0xE6);

		const QColor kIconGreen(0x39, 0xD3, 0x53);

		const QColor kIconRed(0xFF, 0x5C, 0x5C);

		const QColor kIconBlue(0x3D, 0xA5, 0xFF);



		auto makeIcon = [](const QString &path, const QColor &color) {

			QSvgRenderer renderer(path);

			const int target = 22; // biggest that fits comfortably in 28x28 buttons

			QSize src = renderer.defaultSize();

			if (!src.isValid()) src = QSize(20, 20);

			const double sx = double(target) / std::max(1, src.width());

			const double sy = double(target) / std::max(1, src.height());

			const double s = std::min(sx, sy);

			const int w = std::max(1, int(std::round(src.width() * s)));

			const int h = std::max(1, int(std::round(src.height() * s)));

			QPixmap pm(target, target);

			pm.fill(Qt::transparent);

			QPainter p(&pm);

			const QRectF bounds((target - w) * 0.5, (target - h) * 0.5, w, h);

			renderer.render(&p, bounds);

			p.setCompositionMode(QPainter::CompositionMode_SourceIn);

			p.fillRect(pm.rect(), color);

			p.end();

			QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
			const int imgW = img.width();
			const int imgH = img.height();
			qint64 lumSum = 0;
			int opaqueCount = 0;
			for (int y = 0; y < imgH; ++y) {
				const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < imgW; ++x) {
					const int a = qAlpha(row[x]);
					if (a < 40) continue;
					const int lum = (qRed(row[x]) * 299 + qGreen(row[x]) * 587 + qBlue(row[x]) * 114) / 1000;
					lumSum += lum;
					++opaqueCount;
				}
			}
			const int avgLum = (opaqueCount > 0) ? int(lumSum / opaqueCount) : 255;
			const QColor outline = (avgLum < 132) ? QColor(255, 255, 255, 220) : QColor(0, 0, 0, 215);

			QImage outlined(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
			outlined.fill(Qt::transparent);
			auto alphaAt = [&](int x, int y) -> int {
				if (x < 0 || y < 0 || x >= imgW || y >= imgH) return 0;
				return qAlpha(reinterpret_cast<const QRgb *>(img.constScanLine(y))[x]);
			};

			for (int y = 0; y < imgH; ++y) {
				QRgb *dst = reinterpret_cast<QRgb *>(outlined.scanLine(y));
				for (int x = 0; x < imgW; ++x) {
					if (alphaAt(x, y) > 0) continue;
					bool nearOpaque = false;
					for (int dy = -1; dy <= 1 && !nearOpaque; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							if (dx == 0 && dy == 0) continue;
							if (alphaAt(x + dx, y + dy) > 48) {
								nearOpaque = true;
								break;
							}
						}
					}
					if (nearOpaque) {
						dst[x] = qRgba(outline.red(), outline.green(), outline.blue(), outline.alpha());
					}
				}
			}

			QPainter po(&outlined);
			po.setCompositionMode(QPainter::CompositionMode_SourceOver);
			po.drawImage(0, 0, img);
			po.end();

			return QIcon(QPixmap::fromImage(outlined));

		};

		auto setIconButtonStyle = [](QPushButton *btn, bool active) {

			btn->setFlat(true);

			btn->setCursor(Qt::PointingHandCursor);

			btn->setStyleSheet(active

				? "QPushButton { background: rgba(79,170,255,0.22); border: 1px solid rgba(79,170,255,0.55); border-radius: 6px; padding: 2px; }"

				: "QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.12); border-radius: 6px; padding: 2px; }");

		};



		// ========== TABBED CONTROL PANEL ==========

		// Contains tabs (Queue/Console/Jogging/G-code/Connection/Tiling)

		auto *controlPanel = new QWidget(processBody);
		int panelHeight = 0;

		controlPanel->setObjectName(QStringLiteral("processJobControlPanel"));

		controlPanel->setStyleSheet(QStringLiteral(

			"#processJobControlPanel { background: transparent; }"));

		controlPanel->setAutoFillBackground(false);
#ifdef Q_OS_ANDROID
		QScreen *screen = QGuiApplication::primaryScreen();
		QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
		panelHeight = qBound(260, int(avail.height() * 0.42), 420);
		controlPanel->setFixedHeight(panelHeight);
#endif

	auto *controlPanelLayout = new QVBoxLayout(controlPanel);

#ifdef Q_OS_ANDROID
	controlPanelLayout->setContentsMargins(0, 4, 0, 10);
#else
	controlPanelLayout->setContentsMargins(0, 4, 0, 0);
#endif

	// Declare compartment widgets at broader scope
	QScrollArea *panelsScroll = nullptr;
	QWidget *panelsArea = nullptr;
	QBoxLayout *panelsAreaLayout = nullptr;

#ifdef Q_OS_ANDROID
		panelsScroll = new QScrollArea(controlPanel);
		panelsScroll->setWidgetResizable(true);
		panelsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		panelsScroll->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		if (panelHeight > 0) {
			panelsScroll->setMinimumHeight(qMax(160, panelHeight - 70));
		}
		panelsArea = new QWidget(panelsScroll);
		panelsArea->setStyleSheet("background: transparent;");
		panelsArea->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsArea->setAutoFillBackground(false);
		panelsAreaLayout = new QVBoxLayout(panelsArea);  // vertical on Android
		panelsAreaLayout->setContentsMargins(4, 0, 4, 4);
		panelsAreaLayout->setSpacing(0);
		panelsAreaLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		panelsScroll->setWidget(panelsArea);
#else
		// Desktop: Use vertical layout like Android for consistent compartment stacking
		panelsScroll = new QScrollArea(controlPanel);
		panelsScroll->setWidgetResizable(true);
		panelsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
		panelsScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		panelsScroll->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		
		panelsArea = new QWidget(panelsScroll);
		panelsArea->setStyleSheet("background: transparent;");
		panelsArea->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsArea->setAutoFillBackground(false);
		
		panelsAreaLayout = new QVBoxLayout(panelsArea);  // vertical on desktop too
		panelsAreaLayout->setContentsMargins(8, 0, 8, 8);
		panelsAreaLayout->setSpacing(8);
		panelsAreaLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		
		panelsScroll->setWidget(panelsArea);
#endif



		// Container style helper

		auto containerStyle = QStringLiteral(

			"background: rgba(0,0,0,0.6); border: 1px solid rgba(79,170,255,0.25); border-radius: 10px;");



		// --- Queue Container ---

		auto *queueContainer = new QWidget(panelsArea);

		queueContainer->setStyleSheet(containerStyle);

		auto *queueContainerLayout = new QHBoxLayout(queueContainer);
#ifdef Q_OS_ANDROID
		queueContainerLayout->setContentsMargins(8, 6, 8, 6);
#else
		queueContainerLayout->setContentsMargins(12, 8, 12, 8);
#endif

		queueContainerLayout->setSpacing(10);



		auto *queueList = new QListWidget(queueContainer);

		queueList->setStyleSheet(QStringLiteral(

			"QListWidget { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); border-radius: 6px; color: #cfe3ff; }"

			"QListWidget::item { padding: 4px 8px; border-radius: 4px; font-size: 11px; }"

			"QListWidget::item:selected { background: rgba(79,170,255,0.25); }"

			"QListWidget::item:hover:!selected { background: rgba(255,255,255,0.05); }"));

		queueList->setMaximumHeight(55);
#ifdef Q_OS_ANDROID
		queueList->setMinimumWidth(0);
#else
		queueList->setMinimumWidth(200);
#endif



		auto *queueStatusLabel = new QLabel(queueContainer);

		queueStatusLabel->setStyleSheet(QStringLiteral("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }"));

		queueStatusLabel->setText("Queue empty");

		queueContainerLayout->addWidget(queueList, 1);

		queueContainerLayout->addWidget(queueStatusLabel);

		queueContainer->hide();



		// --- Console Container ---

		auto *consoleContainer = new QWidget(panelsArea);

		consoleContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *consoleContainerLayout = new QVBoxLayout(consoleContainer);
		consoleContainerLayout->setContentsMargins(8, 6, 8, 6);
		consoleContainerLayout->setSpacing(4);
#else
		auto *consoleContainerLayout = new QHBoxLayout(consoleContainer);

		consoleContainerLayout->setContentsMargins(12, 8, 12, 8);

		consoleContainerLayout->setSpacing(8);
#endif



		auto *consoleOutput = new QPlainTextEdit(consoleContainer);

		consoleOutput->setReadOnly(true);
#ifdef Q_OS_ANDROID
		consoleOutput->setMinimumHeight(130);
		consoleOutput->setMaximumHeight(220);
		consoleOutput->setMinimumWidth(0);
#else
		consoleOutput->setMaximumHeight(55);

		consoleOutput->setMinimumWidth(250);
#endif

		consoleOutput->setStyleSheet(QStringLiteral(

			"QPlainTextEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 11px; padding: 4px; }"));



			auto updateConsole = [this, consoleOutput]() {

			if (grblConsoleLogMini_) {

				QString text = grblConsoleLogMini_->toPlainText();

				QStringList lines = text.split('\n');

				if (lines.size() > 120) lines = lines.mid(lines.size() - 120);

				consoleOutput->setPlainText(lines.join('\n'));

				consoleOutput->verticalScrollBar()->setValue(consoleOutput->verticalScrollBar()->maximum());

			}

		};

		auto *consoleUpdateTimer = new QTimer(&dlg);

		consoleUpdateTimer->setInterval(500);

		connect(consoleUpdateTimer, &QTimer::timeout, &dlg, updateConsole);

		consoleUpdateTimer->start();



		auto *consoleInputCol = new QVBoxLayout();

		consoleInputCol->setSpacing(4);

		auto *consoleInput = new QLineEdit(consoleContainer);

		consoleInput->setPlaceholderText("GRBL command...");

		consoleInput->setFixedHeight(28);
#ifdef Q_OS_ANDROID
		consoleInput->setMinimumWidth(0);
#else
		consoleInput->setMinimumWidth(150);
#endif

		consoleInput->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 11px; }"

			"QLineEdit:focus { border-color: rgba(79,170,255,0.5); }"));

		auto *sendCmdBtn = new QPushButton("Send", consoleContainer);

		sendCmdBtn->setFixedHeight(28);

		sendCmdBtn->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(sendCmdBtn, &QPushButton::clicked, this, [this, consoleInput]() {

			QString cmd = consoleInput->text().trimmed();

			if (!cmd.isEmpty()) { grbl_.sendImmediateLine(cmd); consoleInput->clear(); }

		});

		connect(consoleInput, &QLineEdit::returnPressed, sendCmdBtn, &QPushButton::click);

		consoleInputCol->addWidget(consoleInput);

		consoleInputCol->addWidget(sendCmdBtn);

		consoleContainerLayout->addWidget(consoleOutput, 1);

		consoleContainerLayout->addLayout(consoleInputCol);

		consoleContainer->hide();



		QLineEdit *wifiHostTab = nullptr;

		QSpinBox *wifiPortTab = nullptr;



		const bool useJogOverlay = true;

		// --- Jogging Container ---

		auto *jogContainer = new QWidget(panelsArea);

		jogContainer->setStyleSheet(containerStyle);
	jogContainer->setMinimumHeight(220);
	jogContainer->setStyleSheet(containerStyle);
	jogContainer->setMinimumHeight(220);
	auto *jogOuterLayout = new QVBoxLayout(jogContainer);
	jogOuterLayout->setContentsMargins(10, 8, 10, 8);
	jogOuterLayout->setSpacing(8);
	auto *jogContainerLayout = new QHBoxLayout();  // for settings row
	jogContainerLayout->setContentsMargins(0, 0, 0, 0);

	auto *jogSettingsRow = new QHBoxLayout();

	jogSettingsRow->setSpacing(6);

	auto *stepLabel = new QLabel("Step:", jogContainer);

		stepLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		jogSettingsRow->addWidget(stepLabel);

		auto *jogStepCombo = new QComboBox(jogContainer);

		jogStepCombo->setFixedHeight(26);

		jogStepCombo->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));

		jogStepCombo->addItem("0.1 mm", 0.1);

		jogStepCombo->addItem("1 mm", 1.0);

		jogStepCombo->addItem("10 mm", 10.0);

		jogStepCombo->addItem("50 mm", 50.0);

		jogStepCombo->setCurrentIndex(2);

		jogSettingsRow->addWidget(jogStepCombo);

		jogSettingsRow->addSpacing(10);

		auto *speedLabel = new QLabel("Speed:", jogContainer);

		speedLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		jogSettingsRow->addWidget(speedLabel);

		auto *jogSpeedSpin = new QSpinBox(jogContainer);

		jogSpeedSpin->setRange(100, 10000);

		jogSpeedSpin->setValue(2000);

		jogSpeedSpin->setSuffix(" mm/min");

		jogSpeedSpin->setFixedHeight(26);

		jogSpeedSpin->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));

		jogSettingsRow->addWidget(jogSpeedSpin);

		// No manual checkbox - jogging automatically uses the active controller's protocol

		jogContainerLayout->addLayout(jogSettingsRow);

	// D-pad layout: settings row on top, arrow grid below, Z buttons to the right
	auto *jogSettingsWidget = new QWidget(jogContainer);
	jogSettingsWidget->setLayout(jogContainerLayout); // settings row inside
	jogOuterLayout->addWidget(jogSettingsWidget);


	auto makeJogBtn = [&](const QString &arrow, const QString &tooltip) {
		auto *btn = new QPushButton(arrow, jogContainer);
		btn->setFixedSize(48, 48);

			btn->setToolTip(tooltip);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

				"border-radius: 8px; color: #7dd3fc; font-size: 18px; font-weight: bold; }"

				"QPushButton:hover { background: rgba(79,170,255,0.35); border-color: rgba(79,170,255,0.6); }"

				"QPushButton:pressed { background: rgba(79,170,255,0.5); }"));

			return btn;

		};



		auto *jogXMinus = makeJogBtn("◀", "X−");

		auto *jogXPlus = makeJogBtn("▶", "X+");

		auto *jogYMinus = makeJogBtn("▼", "Y−");

		auto *jogYPlus = makeJogBtn("▲", "Y+");

		auto *jogZMinus = makeJogBtn("−", "Z−");

		auto *jogZPlus = makeJogBtn("+", "Z+");

		auto *jogHome = new QPushButton("⌂", jogContainer);
		jogHome->setFixedSize(48, 48);

		jogHome->setToolTip("Go to origin (0,0)");

		jogHome->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(57,211,83,0.25); border: 1px solid rgba(57,211,83,0.5); "

			"border-radius: 8px; color: #79f0b0; font-size: 18px; font-weight: bold; }"

			"QPushButton:hover { background: rgba(57,211,83,0.4); }"

			"QPushButton:pressed { background: rgba(57,211,83,0.55); }"));



		// D-pad cross layout:   [▲]
		//                  [◀] [⌂] [▶]     Z: [−] [+]
		//                       [▼]
		auto *jogBtnArea = new QHBoxLayout();
		jogBtnArea->setSpacing(12);
		jogBtnArea->setAlignment(Qt::AlignHCenter);

		auto *dpadGrid = new QGridLayout();
		dpadGrid->setSpacing(4);
		dpadGrid->addWidget(jogYPlus, 0, 1, Qt::AlignCenter);   // ▲ top
		dpadGrid->addWidget(jogXMinus, 1, 0, Qt::AlignCenter);  // ◀ left
		dpadGrid->addWidget(jogHome, 1, 1, Qt::AlignCenter);    // ⌂ center
		dpadGrid->addWidget(jogXPlus, 1, 2, Qt::AlignCenter);   // ▶ right
		dpadGrid->addWidget(jogYMinus, 2, 1, Qt::AlignCenter);  // ▼ bottom
		jogBtnArea->addLayout(dpadGrid);

		auto *zCol = new QVBoxLayout();
		zCol->setSpacing(4);
		auto *zLabel = new QLabel("Z:", jogContainer);
		zLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 12px; background: transparent; }");
		zLabel->setAlignment(Qt::AlignCenter);
		zCol->addWidget(zLabel);
		zCol->addWidget(jogZPlus);
		zCol->addWidget(jogZMinus);
		jogBtnArea->addLayout(zCol);
		jogBtnArea->addStretch(1);
		jogOuterLayout->addLayout(jogBtnArea);


		if (grblJogStepCombo_) {

			connect(jogStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, jogStepCombo]() {

				if (grblJogStepCombo_) {

					int idx = jogStepCombo->currentIndex();

					if (idx >= 0 && idx < grblJogStepCombo_->count()) grblJogStepCombo_->setCurrentIndex(idx);

				}

			});

		}

		if (grblJogFeedSpin_) {

			connect(jogSpeedSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

				if (grblJogFeedSpin_) grblJogFeedSpin_->setValue(val);

			});

		}



		// Helper for xTool Wi-Fi commands (only used when active machine prefers Wi-Fi)
		auto sendXtoolWifiCmd = [this, &wifiHostTab, &wifiPortTab](const QString &cmd, int timeoutMs, QString *errOut) -> bool {
			const QString host = wifiHostTab ? wifiHostTab->text().trimmed() : xtoolWifiHost_.trimmed();
			const int port = std::clamp(wifiPortTab ? wifiPortTab->value() : xtoolWifiPort_, 1, 65535);

			if (host.isEmpty()) {
				if (errOut) *errOut = "Missing xTool Wi-Fi host";
				return false;
			}

			const QUrl base(QStringLiteral("http://%1:%2").arg(host).arg(port));
			const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
			const QByteArray r = network_helpers::httpPostPlain(base.resolved(QUrl(QStringLiteral("/cmd"))), payload, timeoutMs, errOut);
			return !r.isEmpty() || (errOut && errOut->isEmpty());
		};



		auto doJog = [this, jogStepCombo, jogSpeedSpin, sendXtoolWifiCmd](const QString &axis, int dir) {
			const double step = jogStepCombo->currentData().toDouble();
			const int feed = jogSpeedSpin->value();
			auto fmt = [](double v) { return QString::number(v, 'f', 3); };

			// Automatically route to the active controller based on machine profile
			const SendMethod method = activeMachinePreferredSendMethod();
			
			if (method == SendMethod::XtoolWifi) {
				// Use xTool Wi-Fi HTTP API for jogging
				QString err;
				const QString delta = fmt(step * dir);
				const QString moveCmd = QStringLiteral("G0 %1%2").arg(axis).arg(delta);

				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				err.clear();

				if (!sendXtoolWifiCmd(QStringLiteral("G91"), 3000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 5000);
					return;
				}

				err.clear();
				if (!sendXtoolWifiCmd(QStringLiteral("G21"), 3000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 5000);
					return;
				}

				err.clear();
				if (!sendXtoolWifiCmd(moveCmd, 4000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 5000);
					return;
				}

				err.clear();
				(void)sendXtoolWifiCmd(QStringLiteral("G90"), 3000, &err);
				return;
			}

			// Try active controller's jog method
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->hasCapability(laserapp::ControllerCap::Jogging)) {
						// Convert axis string to delta values
						double dx = 0, dy = 0, dz = 0;
						const double delta = step * dir;
						if (axis == "X") dx = delta;
						else if (axis == "Y") dy = delta;
						else if (axis == "Z") dz = delta;
						
						if (ctrl->jog(dx, dy, dz, static_cast<double>(feed))) {
							// Success
							return;
						}
					}
				}
			}

			// Fallback to GRBL serial for jogging
			const QString cmd = QStringLiteral("$J=G91 G21 %1%2 F%3").arg(axis).arg(fmt(step * dir)).arg(feed);
			grbl_.sendImmediateLine(cmd);
		};

		connect(jogXPlus, &QPushButton::clicked, this, [doJog]() { doJog("X", 1); });

		connect(jogXMinus, &QPushButton::clicked, this, [doJog]() { doJog("X", -1); });

		connect(jogYPlus, &QPushButton::clicked, this, [doJog]() { doJog("Y", 1); });

		connect(jogYMinus, &QPushButton::clicked, this, [doJog]() { doJog("Y", -1); });

		connect(jogZPlus, &QPushButton::clicked, this, [doJog]() { doJog("Z", 1); });

		connect(jogZMinus, &QPushButton::clicked, this, [doJog]() { doJog("Z", -1); });

		connect(jogHome, &QPushButton::clicked, this, [this, sendXtoolWifiCmd]() {
			// Automatically route to the active controller based on machine profile
			const SendMethod method = activeMachinePreferredSendMethod();
			
			if (method == SendMethod::XtoolWifi) {
				// Use xTool Wi-Fi HTTP API for homing
				QString err;
				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				err.clear();

				if (!sendXtoolWifiCmd(QStringLiteral("$H"), 60000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi home failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 5000);
					return;
				}

				err.clear();
				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				return;
			}

			// Try active controller's home method
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->home()) {
						statusBar()->showMessage(QString("%1: Homing...").arg(ctrl->displayName()), 5000);
						return;
					}
				}
			}

			// Fallback to GRBL serial
			grbl_.sendImmediateLine(QStringLiteral("$H"));
		});

		jogContainer->hide();



		// --- G-code Container ---

		auto *gcodeContainer = new QWidget(panelsArea);

		gcodeContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *gcodeContainerLayout = new QVBoxLayout(gcodeContainer);
		gcodeContainerLayout->setContentsMargins(8, 6, 8, 6);
		gcodeContainerLayout->setSpacing(4);
#else
		auto *gcodeContainerLayout = new QHBoxLayout(gcodeContainer);

		gcodeContainerLayout->setContentsMargins(12, 8, 12, 8);

		gcodeContainerLayout->setSpacing(10);
#endif



		auto *gcodeInfoLabel = new QLabel(gcodeContainer);

		gcodeInfoLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		gcodeInfoLabel->setText("G-code preview");

		auto *gcodeTabEdit = new QPlainTextEdit(gcodeContainer);

		gcodeTabEdit->setReadOnly(true);
#ifdef Q_OS_ANDROID
		gcodeTabEdit->setMinimumHeight(140);
		gcodeTabEdit->setMaximumHeight(220);
		gcodeTabEdit->setMinimumWidth(0);
#else
		gcodeTabEdit->setMaximumHeight(55);

		gcodeTabEdit->setMinimumWidth(300);
#endif

		gcodeTabEdit->setStyleSheet(QStringLiteral(

			"QPlainTextEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 11px; padding: 4px; }"));

		auto updateGcodeTabEdit = [gcodeTabEdit, gcodeInfoLabel, &gcodeActive]() {

			if (!gcodeActive.isEmpty()) {

				QStringList lines = gcodeActive.split('\n');

				int lineCount = lines.size();

				if (lineCount > 60) {

					lines = lines.mid(0, 24) + QStringList{"...", QString("(%1 lines total)").arg(lineCount), "..."} + lines.mid(lineCount - 18);

				}

				gcodeTabEdit->setPlainText(lines.join('\n'));

				gcodeInfoLabel->setText(QString("%1 lines").arg(lineCount));

			} else {

				gcodeTabEdit->setPlainText("G-code will appear here...");

				gcodeInfoLabel->setText("Waiting for G-code");

			}

		};

		auto *gcodeUpdateTimer = new QTimer(&dlg);

		gcodeUpdateTimer->setInterval(1000);

		connect(gcodeUpdateTimer, &QTimer::timeout, &dlg, updateGcodeTabEdit);

		gcodeUpdateTimer->start();

		updateGcodeTabEdit();

		gcodeContainerLayout->addWidget(gcodeInfoLabel);

		gcodeContainerLayout->addWidget(gcodeTabEdit, 1);

		gcodeContainer->hide();



		// --- Connection Container ---
#ifdef Q_OS_ANDROID
		// On Android: vertical layout — serial row on top, WiFi row below
		auto *connContainer = new QWidget(panelsArea);
		connContainer->setStyleSheet(containerStyle);
		auto *connOuterLayout = new QVBoxLayout(connContainer);
		connOuterLayout->setContentsMargins(10, 6, 10, 6);
		connOuterLayout->setSpacing(6);
		auto *connSerialRow = new QWidget(connContainer);
		auto *connContainerLayout = new QHBoxLayout(connSerialRow);
		connContainerLayout->setContentsMargins(0, 0, 0, 0);
		connContainerLayout->setSpacing(6);
		auto *connPanel = connContainer;  // outer widget for show/hide/toggle
#else
		auto *connContainer = new QWidget(panelsArea);

		connContainer->setStyleSheet(containerStyle);

		auto *connContainerLayout = new QHBoxLayout(connContainer);

		connContainerLayout->setContentsMargins(12, 8, 12, 8);

		connContainerLayout->setSpacing(10);
		auto *connPanel = connContainer;  // outer widget for show/hide/toggle
#endif



		auto *connLabel = new QLabel("Port:", connContainer);

		connLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		connContainerLayout->addWidget(connLabel);



		auto *portComboTab = new QComboBox(connContainer);

		portComboTab->setFixedHeight(28);

		portComboTab->setMinimumWidth(120);

		portComboTab->setEditable(true);

		portComboTab->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; color: #e6f0ff; }"));

		if (grblPortCombo_) {

			for (int i = 0; i < grblPortCombo_->count(); ++i) portComboTab->addItem(grblPortCombo_->itemText(i));

			portComboTab->setCurrentText(grblPortCombo_->currentText());

			connect(portComboTab, &QComboBox::currentTextChanged, grblPortCombo_, &QComboBox::setCurrentText);

			connect(grblPortCombo_, &QComboBox::currentTextChanged, portComboTab, &QComboBox::setCurrentText);

		}

		connContainerLayout->addWidget(portComboTab);



		auto *baudLabel = new QLabel("Baud:", connContainer);

		baudLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		connContainerLayout->addWidget(baudLabel);



		auto *baudComboTab = new QComboBox(connContainer);

		baudComboTab->setFixedHeight(28);

		baudComboTab->setMinimumWidth(90);

		baudComboTab->setStyleSheet(portComboTab->styleSheet());

		baudComboTab->addItems({"9600", "19200", "38400", "57600", "115200", "230400", "250000"});

		baudComboTab->setCurrentText("115200");

		if (grblBaudCombo_) {

			baudComboTab->setCurrentText(grblBaudCombo_->currentText());

			connect(baudComboTab, &QComboBox::currentTextChanged, grblBaudCombo_, &QComboBox::setCurrentText);

			connect(grblBaudCombo_, &QComboBox::currentTextChanged, baudComboTab, &QComboBox::setCurrentText);

		}

		connContainerLayout->addWidget(baudComboTab);



		auto *connectBtnTab = new QPushButton("Connect", connContainer);

		connectBtnTab->setFixedHeight(28);

		connectBtnTab->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 16px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(connectBtnTab, &QPushButton::clicked, this, [this]() { if (grblConnectButton_) grblConnectButton_->click(); });



		auto *disconnectBtnTab = new QPushButton("Disconnect", connContainer);

		disconnectBtnTab->setFixedHeight(28);

		disconnectBtnTab->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(255,100,100,0.15); border: 1px solid rgba(255,100,100,0.3); "

			"border-radius: 5px; padding: 4px 16px; color: #ff9a9a; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(255,100,100,0.25); color: #ffb8b8; }"));

		connect(disconnectBtnTab, &QPushButton::clicked, this, [this]() { if (grblDisconnectButton_) grblDisconnectButton_->click(); });



		auto *connStatusDisplay = new QLabel(connContainer);

		connStatusDisplay->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto updateConnStatusDisplay = [this, connStatusDisplay, connectBtnTab, disconnectBtnTab]() {

			bool conn = grbl_.isConnected();

			connStatusDisplay->setText(conn ? "● Connected" : "○ Disconnected");

			connStatusDisplay->setStyleSheet(conn

				? "QLabel { color: #81c784; font-size: 11px; background: transparent; }"

				: "QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			connectBtnTab->setVisible(!conn);

			disconnectBtnTab->setVisible(conn);

		};

		updateConnStatusDisplay();

		auto *connStatusDisplayTimer = new QTimer(&dlg);

		connStatusDisplayTimer->setInterval(500);

		connect(connStatusDisplayTimer, &QTimer::timeout, &dlg, updateConnStatusDisplay);

		connStatusDisplayTimer->start();



		connContainerLayout->addWidget(connectBtnTab);

		connContainerLayout->addWidget(disconnectBtnTab);

		connContainerLayout->addWidget(connStatusDisplay);

#ifdef Q_OS_ANDROID
		// On Android: serial row done, start WiFi row below
		connOuterLayout->addWidget(connSerialRow);
		auto *connWifiRow = new QWidget(connContainer);
		auto *connWifiLayout = new QHBoxLayout(connWifiRow);
		connWifiLayout->setContentsMargins(0, 0, 0, 0);
		connWifiLayout->setSpacing(6);
#else
		auto *connSep = new QFrame(connContainer);

		connSep->setFrameShape(QFrame::VLine);

		connSep->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

		connSep->setFixedWidth(1);

		connContainerLayout->addWidget(connSep);
#endif

		auto *wifiLabel = new QLabel(QStringLiteral("xTool Wi‑Fi:"), connContainer);

		wifiLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiLabel);
#else
		connContainerLayout->addWidget(wifiLabel);
#endif



		wifiHostTab = new QLineEdit(connContainer);

		wifiHostTab->setFixedHeight(28);

		wifiHostTab->setMinimumWidth(120);

		wifiHostTab->setPlaceholderText(QStringLiteral("192.168.0.80"));

		wifiHostTab->setText(xtoolWifiHost_);

		wifiHostTab->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"));
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiHostTab);
#else
		connContainerLayout->addWidget(wifiHostTab);
#endif



		wifiPortTab = new QSpinBox(connContainer);

		wifiPortTab->setFixedHeight(28);

		wifiPortTab->setRange(1, 65535);

		wifiPortTab->setValue(std::clamp(xtoolWifiPort_, 1, 65535));

		wifiPortTab->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiPortTab);
#else
		connContainerLayout->addWidget(wifiPortTab);
#endif



		auto updateWifiSettings = [this, wifiHostTab, wifiPortTab]() {

			xtoolWifiHost_ = wifiHostTab->text().trimmed();
			xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

			xtoolWifiPort_ = std::clamp(wifiPortTab->value(), 1, 65535);

			saveMachineType();

			pollXtoolWifiProgress();

		};

		connect(wifiHostTab, &QLineEdit::editingFinished, &dlg, updateWifiSettings);

		connect(wifiPortTab, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [updateWifiSettings](int) {

			updateWifiSettings();

		});



		auto *wifiTestBtn = new QPushButton(QStringLiteral("Test"), connContainer);

		wifiTestBtn->setFixedHeight(28);

		wifiTestBtn->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(wifiTestBtn, &QPushButton::clicked, &dlg, [this, wifiHostTab, wifiPortTab, updateWifiSettings]() {

			updateWifiSettings();

			const QString host = wifiHostTab->text().trimmed();

			const int port = std::clamp(wifiPortTab->value(), 1, 65535);

			if (host.isEmpty()) {

				QMessageBox::information(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Missing host. Enter the device IP first."));

				return;

			}

			QString err;

			const QUrl url(QStringLiteral("http://%1:%2/progress").arg(host).arg(port));

			const QByteArray r = network_helpers::httpGet(url, 2000, &err);

			if (r.isEmpty()) {

				QMessageBox::warning(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Test failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err));

				return;

			}

			QMessageBox::information(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Connection OK."));

		});
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiTestBtn);
		connOuterLayout->addWidget(connWifiRow);
#else
		connContainerLayout->addWidget(wifiTestBtn);
#endif
		connPanel->hide();

		// --- Machine Container ---

		auto *machineContainer = new QWidget(panelsArea);

		machineContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *machineContainerLayout = new QVBoxLayout(machineContainer);
		machineContainerLayout->setContentsMargins(8, 6, 8, 6);
		machineContainerLayout->setSpacing(6);
#else
		auto *machineContainerLayout = new QHBoxLayout(machineContainer);

		machineContainerLayout->setContentsMargins(12, 8, 12, 8);

		machineContainerLayout->setSpacing(10);
#endif

		auto *machineList = new QListWidget(machineContainer);

		machineList->setSelectionMode(QAbstractItemView::SingleSelection);
#ifdef Q_OS_ANDROID
		machineList->setMinimumWidth(0);
		machineList->setMaximumHeight(70);
#else
		machineList->setMinimumWidth(220);

		machineList->setMaximumHeight(110);
#endif

		machineList->setStyleSheet(QStringLiteral(

			"QListWidget { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #cfe3ff; }"

			"QListWidget::item { padding: 4px 8px; border-radius: 4px; font-size: 11px; }"

			"QListWidget::item:selected { background: rgba(79,170,255,0.25); }"));

		machineContainerLayout->addWidget(machineList);



		auto *machineDetails = new QWidget(machineContainer);

		auto *machineDetailsLayout = new QVBoxLayout(machineDetails);

		machineDetailsLayout->setContentsMargins(0, 0, 0, 0);

		machineDetailsLayout->setSpacing(6);



		auto *machineActiveRow = new QHBoxLayout();

		auto *machineActiveLabel = new QLabel(QStringLiteral("Active:"), machineDetails);

		machineActiveLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineActiveValue = new QLabel(machineDetails);

		machineActiveValue->setStyleSheet("QLabel { color: #e6f0ff; font-size: 11px; background: transparent; }");

		machineActiveRow->addWidget(machineActiveLabel);

		machineActiveRow->addWidget(machineActiveValue, 1);

		machineDetailsLayout->addLayout(machineActiveRow);



		auto *machineGrid = new QGridLayout();

		machineGrid->setContentsMargins(0, 0, 0, 0);

		machineGrid->setSpacing(6);



		auto *machineConnLabel = new QLabel(QStringLiteral("Connection"), machineDetails);

		machineConnLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineConnType = new QComboBox(machineDetails);

		machineConnType->setFixedHeight(26);

		machineConnType->addItem(QStringLiteral("Auto"), QStringLiteral("auto"));

		machineConnType->addItem(QStringLiteral("USB (GRBL)"), QStringLiteral("usb"));

		machineConnType->addItem(QStringLiteral("xTool Wi‑Fi"), QStringLiteral("wifi"));

		machineConnType->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));

		machineGrid->addWidget(machineConnLabel, 0, 0);

		machineGrid->addWidget(machineConnType, 0, 1);



		auto *machineSerialLabel = new QLabel(QStringLiteral("Serial"), machineDetails);

		machineSerialLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineSerialCombo = new QComboBox(machineDetails);

		machineSerialCombo->setEditable(true);

		machineSerialCombo->setFixedHeight(26);

#ifdef Q_OS_ANDROID
		machineSerialCombo->setMinimumWidth(0);
		machineSerialCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
#else
		machineSerialCombo->setMinimumWidth(140);
#endif

		machineSerialCombo->setStyleSheet(machineConnType->styleSheet());

		// Populate from system serial ports directly
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT && !defined(__ANDROID__)
		for (const auto &port : QSerialPortInfo::availablePorts()) {
			machineSerialCombo->addItem(port.portName());
		}
#endif
		// Also include any custom entries from the main port combo
		if (grblPortCombo_) {
			for (int i = 0; i < grblPortCombo_->count(); ++i) {
				const QString item = grblPortCombo_->itemText(i);
				if (machineSerialCombo->findText(item) < 0) {
					machineSerialCombo->addItem(item);
				}
			}
		}

		machineGrid->addWidget(machineSerialLabel, 1, 0);

		machineGrid->addWidget(machineSerialCombo, 1, 1);



		auto *machineWifiHostLabel = new QLabel(QStringLiteral("Wi‑Fi host"), machineDetails);

		machineWifiHostLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineWifiHost = new QLineEdit(machineDetails);

		machineWifiHost->setPlaceholderText(QStringLiteral("192.168.0.80"));

		machineWifiHost->setFixedHeight(26);

		machineWifiHost->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"));

		machineGrid->addWidget(machineWifiHostLabel, 2, 0);

		machineGrid->addWidget(machineWifiHost, 2, 1);



		auto *machineWifiPortLabel = new QLabel(QStringLiteral("Wi‑Fi port"), machineDetails);

		machineWifiPortLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineWifiPort = new QSpinBox(machineDetails);

		machineWifiPort->setRange(1, 65535);

		machineWifiPort->setFixedHeight(26);

		machineWifiPort->setValue(8080);

		machineWifiPort->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));

		machineGrid->addWidget(machineWifiPortLabel, 3, 0);

		machineGrid->addWidget(machineWifiPort, 3, 1);



		machineDetailsLayout->addLayout(machineGrid);



		auto *machineBtnRow = new QHBoxLayout();

		auto *machineSaveBtn = new QPushButton(QStringLiteral("Save"), machineDetails);

		auto *machineConnectBtn = new QPushButton(QStringLiteral("Connect"), machineDetails);

		auto *machineDisconnectBtn = new QPushButton(QStringLiteral("Disconnect"), machineDetails);

		auto *machineNewBtn = new QPushButton(QStringLiteral("New…"), machineDetails);

		auto *machineEditBtn = new QPushButton(QStringLiteral("Edit Profiles…"), machineDetails);

		for (auto *btn : {machineSaveBtn, machineConnectBtn, machineDisconnectBtn, machineNewBtn, machineEditBtn}) {

			btn->setFixedHeight(28);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

				"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

				"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		}

		machineBtnRow->addWidget(machineSaveBtn);

		machineBtnRow->addWidget(machineConnectBtn);

		machineBtnRow->addWidget(machineDisconnectBtn);

		machineBtnRow->addWidget(machineNewBtn);

		machineBtnRow->addWidget(machineEditBtn);

		machineBtnRow->addStretch(1);

		machineDetailsLayout->addLayout(machineBtnRow);



		machineContainerLayout->addWidget(machineDetails, 1);



		auto updateMachineActiveLabel = [this, machineActiveValue]() {

			const QString profile = ProfilesManager::instance().activeMachineName();

			const QString type = machineTypeDisplayName(machineType_);

			machineActiveValue->setText(profile.trimmed().isEmpty() ? type : QStringLiteral("%1 (%2)").arg(profile, type));

		};



		auto loadMachineDetails = [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, updateMachineActiveLabel]() {

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			const auto mp = ProfilesManager::instance().machineByName(name);

			const bool hasMachine = !mp.name.trimmed().isEmpty();

			machineConnType->setEnabled(hasMachine);

			machineSerialCombo->setEnabled(hasMachine);

			machineWifiHost->setEnabled(hasMachine);

			machineWifiPort->setEnabled(hasMachine);

			if (!hasMachine) {

				updateMachineActiveLabel();

				return;

			}

			const QJsonObject ex = mp.extras;

			const QString connType = ex.value(QStringLiteral("connectionType")).toString(QStringLiteral("auto")).trimmed().toLower();

			const int connIdx = machineConnType->findData(connType);

			machineConnType->setCurrentIndex(connIdx >= 0 ? connIdx : 0);

			machineSerialCombo->setCurrentText(mp.serialPort);

			machineWifiHost->setText(ex.value(QStringLiteral("wifiHost")).toString().trimmed());

			machineWifiPort->setValue(std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535));

			updateMachineActiveLabel();

		};



		auto refreshMachineList = [this, machineList, loadMachineDetails, updateMachineActiveLabel]() {

			const QString keep = machineList->currentItem() ? machineList->currentItem()->data(Qt::UserRole).toString() : QString();

			machineList->clear();

			QVector<ProfilesManager::MachineProfile> machines = ProfilesManager::instance().machines();

			std::sort(machines.begin(), machines.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			const QString active = ProfilesManager::instance().activeMachineName();

			int selectRow = -1;

			for (int i = 0; i < machines.size(); ++i) {

				const auto &mp = machines[i];

				if (mp.name.trimmed().isEmpty()) continue;

				auto *item = new QListWidgetItem(mp.name, machineList);

				item->setData(Qt::UserRole, mp.name);

				if (mp.name == active) {

					const bool grblOk = grbl_.isConnected();

					const bool wifiOk = xtoolWifiStatusLabel_ && xtoolWifiStatusLabel_->isVisible()

						&& !xtoolWifiStatusLabel_->text().contains(QStringLiteral("offline"), Qt::CaseInsensitive);

					if (grblOk || wifiOk) {

						item->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

					} else {

						item->setIcon(neonIcon(QStyle::SP_MessageBoxWarning));

					}

				}

				if (!keep.isEmpty() && mp.name == keep) selectRow = machineList->count() - 1;

				if (keep.isEmpty() && selectRow < 0 && mp.name == active) selectRow = machineList->count() - 1;

			}

			if (machineList->count() > 0) {

				if (selectRow < 0) selectRow = 0;

				machineList->setCurrentRow(selectRow);

			}

			updateMachineActiveLabel();

			loadMachineDetails();

		};



		auto saveMachineEdits = [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, refreshMachineList]() -> bool {

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			if (name.trimmed().isEmpty()) return false;

			auto mp = ProfilesManager::instance().machineByName(name);

			if (mp.name.trimmed().isEmpty()) return false;

			mp.serialPort = machineSerialCombo->currentText().trimmed();

			QJsonObject ex = mp.extras;

			ex.insert(QStringLiteral("connectionType"), machineConnType->currentData().toString());

			ex.insert(QStringLiteral("wifiHost"), machineWifiHost->text().trimmed());

			ex.insert(QStringLiteral("wifiPort"), machineWifiPort->value());

			mp.extras = ex;

			if (!ProfilesManager::instance().updateMachine(name, mp)) {

				QMessageBox::warning(this, QStringLiteral("Machine Profiles"), QStringLiteral("Failed to update machine profile."));

				return false;

			}

			refreshMachineList();

			return true;

		};



		connect(machineList, &QListWidget::currentRowChanged, &dlg, [loadMachineDetails](int) {

			loadMachineDetails();

		});

		connect(machineSaveBtn, &QPushButton::clicked, &dlg, [saveMachineEdits]() {

			saveMachineEdits();

		});

		connect(machineEditBtn, &QPushButton::clicked, this, [this]() {
			if (compartmentManager_ && machineManagerCompartment_) {
				compartmentManager_->setCompartmentVisible("MachineManager", true);
				machineManagerCompartment_->raise();
				return;
			}
			if (selectMachineAction_) selectMachineAction_->trigger();
		});

		connect(machineNewBtn, &QPushButton::clicked, this, [this]() {
			if (compartmentManager_ && machineManagerCompartment_) {
				compartmentManager_->setCompartmentVisible("MachineManager", true);
				machineManagerCompartment_->raise();
				return;
			}
			if (selectMachineAction_) selectMachineAction_->trigger();
		});

		connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, &dlg, [refreshMachineList]() {

			refreshMachineList();

		});



		connect(machineConnectBtn, &QPushButton::clicked, &dlg, [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, saveMachineEdits, refreshMachineList, &wifiHostTab, &wifiPortTab]() {

			if (!saveMachineEdits()) return;

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			if (name.trimmed().isEmpty()) return;

			applyMachineProfileToCurrentSettings(name);

			refreshMachineList();

			const QString connType = machineConnType->currentData().toString();

			const QString serial = machineSerialCombo->currentText().trimmed();

			const QString wifiHost = machineWifiHost->text().trimmed();

			const int wifiPort = std::clamp(machineWifiPort->value(), 1, 65535);

			const bool wantUsb = (connType == QStringLiteral("usb")) || (connType == QStringLiteral("auto") && !serial.isEmpty());

			const bool wantWifi = (connType == QStringLiteral("wifi")) || (connType == QStringLiteral("auto") && !wifiHost.isEmpty());

			if (wantUsb && grblPortCombo_) {

				grblPortCombo_->setCurrentText(serial);

				if (grblConnectButton_) grblConnectButton_->click();

			}

			if (wantWifi) {

				xtoolWifiHost_ = wifiHost;
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

				xtoolWifiPort_ = wifiPort;

				saveMachineType();

				if (wifiHostTab) wifiHostTab->setText(xtoolWifiHost_);

				if (wifiPortTab) wifiPortTab->setValue(xtoolWifiPort_);

				QString err;

				const QUrl url(QStringLiteral("http://%1:%2/progress").arg(xtoolWifiHost_).arg(xtoolWifiPort_));

				const QByteArray r = network_helpers::httpGet(url, 2000, &err);

				if (r.isEmpty()) {

					xtoolWifiConnected_ = false;
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi connect failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 3000);

				} else {

					xtoolWifiConnected_ = true;
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi connected."), 2000);

				}

				updateMachineManagerConnectionStatus();
				updateMachineStatus();
				probeXtoolWifiConnection();

			}

		});

		connect(machineDisconnectBtn, &QPushButton::clicked, &dlg, [this, machineConnType]() {

			const QString connType = machineConnType->currentData().toString();

			if (connType == QStringLiteral("usb") || connType == QStringLiteral("auto")) {

				if (grblDisconnectButton_) grblDisconnectButton_->click();

			}

			if (connType == QStringLiteral("wifi") || connType == QStringLiteral("auto")) {

				statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi disconnected (stateless)."), 2000);

				pollXtoolWifiProgress();

			}

		});



		refreshMachineList();

		updateMachineActiveLabel();

		auto *machineLabelTimer = new QTimer(&dlg);

		machineLabelTimer->setInterval(1000);

		connect(machineLabelTimer, &QTimer::timeout, &dlg, updateMachineActiveLabel);

		machineLabelTimer->start();



		machineContainer->hide();



		// --- Send Container ---

		auto *sendContainer = new QWidget(panelsArea);

		sendContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		sendContainer->setMinimumHeight(140);
		auto *sendContainerLayout = new QVBoxLayout(sendContainer);
		sendContainerLayout->setContentsMargins(6, 4, 6, 4);
		sendContainerLayout->setSpacing(6);
#else
		auto *sendContainerLayout = new QHBoxLayout(sendContainer);
		sendContainerLayout->setContentsMargins(12, 8, 12, 8);
		sendContainerLayout->setSpacing(10);
#endif



		auto *frameBtnTab = new QToolButton(sendContainer);

		frameBtnTab->setText(QStringLiteral("Frame"));

		frameBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		frameBtnTab->setToolTip(QStringLiteral("Frame the job boundary on the active machine"));

		frameBtnTab->setFixedHeight(32);

		frameBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.15); "

			"border-radius: 6px; padding: 4px 14px; color: #cfe3ff; font-size: 12px; }"

			"QToolButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.4); }"));

		connect(frameBtnTab, &QToolButton::clicked, this, [this]() {

			frameActiveMachine();

		});

		auto *frameOutlineBtnTab = new QToolButton(sendContainer);

		frameOutlineBtnTab->setText(QStringLiteral("Frame Outline"));

		frameOutlineBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		frameOutlineBtnTab->setToolTip(QStringLiteral("Frame the actual shape outlines/silhouettes"));

		frameOutlineBtnTab->setFixedHeight(32);

		frameOutlineBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.15); "

			"border-radius: 6px; padding: 4px 14px; color: #cfe3ff; font-size: 12px; }"

			"QToolButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.4); }"));

		connect(frameOutlineBtnTab, &QToolButton::clicked, this, [this]() {

			enqueueFrameOutline();

		});



		auto *sendMenuBtnTab = new QToolButton(sendContainer);

		sendMenuBtnTab->setText("Send ▾");

		sendMenuBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		sendMenuBtnTab->setPopupMode(QToolButton::MenuButtonPopup);

		sendMenuBtnTab->setFixedHeight(32);

		sendMenuBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(56,189,248,0.25); border: 1px solid rgba(56,189,248,0.5); "

			"border-radius: 6px; padding: 4px 18px; color: #7dd3fc; font-weight: 600; font-size: 12px; }"

			"QToolButton:hover { background: rgba(56,189,248,0.4); color: #e6f0ff; }"

			"QToolButton::menu-button { border: none; width: 20px; }"

			"QToolButton::menu-arrow { image: none; }"));



		auto *sendMenuTab = new QMenu(sendMenuBtnTab);

		sendMenuTab->setStyleSheet(

			"QMenu { background: #1a1f2a; border: 1px solid rgba(255,255,255,0.15); border-radius: 8px; padding: 4px; }"

			"QMenu::item { padding: 8px 16px; color: #e6f0ff; border-radius: 4px; }"

			"QMenu::item:selected { background: rgba(79,170,255,0.45); color: white; }");

		QAction *sendNowTab = sendMenuTab->addAction("Send");

		QAction *queueActionTab = sendMenuTab->addAction("Queue to GRBL");

		sendMenuTab->addSeparator();

		QAction *sendXtoolTab = sendMenuTab->addAction("Send to xTool Wi-Fi...");

		sendMenuTab->addSeparator();

		auto *wifiStartGroup = new QActionGroup(sendMenuTab);

		wifiStartGroup->setExclusive(true);

		QAction *wifiStartStream = sendMenuTab->addAction(QStringLiteral("Wi-Fi start: Stream (auto-start)"));

		wifiStartStream->setCheckable(true);

		QAction *wifiStartUploadOnly = sendMenuTab->addAction(QStringLiteral("Wi-Fi start: Upload only (press Start)"));

		wifiStartUploadOnly->setCheckable(true);

		wifiStartGroup->addAction(wifiStartStream);

		wifiStartGroup->addAction(wifiStartUploadOnly);

		(xtoolWifiStartMode_ == 1 ? wifiStartUploadOnly : wifiStartStream)->setChecked(true);

		QAction *saveGcodeTab = sendMenuTab->addAction("Save G-code...");
		QAction *sendOfflineUploadTab = nullptr;
#ifdef Q_OS_ANDROID
		sendMenuTab->addSeparator();
		sendOfflineUploadTab = sendMenuTab->addAction(QStringLiteral("Upload to USB/External Device..."));
		sendOfflineUploadTab->setToolTip(QStringLiteral("Offline mode: save and share a G-code file to Android Files/USB apps."));
#endif

		sendMenuBtnTab->setMenu(sendMenuTab);

		sendMenuBtnTab->setDefaultAction(sendNowTab);

#ifdef Q_OS_ANDROID
		for (auto *btn : {frameBtnTab, frameOutlineBtnTab, sendMenuBtnTab}) {
			btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		}
		auto *sendTopRow = new QHBoxLayout();
		sendTopRow->setSpacing(4);
		sendTopRow->addWidget(frameBtnTab);
		sendTopRow->addWidget(frameOutlineBtnTab);
		sendTopRow->addWidget(sendMenuBtnTab);
		sendContainerLayout->addLayout(sendTopRow);
#else
		sendContainerLayout->addWidget(frameBtnTab);

		sendContainerLayout->addWidget(frameOutlineBtnTab);

		sendContainerLayout->addWidget(sendMenuBtnTab);



		// Separator

		auto *sendSep = new QFrame(sendContainer);

		sendSep->setFrameShape(QFrame::VLine);

		sendSep->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

		sendSep->setFixedWidth(1);

		sendContainerLayout->addWidget(sendSep);
#endif



		// Machine control buttons

		auto makeSendCtrlBtn = [&](const QString &text, const QColor &accent, const QString &tooltip) {

			auto *btn = new QPushButton(sendContainer);

			btn->setText(text);

			btn->setToolTip(tooltip);

			btn->setFixedHeight(32);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(%1,%2,%3,0.15); border: 1px solid rgba(%1,%2,%3,0.35); "

				"border-radius: 6px; padding: 4px 12px; color: rgba(%1,%2,%3,0.9); font-size: 11px; }"

				"QPushButton:hover { background: rgba(%1,%2,%3,0.25); border-color: rgba(%1,%2,%3,0.5); }")

				.arg(accent.red()).arg(accent.green()).arg(accent.blue()));

			return btn;

		};



		auto *sendUnlockBtn = makeSendCtrlBtn("Unlock", QColor(0x39, 0xD3, 0x53), "Unlock machine ($X)");

		auto *sendHomeBtn = makeSendCtrlBtn("Home", QColor(0x3D, 0xA5, 0xFF), "Home machine ($H)");

		auto *sendPauseBtn = makeSendCtrlBtn("Pause", QColor(0xFF, 0xC4, 0x00), "Pause sending");

		auto *sendCancelBtn = makeSendCtrlBtn("Cancel", QColor(0xFF, 0x5C, 0x5C), "Cancel current job");

	for (auto *btn : {sendUnlockBtn, sendHomeBtn, sendPauseBtn, sendCancelBtn}) {
		btn->show();
	}
		connect(sendPauseBtn, &QPushButton::clicked, this, [this]() { if (grblPauseButton_) grblPauseButton_->click(); });

		connect(sendCancelBtn, &QPushButton::clicked, this, [this]() { if (grblCancelSendButton_) grblCancelSendButton_->click(); });

#ifdef Q_OS_ANDROID
		for (auto *btn : {sendUnlockBtn, sendHomeBtn, sendPauseBtn, sendCancelBtn}) {
			btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		}
		auto *sendCtrlGrid = new QGridLayout();
		sendCtrlGrid->setHorizontalSpacing(4);
		sendCtrlGrid->setVerticalSpacing(4);
		sendCtrlGrid->addWidget(sendUnlockBtn, 0, 0);
		sendCtrlGrid->addWidget(sendHomeBtn, 0, 1);
		sendCtrlGrid->addWidget(sendPauseBtn, 1, 0);
		sendCtrlGrid->addWidget(sendCancelBtn, 1, 1);
		sendContainerLayout->addLayout(sendCtrlGrid);
#else
		sendContainerLayout->addWidget(sendUnlockBtn);

		sendContainerLayout->addWidget(sendHomeBtn);

		sendContainerLayout->addWidget(sendPauseBtn);

		sendContainerLayout->addWidget(sendCancelBtn);
#endif



		sendContainer->show(); // Send is shown by default



		// --- Tiling Container ---

		auto *tilingContainer = new QWidget(panelsArea);

		tilingContainer->setStyleSheet(containerStyle);

		auto *tilingContainerLayout = new QHBoxLayout(tilingContainer);
#ifdef Q_OS_ANDROID
		tilingContainerLayout->setContentsMargins(6, 4, 6, 4);
		tilingContainerLayout->setSpacing(4);
#else
		tilingContainerLayout->setContentsMargins(12, 8, 12, 8);

		tilingContainerLayout->setSpacing(10);
#endif



		if (tilingAvailable) {

			auto *tilingIntro = new QLabel("Tiling:", tilingContainer);

			tilingIntro->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; font-weight: 500; background: transparent; }");

			tilingContainerLayout->addWidget(tilingIntro);



			auto *sizeLabel = new QLabel("Size:", tilingContainer);

			sizeLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(sizeLabel);



			auto *tileWidthTabSpin = new QDoubleSpinBox(tilingContainer);

			tileWidthTabSpin->setRange(10.0, 100000.0);

			tileWidthTabSpin->setDecimals(1);

			tileWidthTabSpin->setSuffix(" mm");

			tileWidthTabSpin->setValue(tileWidthSpin->value());

			tileWidthTabSpin->setFixedWidth(90);

			tileWidthTabSpin->setFixedHeight(26);

			connect(tileWidthTabSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthSpin, &QDoubleSpinBox::setValue);

			connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthTabSpin, &QDoubleSpinBox::setValue);

			tilingContainerLayout->addWidget(tileWidthTabSpin);



			auto *xLbl = new QLabel("×", tilingContainer);

			xLbl->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");

			tilingContainerLayout->addWidget(xLbl);



			auto *tileHeightTabSpin = new QDoubleSpinBox(tilingContainer);

			tileHeightTabSpin->setRange(10.0, 100000.0);

			tileHeightTabSpin->setDecimals(1);

			tileHeightTabSpin->setSuffix(" mm");

			tileHeightTabSpin->setValue(tileHeightSpin->value());

			tileHeightTabSpin->setFixedWidth(90);

			tileHeightTabSpin->setFixedHeight(26);

			connect(tileHeightTabSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightSpin, &QDoubleSpinBox::setValue);

			connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightTabSpin, &QDoubleSpinBox::setValue);

			tilingContainerLayout->addWidget(tileHeightTabSpin);



			auto *tileSep1 = new QFrame(tilingContainer);

			tileSep1->setFrameShape(QFrame::VLine);

			tileSep1->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

			tileSep1->setFixedWidth(1);

			tilingContainerLayout->addWidget(tileSep1);



			auto *curLabel = new QLabel("Tile:", tilingContainer);

			curLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(curLabel);



			auto *tileColTabSpin = new QSpinBox(tilingContainer);

			tileColTabSpin->setRange(1, tileColSpin->maximum());

			tileColTabSpin->setValue(tileColSpin->value());

			tileColTabSpin->setFixedWidth(50);

			tileColTabSpin->setFixedHeight(26);

			connect(tileColTabSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColSpin, &QSpinBox::setValue);

			connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColTabSpin, &QSpinBox::setValue);

			tilingContainerLayout->addWidget(tileColTabSpin);



			auto *commaLbl = new QLabel(",", tilingContainer);

			commaLbl->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");

			tilingContainerLayout->addWidget(commaLbl);



			auto *tileRowTabSpin = new QSpinBox(tilingContainer);

			tileRowTabSpin->setRange(1, tileRowSpin->maximum());

			tileRowTabSpin->setValue(tileRowSpin->value());

			tileRowTabSpin->setFixedWidth(50);

			tileRowTabSpin->setFixedHeight(26);

			connect(tileRowTabSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowSpin, &QSpinBox::setValue);

			connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowTabSpin, &QSpinBox::setValue);

			tilingContainerLayout->addWidget(tileRowTabSpin);



			auto compactBtnStyle = QStringLiteral(

				"QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.12); "

				"border-radius: 6px; padding: 4px 10px; color: #cfe3ff; min-height: 28px; font-size: 11px; }"

				"QPushButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.40); }");



			auto *tilePrevTabBtn = new QPushButton("◀", tilingContainer);

			auto *tileNextTabBtn = new QPushButton("▶", tilingContainer);

			tilePrevTabBtn->setStyleSheet(compactBtnStyle);

			tileNextTabBtn->setStyleSheet(compactBtnStyle);

			tilePrevTabBtn->setFixedSize(32, 28);

			tileNextTabBtn->setFixedSize(32, 28);

			connect(tilePrevTabBtn, &QPushButton::clicked, tilePrevBtn, &QToolButton::click);

			connect(tileNextTabBtn, &QPushButton::clicked, tileNextBtn, &QToolButton::click);

			tilingContainerLayout->addWidget(tilePrevTabBtn);

			tilingContainerLayout->addWidget(tileNextTabBtn);



			auto *tileGridTabLabel = new QLabel(tilingContainer);

			tileGridTabLabel->setStyleSheet("QLabel { background: rgba(0,0,0,0.2); border: 1px solid rgba(79,170,255,0.15); "

				"border-radius: 5px; padding: 4px 8px; color: #9ac8ff; font-size: 10px; }");

			auto updateTileGridTabLabel = [tileGridLabel, tileGridTabLabel]() { tileGridTabLabel->setText(tileGridLabel->text()); };

			updateTileGridTabLabel();

			auto *tileGridSyncTimer = new QTimer(&dlg);

			tileGridSyncTimer->setInterval(250);

			connect(tileGridSyncTimer, &QTimer::timeout, &dlg, updateTileGridTabLabel);

			tileGridSyncTimer->start();

			tilingContainerLayout->addWidget(tileGridTabLabel);



			auto *tilingEnableTimer = new QTimer(&dlg);

			tilingEnableTimer->setInterval(200);

			connect(tilingEnableTimer, &QTimer::timeout, &dlg, [tilePrevBtn, tileNextBtn, tilePrevTabBtn, tileNextTabBtn]() {

				tilePrevTabBtn->setEnabled(tilePrevBtn ? tilePrevBtn->isEnabled() : false);

				tileNextTabBtn->setEnabled(tileNextBtn ? tileNextBtn->isEnabled() : false);

			});

			tilingEnableTimer->start();

		} else {

			auto *noTilingLabel = new QLabel("Tiling not available", tilingContainer);

			noTilingLabel->setStyleSheet("QLabel { color: #7a8ba8; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(noTilingLabel);

		}

		tilingContainer->hide();



		// Combine connection + machine into a single tab
		auto *machineConnContainer = new QWidget(panelsArea);
		machineConnContainer->setStyleSheet("background: transparent;");
		auto *machineConnLayout = new QVBoxLayout(machineConnContainer);
#ifdef Q_OS_ANDROID
		machineConnLayout->setContentsMargins(4, 0, 4, 4);
		machineConnLayout->setSpacing(6);
#else
		machineConnLayout->setContentsMargins(0, 0, 0, 0);
		machineConnLayout->setSpacing(8);
#endif
		connPanel->setParent(machineConnContainer);
		machineContainer->setParent(machineConnContainer);
		machineConnLayout->addWidget(connPanel);
		machineConnLayout->addWidget(machineContainer);
		machineConnContainer->hide();

		// Add all containers to the panels area

		panelsAreaLayout->addWidget(queueContainer);

		panelsAreaLayout->addWidget(consoleContainer);

		panelsAreaLayout->addWidget(jogContainer);

		panelsAreaLayout->addWidget(gcodeContainer);

		panelsAreaLayout->addWidget(machineConnContainer);

		panelsAreaLayout->addWidget(sendContainer);

		panelsAreaLayout->addWidget(tilingContainer);

		panelsAreaLayout->addStretch(1);



		// ========== BUTTON BAR ==========
		// Declare button bar widgets at broader scope
		QScrollArea *buttonBarScroll = nullptr;
		QWidget *buttonBar = nullptr;
		QHBoxLayout *buttonBarLayout = nullptr;

#ifdef Q_OS_ANDROID
		// On Android: wrap button bar in a horizontal scroll area so all buttons are accessible
		buttonBarScroll = new QScrollArea(controlPanel);
		buttonBarScroll->setWidgetResizable(true);
		buttonBarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		buttonBarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		buttonBarScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		buttonBarScroll->setFixedHeight(48);
		buttonBar = new QWidget(buttonBarScroll);
		buttonBar->setStyleSheet("background: transparent;");
		buttonBarLayout = new QHBoxLayout(buttonBar);
		buttonBarLayout->setContentsMargins(4, 2, 4, 4);
		buttonBarLayout->setSpacing(4);
		buttonBarScroll->setWidget(buttonBar);
#else
		buttonBar = new QWidget(controlPanel);

		buttonBar->setStyleSheet("background: transparent;");

		buttonBarLayout = new QHBoxLayout(buttonBar);

		buttonBarLayout->setContentsMargins(8, 4, 8, 8);
#endif

		buttonBarLayout->setSpacing(6);



#ifdef Q_OS_ANDROID
		auto toggleBtnStyle = QStringLiteral(
			"QPushButton { background: rgba(0,0,0,0.5); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 999px; padding: 6px 8px; color: #8cb8e0; font-weight: 600; font-size: 10px; }"
			"QPushButton:checked { background: rgba(79,170,255,0.25); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"
			"QPushButton:hover:!checked { background: rgba(79,170,255,0.15); color: #b7dcff; }");
#else
		auto toggleBtnStyle = QStringLiteral(

			"QPushButton { background: rgba(0,0,0,0.5); border: 1px solid rgba(79,170,255,0.25); "

			"border-radius: 999px; padding: 7px 16px; color: #8cb8e0; font-weight: 600; }"

			"QPushButton:checked { background: rgba(79,170,255,0.25); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"

			"QPushButton:hover:!checked { background: rgba(79,170,255,0.15); color: #b7dcff; }");
#endif



		auto *btnQueue = new QPushButton(buttonBar);

		btnQueue->setIcon(makeIcon(":/icons/queue.svg", kIconIdle));

		btnQueue->setText("Queue");

		btnQueue->setCheckable(true);

		btnQueue->setStyleSheet(toggleBtnStyle);



		auto *btnConsole = new QPushButton(buttonBar);

		btnConsole->setIcon(makeIcon(":/icons/console.svg", kIconIdle));

		btnConsole->setText("Console");

		btnConsole->setCheckable(true);

		btnConsole->setStyleSheet(toggleBtnStyle);



		auto *btnJogging = new QPushButton(buttonBar);

		btnJogging->setIcon(makeIcon(":/icons/jogging.svg", kIconIdle));

		btnJogging->setText("Jogging");

		btnJogging->setCheckable(true);

		btnJogging->setStyleSheet(toggleBtnStyle);



		auto *btnGcode = new QPushButton(buttonBar);

		btnGcode->setIcon(makeIcon(":/icons/gcode.svg", kIconIdle));

		btnGcode->setText("G-code");

		btnGcode->setCheckable(true);

		btnGcode->setStyleSheet(toggleBtnStyle);



		auto *btnMachine = new QPushButton(buttonBar);

		btnMachine->setIcon(neonIcon(QStyle::SP_ComputerIcon));

		btnMachine->setText("Machine");

		btnMachine->setCheckable(true);

		btnMachine->setStyleSheet(toggleBtnStyle);



		auto *btnSend = new QPushButton(buttonBar);

		btnSend->setIcon(neonIcon(QStyle::SP_MediaPlay));

		btnSend->setText("Send");

		btnSend->setCheckable(true);

		btnSend->setStyleSheet(toggleBtnStyle);



		auto *btnTiling = new QPushButton(buttonBar);

		btnTiling->setIcon(makeIcon(":/icons/tiling.svg", kIconIdle));

		btnTiling->setText("Tiling");

		btnTiling->setCheckable(true);

		btnTiling->setStyleSheet(toggleBtnStyle);



		auto *btnSettings = new QPushButton(buttonBar);

		btnSettings->setIcon(makeIcon(":/icons/gear.svg", kIconIdle));

		btnSettings->setText("Settings");

		btnSettings->setCheckable(false);

		btnSettings->setStyleSheet(toggleBtnStyle);



		buttonBarLayout->addWidget(btnQueue);

		buttonBarLayout->addWidget(btnConsole);

		buttonBarLayout->addWidget(btnJogging);

		buttonBarLayout->addWidget(btnGcode);

		buttonBarLayout->addWidget(btnMachine);

		buttonBarLayout->addWidget(btnSend);

		buttonBarLayout->addWidget(btnTiling);

		buttonBarLayout->addWidget(btnSettings);

		buttonBarLayout->addStretch(1);

		// Save G-code, Print Preview, and Close buttons in the button bar (right side, after stretch)
		auto *printPreviewBtn = new QPushButton(buttonBar);
		printPreviewBtn->setText(QStringLiteral("Print Preview"));
		printPreviewBtn->setCheckable(false);
		printPreviewBtn->setStyleSheet(toggleBtnStyle);
		printPreviewBtn->setToolTip(QStringLiteral("Print the toolpath preview to a printer"));
		buttonBarLayout->addWidget(printPreviewBtn);

		auto *printGcodeBtn = new QPushButton(buttonBar);
		printGcodeBtn->setText(QStringLiteral("Print G-code"));
		printGcodeBtn->setCheckable(false);
		printGcodeBtn->setStyleSheet(toggleBtnStyle);
		printGcodeBtn->setToolTip(QStringLiteral("Print the raw G-code text to a printer"));
		buttonBarLayout->addWidget(printGcodeBtn);

		auto *saveBtn = new QPushButton(buttonBar);
		saveBtn->setText(QStringLiteral("Save G-code"));
		saveBtn->setCheckable(false);
		saveBtn->setStyleSheet(toggleBtnStyle);
		buttonBarLayout->addWidget(saveBtn);

		auto *closeBtn = new QPushButton(buttonBar);
		closeBtn->setText(QStringLiteral("Close"));
		closeBtn->setCheckable(false);
		closeBtn->setStyleSheet(toggleBtnStyle);
		buttonBarLayout->addWidget(closeBtn);

#ifdef Q_OS_ANDROID
		// On Android: icon-only buttons with tooltips instead of text labels
		for (auto *btn : {btnQueue, btnConsole, btnJogging, btnGcode, btnMachine, btnSend, btnTiling, btnSettings}) {
			btn->setToolTip(btn->text());
			btn->setText(QString());
			btn->setIconSize(QSize(20, 20));
			btn->setFixedSize(36, 36);
		}
#endif

		// Toggle logic: click to show/hide a container; only one visible at a time.
		QWidget *floatingJogWidget = nullptr;
		QWidget *floatingQueueWidget = nullptr;
		QWidget *floatingConsoleWidget = nullptr;
		QWidget *floatingGcodeWidget = nullptr;
		QWidget *floatingSendWidget = nullptr;
		QWidget *floatingTilingWidget = nullptr;
		QWidget *floatingMachineWidget = nullptr;
		QWidget *viewerWithDrawer = nullptr;
		
		auto positionFloatingJog = [&]() {
			if (!floatingJogWidget || !viewerWithDrawer) {
				return;
			}
			const int margin = 16;
			const int panelHeight = controlPanel ? controlPanel->height() : 0;
			int x = viewerWithDrawer->width() - floatingJogWidget->width() - margin;
			int y = viewerWithDrawer->height() - floatingJogWidget->height() - margin - panelHeight;
			x = std::max(margin, x);
			y = std::max(margin, y);
			floatingJogWidget->move(x, y);
		};
		positionFloatingOverlays = [&]() {
			if (!viewerWithDrawer) return;
			const int margin = 16;
			const int panelHeight = controlPanel ? controlPanel->height() : 0;
			const int spacing = 12;
			const int availableW = std::max(320, viewerWithDrawer->width() - (2 * margin));
			const int availableH = std::max(280, viewerWithDrawer->height() - panelHeight - (2 * margin));
			int yOffset = margin;

			auto positionWidget = [&](QWidget *widget) {
				if (!widget || !widget->isVisible()) return;
				if (widget == floatingMachineWidget) {
					const int targetW = widget->property("targetWidth").toInt();
					const int targetH = widget->property("targetHeight").toInt();
					const int desiredW = targetW > 0 ? targetW : widget->width();
					const int desiredH = targetH > 0 ? targetH : widget->height();
					const int w = std::max(320, std::min(desiredW, availableW));
					const int h = std::max(280, std::min(desiredH, availableH));
					widget->resize(w, h);
				}
				int y = yOffset;
				const int maxY = std::max(margin, viewerWithDrawer->height() - panelHeight - widget->height() - margin);
				y = std::min(y, maxY);
				widget->move(margin, y);
				yOffset += widget->height() + spacing;
			};

			positionWidget(floatingQueueWidget);
			positionWidget(floatingConsoleWidget);
			positionWidget(floatingGcodeWidget);
			positionWidget(floatingSendWidget);
			positionWidget(floatingTilingWidget);
			positionWidget(floatingMachineWidget);

			// Position warnings widget at top center (separate from left-side stack)
			if (warnRow && warnRow->isVisible()) {
				const int warnMargin = 12;
				warnRow->setMaximumWidth(availableW);
				warnRow->adjustSize();
				const int x = (viewerWithDrawer->width() - warnRow->width()) / 2;
				const int y = warnMargin;
				warnRow->move(x, y);
			}
		};

		auto hideAllPanels = [&]() {
			queueContainer->setVisible(false);
			consoleContainer->setVisible(false);
			jogContainer->setVisible(false);
			gcodeContainer->setVisible(false);
			machineConnContainer->setVisible(false);
			sendContainer->setVisible(false);
			tilingContainer->setVisible(false);
			btnQueue->setChecked(false);
			btnConsole->setChecked(false);
			btnJogging->setChecked(false);
			btnGcode->setChecked(false);
			btnMachine->setChecked(false);
			btnSend->setChecked(false);
			btnTiling->setChecked(false);
			if (useJogOverlay && floatingJogWidget) {
				floatingJogWidget->setVisible(false);
			}
			if (floatingQueueWidget) {
				floatingQueueWidget->setVisible(false);
			}
			if (floatingConsoleWidget) {
				floatingConsoleWidget->setVisible(false);
			}
			if (floatingGcodeWidget) {
				floatingGcodeWidget->setVisible(false);
			}
			if (floatingSendWidget) {
				floatingSendWidget->setVisible(false);
			}
			if (floatingTilingWidget) {
				floatingTilingWidget->setVisible(false);
			}
			if (floatingMachineWidget) {
				floatingMachineWidget->setVisible(false);
			}
		};

		auto togglePanel = [&](QWidget *panel, QPushButton *btn) {

			const bool isVisible = panel && panel->isVisible();

			hideAllPanels();

			if (!isVisible && panel && btn) {

				panel->setVisible(true);

				btn->setChecked(true);

			}

		};



		connect(btnQueue, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingQueueWidget && floatingQueueWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingQueueWidget) {
				floatingQueueWidget->setVisible(true);
				positionFloatingOverlays();
				floatingQueueWidget->raise();
				btnQueue->setChecked(true);
			}
		});

		connect(btnConsole, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingConsoleWidget && floatingConsoleWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingConsoleWidget) {
				floatingConsoleWidget->setVisible(true);
				positionFloatingOverlays();
				floatingConsoleWidget->raise();
				btnConsole->setChecked(true);
			}
		});

		connect(btnJogging, &QPushButton::clicked, this, [&]() {
			if (useJogOverlay) {
				const bool wasVisible = floatingJogWidget && floatingJogWidget->isVisible();
				hideAllPanels();
				if (!wasVisible && floatingJogWidget) {
					floatingJogWidget->setVisible(true);
					positionFloatingJog();
					floatingJogWidget->raise();
					btnJogging->setChecked(true);
					// Auto-unlock when jogging overlay opens - allows jogging without needing home first
					if (grblUnlockButton_) {
						QTimer::singleShot(100, grblUnlockButton_, &QPushButton::click);
						// Disable homing requirement so jogging works even if not homed (GRBL ALARM:9)
						QTimer::singleShot(200, this, [this]() {
							grbl_.sendImmediateLine("$22=0");
						});
						// Also send it again after a delay to ensure it takes effect
						QTimer::singleShot(500, this, [this]() {
							grbl_.sendImmediateLine("$22=0");
						});
					}
				}
			} else {
				togglePanel(jogContainer, btnJogging);
				if (floatingJogWidget) {
					floatingJogWidget->setVisible(btnJogging->isChecked());  // Show/hide floating dpad with jogging tab
				}
				// Auto-unlock when jogging tab opens - allows jogging without needing home first
				if (btnJogging->isChecked() && grblUnlockButton_) {
					QTimer::singleShot(100, grblUnlockButton_, &QPushButton::click);
					// Disable homing requirement so jogging works even if not homed (GRBL ALARM:9)
					QTimer::singleShot(200, this, [this]() {
						grbl_.sendImmediateLine("$22=0");
					});
					// Also send it again after a delay to ensure it takes effect
					QTimer::singleShot(500, this, [this]() {
						grbl_.sendImmediateLine("$22=0");
					});
				}
			}
		});

		connect(btnGcode, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingGcodeWidget && floatingGcodeWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingGcodeWidget) {
				floatingGcodeWidget->setVisible(true);
				positionFloatingOverlays();
				floatingGcodeWidget->raise();
				btnGcode->setChecked(true);
			}
		});

		connect(btnMachine, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingMachineWidget &&  floatingMachineWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingMachineWidget) {
				floatingMachineWidget->setVisible(true);
				positionFloatingOverlays();
				floatingMachineWidget->raise();
				btnMachine->setChecked(true);
			}
		});

		connect(btnSend, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingSendWidget && floatingSendWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingSendWidget) {
				floatingSendWidget->setVisible(true);
				positionFloatingOverlays();
				floatingSendWidget->raise();
				btnSend->setChecked(true);
			}
		});

		connect(btnTiling, &QPushButton::clicked, this, [&]() {
			if (floatingTilingWidget) {
				const bool wasVisible = floatingTilingWidget->isVisible();
				hideAllPanels();
				if (!wasVisible) {
					floatingTilingWidget->setVisible(true);
					positionFloatingOverlays();
					floatingTilingWidget->raise();
					btnTiling->setChecked(true);
					if (tilingBox && !tilingBox->isChecked()) {
						tilingBox->setChecked(true);
						tilingBox->setVisible(false);
					}
				}
			} else {
				const bool wasVisible = tilingContainer->isVisible();
				togglePanel(tilingContainer, btnTiling);
				if (!wasVisible && tilingBox && !tilingBox->isChecked()) {
					tilingBox->setChecked(true);
					tilingBox->setVisible(false);
				}
			}
		});

		connect(btnSettings, &QPushButton::clicked, this, [this]() {

			lastGcodeSettings_.machineType = machineType_;

			promptGcodeSettings(lastGcodeSettings_);

		});



		// Default: Send panel shown

		btnSend->setChecked(true);
		if (floatingSendWidget) {
			floatingSendWidget->setVisible(true);
			QTimer::singleShot(0, viewerWithDrawer, [positionFloatingOverlays]() {
				positionFloatingOverlays();
			});
		} else {
			togglePanel(sendContainer, btnSend);
		}



		// Smart initial selection: Machine library + connection if not connected

		if (!grbl_.isConnected()) {

			btnMachine->setChecked(true);

			togglePanel(machineConnContainer, btnMachine);

		}



		// Add panels and button bar to control panel
#ifdef Q_OS_ANDROID
		controlPanelLayout->addWidget(panelsScroll, 1);  // stretch=1 so panels get vertical space
#else
		controlPanelLayout->addWidget(panelsScroll, 1);  // Desktop: use scroll area like Android
#endif
#ifdef Q_OS_ANDROID
		controlPanelLayout->addWidget(buttonBarScroll, 0);
#else
		controlPanelLayout->addWidget(buttonBar, 0);
#endif



		// Wire up queue list updater

		auto updateQueueList = [this, queueList, queueStatusLabel]() {

			queueList->clear();

			int count = 0;

			if (grblQueueList_) {

				for (int i = 0; i < grblQueueList_->count(); ++i) {

					if (auto *item = grblQueueList_->item(i)) {

						auto *newItem = new QListWidgetItem(item->text());

						newItem->setIcon(QIcon(":/icons/gcode.svg"));

						queueList->addItem(newItem);

						++count;

					}

				}

			}

			if (count == 0) {

				auto *emptyItem = new QListWidgetItem("No jobs in queue");

				emptyItem->setForeground(QColor("#5a6a8a"));

				queueList->addItem(emptyItem);

				queueStatusLabel->setText("Queue empty");

			} else {

				queueStatusLabel->setText(QString("%1 job%2 queued").arg(count).arg(count > 1 ? "s" : ""));

			}

		};

		updateQueueList();

		auto *queueUpdateTimer = new QTimer(&dlg);

		queueUpdateTimer->setInterval(1000);

		connect(queueUpdateTimer, &QTimer::timeout, &dlg, updateQueueList);

		queueUpdateTimer->start();



		// Drawer header - unused but kept for compatibility

		auto *drawerHeader = new QWidget(controlPanel);

		drawerHeader->setVisible(false);



		// Main viewer: preview canvas fills the screen

		auto *mainViewer = previewContainer;



		// Reorganized layout: main viewer with an overlaid bottom control panel

		controlPanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

		controlPanel->setAttribute(Qt::WA_TranslucentBackground, true);



		viewerWithDrawer = new QWidget(processBody);

		auto *viewerOverlayGrid = new QGridLayout(viewerWithDrawer);

		viewerOverlayGrid->setContentsMargins(0, 0, 0, 0);

		viewerOverlayGrid->setSpacing(0);
#ifdef Q_OS_ANDROID
		// On Android: keep compartments as an overlay (not a separate panel)
		viewerOverlayGrid->addWidget(mainViewer, 0, 0);
		viewerOverlayGrid->addWidget(controlPanel, 0, 0, Qt::AlignBottom);
		viewerOverlayGrid->setRowStretch(0, 1);
#else
		viewerOverlayGrid->addWidget(mainViewer, 0, 0);

		viewerOverlayGrid->addWidget(controlPanel, 0, 0, Qt::AlignBottom);

		viewerOverlayGrid->setRowStretch(0, 1);
#endif

		viewerOverlayGrid->setColumnStretch(0, 1);



		// ========== FLOATING JOGGING DPAD OVERLAY ==========
		// Create a floating dpad widget that overlays the canvas for quick jogging access
		floatingJogWidget = new QWidget(viewerWithDrawer);
		floatingJogWidget->setFocusPolicy(Qt::NoFocus);
		floatingJogWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingJogWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingJogWidget->setStyleSheet("background: transparent; border: none;");
		
		auto *floatingJogLayout = new QVBoxLayout(floatingJogWidget);
		floatingJogLayout->setContentsMargins(8, 8, 8, 8);
		floatingJogLayout->setSpacing(6);

		auto *floatSettingsRow = new QHBoxLayout();
		floatSettingsRow->setSpacing(6);
		auto *floatStepLabel = new QLabel("Step:", floatingJogWidget);
		floatStepLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatSettingsRow->addWidget(floatStepLabel);
		auto *floatStepCombo = new QComboBox(floatingJogWidget);
		floatStepCombo->setFixedHeight(24);
		floatStepCombo->setStyleSheet(QStringLiteral(
			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "
			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 10px; }"
			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));
		floatStepCombo->addItem("0.1", 0.1);
		floatStepCombo->addItem("1", 1.0);
		floatStepCombo->addItem("10", 10.0);
		floatStepCombo->addItem("50", 50.0);
		floatSettingsRow->addWidget(floatStepCombo);
		auto *floatSpeedLabel = new QLabel("Speed:", floatingJogWidget);
		floatSpeedLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatSettingsRow->addWidget(floatSpeedLabel);
		auto *floatSpeedSpin = new QSpinBox(floatingJogWidget);
		floatSpeedSpin->setRange(100, 10000);
		floatSpeedSpin->setValue(2000);
		floatSpeedSpin->setSuffix(" mm/min");
		floatSpeedSpin->setFixedHeight(24);
		floatSpeedSpin->setStyleSheet(QStringLiteral(
			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "
			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 10px; }"
			"QSpinBox::up-button, QSpinBox::down-button { width: 12px; }"));
		floatSettingsRow->addWidget(floatSpeedSpin);
		floatSettingsRow->addStretch(1);
		floatingJogLayout->addLayout(floatSettingsRow);

		// Create minimal dpad for floating overlay
		auto createFloatingJogBtn = [&](const QString &arrow, const QString &tooltip) {
			auto *btn = new QPushButton(arrow, floatingJogWidget);
#ifdef Q_OS_ANDROID
			btn->setFixedSize(44, 44);
#else
			btn->setFixedSize(40, 40);
#endif
			btn->setToolTip(tooltip);
			btn->setStyleSheet(QStringLiteral(
				"QPushButton { background: rgba(79,170,255,0.25); border: 1px solid rgba(79,170,255,0.5); "
				"border-radius: 8px; color: #7dd3fc; font-size: 16px; font-weight: bold; }"
				"QPushButton:hover { background: rgba(79,170,255,0.4); border-color: rgba(79,170,255,0.7); }"
				"QPushButton:pressed { background: rgba(79,170,255,0.55); }"));
			return btn;
		};

		auto *floatJogXMinus = createFloatingJogBtn("◀", "X−");
		auto *floatJogXPlus = createFloatingJogBtn("▶", "X+");
		auto *floatJogYMinus = createFloatingJogBtn("▼", "Y−");
		auto *floatJogYPlus = createFloatingJogBtn("▲", "Y+");
		auto *floatJogZMinus = createFloatingJogBtn("−", "Z−");
		auto *floatJogZPlus = createFloatingJogBtn("+", "Z+");
		auto *floatJogHome = new QPushButton("⌂", floatingJogWidget);
#ifdef Q_OS_ANDROID
		floatJogHome->setFixedSize(44, 44);
#else
		floatJogHome->setFixedSize(40, 40);
#endif
		floatJogHome->setToolTip("Go to origin (0,0)");
		floatJogHome->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(57,211,83,0.25); border: 1px solid rgba(57,211,83,0.5); "
			"border-radius: 8px; color: #79f0b0; font-size: 16px; font-weight: bold; }"
			"QPushButton:hover { background: rgba(57,211,83,0.4); }"
			"QPushButton:pressed { background: rgba(57,211,83,0.55); }"));

		// D-pad grid layout
		auto *floatDpadGrid = new QGridLayout();
		floatDpadGrid->setSpacing(2);
		floatDpadGrid->addWidget(floatJogYPlus, 0, 1, Qt::AlignCenter);   // ▲ top
		floatDpadGrid->addWidget(floatJogXMinus, 1, 0, Qt::AlignCenter);  // ◀ left
		floatDpadGrid->addWidget(floatJogHome, 1, 1, Qt::AlignCenter);    // ⌂ center
		floatDpadGrid->addWidget(floatJogXPlus, 1, 2, Qt::AlignCenter);   // ▶ right
		floatDpadGrid->addWidget(floatJogYMinus, 2, 1, Qt::AlignCenter);  // ▼ bottom
		auto *floatDpadRow = new QHBoxLayout();
		floatDpadRow->setSpacing(8);
		floatDpadRow->addLayout(floatDpadGrid);
		auto *floatZCol = new QVBoxLayout();
		floatZCol->setSpacing(4);
		auto *floatZLabel = new QLabel("Z", floatingJogWidget);
		floatZLabel->setAlignment(Qt::AlignCenter);
		floatZLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatZCol->addWidget(floatZLabel);
		floatZCol->addWidget(floatJogZPlus);
		floatZCol->addWidget(floatJogZMinus);
		floatDpadRow->addLayout(floatZCol);
		floatingJogLayout->addLayout(floatDpadRow);
		floatingJogLayout->addStretch(1);

		// Position the floating widget at bottom-right of canvas
		floatingJogWidget->setFixedSize(240, 200);
		positionFloatingJog();
		QTimer::singleShot(0, viewerWithDrawer, [positionFloatingJog]() {
			positionFloatingJog();
		});
		floatingJogWidget->raise();

		// Connect floating dpad buttons to same jog commands as main controls
		// (these will be connected via the sender() pattern or we create helper lambdas)
		auto connectFloatingJogBtn = [doJog](QPushButton *btn, const QString &axis, int direction) {
			connect(btn, &QPushButton::pressed, btn, [doJog, axis, direction]() {
				doJog(axis, direction);
			});
		};

		connectFloatingJogBtn(floatJogXMinus, "X", -1);
		connectFloatingJogBtn(floatJogXPlus, "X", 1);
		connectFloatingJogBtn(floatJogYMinus, "Y", -1);
		connectFloatingJogBtn(floatJogYPlus, "Y", 1);
		connectFloatingJogBtn(floatJogZMinus, "Z", -1);
		connectFloatingJogBtn(floatJogZPlus, "Z", 1);

		if (jogStepCombo) {
			floatStepCombo->setCurrentIndex(jogStepCombo->currentIndex());
			connect(floatStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [jogStepCombo](int idx) {
				if (idx >= 0 && idx < jogStepCombo->count()) {
					jogStepCombo->setCurrentIndex(idx);
				}
			});
		}

		if (jogSpeedSpin) {
			floatSpeedSpin->setValue(jogSpeedSpin->value());
			connect(floatSpeedSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [jogSpeedSpin](int val) {
				jogSpeedSpin->setValue(val);
			});
		}

		connect(floatJogHome, &QPushButton::pressed, this, [jogHome]() {
			if (jogHome) {
				jogHome->click();
			}
		});

		// Hide floating dpad by default (can be toggled later)
		floatingJogWidget->setVisible(false);



		// ========== FLOATING OVERLAYS FOR OTHER COMPARTMENTS ==========
		
		// --- Floating Queue Overlay ---
		floatingQueueWidget = new QWidget(viewerWithDrawer);
		floatingQueueWidget->setFocusPolicy(Qt::NoFocus);
		floatingQueueWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingQueueWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingQueueWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingQueueLayout = new QVBoxLayout(floatingQueueWidget);
		floatingQueueLayout->setContentsMargins(12, 12, 12, 12);
		floatingQueueLayout->setSpacing(6);
		auto *queueTitleLabel = new QLabel("Queue", floatingQueueWidget);
		queueTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingQueueLayout->addWidget(queueTitleLabel);
		auto *floatingQueueList = new QListWidget(floatingQueueWidget);
		floatingQueueList->setStyleSheet(QStringLiteral(
			"QListWidget { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); border-radius: 6px; color: #cfe3ff; }"
			"QListWidget::item { padding: 6px 10px; border-radius: 4px; font-size: 11px; }"
			"QListWidget::item:selected { background: rgba(79,170,255,0.35); }"
			"QListWidget::item:hover:!selected { background: rgba(255,255,255,0.08); }"));
		floatingQueueLayout->addWidget(floatingQueueList, 1);
		auto *queueFloatStatusLabel = new QLabel("Queue empty", floatingQueueWidget);
		queueFloatStatusLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatingQueueLayout->addWidget(queueFloatStatusLabel);
		floatingQueueWidget->setFixedSize(280, 200);
		floatingQueueWidget->setVisible(false);

		// --- Floating Console Overlay ---
		floatingConsoleWidget = new QWidget(viewerWithDrawer);
		floatingConsoleWidget->setFocusPolicy(Qt::NoFocus);
		floatingConsoleWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingConsoleWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingConsoleWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingConsoleLayout = new QVBoxLayout(floatingConsoleWidget);
		floatingConsoleLayout->setContentsMargins(12, 12, 12, 12);
		floatingConsoleLayout->setSpacing(6);
		auto *consoleTitleLabel = new QLabel("Console", floatingConsoleWidget);
		consoleTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingConsoleLayout->addWidget(consoleTitleLabel);
		auto *floatingConsoleOutput = new QPlainTextEdit(floatingConsoleWidget);
		floatingConsoleOutput->setReadOnly(true);
		floatingConsoleOutput->setStyleSheet(QStringLiteral(
			"QPlainTextEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 10px; padding: 6px; }"));
		floatingConsoleLayout->addWidget(floatingConsoleOutput, 1);
		auto *consoleInputRow = new QHBoxLayout();
		consoleInputRow->setSpacing(6);
		auto *floatingConsoleInput = new QLineEdit(floatingConsoleWidget);
		floatingConsoleInput->setPlaceholderText("GRBL command...");
		floatingConsoleInput->setFixedHeight(28);
		floatingConsoleInput->setStyleSheet(QStringLiteral(
			"QLineEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"
			"QLineEdit:focus { border-color: rgba(79,170,255,0.5); }"));
		auto *floatingConsoleSendBtn = new QPushButton("Send", floatingConsoleWidget);
		floatingConsoleSendBtn->setFixedHeight(28);
		floatingConsoleSendBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(79,170,255,0.25); border: 1px solid rgba(79,170,255,0.5); "
			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 10px; }"
			"QPushButton:hover { background: rgba(79,170,255,0.4); color: #e6f0ff; }"));
		consoleInputRow->addWidget(floatingConsoleInput, 1);
		consoleInputRow->addWidget(floatingConsoleSendBtn);
		floatingConsoleLayout->addLayout(consoleInputRow);
		floatingConsoleWidget->setFixedSize(350, 280);
		floatingConsoleWidget->setVisible(false);

		// --- Floating G-code Overlay ---
		floatingGcodeWidget = new QWidget(viewerWithDrawer);
		floatingGcodeWidget->setFocusPolicy(Qt::NoFocus);
		floatingGcodeWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingGcodeWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingGcodeWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingGcodeLayout = new QVBoxLayout(floatingGcodeWidget);
		floatingGcodeLayout->setContentsMargins(12, 12, 12, 12);
		floatingGcodeLayout->setSpacing(6);
		auto *gcodeTitleRow = new QHBoxLayout();
		gcodeTitleRow->setSpacing(8);
		auto *gcodeTitleLabel = new QLabel("G-code", floatingGcodeWidget);
		gcodeTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		gcodeTitleRow->addWidget(gcodeTitleLabel);
		auto *gcodeFloatInfoLabel = new QLabel("Waiting for G-code", floatingGcodeWidget);
		gcodeFloatInfoLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		gcodeTitleRow->addWidget(gcodeFloatInfoLabel);
		gcodeTitleRow->addStretch(1);
		floatingGcodeLayout->addLayout(gcodeTitleRow);
		auto *floatingGcodeEdit = new QPlainTextEdit(floatingGcodeWidget);
		floatingGcodeEdit->setReadOnly(true);
		floatingGcodeEdit->setStyleSheet(QStringLiteral(
			"QPlainTextEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 10px; padding: 6px; }"));
		floatingGcodeLayout->addWidget(floatingGcodeEdit, 1);
		floatingGcodeWidget->setFixedSize(400, 280);
		floatingGcodeWidget->setVisible(false);

		// --- Floating Send Overlay ---
		floatingSendWidget = new QWidget(viewerWithDrawer);
		floatingSendWidget->setFocusPolicy(Qt::NoFocus);
		floatingSendWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingSendWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingSendWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingSendLayout = new QVBoxLayout(floatingSendWidget);
		floatingSendLayout->setContentsMargins(12, 12, 12, 12);
		floatingSendLayout->setSpacing(8);
		auto *sendTitleLabel = new QLabel("Send", floatingSendWidget);
		sendTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingSendLayout->addWidget(sendTitleLabel);
		
		// Show selected machines for batch sending
		auto *sendMachinesLabel = new QLabel("Machines: (none)", floatingSendWidget);
		sendMachinesLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 9px; background: transparent; }");
		sendMachinesLabel->setWordWrap(true);
		floatingSendLayout->addWidget(sendMachinesLabel);
		
		// Declare machineCheckboxes early so lambdas can capture it
		QMap<QString, QCheckBox*> machineCheckboxes;
		
		// Update selected machines display periodically
		auto updateSendMachineLabel = [&machineCheckboxes, sendMachinesLabel]() {
			QStringList selected;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selected << it.key();
				}
			}
			if (selected.isEmpty()) {
				sendMachinesLabel->setText("Machines: (none)");
				sendMachinesLabel->setStyleSheet("QLabel { color: #ff5c5c; font-size: 9px; background: transparent; }");
			} else if (selected.size() == 1) {
				sendMachinesLabel->setText(QString("Machine: %1").arg(selected.first()));
				sendMachinesLabel->setStyleSheet("QLabel { color: #39d353; font-size: 9px; background: transparent; }");
			} else {
				sendMachinesLabel->setText(QString("Send to %1: %2").arg(selected.size()).arg(selected.join(", ")));
				sendMachinesLabel->setStyleSheet("QLabel { color: #38bbf8; font-size: 9px; background: transparent; }");
			}
		};
		
		auto *sendMachineUpdateTimer = new QTimer(&dlg);
		sendMachineUpdateTimer->setInterval(500);
		connect(sendMachineUpdateTimer, &QTimer::timeout, &dlg, updateSendMachineLabel);
		sendMachineUpdateTimer->start();
		updateSendMachineLabel();
		
		auto makeSendFloatBtn = [&](const QString &text, const QColor &accent, const QString &tooltip) {
			auto *btn = new QPushButton(floatingSendWidget);
			btn->setText(text);
			btn->setToolTip(tooltip);
			btn->setFixedHeight(34);
			btn->setStyleSheet(QStringLiteral(
				"QPushButton { background: rgba(%1,%2,%3,0.2); border: 1px solid rgba(%1,%2,%3,0.45); "
				"border-radius: 6px; padding: 6px 14px; color: rgba(%1,%2,%3,0.95); font-size: 11px; font-weight: 500; }"
				"QPushButton:hover { background: rgba(%1,%2,%3,0.35); border-color: rgba(%1,%2,%3,0.6); }")
				.arg(accent.red()).arg(accent.green()).arg(accent.blue()));
			return btn;
		};

		auto *floatFrameBtn = makeSendFloatBtn("Frame", QColor(0x3D, 0xA5, 0xFF), "Frame the job boundary");
		auto *floatFrameOutlineBtn = makeSendFloatBtn("Frame Outline", QColor(0x3D, 0xA5, 0xFF), "Frame actual shape outlines");
		auto *floatSendBtn = makeSendFloatBtn("Send Job", QColor(0x38, 0xBD, 0xF8), "Send to machine");
		auto *floatUnlockBtn = makeSendFloatBtn("Unlock", QColor(0x39, 0xD3, 0x53), "Unlock machine ($X)");
		auto *floatHomeBtn = makeSendFloatBtn("Home", QColor(0x3D, 0xA5, 0xFF), "Home machine ($H)");
		auto *floatPauseBtn = makeSendFloatBtn("Pause", QColor(0xFF, 0xC4, 0x00), "Pause job");
		auto *floatCancelBtn = makeSendFloatBtn("Cancel", QColor(0xFF, 0x5C, 0x5C), "Cancel job");

		floatingSendLayout->addWidget(floatFrameBtn);
		floatingSendLayout->addWidget(floatFrameOutlineBtn);
		floatingSendLayout->addWidget(floatSendBtn);
		auto *sendSeparator = new QFrame(floatingSendWidget);
		sendSeparator->setFrameShape(QFrame::HLine);
		sendSeparator->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");
		floatingSendLayout->addWidget(sendSeparator);
		floatingSendLayout->addWidget(floatUnlockBtn);
		floatingSendLayout->addWidget(floatHomeBtn);
		floatingSendLayout->addWidget(floatPauseBtn);
		floatingSendLayout->addWidget(floatCancelBtn);
		floatingSendLayout->addStretch(1);
		floatingSendWidget->setFixedSize(220, 380);
		floatingSendWidget->setVisible(false);

		// --- Floating Machine Overlay ---
		// --- Floating Machine Overlay (Multi-Select for batch sends) ---
		floatingMachineWidget = new QWidget(viewerWithDrawer);
		floatingMachineWidget->setObjectName(QStringLiteral("floatingMachineOverlay"));
		floatingMachineWidget->setFocusPolicy(Qt::NoFocus);
		floatingMachineWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingMachineWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingMachineWidget->setStyleSheet(QStringLiteral(
			"QWidget#floatingMachineOverlay { background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px; }"));
		auto *floatingMachineLayout = new QVBoxLayout(floatingMachineWidget);
		floatingMachineLayout->setContentsMargins(12, 12, 12, 12);
		floatingMachineLayout->setSpacing(10);
		
		auto *machineTitleLabel = new QLabel("MACHINES", floatingMachineWidget);
		machineTitleLabel->setStyleSheet("QLabel { color: #39d353; font-size: 18px; font-weight: 700; background: transparent; border: none; letter-spacing: 0.5px; }");
		floatingMachineLayout->addWidget(machineTitleLabel);

		auto *machineStatusLabel = new QLabel("Status: Not Connected", floatingMachineWidget);
		machineStatusLabel->setStyleSheet("QLabel { color: #ff5c5c; font-size: 12px; font-weight: 600; background: transparent; border: none; }");
		floatingMachineLayout->addWidget(machineStatusLabel);

		auto *machineBodyRow = new QHBoxLayout();
		machineBodyRow->setSpacing(10);

		auto *machineLibraryPane = new QWidget(floatingMachineWidget);
		machineLibraryPane->setObjectName(QStringLiteral("machineLibraryPane"));
		machineLibraryPane->setMinimumWidth(260);
		machineLibraryPane->setMaximumWidth(290);
		machineLibraryPane->setStyleSheet(QStringLiteral(
			"QWidget#machineLibraryPane { background: rgba(8,12,20,0.45); border: 1px solid rgba(79,170,255,0.18); border-radius: 8px; }"));
		auto *machineLibraryLayout = new QVBoxLayout(machineLibraryPane);
		machineLibraryLayout->setContentsMargins(10, 10, 10, 10);
		machineLibraryLayout->setSpacing(8);
		auto *machineSelectionSummary = new QLabel("0 selected", machineLibraryPane);
		machineSelectionSummary->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; font-weight: 600; background: transparent; border: none; }");
		machineLibraryLayout->addWidget(machineSelectionSummary);
		auto *machineQuickRow = new QWidget(machineLibraryPane);
		auto *machineQuickLayout = new QHBoxLayout(machineQuickRow);
		machineQuickLayout->setContentsMargins(0, 0, 0, 0);
		machineQuickLayout->setSpacing(6);
		auto *machineSelectAllBtn = new QPushButton("Select All", machineQuickRow);
		auto *machineClearBtn = new QPushButton("Clear", machineQuickRow);
		auto quickBtnStyle = QStringLiteral(
			"QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.18); border-radius: 6px; color: #cfe3ff; font-size: 10px; font-weight: 600; padding: 4px 10px; }"
			"QPushButton:hover { background: rgba(255,255,255,0.12); }");
		machineSelectAllBtn->setStyleSheet(quickBtnStyle);
		machineClearBtn->setStyleSheet(quickBtnStyle);
		machineQuickLayout->addWidget(machineSelectAllBtn);
		machineQuickLayout->addWidget(machineClearBtn);
		machineQuickLayout->addStretch(1);
		machineLibraryLayout->addWidget(machineQuickRow);

		// Machine selection list (scrollable, checkboxes for multi-select)
		auto *machineListScroll = new QScrollArea(machineLibraryPane);
		machineListScroll->setWidgetResizable(true);
		machineListScroll->setFrameShape(QFrame::NoFrame);
		machineListScroll->setStyleSheet(QStringLiteral(
			"QScrollArea { background: rgba(0,0,0,0.32); border: 1px solid rgba(79,170,255,0.22); border-radius: 6px; }"
			"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
			"QScrollBar::handle:vertical { background: rgba(79,170,255,0.4); border-radius: 4px; }"));
		auto *machineListContainer = new QWidget();
		auto *machineListLayout = new QVBoxLayout(machineListContainer);
		machineListLayout->setContentsMargins(6, 6, 6, 6);
		machineListLayout->setSpacing(4);
		machineListContainer->setLayout(machineListLayout);
		machineListScroll->setWidget(machineListContainer);
		machineLibraryLayout->addWidget(machineListScroll, 1);

		auto *floatingMachineManageBtn = new QPushButton("Manage Selected Profiles", machineLibraryPane);
		floatingMachineManageBtn->setFixedHeight(34);
		floatingMachineManageBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(79,170,255,0.22); border: 1px solid rgba(79,170,255,0.42); "
			"border-radius: 8px; padding: 6px 12px; color: #d3e9ff; font-size: 11px; font-weight: 600; }"
			"QPushButton:hover { background: rgba(79,170,255,0.34); }"
			"QPushButton:pressed { background: rgba(79,170,255,0.42); }"));
		machineLibraryLayout->addWidget(floatingMachineManageBtn);

		auto *machineEditorPane = new QWidget(floatingMachineWidget);
		machineEditorPane->setObjectName(QStringLiteral("machineEditorPane"));
		machineEditorPane->setMinimumWidth(320);
		machineEditorPane->setVisible(false);
		machineEditorPane->setStyleSheet(QStringLiteral(
			"QWidget#machineEditorPane { background: rgba(8,12,20,0.55); border: 1px solid rgba(79,170,255,0.2); border-radius: 8px; }"));
		auto *machineEditorLayout = new QVBoxLayout(machineEditorPane);
		machineEditorLayout->setContentsMargins(12, 12, 12, 12);
		machineEditorLayout->setSpacing(8);

		auto *machineEditorHeader = new QWidget(machineEditorPane);
		auto *machineEditorHeaderLayout = new QHBoxLayout(machineEditorHeader);
		machineEditorHeaderLayout->setContentsMargins(0, 0, 0, 0);
		machineEditorHeaderLayout->setSpacing(8);
		auto *machineEditorTitle = new QLabel("Selected Profiles", machineEditorHeader);
		machineEditorTitle->setStyleSheet("QLabel { color: #7dd3fc; font-size: 13px; font-weight: 700; background: transparent; border: none; }");
		auto *machineEditorActiveBadge = new QLabel("No profile", machineEditorHeader);
		machineEditorActiveBadge->setStyleSheet("QLabel { color: #cfe3ff; font-size: 10px; font-weight: 600; background: rgba(79,170,255,0.18); border: 1px solid rgba(79,170,255,0.35); border-radius: 6px; padding: 3px 8px; }");
		machineEditorHeaderLayout->addWidget(machineEditorTitle);
		machineEditorHeaderLayout->addStretch(1);
		machineEditorHeaderLayout->addWidget(machineEditorActiveBadge);
		machineEditorLayout->addWidget(machineEditorHeader);

		auto *machineEditorTabs = new QTabWidget(machineEditorPane);
		machineEditorTabs->setDocumentMode(true);
		machineEditorTabs->setMinimumHeight(0);
		machineEditorTabs->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		machineEditorTabs->setStyleSheet(QStringLiteral(
			"QTabWidget::pane { border: 1px solid rgba(79,170,255,0.18); background: rgba(0,0,0,0.30); border-radius: 8px; }"
			"QTabBar::tab { background: rgba(255,255,255,0.04); color: #9ac8ff; padding: 7px 12px; border: 1px solid rgba(79,170,255,0.2); border-bottom: none; margin-right: 6px; border-top-left-radius: 6px; border-top-right-radius: 6px; font-size: 11px; font-weight: 600; }"
			"QTabBar::tab:selected { background: rgba(79,170,255,0.24); color: #e6f0ff; }"));
		machineEditorLayout->addWidget(machineEditorTabs, 1);

		auto *machineEditorActionRow = new QWidget(machineEditorPane);
		machineEditorActionRow->setFixedHeight(38);
		machineEditorActionRow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *machineEditorActionLayout = new QHBoxLayout(machineEditorActionRow);
		machineEditorActionLayout->setContentsMargins(0, 0, 0, 0);
		machineEditorActionLayout->setSpacing(8);
		auto *machineEditorSaveBtn = new QPushButton("Save", machineEditorActionRow);
		machineEditorSaveBtn->setFixedHeight(34);
		machineEditorSaveBtn->setMinimumWidth(0);
		machineEditorSaveBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		machineEditorSaveBtn->setEnabled(false);
		machineEditorSaveBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(57,211,83,0.22); border: 1px solid rgba(57,211,83,0.45); border-radius: 8px; color: #bdf5cf; font-size: 11px; font-weight: 700; padding: 0 18px; }"
			"QPushButton:hover { background: rgba(57,211,83,0.35); }"));
		auto *machineEditorCloseBtn = new QPushButton("Close", machineEditorActionRow);
		machineEditorCloseBtn->setFixedHeight(34);
		machineEditorCloseBtn->setMinimumWidth(0);
		machineEditorCloseBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		machineEditorCloseBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(255,255,255,0.08); border: 1px solid rgba(255,255,255,0.18); border-radius: 8px; color: #cfe3ff; font-size: 11px; font-weight: 600; padding: 0 14px; }"
			"QPushButton:hover { background: rgba(255,255,255,0.14); }"));
		machineEditorActionLayout->addWidget(machineEditorSaveBtn, 1);
		machineEditorActionLayout->addWidget(machineEditorCloseBtn, 1);
		machineEditorLayout->addWidget(machineEditorActionRow);

		machineBodyRow->addWidget(machineLibraryPane, 0);
		machineBodyRow->addWidget(machineEditorPane, 1);
		floatingMachineLayout->addLayout(machineBodyRow, 1);

		floatingMachineWidget->setMinimumSize(360, 320);
		floatingMachineWidget->setProperty("targetWidth", 360);
		floatingMachineWidget->setProperty("targetHeight", 320);
		floatingMachineWidget->resize(360, 320);
		floatingMachineWidget->setVisible(false);

		// Update machine list and status with multi-select checkboxes
		auto updateFloatingMachine = [this, machineStatusLabel, machineSelectionSummary, machineListContainer, machineListLayout, &machineCheckboxes]() {
			// Match connection detection used by Run Job actions
			auto *activeCtrl = getActiveController();
			const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
			const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();
			const bool connected = grbl_.isConnected() || ctrlConnected || wifiConnected;
			const QString activeMachineName = ProfilesManager::instance().activeMachineName().trimmed();
			QString statusText = activeMachineName.isEmpty()
				? QStringLiteral("Status: Not Connected")
				: QStringLiteral("Status: Not Connected (Active: %1)").arg(activeMachineName);
			QColor statusColor = QColor(0xFF, 0x5C, 0x5C); // red

			if (connected) {
				QString connectedName = ProfilesManager::instance().activeMachineName().trimmed();
				if (connectedName.isEmpty() && activeCtrl) {
					connectedName = activeCtrl->displayName();
				}
				if (connectedName.isEmpty() && wifiConnected) {
					connectedName = QStringLiteral("xTool Wi-Fi");
				}
				if (connectedName.isEmpty() && grbl_.isConnected()) {
					connectedName = QStringLiteral("GRBL");
				}
				statusText = QString("Status: Connected - %1").arg(connectedName);
				statusColor = QColor(0x39, 0xD3, 0x53); // green
			}
			machineStatusLabel->setText(statusText);
			machineStatusLabel->setStyleSheet(QString("QLabel { color: rgb(%1,%2,%3); font-size: 11px; background: transparent; }")
				.arg(statusColor.red()).arg(statusColor.green()).arg(statusColor.blue()));

			// Populate machine checkboxes if list has changed
			const auto machines = ProfilesManager::instance().machines();
			const QString activeMachine = ProfilesManager::instance().activeMachineName();
			
			bool needsRefresh = (machineCheckboxes.size() != machines.size());
			if (!needsRefresh) {
				for (const auto &mp : machines) {
					if (!machineCheckboxes.contains(mp.name)) {
						needsRefresh = true;
						break;
					}
				}
			}
			
			if (needsRefresh) {
				machineCheckboxes.clear();
				// Clear old checkboxes
				QLayoutItem *child;
				while ((child = machineListLayout->takeAt(0)) != nullptr) {
					delete child->widget();
					delete child;
				}
				
				// Add checkbox for each machine
				for (const auto &mp : machines) {
					auto *checkbox = new QCheckBox(mp.name, machineListContainer);
					checkbox->setStyleSheet(QStringLiteral(
						"QCheckBox { color: #cfe3ff; font-size: 12px; background: transparent; spacing: 8px; padding: 3px 2px; }"
						"QCheckBox::indicator { width: 16px; height: 16px; }"
						"QCheckBox::indicator:unchecked { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.25); border-radius: 3px; }"
						"QCheckBox::indicator:checked { background: rgba(79,170,255,0.4); border: 1px solid rgba(79,170,255,0.5); border-radius: 3px; }"));
					
					// Check the active machine by default
					if (mp.name == activeMachine) {
						checkbox->setChecked(true);
					}
					
					machineCheckboxes[mp.name] = checkbox;
					machineListLayout->addWidget(checkbox);
				}
				
				// Add stretch at end to keep items at top
				machineListLayout->addStretch(1);
			}

			int selectedCount = 0;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					++selectedCount;
				}
			}
			machineSelectionSummary->setText(QStringLiteral("%1 selected").arg(selectedCount));
		};

		auto *floatingMachineUpdateTimer = new QTimer(&dlg);
		floatingMachineUpdateTimer->setInterval(500);
		connect(floatingMachineUpdateTimer, &QTimer::timeout, &dlg, updateFloatingMachine);
		floatingMachineUpdateTimer->start();
		updateFloatingMachine();

		auto updateMachineEditorHeader = [machineEditorTabs, machineEditorActiveBadge, machineEditorSaveBtn]() {
			const int idx = machineEditorTabs->currentIndex();
			if (idx >= 0) {
				machineEditorActiveBadge->setText(QStringLiteral("Editing: %1").arg(machineEditorTabs->tabText(idx)));
				machineEditorSaveBtn->setEnabled(true);
			} else {
				machineEditorActiveBadge->setText(QStringLiteral("No profile"));
				machineEditorSaveBtn->setEnabled(false);
			}
		};

		connect(machineEditorTabs, &QTabWidget::currentChanged, &dlg, [updateMachineEditorHeader](int) {
			updateMachineEditorHeader();
		});

		connect(machineSelectAllBtn, &QPushButton::clicked, &dlg, [&machineCheckboxes, updateFloatingMachine]() {
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value()) it.value()->setChecked(true);
			}
			updateFloatingMachine();
		});

		connect(machineClearBtn, &QPushButton::clicked, &dlg, [&machineCheckboxes, updateFloatingMachine]() {
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value()) it.value()->setChecked(false);
			}
			updateFloatingMachine();
		});

		connect(machineEditorSaveBtn, &QPushButton::clicked, &dlg, [this, machineEditorTabs, machineEditorSaveBtn]() {
			auto *tab = machineEditorTabs->currentWidget();
			if (!tab) return;
			auto *editor = tab->findChild<MachineProfileEditor*>();
			if (!editor) return;
			const QString originalName = tab->property("profileOriginalName").toString();
			auto updated = editor->collectProfile();
			if (updated.name.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Save Profile"), QStringLiteral("Profile name cannot be empty."));
				return;
			}

			if (!ProfilesManager::instance().updateMachine(originalName, updated)) {
				QMessageBox::warning(this, QStringLiteral("Save Profile"),
					QStringLiteral("Failed to save profile. A machine with that name may already exist."));
				return;
			}

			// Apply runtime settings if this is the active machine
			if (ProfilesManager::instance().activeMachineName() == updated.name) {
				const QJsonObject ex = updated.extras;
				lastGcodeSettings_.invertY = ex.value(QStringLiteral("invertY")).toBool(lastGcodeSettings_.invertY);
				lastGcodeSettings_.startFrom = laserapp::StartFrom(ex.value(QStringLiteral("startFrom")).toInt(int(lastGcodeSettings_.startFrom)));
				lastGcodeSettings_.useAbsolute = true;
				grblAutoHomeInAbsolute_ = ex.value(QStringLiteral("autoHomeAbsolute")).toBool(grblAutoHomeInAbsolute_);
				xtoolWifiAutoHomeInAbsolute_ = grblAutoHomeInAbsolute_;
				grblAutoUnlockAfterHome_ = ex.value(QStringLiteral("autoUnlockAfterHome")).toBool(grblAutoUnlockAfterHome_);
				if (grblBaudCombo_) {
					const QString baud = QString::number(ex.value(QStringLiteral("serialBaud")).toInt(115200));
					if (grblBaudCombo_->findText(baud) < 0) grblBaudCombo_->addItem(baud);
					grblBaudCombo_->setCurrentText(baud);
				}
				saveMachineType();
			}
			if (updated.name != originalName) {
				tab->setProperty("profileOriginalName", updated.name);
				machineEditorTabs->setTabText(machineEditorTabs->indexOf(tab), updated.name);
				if (ProfilesManager::instance().activeMachineName() == originalName)
					ProfilesManager::instance().setActiveMachine(updated.name);
				applyMachineProfileToCurrentSettings(updated.name);
			}

			// Visual feedback
			statusBar()->showMessage(QStringLiteral("Machine profile \"%1\" saved.").arg(updated.name), 3000);
			machineEditorSaveBtn->setText(QStringLiteral("Saved!"));
			QTimer::singleShot(1500, machineEditorSaveBtn, [machineEditorSaveBtn]() {
				machineEditorSaveBtn->setText(QStringLiteral("Save"));
			});
		});

		// Connect manage button to open profile editor(s) in a right-side compartment
		connect(floatingMachineManageBtn, &QPushButton::clicked, this, [this, &machineCheckboxes, &dlg, machineEditorPane, machineEditorTabs, machineEditorSaveBtn, updateMachineEditorHeader, floatingMachineWidget, positionFloatingOverlays]() {
			// Get selected machine names
			QStringList selectedMachines;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selectedMachines << it.key();
				}
			}
			
			if (selectedMachines.isEmpty()) {
				QMessageBox::information(&dlg, "No Selection", "Please select at least one machine to edit.");
				return;
			}

			machineEditorTabs->clear();

			for (const QString &machineName : selectedMachines) {
				auto mp = ProfilesManager::instance().machineByName(machineName);
				if (mp.name.isEmpty()) continue;

				auto *tab = new QWidget(machineEditorTabs);
				auto *tabLayout = new QVBoxLayout(tab);
				tabLayout->setContentsMargins(0, 0, 0, 0);
				tabLayout->setSpacing(0);

				auto *tabScroll = new QScrollArea(tab);
				tabScroll->setWidgetResizable(true);
				tabScroll->setFrameShape(QFrame::NoFrame);
				tabScroll->setStyleSheet(QStringLiteral(
					"QScrollArea { background: transparent; border: none; }"
					"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
					"QScrollBar::handle:vertical { background: rgba(79,170,255,0.4); border-radius: 4px; }"));

				auto *editor = new MachineProfileEditor(tabScroll);
				editor->setAccentColor(QColor(79, 170, 255));
				editor->loadProfile(mp);
				tabScroll->setWidget(editor);
				tabLayout->addWidget(tabScroll, 1);

				tab->setProperty("profileOriginalName", machineName);
				machineEditorTabs->addTab(tab, machineName);
			}

			if (machineEditorTabs->count() == 0) {
				QMessageBox::information(&dlg, "Profiles", "No editable profiles found for the selected machines.");
				return;
			}

			machineEditorTabs->tabBar()->setVisible(machineEditorTabs->count() > 1);
			machineEditorTabs->setCurrentIndex(0);
			updateMachineEditorHeader();
			machineEditorSaveBtn->setEnabled(true);

			machineEditorPane->setVisible(true);
			floatingMachineWidget->setProperty("targetWidth", 620);
			floatingMachineWidget->setProperty("targetHeight", 560);
			floatingMachineWidget->resize(620, 560);
			positionFloatingOverlays();
		});

		connect(machineEditorCloseBtn, &QPushButton::clicked, this, [machineEditorPane, machineEditorTabs, machineEditorActiveBadge, machineEditorSaveBtn, floatingMachineWidget, positionFloatingOverlays]() {
			machineEditorTabs->clear();
			machineEditorActiveBadge->setText(QStringLiteral("No profile"));
			machineEditorSaveBtn->setEnabled(false);
			machineEditorPane->setVisible(false);
			floatingMachineWidget->setProperty("targetWidth", 360);
			floatingMachineWidget->setProperty("targetHeight", 320);
			floatingMachineWidget->resize(360, 320);
			positionFloatingOverlays();
		});

		// --- Floating Tiling Overlay ---
		if (tilingAvailable) {
			floatingTilingWidget = new QWidget(viewerWithDrawer);
			floatingTilingWidget->setFocusPolicy(Qt::NoFocus);
			floatingTilingWidget->setAttribute(Qt::WA_TranslucentBackground, true);
			floatingTilingWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
			floatingTilingWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
			auto *floatingTilingLayout = new QVBoxLayout(floatingTilingWidget);
			floatingTilingLayout->setContentsMargins(12, 12, 12, 12);
			floatingTilingLayout->setSpacing(8);
			auto *tilingTitleLabel = new QLabel("Tiling", floatingTilingWidget);
			tilingTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
			floatingTilingLayout->addWidget(tilingTitleLabel);

			auto *tileSizeRow = new QHBoxLayout();
			tileSizeRow->setSpacing(6);
			auto *tileSizeLabel = new QLabel("Size:", floatingTilingWidget);
			tileSizeLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
			tileSizeRow->addWidget(tileSizeLabel);
			auto *floatTileWidthSpin = new QDoubleSpinBox(floatingTilingWidget);
			floatTileWidthSpin->setRange(10.0, 100000.0);
			floatTileWidthSpin->setDecimals(1);
			floatTileWidthSpin->setSuffix(" mm");
			floatTileWidthSpin->setValue(tileWidthSpin->value());
			floatTileWidthSpin->setFixedWidth(100);
			floatTileWidthSpin->setFixedHeight(28);
			floatTileWidthSpin->setStyleSheet(QStringLiteral(
				"QDoubleSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthSpin, &QDoubleSpinBox::setValue);
			connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), floatTileWidthSpin, &QDoubleSpinBox::setValue);
			tileSizeRow->addWidget(floatTileWidthSpin);
			auto *tileCrossLabel = new QLabel("×", floatingTilingWidget);
			tileCrossLabel->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");
			tileSizeRow->addWidget(tileCrossLabel);
			auto *floatTileHeightSpin = new QDoubleSpinBox(floatingTilingWidget);
			floatTileHeightSpin->setRange(10.0, 100000.0);
			floatTileHeightSpin->setDecimals(1);
			floatTileHeightSpin->setSuffix(" mm");
			floatTileHeightSpin->setValue(tileHeightSpin->value());
			floatTileHeightSpin->setFixedWidth(100);
			floatTileHeightSpin->setFixedHeight(28);
			floatTileHeightSpin->setStyleSheet(QStringLiteral(
				"QDoubleSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightSpin, &QDoubleSpinBox::setValue);
			connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), floatTileHeightSpin, &QDoubleSpinBox::setValue);
			tileSizeRow->addWidget(floatTileHeightSpin);
			tileSizeRow->addStretch(1);
			floatingTilingLayout->addLayout(tileSizeRow);

			auto *tileCurrentRow = new QHBoxLayout();
			tileCurrentRow->setSpacing(6);
			auto *tileCurrentLabel = new QLabel("Current Tile:", floatingTilingWidget);
			tileCurrentLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
			tileCurrentRow->addWidget(tileCurrentLabel);
			auto *floatTileColSpin = new QSpinBox(floatingTilingWidget);
			floatTileColSpin->setRange(1, tileColSpin->maximum());
			floatTileColSpin->setValue(tileColSpin->value());
			floatTileColSpin->setFixedWidth(60);
			floatTileColSpin->setFixedHeight(28);
			floatTileColSpin->setStyleSheet(QStringLiteral(
				"QSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColSpin, &QSpinBox::setValue);
			connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), floatTileColSpin, &QSpinBox::setValue);
			tileCurrentRow->addWidget(floatTileColSpin);
			auto *tileCommaLabel = new QLabel(",", floatingTilingWidget);
			tileCommaLabel->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");
			tileCurrentRow->addWidget(tileCommaLabel);
			auto *floatTileRowSpin = new QSpinBox(floatingTilingWidget);
			floatTileRowSpin->setRange(1, tileRowSpin->maximum());
			floatTileRowSpin->setValue(tileRowSpin->value());
			floatTileRowSpin->setFixedWidth(60);
			floatTileRowSpin->setFixedHeight(28);
			floatTileRowSpin->setStyleSheet(QStringLiteral(
				"QSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowSpin, &QSpinBox::setValue);
			connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), floatTileRowSpin, &QSpinBox::setValue);
			tileCurrentRow->addWidget(floatTileRowSpin);
			tileCurrentRow->addStretch(1);
			floatingTilingLayout->addLayout(tileCurrentRow);

			auto *tileNavRow = new QHBoxLayout();
			tileNavRow->setSpacing(6);
			auto *floatTilePrevBtn = new QPushButton("◀ Previous", floatingTilingWidget);
			auto *floatTileNextBtn = new QPushButton("Next ▶", floatingTilingWidget);
			auto tileNavBtnStyle = QStringLiteral(
				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "
				"border-radius: 6px; padding: 6px 12px; color: #b7dcff; font-size: 10px; font-weight: 500; }"
				"QPushButton:hover { background: rgba(79,170,255,0.35); }");
			floatTilePrevBtn->setStyleSheet(tileNavBtnStyle);
			floatTileNextBtn->setStyleSheet(tileNavBtnStyle);
			floatTilePrevBtn->setFixedHeight(30);
			floatTileNextBtn->setFixedHeight(30);
			connect(floatTilePrevBtn, &QPushButton::clicked, tilePrevBtn, &QToolButton::click);
			connect(floatTileNextBtn, &QPushButton::clicked, tileNextBtn, &QToolButton::click);
			tileNavRow->addWidget(floatTilePrevBtn);
			tileNavRow->addWidget(floatTileNextBtn);
			floatingTilingLayout->addLayout(tileNavRow);

			auto *floatTileGridLabel = new QLabel(floatingTilingWidget);
			floatTileGridLabel->setStyleSheet("QLabel { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "
				"border-radius: 5px; padding: 6px 10px; color: #9ac8ff; font-size: 10px; }");
			floatTileGridLabel->setText(tileGridLabel->text());
			auto updateFloatTileGridLabel = [tileGridLabel, floatTileGridLabel]() { 
				if (floatTileGridLabel) floatTileGridLabel->setText(tileGridLabel->text()); 
			};
			auto *floatTileGridSyncTimer = new QTimer(&dlg);
			floatTileGridSyncTimer->setInterval(250);
			connect(floatTileGridSyncTimer, &QTimer::timeout, &dlg, updateFloatTileGridLabel);
			floatTileGridSyncTimer->start();
			floatingTilingLayout->addWidget(floatTileGridLabel);

			auto *tilingFloatEnableTimer = new QTimer(&dlg);
			tilingFloatEnableTimer->setInterval(200);
			connect(tilingFloatEnableTimer, &QTimer::timeout, &dlg, [tilePrevBtn, tileNextBtn, floatTilePrevBtn, floatTileNextBtn]() {
				if (floatTilePrevBtn) floatTilePrevBtn->setEnabled(tilePrevBtn ? tilePrevBtn->isEnabled() : false);
				if (floatTileNextBtn) floatTileNextBtn->setEnabled(tileNextBtn ? tileNextBtn->isEnabled() : false);
			});
			tilingFloatEnableTimer->start();

			floatingTilingLayout->addStretch(1);
			floatingTilingWidget->setFixedSize(280, 260);
			floatingTilingWidget->setVisible(false);
		}

		// Connect floating overlay controls to main controls
		connect(floatingConsoleSendBtn, &QPushButton::clicked, this, [this, floatingConsoleInput]() {
			QString cmd = floatingConsoleInput->text().trimmed();
			if (!cmd.isEmpty()) { grbl_.sendImmediateLine(cmd); floatingConsoleInput->clear(); }
		});
		connect(floatingConsoleInput, &QLineEdit::returnPressed, floatingConsoleSendBtn, &QPushButton::click);

		connect(floatFrameBtn, &QPushButton::clicked, this, [this]() { frameActiveMachine(); });
		connect(floatFrameOutlineBtn, &QPushButton::clicked, this, [this]() { enqueueFrameOutline(); });
		connect(floatUnlockBtn, &QPushButton::clicked, this, [this]() { if (grblUnlockButton_) grblUnlockButton_->click(); });
		connect(floatHomeBtn, &QPushButton::clicked, this, [this, jogHome]() { if (jogHome) jogHome->click(); });
		connect(floatPauseBtn, &QPushButton::clicked, this, [this]() { if (grblPauseButton_) grblPauseButton_->click(); });
		connect(floatCancelBtn, &QPushButton::clicked, this, [this]() { if (grblCancelSendButton_) grblCancelSendButton_->click(); });
		connect(floatSendBtn, &QPushButton::clicked, this, [this, sendNowTab]() { if (sendNowTab) sendNowTab->trigger(); });

		// Sync console output
		auto updateFloatingConsole = [this, floatingConsoleOutput]() {
			if (grblConsoleLogMini_) {
				QString text = grblConsoleLogMini_->toPlainText();
				QStringList lines = text.split('\n');
				if (lines.size() > 80) lines = lines.mid(lines.size() - 80);
				floatingConsoleOutput->setPlainText(lines.join('\n'));
				floatingConsoleOutput->verticalScrollBar()->setValue(floatingConsoleOutput->verticalScrollBar()->maximum());
			}
		};
		auto *floatingConsoleUpdateTimer = new QTimer(&dlg);
		floatingConsoleUpdateTimer->setInterval(500);
		connect(floatingConsoleUpdateTimer, &QTimer::timeout, &dlg, updateFloatingConsole);
		floatingConsoleUpdateTimer->start();

		// Sync G-code output
		auto updateFloatingGcode = [floatingGcodeEdit, gcodeFloatInfoLabel, &gcodeActive]() {
			if (!gcodeActive.isEmpty()) {
				QStringList lines = gcodeActive.split('\n');
				int lineCount = lines.size();
				if (lineCount > 50) {
					lines = lines.mid(0, 20) + QStringList{"...", QString("(%1 lines total)").arg(lineCount), "..."} + lines.mid(lineCount - 15);
				}
				floatingGcodeEdit->setPlainText(lines.join('\n'));
				gcodeFloatInfoLabel->setText(QString("%1 lines").arg(lineCount));
			} else {
				floatingGcodeEdit->setPlainText("G-code will appear here...");
				gcodeFloatInfoLabel->setText("Waiting for G-code");
			}
		};
		auto *floatingGcodeUpdateTimer = new QTimer(&dlg);
		floatingGcodeUpdateTimer->setInterval(1000);
		connect(floatingGcodeUpdateTimer, &QTimer::timeout, &dlg, updateFloatingGcode);
		floatingGcodeUpdateTimer->start();

		// --- Floating Warnings Overlay ---
		// Reparent and configure warnRow as a floating widget at the top of the viewer
		warnRow->setParent(viewerWithDrawer);
		warnRow->setFocusPolicy(Qt::NoFocus);
		warnRow->setAttribute(Qt::WA_TranslucentBackground, false);
		warnRow->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		warnRow->setStyleSheet(
			"#processJobWarnings { background: rgba(255,196,0,0.10); border: 1px solid rgba(255,196,0,0.25); border-radius: 8px; padding: 6px; }");
		warnRow->raise(); // Ensure it's on top
		warnRow->setVisible(false); // Initially hidden, updateWarningsUi will show if needed



		grid->addWidget(viewerWithDrawer, 0, 0, 1, 3);

		if (tilingBox) {

			tilingBox->setVisible(false);

		}



		grid->setColumnStretch(0, 1);

		grid->setColumnStretch(1, 1);

		grid->setColumnStretch(2, 0);

		grid->setColumnStretch(3, 0);

		grid->setRowStretch(0, 1);



		layout->addWidget(processBody, 1);




			dlg.setStyleSheet(QStringLiteral(

			"#processJobDialog { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0d1118, stop:1 #0a0e14); }"

			"#processJobDivider { color: rgba(255,255,255,0.08); }"

			"#processJobHeader QLabel { color: #e6f0ff; }"

			"#processJobWarnings { background: rgba(255,196,0,0.10); border: 1px solid rgba(255,196,0,0.25); border-radius: 8px; padding: 6px; }"

			"#processJobPreview { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.08); border-radius: 12px; padding: 4px; }"

			"#processJobControlPanel { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.08); border-radius: 10px; }"

			"#processJobDialog QTabBar::tab { background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); border-radius: 999px; padding: 6px 14px; margin-right: 6px; color: #8cb8e0; font-weight: 600; }"

			"#processJobDialog QTabBar::tab:selected { background: rgba(79,170,255,0.20); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"

			"#processJobDialog QTabBar::tab:hover:!selected { background: rgba(79,170,255,0.12); color: #b7dcff; }"

			"#processJobDialog QGroupBox { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.10); border-radius: 8px; margin-top: 6px; }"

			"#processJobDialog QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 6px; color: #cfe3ff; }"

			"#processJobAdvancedRow QPushButton { min-height: 22px; padding: 3px 8px; font-size: 12px; border-radius: 6px; background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); }"

			"#processJobAdvancedRow QPushButton:hover { background: rgba(255,255,255,0.10); }"

			// Input controls styling

			"#processJobControlPanel QSpinBox, #processJobControlPanel QDoubleSpinBox, #processJobControlPanel QComboBox {"

			" background: rgba(0,0,0,0.25); border: 1px solid rgba(79,170,255,0.2); border-radius: 6px; padding: 4px 8px; color: #e6f0ff; }"

			"#processJobControlPanel QSpinBox:focus, #processJobControlPanel QDoubleSpinBox:focus, #processJobControlPanel QComboBox:focus {"

			" border-color: rgba(79,170,255,0.5); }"

			"#processJobControlPanel QSpinBox::up-button, #processJobControlPanel QDoubleSpinBox::up-button,"

			"#processJobControlPanel QSpinBox::down-button, #processJobControlPanel QDoubleSpinBox::down-button {"

			" background: rgba(79,170,255,0.1); border: none; border-radius: 2px; }"

			"#processJobControlPanel QSpinBox::up-button:hover, #processJobControlPanel QDoubleSpinBox::up-button:hover,"

			"#processJobControlPanel QSpinBox::down-button:hover, #processJobControlPanel QDoubleSpinBox::down-button:hover {"

			" background: rgba(79,170,255,0.25); }"

			"#processJobControlPanel QCheckBox { color: #cfe3ff; spacing: 6px; }"

			"#processJobControlPanel QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; "

			" background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.3); }"

			"#processJobControlPanel QCheckBox::indicator:checked { background: rgba(79,170,255,0.4); border-color: rgba(79,170,255,0.6); }"

			"#processJobControlPanel QLabel { color: #9ac8ff; }"

			"QDialog QToolButton[subtle=\"true\"] { background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); color: #cfe3ff; padding: 2px 10px; }"

			"QDialog QToolButton[subtle=\"true\"]:hover { background: rgba(255,255,255,0.10); }"

			"#processJobDialog QPushButton, #processJobDialog QToolButton { padding: 6px 14px; min-height: 30px; border-radius: 999px; }"

			"QDialog QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

			"QDialog QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

			"QDialog QPushButton:hover, QDialog QToolButton:hover { background: rgba(255,255,255,0.12); border-color: rgba(255,255,255,0.28); }"

			"QDialog QPushButton[primary=\"true\"], QDialog QToolButton[primary=\"true\"] {"

			" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(64,180,255,0.95), stop:1 rgba(52,120,240,0.95));"

			" border: 1px solid rgba(120,200,255,0.9); color: white; font-weight: 600; }"

			"QDialog QPushButton[primary=\"true\"]:hover, QDialog QToolButton[primary=\"true\"]:hover {"

			" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(80,200,255,1.0), stop:1 rgba(64,140,255,1.0)); }"

			"QDialog QPushButton[secondary=\"true\"] {"

			" background: transparent; border: 1px solid rgba(255,255,255,0.18); color: #cfe3ff; }"

			"QDialog QPushButton[secondary=\"true\"]:hover {"

			" background: rgba(255,255,255,0.08); }"

			"QDialog QToolButton[warningBadge=\"true\"] {"

			" background: rgba(255, 196, 0, 0.18); border: 1px solid rgba(255,196,0,0.6); color: #ffd27a; font-weight: 600; }"

			"QDialog QToolButton[warningBadge=\"true\"]:hover {"

			" background: rgba(255, 196, 0, 0.28); }"

			// Overlay combo boxes (Start From / Job Origin - above preview canvas)
			"#processJobPreview QComboBox {"
			" background: rgba(0,0,0,0.25);"
			" border: 1px solid rgba(79,170,255,0.2);"
			" border-radius: 6px;"
			" padding: 4px 8px;"
			" color: #e6f0ff;"
			" min-height: 18px;"
			" font-size: 12px;"
			"}"
			"#processJobPreview QComboBox:hover {"
			" border-color: rgba(79,170,255,0.5);"
			"}"
			"#processJobPreview QComboBox::drop-down {"
			" border: none;"
			" width: 16px;"
			"}"
			"#processJobPreview QComboBox::down-arrow {"
			" image: none;"
			" border-left: 4px solid transparent;"
			" border-right: 4px solid transparent;"
			" border-top: 5px solid rgba(230,240,255,0.6);"
			" margin-right: 4px;"
			"}"
			"#processJobPreview QComboBox QAbstractItemView {"
			" background: rgba(20, 24, 32, 245);"
			" border: 1px solid rgba(79,170,255,0.3);"
			" color: #e6f0ff;"
			" selection-background-color: rgba(56,189,248,0.25);"
			"}"

			"#processJobDialog QPushButton[chip=true], #processJobDialog QToolButton[chip=true] {"

			" color: #e6edf3; background-color: rgba(20, 24, 32, 200);"

			" border: 1px solid rgba(148, 163, 184, 0.25); border-radius: 9px; padding: 2px 8px; min-height: 0px; }"

			"#processJobDialog QPushButton[chip=true]:hover, #processJobDialog QToolButton[chip=true]:hover {"

			" background-color: rgba(20, 24, 32, 200); border-color: rgba(148, 163, 184, 0.25); }"

			"#processJobDialog QPushButton[chipActive=true], #processJobDialog QToolButton[chipActive=true] {"

			" background-color: rgba(56,189,248,0.25); border: 1px solid rgba(56,189,248,0.6); }"

		));

		applyChipProps(modePillBtn, previewModeIndex == 1);

		applyChipProps(machineChip, false);

		applyChipProps(areaChip, false);

		applyChipProps(fitChip, false);



		auto saveGcode = [this, &gcodeActive] {

			const QString path = QFileDialog::getSaveFileName(

				this,

				"Save G-code",

				QFileInfo(currentPath_).absolutePath(),

				"G-code (*.gcode *.nc);;All Files (*.*)");

			if (path.isEmpty()) {

				return;

			}

			QSaveFile file(path);

			if (!file.open(QIODevice::WriteOnly)) {

				QMessageBox::critical(this, "Save Failed", QString("Failed to write file:\n%1").arg(path));

				return;

			}

			const QByteArray bytes = gcodeActive.toUtf8();

			if (file.write(bytes) != bytes.size() || !file.commit()) {

				QMessageBox::critical(this, "Save Failed",
					QStringLiteral("Failed while writing the file. Check disk space and permissions."));

				return;

			}

			statusBar()->showMessage("G-code saved.", 2000);

		};

		connect(saveGcodeTab, &QAction::triggered, this, [saveGcode]() {

			saveGcode();

		});

		// Button bar Save/Close connections
		connect(printPreviewBtn, &QPushButton::clicked, this, &MainWindow::printPreviewToolpath);
		connect(printGcodeBtn, &QPushButton::clicked, this, [this, &gcodeActive]() {
			printGcodeText(gcodeActive);
		});
		connect(saveBtn, &QPushButton::clicked, this, [saveGcode]() { saveGcode(); });
		connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);

		connect(sendXtoolTab, &QAction::triggered, this, [this, &gcodeActive, &warningsActive] {

			sendGcodeToXtoolWifi(gcodeActive, warningsActive);

		});

		connect(wifiStartStream, &QAction::triggered, this, [this]() {

			xtoolWifiStartMode_ = 0;

			saveMachineType();

		});

		connect(wifiStartUploadOnly, &QAction::triggered, this, [this]() {

			xtoolWifiStartMode_ = 1;

			saveMachineType();

		});



		// Helper lambda to get all selected machine names (for multi-machine sending)
		auto getSelectedMachines = [&machineCheckboxes]() -> QStringList {
			QStringList selected;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selected << it.key();
				}
			}
			return selected;
		};

		auto queueProcessJob = [this, &gcodeActive, &warningsActive, getSelectedMachines, &automaticAlignmentApplied, &perMachineGcode, &perMachineWarnings](bool startNow) {
			if (automaticAlignmentApplied && automaticPartAlignment_.active
				&& automaticPartAlignment_.reviewRequired && !automaticPartAlignment_.accepted) {
				QMessageBox::information(
					this,
					QStringLiteral("Alignment Review Required"),
					QStringLiteral("Review the automatic alignment before sending. Accept it, retry it, or use the original job for this run."));
				return;
			}
			const SendMethod method = activeMachinePreferredSendMethod();
			if (method != SendMethod::XtoolWifi && !supportsLiveSerial()) {
				QMessageBox::information(
					this,
					QStringLiteral("Send to Machine"),
					supportsOfflineUpload()
						? QStringLiteral("Live serial mode is unavailable for the active machine. Use 'Upload to USB/External Device...' for offline transfer.")
						: QStringLiteral("Live serial mode is unavailable for the active machine on this device."));
				return;
			}

			// Route through active streaming controller if available (Smoothie, etc.)
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected
					&& ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					if (ctrl->isSending()) {
						QMessageBox::information(this, QStringLiteral("Send to Machine"),
							QString(QStringLiteral("%1 is already processing.")).arg(ctrl->displayName()));
						return;
					}
					ctrl->sendProgram(gcodeActive);
					statusBar()->showMessage(QString(QStringLiteral("%1: Sending job...")).arg(ctrl->displayName()), 5000);
					return;
				}
			}

			// Route through xTool WiFi if connected
			if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
				sendGcodeToXtoolWifi(gcodeActive, warningsActive);
				return;
			}

			if (!grbl_.isConnected()) {

				QMessageBox::information(this, "Send to Machine", "Not connected to any machine.");

				return;

			}

			if (grbl_.isSending()) {

				QMessageBox::information(this, "Send to Machine", "Current machine is already processing.");

				return;

			}

			// ------------------------------------------------------------------
			// Multi-machine dispatch: if layers have per-machine assignments and
			// we generated separate gcode per machine, enqueue a job for each.
			// ------------------------------------------------------------------
			if (perMachineGcode.size() > 1) {
				int dispatched = 0;
				// activeName matches the key used by splitDocByMachineAssignment for
				// layers with empty machineAssignment — session label of active session.
				const QString activeName = (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblSessions_.size())
					? (grblSessions_[grblActiveIndex_]->label.isEmpty()
						? QStringLiteral("Controller %1").arg(grblSessions_[grblActiveIndex_]->id)
						: grblSessions_[grblActiveIndex_]->label)
					: ProfilesManager::instance().activeMachineName();

				for (auto it = perMachineGcode.constBegin(); it != perMachineGcode.constEnd(); ++it) {
					const QString &machineName = it.key();
					const QString &machineGcode = it.value();
					const QString machineWarnings = perMachineWarnings.value(machineName);

					if (machineGcode.trimmed().isEmpty())
						continue;

					// Find a GRBL session whose label matches this machine name.
					int targetSessionIdx = -1;
					for (int si = 0; si < grblSessions_.size(); ++si) {
						if (grblSessions_[si]->label.compare(machineName, Qt::CaseInsensitive) == 0) {
							targetSessionIdx = si;
							break;
						}
					}

					// If no session label matches, use the active session for the active
					// machine; skip other machines (they'll need a matching session).
					if (targetSessionIdx < 0) {
						if (machineName == activeName) {
							targetSessionIdx = grblActiveIndex_;
						} else {
							grbl_.onLogLine(QString("[warning] No connected session found for machine \"%1\" — skipping its layers.").arg(machineName));
							continue;
						}
					}

					if (targetSessionIdx < 0 || targetSessionIdx >= grblSessions_.size())
						continue;

					auto &session = *grblSessions_[targetSessionIdx];
					if (!session.controller || !session.controller->isConnected()) {
						grbl_.onLogLine(QString("[warning] Machine \"%1\" is not connected — skipping.").arg(machineName));
						continue;
					}

					if (!machineWarnings.trimmed().isEmpty()) {
						session.controller->onLogLine(QString("[warning] %1").arg(machineWarnings.trimmed()));
					}

					// Build job name indicating which machine's layers this is for.
					const QString jobName = QString("Process Job → %1").arg(machineName);

					// Enqueue directly on the target session's queue.
					QDir dir(grblJobsDirPath());
					if (!dir.exists()) dir.mkpath(QStringLiteral("."));

					QString gcodeToQueue = machineGcode;
					if (machineType_ == laserapp::MachineType::GrblLaser && grblAirAssistM8_) {
						QString wrapped;
						wrapped.reserve(gcodeToQueue.size() + 16);
						wrapped += QStringLiteral("M8\n");
						wrapped += gcodeToQueue;
						if (!wrapped.endsWith('\n')) wrapped += QChar('\n');
						wrapped += QStringLiteral("M9\n");
						gcodeToQueue = wrapped;
					}

					GrblJob job;
					job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
					job.name = jobName;
					job.gcodePath = dir.filePath(job.id + QStringLiteral(".gcode"));
					job.totalLines = cleanGcodeLinesForQueue(gcodeToQueue).size();
					job.resumeLine = 0;
					job.fileFingerprint = qHash(gcodeToQueue.left(1024)) ^ quint64(gcodeToQueue.size());

					QSaveFile f(job.gcodePath);
					if (!f.open(QIODevice::WriteOnly)) continue;
					const QByteArray bytes = gcodeToQueue.toUtf8();
					if (f.write(bytes) != bytes.size() || !f.commit()) continue;

					if (startNow)
						session.queue.insert(0, job);
					else
						session.queue.push_back(job);

					++dispatched;
				}

				if (dispatched > 0) {
					flushGrblQueueCheckpoint();
					updateGrblQueueUi();
					statusBar()->showMessage(QString("Dispatched %1 job%2 to %3 machine%4.")
						.arg(dispatched).arg(dispatched > 1 ? "s" : "")
						.arg(perMachineGcode.size()).arg(perMachineGcode.size() > 1 ? "s" : ""), 3000);

					if (startNow) {
						// Start all sessions that have queued jobs.
						for (int si = 0; si < grblSessions_.size(); ++si) {
							auto &s = *grblSessions_[si];
							if (!s.queue.isEmpty() && s.controller && s.controller->isConnected() && !s.controller->isSending()) {
								// Temporarily switch active session to start its queue.
								const int prevIdx = grblActiveIndex_;
								grblActiveIndex_ = si;
								sleepGuard_.acquire();
								startNextGrblJobIfAny();
								grblActiveIndex_ = prevIdx;
							}
						}
						updateGrblQueueUi();
						flushGrblQueueCheckpoint();
					}
				} else {
					QMessageBox::information(this, "Send to Machine", "No jobs could be dispatched — check machine connections.");
				}
				return;
			}

			if (!warningsActive.trimmed().isEmpty()) {

				grbl_.onLogLine(QString("[warning] %1").arg(warningsActive.trimmed()));

			}

			// Get selected machines for batch sending
			QStringList selectedMachines = getSelectedMachines();
			
			if (selectedMachines.isEmpty()) {
				QMessageBox::warning(this, "Machine Selection", "Please select at least one machine to send to.");
				return;
			}

			// If multiple machines selected, send to each one sequentially
			if (selectedMachines.size() > 1) {
				grbl_.onLogLine(QString("[info] Sending job to %1 machines: %2").arg(selectedMachines.size()).arg(selectedMachines.join(", ")));
				
				// Queue the job with a note about multi-machine sending
				QString jobName = QString("Process Job → %1 machines").arg(selectedMachines.size());
				enqueueGrblGcodeJob(jobName, gcodeActive, startNow);
				
				statusBar()->showMessage(QString("Sending job to %1 machine%2…").arg(selectedMachines.size()).arg(selectedMachines.size() > 1 ? "s" : ""), 3000);
			} else {
				// Single machine: use standard send
				// Apply the selected machine profile first
				if (!selectedMachines.isEmpty()) {
					const QString selectedMachine = selectedMachines.first();
					const QString activeMachine = ProfilesManager::instance().activeMachineName();
					if (selectedMachine != activeMachine) {
						applyMachineProfileToCurrentSettings(selectedMachine);
					}
				}
				
				enqueueGrblGcodeJob("Process Job", gcodeActive, startNow);
				statusBar()->showMessage(startNow ? "Sending job to machine…" : "Queued job for machine…", 2000);
			}

		};

		auto refreshSendModeUi = [this, sendMenuBtnTab, sendNowTab, queueActionTab, sendXtoolTab,
			wifiStartStream, wifiStartUploadOnly, saveGcodeTab, sendOfflineUploadTab]() {
			const SendMethod preferred = activeMachinePreferredSendMethod();
			const bool wifiMode = preferred == SendMethod::XtoolWifi;
			const bool liveSerial = supportsLiveSerial();
			const bool offlineUpload = supportsOfflineUpload();

			sendNowTab->setVisible(wifiMode || liveSerial);
			queueActionTab->setVisible(liveSerial);
			sendXtoolTab->setVisible(wifiMode);
			wifiStartStream->setVisible(wifiMode);
			wifiStartUploadOnly->setVisible(wifiMode);

#ifdef Q_OS_ANDROID
			if (sendOfflineUploadTab) {
				sendOfflineUploadTab->setVisible(offlineUpload);
			}
#else
			Q_UNUSED(sendOfflineUploadTab);
			Q_UNUSED(offlineUpload);
#endif

			if (wifiMode) {
				sendMenuBtnTab->setDefaultAction(sendXtoolTab);
				sendMenuBtnTab->setText(QStringLiteral("Send Wi-Fi ▾"));
			} else if (liveSerial) {
				sendMenuBtnTab->setDefaultAction(sendNowTab);
				sendMenuBtnTab->setText(QStringLiteral("Send ▾"));
#ifdef Q_OS_ANDROID
			} else if (sendOfflineUploadTab && offlineUpload) {
				sendMenuBtnTab->setDefaultAction(sendOfflineUploadTab);
				sendMenuBtnTab->setText(QStringLiteral("Upload ▾"));
#endif
			} else {
				sendMenuBtnTab->setDefaultAction(saveGcodeTab);
				sendMenuBtnTab->setText(QStringLiteral("Export ▾"));
			}
		};

		connect(sendMenuTab, &QMenu::aboutToShow, this, refreshSendModeUi);
		refreshSendModeUi();

#ifdef Q_OS_ANDROID
		if (sendOfflineUploadTab) {
			connect(sendOfflineUploadTab, &QAction::triggered, this, [this, &gcodeActive]() {
				if (gcodeActive.trimmed().isEmpty()) {
					QMessageBox::information(this, QStringLiteral("Offline Upload"),
						QStringLiteral("No G-code available to upload. Click Update first."));
					return;
				}

				QString base = QFileInfo(currentPath_).completeBaseName().trimmed();
				if (base.isEmpty()) {
					base = QStringLiteral("axisglam-job");
				}
				const QString suggestedName = QStringLiteral("%1-%2.gcode")
					.arg(base)
					.arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));

				if (!laserapp::AndroidUsbSerialBridge::saveAndShareFile(suggestedName, gcodeActive.toUtf8())) {
					QMessageBox::warning(this, QStringLiteral("Offline Upload Failed"),
						QStringLiteral("Could not prepare/share the G-code file on Android."));
					return;
				}
				statusBar()->showMessage(QStringLiteral("G-code exported for offline upload."), 3000);
			});
		}
#endif

		connect(sendNowTab, &QAction::triggered, this, [queueProcessJob]() {

			queueProcessJob(true);

		});

		connect(queueActionTab, &QAction::triggered, this, [queueProcessJob]() {

			queueProcessJob(false);

		});



		// Restore machine control docks when dialog closes

		QObject::connect(&dlg, &QDialog::finished, this, [this, dockStateBefore, embeddedDocks, grblConnectionWasVisible]() {

			for (const auto &state : embeddedDocks) {

				if (!state.dock) continue;

				state.dock->setParent(this);

				state.dock->setFeatures(state.features);

				if (state.wasFloating) {

					state.dock->setFloating(true);

				}

				state.dock->setVisible(state.wasVisible);


			}

			restoreState(dockStateBefore);

			if (grblConnectionDock_) grblConnectionDock_->setVisible(grblConnectionWasVisible);

			syncDockToggleActionsFromVisibility();

			if (preview_) {

				preview_->clearJobBoundsRect();

			}

		});

	dlg.exec();
}
