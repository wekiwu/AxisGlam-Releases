// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_category.h"
#include "gcode_export.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Category metadata table
// ---------------------------------------------------------------------------

static const MachineCategoryInfo kCategories[] = {
	{
		MachineCategory::LaserEngraver,
		QStringLiteral("Laser Engraver"),
		QStringLiteral("laser_engraver"),
		ControllerCap::SerialTransport | ControllerCap::GcodeStreaming |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::StatusPolling |
		ControllerCap::PositionFeedback | ControllerCap::LaserTest |
		ControllerCap::AirAssist | ControllerCap::Framing
	},
	{
		MachineCategory::LaserCutter,
		QStringLiteral("Laser Cutter"),
		QStringLiteral("laser_cutter"),
		ControllerCap::SerialTransport | ControllerCap::TcpTransport |
		ControllerCap::GcodeStreaming | ControllerCap::FileUpload |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::StatusPolling |
		ControllerCap::PositionFeedback | ControllerCap::AirAssist |
		ControllerCap::Framing | ControllerCap::AutoDetect
	},
	{
		MachineCategory::CncMill,
		QStringLiteral("CNC Mill"),
		QStringLiteral("cnc_mill"),
		ControllerCap::SerialTransport | ControllerCap::GcodeStreaming |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::RealtimeOverride |
		ControllerCap::StatusPolling | ControllerCap::PositionFeedback |
		ControllerCap::MultiAxis | ControllerCap::SpindleControl |
		ControllerCap::CoolantControl | ControllerCap::ToolChange |
		ControllerCap::ProbingCycle | ControllerCap::WorkOffsets
	},
	{
		MachineCategory::Printer3D,
		QStringLiteral("3D Printer"),
		QStringLiteral("printer_3d"),
		ControllerCap::SerialTransport | ControllerCap::TcpTransport |
		ControllerCap::GcodeStreaming | ControllerCap::Homing |
		ControllerCap::Jogging | ControllerCap::PauseResume |
		ControllerCap::StatusPolling | ControllerCap::PositionFeedback |
		ControllerCap::TemperatureCtrl | ControllerCap::MultiAxis
	},
	{
		MachineCategory::MultiAxisRobot,
		QStringLiteral("Multi-Axis Robot"),
		QStringLiteral("robot"),
		ControllerCap::TcpTransport | ControllerCap::GcodeStreaming |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::StatusPolling |
		ControllerCap::PositionFeedback | ControllerCap::MultiAxis |
		ControllerCap::ToolChange
	},
	{
		MachineCategory::PlasmaTable,
		QStringLiteral("Plasma Table"),
		QStringLiteral("plasma"),
		ControllerCap::SerialTransport | ControllerCap::GcodeStreaming |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::StatusPolling |
		ControllerCap::PositionFeedback
	},
	{
		MachineCategory::VinylCutter,
		QStringLiteral("Vinyl / Blade Cutter"),
		QStringLiteral("blade"),
		ControllerCap::SerialTransport | ControllerCap::GcodeStreaming |
		ControllerCap::Homing | ControllerCap::Jogging |
		ControllerCap::PauseResume | ControllerCap::StatusPolling |
		ControllerCap::PositionFeedback
	},
};

static constexpr int kCategoryCount = static_cast<int>(std::size(kCategories));

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

QVector<MachineCategoryInfo> allMachineCategories()
{
	QVector<MachineCategoryInfo> result;
	result.reserve(kCategoryCount);
	for (int i = 0; i < kCategoryCount; ++i)
		result.append(kCategories[i]);
	return result;
}

MachineCategoryInfo categoryInfo(MachineCategory cat)
{
	for (int i = 0; i < kCategoryCount; ++i)
		if (kCategories[i].category == cat)
			return kCategories[i];
	return kCategories[0]; // default to LaserEngraver
}

MachineCategory categoryForMachineType(MachineType type)
{
	switch (type) {
	case MachineType::GrblLaser:
	case MachineType::K40:
	case MachineType::GalvoEzcad:
		return MachineCategory::LaserEngraver;

	case MachineType::RuidaDsp:
	case MachineType::Moshiboard:
	case MachineType::NewlyDraw:
		return MachineCategory::LaserCutter;

	case MachineType::GrblSpindle:
	case MachineType::Smoothie:
	case MachineType::Industrial:
	case MachineType::CncMill:
	case MachineType::CncMillFourAxis:
	case MachineType::LaserCnc:
		return MachineCategory::CncMill;

	case MachineType::GrblBlade:
		return MachineCategory::VinylCutter;

	case MachineType::FdmPrinter:
	case MachineType::ResinPrinter:
	case MachineType::KlipperPrinter:
		return MachineCategory::Printer3D;

	case MachineType::Robot6Axis:
	case MachineType::RobotScara:
	case MachineType::RobotDelta:
		return MachineCategory::MultiAxisRobot;
	}
	return MachineCategory::LaserEngraver;
}

QString machineCategoryDisplayName(MachineCategory cat)
{
	return categoryInfo(cat).displayName;
}

} // namespace laserapp
