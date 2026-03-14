// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// cnc_controls_widget.h — Spindle, coolant, and tool controls for CNC mills.

#include <QWidget>
#include <QSlider>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>

namespace laserapp {

class LaserController;

class CncControlsWidget : public QWidget {
	Q_OBJECT

public:
	explicit CncControlsWidget(QWidget *parent = nullptr);

	void setController(LaserController *ctrl) { controller_ = ctrl; }
	void updateSpindleSpeed(double rpm);
	void updateActiveTool(int toolNumber);

signals:
	void spindleStartRequested(double rpm, bool clockwise);
	void spindleStopRequested();
	void coolantChanged(bool mist, bool flood);
	void toolChangeRequested(int toolNumber);

private slots:
	void onSpindleCW();
	void onSpindleCCW();
	void onSpindleStop();
	void onMistToggled();
	void onFloodToggled();

private:
	void buildUi();

	LaserController *controller_ = nullptr;

	// Spindle
	QSpinBox *rpmSpin_ = nullptr;
	QSlider *rpmSlider_ = nullptr;
	QPushButton *cwBtn_ = nullptr;
	QPushButton *ccwBtn_ = nullptr;
	QPushButton *stopBtn_ = nullptr;
	QLabel *spindleLabel_ = nullptr;

	// Coolant
	QPushButton *mistBtn_ = nullptr;
	QPushButton *floodBtn_ = nullptr;
	bool mistOn_ = false;
	bool floodOn_ = false;

	// Tool
	QLabel *toolLabel_ = nullptr;
	QPushButton *toolChangeBtn_ = nullptr;
};

} // namespace laserapp
