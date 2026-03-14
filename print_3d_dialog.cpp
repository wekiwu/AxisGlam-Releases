// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "print_3d_dialog.h"

#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QSettings>
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPortInfo>
#endif
#include <QScrollBar>
#include <QStyle>
#include <QFile>
#include <QThread>

#if !defined(__ANDROID__)
#include "gl_3d_preview.h"
#endif

namespace laserapp {

Print3dDialog::Print3dDialog(QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("3D Print \u2014 Slice & Send"));
	setWindowFlags(Qt::Window); // full window chrome (maximize/minimize buttons)
	setMinimumSize(900, 600);
	buildUi();
	loadSettings();
	updateConnectionUi();
	updateSliceUi();

	// Slicer signals
	connect(&slicer_, &SlicerBridge::slicingStarted, this, [this](const QString &f) {
		appendLog(QStringLiteral("Slicing %1 \u2026").arg(QFileInfo(f).fileName()));
		sliceProgress_->setRange(0, 0);
	});
	connect(&slicer_, &SlicerBridge::slicingProgress, this, [this](const QString &line) {
		sliceStatusLabel_->setText(line);
	});
	connect(&slicer_, &SlicerBridge::slicingFinished, this, &Print3dDialog::onSlicingFinished);

	// Printer signals
	connect(&printer_, &MarlinController::connectionStateChanged, this, [this](laserapp::ConnectionState) {
		updateConnectionUi();
		updateSliceUi();
	});
	connect(&printer_, &MarlinController::logMessage, this, [this](const QString &msg) {
		appendLog(msg);
	});
	connect(&printer_, &MarlinController::jobProgress, this, [this](int sentLines, int totalLines) {
		const double pct = (totalLines > 0) ? (100.0 * sentLines / totalLines) : 0.0;
		printProgress_->setRange(0, 100);
		printProgress_->setValue(static_cast<int>(pct));
		printStatusLabel_->setText(QStringLiteral("Printing %1%  (line %2/%3)").arg(
			QString::number(pct, 'f', 1), QString::number(sentLines), QString::number(totalLines)));
	});
	connect(&printer_, &MarlinController::jobFinished, this, [this](bool ok, const QString &msg) {
		printProgress_->setRange(0, 100);
		printProgress_->setValue(ok ? 100 : 0);
		printStatusLabel_->setText(ok ? QStringLiteral("Print complete!") : QStringLiteral("Print failed: %1").arg(msg));
		appendLog(ok ? QStringLiteral("\u2713 Job finished successfully") : QStringLiteral("\u2717 Job failed: %1").arg(msg));
		sendBtn_->setEnabled(!lastGcode_.isEmpty());
		cancelBtn_->setEnabled(false);
	});
	connect(&printer_, &MarlinController::thermalStateUpdated, this, [this](const ThermalState &ts) {
		auto ext = ts.extruder(0);
		auto bed = ts.bed();
		const QString info = QStringLiteral("Extruder: %1\u00B0/%2\u00B0  Bed: %3\u00B0/%4\u00B0")
			.arg(QString::number(ext.current, 'f', 1), QString::number(ext.target, 'f', 1),
			     QString::number(bed.current, 'f', 1), QString::number(bed.target, 'f', 1));
		if (tempLabel_) tempLabel_->setText(info);
	});
}

Print3dDialog::~Print3dDialog()
{
	saveSettings();
	if (printer_.isConnected())
		printer_.disconnect();
}

// buildUi() is defined in print_3d_dialog_ui.cpp

// ---------------------------------------------------------------------------
// Settings persistence
// ---------------------------------------------------------------------------

void Print3dDialog::loadSettings()
{
	QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	s.beginGroup(QStringLiteral("Print3D"));
	backendCombo_->setCurrentIndex(s.value(QStringLiteral("backend"), 0).toInt());
	slicerPathEdit_->setText(s.value(QStringLiteral("slicerPath")).toString());
	profilePathEdit_->setText(s.value(QStringLiteral("profilePath")).toString());
	filamentPresetCombo_->setCurrentIndex(s.value(QStringLiteral("filamentPreset"), 0).toInt());
	layerHeightSpin_->setValue(s.value(QStringLiteral("layerHeight"), 0.2).toDouble());
	firstLayerHeightSpin_->setValue(s.value(QStringLiteral("firstLayerHeight"), 0.3).toDouble());
	nozzleSpin_->setValue(s.value(QStringLiteral("nozzleDiameter"), 0.4).toDouble());
	infillSpin_->setValue(s.value(QStringLiteral("infill"), 20.0).toDouble());
	wallsSpin_->setValue(s.value(QStringLiteral("walls"), 3).toInt());
	extruderTempSpin_->setValue(s.value(QStringLiteral("extruderTemp"), 200.0).toDouble());
	bedTempSpin_->setValue(s.value(QStringLiteral("bedTemp"), 60.0).toDouble());
	printSpeedSpin_->setValue(s.value(QStringLiteral("printSpeed"), 50.0).toDouble());
	baudCombo_->setCurrentText(s.value(QStringLiteral("baudRate"), QStringLiteral("115200")).toString());
	const QString lastPort = s.value(QStringLiteral("lastPort")).toString();
	if (!lastPort.isEmpty()) {
		int idx = portCombo_->findText(lastPort);
		if (idx >= 0) portCombo_->setCurrentIndex(idx);
	}
	s.endGroup();
}

void Print3dDialog::saveSettings()
{
	QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	s.beginGroup(QStringLiteral("Print3D"));
	s.setValue(QStringLiteral("backend"), backendCombo_->currentIndex());
	s.setValue(QStringLiteral("slicerPath"), slicerPathEdit_->text());
	s.setValue(QStringLiteral("profilePath"), profilePathEdit_->text());
	s.setValue(QStringLiteral("filamentPreset"), filamentPresetCombo_->currentIndex());
	s.setValue(QStringLiteral("layerHeight"), layerHeightSpin_->value());
	s.setValue(QStringLiteral("firstLayerHeight"), firstLayerHeightSpin_->value());
	s.setValue(QStringLiteral("nozzleDiameter"), nozzleSpin_->value());
	s.setValue(QStringLiteral("infill"), infillSpin_->value());
	s.setValue(QStringLiteral("walls"), wallsSpin_->value());
	s.setValue(QStringLiteral("extruderTemp"), extruderTempSpin_->value());
	s.setValue(QStringLiteral("bedTemp"), bedTempSpin_->value());
	s.setValue(QStringLiteral("printSpeed"), printSpeedSpin_->value());
	s.setValue(QStringLiteral("baudRate"), baudCombo_->currentText());
	s.setValue(QStringLiteral("lastPort"), portCombo_->currentText());
	s.endGroup();
}

// ---------------------------------------------------------------------------
// Backend / Filament preset changes
// ---------------------------------------------------------------------------

void Print3dDialog::onBackendChanged(int index)
{
	const auto backend = static_cast<SlicerBackend>(backendCombo_->itemData(index).toInt());
	// Page 0 = built-in, page 1 = external
	slicerConfigStack_->setCurrentIndex(backend == SlicerBackend::BuiltIn ? 0 : 1);
	updateSliceUi();
}

void Print3dDialog::onFilamentPresetChanged(int index)
{
	applyFilamentPreset(index);
}

void Print3dDialog::applyFilamentPreset(int index)
{
	if (index < 0 || index >= kFilamentPresetCount) return; // "Custom" — don't change anything
	const auto &p = kFilamentPresets[index];
	extruderTempSpin_->setValue(p.extruderTemp);
	bedTempSpin_->setValue(p.bedTemp);
	printSpeedSpin_->setValue(p.printSpeed);
}

// ---------------------------------------------------------------------------
// Browse actions
// ---------------------------------------------------------------------------

void Print3dDialog::browseModelFile()
{
	const QString path = QFileDialog::getOpenFileName(
		this, QStringLiteral("Select 3D Model"),
		lastModelPath_.isEmpty() ? QDir::homePath() : QFileInfo(lastModelPath_).absolutePath(),
		QStringLiteral("3D Models (*.stl *.obj);;STL Files (*.stl);;OBJ Files (*.obj);;All Files (*)"));
	if (path.isEmpty()) return;
	loadModelPath(path);
}

bool Print3dDialog::loadModelPath(const QString &path)
{
	if (path.trimmed().isEmpty()) {
		return false;
	}

	modelPathEdit_->setText(path);
	lastModelPath_ = path;
	lastGcode_.clear(); // clear any previous G-code

	// Load mesh for 3D preview
	auto result = loadMeshFromFile(path);
	if (result.ok()) {
		loadedMesh_ = std::move(result.mesh);
		showMeshInPreview();
		const int triCount = loadedMesh_.triangleCount();
		const QString info = QStringLiteral("Model loaded: %1  (%2 triangles)")
			.arg(QFileInfo(path).fileName()).arg(triCount);
		sliceStatusLabel_->setText(info);
		if (meshInfoLabel_)
			meshInfoLabel_->setText(QStringLiteral("%1 triangles").arg(triCount));
		appendLog(info);
		if (!result.warning.isEmpty())
			appendLog(QStringLiteral("Warning: %1").arg(result.warning));
		updateSliceUi();
		return true;
	}

	loadedMesh_ = TriangleMesh{};
	sliceStatusLabel_->setText(QStringLiteral("Failed to load: %1").arg(result.error));
	if (meshInfoLabel_)
		meshInfoLabel_->setText(QStringLiteral("Load failed"));
	appendLog(QStringLiteral("\u2717 Model load error: %1").arg(result.error));
	updateSliceUi();
	return false;
}

void Print3dDialog::browseGcodeFile()
{
	const QString path = QFileDialog::getOpenFileName(
		this, QStringLiteral("Load Pre-Sliced G-code"),
		lastModelPath_.isEmpty() ? QDir::homePath() : QFileInfo(lastModelPath_).absolutePath(),
		QStringLiteral("G-code Files (*.gcode *.gco *.g);;All Files (*)"));
	if (path.isEmpty()) return;

	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Load G-code"),
			QStringLiteral("Could not open file:\n%1").arg(file.errorString()));
		return;
	}
	lastGcode_ = QString::fromUtf8(file.readAll());
	modelPathEdit_->setText(path);

	const int lines = lastGcode_.count(QLatin1Char('\n'));
	sliceStatusLabel_->setText(QStringLiteral("G-code loaded: %1  (%2 lines)")
		.arg(QFileInfo(path).fileName()).arg(lines));
	printStatusLabel_->setText(QStringLiteral("G-code ready. Connect printer and send."));
	sliceProgress_->setRange(0, 100);
	sliceProgress_->setValue(100);
	appendLog(QStringLiteral("Loaded pre-sliced G-code: %1 (%2 lines)").arg(path).arg(lines));
	updateSliceUi();
}

void Print3dDialog::browseSlicerPath()
{
	const QString path = QFileDialog::getOpenFileName(
		this, QStringLiteral("Select Slicer Executable"),
		slicerPathEdit_->text().isEmpty() ? QStringLiteral("C:/Program Files") : QFileInfo(slicerPathEdit_->text()).absolutePath(),
		QStringLiteral("Executables (*.exe);;All Files (*)"));
	if (!path.isEmpty())
		slicerPathEdit_->setText(path);
}

void Print3dDialog::browseProfilePath()
{
	const QString path = QFileDialog::getOpenFileName(
		this, QStringLiteral("Select Slicer Profile"),
		profilePathEdit_->text().isEmpty() ? QDir::homePath() : QFileInfo(profilePathEdit_->text()).absolutePath(),
		QStringLiteral("Profile Files (*.ini *.json *.cfg);;All Files (*)"));
	if (!path.isEmpty())
		profilePathEdit_->setText(path);
}

void Print3dDialog::detectSlicers()
{
	appendLog(QStringLiteral("Searching for installed slicers\u2026"));
	const auto found = SlicerBridge::detectInstalledSlicers();
	if (found.isEmpty()) {
		appendLog(QStringLiteral("No external slicers found. The built-in slicer works without them."));
		QMessageBox::information(this, QStringLiteral("Auto-Detect"),
			QStringLiteral("No external slicers found.\n\n"
			"You can use the AxisGlam Built-in slicer, or install:\n"
			"\u2022 PrusaSlicer (prusa3d.com)\n"
			"\u2022 OrcaSlicer (github.com/SoftFever/OrcaSlicer)\n"
			"\u2022 CuraEngine (ultimaker.com)"));
		return;
	}
	for (const auto &[backend, path] : found) {
		appendLog(QStringLiteral("Found: %1 \u2192 %2").arg(slicerBackendDisplayName(backend), path));
	}
	const auto &[backend, path] = found.first();
	slicerPathEdit_->setText(path);
	backendCombo_->setCurrentIndex(backendCombo_->findData(static_cast<int>(backend)));
	appendLog(QStringLiteral("Selected: %1").arg(path));
}

// ---------------------------------------------------------------------------
// Slicing
// ---------------------------------------------------------------------------

void Print3dDialog::sliceModel()
{
	const QString modelPath = modelPathEdit_->text().trimmed();
	if (modelPath.isEmpty() || !QFile::exists(modelPath)) {
		QMessageBox::warning(this, QStringLiteral("Slice"), QStringLiteral("Please select a valid 3D model file."));
		return;
	}

	const auto backend = static_cast<SlicerBackend>(backendCombo_->currentData().toInt());

	if (backend == SlicerBackend::BuiltIn) {
		// Use built-in slicer
		sliceBtn_->setEnabled(false);
		sliceStatusLabel_->setText(QStringLiteral("Slicing with built-in engine\u2026"));
		sliceProgress_->setRange(0, 0); // indeterminate
		appendLog(QStringLiteral("Slicing %1 with built-in engine\u2026").arg(QFileInfo(modelPath).fileName()));

		// Build profile from UI values on the main thread
		FdmProfile fp;
		fp.layerHeightMm       = layerHeightSpin_->value();
		fp.firstLayerHeightMm  = firstLayerHeightSpin_->value();
		fp.nozzleDiameterMm    = nozzleSpin_->value();
		fp.wallLoops           = wallsSpin_->value();
		fp.infillPercent       = infillSpin_->value();
		fp.extruderTemp        = extruderTempSpin_->value();
		fp.firstLayerExtruderTemp = extruderTempSpin_->value() + 5.0;
		fp.bedTemp             = bedTempSpin_->value();
		fp.printSpeed          = printSpeedSpin_->value();
		fp.firstLayerSpeed     = printSpeedSpin_->value() / 2.0;
		fp.infillSpeed         = printSpeedSpin_->value() * 1.2;

		const int presetIdx = filamentPresetCombo_->currentIndex();
		if (presetIdx >= 0 && presetIdx < kFilamentPresetCount) {
			fp.fanSpeedPercent       = kFilamentPresets[presetIdx].fanPercent;
			fp.fanDisableFirstLayers = kFilamentPresets[presetIdx].fanDisableFirstLayers;
			fp.firstLayerExtruderTemp = kFilamentPresets[presetIdx].firstLayerTemp;
			fp.firstLayerSpeed       = kFilamentPresets[presetIdx].firstLayerSpeed;
		}

		// Run slicing on a worker thread
		QThread *thread = QThread::create([this, modelPath, fp]() {
			auto result = builtinSlice(modelPath, fp);

			QMetaObject::invokeMethod(this, [this, result = std::move(result)]() {
				sliceBtn_->setEnabled(true);
				sliceProgress_->setRange(0, 100);

				if (result.success) {
					lastGcode_ = result.gcode;
					sliceProgress_->setValue(100);
					const int mins = static_cast<int>(result.estimatedTimeSec / 60.0);
					const int hrs = mins / 60;
					const int rmins = mins % 60;
					const QString info = QStringLiteral("Slicing complete! %1 layers, ~%2h %3m, %4 lines of G-code")
						.arg(result.layerCount).arg(hrs).arg(rmins)
						.arg(result.gcode.count(QLatin1Char('\n')));
					sliceStatusLabel_->setText(info);
					appendLog(info);
					printStatusLabel_->setText(QStringLiteral("G-code ready. Connect printer and send."));
				} else {
					sliceProgress_->setValue(0);
					sliceStatusLabel_->setText(QStringLiteral("Slicing failed: %1").arg(result.errorMessage));
					appendLog(QStringLiteral("\u2717 Slicing failed: %1").arg(result.errorMessage));
				}
				updateSliceUi();
			}, Qt::QueuedConnection);
		});
		connect(thread, &QThread::finished, thread, &QThread::deleteLater);
		thread->start();
		return;
	}

	// External slicer
	const QString slicerPath = slicerPathEdit_->text().trimmed();
	if (slicerPath.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Slice"),
			QStringLiteral("Please configure a slicer executable path.\nUse Auto-Detect or browse manually."));
		return;
	}

	config_.backend       = backend;
	config_.executablePath = slicerPath;
	config_.profilePath   = profilePathEdit_->text().trimmed();
	config_.layerHeight   = layerHeightSpin_->value();
	config_.nozzleDiameter = nozzleSpin_->value();
	config_.infillPercent = infillSpin_->value();
	config_.wallLoops     = wallsSpin_->value();
	config_.extruderTemp  = extruderTempSpin_->value();
	config_.bedTemp       = bedTempSpin_->value();
	config_.printSpeed    = printSpeedSpin_->value();

	lastGcode_.clear();
	sliceBtn_->setEnabled(false);
	sliceStatusLabel_->setText(QStringLiteral("Slicing\u2026"));

	slicer_.sliceFileAsync(modelPath, config_);
}

void Print3dDialog::onSlicingFinished(const SlicerResult &result)
{
	sliceProgress_->setRange(0, 100);
	sliceBtn_->setEnabled(true);

	if (result.success) {
		lastGcode_ = result.gcode;
		sliceProgress_->setValue(100);

		QString info = QStringLiteral("Slicing complete! G-code: %1 lines").arg(result.gcode.count(QLatin1Char('\n')));
		if (result.estimatedTime > 0) {
			int mins = static_cast<int>(result.estimatedTime / 60.0);
			int hrs = mins / 60;
			mins = mins % 60;
			info += QStringLiteral("  |  Time: %1h %2m").arg(hrs).arg(mins);
		}
		if (result.filamentUsedMm > 0) {
			info += QStringLiteral("  |  Filament: %1m").arg(QString::number(result.filamentUsedMm / 1000.0, 'f', 2));
		}
		sliceStatusLabel_->setText(info);
		appendLog(info);
		appendLog(QStringLiteral("Output: %1").arg(result.outputFilePath));
		printStatusLabel_->setText(QStringLiteral("G-code ready. Connect printer and send."));
	} else {
		sliceProgress_->setValue(0);
		sliceStatusLabel_->setText(QStringLiteral("Slicing failed: %1").arg(result.errorMessage));
		appendLog(QStringLiteral("\u2717 Slicing failed: %1").arg(result.errorMessage));
	}
	updateSliceUi();
}

// ---------------------------------------------------------------------------
// Printer connection
// ---------------------------------------------------------------------------

void Print3dDialog::connectPrinter()
{
	const QString port = portCombo_->currentText();
	if (port.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Connect"), QStringLiteral("No serial port selected."));
		return;
	}
	const int baud = baudCombo_->currentText().toInt();
	appendLog(QStringLiteral("Connecting to %1 @ %2 baud\u2026").arg(port).arg(baud));

	QString error;
	if (!printer_.connectSerial(port, baud, &error)) {
		appendLog(QStringLiteral("\u2717 Connection failed: %1").arg(error));
		QMessageBox::critical(this, QStringLiteral("Connection Failed"),
			QStringLiteral("Could not connect to %1:\n%2").arg(port, error));
	} else {
		appendLog(QStringLiteral("\u2713 Connected to %1").arg(port));
	}
	updateConnectionUi();
	updateSliceUi();
}

void Print3dDialog::disconnectPrinter()
{
	printer_.disconnect();
	appendLog(QStringLiteral("Disconnected."));
	updateConnectionUi();
	updateSliceUi();
}

// ---------------------------------------------------------------------------
// Preheat / Cooldown
// ---------------------------------------------------------------------------

void Print3dDialog::preheatPrinter()
{
	if (!printer_.isConnected()) {
		QMessageBox::warning(this, QStringLiteral("Preheat"), QStringLiteral("Printer not connected."));
		return;
	}
	const int extTemp = static_cast<int>(extruderTempSpin_->value());
	const int bedTemp = static_cast<int>(bedTempSpin_->value());
	printer_.setExtruderTemp(0, extTemp);
	printer_.setBedTemp(bedTemp);
	appendLog(QStringLiteral("Preheating \u2014 Extruder: %1\u00B0C  Bed: %2\u00B0C").arg(extTemp).arg(bedTemp));
}

void Print3dDialog::cooldownPrinter()
{
	if (!printer_.isConnected()) return;
	printer_.setExtruderTemp(0, 0);
	printer_.setBedTemp(0);
	printer_.setFanSpeed(0, 0);
	appendLog(QStringLiteral("Cooldown \u2014 heaters off, fan off."));
}

// ---------------------------------------------------------------------------
// Manual G-code
// ---------------------------------------------------------------------------

void Print3dDialog::sendManualCommand()
{
	const QString cmd = manualCmdEdit_->text().trimmed();
	if (cmd.isEmpty()) return;
	if (!printer_.isConnected()) {
		appendLog(QStringLiteral("Not connected."));
		return;
	}
	appendLog(QStringLiteral("> %1").arg(cmd));
	printer_.sendCommand(cmd);
	manualCmdEdit_->clear();
}

// ---------------------------------------------------------------------------
// Send / Cancel
// ---------------------------------------------------------------------------

void Print3dDialog::sendToPrinter()
{
	if (lastGcode_.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Send"), QStringLiteral("No G-code available. Slice a model or load a G-code file first."));
		return;
	}
	if (!printer_.isConnected()) {
		QMessageBox::warning(this, QStringLiteral("Send"), QStringLiteral("Printer not connected."));
		return;
	}
	if (printer_.isSending()) {
		QMessageBox::warning(this, QStringLiteral("Send"), QStringLiteral("A print job is already in progress."));
		return;
	}

	appendLog(QStringLiteral("Sending G-code to printer (%1 lines)\u2026").arg(lastGcode_.count(QLatin1Char('\n'))));
	printProgress_->setRange(0, 100);
	printProgress_->setValue(0);
	printStatusLabel_->setText(QStringLiteral("Starting print\u2026"));
	sendBtn_->setEnabled(false);
	cancelBtn_->setEnabled(true);

	if (!printer_.sendProgram(lastGcode_)) {
		appendLog(QStringLiteral("\u2717 Failed to start print job"));
		sendBtn_->setEnabled(true);
		cancelBtn_->setEnabled(false);
	}
}

void Print3dDialog::cancelPrint()
{
	appendLog(QStringLiteral("Cancelling print\u2026"));
	printer_.cancelJob();
	cancelBtn_->setEnabled(false);
	sendBtn_->setEnabled(!lastGcode_.isEmpty() && printer_.isConnected());
	printStatusLabel_->setText(QStringLiteral("Print cancelled."));
	printProgress_->setValue(0);
}

// ---------------------------------------------------------------------------
// UI state helpers
// ---------------------------------------------------------------------------

void Print3dDialog::updateConnectionUi()
{
	const bool connected = printer_.isConnected();
	connectBtn_->setText(connected ? QStringLiteral("Disconnect") : QStringLiteral("Connect"));
	connectBtn_->setProperty("danger", connected);
	connectBtn_->setProperty("primary", !connected);
	connectBtn_->style()->unpolish(connectBtn_);
	connectBtn_->style()->polish(connectBtn_);
	connectionLabel_->setText(connected ? QStringLiteral("Connected") : QStringLiteral("Disconnected"));
	connectionLabel_->setStyleSheet(connected
		? QStringLiteral("color: rgba(34,197,94,0.9); font-weight: 600;")
		: QStringLiteral("color: rgba(239,68,68,0.8); font-weight: 600;"));
	portCombo_->setEnabled(!connected);
	baudCombo_->setEnabled(!connected);
	refreshPortsBtn_->setEnabled(!connected);

	// Enable/disable printer controls
	homeBtn_->setEnabled(connected);
	homeXBtn_->setEnabled(connected);
	homeYBtn_->setEnabled(connected);
	homeZBtn_->setEnabled(connected);
	bedLevelBtn_->setEnabled(connected);
	disableSteppersBtn_->setEnabled(connected);
	preheatBtn_->setEnabled(connected);
	cooldownBtn_->setEnabled(connected);
	sendCmdBtn_->setEnabled(connected);
}

void Print3dDialog::updateSliceUi()
{
	const bool hasModel = !modelPathEdit_->text().trimmed().isEmpty();
	const auto backend = static_cast<SlicerBackend>(backendCombo_->currentData().toInt());
	const bool isBuiltIn = (backend == SlicerBackend::BuiltIn);
	const bool hasSlicer = isBuiltIn || !slicerPathEdit_->text().trimmed().isEmpty();

	// Can slice if we have a model and a slicer, and the model is not a .gcode file
	const QString ext = QFileInfo(modelPathEdit_->text()).suffix().toLower();
	const bool isGcodeFile = (ext == QStringLiteral("gcode") || ext == QStringLiteral("gco") || ext == QStringLiteral("g"));

	sliceBtn_->setEnabled(hasModel && hasSlicer && !isGcodeFile);
	sendBtn_->setEnabled(!lastGcode_.isEmpty() && printer_.isConnected() && !printer_.isSending());
}

void Print3dDialog::showMeshInPreview()
{
#if !defined(__ANDROID__)
	if (!preview3d_) return;
	if (loadedMesh_.isValid()) {
		preview3d_->setMeshMm(loadedMesh_);
		preview3d_->setShowMesh(true);
		if (showMeshCheck_) showMeshCheck_->setChecked(true);
	} else {
		preview3d_->clearAll();
	}
#endif
}

void Print3dDialog::appendLog(const QString &msg)
{
	if (logView_) {
		logView_->appendPlainText(msg);
		logView_->verticalScrollBar()->setValue(logView_->verticalScrollBar()->maximum());
	}
}

} // namespace laserapp