// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_post_processor.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// ToolpathOp convenience constructors
// ---------------------------------------------------------------------------

ToolpathOp ToolpathOp::rapid(double x, double y)
{
	ToolpathOp op;
	op.type = Type::Rapid;
	op.params[QChar('X')] = x;
	op.params[QChar('Y')] = y;
	return op;
}

ToolpathOp ToolpathOp::rapid(double x, double y, double z)
{
	ToolpathOp op;
	op.type = Type::Rapid;
	op.params[QChar('X')] = x;
	op.params[QChar('Y')] = y;
	op.params[QChar('Z')] = z;
	return op;
}

ToolpathOp ToolpathOp::linear(double x, double y, double f)
{
	ToolpathOp op;
	op.type = Type::Linear;
	op.params[QChar('X')] = x;
	op.params[QChar('Y')] = y;
	op.params[QChar('F')] = f;
	return op;
}

ToolpathOp ToolpathOp::linear(double x, double y, double z, double f)
{
	ToolpathOp op;
	op.type = Type::Linear;
	op.params[QChar('X')] = x;
	op.params[QChar('Y')] = y;
	op.params[QChar('Z')] = z;
	op.params[QChar('F')] = f;
	return op;
}

ToolpathOp ToolpathOp::linearWithPower(double x, double y, double f, double s)
{
	ToolpathOp op;
	op.type = Type::Linear;
	op.params[QChar('X')] = x;
	op.params[QChar('Y')] = y;
	op.params[QChar('F')] = f;
	op.params[QChar('S')] = s;
	return op;
}

ToolpathOp ToolpathOp::dwell(double ms)
{
	ToolpathOp op;
	op.type = Type::Dwell;
	op.params[QChar('P')] = ms;
	return op;
}

ToolpathOp ToolpathOp::toolChange(int toolNumber)
{
	ToolpathOp op;
	op.type = Type::ToolChange;
	op.params[QChar('T')] = static_cast<double>(toolNumber);
	return op;
}

ToolpathOp ToolpathOp::spindleOn(double rpm, bool clockwise)
{
	ToolpathOp op;
	op.type = Type::SpindleOn;
	op.params[QChar('S')] = rpm;
	// Store direction as a flag: 1 = CW, 0 = CCW
	op.params[QChar('D')] = clockwise ? 1.0 : 0.0;
	return op;
}

ToolpathOp ToolpathOp::spindleOff()
{
	ToolpathOp op;
	op.type = Type::SpindleOff;
	return op;
}

ToolpathOp ToolpathOp::coolant(bool mist, bool flood)
{
	ToolpathOp op;
	op.type = Type::CoolantOn;
	// M = 7 for mist, 8 for flood
	op.params[QChar('M')] = flood ? 8.0 : (mist ? 7.0 : 8.0);
	return op;
}

ToolpathOp ToolpathOp::coolantOff()
{
	ToolpathOp op;
	op.type = Type::CoolantOff;
	return op;
}

ToolpathOp ToolpathOp::setExtruderTemp(double celsius, bool wait)
{
	ToolpathOp op;
	op.type = wait ? Type::WaitTemp : Type::SetTemp;
	op.params[QChar('S')] = celsius;
	return op;
}

ToolpathOp ToolpathOp::setBedTemp(double celsius, bool wait)
{
	ToolpathOp op;
	op.type = wait ? Type::WaitBedTemp : Type::SetBedTemp;
	op.params[QChar('S')] = celsius;
	return op;
}

ToolpathOp ToolpathOp::setFan(int speed0to255)
{
	ToolpathOp op;
	op.type = Type::SetFan;
	op.params[QChar('S')] = static_cast<double>(speed0to255);
	return op;
}

ToolpathOp ToolpathOp::fanOff()
{
	ToolpathOp op;
	op.type = Type::FanOff;
	return op;
}

ToolpathOp ToolpathOp::probe(double maxDist, double feedRate)
{
	ToolpathOp op;
	op.type = Type::ProbeZ;
	op.params[QChar('Z')] = maxDist;
	op.params[QChar('F')] = feedRate;
	return op;
}

ToolpathOp ToolpathOp::workOffset(int index)
{
	ToolpathOp op;
	op.type = Type::SetWorkOffset;
	op.params[QChar('P')] = static_cast<double>(index);
	return op;
}

ToolpathOp ToolpathOp::makeComment(const QString &text)
{
	ToolpathOp op;
	op.type = Type::Comment;
	op.comment = text;
	return op;
}

ToolpathOp ToolpathOp::custom(const QString &gcode)
{
	ToolpathOp op;
	op.type = Type::Custom;
	op.rawGcode = gcode;
	return op;
}

// ---------------------------------------------------------------------------
// GcodePostProcessor
// ---------------------------------------------------------------------------

GcodePostProcessor::GcodePostProcessor(const DialectConfig &dialect)
	: config_(dialect)
{
}

QString GcodePostProcessor::fmtNum(double val) const
{
	return QString::number(val, 'f', config_.decimalPlaces);
}

QString GcodePostProcessor::formatComment(const QString &text) const
{
	if (!config_.blockCommentStart.isEmpty())
		return config_.blockCommentStart + text + config_.blockCommentEnd;
	return config_.commentPrefix + QChar(' ') + text;
}

QString GcodePostProcessor::wrapLine(const QString &line) const
{
	// Line numbers are handled externally if needed (typically by streaming protocol)
	return line;
}

QString GcodePostProcessor::formatMotion(const ToolpathOp &op, const QString &code) const
{
	const QChar sep = config_.spacesBetweenWords ? QChar(' ') : QChar();
	QString line = code;

	// Ordered axis output: X Y Z A B C E I J R F S
	static const QChar axisOrder[] = {
		'X', 'Y', 'Z', 'A', 'B', 'C', 'E', 'I', 'J', 'R', 'F', 'S'
	};

	for (QChar axis : axisOrder) {
		auto it = op.params.find(axis);
		if (it != op.params.end()) {
			if (!sep.isNull())
				line += sep;
			line += axis;
			line += fmtNum(it.value());
		}
	}

	if (!op.comment.isEmpty()) {
		line += QChar(' ');
		line += formatComment(op.comment);
	}

	return wrapLine(line);
}

QString GcodePostProcessor::formatToolChange(const ToolpathOp &op) const
{
	const int toolNum = static_cast<int>(op.params.value(QChar('T'), 0));
	QString result;

	// Tool select
	result += config_.toolSelect + QString::number(toolNum);

	if (!config_.toolChange.isEmpty()) {
		result += QChar('\n');
		result += config_.toolChange;
	}

	if (!op.comment.isEmpty()) {
		result += QChar(' ');
		result += formatComment(op.comment);
	}

	return result;
}

QString GcodePostProcessor::formatTemperature(const ToolpathOp &op) const
{
	QString code;
	switch (op.type) {
	case ToolpathOp::Type::SetTemp:      code = config_.setExtruderTemp; break;
	case ToolpathOp::Type::WaitTemp:     code = config_.waitExtruderTemp; break;
	case ToolpathOp::Type::SetBedTemp:   code = config_.setBedTemp; break;
	case ToolpathOp::Type::WaitBedTemp:  code = config_.waitBedTemp; break;
	default: return {};
	}

	const QChar sep = config_.spacesBetweenWords ? QChar(' ') : QChar();
	QString line = code;
	auto it = op.params.find(QChar('S'));
	if (it != op.params.end()) {
		if (!sep.isNull()) line += sep;
		line += QChar('S');
		line += fmtNum(it.value());
	}
	return line;
}

QString GcodePostProcessor::formatOp(const ToolpathOp &op) const
{
	const QChar sep = config_.spacesBetweenWords ? QChar(' ') : QChar();

	switch (op.type) {
	case ToolpathOp::Type::Rapid:
		return formatMotion(op, config_.rapidMove);

	case ToolpathOp::Type::Linear:
		return formatMotion(op, config_.linearMove);

	case ToolpathOp::Type::CwArc:
		return formatMotion(op, config_.cwArc);

	case ToolpathOp::Type::CcwArc:
		return formatMotion(op, config_.ccwArc);

	case ToolpathOp::Type::Dwell: {
		QString line = config_.dwell;
		auto it = op.params.find(QChar('P'));
		if (it != op.params.end()) {
			if (!sep.isNull()) line += sep;
			line += QChar('P');
			line += fmtNum(it.value());
		}
		return line;
	}

	case ToolpathOp::Type::ToolChange:
		return formatToolChange(op);

	case ToolpathOp::Type::SpindleOn: {
		const bool cw = op.params.value(QChar('D'), 1.0) > 0.5;
		QString line = cw ? config_.spindleCW : config_.spindleCCW;
		auto it = op.params.find(QChar('S'));
		if (it != op.params.end()) {
			if (!sep.isNull()) line += sep;
			line += QChar('S');
			line += fmtNum(it.value());
		}
		return line;
	}

	case ToolpathOp::Type::SpindleOff:
		return config_.spindleOff;

	case ToolpathOp::Type::CoolantOn: {
		const int m = static_cast<int>(op.params.value(QChar('M'), 8));
		return (m == 7) ? config_.coolantMist : config_.coolantFlood;
	}

	case ToolpathOp::Type::CoolantOff:
		return config_.coolantOff;

	case ToolpathOp::Type::SetTemp:
	case ToolpathOp::Type::WaitTemp:
	case ToolpathOp::Type::SetBedTemp:
	case ToolpathOp::Type::WaitBedTemp:
		return formatTemperature(op);

	case ToolpathOp::Type::SetFan: {
		QString line = config_.setFan;
		auto it = op.params.find(QChar('S'));
		if (it != op.params.end()) {
			if (!sep.isNull()) line += sep;
			line += QChar('S');
			line += QString::number(static_cast<int>(it.value()));
		}
		return line;
	}

	case ToolpathOp::Type::FanOff:
		return config_.fanOff;

	case ToolpathOp::Type::ProbeZ:
		return formatMotion(op, config_.probeToward);

	case ToolpathOp::Type::SetWorkOffset: {
		const int idx = static_cast<int>(op.params.value(QChar('P'), 1)) - 1;
		if (idx >= 0 && idx < config_.workOffsetCodes.size())
			return config_.workOffsetCodes[idx];
		return config_.workOffsetCodes.isEmpty() ? QStringLiteral("G54")
		                                         : config_.workOffsetCodes[0];
	}

	case ToolpathOp::Type::SetAbsolute:
		return config_.absoluteMode;

	case ToolpathOp::Type::SetRelative:
		return config_.relativeMode;

	case ToolpathOp::Type::Home:
		return config_.homeAll;

	case ToolpathOp::Type::SetZero:
		return formatMotion(op, config_.setZero);

	case ToolpathOp::Type::Comment:
		return formatComment(op.comment);

	case ToolpathOp::Type::Custom:
		return op.rawGcode;
	}

	return {};
}

QString GcodePostProcessor::process(const QVector<ToolpathOp> &ops) const
{
	QString result;
	result.reserve(ops.size() * 30);

	if (!config_.programHeader.isEmpty()) {
		result += config_.programHeader;
		result += QChar('\n');
	}

	int lineNum = config_.lineNumberStart;

	for (const auto &op : ops) {
		QString line = formatOp(op);
		if (line.isEmpty())
			continue;

		// Handle multi-line output (e.g., tool change = T + M6)
		const auto lines = line.split(QChar('\n'), Qt::SkipEmptyParts);
		for (const auto &subLine : lines) {
			if (config_.lineNumbers) {
				result += QChar('N');
				result += QString::number(lineNum);
				result += QChar(' ');
				lineNum += config_.lineNumberIncrement;
			}
			result += subLine;
			result += QChar('\n');
		}
	}

	return result;
}

QString GcodePostProcessor::generateHeader(const DialectConfig &dc) const
{
	QString h;
	h += formatComment(QStringLiteral("Generated by AxisGlam")) + QChar('\n');
	h += dc.absoluteMode + QChar('\n');
	h += QStringLiteral("G21") + QChar('\n');  // Metric (mm)
	return h;
}

QString GcodePostProcessor::generateFooter(const DialectConfig &dc) const
{
	QString f;
	f += dc.spindleOff + QChar('\n');
	f += dc.coolantOff + QChar('\n');

	if (!dc.programFooter.isEmpty()) {
		f += dc.programFooter + QChar('\n');
	} else if (!dc.programEnd.isEmpty()) {
		f += dc.programEnd + QChar('\n');
	}

	return f;
}

} // namespace laserapp
