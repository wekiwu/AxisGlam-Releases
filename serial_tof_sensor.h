// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "sensor_source.h"

#if defined(LASERAPP_USE_QT_SERIALPORT)

class QSerialPort;
class QTimer;

namespace laserapp {

/// Direct USB-serial driver for VL53L0X / VL53L1X ToF sensor breakout boards.
///
/// Many breakout boards expose a simple serial protocol:
///   - Send a single byte command (0x01 = single reading, 0x02 = start continuous)
///   - Receive 2-byte big-endian distance (mm) + 1-byte status
///
/// This driver also supports ASCII-line protocols where the sensor board
/// sends lines like "D:1234 S:0\n" continuously.
class SerialToFSensor : public SensorSource {
	Q_OBJECT
public:
	/// Protocol flavour for different breakout boards.
	enum class Protocol {
		BinaryCommand,  // Send cmd byte, receive 3-byte response
		AsciiLine,      // Board streams "D:<mm> S:<status>\n" lines
	};

	explicit SerialToFSensor(QObject *parent = nullptr);
	~SerialToFSensor() override;

	// SensorSource interface
	QString sensorType() const override { return sensorModel_; }
	SensorSourceInfo info() const override { return info_; }
	void setInfo(const SensorSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool connectSensor() override;
	void disconnectSensor() override;
	SensorReading lastReading() const override { return lastReading_; }
	bool requestSingleReading() override;
	bool startContinuous(int intervalMs = 50) override;
	void stopContinuous() override;

	/// Set the COM port (e.g. "COM3" or "/dev/ttyUSB0").
	void setPortName(const QString &port) { portName_ = port; }
	QString portName() const { return portName_; }

	/// Set baud rate (default 115200).
	void setBaudRate(int baud) { baudRate_ = baud; }

	/// Set protocol flavour.
	void setProtocol(Protocol p) { protocol_ = p; }

private slots:
	void onSerialReadyRead();
	void onPollTimer();

private:
	bool openPort();
	void closePort();
	bool parseBinaryResponse(const QByteArray &data);
	bool parseAsciiLine(const QByteArray &line);

	SensorSourceInfo info_;
	State state_ = State::Disconnected;
	QString sensorModel_ = QStringLiteral("vl53l0x");
	QString portName_;
	int baudRate_ = 115200;
	Protocol protocol_ = Protocol::AsciiLine;

	QSerialPort *serial_ = nullptr;
	QTimer *pollTimer_ = nullptr;
	QByteArray readBuffer_;
	SensorReading lastReading_;
	bool continuousMode_ = false;
};

} // namespace laserapp

#endif // LASERAPP_USE_QT_SERIALPORT
