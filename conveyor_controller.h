#pragma once

#include <QObject>
#include <QString>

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

signals:
	void stateChanged();

private:
	AuxiliaryController *device_;
	bool running_ = false;
	int speed_ = 128;
	bool forward_ = true;
};

} // namespace laserapp
