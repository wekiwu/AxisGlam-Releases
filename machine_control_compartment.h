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

private:
	void rebuildForCategory();

	LaserController *controller_ = nullptr;
	MachineSession *session_ = nullptr;
	MachineCategory category_ = MachineCategory::LaserEngraver;

	DroWidget *dro_ = nullptr;
	CncControlsWidget *cncControls_ = nullptr;
	PrinterControlsWidget *printerControls_ = nullptr;
	PlasmaControlsWidget *plasmaControls_ = nullptr;
	AccessoryControlsWidget *accessoryControls_ = nullptr;
};

} // namespace laserapp
