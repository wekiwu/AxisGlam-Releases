// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// dust_collection_controller.h -- Auto-triggered dust extraction system.
//
// Controls a dust collector / vacuum extraction unit that can be
// automatically started/stopped based on job lifecycle events, with
// optional clog detection via a differential pressure sensor.

#include <QObject>
#include <QString>
#include <QTimer>

namespace laserapp {

class AuxiliaryController;

/// Configuration for the dust collection system.
struct DustCollectionConfig {
	int relayPin = 2;           // Digital output pin for collector relay
	int pressureSensorPin = -1; // Analog input for differential pressure (-1 = none)
	double clogThreshold = 80.0; // Pressure % above which a clog is detected
	int spinDownDelayMs = 5000;  // Delay after job ends before stopping collector
	bool autoStartOnJob = true;  // Automatically start when a job begins
};

/// Thin convenience wrapper around an AuxiliaryController for dust
/// collection control.  Sends DUST ON/OFF commands and monitors
/// differential pressure for clog detection.
class DustCollectionController : public QObject {
	Q_OBJECT
public:
	explicit DustCollectionController(AuxiliaryController *device, QObject *parent = nullptr);

	// Configuration
	DustCollectionConfig config() const { return config_; }
	void setConfig(const DustCollectionConfig &config);

	// State queries
	bool isRunning() const { return running_; }
	bool isClogged() const { return clogged_; }
	double currentPressure() const { return currentPressure_; }

	// Commands
	bool start();
	bool stop();

	// Job lifecycle hooks (called by AuxiliaryManager or MachineSession)
	void onJobStarted();
	void onJobFinished();

signals:
	void stateChanged();
	void clogDetected(double pressure);
	void clogCleared();
	void pressureUpdated(double pressure);

private:
	void checkPressure();
	void spinDownTimeout();

	AuxiliaryController *device_;
	DustCollectionConfig config_;
	QTimer spinDownTimer_;
	QTimer pressureTimer_;
	bool running_ = false;
	bool clogged_ = false;
	double currentPressure_ = 0.0;
};

} // namespace laserapp
