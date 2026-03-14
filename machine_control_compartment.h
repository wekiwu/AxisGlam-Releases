// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// machine_control_compartment.h — Unified machine control compartment.
//
// Auto-configures based on MachineCategory: shows DRO + appropriate
// controls (laser, CNC spindle/coolant, or 3D printer temps).

#include "canvas_compartment.h"
#include "machine_category.h"
#include "dro_widget.h"
#include "cnc_controls_widget.h"
#include "printer_controls_widget.h"
#include "plasma_controls_widget.h"
#include "accessory_controls_widget.h"

#include <QSlider>
#include <QComboBox>

class QKeyEvent;
class QPushButton;
class QLabel;

namespace laserapp {

class LaserController;
class MachineSession;

class MachineControlCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit MachineControlCompartment(QWidget *parent = nullptr);

	void setController(LaserController *ctrl);
	void setSession(MachineSession *session);
	void setMachineCategory(MachineCategory cat);
	void updateFromStatus(const ControllerStatus &status);
	void updateThermalState(const ThermalState &state);

signals:
	void sendGcodeRequested(const QString &gcode);

protected:
	void createContent() override;
	void keyPressEvent(QKeyEvent *event) override;

private:
	static double jogFeedForStep(double stepMm);
	void rebuildForCategory();
	void buildEStopSection(QVBoxLayout *layout, const QColor &accent);
	void buildHomingSection(QVBoxLayout *layout, const QColor &accent);
	void buildStateIndicator(QVBoxLayout *layout, const QColor &accent);
	void buildJogSection(QVBoxLayout *layout, const QColor &accent);
	void buildOverrideSliders(QVBoxLayout *layout, const QColor &accent);

	void onEStop();
	void onHomeAll();
	void onHomeAxis(const QString &axis);
	void updateMachineState(const QString &state);
	void onFeedOverrideChanged(int value);
	void onSpindleOverrideChanged(int value);

	LaserController *controller_ = nullptr;
	MachineSession *session_ = nullptr;
	MachineCategory category_ = MachineCategory::LaserEngraver;

	DroWidget *dro_ = nullptr;
	CncControlsWidget *cncControls_ = nullptr;
	PrinterControlsWidget *printerControls_ = nullptr;
	PlasmaControlsWidget *plasmaControls_ = nullptr;
	AccessoryControlsWidget *accessoryControls_ = nullptr;

	// E-Stop
	QPushButton *eStopBtn_ = nullptr;

	// Homing
	QPushButton *homeAllBtn_ = nullptr;
	QPushButton *homeXBtn_ = nullptr;
	QPushButton *homeYBtn_ = nullptr;
	QPushButton *homeZBtn_ = nullptr;

	// Machine state
	QLabel *stateLabel_ = nullptr;

	// Feed override
	QSlider *feedOverrideSlider_ = nullptr;
	QLabel *feedOverrideLabel_ = nullptr;

	// Spindle override
	QSlider *spindleOverrideSlider_ = nullptr;
	QLabel *spindleOverrideLabel_ = nullptr;

	// Jog controls
	QComboBox *jogStepCombo_ = nullptr;
};

} // namespace laserapp
