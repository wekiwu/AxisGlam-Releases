// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// gcode_dialect.h — G-code dialect definitions for different firmware families.
//
// Each DialectConfig holds the specific G/M codes, number formatting, comment
// style, and program structure for a given firmware.  The GcodePostProcessor
// uses these to emit firmware-specific output.

#include <QString>
#include <QStringList>
#include <QVector>
#include <QPair>

namespace laserapp {

enum class MachineType; // forward from gcode_export.h

// ---------------------------------------------------------------------------
// Supported firmware dialects.
// ---------------------------------------------------------------------------
enum class GcodeDialect {
	Grbl,              // GRBL / grblHAL / FluidNC
	Marlin,            // Marlin 2.x
	Smoothieware,      // Smoothieware v1/v2
	RepRapFirmware,    // Duet / RRF 3.x
	Klipper,           // Klipper (via Moonraker)
	LinuxCNC,          // LinuxCNC / Machinekit
	Mach3,             // Mach3/4
	Fanuc,             // Fanuc-compatible (industrial)
	Custom,            // User-defined
};

// ---------------------------------------------------------------------------
// DialectConfig — the concrete code table for one dialect.
// ---------------------------------------------------------------------------
struct DialectConfig {
	GcodeDialect dialect = GcodeDialect::Grbl;
	QString name;

	// -- Motion codes --
	QString rapidMove      = QStringLiteral("G0");
	QString linearMove     = QStringLiteral("G1");
	QString cwArc          = QStringLiteral("G2");
	QString ccwArc         = QStringLiteral("G3");
	QString dwell          = QStringLiteral("G4");

	// -- Spindle / Laser --
	QString spindleCW      = QStringLiteral("M3");
	QString spindleCCW     = QStringLiteral("M4");
	QString spindleOff     = QStringLiteral("M5");
	QString laserOnCode    = QStringLiteral("M4");   // dynamic power
	QString laserOffCode   = QStringLiteral("M5");

	// -- Coolant --
	QString coolantMist    = QStringLiteral("M7");
	QString coolantFlood   = QStringLiteral("M8");
	QString coolantOff     = QStringLiteral("M9");

	// -- Tool change --
	QString toolChange     = QStringLiteral("M6");
	QString toolSelect     = QStringLiteral("T");
	bool toolChangeRequiresStop = true;

	// -- Temperature (3D printer) --
	QString setExtruderTemp  = QStringLiteral("M104");
	QString waitExtruderTemp = QStringLiteral("M109");
	QString setBedTemp       = QStringLiteral("M140");
	QString waitBedTemp      = QStringLiteral("M190");
	QString setFan           = QStringLiteral("M106");
	QString fanOff           = QStringLiteral("M107");

	// -- Coordinates --
	QString absoluteMode   = QStringLiteral("G90");
	QString relativeMode   = QStringLiteral("G91");
	QString homeAll        = QStringLiteral("G28");
	QString setZero        = QStringLiteral("G92");

	// -- Work offsets --
	QStringList workOffsetCodes = {
		QStringLiteral("G54"), QStringLiteral("G55"),
		QStringLiteral("G56"), QStringLiteral("G57"),
		QStringLiteral("G58"), QStringLiteral("G59")
	};

	// -- Probing --
	QString probeToward    = QStringLiteral("G38.2");
	QString probeAway      = QStringLiteral("G38.4");

	// -- Emergency --
	QString emergencyStop  = QStringLiteral("M112");
	QString programEnd     = QStringLiteral("M2");

	// -- Number format --
	int  decimalPlaces          = 3;
	bool spacesBetweenWords     = false;  // "G0 X10 Y20" vs "G0X10Y20"
	bool lineNumbers            = false;
	int  lineNumberStart        = 10;
	int  lineNumberIncrement    = 10;

	// -- Comment style --
	QString commentPrefix  = QStringLiteral(";");     // line comment
	QString blockCommentStart;                        // empty = no block comments
	QString blockCommentEnd;

	// -- Program structure --
	QString programHeader;        // e.g. "%" for Fanuc
	QString programFooter;        // e.g. "M30\n%"

	// -- Firmware-specific quirks --
	bool supportsG91IncrementalArc = false;  // Some firmwares need ABS arcs
	bool requiresChecksumLines     = false;  // Marlin serial protocol
	bool supportsDynamicLaserPower = true;   // M4 S-word dynamic
};

// Return the preset DialectConfig for a given dialect enum.
DialectConfig dialectConfigFor(GcodeDialect dialect);

// Return the best-matching dialect for a MachineType.
GcodeDialect dialectForMachineType(MachineType type);

// Return all dialects as (enum, display-name) pairs for UI dropdowns.
QVector<QPair<GcodeDialect, QString>> allDialects();

// Human-readable name for a dialect.
QString dialectDisplayName(GcodeDialect d);

} // namespace laserapp
