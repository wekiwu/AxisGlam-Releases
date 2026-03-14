// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// gcode_post_processor.h — Converts machine-agnostic toolpath operations
// into firmware-specific G-code text using a DialectConfig.

#include "gcode_dialect.h"
#include <QMap>
#include <QVector>
#include <QString>

namespace laserapp {

struct GcodeSettings; // forward from gcode_export.h

// ---------------------------------------------------------------------------
// ToolpathOp — one atomic operation in a machine-agnostic toolpath.
// ---------------------------------------------------------------------------
struct ToolpathOp {
	enum class Type {
		Rapid,            // G0 rapid move
		Linear,           // G1 linear move
		CwArc,            // G2 clockwise arc
		CcwArc,           // G3 counter-clockwise arc
		Dwell,            // G4 P<ms>
		ToolChange,       // M6 T<n>
		SpindleOn,        // M3/M4 S<rpm>
		SpindleOff,       // M5
		CoolantOn,        // M7/M8
		CoolantOff,       // M9
		SetTemp,          // M104 S<°C> (set, don't wait)
		WaitTemp,         // M109 S<°C> (wait for temp)
		SetBedTemp,       // M140 S<°C>
		WaitBedTemp,      // M190 S<°C>
		SetFan,           // M106 S<0-255>
		FanOff,           // M107
		ProbeZ,           // G38.2 Z<dist> F<feed>
		SetWorkOffset,    // G54-G59
		SetAbsolute,      // G90
		SetRelative,      // G91
		Home,             // G28
		SetZero,          // G92
		Comment,          // Pure comment line
		Custom,           // Raw G-code passthrough
	};

	Type type = Type::Linear;

	// Axis values — only populated keys are emitted.
	// Standard keys: 'X','Y','Z','A','B','C','E','F','S','P','T'
	// Arc: 'I','J','R'
	QMap<QChar, double> params;

	// Comment text (used for Comment type, or appended as inline comment)
	QString comment;

	// Raw G-code (for Custom type only)
	QString rawGcode;

	// Convenience constructors
	static ToolpathOp rapid(double x, double y);
	static ToolpathOp rapid(double x, double y, double z);
	static ToolpathOp linear(double x, double y, double f);
	static ToolpathOp linear(double x, double y, double z, double f);
	static ToolpathOp linearWithPower(double x, double y, double f, double s);
	static ToolpathOp dwell(double ms);
	static ToolpathOp toolChange(int toolNumber);
	static ToolpathOp spindleOn(double rpm, bool clockwise = true);
	static ToolpathOp spindleOff();
	static ToolpathOp coolant(bool mist, bool flood);
	static ToolpathOp coolantOff();
	static ToolpathOp setExtruderTemp(double celsius, bool wait = false);
	static ToolpathOp setBedTemp(double celsius, bool wait = false);
	static ToolpathOp setFan(int speed0to255);
	static ToolpathOp fanOff();
	static ToolpathOp probe(double maxDist, double feedRate);
	static ToolpathOp workOffset(int index); // 1=G54, ..., 6=G59
	static ToolpathOp makeComment(const QString &text);
	static ToolpathOp custom(const QString &gcode);
};

// ---------------------------------------------------------------------------
// GcodePostProcessor — formats ToolpathOps as firmware-specific G-code.
// ---------------------------------------------------------------------------
class GcodePostProcessor {
public:
	explicit GcodePostProcessor(const DialectConfig &dialect);

	void setDialectConfig(const DialectConfig &config) { config_ = config; }
	const DialectConfig &dialectConfig() const { return config_; }

	// Process a full toolpath sequence into G-code text.
	QString process(const QVector<ToolpathOp> &ops) const;

	// Format a single operation.
	QString formatOp(const ToolpathOp &op) const;

	// Format a numeric coordinate value.
	QString fmtNum(double val) const;

	// Generate program header (units, absolute mode, etc.).
	QString generateHeader(const DialectConfig &dc) const;

	// Generate program footer (spindle off, return, program end).
	QString generateFooter(const DialectConfig &dc) const;

private:
	DialectConfig config_;

	QString formatMotion(const ToolpathOp &op, const QString &code) const;
	QString formatToolChange(const ToolpathOp &op) const;
	QString formatComment(const QString &text) const;
	QString formatTemperature(const ToolpathOp &op) const;
	QString wrapLine(const QString &line) const;
};

} // namespace laserapp
