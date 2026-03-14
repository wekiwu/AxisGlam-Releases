// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mcu_bridge_sensor.h"

#include <QTimer>

namespace laserapp {

McuBridgeSensor::McuBridgeSensor(QObject *parent)
	: SensorSource(parent) {
	pollTimer_ = new QTimer(this);
	connect(pollTimer_, &QTimer::timeout, this, &McuBridgeSensor::onPollTimer);
}

McuBridgeSensor::~McuBridgeSensor() { disconnectSensor(); }

bool McuBridgeSensor::connectSensor() {
	if (!bridge_) {
		emit errorOccurred(QStringLiteral("No MCU bridge configured"));
		return false;
	}

	state_ = State::Connected;
	emit stateChanged(state_);
	return true;
}

void McuBridgeSensor::disconnectSensor() {
	stopContinuous();
	state_ = State::Disconnected;
	emit stateChanged(state_);
}

bool McuBridgeSensor::requestSingleReading() {
	if (state_ != State::Connected) return false;

	// TODO: Wire to McuBridge once implemented.
	// bridge_->sendCommand("TOF_READ " + QString::number(channel_),
	//     [this](const QByteArray &response) {
	//         // Parse "TOF <ch> <mm> <status>\n"
	//         ...
	//     });
	sendCommand(QStringLiteral("TOF_READ %1").arg(channel_));
	return true;
}

bool McuBridgeSensor::startContinuous(int intervalMs) {
	if (state_ != State::Connected) return false;

	// Option A: MCU-side continuous mode
	sendCommand(QStringLiteral("TOF_START %1 %2").arg(intervalMs).arg(channel_));

	// Option B: App-side polling (fallback until MCU firmware supports continuous)
	pollTimer_->start(intervalMs);
	return true;
}

void McuBridgeSensor::stopContinuous() {
	pollTimer_->stop();
	if (state_ == State::Connected)
		sendCommand(QStringLiteral("TOF_STOP %1").arg(channel_));
}

void McuBridgeSensor::onPollTimer() {
	requestSingleReading();
}

void McuBridgeSensor::sendCommand(const QString &cmd) {
	Q_UNUSED(cmd);
	// TODO: Send via McuBridge once the auxiliary controller system is implemented.
	// bridge_->sendLine(cmd);
}

} // namespace laserapp
