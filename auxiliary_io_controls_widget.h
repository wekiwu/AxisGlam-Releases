// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;

namespace laserapp {
class AuxiliaryManager;
}

/// Widget providing direct I/O controls for the currently selected auxiliary
/// device: digital output toggles, digital input status, PWM sliders, analog
/// readouts, and conveyor belt controls.
class AuxiliaryIOControlsWidget : public QWidget {
	Q_OBJECT
public:
	explicit AuxiliaryIOControlsWidget(laserapp::AuxiliaryManager *manager, QWidget *parent = nullptr);

public slots:
	void setCurrentDeviceIndex(int index);

private slots:
	void onPollInputs();
	void onDigitalOutputToggled(int pin, bool state);
	void onPwmChanged(int pin, int value);
	void onServoChanged(int slot);
	void onConveyorStartStop();
	void onConveyorSpeedChanged(int value);
	void onConveyorDirChanged();

private:
	void buildUi();
	void updateUiEnabled();

	laserapp::AuxiliaryManager *manager_;
	int currentDeviceIndex_ = -1;

	// Digital outputs: pins D2-D13 (12 toggles)
	static constexpr int kDigitalOutStart = 2;
	static constexpr int kDigitalOutEnd = 13;
	QCheckBox *digitalOutChecks_[12] = {};

	// Digital inputs: status labels
	QLabel *digitalInLabels_[12] = {};

	// PWM sliders: pins D3, D5, D6, D9, D10, D11
	static constexpr int kPwmPins[] = {3, 5, 6, 9, 10, 11};
	static constexpr int kPwmCount = 6;
	QSlider *pwmSliders_[6] = {};
	QLabel *pwmLabels_[6] = {};

	// Analog inputs: A0-A5
	static constexpr int kAnalogCount = 6;
	QLabel *analogLabels_[6] = {};

	// Conveyor controls
	QPushButton *convStartStopBtn_ = nullptr;
	QSlider *convSpeedSlider_ = nullptr;
	QLabel *convSpeedLabel_ = nullptr;
	QPushButton *convDirBtn_ = nullptr;
	bool convRunning_ = false;
	bool convForward_ = true;

	// Servo controls
	static constexpr int kServoCount = 4;  // matches MAX_SERVOS in firmware
	QGroupBox *servoGroup_ = nullptr;
	QComboBox *servoPinCombos_[4] = {};
	QSlider *servoSliders_[4] = {};
	QLabel *servoLabels_[4] = {};

	// Input polling
	QTimer *pollTimer_ = nullptr;
	QGroupBox *digitalOutGroup_ = nullptr;
	QGroupBox *digitalInGroup_ = nullptr;
	QGroupBox *pwmGroup_ = nullptr;
	QGroupBox *analogGroup_ = nullptr;
	QGroupBox *convGroup_ = nullptr;
};
