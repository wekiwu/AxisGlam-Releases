// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QSerialPortInfo;

namespace laserapp {

/// Abstract base class for auxiliary microcontroller devices (Arduino, ESP32, etc.).
/// Provides a uniform interface for digital/analog I/O, PWM, and command exchange
/// over various transport layers (serial, TCP, etc.).
class AuxiliaryController : public QObject {
	Q_OBJECT
public:
	enum class DeviceType {
		Unknown = 0,
		Arduino,
		ESP32,
		RaspberryPi,
		Generic,
	};

	explicit AuxiliaryController(QObject *parent = nullptr);
	~AuxiliaryController() override;

	// Connection
	virtual bool connectDevice() = 0;
	virtual void disconnectDevice() = 0;
	virtual bool isConnected() const = 0;

	// Device identity
	virtual QString deviceName() const = 0;
	virtual DeviceType deviceType() const { return DeviceType::Generic; }

	// Command exchange — send a text command, return the response line.
	// Returns empty string on timeout or error.
	virtual QString sendCommand(const QString &command) = 0;

	// Async command — sends without waiting for response.
	virtual void sendCommandAsync(const QString &command) = 0;

	// Digital I/O
	virtual bool digitalWrite(int pin, int value);
	virtual int digitalRead(int pin);

	// Analog I/O
	virtual int analogRead(int pin);
	virtual bool setPwm(int pin, int value);

	// Servo
	virtual bool setServo(int pin, int angle);

	// Pin monitoring — watch for state changes (sends unsolicited PIN messages).
	virtual void watchPin(int pin);
	virtual void unwatchPin(int pin);

	// Identification — request device info (name, type, version).
	virtual bool queryDeviceInfo();

signals:
	void connected();
	void disconnected();
	void errorOccurred(const QString &message);
	void dataReceived(const QString &line);
	void pinStateChanged(int pin, int value);
	void deviceInfoReceived(const QString &name, const QString &type, const QString &version);
};

} // namespace laserapp
