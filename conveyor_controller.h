// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>

class QTimer;

namespace laserapp {

class AuxiliaryController;

/// Thin convenience wrapper around an AuxiliaryController for conveyor belt
/// control.  Maps high-level operations (start, stop, set speed, set direction)
/// to the text protocol commands CONVEYOR START/STOP/SPEED/DIR.
class ConveyorController : public QObject {
	Q_OBJECT
public:
	explicit ConveyorController(AuxiliaryController *device, QObject *parent = nullptr);

	bool isRunning() const { return running_; }
	int speed() const { return speed_; }
	bool isForward() const { return forward_; }

	bool startConveyor();
	bool stopConveyor();
	bool setSpeed(int speed);
	bool setDirection(bool forward);

	/// Start the conveyor and automatically stop after the given duration.
	/// Emits advanceComplete() when done.
	bool advanceForDuration(int ms);

signals:
	void stateChanged();
	void advanceComplete();

private:
	AuxiliaryController *device_;
	bool running_ = false;
	int speed_ = 128;
	bool forward_ = true;
	QTimer *advanceTimer_ = nullptr;
};

} // namespace laserapp
