// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "auxiliary_controller.h"

#include <QByteArray>
#include <QQueue>
#include <QTimer>

class QSerialPort;

namespace laserapp {

/// Concrete AuxiliaryController implementation using a newline-terminated text
/// protocol over a serial (USB) connection.  Each command is a single line
/// terminated by '\n'; the device responds with "OK ..." or "ERROR ...".
class TextProtocolController : public AuxiliaryController {
	Q_OBJECT
public:
	explicit TextProtocolController(QObject *parent = nullptr);
	~TextProtocolController() override;

	// Serial port configuration (must be set before connectDevice()).
	void setPortName(const QString &portName);
	QString portName() const;
	void setBaudRate(int baudRate);
	int baudRate() const;

	// AuxiliaryController interface
	bool connectDevice() override;
	void disconnectDevice() override;
	bool isConnected() const override;
	QString deviceName() const override;
	DeviceType deviceType() const override { return deviceType_; }

	QString sendCommand(const QString &command) override;
	void sendCommandAsync(const QString &command) override;

	// Response timeout in milliseconds (default 2000).
	void setResponseTimeout(int ms);
	int responseTimeout() const;

private slots:
	void onReadyRead();
	void onSerialError();

private:
	void processLine(const QString &line);

	QSerialPort *serial_ = nullptr;
	QString portName_;
	int baudRate_ = 115200;
	int responseTimeoutMs_ = 2000;
	QByteArray rxBuffer_;

	// Synchronous command support
	QString syncResponse_;
	bool syncWaiting_ = false;

	// Async line buffer
	QStringList pendingAsyncLines_;

	// Device info cache
	QString deviceName_;
	DeviceType deviceType_ = DeviceType::Generic;
};

} // namespace laserapp
