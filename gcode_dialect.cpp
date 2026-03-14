// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_dialect.h"
#include "gcode_export.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Preset dialect configurations
// ---------------------------------------------------------------------------

static DialectConfig grblPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Grbl;
	c.name = QStringLiteral("GRBL");
	c.laserOnCode = QStringLiteral("M4");
	c.decimalPlaces = 3;
	c.spacesBetweenWords = false;
	c.commentPrefix = QStringLiteral(";");
	c.emergencyStop = QStringLiteral("\x18"); // Ctrl-X soft reset
	c.supportsDynamicLaserPower = true;
	return c;
}

static DialectConfig marlinPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Marlin;
	c.name = QStringLiteral("Marlin");
	c.laserOnCode = QStringLiteral("M3");
	c.homeAll = QStringLiteral("G28");
	c.emergencyStop = QStringLiteral("M112");
	c.decimalPlaces = 3;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.requiresChecksumLines = true;
	c.supportsDynamicLaserPower = false;
	return c;
}

static DialectConfig smoothiewarePreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Smoothieware;
	c.name = QStringLiteral("Smoothieware");
	c.laserOnCode = QStringLiteral("M3");
	c.decimalPlaces = 4;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.supportsDynamicLaserPower = true;
	return c;
}

static DialectConfig reprapPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::RepRapFirmware;
	c.name = QStringLiteral("RepRapFirmware");
	c.homeAll = QStringLiteral("G28");
	c.decimalPlaces = 3;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.emergencyStop = QStringLiteral("M112");
	c.toolChangeRequiresStop = false; // RRF handles tool changes inline
	c.requiresChecksumLines = false;
	return c;
}

static DialectConfig klipperPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Klipper;
	c.name = QStringLiteral("Klipper");
	c.homeAll = QStringLiteral("G28");
	c.decimalPlaces = 3;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.emergencyStop = QStringLiteral("M112");
	c.programEnd = QStringLiteral("M84"); // disable steppers
	c.supportsDynamicLaserPower = false;
	return c;
}

static DialectConfig linuxcncPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::LinuxCNC;
	c.name = QStringLiteral("LinuxCNC");
	c.decimalPlaces = 4;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.blockCommentStart = QStringLiteral("(");
	c.blockCommentEnd = QStringLiteral(")");
	c.lineNumbers = false;
	c.programEnd = QStringLiteral("M2");
	c.toolChangeRequiresStop = false; // LinuxCNC handles tool changes
	c.supportsG91IncrementalArc = true;
	return c;
}

static DialectConfig mach3Preset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Mach3;
	c.name = QStringLiteral("Mach3/4");
	c.decimalPlaces = 4;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.blockCommentStart = QStringLiteral("(");
	c.blockCommentEnd = QStringLiteral(")");
	c.lineNumbers = false;
	c.programEnd = QStringLiteral("M30");
	c.toolChangeRequiresStop = true;
	return c;
}

static DialectConfig fanucPreset()
{
	DialectConfig c;
	c.dialect = GcodeDialect::Fanuc;
	c.name = QStringLiteral("Fanuc");
	c.decimalPlaces = 3;
	c.spacesBetweenWords = true;
	c.commentPrefix = QStringLiteral(";");
	c.blockCommentStart = QStringLiteral("(");
	c.blockCommentEnd = QStringLiteral(")");
	c.lineNumbers = true;
	c.lineNumberStart = 10;
	c.lineNumberIncrement = 10;
	c.programHeader = QStringLiteral("%");
	c.programFooter = QStringLiteral("M30\n%");
	c.programEnd = QStringLiteral("M30");
	c.toolChangeRequiresStop = true;
	return c;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

DialectConfig dialectConfigFor(GcodeDialect dialect)
{
	switch (dialect) {
	case GcodeDialect::Grbl:           return grblPreset();
	case GcodeDialect::Marlin:         return marlinPreset();
	case GcodeDialect::Smoothieware:   return smoothiewarePreset();
	case GcodeDialect::RepRapFirmware: return reprapPreset();
	case GcodeDialect::Klipper:        return klipperPreset();
	case GcodeDialect::LinuxCNC:       return linuxcncPreset();
	case GcodeDialect::Mach3:          return mach3Preset();
	case GcodeDialect::Fanuc:          return fanucPreset();
	case GcodeDialect::Custom:         return grblPreset(); // start from GRBL
	}
	return grblPreset();
}

GcodeDialect dialectForMachineType(MachineType type)
{
	switch (type) {
	case MachineType::GrblLaser:
	case MachineType::GrblSpindle:
	case MachineType::GrblBlade:
	case MachineType::LaserCnc:
		return GcodeDialect::Grbl;

	case MachineType::Smoothie:
		return GcodeDialect::Smoothieware;

	case MachineType::FdmPrinter:
	case MachineType::ResinPrinter:
		return GcodeDialect::Marlin;

	case MachineType::KlipperPrinter:
		return GcodeDialect::Klipper;

	case MachineType::CncMill:
	case MachineType::CncMillFourAxis:
		return GcodeDialect::LinuxCNC;

	case MachineType::Robot6Axis:
	case MachineType::RobotScara:
	case MachineType::RobotDelta:
		return GcodeDialect::LinuxCNC;

	case MachineType::Industrial:
		return GcodeDialect::Fanuc;

	// DSP/galvo controllers don't use G-code text dialects
	case MachineType::RuidaDsp:
	case MachineType::Moshiboard:
	case MachineType::NewlyDraw:
	case MachineType::K40:
	case MachineType::GalvoEzcad:
		return GcodeDialect::Grbl; // fallback
	}
	return GcodeDialect::Grbl;
}

QVector<QPair<GcodeDialect, QString>> allDialects()
{
	return {
		{ GcodeDialect::Grbl,           QStringLiteral("GRBL / grblHAL / FluidNC") },
		{ GcodeDialect::Marlin,         QStringLiteral("Marlin 2.x") },
		{ GcodeDialect::Smoothieware,   QStringLiteral("Smoothieware") },
		{ GcodeDialect::RepRapFirmware, QStringLiteral("RepRapFirmware (Duet)") },
		{ GcodeDialect::Klipper,        QStringLiteral("Klipper") },
		{ GcodeDialect::LinuxCNC,       QStringLiteral("LinuxCNC") },
		{ GcodeDialect::Mach3,          QStringLiteral("Mach3 / Mach4") },
		{ GcodeDialect::Fanuc,          QStringLiteral("Fanuc") },
		{ GcodeDialect::Custom,         QStringLiteral("Custom") },
	};
}

QString dialectDisplayName(GcodeDialect d)
{
	for (const auto &pair : allDialects())
		if (pair.first == d)
			return pair.second;
	return QStringLiteral("GRBL");
}

} // namespace laserapp
