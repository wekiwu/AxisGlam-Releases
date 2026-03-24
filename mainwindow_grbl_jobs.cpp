// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "grbl_controller.h"
#include "main_helpers.h"
#include "grbl_auto_detector.h"
#include "machine_manager_compartment.h"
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
#include <QFormLayout>
#include "industrial_controller.h"
#include "fleet_manager.h"
#include "machine_session.h"
#include "license_manager.h"
#include <QString>
#include <QTimer>
#include <QFile>
#include <QSaveFile>
#include "load_image_from_href.h"
#include "raster_toolchain.h"
#include "data_uri_utils.h"
#include "machine_profile_dialog.h"

#include <QDir>
#include <QStandardPaths>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QMessageBox>
#include <QInputDialog>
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


// GRBL Job Queue Management and Status Update Functions


void MainWindow::updateGrblQueueUi() {

	const bool connected = grbl_.isConnected();

	const bool sending = grbl_.isSending();

	const bool paused = grbl_.isPaused();

	const bool hasDoc = structuredDoc_.has_value();

	const bool hasSelection = (preview_ && preview_->isStructuredMode()) ? !preview_->selectedShapeIndices().isEmpty() : false;

	const QString controllerLabel = grblSessionDisplayName(activeGrblSession());

	if (grblQueueControllerLabel_) {

		grblQueueControllerLabel_->setText(QString("Controller: %1").arg(controllerLabel));

	}

	if (grblQueueGroup_) {

		grblQueueGroup_->setTitle(QStringLiteral("Queue"));

	}

	if (grblSendDocButton_) grblSendDocButton_->setEnabled(structuredDoc_.has_value() && connected && !sending);

	if (grblQueueCurrentButton_) grblQueueCurrentButton_->setEnabled(structuredDoc_.has_value() && connected && !sending);

	// Check if active controller is sending (for multi-controller support)
	auto *activeCtrl = getActiveController();
	const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
	const bool ctrlSending = activeCtrl && activeCtrl->isSending();
	const bool ctrlPaused = activeCtrl && activeCtrl->isPaused();
	const bool anySending = sending || ctrlSending;
	const bool anyPaused = paused || ctrlPaused;

	// Check for xTool Wi-Fi connection
	const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();

	if (grblStartQueueButton_) grblStartQueueButton_->setEnabled(connected && !anySending && !grblQueue_.isEmpty());
	if (grblPauseButton_) grblPauseButton_->setEnabled((connected && sending && !paused) || (ctrlConnected && ctrlSending && !ctrlPaused));
	if (grblResumeButton_) grblResumeButton_->setEnabled((connected && sending && paused) || (ctrlConnected && ctrlSending && ctrlPaused));
	if (grblCancelSendButton_) grblCancelSendButton_->setEnabled((connected && (sending || !grblQueue_.isEmpty())) || (ctrlConnected && ctrlSending));

	if (grblFrameSelectionButton_) grblFrameSelectionButton_->setEnabled((connected && !anySending && hasDoc && hasSelection) || (ctrlConnected && !ctrlSending && hasDoc && hasSelection) || (wifiConnected && hasDoc && hasSelection));

	if (grblFrameRectButton_) grblFrameRectButton_->setEnabled((connected && !anySending && hasDoc) || (ctrlConnected && !ctrlSending && hasDoc) || (wifiConnected && hasDoc));

	if (grblQueueList_) {

		QSignalBlocker b(grblQueueList_);

		grblQueueList_->clear();

		for (int i = 0; i < grblQueue_.size(); ++i) {

			const auto &j = grblQueue_[i];

			QString text = j.name;

			if (j.totalLines > 0) {

				text += QString("  (%1/%2)").arg(std::clamp(j.resumeLine, 0, j.totalLines)).arg(j.totalLines);

			}

			if (i == grblActiveJobIndex_) {

				text = QString("▶ ") + text;

			}

			grblQueueList_->addItem(text);

			// Highlight the active job with bold text and accent background
			if (i == grblActiveJobIndex_) {
				auto *item = grblQueueList_->item(grblQueueList_->count() - 1);
				QFont f = item->font();
				f.setBold(true);
				item->setFont(f);
				item->setBackground(QColor(0, 120, 215, 60));
			}

		}

	}

}



void MainWindow::enqueueCurrentDocumentAsGrblJob(bool startNow) {

	REQUIRE_LICENSE()

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage(QStringLiteral("Load a document first (File > Open or File > New)."), 8000);

		return;

	}

	if (!grbl_.isConnected()) {

		statusBar()->showMessage(QStringLiteral("Not connected — open Laser > Select Machine to configure connection."), 8000);

		return;

	}

	if (grbl_.isSending()) {

		statusBar()->showMessage(QStringLiteral("Job in progress — cancel or wait for completion."), 8000);

		return;

	}

	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}

	QString warnings;

	const QString gcode = generateGcodeOrWarn(&warnings);

	if (gcode.isEmpty()) {

		statusBar()->showMessage(QStringLiteral("No G-code generated — check layer settings."), 8000);

		return;

	}

	if (!warnings.isEmpty()) {

		grbl_.onLogLine(QString("[warning] %1").arg(warnings));

	}

	const QString name = QString("Job %1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));

	enqueueGrblGcodeJob(name, gcode, startNow);

}



bool MainWindow::enqueueGrblGcodeJob(const QString &name, const QString &gcode, bool startNow) {

	if (!grbl_.isConnected()) {

		statusBar()->showMessage(QStringLiteral("Not connected — open Laser > Select Machine to configure connection."), 8000);

		return false;

	}

	if (grbl_.isSending()) {

		statusBar()->showMessage(QStringLiteral("Job in progress — cancel or wait for completion."), 8000);

		return false;

	}

	if (gcode.trimmed().isEmpty()) {

		statusBar()->showMessage(QStringLiteral("No G-code to send."), 8000);

		return false;

	}



	QDir dir(grblJobsDirPath());

	if (!dir.exists()) {

		dir.mkpath(".");

	}



	QString gcodeToQueue = gcode;

	if (machineType_ == laserapp::MachineType::GrblLaser && grblAirAssistM8_) {

		// Include M8/M9 in the queued program so GRBL ok-handshaking stays in sync.

		QString wrapped;

		wrapped.reserve(gcodeToQueue.size() + 16);

		wrapped += QStringLiteral("M8\n");

		wrapped += gcodeToQueue;

		if (!wrapped.endsWith('\n')) {

			wrapped += QChar('\n');

		}

		wrapped += QStringLiteral("M9\n");

		gcodeToQueue = wrapped;

	}



	GrblJob job;

	job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	job.name = name.trimmed().isEmpty() ? QString("Job") : name.trimmed();

	job.gcodePath = dir.filePath(job.id + ".gcode");

	job.totalLines = cleanGcodeLinesForQueue(gcodeToQueue).size();

	job.resumeLine = 0;

	job.fileFingerprint = qHash(gcodeToQueue.left(1024)) ^ quint64(gcodeToQueue.size());

	QSaveFile f(job.gcodePath);

	if (!f.open(QIODevice::WriteOnly)) {

		statusBar()->showMessage("Failed to write queued G-code.", 5000);

		return false;

	}

	const QByteArray bytes = gcodeToQueue.toUtf8();

	if (f.write(bytes) != bytes.size() || !f.commit()) {

		statusBar()->showMessage("Failed while writing queued G-code.", 5000);

		return false;

	}



	if (startNow) {

		// "Send Current" should send *this* job immediately, not an older queued one.

		// Keep the rest of the queue intact but do not auto-run it after this job completes.

		grblQueue_.insert(0, job);

	} else {

		grblQueue_.push_back(job);

	}

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

	statusBar()->showMessage(QString("Job queued for %1.").arg(grblSessionDisplayName(activeGrblSession())), 1500);

	if (startNow) {

		grblIsQueueRunning_ = false;

		sleepGuard_.acquire(); // Prevent system sleep during laser job

		startNextGrblJobIfAny();

		updateGrblQueueUi();

		flushGrblQueueCheckpoint();

	} else if (grblIsQueueRunning_ && !grbl_.isSending()) {

		startNextGrblJobIfAny();

		updateGrblQueueUi();

		flushGrblQueueCheckpoint();

	}

	return true;

}



void MainWindow::startNextGrblJobIfAny() {

	if (!grbl_.isConnected()) return;

	if (grbl_.isSending()) return;

	if (grblQueue_.isEmpty()) {

		grblIsQueueRunning_ = false;

		grblActiveJobIndex_ = -1;

		return;

	}

	// Auto-disable Check Mode if detected. GRBL in Check Mode parses but does not execute motion.

	if (grbl_.isCheckMode()) {

		++grblCheckModeRetries_;

		if (grblCheckModeRetries_ > 3) {
			if (grbl_.onLogLine) {
				grbl_.onLogLine(QStringLiteral("[error] Cannot disable Check mode after 3 attempts. Job aborted."));
			}
			statusBar()->showMessage(
				QStringLiteral("\u26a0 Job aborted: GRBL Check Mode could not be disabled ($C failed 3\xc3\x97)"), 10000);
			grblIsQueueRunning_ = false;
			grblActiveJobIndex_ = -1;
			grblCheckModeRetries_ = 0;
			return;
		}

		statusBar()->showMessage(
			QStringLiteral("GRBL Check Mode active \xe2\x80\x94 disabling before job (attempt %1/3)\xe2\x80\xa6")
				.arg(grblCheckModeRetries_), 5000);
		if (grbl_.onLogLine) {

			grbl_.onLogLine(QStringLiteral("[auto] Check mode detected - sending $C to disable before job (attempt %1/3)").arg(grblCheckModeRetries_));

		}

		// Send $C to toggle check mode off, then retry starting the job after a delay.

		grbl_.sendImmediateLine(QStringLiteral("$C"));

		// Wait for GRBL to process and send a new status, then retry.

		QTimer::singleShot(500, this, [this] {

			grbl_.requestStatusReport();

			// Wait a bit more for the status response, then check again
			QTimer::singleShot(300, this, [this] {

				if (grbl_.isCheckMode()) {

					// Still in check mode - warn user
					if (grbl_.onLogLine) {

						grbl_.onLogLine(QStringLiteral("[warning] Failed to disable Check mode. Job may not execute motion."));

					}

				}

				startNextGrblJobIfAny();

			});

		});

		return;

	}

	grblCheckModeRetries_ = 0;

	grblActiveJobIndex_ = 0;

	GrblJob &job = grblQueue_[0];

	if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[queue] job: %1  id=%2").arg(job.name).arg(job.id));

		grbl_.onLogLine(QStringLiteral("[queue] file: %1").arg(job.gcodePath));

	}

	QFile f(job.gcodePath);

	if (!f.open(QIODevice::ReadOnly)) {

		grbl_.onLogLine(QString("[queue] failed to open job file: %1").arg(job.gcodePath));

		grblQueue_.removeAt(0);

		grblActiveJobIndex_ = -1;

		saveGrblQueueCheckpoint();

		updateGrblQueueUi();

		startNextGrblJobIfAny();

		return;

	}

	const QString gcode = QString::fromUtf8(f.readAll());

	auto detectAbsoluteModeFromGcode = [&](const QString &program, bool fallbackAbsolute) -> bool {

		// Scan the beginning of the program for an explicit coordinate mode command.

		// Prefer what the job actually requests (G90/G91) over whatever the last UI setting was.

		bool mode = fallbackAbsolute;

		int linesScanned = 0;

		int pos = 0;

		while (pos <= program.size() && linesScanned < 250) {

			const int nl = program.indexOf('\n', pos);

			QString line;

			if (nl < 0) {

				line = program.mid(pos);

				pos = program.size() + 1;

			} else {

				line = program.mid(pos, nl - pos);

				pos = nl + 1;

			}

			++linesScanned;

			const int semi = line.indexOf(';');

			if (semi >= 0) line.truncate(semi);

			// Strip simple parenthetical comments.

			while (true) {

				const int open = line.indexOf('(');

				if (open < 0) break;

				const int close = line.indexOf(')', open + 1);

				if (close < 0) {

					line.truncate(open);

					break;

				}

				line.remove(open, (close - open) + 1);

			}

			const QString u = line.toUpper();

			auto hasToken = [&](const QString &token) -> bool {

				int pos = 0;

				while (true) {

					pos = u.indexOf(token, pos);

					if (pos < 0) return false;

					const QChar before = (pos > 0) ? u[pos - 1] : QChar(' ');

					const QChar after = (pos + token.size() < u.size()) ? u[pos + token.size()] : QChar(' ');

					const bool beforeOk = !before.isLetterOrNumber() && before != '.' && before != '_';

					const bool afterOk = !after.isLetterOrNumber() && after != '.' && after != '_';

					if (beforeOk && afterOk) return true;

					pos += token.size();

				}

			};

			if (hasToken("G90")) mode = true;

			if (hasToken("G91")) mode = false;

		}

		return mode;

	};

	if (job.totalLines <= 0) {

		job.totalLines = cleanGcodeLinesForQueue(gcode).size();

	}

	// Validate file content hasn't changed since the job was queued (only matters when resuming)
	if (job.resumeLine > 0 && job.fileFingerprint != 0) {
		const quint64 currentFp = qHash(gcode.left(1024)) ^ quint64(gcode.size());
		if (currentFp != job.fileFingerprint) {
			if (grbl_.onLogLine) {
				grbl_.onLogLine(QStringLiteral("[warning] G-code file changed since job was queued. Restarting from line 0."));
			}
			job.resumeLine = 0;
		}
	}

	const int resumeLine = std::clamp(job.resumeLine, 0, std::max(0, job.totalLines));

	// In Absolute mode (G90), the job's coordinates only make sense once the machine's coordinate
	// system is known. Many controllers require homing ($H) after power-up to establish that.
	// If auto-home is enabled and we're starting from the beginning, prepend unlock + home.
	// EXCEPTION: If the job uses G92 (set work origin at current position), do NOT home -
	// the user wants to start from where the head is right now.

	const bool jobIsAbsolute = detectAbsoluteModeFromGcode(gcode, lastGcodeSettings_.useAbsolute);

	// Detect if job uses G92 X/Y (Current Position mode) - if so, don't auto-home
	// Look for "G92 X" or "G92 Y" which sets work origin, not just G92.1 which clears it

	static const QRegularExpression reG92WorkOrigin(QStringLiteral("G92\\s*[XY]"), QRegularExpression::CaseInsensitiveOption);
	const bool usesG92WorkOrigin = gcode.contains(reG92WorkOrigin);

	const QString grblState = grbl_.lastStatusState();

	const bool grblStateKnown = !grblState.isEmpty();

	const bool alreadyHomed = grblStateKnown && !grbl_.homingRequired() && grblState != QStringLiteral("ALARM");

	const bool shouldAutoHome = grblAutoHomeInAbsolute_ && jobIsAbsolute && (resumeLine == 0) && !usesG92WorkOrigin && !alreadyHomed;

	const bool shouldAutoUnlockRelative = (!jobIsAbsolute) && grblAutoUnlockInRelative_ && (resumeLine == 0);

	QString program = gcode;

	int startIndex = resumeLine;

	QString preamble;

	// Always unlock before streaming. This also helps when resuming mid-file.

	preamble += QStringLiteral("$X\n");

	if (resumeLine == 0) {

		if (shouldAutoHome) {

			preamble += QStringLiteral("$H\n");

			if (grblAutoUnlockAfterHome_) {

				preamble += QStringLiteral("$X\n");

			}

			if (grbl_.onLogLine) {

				grbl_.onLogLine(grblAutoUnlockAfterHome_

					? QStringLiteral("[auto] sending $X then $H then $X before job (Absolute mode)")

					: QStringLiteral("[auto] sending $X then $H before job (Absolute mode)"));

			}

		} else if (alreadyHomed) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] skipping $H (already homed)"));

			}

		} else if (usesG92WorkOrigin) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] sending $X before job (Current Position mode - no homing)"));

			}

		} else if (shouldAutoUnlockRelative) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] sending $X before job (Relative mode)"));

			}

		} else if (grbl_.onLogLine) {

			grbl_.onLogLine(QStringLiteral("[auto] sending $X before job"));

		}

	} else if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[auto] resume: sending $X before job"));

	}

	// For laser jobs, ensure the controller is in laser/spindle mode so S updates take effect.

	if (machineType_ == laserapp::MachineType::GrblLaser) {

		const bool useM4 = lastGcodeSettings_.useM4DynamicPower;

		preamble += useM4 ? QStringLiteral("M4 S0\n") : QStringLiteral("M3 S0\n");

	}

	// If we prepend a preamble, adjust the start index so resumes still begin at the right line.

	if (!preamble.trimmed().isEmpty()) {

		const int preCount = cleanGcodeLinesForQueue(preamble).size();

		program = preamble + program;

		// For fresh jobs (resumeLine=0), start from line 0 to include preamble.
		// For resumes, skip to the resume point in the original program (offset by preamble).

		startIndex = (resumeLine > 0) ? (preCount + resumeLine) : 0;

	}

	if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[queue] starting job at line %1 (resume %2)").arg(startIndex).arg(resumeLine));

	}

	if (grbl_.onLogLine) {

		const QStringList cleanedAll = cleanGcodeLinesForQueue(program);

		const int total = cleanedAll.size();

		const int si = std::clamp(startIndex, 0, std::max(0, total));

		grbl_.onLogLine(QStringLiteral("[gcode] total cleaned lines: %1").arg(total));

		// Preview first few lines to verify preamble (e.g., $X/M8) and coordinate mode.

		const int previewCount = std::min(12, std::max(0, total - si));

		for (int i = 0; i < previewCount; ++i) {

			grbl_.onLogLine(QStringLiteral("[gcode] %1: %2").arg(si + i).arg(cleanedAll[si + i]));

		}



		auto hasTokenIn = [&](const QString &u, const QString &token) -> bool {

			int pos = 0;

			while (true) {

				pos = u.indexOf(token, pos);

				if (pos < 0) return false;

				const QChar before = (pos > 0) ? u[pos - 1] : QChar(' ');

				const QChar after = (pos + token.size() < u.size()) ? u[pos + token.size()] : QChar(' ');

				const bool beforeOk = !before.isLetterOrNumber() && before != '.' && before != '_';

				const bool afterOk = !after.isLetterOrNumber() && after != '.' && after != '_';

				if (beforeOk && afterOk) return true;

				pos += token.size();

			}

		};



		bool hasM3orM4 = false;

		bool hasSPositive = false;

		QString firstSPositiveLine;

		// Scan a bounded window for laser power usage to avoid heavy work on huge files.

		const int scanLimit = std::min(total, si + 20000);

		const bool scanTruncated = (scanLimit < total);

		QRegularExpression reS(QStringLiteral("\\bS\\s*([-+]?[0-9]*\\.?[0-9]+)"));

		for (int i = si; i < scanLimit; ++i) {

			const QString u = cleanedAll[i].toUpper();

			if (!hasM3orM4 && (hasTokenIn(u, QStringLiteral("M3")) || hasTokenIn(u, QStringLiteral("M4")))) {

				hasM3orM4 = true;

			}

			if (!hasSPositive) {

				auto m = reS.match(u);

				if (m.hasMatch()) {

					bool okNum = false;

					const double sVal = m.captured(1).toDouble(&okNum);

					if (okNum && sVal > 0.0) {

						hasSPositive = true;

						firstSPositiveLine = cleanedAll[i];

					}

				}

			}

			if (hasM3orM4 && hasSPositive) {

				break;

			}

		}

		if (!hasM3orM4) {

			grbl_.onLogLine(QStringLiteral("[warning] gcode scan: no M3/M4 found in first %1 lines after start; laser may never enable").arg(scanLimit - si));

		}

		if (!hasSPositive) {

			grbl_.onLogLine(QStringLiteral("[warning] gcode scan: no S>0 found in first %1 lines after start; laser power may never be commanded").arg(scanLimit - si));

		} else {

			grbl_.onLogLine(QStringLiteral("[gcode] first S>0: %1").arg(firstSPositiveLine));

		}

		if (scanTruncated && (!hasM3orM4 || !hasSPositive)) {
			grbl_.onLogLine(QStringLiteral("[info] Note: only first 20,000 lines were scanned. File has %1 total lines.").arg(total));
		}

	}

	grbl_.startSendProgramFromLine(program, startIndex);

	// Start job timer for ETA calculation in Queue dock
	grblJobElapsed_.start();
	if (grblRunAgainButton_) grblRunAgainButton_->setVisible(false);
	// Show real-time override sliders
	if (grblOverrideWidget_) {
		if (grblFeedOverrideSlider_) grblFeedOverrideSlider_->setValue(100);
		if (grblPowerOverrideSlider_) grblPowerOverrideSlider_->setValue(100);
		grblOverrideWidget_->setVisible(true);
	}

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

}



void MainWindow::cancelActiveGrblJob() {

	grbl_.cancelSendAndStop();

	if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {

		const auto job = grblQueue_[grblActiveJobIndex_];

		if (!job.gcodePath.trimmed().isEmpty()) {

			QFile::remove(job.gcodePath);

		}

		grblQueue_.removeAt(grblActiveJobIndex_);

	}

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

}


void MainWindow::emergencyStopAll() {

	// 1) Cancel any active GRBL job (sends soft-reset 0x18 internally)
	if (grbl_.isConnected()) {
		grbl_.cancelSendAndStop();
	}

	// 2) Stop any active controller (Ruida, Smoothie, etc.)
	auto *ctrl = getActiveController();
	if (ctrl && ctrl->connectionState() == laserapp::ConnectionState::Connected) {
		ctrl->cancelJob();
	}

	// 3) Cancel queue state
	if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {
		const auto job = grblQueue_[grblActiveJobIndex_];
		if (!job.gcodePath.trimmed().isEmpty())
			QFile::remove(job.gcodePath);
		grblQueue_.removeAt(grblActiveJobIndex_);
	}
	grblActiveJobIndex_ = -1;
	grblIsQueueRunning_ = false;
	flushGrblQueueCheckpoint();
	updateGrblQueueUi();

	// 4) Release sleep guard
	sleepGuard_.release();

	// 5) Alert the user
	statusBar()->showMessage(QStringLiteral("EMERGENCY STOP — all outputs halted"), 15000);
	QApplication::beep();
}


void MainWindow::flushGrblQueueCheckpoint() {

	if (grblCheckpointTimer_ && grblCheckpointTimer_->isActive()) {

		grblCheckpointTimer_->stop();

	}

	saveGrblQueueCheckpointNow();

}



void MainWindow::saveGrblQueueCheckpoint() {

	if (!grblCheckpointTimer_) {

		grblCheckpointTimer_ = new QTimer(this);

		grblCheckpointTimer_->setSingleShot(true);

		connect(grblCheckpointTimer_, &QTimer::timeout, this, [this] {

			saveGrblQueueCheckpointNow();

		});

	}

	// Restart the timer so bursts of progress only write once.

	grblCheckpointTimer_->start(250);

}



void MainWindow::saveGrblQueueCheckpointNow() {

	QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));

	if (!dir.exists()) {

		dir.mkpath(".");

	}

	QJsonObject root;

	root["running"] = grblIsQueueRunning_;

	root["activeIndex"] = grblActiveJobIndex_;

	QJsonArray jobs;

	for (const auto &j : grblQueue_) {

		QJsonObject o;

		o["id"] = j.id;

		o["name"] = j.name;

		o["path"] = j.gcodePath;

		o["total"] = j.totalLines;

		o["resume"] = j.resumeLine;

		if (j.fileFingerprint != 0)
			o["fingerprint"] = QString::number(j.fileFingerprint);

		jobs.push_back(o);

	}

	root["jobs"] = jobs;

	const int sessionId = activeGrblSession().id;

	QSaveFile f(grblQueueCheckpointPath(sessionId));

	if (!f.open(QIODevice::WriteOnly)) {
		qWarning() << "flushGrblQueueCheckpoint: cannot open checkpoint file for writing:" << f.fileName();
		return;
	}

	const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);

	if (f.write(bytes) != bytes.size() || !f.commit()) {
		qWarning() << "Failed to save GRBL queue checkpoint to" << f.fileName();
	}

}



void MainWindow::loadGrblQueueCheckpoint() {

	const int sessionId = activeGrblSession().id;

	QFile f(grblQueueCheckpointPath(sessionId));

	if (!f.exists()) {

		return;

	}

	if (!f.open(QIODevice::ReadOnly)) {

		return;

	}

	QJsonParseError err;

	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);

	if (err.error != QJsonParseError::NoError || !doc.isObject()) {

		return;

	}

	const QJsonObject root = doc.object();

	grblQueue_.clear();

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

	const QJsonArray jobs = root.value("jobs").toArray();

	for (const auto &v : jobs) {

		if (!v.isObject()) continue;

		const QJsonObject o = v.toObject();

		GrblJob j;

		j.id = o.value("id").toString();

		j.name = o.value("name").toString();

		j.gcodePath = o.value("path").toString();

		j.totalLines = o.value("total").toInt();

		j.resumeLine = o.value("resume").toInt();

		j.fileFingerprint = o.value("fingerprint").toString().toULongLong();

		if (j.gcodePath.trimmed().isEmpty()) continue;

		if (!QFile::exists(j.gcodePath)) {

			continue;

		}

		grblQueue_.push_back(j);

	}

	// Never auto-run on startup; user connects and presses Start Queue.

	(void)root;

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

}



// Helper Functions - GRBL Session Management

MainWindow::GrblSession &MainWindow::activeGrblSession() {

	if (grblActiveIndex_ < 0 || grblActiveIndex_ >= grblSessions_.size()) {

		activeGrbl();

	}

	return *grblSessions_[grblActiveIndex_];

}


laserapp::LaserController* MainWindow::getActiveController() const {
	// Try FleetManager first — if it has an active session with a controller, use that
	if (fleetManager_) {
		auto *ctrl = fleetManager_->activeController();
		if (ctrl)
			return ctrl;
	}

	QString mt;
	{
		const QString activeName = ProfilesManager::instance().activeMachineName().trimmed();
		if (!activeName.isEmpty()) {
			const auto mp = ProfilesManager::instance().machineByName(activeName);
			mt = mp.extras.value(QStringLiteral("machineType")).toString().trimmed().toLower();
		}
	}

	const SendMethod method = activeMachinePreferredSendMethod();
	switch (method) {
		case SendMethod::Ruida:
			return ruidaController_;
		case SendMethod::GcodeController:
			// Explicit controller mode (Smoothie/Industrial/Galvo/etc.) — return by
			// active machine profile first, then fallback by connected state.
			if (mt == QStringLiteral("smoothie") && smoothieController_)
				return smoothieController_;
			if (mt == QStringLiteral("industrial") && industrialController_)
				return industrialController_;
			if (mt == QStringLiteral("galvo_ezcad") && galvoController_)
				return galvoController_;
			if (mt == QStringLiteral("ruida_dsp") && ruidaController_)
				return ruidaController_;
			if (smoothieController_)
				return smoothieController_;
			if (industrialController_)
				return industrialController_;
			if (galvoController_)
				return galvoController_;
			break;
		case SendMethod::GrblSerial:
		case SendMethod::XtoolWifi:
			// GRBL handles both serial and xTool Wi-Fi (Wi-Fi uses GRBL for commands)
			return nullptr; // Use legacy grbl_ for now
		case SendMethod::Unsupported:
		default: {
			// Check if any other controller is connected
			if (smoothieController_ && smoothieController_->connectionState() == laserapp::ConnectionState::Connected)
				return smoothieController_;
			if (galvoController_ && galvoController_->connectionState() == laserapp::ConnectionState::Connected)
				return galvoController_;
			if (industrialController_ && industrialController_->connectionState() == laserapp::ConnectionState::Connected)
				return industrialController_;
			return nullptr;
		}
	}
	return nullptr;
}






MainWindow::GrblSession &MainWindow::createGrblSession(const QString &label) {

	auto s = QSharedPointer<GrblSession>::create();

	s->id = grblNextId_++;

	s->label = label.isEmpty() ? QStringLiteral("Controller %1").arg(s->id) : label;

	s->controller = QSharedPointer<laserapp::GrblController>::create(this);

	if (grblPortCombo_) s->portName = grblPortCombo_->currentText().trimmed();

	if (grblBaudCombo_) s->baudRate = grblBaudCombo_->currentText().toInt();

	if (grblFirmwareCombo_) s->firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

	if (grblFileLogCheck_) s->logEnabled = grblFileLogCheck_->isChecked();

	if (grblFileLogPathEdit_) s->logPath = grblFileLogPathEdit_->text().trimmed();

	grblSessions_.push_back(s);

	rebuildGrblControllerCombo();

	return *grblSessions_.last();

}



laserapp::GrblController *MainWindow::activeGrbl() {

	if (grblActiveIndex_ < 0 || grblActiveIndex_ >= grblSessions_.size()) {

		if (grblSessions_.isEmpty()) {

			auto s = QSharedPointer<GrblSession>::create();

			s->id = grblNextId_++;

			s->label = QStringLiteral("Controller %1").arg(s->id);

			s->controller = QSharedPointer<laserapp::GrblController>::create(this);

			grblSessions_.push_back(s);

		}

		grblActiveIndex_ = 0;

	}

	return grblSessions_[grblActiveIndex_]->controller.data();

}



	static QStringList cleanGcodeLinesForQueue(const QString &programText) {

		QStringList lines = programText.split('\n');

		QStringList cleaned;

		cleaned.reserve(lines.size());

		for (QString line : lines) {

			line = line.trimmed();

			if (line.isEmpty()) continue;

			if (line.startsWith(';')) continue;

			const int sc = line.indexOf(';');

			if (sc >= 0) line = line.left(sc).trimmed();

			if (line.isEmpty()) continue;

			cleaned.push_back(line);

		}

		return cleaned;

	}



	laserapp::GcodeSettings MainWindow::makeFrameSettings() const {

		laserapp::GcodeSettings s = lastGcodeSettings_;

		s.machineType = laserapp::MachineType::GrblLaser;

		s.kerfWidthMm = 0.0;

		s.maxContinuousLaserOnSec = 0.0;

		s.useM4DynamicPower = false;

		s.pathOptimizeMode = laserapp::PathOptimizeMode::Off;

		// Use user-configurable frame speed and power

		s.feedRateMmPerMin = grblFrameSpeedMmPerMin_;

		s.rapidRateMmPerMin = grblFrameSpeedMmPerMin_;

		s.powerS = grblFramePowerS_;

		return s;

	}



	laserapp::SvgLayer MainWindow::makeFrameLayer(const laserapp::GcodeSettings &s) const {

		laserapp::SvgLayer layer;

		layer.name = "Frame";

		layer.color = Qt::black;

		layer.opType = laserapp::LayerOperationType::Cut;

		layer.engraveMode = laserapp::EngraveMode::Line;

		layer.feedRateMmPerMin = s.feedRateMmPerMin;

		layer.powerS = s.powerS;

		layer.passes = 1;

		return layer;

	}



	static bool convertImageToOutlinePath(laserapp::SvgShape &shape, const laserapp::GcodeSettings &settings);

	QString MainWindow::buildFrameGcodeForSelection(bool boundingRect, QString *warningsOut) {

		if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

			if (warningsOut) *warningsOut = "No shapes.";

			return {};

		}

		const QVector<int> selected = (preview_ && preview_->isStructuredMode()) ? preview_->selectedShapeIndices() : QVector<int>();

		if (!boundingRect && selected.isEmpty()) {

			if (warningsOut) *warningsOut = "Select one or more shapes first.";

			return {};

		}



		laserapp::SvgDocument doc = *structuredDoc_;

		const laserapp::GcodeSettings frameSettings = makeFrameSettings();

		doc.layers.clear();

		doc.layers.push_back(makeFrameLayer(frameSettings));

		doc.shapes.clear();



		if (boundingRect) {

			QRectF b;

			bool ok = false;

			if (!selected.isEmpty()) {

				ok = selectionBounds(selected, b);

			}

			if (!ok) {

				b = documentBoundsInScene(*structuredDoc_);

				ok = b.isValid() && b.width() > 1e-9 && b.height() > 1e-9;

			}

			if (!ok) {

				if (warningsOut) *warningsOut = "No measurable bounds.";

				return {};

			}

			// Clamp frame bounds to the workspace to prevent machine soft-limit errors.
			{
				const double unit = std::max(1e-9, frameSettings.mmPerSvgUnit);
				const double maxSvgX = frameSettings.canvasWidthMm / unit;
				const double maxSvgY = frameSettings.canvasHeightMm / unit;
				const QRectF workspace(0, 0, maxSvgX, maxSvgY);
				b = b.intersected(workspace);
				if (b.width() <= 1e-9 || b.height() <= 1e-9) {
					if (warningsOut) *warningsOut = "Frame bounds entirely outside workspace.";
					return {};
				}
			}

			laserapp::SvgShape r;

			r.type = laserapp::SvgShapeType::Rect;

			r.layerIndex = 0;

			r.outputEnabled = true;

			r.groupId = 0;

			r.translate = QPointF(0, 0);

			r.transform = QTransform();

			r.rect = QRectF(b.x(), b.y(), b.width(), b.height());

			r.style.fillNone = true;

			r.style.fill = Qt::transparent;

			r.style.stroke = Qt::black;

			r.style.strokeWidth = 1.0;

			doc.shapes.push_back(std::move(r));

		} else {

			doc.shapes.reserve(selected.size());

			for (int idx : selected) {

				if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

				laserapp::SvgShape s = structuredDoc_->shapes[idx];

				s.layerIndex = 0;

				s.outputEnabled = true;

				s.groupId = 0;

				s.style.fillNone = true;

				s.style.fill = Qt::transparent;

				s.style.stroke = Qt::black;

				s.style.strokeWidth = 1.0;

				if (s.type == laserapp::SvgShapeType::Image) {

					// Try to trace actual burn area outline for alignment accuracy
					if (!convertImageToOutlinePath(s, frameSettings)) {
						// Tracing failed - convert to bounding path
						QPainterPath imgPath = shapeToScenePath(s);
						if (imgPath.isEmpty()) {
							imgPath.addRect(s.rect);
							const QTransform m = QTransform::fromTranslate(s.translate.x(), s.translate.y()) * s.transform;
							imgPath = m.map(imgPath);
						}
						s.type = laserapp::SvgShapeType::Path;
						s.path = imgPath;
						s.href.clear();
						s.rasterOverridesEnabled = false;
						s.translate = QPointF(0, 0);
						s.transform = QTransform();
					}

				}

				// For text, convert to path outlines
				if (s.type == laserapp::SvgShapeType::Text) {
					QPainterPath textPath = shapeToScenePath(s);
					if (!textPath.isEmpty()) {
						s.type = laserapp::SvgShapeType::Path;
						s.path = textPath;
						s.translate = QPointF(0, 0);
						s.transform = QTransform();
					}
				}

				doc.shapes.push_back(std::move(s));

			}

			if (doc.shapes.isEmpty()) {

				if (warningsOut) *warningsOut = "Selection produced no frame-able shapes.";

				return {};

			}

		}



		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);

		if (warningsOut) {

			*warningsOut = res.warnings;

		}

		return res.gcode;

	}



	// Helper function to trace image outline for frame operation
	static bool convertImageToOutlinePath(laserapp::SvgShape &shape, const laserapp::GcodeSettings &settings) {
		if (shape.type != laserapp::SvgShapeType::Image || shape.href.isEmpty()) {
			return false;
		}

		// Load image
		QImage img = loadImageFromHref(shape.href);
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			return false;
		}

		// Convert to ARGB32
		img = img.convertToFormat(QImage::Format_ARGB32);
		if (img.isNull()) {
			return false;
		}

		// The target rectangle starts as shape.rect but will be adjusted for crop
		QRectF targetRect = shape.rect.normalized();
		if (targetRect.width() <= 0.0 || targetRect.height() <= 0.0) {
			return false;
		}

		// Apply crop if enabled and adjust target rect accordingly
		if (shape.cropEnabled) {
			const QRectF crop01 = shape.cropRect01.normalized();
			const double x0 = std::clamp(crop01.x(), 0.0, 1.0);
			const double y0 = std::clamp(crop01.y(), 0.0, 1.0);
			const double x1 = std::clamp(crop01.x() + crop01.width(), 0.0, 1.0);
			const double y1 = std::clamp(crop01.y() + crop01.height(), 0.0, 1.0);

			if (x1 > x0 + 1e-12 && y1 > y0 + 1e-12) {
				const int w = img.width();
				const int h = img.height();
				const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
				const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
				const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
				const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
				const QRect cropPx(ix0, iy0, ix1 - ix0, iy1 - iy0);

				if (cropPx.isValid() && cropPx.width() > 0 && cropPx.height() > 0) {
					// Crop the image
					img = img.copy(cropPx);

					// Adjust target rect to match the cropped region
					// The crop is in normalized 0-1 space relative to the original image
					targetRect = QRectF(
						targetRect.left() + x0 * targetRect.width(),
						targetRect.top() + y0 * targetRect.height(),
						(x1 - x0) * targetRect.width(),
						(y1 - y0) * targetRect.height()
					);
				}
			}
		}

		const QRectF r = targetRect;

		// Apply hue band filter if enabled
		if (shape.hueBandEnabled) {
			const int start = std::clamp(shape.hueStartDeg, 0, 359);
			const int end = std::clamp(shape.hueEndDeg, 0, 359);
			const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
			const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;

			auto hueInRangeDeg = [](int h, int start, int end) -> bool {
				start = (start % 360 + 360) % 360;
				end = (end % 360 + 360) % 360;
				h = (h % 360 + 360) % 360;
				if (start <= end) return h >= start && h <= end;
				return h >= start || h <= end;
			};
			auto circularDistanceDeg = [](int a, int b) -> int {
				a = (a % 360 + 360) % 360;
				b = (b % 360 + 360) % 360;
				const int d = std::abs(a - b);
				return std::min(d, 360 - d);
			};
			auto hueBandWeight01 = [&](const QRgb px, int startDeg, int endDeg, int overlapDeg, double neutralW) -> double {
				const int a = qAlpha(px);
				if (a <= 0) return 0.0;
				QColor c = QColor::fromRgba(px);
				int hh = -1, ss = 0, vv = 0, aa = 0;
				c.getHsv(&hh, &ss, &vv, &aa);
				if (hh < 0 || ss < 16) return std::clamp(neutralW, 0.0, 1.0);
				if (hueInRangeDeg(hh, startDeg, endDeg)) return 1.0;
				if (overlapDeg > 0) {
					const int d = std::min(circularDistanceDeg(hh, startDeg), circularDistanceDeg(hh, endDeg));
					if (d <= overlapDeg) {
						return std::clamp(1.0 - (double(d) / double(overlapDeg)), 0.0, 1.0);
					}
				}
				return 0.0;
			};

			for (int y = 0; y < img.height(); ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					const QRgb px = row[x];
					const int a = qAlpha(px);
					if (a == 0) continue;
					const double wgt = hueBandWeight01(px, start, end, overlap, neutralW);
					const int na = std::clamp(int(std::round(double(a) * wgt)), 0, 255);
					row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
				}
			}
		}

		// Apply clip path if enabled
		if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
			img = laserapp::applyClipPathMask(std::move(img), shape.clipPath, r);
		}

		// Apply preprocessing (brightness, contrast, sharpen, despeckle, tone)
		laserapp::RasterToneSettings tone;
		tone.enabled = settings.rasterToneEnabled;
		tone.black = settings.rasterToneBlack;
		tone.white = settings.rasterToneWhite;
		tone.gamma100 = settings.rasterToneGamma100;
		img = laserapp::applyRasterPreprocess(std::move(img), settings.rasterAutoLevel,
			settings.rasterBrightness, settings.rasterContrast,
			settings.rasterSharpen, settings.rasterDespeckle, tone);

		// Apply threshold if enabled
		if (settings.rasterThresholdEnabled) {
			laserapp::RasterThresholdSettings ts;
			ts.enabled = true;
			ts.autoThreshold = settings.rasterThresholdAuto;
			ts.threshold = settings.rasterThresholdValue;
			img = laserapp::applyBinaryThreshold(std::move(img), ts, settings.rasterInvert, nullptr);
		}

		// Trace the binary mask to a path
		QPainterPath outlinePath = laserapp::traceBinaryMaskToPath(img, r);
		if (outlinePath.isEmpty()) {
			return false;
		}

		// Convert shape to path type with the traced outline
		// The path is already in absolute SVG coordinates (targetRect), so clear transforms
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = outlinePath;
		shape.href.clear();
		shape.rasterOverridesEnabled = false;
		shape.translate = QPointF(0, 0);
		shape.transform = QTransform();

		return true;
	}

	QString MainWindow::buildFrameOutlineGcode(QString *warningsOut) {
		// Build G-code that traces actual shape outlines (silhouettes) instead of bounding box.
		if (!structuredDoc_.has_value()) {
			if (warningsOut) *warningsOut = QStringLiteral("No document available.");
			return {};
		}

		laserapp::SvgDocument doc = *structuredDoc_;
		doc = applyAutomaticPartAlignment(doc);
		laserapp::GcodeSettings frameSettings = makeFrameSettings();

		// Use frame layer for all shapes
		doc.layers.clear();
		doc.layers.push_back(makeFrameLayer(frameSettings));

		// Remove disabled shapes and convert enabled ones to outline-only rendering
		QVector<laserapp::SvgShape> outlineShapes;
		outlineShapes.reserve(doc.shapes.size());

		for (auto &shape : doc.shapes) {
			if (!shape.outputEnabled) continue;

			shape.layerIndex = 0;
			shape.style.fillNone = true;
			shape.style.fill = Qt::transparent;
			shape.style.stroke = Qt::black;
			shape.style.strokeWidth = 1.0;

			// For images, trace actual burn area outline
			if (shape.type == laserapp::SvgShapeType::Image) {
				if (!convertImageToOutlinePath(shape, frameSettings)) {
					// Tracing failed - convert to a Path using the image's bounding geometry
					// (preserves translate/transform so the rect appears at the right position)
					QPainterPath imgPath = shapeToScenePath(shape);
					if (imgPath.isEmpty()) {
						imgPath.addRect(shape.rect);
						const QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
						imgPath = m.map(imgPath);
					}
					shape.type = laserapp::SvgShapeType::Path;
					shape.path = imgPath;
					shape.href.clear();
					shape.rasterOverridesEnabled = false;
					shape.translate = QPointF(0, 0);
					shape.transform = QTransform();
				}
			}

			// For text, convert to path outlines
			if (shape.type == laserapp::SvgShapeType::Text) {
				QPainterPath textPath = shapeToScenePath(shape);
				if (!textPath.isEmpty()) {
					shape.type = laserapp::SvgShapeType::Path;
					shape.path = textPath;
					shape.translate = QPointF(0, 0);
					shape.transform = QTransform();
				}
			}

			outlineShapes.push_back(std::move(shape));
		}

		if (outlineShapes.isEmpty()) {
			if (warningsOut) *warningsOut = QStringLiteral("No output-enabled shapes to frame.");
			return {};
		}

		// Clamp outline shapes to workspace bounds to prevent machine soft-limit errors.
		{
			const double unit = std::max(1e-9, frameSettings.mmPerSvgUnit);
			const double maxSvgX = frameSettings.canvasWidthMm / unit;
			const double maxSvgY = frameSettings.canvasHeightMm / unit;
			const QRectF workspace(0, 0, maxSvgX, maxSvgY);

			QVector<laserapp::SvgShape> clampedShapes;
			clampedShapes.reserve(outlineShapes.size());

			for (auto &shape : outlineShapes) {
				// Compute the shape's scene-space bounding rect
				QRectF shapeBounds;
				if (shape.type == laserapp::SvgShapeType::Path && !shape.path.isEmpty()) {
					QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
					shapeBounds = m.mapRect(shape.path.boundingRect());
				} else {
					QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
					shapeBounds = m.mapRect(shape.rect);
				}

				// Skip shapes entirely outside workspace
				if (!shapeBounds.intersects(workspace)) continue;

				// If shape is entirely inside workspace, keep as-is
				if (workspace.contains(shapeBounds)) {
					clampedShapes.push_back(std::move(shape));
					continue;
				}

				// Shape partially outside: clip to workspace using QPainterPath intersection
				QPainterPath scenePath = shapeToScenePath(shape);
				if (scenePath.isEmpty()) {
					scenePath.addRect(shapeBounds);
				}
				QPainterPath workspacePath;
				workspacePath.addRect(workspace);
				QPainterPath clipped = main_helpers::safeIntersect(scenePath, workspacePath);
				if (clipped.isEmpty()) continue;

				shape.type = laserapp::SvgShapeType::Path;
				shape.path = clipped;
				shape.translate = QPointF(0, 0);
				shape.transform = QTransform();
				clampedShapes.push_back(std::move(shape));
			}

			if (clampedShapes.isEmpty()) {
				if (warningsOut) *warningsOut = QStringLiteral("Frame outlines entirely outside workspace.");
				return {};
			}

			outlineShapes = std::move(clampedShapes);
		}

		doc.shapes = std::move(outlineShapes);
#ifdef QT_DEBUG
		qDebug() << "[Frame Outline] Generating G-code for" << doc.shapes.size() << "shape outlines";
#endif

		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);
		if (warningsOut) *warningsOut = res.warnings;
		return res.gcode;
	}

	QString MainWindow::buildFrameGcodeForBoundsMm(const QRectF &boundsMm, QString *warningsOut) {

		if (!boundsMm.isValid() || boundsMm.width() <= 1e-9 || boundsMm.height() <= 1e-9) {

			if (warningsOut) *warningsOut = QStringLiteral("No measurable job bounds.");

			return {};

		}

		// Clamp to workspace to prevent machine soft-limit errors.
		const QRectF workspaceMm(0, 0,
			std::max(1.0, lastGcodeSettings_.canvasWidthMm),
			std::max(1.0, lastGcodeSettings_.canvasHeightMm));
		QRectF clampedMm = boundsMm.intersected(workspaceMm);
		if (clampedMm.width() <= 1e-9 || clampedMm.height() <= 1e-9) {
			if (warningsOut) *warningsOut = QStringLiteral("Frame bounds entirely outside workspace.");
			return {};
		}

		laserapp::SvgDocument doc;

		laserapp::GcodeSettings frameSettings = makeFrameSettings();

		// The bounds we have are in mm (from parsed G-code), so treat doc units as mm.

		frameSettings.mmPerSvgUnit = 1.0;

		doc.layers.clear();

		doc.layers.push_back(makeFrameLayer(frameSettings));

		doc.shapes.clear();



		laserapp::SvgShape r;

		r.type = laserapp::SvgShapeType::Rect;

		r.layerIndex = 0;

		r.outputEnabled = true;

		r.groupId = 0;

		r.translate = QPointF(0, 0);

		r.transform = QTransform();

		r.rect = QRectF(clampedMm.x(), clampedMm.y(), clampedMm.width(), clampedMm.height());

		r.style.fillNone = true;

		r.style.fill = Qt::transparent;

		r.style.stroke = Qt::black;

		r.style.strokeWidth = 1.0;

		doc.shapes.push_back(std::move(r));



		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);

		if (warningsOut) *warningsOut = res.warnings;

		return res.gcode;

	}

