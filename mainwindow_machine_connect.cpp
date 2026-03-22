// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"

#include "grbl_controller.h"
#include "grbl_auto_detector.h"
#include "ruida_controller.h"
#include "smoothie_controller.h"
#include "galvo_controller.h"
#include "industrial_controller.h"
#include "gweike_controller.h"
#include "laser_controller.h"
#include "machine_helpers.h"
#include "machine_manager_compartment.h"
#include "profiles_manager.h"
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPortInfo>
#endif
#include <QSettings>
#include <QComboBox>
#include <QTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QSpinBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QTextCursor>

namespace {
double sanitizeCanvasSizeMm(double valueMm, double fallbackMm) {
	constexpr double kMinCanvasMm = 10.0;
	constexpr double kMaxCanvasMm = 10000.0;
	if (!std::isfinite(valueMm)) {
		return qBound(kMinCanvasMm, fallbackMm, kMaxCanvasMm);
	}
	return qBound(kMinCanvasMm, valueMm, kMaxCanvasMm);
}
}

// ============================================================================
// Machine Connection & Controller Management
// (Extracted from mainwindow_grbl_jobs.cpp)
// ============================================================================
void MainWindow::attemptGrblReconnect(int sessionIndex) {

	if (sessionIndex < 0 || sessionIndex >= grblSessions_.size()) {

		return;

	}

	GrblSession &session = *grblSessions_[sessionIndex];

	auto *ctrl = session.controller.data();
	clearGrblResponseEvidence();

	if (!ctrl || session.lastPortName.isEmpty() || ctrl->isConnected()) {

		return;

	}



	++session.autoReconnectAttempts;

	if (sessionIndex == grblActiveIndex_ && grblLog_) {

		grblLog_->append(QString("<i>Attempting reconnect to %1...</i>").arg(session.lastPortName));

	}



	QString err;

	bool success = false;



	if (session.lastBaudRate > 0) {

		// Serial connection
		if (grblAssertDtrCheck_) {

			ctrl->setAssertDtrRts(grblAssertDtrCheck_->isChecked());

		}

		success = ctrl->connectTo(session.lastPortName, session.lastBaudRate, &err);

	} else {

		// TCP connection - parse host:port
		QString host = session.lastPortName;

		quint16 port = 23;

		int colonIdx = session.lastPortName.lastIndexOf(':');

		if (colonIdx > 0) {

			bool ok = false;

			int p = session.lastPortName.mid(colonIdx + 1).toInt(&ok);

			if (ok && p > 0 && p <= 65535) {

				host = session.lastPortName.left(colonIdx);

				port = static_cast<quint16>(p);

			}

		}

		success = ctrl->connectToTcp(host, port, &err);

	}



	if (success) {

		if (sessionIndex == grblActiveIndex_ && grblLog_) {

			grblLog_->append("<i>Reconnected successfully!</i>");

		}

		if (sessionIndex == grblActiveIndex_) {

			statusBar()->showMessage("GRBL reconnected.", 5000);

		}

	} else {

		if (sessionIndex == grblActiveIndex_ && grblLog_) {

			grblLog_->append(QString("<i>Reconnect failed: %1</i>").arg(err));

		}

		// The onConnectionChanged handler will schedule the next attempt if needed.

	}

}

void MainWindow::rebuildGrblControllerCombo() {

	if (!grblControllerCombo_) {

		return;

	}

	QSignalBlocker b(grblControllerCombo_);

	grblControllerCombo_->clear();

	for (int i = 0; i < grblSessions_.size(); ++i) {

		const GrblSession &s = *grblSessions_[i];

		grblControllerCombo_->addItem(grblSessionDisplayName(s), i);

	}

	if (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblControllerCombo_->count()) {

		grblControllerCombo_->setCurrentIndex(grblActiveIndex_);

	}

}


void MainWindow::handleGrblConnectionChanged(int sessionIndex, bool connected, bool updateUi) {

	if (sessionIndex < 0 || sessionIndex >= grblSessions_.size()) {

		return;

	}

	GrblSession &session = *grblSessions_[sessionIndex];

	auto *ctrl = session.controller.data();

	if (updateUi) {

		if (grblConnectButton_) {

			grblConnectButton_->setEnabled(!connected);

		}

		if (grblAutoDetectButton_) {

			const bool allowDetect = !connected && (!grblAutoDetector_ || !grblAutoDetector_->isRunning());

			grblAutoDetectButton_->setEnabled(allowDetect);

		}

		if (grblStopDetectButton_) {

			grblStopDetectButton_->setEnabled(grblAutoDetector_ && grblAutoDetector_->isRunning());

		}

		if (grblDisconnectButton_) {

			grblDisconnectButton_->setEnabled(connected);

		}

		if (grblUnlockButton_) {

			// Enable if GRBL connected OR active controller connected
			auto *activeCtrl = getActiveController();
			const bool ctrlReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
			grblUnlockButton_->setEnabled((connected && !grbl_.isSending()) || ctrlReady);

		}

		if (grblHomeButton_) {

			// Enable if GRBL connected OR active controller connected
			auto *activeCtrl = getActiveController();
			const bool ctrlReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
			grblHomeButton_->setEnabled((connected && !grbl_.isSending()) || ctrlReady);

		}

		if (grblInfoButton_) {

			grblInfoButton_->setEnabled(connected && !grbl_.isSending());

		}

		if (grblSettingsButton_) {

			grblSettingsButton_->setEnabled(connected && !grbl_.isSending());

		}

		refreshRunJobDock(false);

		// Enable jog controls if GRBL connected OR active controller connected
		auto *activeCtrl = getActiveController();
		const bool ctrlJogReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
		const bool jogEnabled = (connected && !grbl_.isSending()) || ctrlJogReady;

		if (grblJogStepCombo_) {

			grblJogStepCombo_->setEnabled(jogEnabled);

		}

		if (grblJogFeedSpin_) {

			grblJogFeedSpin_->setEnabled(jogEnabled);

		}

		for (auto *b : {grblJogXNegButton_, grblJogXPosButton_, grblJogYNegButton_, grblJogYPosButton_, grblJogZNegButton_, grblJogZPosButton_}) {

			if (b) {

				b->setEnabled(jogEnabled);

			}

		}

		updateGrblQueueUi();

	}



	// Auto-reconnect logic (per controller).

	if (!connected && session.autoReconnectEnabled && !session.lastPortName.isEmpty()) {

		if (session.autoReconnectAttempts < kGrblMaxReconnectAttempts) {

			if (!session.autoReconnectTimer) {

				session.autoReconnectTimer = new QTimer(this);

				session.autoReconnectTimer->setSingleShot(true);

				connect(session.autoReconnectTimer, &QTimer::timeout, this, [this, sessionIndex]() {

					attemptGrblReconnect(sessionIndex);

				});

			}

			const int delayMs = qMin(60000, 2000 * (1 << session.autoReconnectAttempts));

			if (updateUi && grblLog_) {

				grblLog_->append(QString("<i>Connection lost. Auto-reconnect attempt %1/%2 in %3s...</i>")

					.arg(session.autoReconnectAttempts + 1)

					.arg(kGrblMaxReconnectAttempts)

					.arg(delayMs / 1000));

			}

			session.autoReconnectTimer->start(delayMs);

		} else {

			if (updateUi && grblLog_) {

				grblLog_->append("<i>Auto-reconnect attempts exhausted. Please reconnect manually.</i>");

			}

		}

	} else if (connected) {

		session.autoReconnectAttempts = 0;

		if (session.autoReconnectTimer) {

			session.autoReconnectTimer->stop();

		}

	}



	rebuildGrblControllerCombo();

	updateMachineStatus();

	Q_UNUSED(ctrl);

}

void MainWindow::setActiveGrblIndex(int idx) {

		if (idx == grblActiveIndex_) {

			return;

		}

		if (grbl_.isSending()) {

			if (statusBar()) {

				statusBar()->showMessage("Stop or pause the active controller before switching.", 5000);

			}

			rebuildGrblControllerCombo();

			return;

		}

		if (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblSessions_.size()) {

			auto *prev = grblSessions_[grblActiveIndex_]->controller.data();

			if (prev) {

				const int prevIdx = grblActiveIndex_;

				prev->onConnectionChanged = [this, prevIdx](bool connected) {

					handleGrblConnectionChanged(prevIdx, connected, false);

				};

				prev->onSendProgress = nullptr;

				prev->onLogLine = nullptr;

				prev->onPositionUpdate = nullptr;

				prev->onCheckModeChanged = nullptr;

				prev->onJobStarted = nullptr;
				prev->onJobPaused = nullptr;
				prev->onJobResumed = nullptr;
				prev->onJobCompleted = nullptr;

			}

		}

		if (idx < 0 || idx >= grblSessions_.size()) {

			return;

		}

		grblActiveIndex_ = idx;

		rebuildGrblControllerCombo();

		if (bindActiveGrblCallbacks_) {

			bindActiveGrblCallbacks_();

		}

		// Sync UI settings from active session.

		GrblSession &session = activeGrblSession();

		if (grblPortCombo_ && !session.portName.isEmpty()) {

			QSignalBlocker b(grblPortCombo_);

			if (grblPortCombo_->findText(session.portName) < 0) {

				grblPortCombo_->addItem(session.portName);

			}

			grblPortCombo_->setCurrentText(session.portName);

		}

		if (grblBaudCombo_ && session.baudRate > 0) {

			QSignalBlocker b(grblBaudCombo_);

			const QString baudStr = QString::number(session.baudRate);

			if (grblBaudCombo_->findText(baudStr) < 0) {

				grblBaudCombo_->addItem(baudStr);

			}

			grblBaudCombo_->setCurrentText(baudStr);

		}

		if (grblFirmwareCombo_) {

			QSignalBlocker b(grblFirmwareCombo_);

			int idxFw = grblFirmwareCombo_->findData(session.firmwareKey);

			if (idxFw < 0) idxFw = grblFirmwareCombo_->findData(QStringLiteral("grbl"));

			if (idxFw >= 0) grblFirmwareCombo_->setCurrentIndex(idxFw);

		}

		if (grblFileLogCheck_) {

			QSignalBlocker b(grblFileLogCheck_);

			grblFileLogCheck_->setChecked(session.logEnabled);

		}

		if (grblFileLogPathEdit_) {

			QSignalBlocker b(grblFileLogPathEdit_);

			grblFileLogPathEdit_->setText(session.logPath);

		}

		if (session.logEnabled) {

			QString p = session.logPath.trimmed();

			if (p.isEmpty()) {

				const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

				QDir().mkpath(defaultDir);

				const QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");

				p = QDir(defaultDir).filePath(QStringLiteral("grbl_%1.log").arg(ts));

				session.logPath = p;

				if (grblFileLogPathEdit_) grblFileLogPathEdit_->setText(p);

			}

			grbl_.setLogFilePath(p);

		} else {

			grbl_.setLogFilePath(QString());

		}

		loadGrblQueueCheckpoint();

		updateGrblQueueUi();

		if (grblAutoDetector_) {

			grblAutoDetector_->deleteLater();

			grblAutoDetector_ = nullptr;

		}

		if (grblFirmwareCombo_ && grblPortCombo_ && grblBaudCombo_ && grblAssertDtrCheck_ && grblAutoDetectButton_ && grblStopDetectButton_ && grblDetectStatusLabel_) {

			GrblAutoDetector::Ui ui;

			ui.portCombo = grblPortCombo_;

			ui.baudCombo = grblBaudCombo_;

			ui.firmwareCombo = grblFirmwareCombo_;

			ui.assertDtrCheck = grblAssertDtrCheck_;

			ui.autoButton = grblAutoDetectButton_;

			ui.stopButton = grblStopDetectButton_;

			ui.statusLabel = grblDetectStatusLabel_;

			auto applyFirmwareToController = [this]() {

				const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");

				grbl_.setFirmwareProfile(fw == QStringLiteral("marlin") ? laserapp::GrblController::FirmwareProfile::Marlin

					: laserapp::GrblController::FirmwareProfile::GrblLike);

			};

			grblAutoDetector_ = new GrblAutoDetector(&grbl_, ui, applyFirmwareToController, this);

		}

		if (grbl_.onConnectionChanged) {

			grbl_.onConnectionChanged(grbl_.isConnected());

		}

	}
void MainWindow::updateMachineManagerConnectionStatus() {
		if (!machineManagerCompartment_) return;
		
		// Check if GRBL controller is connected (serial)
		bool connected = false;
		QString statusText = "Not Connected";
		
		if (auto *grbl = activeGrbl()) {
			connected = grbl->isConnected() && hasFreshGrblResponseEvidence();
			if (connected) {
				const QString ctrlName = (grbl->firmwareProfile() == laserapp::GrblController::FirmwareProfile::Marlin)
					? QStringLiteral("Marlin") : QStringLiteral("GRBL");
				statusText = QStringLiteral("Connected (%1)").arg(ctrlName);
			} else {
				statusText = "Waiting for response";
			}
		}
		
		// Also check xTool WiFi connection (HTTP-based, stateless)
		if (!connected && xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty() && hasFreshXtoolWifiResponseEvidence()) {
			connected = true;
			statusText = QStringLiteral("WiFi Connected");
		}
		
		machineManagerCompartment_->setConnectionStatus(statusText, connected);
	}
void MainWindow::updateMachineUi() {

		setWindowTitle(QString("AxisGlam - SVG Editor (%1)").arg(machineTypeDisplayName(machineType_)));

		if (grblSendDocButton_) {

			grblSendDocButton_->setText(QString("Send Current (%1)").arg(machineTypeDisplayName(machineType_)));

		}

		if (preview_) {

			preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));

			preview_->fitToView();

		}

		refreshRunJobDock(false);
	}
void MainWindow::loadMachineType() {

		QSettings s("AxisGlam", "AxisGlam");

		machineLaserWatts_ = s.value("machine/laserWatts", machineLaserWatts_).toInt();

		controllerType_ = s.value("machine/controllerType", controllerType_).toString();

		machineSurfaceMode_ = machineSurfaceModeFromInt(s.value("machine/surfaceMode", machineSurfaceModeToInt(machineSurfaceMode_)).toInt());

		// Rotary settings.

		rotaryRollerDiameterMm_ = s.value("machine/rotaryRollerDiameterMm", rotaryRollerDiameterMm_).toDouble();

		rotaryObjectDiameterMm_ = s.value("machine/rotaryObjectDiameterMm", rotaryObjectDiameterMm_).toDouble();

		rotaryStepsPerRev_ = s.value("machine/rotaryStepsPerRev", rotaryStepsPerRev_).toDouble();

		rotaryIsChuck_ = s.value("machine/rotaryIsChuck", rotaryIsChuck_).toBool();

		rotaryMirrorOutput_ = s.value("machine/rotaryMirrorOutput", rotaryMirrorOutput_).toBool();

		rotaryAxis_ = std::clamp(s.value("machine/rotaryAxis", rotaryAxis_).toInt(), 0, 2);

		frameLaserOn_ = s.value("machine/frameLaserOn", frameLaserOn_).toBool();

		frameLaserPercent_ = s.value("machine/frameLaserPercent", frameLaserPercent_).toInt();

		frameLaserPercent_ = std::clamp(frameLaserPercent_, 0, 100);

		grblFrameSpeedMmPerMin_ = s.value("machine/grblFrameSpeedMmPerMin", grblFrameSpeedMmPerMin_).toDouble();

		grblFrameSpeedMmPerMin_ = std::clamp(grblFrameSpeedMmPerMin_, 100.0, 30000.0);

		grblFramePowerS_ = s.value("machine/grblFramePowerS", grblFramePowerS_).toInt();

		grblFramePowerS_ = std::clamp(grblFramePowerS_, 0, 1000);

		grblAutoHomeInAbsolute_ = s.value("machine/grblAutoHomeInAbsolute", grblAutoHomeInAbsolute_).toBool();

		grblAutoUnlockAfterHome_ = s.value("machine/grblAutoUnlockAfterHome", grblAutoUnlockAfterHome_).toBool();

		grblAutoUnlockInRelative_ = s.value("machine/grblAutoUnlockInRelative", grblAutoUnlockInRelative_).toBool();

		grblReturnHomeAfterJob_ = s.value("machine/grblReturnHomeAfterJob", grblReturnHomeAfterJob_).toBool();

		grblAirAssistM8_ = s.value("machine/grblAirAssistM8", grblAirAssistM8_).toBool();

		xtoolWifiHost_ = s.value("machine/xtoolWifiHost", xtoolWifiHost_).toString().trimmed();
		xtoolWifiHostConfigured_ = s.contains("machine/xtoolWifiHost") && !xtoolWifiHost_.isEmpty();

		xtoolWifiPort_ = s.value("machine/xtoolWifiPort", xtoolWifiPort_).toInt();

		xtoolWifiPort_ = std::clamp(xtoolWifiPort_, 1, 65535);

#ifdef QT_DEBUG
		qDebug() << "Loaded xTool Wi-Fi settings: host=" << xtoolWifiHost_ << "port=" << xtoolWifiPort_;
#endif

		xtoolWifiAutoHomeInAbsolute_ = s.value("machine/xtoolWifiAutoHomeInAbsolute", xtoolWifiAutoHomeInAbsolute_).toBool();

		xtoolWifiG92RemapAfterHome_ = s.value("machine/xtoolWifiG92RemapAfterHome", xtoolWifiG92RemapAfterHome_).toBool();

		xtoolWifiStartMode_ = s.value("machine/xtoolWifiStartMode", xtoolWifiStartMode_).toInt();

		// Migrate legacy single-string setting (xtoolwifi/host like "192.168.0.80:8080") if present.

		if (!s.contains("machine/xtoolWifiHost") && s.contains("xtoolwifi/host")) {

			const QString legacy = s.value("xtoolwifi/host").toString().trimmed();

			QString h = legacy;

			int p = xtoolWifiPort_;

			const int colonIdx = legacy.lastIndexOf(':');

			if (colonIdx > 0 && colonIdx + 1 < legacy.size()) {

				bool portOk = false;

				const int parsed = legacy.mid(colonIdx + 1).toInt(&portOk);

				if (portOk && parsed > 0 && parsed <= 65535) {

					h = legacy.left(colonIdx).trimmed();

					p = parsed;

				}

			}

			if (!h.isEmpty()) {

				xtoolWifiHost_ = h;

				xtoolWifiPort_ = p;
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

				s.setValue("machine/xtoolWifiHost", xtoolWifiHost_);

				s.setValue("machine/xtoolWifiPort", xtoolWifiPort_);

			}

		}

		if (!s.contains("machine/type")) {

			machineTypeWasLoaded_ = false;

			applyMachinePreset(laserapp::MachineType::GrblLaser);

			return;

		}

		machineTypeWasLoaded_ = true;

		applyMachinePreset(machineTypeFromString(s.value("machine/type").toString()));

		// Machine details are optional (older settings files won't have them).

		const double loadedCanvasWidth = s.value("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm).toDouble();
		const double loadedCanvasHeight = s.value("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm).toDouble();
		lastGcodeSettings_.canvasWidthMm = sanitizeCanvasSizeMm(loadedCanvasWidth, lastGcodeSettings_.canvasWidthMm);
		lastGcodeSettings_.canvasHeightMm = sanitizeCanvasSizeMm(loadedCanvasHeight, lastGcodeSettings_.canvasHeightMm);
		if (!qFuzzyCompare(lastGcodeSettings_.canvasWidthMm + 1.0, loadedCanvasWidth + 1.0)) {
			s.setValue("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm);
		}
		if (!qFuzzyCompare(lastGcodeSettings_.canvasHeightMm + 1.0, loadedCanvasHeight + 1.0)) {
			s.setValue("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm);
		}

		lastGcodeSettings_.beamWidthMm = s.value("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm).toDouble();

		lastGcodeSettings_.invertY = s.value("machine/invertY", lastGcodeSettings_.invertY).toBool();

		lastGcodeSettings_.kerfWidthMm = s.value("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm).toDouble();

		lastGcodeSettings_.kerfMode = laserapp::KerfMode(s.value("machine/kerfMode", int(lastGcodeSettings_.kerfMode)).toInt());

		lastGcodeSettings_.mmPerSvgUnit = s.value("machine/mmPerSvgUnit", lastGcodeSettings_.mmPerSvgUnit).toDouble();

		lastGcodeSettings_.feedRateMmPerMin = s.value("machine/defaultFeedRateMmPerMin", lastGcodeSettings_.feedRateMmPerMin).toDouble();

		lastGcodeSettings_.rapidRateMmPerMin = s.value("machine/rapidRateMmPerMin", lastGcodeSettings_.rapidRateMmPerMin).toDouble();

		lastGcodeSettings_.powerS = s.value("machine/defaultPowerS", lastGcodeSettings_.powerS).toInt();

		lastGcodeSettings_.useAbsolute = s.value("machine/useAbsoluteCoords", lastGcodeSettings_.useAbsolute).toBool();

		lastGcodeSettings_.startFrom = laserapp::StartFrom(s.value("machine/startFrom", int(lastGcodeSettings_.startFrom)).toInt());

		lastGcodeSettings_.jobOrigin = laserapp::JobOrigin(s.value("machine/jobOrigin", int(lastGcodeSettings_.jobOrigin)).toInt());

		lastGcodeSettings_.pathOptimizeMode = laserapp::PathOptimizeMode(s.value("machine/pathOptimizeMode", int(lastGcodeSettings_.pathOptimizeMode)).toInt());

		lastGcodeSettings_.pathOptimizeLookahead = s.value("machine/pathOptimizeLookahead", lastGcodeSettings_.pathOptimizeLookahead).toInt();

		lastGcodeSettings_.rasterScanStrategy = laserapp::RasterScanStrategy(s.value("machine/rasterScanStrategy", int(lastGcodeSettings_.rasterScanStrategy)).toInt());

		lastGcodeSettings_.rasterFastBlankTravel = s.value("machine/rasterFastBlankTravel", lastGcodeSettings_.rasterFastBlankTravel).toBool();

		lastGcodeSettings_.userOriginX = s.value("machine/userOriginX", lastGcodeSettings_.userOriginX).toDouble();

		lastGcodeSettings_.userOriginY = s.value("machine/userOriginY", lastGcodeSettings_.userOriginY).toDouble();

		// The G-code generator always uses G90 absolute mode. For CurrentPosition
		// it uses G90 + G92 X0 Y0 (absolute with shifted origin). So useAbsolute
		// must stay true for all startFrom modes, otherwise framing code switches
		// to G91 relative and loses the origin offset.
		if (s.contains("machine/startFrom")) {
			lastGcodeSettings_.useAbsolute = true;
		}

		// One-time migration: older versions defaulted to invertY=true, jobOrigin=Center/BottomLeft
		// which produced negative coordinates for laser machines. Reset to correct defaults.
		if (!s.contains("machine/coordDefaultsMigrated")) {
			if (machineType_ == laserapp::MachineType::GrblLaser || machineType_ == laserapp::MachineType::GrblBlade) {
				lastGcodeSettings_.invertY = false;
				lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;
				lastGcodeSettings_.startFrom = laserapp::StartFrom::CurrentPosition;
				lastGcodeSettings_.useAbsolute = true;
			}
			s.setValue("machine/coordDefaultsMigrated", true);
		}

		updateMachineUi();

		// Remind the user if a non-zero User Origin is saved so they don't run jobs
		// at a stale position after power cycle or machine movement.
		if (lastGcodeSettings_.startFrom == laserapp::StartFrom::UserOrigin
		    && (std::abs(lastGcodeSettings_.userOriginX) > 1e-3
		        || std::abs(lastGcodeSettings_.userOriginY) > 1e-3)) {
			statusBar()->showMessage(
			    QString("\xe2\x9a\xa0 User Origin saved at X=%1 mm, Y=%2 mm \xe2\x80\x94 verify laser position before running.")
			        .arg(lastGcodeSettings_.userOriginX, 0, 'f', 3)
			        .arg(lastGcodeSettings_.userOriginY, 0, 'f', 3),
			    10000);
		}
	}

// ===== END OF FUNCTION =====
void MainWindow::connectRuidaController() {
		// If already connected, disconnect first
		if (ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected) {
			ruidaController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Ruida disconnected."), 3000);
			return;
		}

		// --- Build Ruida connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Ruida DSP Controller"));
		dlg.setMinimumWidth(380);
		auto *layout = new QVBoxLayout(&dlg);

		// Connection type
		auto *typeRow = new QHBoxLayout();
		typeRow->addWidget(new QLabel(QStringLiteral("Connection:"), &dlg));
		auto *typeCombo = new QComboBox(&dlg);
		typeCombo->addItem(QStringLiteral("Network (UDP)"), QStringLiteral("udp"));
		typeCombo->addItem(QStringLiteral("USB Serial (FTDI)"), QStringLiteral("serial"));
		typeRow->addWidget(typeCombo, 1);
		layout->addLayout(typeRow);

		// UDP settings (stacked page 0)
		auto *stack = new QStackedWidget(&dlg);

		auto *udpPage = new QWidget(&dlg);
		auto *udpLayout = new QFormLayout(udpPage);
		auto *ipEdit = new QLineEdit(udpPage);
		ipEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		ipEdit->setText(s.value(QStringLiteral("ruida/ip"), QStringLiteral("")).toString());
		auto *portSpin = new QSpinBox(udpPage);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("ruida/port"), 50200).toInt());
		udpLayout->addRow(QStringLiteral("IP Address:"), ipEdit);
		udpLayout->addRow(QStringLiteral("UDP Port:"), portSpin);
		stack->addWidget(udpPage);

		// Serial settings (stacked page 1)
		auto *serialPage = new QWidget(&dlg);
		auto *serialLayout = new QFormLayout(serialPage);
		auto *serialCombo = new QComboBox(serialPage);
		serialCombo->setEditable(true);
		// Create a temporary Ruida controller to enumerate ports
		{
			laserapp::RuidaController tmpCtrl;
			const QStringList ports = tmpCtrl.availablePorts();
			for (const auto &p : ports)
				serialCombo->addItem(p);
		}
		// Also add all serial ports as fallback
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT && !defined(__ANDROID__)
		for (const auto &info : QSerialPortInfo::availablePorts()) {
			if (serialCombo->findText(info.portName()) < 0)
				serialCombo->addItem(info.portName());
		}
#endif
		auto *baudCombo = new QComboBox(serialPage);
		baudCombo->addItems({QStringLiteral("9600"), QStringLiteral("115200")});
		serialLayout->addRow(QStringLiteral("Port:"), serialCombo);
		serialLayout->addRow(QStringLiteral("Baud:"), baudCombo);
		stack->addWidget(serialPage);

		layout->addWidget(stack);

		// Magic key option (advanced)
		auto *magicRow = new QHBoxLayout();
		auto *magicCheck = new QCheckBox(QStringLiteral("Custom magic key (for RDC634XG boards):"), &dlg);
		auto *magicSpin = new QSpinBox(&dlg);
		magicSpin->setRange(0, 255);
		magicSpin->setDisplayIntegerBase(16);
		magicSpin->setPrefix(QStringLiteral("0x"));
		magicSpin->setValue(0x88);
		magicSpin->setEnabled(false);
		connect(magicCheck, &QCheckBox::toggled, magicSpin, &QSpinBox::setEnabled);
		magicRow->addWidget(magicCheck);
		magicRow->addWidget(magicSpin);
		layout->addLayout(magicRow);

		// Switch stack pages
		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), stack, &QStackedWidget::setCurrentIndex);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Ruida controller ---
		if (!ruidaController_) {
			ruidaController_ = new laserapp::RuidaController(this);
			// Wire up status signals
			connect(ruidaController_, &laserapp::LaserController::statusUpdated, this, [this](const laserapp::ControllerStatus &st) {
				Q_UNUSED(st);
				// Status is stored in the controller, can be queried as needed
			});
			connect(ruidaController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				Q_UNUSED(z);
				statusBar()->showMessage(
					QStringLiteral("Ruida | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(ruidaController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
			connect(ruidaController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Ruida)"));
					statusBar()->showMessage(QStringLiteral("Ruida DSP connected."), 3000);
					// Read device info
					auto info = ruidaController_->readDeviceInfo();
					if (!info.model.isEmpty()) {
						statusBar()->showMessage(
							QStringLiteral("Ruida connected: %1 | Bed: %2×%3 mm")
								.arg(info.model)
								.arg(info.workAreaX_mm, 0, 'f', 0)
								.arg(info.workAreaY_mm, 0, 'f', 0), 5000);
					}
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Ruida disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Ruida: communication error / timeout."), 5000);
				}
				updateMachineManagerConnectionStatus();
			});
		}

		// Set magic key if custom
		if (magicCheck->isChecked()) {
			ruidaController_->setMagicKey(static_cast<uint8_t>(magicSpin->value()));
		}

		// Attempt connection
		QString err;
		bool ok = false;
		const QString connType = typeCombo->currentData().toString();
		if (connType == QStringLiteral("udp")) {
			const QString ip = ipEdit->text().trimmed();
			const quint16 port = static_cast<quint16>(portSpin->value());
			if (ip.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Ruida Connect"), QStringLiteral("Enter the IP address of your Ruida controller."));
				return;
			}
			ok = ruidaController_->connectTcp(ip, port, &err);
			if (ok) {
				s.setValue(QStringLiteral("ruida/ip"), ip);
				s.setValue(QStringLiteral("ruida/port"), port);
			}
		} else {
			const QString port = serialCombo->currentText().trimmed();
			const int baud = baudCombo->currentText().toInt();
			if (port.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Ruida Connect"), QStringLiteral("Select a serial port."));
				return;
			}
			ok = ruidaController_->connectSerial(port, baud, &err);
		}

		if (!ok) {
			QMessageBox::critical(this, QStringLiteral("Ruida Connect Failed"), err);
		}

	}

void MainWindow::applyMachinePreset(laserapp::MachineType t) {

		machineType_ = t;

		lastGcodeSettings_.machineType = t;

		// Defaults tuned for typical GRBL setups; user can override in settings dialog.

		lastGcodeSettings_.mmPerSvgUnit = 1.0;

		lastGcodeSettings_.useAbsolute = true;

		lastGcodeSettings_.simplifyEpsilon = 0.0;

		lastGcodeSettings_.circleSegments = 72;

		if (t == laserapp::MachineType::GrblLaser) {

			lastGcodeSettings_.invertY = false;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::CurrentPosition;

			lastGcodeSettings_.feedRateMmPerMin = 800.0;

			lastGcodeSettings_.rapidRateMmPerMin = 3000.0;

			lastGcodeSettings_.powerS = 1000;

			lastGcodeSettings_.useM4DynamicPower = true;

		} else if (t == laserapp::MachineType::GrblSpindle) {

			lastGcodeSettings_.invertY = true;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::BottomLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::AbsoluteCoords;

			lastGcodeSettings_.feedRateMmPerMin = 600.0;

			lastGcodeSettings_.rapidRateMmPerMin = 1500.0;

			lastGcodeSettings_.powerS = 12000;

			lastGcodeSettings_.useM4DynamicPower = false;

		} else if (t == laserapp::MachineType::GweikeFiber) {

			lastGcodeSettings_.invertY = false;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::AbsoluteCoords;

			lastGcodeSettings_.feedRateMmPerMin = 10000.0;

			lastGcodeSettings_.rapidRateMmPerMin = 40000.0;

			lastGcodeSettings_.powerS = 0;  // Power controlled via CypCut IPC, not G-code S

			lastGcodeSettings_.useM4DynamicPower = false;

		} else {

		}

		updateMachineUi();

	}


void MainWindow::connectSmoothieController() {
		// If already connected, disconnect first
		if (smoothieController_ && smoothieController_->connectionState() == laserapp::ConnectionState::Connected) {
			smoothieController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Smoothie disconnected."), 3000);
			return;
		}

		// --- Build Smoothie connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Smoothieware Controller"));
		dlg.setMinimumWidth(400);
		auto *layout = new QVBoxLayout(&dlg);

		// Connection type
		auto *typeRow = new QHBoxLayout();
		typeRow->addWidget(new QLabel(QStringLiteral("Connection:"), &dlg));
		auto *typeCombo = new QComboBox(&dlg);
		typeCombo->addItem(QStringLiteral("USB Serial"), QStringLiteral("serial"));
		typeCombo->addItem(QStringLiteral("Network (Telnet)"), QStringLiteral("telnet"));
		typeRow->addWidget(typeCombo, 1);
		layout->addLayout(typeRow);

		// Stacked pages
		auto *stack = new QStackedWidget(&dlg);

		// Serial page (page 0)
		auto *serialPage = new QWidget(&dlg);
		auto *serialLayout = new QFormLayout(serialPage);
		auto *serialCombo = new QComboBox(serialPage);
		serialCombo->setEditable(true);
		{
			laserapp::SmoothieController tmpCtrl;
			const QStringList ports = tmpCtrl.availablePorts();
			for (const auto &p : ports)
				serialCombo->addItem(p);
		}
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT && !defined(__ANDROID__)
		for (const auto &info : QSerialPortInfo::availablePorts()) {
			if (serialCombo->findText(info.portName()) < 0)
				serialCombo->addItem(info.portName());
		}
#endif
		auto *baudCombo = new QComboBox(serialPage);
		baudCombo->addItems({QStringLiteral("115200"), QStringLiteral("9600"), QStringLiteral("250000")});
		serialLayout->addRow(QStringLiteral("Port:"), serialCombo);
		serialLayout->addRow(QStringLiteral("Baud Rate:"), baudCombo);
		stack->addWidget(serialPage);

		// Telnet page (page 1)
		auto *telnetPage = new QWidget(&dlg);
		auto *telnetLayout = new QFormLayout(telnetPage);
		auto *hostEdit = new QLineEdit(telnetPage);
		hostEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		hostEdit->setText(s.value(QStringLiteral("smoothie/host"), QStringLiteral("")).toString());
		auto *portSpin = new QSpinBox(telnetPage);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("smoothie/port"), 23).toInt());
		telnetLayout->addRow(QStringLiteral("Host / IP:"), hostEdit);
		telnetLayout->addRow(QStringLiteral("Port:"), portSpin);
		stack->addWidget(telnetPage);

		layout->addWidget(stack);

		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), stack, &QStackedWidget::setCurrentIndex);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Smoothie controller ---
		if (!smoothieController_) {
			smoothieController_ = new laserapp::SmoothieController(this);
			connect(smoothieController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				statusBar()->showMessage(
					QStringLiteral("Smoothie | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(smoothieController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Smoothie)"));
					statusBar()->showMessage(QStringLiteral("Smoothieware connected."), 3000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Smoothie disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Smoothie: communication error / timeout."), 5000);
				}
				updateMachineManagerConnectionStatus();
			});
			connect(smoothieController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Smoothie job completed.") : QStringLiteral("Smoothie job failed: %1").arg(msg), 5000);
			});
			connect(smoothieController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Attempt connection
		QString err;
		bool ok = false;
		const QString connType = typeCombo->currentData().toString();
		if (connType == QStringLiteral("serial")) {
			const QString port = serialCombo->currentText().trimmed();
			const int baud = baudCombo->currentText().toInt();
			if (port.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Smoothie Connect"), QStringLiteral("Select a serial port."));
				return;
			}
			ok = smoothieController_->connectSerial(port, baud, &err);
		} else {
			const QString host = hostEdit->text().trimmed();
			const quint16 port = static_cast<quint16>(portSpin->value());
			if (host.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Smoothie Connect"), QStringLiteral("Enter the IP address or hostname of your Smoothieboard."));
				return;
			}
			ok = smoothieController_->connectTcp(host, port, &err);
			if (ok) {
				s.setValue(QStringLiteral("smoothie/host"), host);
				s.setValue(QStringLiteral("smoothie/port"), port);
			}
		}

		if (!ok) {
			QMessageBox::critical(this, QStringLiteral("Smoothie Connect Failed"), err);
		}
	}

void MainWindow::applyMachineProfileToCurrentSettings(const QString &profileName) {

		const auto mp = ProfilesManager::instance().machineByName(profileName);

		if (mp.name.trimmed().isEmpty()) {

			return;

		}

		if (mp.workspaceWidthMm > 0.0) {
			lastGcodeSettings_.canvasWidthMm = sanitizeCanvasSizeMm(mp.workspaceWidthMm, lastGcodeSettings_.canvasWidthMm);
		}

		if (mp.workspaceHeightMm > 0.0) {
			lastGcodeSettings_.canvasHeightMm = sanitizeCanvasSizeMm(mp.workspaceHeightMm, lastGcodeSettings_.canvasHeightMm);
		}

		const auto ex = mp.extras;

		if (ex.contains(QStringLiteral("machineType"))) {

			const QString mt = ex.value(QStringLiteral("machineType")).toString().trimmed().toLower();

			if (mt == QStringLiteral("grbl_spindle")) {

				applyMachinePreset(laserapp::MachineType::GrblSpindle);

			} else if (mt == QStringLiteral("grbl_laser")) {

				applyMachinePreset(laserapp::MachineType::GrblLaser);

			}

		}

		if (ex.contains(QStringLiteral("beamWidthMm"))) {

			const double bw = ex.value(QStringLiteral("beamWidthMm")).toDouble(0.0);

			if (bw > 0.0) lastGcodeSettings_.beamWidthMm = bw;

		}

		if (ex.contains(QStringLiteral("invertY"))) {

			lastGcodeSettings_.invertY = ex.value(QStringLiteral("invertY")).toBool(lastGcodeSettings_.invertY);

		}

		if (ex.contains(QStringLiteral("defaultPowerS"))) {

			lastGcodeSettings_.powerS = std::max(0, ex.value(QStringLiteral("defaultPowerS")).toInt(lastGcodeSettings_.powerS));

		}

		if (ex.contains(QStringLiteral("defaultFeedMmPerMin"))) {

			lastGcodeSettings_.feedRateMmPerMin = std::max(1.0, ex.value(QStringLiteral("defaultFeedMmPerMin")).toDouble(lastGcodeSettings_.feedRateMmPerMin));

		}

		if (ex.contains(QStringLiteral("rapidMmPerMin"))) {

			lastGcodeSettings_.rapidRateMmPerMin = std::max(1.0, ex.value(QStringLiteral("rapidMmPerMin")).toDouble(lastGcodeSettings_.rapidRateMmPerMin));

		}

		if (ex.contains(QStringLiteral("laserWatts"))) {

			const int w = ex.value(QStringLiteral("laserWatts")).toInt(machineLaserWatts_);

			machineLaserWatts_ = std::clamp(w, 1, 200);

		}

		if (ex.contains(QStringLiteral("useAbsolute"))) {

			lastGcodeSettings_.useAbsolute = ex.value(QStringLiteral("useAbsolute")).toBool(lastGcodeSettings_.useAbsolute);

		}

		if (ex.contains(QStringLiteral("startFrom"))) {

			lastGcodeSettings_.startFrom = laserapp::StartFrom(ex.value(QStringLiteral("startFrom")).toInt(int(lastGcodeSettings_.startFrom)));

			lastGcodeSettings_.useAbsolute = true;

		}

		if (ex.contains(QStringLiteral("serialBaud")) && grblBaudCombo_) {

			const int baud = ex.value(QStringLiteral("serialBaud")).toInt(0);

			if (baud > 0) {

				const QString baudText = QString::number(baud);

				if (grblBaudCombo_->findText(baudText) < 0) {

					grblBaudCombo_->addItem(baudText);

				}

				grblBaudCombo_->setCurrentText(baudText);

			}

		}

		if (!mp.serialPort.trimmed().isEmpty() && grblPortCombo_) {

			grblPortCombo_->setCurrentText(mp.serialPort.trimmed());

		}

		if (ex.contains(QStringLiteral("wifiHost"))) {

			xtoolWifiHost_ = ex.value(QStringLiteral("wifiHost")).toString().trimmed();
			xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

		}

		if (ex.contains(QStringLiteral("wifiPort"))) {

			xtoolWifiPort_ = std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(xtoolWifiPort_), 1, 65535);

		}

		ProfilesManager::instance().setActiveMachine(mp.name);

		saveMachineType();

		syncMaterialsUiFromProfiles();

		updateMachineUi();

	}

void MainWindow::connectGalvoController() {
		// If already connected, disconnect first
		if (galvoController_ && galvoController_->connectionState() == laserapp::ConnectionState::Connected) {
			galvoController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Galvo disconnected."), 3000);
			return;
		}

		// --- Build Galvo connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Galvo (JCZ/BJJCZ) Controller"));
		dlg.setMinimumWidth(420);
		auto *layout = new QVBoxLayout(&dlg);

		// Laser source type
		auto *sourceRow = new QHBoxLayout();
		sourceRow->addWidget(new QLabel(QStringLiteral("Laser Type:"), &dlg));
		auto *sourceCombo = new QComboBox(&dlg);
		sourceCombo->addItem(QStringLiteral("Fiber (Raycus, IPG, JPT, MAX)"), static_cast<int>(laserapp::galvo::LaserSource::Fiber));
		sourceCombo->addItem(QStringLiteral("CO2 (RF-excited)"), static_cast<int>(laserapp::galvo::LaserSource::CO2));
		sourceCombo->addItem(QStringLiteral("UV (355nm)"), static_cast<int>(laserapp::galvo::LaserSource::UV));
		sourceCombo->addItem(QStringLiteral("MOPA (variable pulse)"), static_cast<int>(laserapp::galvo::LaserSource::MOPA));
		sourceCombo->addItem(QStringLiteral("Green (532nm)"), static_cast<int>(laserapp::galvo::LaserSource::Green));
		sourceCombo->addItem(QStringLiteral("Diode"), static_cast<int>(laserapp::galvo::LaserSource::Diode));
		sourceRow->addWidget(sourceCombo, 1);
		layout->addLayout(sourceRow);

		// Field size
		auto *fieldRow = new QHBoxLayout();
		fieldRow->addWidget(new QLabel(QStringLiteral("Field Size (mm):"), &dlg));
		auto *fieldSpin = new QSpinBox(&dlg);
		fieldSpin->setRange(50, 600);
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		fieldSpin->setValue(s.value(QStringLiteral("galvo/fieldSize"), 110).toInt());
		fieldRow->addWidget(fieldSpin, 1);
		layout->addLayout(fieldRow);

		// Correction file
		auto *corRow = new QHBoxLayout();
		corRow->addWidget(new QLabel(QStringLiteral("Correction File:"), &dlg));
		auto *corEdit = new QLineEdit(&dlg);
		corEdit->setPlaceholderText(QStringLiteral("(optional) .cor distortion file"));
		corEdit->setText(s.value(QStringLiteral("galvo/correctionFile"), QStringLiteral("")).toString());
		auto *corBrowse = new QPushButton(QStringLiteral("..."), &dlg);
		corBrowse->setFixedWidth(30);
		connect(corBrowse, &QPushButton::clicked, &dlg, [&dlg, corEdit]() {
			QString file = QFileDialog::getOpenFileName(&dlg, QStringLiteral("Select Correction File"),
				QString(), QStringLiteral("Correction Files (*.cor);;All Files (*)"));
			if (!file.isEmpty()) corEdit->setText(file);
		});
		corRow->addWidget(corEdit, 1);
		corRow->addWidget(corBrowse);
		layout->addLayout(corRow);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Galvo controller ---
		if (!galvoController_) {
			galvoController_ = new laserapp::GalvoController(this);
			connect(galvoController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				Q_UNUSED(z);
				statusBar()->showMessage(
					QStringLiteral("Galvo | X: %1 mm  Y: %2 mm")
						.arg(x, 0, 'f', 3).arg(y, 0, 'f', 3), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(galvoController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Galvo)"));
					statusBar()->showMessage(
						QStringLiteral("Galvo connected — FW: %1  SN: %2")
							.arg(galvoController_->firmwareVersion())
							.arg(galvoController_->serialNumber()), 5000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Galvo disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Galvo: communication error."), 5000);
				}
				updateMachineManagerConnectionStatus();
			});
			connect(galvoController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Galvo marking completed.")
					: QStringLiteral("Galvo job failed: %1").arg(msg), 5000);
			});
			connect(galvoController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Apply settings
		galvoController_->setLaserSource(
			static_cast<laserapp::galvo::LaserSource>(sourceCombo->currentData().toInt()));

		laserapp::GalvoController::LensConfig lens;
		lens.fieldSizeMm = fieldSpin->value();
		lens.correctionFile = corEdit->text().trimmed();
		galvoController_->setLensConfig(lens);

		// Save settings for next time
		s.setValue(QStringLiteral("galvo/fieldSize"), fieldSpin->value());
		s.setValue(QStringLiteral("galvo/correctionFile"), corEdit->text().trimmed());
		s.setValue(QStringLiteral("galvo/laserSource"), sourceCombo->currentData().toInt());

		// Attempt USB connection
		QString err;
		if (!galvoController_->connectUsb(&err)) {
			QMessageBox::critical(this, QStringLiteral("Galvo Connect Failed"), err);
		}
	}

void MainWindow::connectIndustrialController() {
		// If already connected, disconnect first
		if (industrialController_ && industrialController_->connectionState() == laserapp::ConnectionState::Connected) {
			industrialController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Industrial controller disconnected."), 3000);
			return;
		}

		// --- Build Industrial connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Industrial Controller (Modbus TCP)"));
		dlg.setMinimumWidth(440);
		auto *layout = new QVBoxLayout(&dlg);

		// Host / IP
		auto *hostRow = new QHBoxLayout();
		hostRow->addWidget(new QLabel(QStringLiteral("Host / IP:"), &dlg));
		auto *hostEdit = new QLineEdit(&dlg);
		hostEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		hostEdit->setText(s.value(QStringLiteral("industrial/host"), QStringLiteral("")).toString());
		hostRow->addWidget(hostEdit, 1);
		layout->addLayout(hostRow);

		// Port
		auto *portRow = new QHBoxLayout();
		portRow->addWidget(new QLabel(QStringLiteral("Port:"), &dlg));
		auto *portSpin = new QSpinBox(&dlg);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("industrial/port"), 502).toInt());
		portRow->addWidget(portSpin, 1);
		layout->addLayout(portRow);

		// Unit ID
		auto *unitRow = new QHBoxLayout();
		unitRow->addWidget(new QLabel(QStringLiteral("Unit ID:"), &dlg));
		auto *unitSpin = new QSpinBox(&dlg);
		unitSpin->setRange(1, 247);
		unitSpin->setValue(s.value(QStringLiteral("industrial/unitId"), 1).toInt());
		unitRow->addWidget(unitSpin, 1);
		layout->addLayout(unitRow);

		// Register preset
		auto *presetRow = new QHBoxLayout();
		presetRow->addWidget(new QLabel(QStringLiteral("Register Preset:"), &dlg));
		auto *presetCombo = new QComboBox(&dlg);
		presetCombo->addItem(QStringLiteral("Generic (default registers)"), 0);
		presetCombo->addItem(QStringLiteral("CypCut / Friendess"), 1);
		presetCombo->addItem(QStringLiteral("Weihong / NK Series"), 2);
		presetCombo->setCurrentIndex(s.value(QStringLiteral("industrial/preset"), 0).toInt());
		presetRow->addWidget(presetCombo, 1);
		layout->addLayout(presetRow);

		// Info label
		auto *infoLabel = new QLabel(
			QStringLiteral("Connects to industrial laser controllers via Modbus TCP.\n"
				"Standard port is 502. Configure register addresses using presets\n"
				"or customize them in the controller settings panel."), &dlg);
		infoLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
		layout->addWidget(infoLabel);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Industrial controller ---
		if (!industrialController_) {
			industrialController_ = new laserapp::IndustrialController(this);
			connect(industrialController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				statusBar()->showMessage(
					QStringLiteral("Industrial | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(industrialController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Industrial)"));
					statusBar()->showMessage(QStringLiteral("Industrial controller connected."), 3000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Industrial controller disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Industrial: communication error."), 5000);
				}
				updateMachineManagerConnectionStatus();
			});
			connect(industrialController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Industrial job completed.")
					: QStringLiteral("Industrial job failed: %1").arg(msg), 5000);
			});
			connect(industrialController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Apply preset
		int presetIdx = presetCombo->currentData().toInt();
		industrialController_->applyPreset(static_cast<laserapp::IndustrialController::Preset>(presetIdx));
		industrialController_->setUnitId(static_cast<quint8>(unitSpin->value()));

		// Save settings for next time
		const QString host = hostEdit->text().trimmed();
		const quint16 port = static_cast<quint16>(portSpin->value());
		s.setValue(QStringLiteral("industrial/host"), host);
		s.setValue(QStringLiteral("industrial/port"), port);
		s.setValue(QStringLiteral("industrial/unitId"), unitSpin->value());

		if (host.isEmpty()) {
			QMessageBox::warning(this, QStringLiteral("Industrial Connect"),
				QStringLiteral("Enter the IP address or hostname of your controller."));
			return;
		}

		// Attempt Modbus TCP connection
		QString err;
		if (!industrialController_->connectTcp(host, port, &err)) {
			QMessageBox::critical(this, QStringLiteral("Industrial Connect Failed"), err);
		}
	}

void MainWindow::connectGweikeController() {
		// If already connected, disconnect first
		if (gweikeController_ && gweikeController_->connectionState() == laserapp::ConnectionState::Connected) {
			gweikeController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Gweike controller disconnected."), 3000);
			return;
		}

		// --- Build Gweike connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Gweike Fiber Laser (CypCut)"));
		dlg.setMinimumWidth(480);
		auto *layout = new QVBoxLayout(&dlg);

		// Model selection
		auto *modelRow = new QHBoxLayout();
		modelRow->addWidget(new QLabel(QStringLiteral("Machine Model:"), &dlg));
		auto *modelCombo = new QComboBox(&dlg);
		const auto models = laserapp::GweikeController::availableModels();
		for (const auto &m : models) {
			modelCombo->addItem(QStringLiteral("%1  (%2\u00D7%3 mm, %4-%5 W)")
				.arg(m.displayName)
				.arg(m.workAreaX_mm, 0, 'f', 0)
				.arg(m.workAreaY_mm, 0, 'f', 0)
				.arg(m.minPowerW)
				.arg(m.maxPowerW),
				m.id);
		}
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		const QString savedModel = s.value(QStringLiteral("gweike/model")).toString();
		if (!savedModel.isEmpty()) {
			int idx = modelCombo->findData(savedModel);
			if (idx >= 0) modelCombo->setCurrentIndex(idx);
		}
		modelRow->addWidget(modelCombo, 1);
		layout->addLayout(modelRow);

		// Work area display (auto-filled from model)
		auto *areaLabel = new QLabel(&dlg);
		areaLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px; margin-left: 4px;"));
		layout->addWidget(areaLabel);

		auto updateAreaLabel = [&]() {
			const QString id = modelCombo->currentData().toString();
			const auto *m = laserapp::GweikeController::findModel(id);
			if (m) {
				QString features;
				if (m->hasTubeAxis) features += QStringLiteral(" | Tube axis");
				if (m->hasAutoLoader) features += QStringLiteral(" | Auto-loader");
				if (m->hasCoilFeed) features += QStringLiteral(" | Coil feed");
				areaLabel->setText(QStringLiteral("Work area: %1 \u00D7 %2 mm | Max speed: %3 m/min%4")
					.arg(m->workAreaX_mm, 0, 'f', 0)
					.arg(m->workAreaY_mm, 0, 'f', 0)
					.arg(m->maxSpeedMPerMin, 0, 'f', 0)
					.arg(features));
			}
		};
		connect(modelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, updateAreaLabel);
		updateAreaLabel();

		// Host / IP
		auto *hostRow = new QHBoxLayout();
		hostRow->addWidget(new QLabel(QStringLiteral("CypCut IP:"), &dlg));
		auto *hostEdit = new QLineEdit(&dlg);
		hostEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		hostEdit->setText(s.value(QStringLiteral("gweike/host"), QStringLiteral("")).toString());
		hostRow->addWidget(hostEdit, 1);
		layout->addLayout(hostRow);

		// Gas assist
		auto *gasRow = new QHBoxLayout();
		gasRow->addWidget(new QLabel(QStringLiteral("Assist Gas:"), &dlg));
		auto *gasCombo = new QComboBox(&dlg);
		gasCombo->addItem(QStringLiteral("Off"), static_cast<int>(laserapp::AssistGas::Off));
		gasCombo->addItem(QStringLiteral("Oxygen (O\u2082) \u2014 Carbon Steel"), static_cast<int>(laserapp::AssistGas::Oxygen));
		gasCombo->addItem(QStringLiteral("Nitrogen (N\u2082) \u2014 Stainless / Aluminum"), static_cast<int>(laserapp::AssistGas::Nitrogen));
		gasCombo->addItem(QStringLiteral("Compressed Air \u2014 Thin Sheet"), static_cast<int>(laserapp::AssistGas::Air));
		gasCombo->setCurrentIndex(s.value(QStringLiteral("gweike/gas"), 0).toInt());
		gasRow->addWidget(gasCombo, 1);
		layout->addLayout(gasRow);

		// Info label
		auto *infoLabel = new QLabel(
			QStringLiteral("Connects to Gweike fiber lasers via the CypCut IPC\u2019s Modbus TCP "
				"interface (port 502). Job files are uploaded via FTP.\n"
				"Ensure CypCut is running and network-accessible."), &dlg);
		infoLabel->setWordWrap(true);
		infoLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
		layout->addWidget(infoLabel);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create / reuse Gweike controller ---
		if (!gweikeController_) {
			gweikeController_ = new laserapp::GweikeController(this);
			connect(gweikeController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				statusBar()->showMessage(
					QStringLiteral("Gweike | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				if (currentGcodePreviewView_)
					currentGcodePreviewView_->setCurrentPosition(x, y);
			});
			connect(gweikeController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Gweike)"));
					statusBar()->showMessage(QStringLiteral("Gweike fiber laser connected via CypCut."), 3000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Gweike controller disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Gweike: communication error."), 5000);
				}
				updateMachineManagerConnectionStatus();
			});
			connect(gweikeController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Gweike job completed.")
					: QStringLiteral("Gweike job failed: %1").arg(msg), 5000);
			});
			connect(gweikeController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
			connect(gweikeController_, &laserapp::GweikeController::laserTemperatureUpdated, this, [this](double celsius) {
				statusBar()->showMessage(QStringLiteral("Laser source temperature: %1 \u00B0C").arg(celsius, 0, 'f', 1), 5000);
			});
		}

		// Apply model and gas settings
		const QString modelId = modelCombo->currentData().toString();
		gweikeController_->setModel(modelId);
		gweikeController_->setAssistGas(static_cast<laserapp::AssistGas>(gasCombo->currentData().toInt()));

		// Save settings
		const QString host = hostEdit->text().trimmed();
		s.setValue(QStringLiteral("gweike/host"), host);
		s.setValue(QStringLiteral("gweike/model"), modelId);
		s.setValue(QStringLiteral("gweike/gas"), gasCombo->currentIndex());

		if (host.isEmpty()) {
			QMessageBox::warning(this, QStringLiteral("Gweike Connect"),
				QStringLiteral("Enter the IP address of the CypCut IPC."));
			return;
		}

		// Apply machine preset
		applyMachinePreset(laserapp::MachineType::GweikeFiber);

		// Attempt Modbus TCP connection (port 502 is CypCut standard)
		QString err;
		if (!gweikeController_->connectTcp(host, 502, &err)) {
			QMessageBox::critical(this, QStringLiteral("Gweike Connect Failed"), err);
		}
	}
