// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// enclosure_controller.h -- Machine enclosure management controller.
//
// Manages door interlocks, exhaust fan (PWM speed control), and
// interior lighting (PWM brightness) for laser/CNC enclosures.
// Supports automatic exhaust start on job begin and cooldown timer
// after job completion.

#include <QObject>
#include <QString>
#include <QTimer>

namespace laserapp {

class AuxiliaryController;

/// Configuration for the enclosure management system.
struct EnclosureConfig {
	int doorSwitchPin = 2;       // Digital input for door switch
	int exhaustFanPin = 3;       // PWM output for exhaust fan
	int lightingPin = 5;         // PWM output for interior lighting
	bool pauseOnDoorOpen = true; // Pause job when door opens
	bool autoExhaustOnJob = true; // Auto-start exhaust when job begins
	int exhaustCooldownMs = 10000; // Keep exhaust running after job ends
	int doorClosedValue = 1;     // Pin value when door is closed (1 = active-high)
};

/// Thin convenience wrapper around an AuxiliaryController for machine
/// enclosure management.  Controls door interlocks, exhaust fan speed,
/// and interior lighting via ENCLOSURE commands.
class EnclosureController : public QObject {
	Q_OBJECT
public:
	explicit EnclosureController(AuxiliaryController *device, QObject *parent = nullptr);

	// Configuration
	EnclosureConfig config() const { return config_; }
	void setConfig(const EnclosureConfig &config);

	// State queries
	bool isDoorClosed() const { return doorClosed_; }
	int exhaustSpeed() const { return exhaustSpeed_; }
	int lightingBrightness() const { return lightingBrightness_; }
	bool isExhaustRunning() const { return exhaustSpeed_ > 0; }

	// Commands
	bool setExhaustSpeed(int pwm);
	bool setLightingBrightness(int pwm);
	bool readDoorState();

	// Job lifecycle hooks
	void onJobStarted();
	void onJobFinished();

signals:
	void stateChanged();
	void doorStateChanged(bool closed);
	void doorInterlockTripped();
	void exhaustStateChanged(int pwmSpeed);
	void lightingChanged(int pwmBrightness);

private:
	void cooldownTimeout();

	AuxiliaryController *device_;
	EnclosureConfig config_;
	QTimer cooldownTimer_;
	bool doorClosed_ = true;
	int exhaustSpeed_ = 0;
	int lightingBrightness_ = 0;
};

} // namespace laserapp
