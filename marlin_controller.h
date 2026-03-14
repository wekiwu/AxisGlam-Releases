// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// marlin_controller.h — Standalone Marlin 3D printer controller.
//
// Supports serial communication with Marlin firmware including temperature
// management, line-number checksums, flow-controlled G-code streaming,
// and multi-extruder support.

#include "laser_controller.h"
#include "thermal_state.h"
#include <QTimer>
#include <QByteArray>

class QSerialPort;

namespace laserapp {

class MarlinController : public LaserController {
	Q_OBJECT

public:
	explicit MarlinController(QObject *parent = nullptr);
	~MarlinController() override;

	// -- Identity --
	QString name() const override { return QStringLiteral("marlin"); }
	QString displayName() const override { return QStringLiteral("Marlin (3D Printer)"); }
	ControllerFamily family() const override { return ControllerFamily::Printer3D; }
	ControllerCaps capabilities() const override;

	// -- Connection (Serial) --
	ConnectionState connectionState() const override { return connState_; }
	QStringList availablePorts() const override;
	bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) override;
	void disconnect() override;
	void setAutoReconnect(bool enabled) override { autoReconnect_ = enabled; }
	bool autoReconnect() const override { return autoReconnect_; }

	// -- Status --
	ControllerStatus status() const override { return status_; }
	void requestStatusReport() override;

	// -- Job control --
	bool sendProgram(const QString &programText, int startLine = 0) override;
	void cancelJob() override;
	bool pause() override;
	bool resume() override;
	bool isSending() const override { return jobActive_; }
	bool isPaused() const override { return jobPaused_; }

	// -- Immediate commands --
	bool sendCommand(const QString &line) override;

	// -- Motion --
	bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
	bool jogCancel() override;
	bool home() override;
	bool setOrigin() override;
	bool unlock() override;

	// -- Temperature --
	bool setExtruderTemp(int index, double celsius) override;
	bool setBedTemp(double celsius) override;
	bool setFanSpeed(int index, int speed0to255) override;

	// -- Marlin-specific --
	ThermalState thermalState() const { return thermal_; }
	bool autoHome(bool x = true, bool y = true, bool z = true);
	bool disableSteppers();

signals:
	void thermalStateUpdated(const laserapp::ThermalState &state);

private slots:
	void onReadyRead();
	void onPollTimer();
	void onTimeoutCheck();

private:
	// Connection
	ConnectionState connState_ = ConnectionState::Disconnected;
	QSerialPort *serial_ = nullptr;
	QByteArray rxBuf_;
	bool autoReconnect_ = false;

	// Status
	ControllerStatus status_;
	ThermalState thermal_;

	// Job streaming
	QStringList jobLines_;
	int jobLineIndex_ = 0;          // next line to send
	int jobSentCount_ = 0;          // lines sent (acknowledged + pending)
	int jobAckedCount_ = 0;         // lines acknowledged with "ok"
	int okPending_ = 0;             // number of lines awaiting "ok"
	bool jobActive_ = false;
	bool jobPaused_ = false;
	int lineNumberCounter_ = 1;     // Marlin N-word counter

	// Timers
	QTimer pollTimer_;               // Periodic M105 temperature query
	QTimer timeoutTimer_;            // Detect stalled responses
	int pollIntervalMs_ = 2000;
	int timeoutMs_ = 15000;

	// Flow control: max lines in flight without ack
	static constexpr int kMaxPending = 4;

	void setConnectionState(ConnectionState s);
	void handleLine(const QString &line);
	void parseTemperatureReport(const QString &line);
	void parsePositionReport(const QString &line);
	void sendNextJobLines();
	void sendRawLine(const QString &line);
	void sendWithLineNumber(const QString &line);
	void finishJob(bool success, const QString &msg = {});

	static QByteArray computeChecksum(const QByteArray &line);
};

} // namespace laserapp
