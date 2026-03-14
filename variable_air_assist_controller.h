// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// variable_air_assist_controller.h -- PWM-controlled variable air assist.
//
// Replaces the binary M7/M8/M9 air assist control with proportional
// PWM pressure control.  Supports reading back actual pressure from
// an analog sensor and mapping G-code coolant commands to pressure presets.

#include <QObject>
#include <QString>

namespace laserapp {

class AuxiliaryController;

/// Configuration for the variable air assist system.
struct AirAssistConfig {
	int pwmPin = 3;              // PWM output pin for pressure regulator
	int pressureSensorPin = -1;  // Analog input for pressure feedback (-1 = none)
	double minPressurePsi = 0.0; // Minimum pressure at PWM 0
	double maxPressurePsi = 60.0; // Maximum pressure at PWM 255
	int lowPresetPwm = 64;      // PWM value for M7 (mist / low)
	int highPresetPwm = 255;    // PWM value for M8 (flood / high)
};

/// Thin convenience wrapper around an AuxiliaryController for variable
/// air assist pressure control.  Maps PWM values and PSI targets to
/// AIRASSIST PWM/PSI commands on the device.
class VariableAirAssistController : public QObject {
	Q_OBJECT
public:
	explicit VariableAirAssistController(AuxiliaryController *device, QObject *parent = nullptr);

	// Configuration
	AirAssistConfig config() const { return config_; }
	void setConfig(const AirAssistConfig &config);

	// State queries
	bool isActive() const { return currentPwm_ > 0; }
	int currentPwm() const { return currentPwm_; }
	double currentPressurePsi() const { return currentPressurePsi_; }

	// Direct PWM control
	bool setPressure(int pwm);

	// PSI-based control (converts to PWM)
	bool setPressurePsi(double psi);

	// G-code preset mappings
	bool setLowPreset();   // M7 equivalent
	bool setHighPreset();  // M8 equivalent
	bool turnOff();        // M9 equivalent

	// Read pressure sensor
	bool readPressure();

signals:
	void stateChanged();
	void pressureChanged(int pwm, double psi);

private:
	double pwmToPsi(int pwm) const;
	int psiToPwm(double psi) const;

	AuxiliaryController *device_;
	AirAssistConfig config_;
	int currentPwm_ = 0;
	double currentPressurePsi_ = 0.0;
};

} // namespace laserapp
