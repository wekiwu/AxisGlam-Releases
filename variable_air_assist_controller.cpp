// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "variable_air_assist_controller.h"
#include "auxiliary_controller.h"

namespace laserapp {

VariableAirAssistController::VariableAirAssistController(AuxiliaryController *device,
                                                         QObject *parent)
	: QObject(parent)
	, device_(device) {}

void VariableAirAssistController::setConfig(const AirAssistConfig &config)
{
	config_ = config;
}

bool VariableAirAssistController::setPressure(int pwm)
{
	if (!device_ || !device_->isConnected()) return false;
	const int clamped = std::clamp(pwm, 0, 255);
	const QString resp = device_->sendCommand(
		QStringLiteral("AIRASSIST PWM %1").arg(clamped));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		currentPwm_ = clamped;
		currentPressurePsi_ = pwmToPsi(clamped);
		emit pressureChanged(currentPwm_, currentPressurePsi_);
		emit stateChanged();
		return true;
	}
	return false;
}

bool VariableAirAssistController::setPressurePsi(double psi)
{
	return setPressure(psiToPwm(psi));
}

bool VariableAirAssistController::setLowPreset()
{
	return setPressure(config_.lowPresetPwm);
}

bool VariableAirAssistController::setHighPreset()
{
	return setPressure(config_.highPresetPwm);
}

bool VariableAirAssistController::turnOff()
{
	return setPressure(0);
}

bool VariableAirAssistController::readPressure()
{
	if (!device_ || !device_->isConnected()) return false;
	if (config_.pressureSensorPin < 0) return false;

	const int rawValue = device_->analogRead(config_.pressureSensorPin);
	// Map ADC range to PSI range
	currentPressurePsi_ = config_.minPressurePsi
		+ (rawValue / 1023.0) * (config_.maxPressurePsi - config_.minPressurePsi);
	emit pressureChanged(currentPwm_, currentPressurePsi_);
	return true;
}

double VariableAirAssistController::pwmToPsi(int pwm) const
{
	return config_.minPressurePsi
		+ (pwm / 255.0) * (config_.maxPressurePsi - config_.minPressurePsi);
}

int VariableAirAssistController::psiToPwm(double psi) const
{
	const double range = config_.maxPressurePsi - config_.minPressurePsi;
	if (range <= 0.0) return 0;
	const double normalized = (psi - config_.minPressurePsi) / range;
	return std::clamp(static_cast<int>(normalized * 255.0), 0, 255);
}

} // namespace laserapp
