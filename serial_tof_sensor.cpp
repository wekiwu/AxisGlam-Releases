// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "serial_tof_sensor.h"

#if defined(LASERAPP_USE_QT_SERIALPORT)

#include <QDateTime>
#include <QSerialPort>
#include <QTimer>

namespace laserapp {

SerialToFSensor::SerialToFSensor(QObject *parent)
	: SensorSource(parent) {
	pollTimer_ = new QTimer(this);
	connect(pollTimer_, &QTimer::timeout, this, &SerialToFSensor::onPollTimer);
}

SerialToFSensor::~SerialToFSensor() { disconnectSensor(); }

// ─── Connection ─────────────────────────────────────────────────────────────

bool SerialToFSensor::connectSensor() {
	if (state_ == State::Connected) return true;

	const QString port = portName_.isEmpty() ? info_.connectionString : portName_;
	if (port.isEmpty()) {
		emit errorOccurred(QStringLiteral("No serial port configured"));
		return false;
	}
	portName_ = port;

	state_ = State::Connecting;
	emit stateChanged(state_);

	if (!openPort()) {
		state_ = State::Error;
		emit stateChanged(state_);
		return false;
	}

	state_ = State::Connected;
	emit stateChanged(state_);
	return true;
}

void SerialToFSensor::disconnectSensor() {
	stopContinuous();
	closePort();
	state_ = State::Disconnected;
	emit stateChanged(state_);
}

bool SerialToFSensor::openPort() {
	closePort();
	serial_ = new QSerialPort(this);
	serial_->setPortName(portName_);
	serial_->setBaudRate(baudRate_);
	serial_->setDataBits(QSerialPort::Data8);
	serial_->setParity(QSerialPort::NoParity);
	serial_->setStopBits(QSerialPort::OneStop);
	serial_->setFlowControl(QSerialPort::NoFlowControl);

	if (!serial_->open(QIODevice::ReadWrite)) {
		emit errorOccurred(QStringLiteral("Failed to open %1: %2")
							   .arg(portName_, serial_->errorString()));
		delete serial_;
		serial_ = nullptr;
		return false;
	}

	connect(serial_, &QSerialPort::readyRead,
			this, &SerialToFSensor::onSerialReadyRead);
	return true;
}

void SerialToFSensor::closePort() {
	if (serial_) {
		if (serial_->isOpen()) serial_->close();
		serial_->deleteLater();
		serial_ = nullptr;
	}
	readBuffer_.clear();
}

// ─── Single / continuous ────────────────────────────────────────────────────

bool SerialToFSensor::requestSingleReading() {
	if (!serial_ || !serial_->isOpen()) return false;

	if (protocol_ == Protocol::BinaryCommand) {
		// Send single-shot command byte
		const char cmd = 0x01;
		serial_->write(&cmd, 1);
	} else {
		// ASCII protocol: sensor may be streaming already
		// Send a request line as a nudge
		serial_->write("R\n");
	}
	return true;
}

bool SerialToFSensor::startContinuous(int intervalMs) {
	if (!serial_ || !serial_->isOpen()) return false;

	continuousMode_ = true;

	if (protocol_ == Protocol::BinaryCommand) {
		// Poll using timer
		pollTimer_->start(intervalMs);
	} else {
		// ASCII mode: sensor usually streams on its own.
		// Send start command and let readyRead handle data.
		serial_->write("S\n");
	}
	return true;
}

void SerialToFSensor::stopContinuous() {
	continuousMode_ = false;
	pollTimer_->stop();
	if (serial_ && serial_->isOpen() && protocol_ == Protocol::AsciiLine) {
		serial_->write("P\n"); // stop command
	}
}

void SerialToFSensor::onPollTimer() {
	requestSingleReading();
}

// ─── Data parsing ───────────────────────────────────────────────────────────

void SerialToFSensor::onSerialReadyRead() {
	if (!serial_) return;
	readBuffer_.append(serial_->readAll());

	if (protocol_ == Protocol::BinaryCommand) {
		// Expect 3-byte responses: [distHi, distLo, status]
		while (readBuffer_.size() >= 3) {
			parseBinaryResponse(readBuffer_.left(3));
			readBuffer_.remove(0, 3);
		}
	} else {
		// ASCII line mode: parse complete lines
		while (true) {
			const int nl = readBuffer_.indexOf('\n');
			if (nl < 0) break;
			const QByteArray line = readBuffer_.left(nl).trimmed();
			readBuffer_.remove(0, nl + 1);
			if (!line.isEmpty()) parseAsciiLine(line);
		}
		// Prevent buffer bloat
		if (readBuffer_.size() > 4096)
			readBuffer_.remove(0, readBuffer_.size() - 1024);
	}
}

bool SerialToFSensor::parseBinaryResponse(const QByteArray &data) {
	if (data.size() < 3) return false;

	const auto hi = static_cast<quint8>(data[0]);
	const auto lo = static_cast<quint8>(data[1]);
	const auto st = static_cast<quint8>(data[2]);

	SensorReading r;
	r.distanceMm = static_cast<double>((hi << 8) | lo);
	r.valid = (st == 0) && (r.distanceMm > 0);
	r.signalStrength = (st == 0) ? 255 : 0;
	r.timestampMs = QDateTime::currentMSecsSinceEpoch();

	lastReading_ = r;
	emit readingReady(r);
	return true;
}

bool SerialToFSensor::parseAsciiLine(const QByteArray &line) {
	// Expected format: "D:<mm> S:<status>" or just "<mm>"
	SensorReading r;
	r.timestampMs = QDateTime::currentMSecsSinceEpoch();

	if (line.startsWith("D:")) {
		// Parse "D:1234 S:0" format
		const int spaceIdx = line.indexOf(' ');
		const QByteArray distPart = (spaceIdx > 0) ? line.mid(2, spaceIdx - 2) : line.mid(2);

		bool ok = false;
		r.distanceMm = distPart.toDouble(&ok);
		if (!ok) return false;

		r.valid = true;
		r.signalStrength = 255;

		if (spaceIdx > 0) {
			const int sIdx = line.indexOf("S:", spaceIdx);
			if (sIdx >= 0) {
				const int status = line.mid(sIdx + 2).trimmed().toInt();
				r.valid = (status == 0);
				r.signalStrength = r.valid ? 255 : 0;
			}
		}
	} else {
		// Plain number: distance in mm
		bool ok = false;
		r.distanceMm = line.toDouble(&ok);
		if (!ok) return false;
		r.valid = (r.distanceMm > 0);
		r.signalStrength = r.valid ? 255 : 0;
	}

	// Auto-detect sensor model from range
	if (r.distanceMm > 1300.0 && sensorModel_ == QStringLiteral("vl53l0x"))
		sensorModel_ = QStringLiteral("vl53l1x");

	lastReading_ = r;
	emit readingReady(r);
	return true;
}

} // namespace laserapp

#endif // LASERAPP_USE_QT_SERIALPORT
