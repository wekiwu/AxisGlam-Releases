// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QList>

#include <memory>

class QIODevice;
class QTimer;
class QSerialPort;
class QTcpSocket;

namespace laserapp {

struct GrblLineTransport;

class GrblController final : public QObject {
public:
	enum class FirmwareProfile {
		GrblLike = 0, // GRBL, FluidNC, grblHAL, etc.
		Marlin = 1,
	};

	explicit GrblController(QObject *parent = nullptr);
	~GrblController() override;

	QStringList availablePorts() const;
	bool isConnected() const;
	QString portName() const;

	bool connectTo(const QString &portName, int baudRate, QString *error = nullptr);
	bool connectToTcp(const QString &host, quint16 port, QString *error = nullptr);
	void disconnect();

	void setFirmwareProfile(FirmwareProfile p);
	FirmwareProfile firmwareProfile() const;

	// Some controllers expect DTR/RTS asserted; others misbehave if it is.
	void setAssertDtrRts(bool enabled);
	bool assertDtrRts() const;

	// Streaming API (one-line-at-a-time with ok handshake).
	bool isSending() const;
	void startSendProgram(const QString &programText);
	void startSendProgramFromLine(const QString &programText, int startLineIndex);
	void cancelSend();
	// User cancel: attempts to stop motion/outputs (best-effort), then cancels streaming state.
	void cancelSendAndStop();

	// Helper: try to auto-detect a GRBL-like controller on available serial ports.
	// Tries the provided baud rates in order and returns true on first success.
	bool autoDetectAndConnect(const QList<int> &baudRates = QList<int>(), QString *error = nullptr);
	// Configure number of automatic retries when a line is rejected by the controller.
	void setMaxSendRetries(int maxRetries);

	// Optional runtime logging to a file. When set, `log()` appends to this file.
	void setLogFilePath(const QString &path);

	// Realtime controls. These are allowed during streaming.
	bool isPaused() const;
	bool pause();
	bool resume();

	// Send a single real-time (non-buffered) byte to the controller.
	bool sendRealtimeChar(char c);

	// Immediate command (single line). Intended for manual commands like jogging.
	// For safety, this refuses to send while a program is streaming.
	bool sendImmediateLine(const QString &line);
	bool sendImmediateLines(const QStringList &lines);

	// Check mode detection (GRBL $C toggle). When check mode is on, GRBL parses but does not execute motion.
	bool isCheckMode() const;
	// Request a status report from the controller (sends '?' for GRBL-like).
	void requestStatusReport();

	// Last status state parsed from <STATE|...> reports (uppercase), or empty if unknown.
	QString lastStatusState() const;
	// Last alarm code parsed from ALARM:n lines, or 0 if none/cleared.
	int lastAlarmCode() const;
	// True if the controller indicates homing is required (ALARM:9 or state ALARM).
	bool homingRequired() const;

	// Callbacks for UI.
	std::function<void(const QString &)> onLogLine;
	std::function<void(bool)> onConnectionChanged;
	std::function<void(int,int)> onSendProgress; // sent,total
	// Called when check mode state changes. bool = isCheckMode.
	std::function<void(bool)> onCheckModeChanged;
	// Called when machine position is updated from status reports.
	std::function<void(double x, double y, double z)> onPositionUpdate;
	// Job lifecycle callbacks for auxiliary I/O integration.
	std::function<void()> onJobStarted;
	std::function<void()> onJobPaused;
	std::function<void()> onJobResumed;
	std::function<void(bool success)> onJobCompleted;
	// Called when a [PRB:x,y,z:c] probe result is received. contact=true means probe made contact.
	std::function<void(double x, double y, double z, bool contact)> onProbeTriggered;
	// Called when a GRBL welcome banner ("Grbl …") is received while a job is active,
	// indicating an unexpected controller reset mid-job.  approximateLine is the last
	// acknowledged line index so the job can be resumed from that point.
	std::function<void(int approximateLine)> onControllerReset;

	// Auto-reconnect settings
	void setAutoReconnect(bool enabled);
	bool autoReconnect() const;
	void setAutoReconnectMaxAttempts(int attempts);
	int autoReconnectMaxAttempts() const;

private:
	std::unique_ptr<GrblLineTransport> transport_;

	void log(const QString &line);
	void handleReadyReadFrom(QIODevice *d);
	void installTransportConnections();
	void sendNextIfPossible();
	void sendStopOutputsSequence(const QString &reason, bool hardReset);
	void clearSendState();
	void startAwaitingOkTimeout(const QString &lastSentLine);
	QIODevice *ioDevice() const;
	void writeBytes(const QByteArray &bytes);
	void flushIo();
	void attemptAlarmRecovery();

	bool assertDtrRts_ = true;
	QByteArray rxBuffer_;
	QStringList pendingLines_;
	int totalLines_ = 0;
	int startLineIndex_ = 0;
	int ackedLines_ = 0;
	bool awaitingOk_ = false;
	bool paused_ = false;
	::QTimer *awaitingOkTimer_ = nullptr;
	QString awaitingOkLine_;
	// Last-sent line is kept until acknowledged so we can retry on transient errors.
	QString lastSentLine_;
	int awaitingOkRetries_ = 0;
	int maxAwaitingOkRetries_ = 2;
	::QTimer *resendTimer_ = nullptr;
	// Optional file to append runtime logs to.
	QString logFilePath_;
	FirmwareProfile firmwareProfile_ = FirmwareProfile::GrblLike;
	// Check mode state (detected from <Check|...> status reports)
	bool isCheckMode_ = false;
	// Last GRBL status state (from <STATE|...>), uppercase.
	QString lastStatusState_;
	// Last alarm code (from ALARM:n), 0 if none.
	int lastAlarmCode_ = 0;
	qint64 lastAlarmRecoveryMs_ = 0;
	
	// Current machine position (from status reports)
	double currentX_ = 0.0;
	double currentY_ = 0.0;
	double currentZ_ = 0.0;
	
	// Auto-reconnect state
	bool autoReconnect_ = true;
	int autoReconnectMaxAttempts_ = 3;
	int autoReconnectAttempts_ = 0;
	::QTimer *autoReconnectTimer_ = nullptr;
	QString lastConnectedPort_;
	int lastConnectedBaudRate_ = 115200;
	QString lastConnectedTcpHost_;
	quint16 lastConnectedTcpPort_ = 0;
	bool lastConnectionWasTcp_ = false;
	
	void scheduleAutoReconnect();
	void attemptReconnect();

	// H2 fix: TCP heartbeat timer — sends '?' periodically to detect silent disconnects
	::QTimer *tcpHeartbeatTimer_ = nullptr;
};

} // namespace laserapp
