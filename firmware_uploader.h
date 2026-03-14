// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

namespace laserapp {

/// Wraps arduino-cli to detect boards, install cores, compile, and upload
/// the bundled AxisGlam auxiliary firmware to an Arduino over a serial port.
///
/// Usage:
///   auto *up = new FirmwareUploader(this);
///   connect(up, &FirmwareUploader::uploadSucceeded, ...);
///   connect(up, &FirmwareUploader::uploadFailed, ...);
///   up->startUpload("COM3");
class FirmwareUploader : public QObject {
	Q_OBJECT
public:
	enum class State {
		Idle,
		DetectingCli,
		DetectingBoard,
		InstallingCore,
		InstallingLibs,
		Compiling,
		Uploading,
		Succeeded,
		Failed,
	};

	explicit FirmwareUploader(QObject *parent = nullptr);
	~FirmwareUploader() override;

	void startUpload(const QString &portName);
	void cancel();

	State state() const { return state_; }
	bool isRunning() const;
	QString cliPath() const { return cliPath_; }
	QString detectedFqbn() const { return fqbn_; }

signals:
	void stateChanged(FirmwareUploader::State newState);
	void progressMessage(const QString &message);
	void uploadSucceeded();
	void uploadFailed(const QString &errorMessage);

private slots:
	void onProcessFinished(int exitCode);
	void onProcessError();

private:
	void stepDetectCli();
	void stepDetectBoard();
	void stepInstallCore();
	void stepInstallLibs();
	void stepCompile();
	void stepUpload();

	QString findArduinoCli() const;
	QString resolveSketchPath() const;
	bool parseBoardListJson(const QByteArray &json);
	void guessFqbnFromSerialPort();
	void buildFqbnRetryList();
	bool isBootloaderError(const QString &error) const;
	void setState(State s);
	void fail(const QString &msg);
	void runCli(const QStringList &args);

	State state_ = State::Idle;
	QProcess *proc_ = nullptr;
	QByteArray stdoutBuf_;
	QByteArray stderrBuf_;

	QString cliPath_;
	QString portName_;
	QString fqbn_;
	QString coreId_;
	QString sketchPath_;
	QStringList fqbnRetryList_;
	int fqbnRetryIndex_ = 0;
};

} // namespace laserapp
