// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "conveyor_controller.h"
#include "auxiliary_controller.h"

#include <QTimer>

namespace laserapp {

ConveyorController::ConveyorController(AuxiliaryController *device, QObject *parent)
	: QObject(parent)
	, device_(device) {}

bool ConveyorController::startConveyor() {
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("CONVEYOR START"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		running_ = true;
		emit stateChanged();
		return true;
	}
	return false;
}

bool ConveyorController::stopConveyor() {
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("CONVEYOR STOP"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		running_ = false;
		emit stateChanged();
		return true;
	}
	return false;
}

bool ConveyorController::setSpeed(int speed) {
	if (!device_ || !device_->isConnected()) return false;
	const int clamped = std::clamp(speed, 0, 255);
	const QString resp = device_->sendCommand(QStringLiteral("CONVEYOR SPEED %1").arg(clamped));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		speed_ = clamped;
		emit stateChanged();
		return true;
	}
	return false;
}

bool ConveyorController::setDirection(bool forward) {
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("CONVEYOR DIR %1").arg(forward ? 0 : 1));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		forward_ = forward;
		emit stateChanged();
		return true;
	}
	return false;
}

bool ConveyorController::advanceForDuration(int ms) {
	if (!startConveyor()) return false;

	if (!advanceTimer_) {
		advanceTimer_ = new QTimer(this);
		advanceTimer_->setSingleShot(true);
		connect(advanceTimer_, &QTimer::timeout, this, [this]() {
			stopConveyor();
			emit advanceComplete();
		});
	}
	advanceTimer_->start(ms);
	return true;
}

} // namespace laserapp
