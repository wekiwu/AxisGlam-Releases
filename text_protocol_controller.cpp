// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "text_protocol_controller.h"

#if defined(LASERAPP_USE_QT_SERIALPORT)
	#include <QSerialPort>
	#include <QSerialPortInfo>
#endif

#include <QCoreApplication>
#include <QElapsedTimer>

namespace laserapp {

TextProtocolController::TextProtocolController(QObject *parent)
	: AuxiliaryController(parent) {}

TextProtocolController::~TextProtocolController() {
	disconnectDevice();
}

void TextProtocolController::setPortName(const QString &portName) {
	portName_ = portName;
}

QString TextProtocolController::portName() const {
	return portName_;
}

void TextProtocolController::setBaudRate(int baudRate) {
	baudRate_ = baudRate;
}

int TextProtocolController::baudRate() const {
	return baudRate_;
}

void TextProtocolController::setResponseTimeout(int ms) {
	responseTimeoutMs_ = std::max(100, ms);
}

int TextProtocolController::responseTimeout() const {
	return responseTimeoutMs_;
}

bool TextProtocolController::connectDevice() {
#if !defined(LASERAPP_USE_QT_SERIALPORT)
	emit errorOccurred(QStringLiteral("Serial port support not available"));
	return false;
#else
	if (serial_ && serial_->isOpen()) {
		disconnectDevice();
	}

	if (!serial_) {
		serial_ = new QSerialPort(this);
		connect(serial_, &QSerialPort::readyRead, this, &TextProtocolController::onReadyRead);
		connect(serial_, &QSerialPort::errorOccurred, this, &TextProtocolController::onSerialError);
	}

	serial_->setPortName(portName_);
	serial_->setBaudRate(baudRate_);
	serial_->setDataBits(QSerialPort::Data8);
	serial_->setParity(QSerialPort::NoParity);
	serial_->setStopBits(QSerialPort::OneStop);
	serial_->setFlowControl(QSerialPort::NoFlowControl);

	if (!serial_->open(QIODevice::ReadWrite)) {
		emit errorOccurred(QStringLiteral("Failed to open %1: %2")
			.arg(portName_).arg(serial_->errorString()));
		return false;
	}

	rxBuffer_.clear();
	syncWaiting_ = false;

	// Give the microcontroller time to reset (Arduino resets on serial connect)
	QElapsedTimer bootWait;
	bootWait.start();
	while (bootWait.elapsed() < 500) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
	}

	// Handshake: send PING, expect OK PONG
	const QString resp = sendCommand(QStringLiteral("PING"));
	if (!resp.contains(QStringLiteral("PONG"), Qt::CaseInsensitive)) {
		serial_->close();
		const QString detail = resp.isEmpty()
			? QStringLiteral("no response (firmware may not be installed)")
			: resp;
		emit errorOccurred(QStringLiteral("Handshake failed on %1 (expected PONG, got: %2). "
			"Use 'Upload Firmware' to flash the AxisGlam auxiliary sketch.")
			.arg(portName_, detail));
		return false;
	}

	// Try to query device info
	queryDeviceInfo();

	emit connected();
	return true;
#endif
}

void TextProtocolController::disconnectDevice() {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (serial_ && serial_->isOpen()) {
		serial_->close();
	}
	rxBuffer_.clear();
	syncWaiting_ = false;
	emit disconnected();
#endif
}

bool TextProtocolController::isConnected() const {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	return serial_ && serial_->isOpen();
#else
	return false;
#endif
}

QString TextProtocolController::deviceName() const {
	if (!deviceName_.isEmpty()) {
		return deviceName_;
	}
	return portName_;
}

QString TextProtocolController::sendCommand(const QString &command) {
#if !defined(LASERAPP_USE_QT_SERIALPORT)
	Q_UNUSED(command);
	return {};
#else
	if (!isConnected()) {
		return {};
	}

	// Write command
	const QByteArray data = command.toUtf8() + '\n';
	serial_->write(data);
	serial_->flush();

	// Wait for response synchronously
	syncResponse_.clear();
	syncWaiting_ = true;

	QElapsedTimer timer;
	timer.start();
	while (syncWaiting_ && timer.elapsed() < responseTimeoutMs_) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
		if (!isConnected()) {
			syncWaiting_ = false;
			return {};
		}
	}

	syncWaiting_ = false;
	return syncResponse_;
#endif
}

void TextProtocolController::sendCommandAsync(const QString &command) {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (!isConnected()) {
		return;
	}
	const QByteArray data = command.toUtf8() + '\n';
	serial_->write(data);
	serial_->flush();
#else
	Q_UNUSED(command);
#endif
}

void TextProtocolController::onReadyRead() {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (!serial_) return;
	rxBuffer_.append(serial_->readAll());

	// Cap buffer at 16KB
	if (rxBuffer_.size() > 16384) {
		rxBuffer_.clear();
		return;
	}

	while (true) {
		const int nlIdx = rxBuffer_.indexOf('\n');
		if (nlIdx < 0) break;

		QByteArray rawLine = rxBuffer_.left(nlIdx);
		rxBuffer_.remove(0, nlIdx + 1);
		rawLine = rawLine.trimmed();
		if (rawLine.isEmpty()) continue;

		const QString line = QString::fromUtf8(rawLine);
		processLine(line);
	}
#endif
}

void TextProtocolController::processLine(const QString &line) {
	emit dataReceived(line);

	if (syncWaiting_) {
		// Waiting for a synchronous response
		syncResponse_ = line;
		syncWaiting_ = false;
		return;
	}

	// Unsolicited data from the device (sensor readings, status, etc.)
	// Parse pin state changes: "PIN pin value"
	if (line.startsWith(QStringLiteral("PIN "), Qt::CaseInsensitive)) {
		const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
		if (parts.size() >= 3) {
			bool okPin = false, okVal = false;
			const int pin = parts[1].toInt(&okPin);
			const int val = parts[2].toInt(&okVal);
			if (okPin && okVal) {
				emit pinStateChanged(pin, val);
			}
		}
	}
}

void TextProtocolController::onSerialError() {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (!serial_) return;
	if (serial_->error() == QSerialPort::NoError) return;
	if (serial_->error() == QSerialPort::ResourceError) {
		// Device was unplugged
		emit errorOccurred(QStringLiteral("Device disconnected: %1").arg(serial_->errorString()));
		disconnectDevice();
		return;
	}
	emit errorOccurred(serial_->errorString());
#endif
}

} // namespace laserapp
