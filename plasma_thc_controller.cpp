// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "plasma_thc_controller.h"
#include "auxiliary_controller.h"

#include <cmath>

namespace laserapp {

PlasmaThcController::PlasmaThcController(AuxiliaryController *device, QObject *parent)
	: QObject(parent)
	, device_(device)
{
	pollTimer_.setTimerType(Qt::PreciseTimer);
	connect(&pollTimer_, &QTimer::timeout, this, &PlasmaThcController::pollVoltage);
}

void PlasmaThcController::setConfig(const PlasmaThcConfig &config)
{
	config_ = config;
	pollTimer_.setInterval(config_.pollIntervalMs);
}

bool PlasmaThcController::startTHC()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("THC START"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		active_ = true;
		arcEstablished_ = false;
		currentCorrection_ = 0.0;
		pollTimer_.start(config_.pollIntervalMs);
		emit stateChanged();
		return true;
	}
	return false;
}

bool PlasmaThcController::stopTHC()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("THC STOP"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		active_ = false;
		pollTimer_.stop();
		if (arcEstablished_) {
			arcEstablished_ = false;
			emit arcLost();
		}
		emit stateChanged();
		return true;
	}
	return false;
}

bool PlasmaThcController::setTargetVoltage(double volts)
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(
		QStringLiteral("THC TARGET %1").arg(volts, 0, 'f', 1));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		config_.targetVoltage = volts;
		emit stateChanged();
		return true;
	}
	return false;
}

void PlasmaThcController::pollVoltage()
{
	if (!device_ || !device_->isConnected() || !active_) return;

	// Read voltage from analog pin
	const int rawValue = device_->analogRead(config_.voltagePin);
	// Convert raw ADC value to voltage (assumes 0-1023 maps to 0-300V typical plasma range)
	currentVoltage_ = (rawValue / 1023.0) * 300.0;
	emit voltageUpdated(currentVoltage_);

	// Arc detection
	const bool wasEstablished = arcEstablished_;
	arcEstablished_ = (currentVoltage_ >= config_.arcOnThreshold);

	if (arcEstablished_ && !wasEstablished) {
		emit arcEstablished();
		emit stateChanged();
	} else if (!arcEstablished_ && wasEstablished) {
		emit arcLost();
		emit stateChanged();
	}

	// Only apply corrections when arc is established
	if (!arcEstablished_) {
		currentCorrection_ = 0.0;
		return;
	}

	// Compute error and correction
	const double error = currentVoltage_ - config_.targetVoltage;
	if (std::abs(error) <= config_.deadband) {
		currentCorrection_ = 0.0;
		return;
	}

	double correction = error * config_.correctionGain;
	correction = std::clamp(correction, -config_.maxCorrection, config_.maxCorrection);
	currentCorrection_ = correction;

	// Send correction command to device
	device_->sendCommandAsync(
		QStringLiteral("THC CORRECT %1").arg(correction, 0, 'f', 4));
	emit correctionApplied(correction);
}

} // namespace laserapp
