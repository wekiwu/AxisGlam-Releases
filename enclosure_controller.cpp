// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "enclosure_controller.h"
#include "auxiliary_controller.h"

namespace laserapp {

EnclosureController::EnclosureController(AuxiliaryController *device, QObject *parent)
	: QObject(parent)
	, device_(device)
{
	cooldownTimer_.setSingleShot(true);
	connect(&cooldownTimer_, &QTimer::timeout, this, &EnclosureController::cooldownTimeout);

	// Monitor door switch pin for state changes
	if (device_) {
		connect(device_, &AuxiliaryController::pinStateChanged,
			this, [this](int pin, int value) {
				if (pin != config_.doorSwitchPin) return;
				const bool closed = (value == config_.doorClosedValue);
				if (closed != doorClosed_) {
					doorClosed_ = closed;
					emit doorStateChanged(closed);
					emit stateChanged();
					if (!closed && config_.pauseOnDoorOpen)
						emit doorInterlockTripped();
				}
			});
	}
}

void EnclosureController::setConfig(const EnclosureConfig &config)
{
	config_ = config;
	cooldownTimer_.setInterval(config_.exhaustCooldownMs);

	// Start watching the door pin
	if (device_)
		device_->watchPin(config_.doorSwitchPin);
}

bool EnclosureController::setExhaustSpeed(int pwm)
{
	if (!device_ || !device_->isConnected()) return false;
	const int clamped = std::clamp(pwm, 0, 255);
	const QString resp = device_->sendCommand(
		QStringLiteral("ENCLOSURE EXHAUST %1").arg(clamped));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		exhaustSpeed_ = clamped;
		emit exhaustStateChanged(clamped);
		emit stateChanged();
		return true;
	}
	return false;
}

bool EnclosureController::setLightingBrightness(int pwm)
{
	if (!device_ || !device_->isConnected()) return false;
	const int clamped = std::clamp(pwm, 0, 255);
	const QString resp = device_->sendCommand(
		QStringLiteral("ENCLOSURE LIGHT %1").arg(clamped));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		lightingBrightness_ = clamped;
		emit lightingChanged(clamped);
		emit stateChanged();
		return true;
	}
	return false;
}

bool EnclosureController::readDoorState()
{
	if (!device_ || !device_->isConnected()) return false;
	const int value = device_->digitalRead(config_.doorSwitchPin);
	const bool closed = (value == config_.doorClosedValue);
	if (closed != doorClosed_) {
		doorClosed_ = closed;
		emit doorStateChanged(closed);
		emit stateChanged();
	}
	return true;
}

void EnclosureController::onJobStarted()
{
	cooldownTimer_.stop();
	if (config_.autoExhaustOnJob && exhaustSpeed_ == 0)
		setExhaustSpeed(255); // Full speed during job
}

void EnclosureController::onJobFinished()
{
	if (config_.autoExhaustOnJob && exhaustSpeed_ > 0) {
		if (config_.exhaustCooldownMs > 0)
			cooldownTimer_.start(config_.exhaustCooldownMs);
		else
			setExhaustSpeed(0);
	}
}

void EnclosureController::cooldownTimeout()
{
	if (config_.autoExhaustOnJob)
		setExhaustSpeed(0);
}

} // namespace laserapp
