// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "firmware_uploader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
#include <QProcess>
#endif
#include <QStandardPaths>
#include <QTimer>

#if defined(LASERAPP_USE_QT_SERIALPORT)
	#include <QSerialPortInfo>
#endif

namespace laserapp {

FirmwareUploader::FirmwareUploader(QObject *parent)
	: QObject(parent) {}

FirmwareUploader::~FirmwareUploader() {
	cancel();
}

bool FirmwareUploader::isRunning() const {
	return state_ != State::Idle
		&& state_ != State::Succeeded
		&& state_ != State::Failed;
}

void FirmwareUploader::setState(State s) {
	state_ = s;
	emit stateChanged(s);
}

void FirmwareUploader::fail(const QString &msg) {
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
	if (proc_) {
		proc_->kill();
		proc_->waitForFinished(1000);
		proc_->deleteLater();
		proc_ = nullptr;
	}
#endif
	setState(State::Failed);
	emit uploadFailed(msg);
}

void FirmwareUploader::cancel() {
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
	if (proc_) {
		proc_->kill();
		proc_->waitForFinished(1000);
		proc_->deleteLater();
		proc_ = nullptr;
	}
#endif
	if (isRunning()) {
		setState(State::Idle);
	}
}

// ─── CLI discovery ──────────────────────────────────────────────────────────

QString FirmwareUploader::findArduinoCli() const {
	// 1. Check PATH
	const QString inPath = QStandardPaths::findExecutable(
		QStringLiteral("arduino-cli"));
	if (!inPath.isEmpty()) return inPath;

	// 2. Common Windows locations
	const QStringList candidates = {
		QCoreApplication::applicationDirPath()
			+ QStringLiteral("/tools/arduino-cli.exe"),
		QDir::homePath() + QStringLiteral("/bin/arduino-cli.exe"),
		QDir::homePath() + QStringLiteral("/Arduino/arduino-cli.exe"),
		QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
			+ QStringLiteral("/Arduino15/arduino-cli.exe"),
		QStringLiteral("C:/Program Files/Arduino CLI/arduino-cli.exe"),
	};
	for (const QString &c : candidates) {
		if (QFileInfo::exists(c)) return c;
	}
	return {};
}

QString FirmwareUploader::resolveSketchPath() const {
	// Primary: deployed layout — firmware/ next to executable
	const QString appDir = QCoreApplication::applicationDirPath();
	const QString deployed = appDir + QStringLiteral("/firmware/axisglam_auxiliary");
	if (QFileInfo::exists(deployed + QStringLiteral("/axisglam_auxiliary.ino"))) {
		return deployed;
	}

	// Fallback: development layout — walk up from build/Release/ to source root
	QDir dir(appDir);
	for (int i = 0; i < 4; ++i) {
		dir.cdUp();
		const QString devPath = dir.absolutePath()
			+ QStringLiteral("/firmware/axisglam_auxiliary");
		if (QFileInfo::exists(devPath + QStringLiteral("/axisglam_auxiliary.ino"))) {
			return devPath;
		}
	}
	return {};
}

// ─── Process management ─────────────────────────────────────────────────────

void FirmwareUploader::runCli(const QStringList &args) {
#if !defined(QT_FEATURE_process) || QT_FEATURE_process != 1
	Q_UNUSED(args)
	fail(QStringLiteral("Process execution is not supported on this platform"));
	return;
#else
	if (proc_) {
		proc_->deleteLater();
	}
	proc_ = new QProcess(this);
	stdoutBuf_.clear();
	stderrBuf_.clear();

	connect(proc_, &QProcess::readyReadStandardOutput, this, [this]() {
		stdoutBuf_.append(proc_->readAllStandardOutput());
	});
	connect(proc_, &QProcess::readyReadStandardError, this, [this]() {
		stderrBuf_.append(proc_->readAllStandardError());
	});
	connect(proc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
			this, [this](int exitCode, QProcess::ExitStatus) {
				onProcessFinished(exitCode);
			});
	connect(proc_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
		onProcessError();
	});

	proc_->start(cliPath_, args);
#endif
}

void FirmwareUploader::onProcessError() {
#if !defined(QT_FEATURE_process) || QT_FEATURE_process != 1
	return;
#else
	if (!isRunning()) return;
	const QString err = proc_ ? proc_->errorString() : QStringLiteral("Unknown error");
	fail(QStringLiteral("Process error: %1").arg(err));
#endif
}

void FirmwareUploader::onProcessFinished(int exitCode) {
#if !defined(QT_FEATURE_process) || QT_FEATURE_process != 1
	Q_UNUSED(exitCode)
	return;
#else
	if (!isRunning()) return;

	if (exitCode != 0) {
		const QString err = QString::fromUtf8(stderrBuf_).trimmed();
		const QString stdout_ = QString::fromUtf8(stdoutBuf_).trimmed();
		const QString detail = err.isEmpty() ? stdout_ : err;

		// If upload failed with a bootloader error, retry with alternative FQBN
		if (state_ == State::Uploading && isBootloaderError(detail)
				&& fqbnRetryIndex_ < fqbnRetryList_.size()) {
			fqbn_ = fqbnRetryList_[fqbnRetryIndex_++];
			// Extract core ID from new FQBN
			const int lastColon = fqbn_.lastIndexOf(':');
			coreId_ = (lastColon > 0) ? fqbn_.left(lastColon)
				: QStringLiteral("arduino:avr");
			emit progressMessage(
				QStringLiteral("Board type mismatch, retrying with: %1").arg(fqbn_));
			stepCompile(); // Must recompile for the new FQBN
			return;
		}

		fail(QStringLiteral("Step failed (exit %1):\n%2")
			.arg(exitCode)
			.arg(detail.isEmpty() ? QStringLiteral("No error output") : detail));
		return;
	}

	switch (state_) {
	case State::DetectingBoard:
		if (!parseBoardListJson(stdoutBuf_)) {
			guessFqbnFromSerialPort();
		}
		if (fqbn_.isEmpty()) {
			fqbn_ = QStringLiteral("arduino:avr:uno");
			coreId_ = QStringLiteral("arduino:avr");
			emit progressMessage(
				QStringLiteral("Board not detected, assuming Arduino Uno"));
		}
		buildFqbnRetryList();
		stepInstallCore();
		break;
	case State::InstallingCore:
		stepInstallLibs();
		break;
	case State::InstallingLibs:
		stepCompile();
		break;
	case State::Compiling:
		stepUpload();
		break;
	case State::Uploading:
		setState(State::Succeeded);
		emit progressMessage(QStringLiteral("Firmware upload complete!"));
		emit uploadSucceeded();
		break;
	default:
		break;
	}
#endif
}

// ─── Board detection ────────────────────────────────────────────────────────

bool FirmwareUploader::parseBoardListJson(const QByteArray &json) {
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

	const QJsonArray ports = doc.object()
		.value(QStringLiteral("detected_ports")).toArray();

	for (const QJsonValue &portVal : ports) {
		const QJsonObject portObj = portVal.toObject();
		const QJsonObject portInfo = portObj.value(QStringLiteral("port")).toObject();
		const QString addr = portInfo.value(QStringLiteral("address")).toString();

		if (addr.compare(portName_, Qt::CaseInsensitive) != 0) continue;

		const QJsonArray boards = portObj.value(QStringLiteral("matching_boards")).toArray();
		if (boards.isEmpty()) continue;

		const QJsonObject board = boards.first().toObject();
		fqbn_ = board.value(QStringLiteral("fqbn")).toString();
		if (!fqbn_.isEmpty()) {
			// Extract core ID from FQBN (e.g. "arduino:avr:uno" → "arduino:avr")
			const int lastColon = fqbn_.lastIndexOf(':');
			coreId_ = (lastColon > 0) ? fqbn_.left(lastColon) : QStringLiteral("arduino:avr");
			emit progressMessage(
				QStringLiteral("Detected board: %1 (%2)")
					.arg(board.value(QStringLiteral("name")).toString(), fqbn_));
			return true;
		}
	}
	return false;
}

void FirmwareUploader::guessFqbnFromSerialPort() {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	const auto ports = QSerialPortInfo::availablePorts();
	for (const QSerialPortInfo &info : ports) {
		if (info.portName().compare(portName_, Qt::CaseInsensitive) != 0) continue;

		const quint16 vid = info.vendorIdentifier();
		const quint16 pid = info.productIdentifier();

		if (vid == 0x2341) {
			// Arduino LLC
			if (pid == 0x0042 || pid == 0x0010) {
				fqbn_ = QStringLiteral("arduino:avr:mega:cpu=atmega2560");
			} else {
				fqbn_ = QStringLiteral("arduino:avr:uno");
			}
		} else if (vid == 0x1A86) {
			// CH340 clone — most commonly Nano
			fqbn_ = QStringLiteral("arduino:avr:nano:cpu=atmega328old");
		} else if (vid == 0x0403) {
			// FTDI clone
			fqbn_ = QStringLiteral("arduino:avr:nano:cpu=atmega328old");
		} else {
			// Unknown — default to Uno
			fqbn_ = QStringLiteral("arduino:avr:uno");
		}
		coreId_ = QStringLiteral("arduino:avr");
		emit progressMessage(
			QStringLiteral("Guessed board from VID/PID: %1").arg(fqbn_));
		return;
	}
#endif
}

// ─── FQBN retry logic ────────────────────────────────────────────────────────

void FirmwareUploader::buildFqbnRetryList() {
	const QStringList allFqbns = {
		QStringLiteral("arduino:avr:uno"),
		QStringLiteral("arduino:avr:nano:cpu=atmega328old"),
		QStringLiteral("arduino:avr:nano:cpu=atmega328"),
		QStringLiteral("arduino:avr:mega:cpu=atmega2560"),
	};
	fqbnRetryList_.clear();
	fqbnRetryIndex_ = 0;
	for (const QString &f : allFqbns) {
		if (f != fqbn_) {
			fqbnRetryList_.append(f);
		}
	}
}

bool FirmwareUploader::isBootloaderError(const QString &error) const {
	return error.contains(QStringLiteral("not in sync"), Qt::CaseInsensitive)
		|| error.contains(QStringLiteral("programmer is not responding"), Qt::CaseInsensitive)
		|| error.contains(QStringLiteral("stk500"), Qt::CaseInsensitive);
}

// ─── Workflow steps ─────────────────────────────────────────────────────────

void FirmwareUploader::startUpload(const QString &portName) {
	if (isRunning()) return;
	portName_ = portName;
	fqbn_.clear();
	coreId_.clear();
	stdoutBuf_.clear();
	stderrBuf_.clear();
	fqbnRetryList_.clear();
	fqbnRetryIndex_ = 0;
	sketchPath_ = resolveSketchPath();
	if (sketchPath_.isEmpty()) {
		fail(QStringLiteral(
			"Could not find the firmware sketch.\n"
			"Expected at: <app>/firmware/axisglam_auxiliary/axisglam_auxiliary.ino"));
		return;
	}
	emit progressMessage(QStringLiteral("Found sketch: %1").arg(sketchPath_));
	stepDetectCli();
}

void FirmwareUploader::stepDetectCli() {
	setState(State::DetectingCli);
	emit progressMessage(QStringLiteral("Searching for arduino-cli..."));
	cliPath_ = findArduinoCli();
	if (cliPath_.isEmpty()) {
		fail(QStringLiteral(
			"arduino-cli was not found.\n\n"
			"Install from: https://arduino.github.io/arduino-cli/installation/\n"
			"Or place arduino-cli.exe in the 'tools' folder next to the application."));
		return;
	}
	emit progressMessage(QStringLiteral("Found: %1").arg(cliPath_));
	stepDetectBoard();
}

void FirmwareUploader::stepDetectBoard() {
	setState(State::DetectingBoard);
	emit progressMessage(QStringLiteral("Detecting board on %1...").arg(portName_));
	runCli({QStringLiteral("board"), QStringLiteral("list"),
			QStringLiteral("--format"), QStringLiteral("json")});
}

void FirmwareUploader::stepInstallCore() {
	setState(State::InstallingCore);
	emit progressMessage(
		QStringLiteral("Installing core %1 (may take a minute)...").arg(coreId_));
	runCli({QStringLiteral("core"), QStringLiteral("install"), coreId_});
}

void FirmwareUploader::stepInstallLibs() {
	setState(State::InstallingLibs);
	emit progressMessage(QStringLiteral("Installing Servo library..."));
	runCli({QStringLiteral("lib"), QStringLiteral("install"), QStringLiteral("Servo")});
}

void FirmwareUploader::stepCompile() {
	setState(State::Compiling);
	emit progressMessage(QStringLiteral("Compiling firmware..."));
	runCli({QStringLiteral("compile"),
			QStringLiteral("--fqbn"), fqbn_,
			sketchPath_});
}

void FirmwareUploader::stepUpload() {
	setState(State::Uploading);
	emit progressMessage(
		QStringLiteral("Uploading to %1 (board: %2)...").arg(portName_, fqbn_));
	runCli({QStringLiteral("upload"),
			QStringLiteral("--fqbn"), fqbn_,
			QStringLiteral("--port"), portName_,
			sketchPath_});
}

} // namespace laserapp
