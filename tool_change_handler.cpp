// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tool_change_handler.h"
#include <QJsonObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// ToolChangePolicy helpers
// ---------------------------------------------------------------------------

QString toolChangePolicyToString(ToolChangePolicy p)
{
	switch (p) {
	case ToolChangePolicy::Ignore:         return QStringLiteral("ignore");
	case ToolChangePolicy::PauseForManual: return QStringLiteral("pause_manual");
	case ToolChangePolicy::AutomaticATC:   return QStringLiteral("automatic_atc");
	case ToolChangePolicy::MacroSequence:  return QStringLiteral("macro_sequence");
	}
	return QStringLiteral("pause_manual");
}

ToolChangePolicy toolChangePolicyFromString(const QString &s)
{
	if (s == QStringLiteral("ignore"))          return ToolChangePolicy::Ignore;
	if (s == QStringLiteral("pause_manual"))    return ToolChangePolicy::PauseForManual;
	if (s == QStringLiteral("automatic_atc"))   return ToolChangePolicy::AutomaticATC;
	if (s == QStringLiteral("macro_sequence"))  return ToolChangePolicy::MacroSequence;
	return ToolChangePolicy::PauseForManual;
}

QString toolChangePolicyDisplayName(ToolChangePolicy p)
{
	switch (p) {
	case ToolChangePolicy::Ignore:         return QStringLiteral("Ignore (skip)");
	case ToolChangePolicy::PauseForManual: return QStringLiteral("Pause for Manual Change");
	case ToolChangePolicy::AutomaticATC:   return QStringLiteral("Automatic Tool Changer");
	case ToolChangePolicy::MacroSequence:  return QStringLiteral("Custom Macro Sequence");
	}
	return QStringLiteral("Pause for Manual Change");
}

// ---------------------------------------------------------------------------
// ToolChangeConfig serialization
// ---------------------------------------------------------------------------

QJsonObject ToolChangeConfig::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("policy")]           = toolChangePolicyToString(policy);
	obj[QStringLiteral("changeX")]          = changeX;
	obj[QStringLiteral("changeY")]          = changeY;
	obj[QStringLiteral("changeZ")]          = changeZ;
	obj[QStringLiteral("safeZ")]            = safeZ;
	obj[QStringLiteral("preMacro")]         = preMacro;
	obj[QStringLiteral("postMacro")]        = postMacro;
	obj[QStringLiteral("probeAfterChange")] = probeAfterChange;
	obj[QStringLiteral("probeFeedRate")]    = probeFeedRate;
	obj[QStringLiteral("probeMaxDist")]     = probeMaxDist;
	obj[QStringLiteral("probeRetract")]     = probeRetract;
	return obj;
}

ToolChangeConfig ToolChangeConfig::fromJson(const QJsonObject &obj)
{
	ToolChangeConfig c;
	c.policy           = toolChangePolicyFromString(obj.value(QStringLiteral("policy")).toString());
	c.changeX          = obj.value(QStringLiteral("changeX")).toDouble(0);
	c.changeY          = obj.value(QStringLiteral("changeY")).toDouble(0);
	c.changeZ          = obj.value(QStringLiteral("changeZ")).toDouble(50.0);
	c.safeZ            = obj.value(QStringLiteral("safeZ")).toDouble(5.0);
	c.preMacro         = obj.value(QStringLiteral("preMacro")).toString();
	c.postMacro        = obj.value(QStringLiteral("postMacro")).toString();
	c.probeAfterChange = obj.value(QStringLiteral("probeAfterChange")).toBool(false);
	c.probeFeedRate    = obj.value(QStringLiteral("probeFeedRate")).toDouble(100.0);
	c.probeMaxDist     = obj.value(QStringLiteral("probeMaxDist")).toDouble(30.0);
	c.probeRetract     = obj.value(QStringLiteral("probeRetract")).toDouble(2.0);
	return c;
}

// ---------------------------------------------------------------------------
// ToolChangeHandler
// ---------------------------------------------------------------------------

ToolChangeHandler::ToolChangeHandler(const ToolChangeConfig &config)
	: config_(config)
{
}

QStringList ToolChangeHandler::generateToolChangeGcode(int fromTool, int toTool) const
{
	Q_UNUSED(fromTool);

	if (config_.policy == ToolChangePolicy::Ignore)
		return {};

	QStringList lines;
	lines.append(QStringLiteral("; Tool change: T%1 -> T%2").arg(fromTool).arg(toTool));

	// Retract to safe Z
	lines.append(QStringLiteral("G53 G0 Z%1").arg(config_.changeZ, 0, 'f', 3));

	switch (config_.policy) {
	case ToolChangePolicy::Ignore:
		break;
	case ToolChangePolicy::PauseForManual:
		lines.append(generatePauseSequence(toTool));
		break;
	case ToolChangePolicy::AutomaticATC:
		lines.append(generateAtcSequence(toTool));
		break;
	case ToolChangePolicy::MacroSequence:
		lines.append(generateMacroSequence(toTool));
		break;
	}

	// Probe after change if configured
	if (config_.probeAfterChange)
		lines.append(generateProbeSequence(toTool));

	return lines;
}

QStringList ToolChangeHandler::generatePauseSequence(int toTool) const
{
	QStringList lines;

	// Move to tool change position
	lines.append(QStringLiteral("G53 G0 X%1 Y%2")
		.arg(config_.changeX, 0, 'f', 3)
		.arg(config_.changeY, 0, 'f', 3));

	// Stop spindle
	lines.append(QStringLiteral("M5"));

	// Select tool
	lines.append(QStringLiteral("T%1").arg(toTool));

	// Pause for manual change
	lines.append(QStringLiteral("M0 ; Insert tool T%1 and press Resume").arg(toTool));

	// Confirm tool change
	lines.append(QStringLiteral("M6 T%1").arg(toTool));

	return lines;
}

QStringList ToolChangeHandler::generateAtcSequence(int toTool) const
{
	QStringList lines;

	// Stop spindle before tool change
	lines.append(QStringLiteral("M5"));

	// Move to change position
	lines.append(QStringLiteral("G53 G0 X%1 Y%2")
		.arg(config_.changeX, 0, 'f', 3)
		.arg(config_.changeY, 0, 'f', 3));

	// ATC tool change
	lines.append(QStringLiteral("T%1 M6").arg(toTool));

	return lines;
}

QStringList ToolChangeHandler::generateMacroSequence(int toTool) const
{
	QStringList lines;

	// Pre-macro
	if (!config_.preMacro.isEmpty()) {
		const QStringList macroLines = config_.preMacro.split(QChar('\n'), Qt::SkipEmptyParts);
		for (const auto &ml : macroLines)
			lines.append(ml.trimmed());
	}

	// Tool select and change
	lines.append(QStringLiteral("T%1 M6").arg(toTool));

	// Post-macro
	if (!config_.postMacro.isEmpty()) {
		const QStringList macroLines = config_.postMacro.split(QChar('\n'), Qt::SkipEmptyParts);
		for (const auto &ml : macroLines)
			lines.append(ml.trimmed());
	}

	return lines;
}

QStringList ToolChangeHandler::generateProbeSequence(int toolNumber) const
{
	QStringList lines;
	lines.append(QStringLiteral("; Probe tool length for T%1").arg(toolNumber));

	// Move to safe Z in machine coords
	lines.append(QStringLiteral("G53 G0 Z%1").arg(config_.changeZ, 0, 'f', 3));

	// Probe downward at slow feed rate
	// G38.2 = probe toward workpiece, stop on contact, signal error if no contact
	lines.append(QStringLiteral("G38.2 Z-%1 F%2")
		.arg(config_.probeMaxDist, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));

	// Retract slightly
	lines.append(QStringLiteral("G91")); // relative
	lines.append(QStringLiteral("G0 Z%1").arg(config_.probeRetract, 0, 'f', 3));
	lines.append(QStringLiteral("G90")); // back to absolute

	// Second probe at slower rate for accuracy
	lines.append(QStringLiteral("G38.2 Z-%1 F%2")
		.arg(config_.probeRetract + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate * 0.25, 0, 'f', 1));

	// Set tool length offset from probe position
	lines.append(QStringLiteral("G43.1 Z0 ; Set TLO from probe contact"));

	// Retract to safe Z
	lines.append(QStringLiteral("G53 G0 Z%1").arg(config_.safeZ, 0, 'f', 3));

	return lines;
}

} // namespace laserapp
