// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// machine_category.h — Machine category taxonomy and capability presets.
//
// Maps MachineType values to broader categories (LaserEngraver, CncMill,
// Printer3D, etc.) and provides default capability sets for each.

#include "laser_controller.h"
#include "gcode_export.h"
#include <QVector>

namespace laserapp {

// ---------------------------------------------------------------------------
// Broad machine category — groups multiple MachineType values.
// ---------------------------------------------------------------------------
enum class MachineCategory {
	LaserEngraver,    // Diode, CO2, fiber laser engraver
	LaserCutter,      // Large-format CO2/fiber cutting
	CncMill,          // 3-axis / 4-axis milling
	Printer3D,        // FDM, SLA, DLP
	MultiAxisRobot,   // 6DOF, SCARA, Delta robot
	PlasmaTable,      // Plasma cutting (future)
	VinylCutter,      // Drag knife / blade
};

// ---------------------------------------------------------------------------
// Metadata for a machine category.
// ---------------------------------------------------------------------------
struct MachineCategoryInfo {
	MachineCategory category;
	QString         displayName;
	QString         iconName;    // icon resource identifier
	ControllerCaps  typicalCaps;
};

// Return info for all categories.
QVector<MachineCategoryInfo> allMachineCategories();

// Return info for a specific category.
MachineCategoryInfo categoryInfo(MachineCategory cat);

// Determine the category for a given MachineType.
MachineCategory categoryForMachineType(MachineType type);

// Human-readable name for a category.
QString machineCategoryDisplayName(MachineCategory cat);

} // namespace laserapp
