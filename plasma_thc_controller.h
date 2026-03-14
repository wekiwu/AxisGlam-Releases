// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// plasma_thc_controller.h -- Torch Height Controller for plasma cutting tables.
//
// Reads arc voltage from an analog pin, computes a Z-axis correction to
// maintain the optimal cut height, and sends correction commands to the
// motion controller via the attached AuxiliaryController device.

#include <QObject>
#include <QString>
#include <QTimer>

namespace laserapp {

class AuxiliaryController;

/// Configuration for the Torch Height Controller.
struct PlasmaThcConfig {
	double targetVoltage = 120.0;   // Target arc voltage (V)
	double deadband = 2.0;          // Voltage window where no correction occurs (V)
	double correctionGain = 0.01;   // mm per volt of error
	double maxCorrection = 0.5;     // Maximum single-step correction (mm)
	double pierceDelay = 0.5;       // Seconds to wait after arc-on before enabling THC
	double arcOnThreshold = 50.0;   // Voltage above which arc is considered established (V)
	int voltagePin = 0;             // Analog pin for arc voltage reading
	int pollIntervalMs = 50;        // How often to read voltage and apply corrections
};

/// Thin convenience wrapper around an AuxiliaryController for plasma torch
/// height control.  Reads arc voltage, computes Z corrections, and sends
/// THC START/STOP/VOLTAGE/CORRECT commands to the device.
class PlasmaThcController : public QObject {
	Q_OBJECT
public:
	explicit PlasmaThcController(AuxiliaryController *device, QObject *parent = nullptr);

	// Configuration
	PlasmaThcConfig config() const { return config_; }
	void setConfig(const PlasmaThcConfig &config);

	// State queries
	bool isActive() const { return active_; }
	bool isArcEstablished() const { return arcEstablished_; }
	double currentVoltage() const { return currentVoltage_; }
	double currentCorrection() const { return currentCorrection_; }

	// Commands
	bool startTHC();
	bool stopTHC();
	bool setTargetVoltage(double volts);

signals:
	void stateChanged();
	void voltageUpdated(double volts);
	void arcEstablished();
	void arcLost();
	void correctionApplied(double correctionMm);

private:
	void pollVoltage();

	AuxiliaryController *device_;
	PlasmaThcConfig config_;
	QTimer pollTimer_;
	bool active_ = false;
	bool arcEstablished_ = false;
	double currentVoltage_ = 0.0;
	double currentCorrection_ = 0.0;
};

} // namespace laserapp
