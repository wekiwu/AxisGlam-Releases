// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "probe_workflow.h"
#include "laser_controller.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// ProbeType helpers
// ---------------------------------------------------------------------------

QString probeTypeToString(ProbeType t)
{
	switch (t) {
	case ProbeType::ZSurfaceTouch:    return QStringLiteral("z_surface");
	case ProbeType::ToolLengthOffset: return QStringLiteral("tool_length");
	case ProbeType::XEdgeFinder:      return QStringLiteral("x_edge");
	case ProbeType::YEdgeFinder:      return QStringLiteral("y_edge");
	case ProbeType::CornerFinder:     return QStringLiteral("corner");
	case ProbeType::CenterFinder:     return QStringLiteral("center");
	case ProbeType::ThreePointLevel:  return QStringLiteral("three_point");
	case ProbeType::GridLevel:        return QStringLiteral("grid_level");
	}
	return QStringLiteral("z_surface");
}

ProbeType probeTypeFromString(const QString &s)
{
	if (s == QStringLiteral("z_surface"))   return ProbeType::ZSurfaceTouch;
	if (s == QStringLiteral("tool_length")) return ProbeType::ToolLengthOffset;
	if (s == QStringLiteral("x_edge"))      return ProbeType::XEdgeFinder;
	if (s == QStringLiteral("y_edge"))      return ProbeType::YEdgeFinder;
	if (s == QStringLiteral("corner"))      return ProbeType::CornerFinder;
	if (s == QStringLiteral("center"))      return ProbeType::CenterFinder;
	if (s == QStringLiteral("three_point")) return ProbeType::ThreePointLevel;
	if (s == QStringLiteral("grid_level"))  return ProbeType::GridLevel;
	return ProbeType::ZSurfaceTouch;
}

QString probeTypeDisplayName(ProbeType t)
{
	switch (t) {
	case ProbeType::ZSurfaceTouch:    return QStringLiteral("Z Surface Touch");
	case ProbeType::ToolLengthOffset: return QStringLiteral("Tool Length Offset");
	case ProbeType::XEdgeFinder:      return QStringLiteral("X Edge Finder");
	case ProbeType::YEdgeFinder:      return QStringLiteral("Y Edge Finder");
	case ProbeType::CornerFinder:     return QStringLiteral("Corner Finder");
	case ProbeType::CenterFinder:     return QStringLiteral("Center Finder");
	case ProbeType::ThreePointLevel:  return QStringLiteral("3-Point Leveling");
	case ProbeType::GridLevel:        return QStringLiteral("Grid Leveling");
	}
	return QStringLiteral("Z Surface Touch");
}

// ---------------------------------------------------------------------------
// ProbeConfig serialization
// ---------------------------------------------------------------------------

QJsonObject ProbeConfig::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("type")]              = probeTypeToString(type);
	obj[QStringLiteral("probeCommand")]      = probeCommand;
	obj[QStringLiteral("seekFeedRate")]      = seekFeedRate;
	obj[QStringLiteral("probeFeedRate")]     = probeFeedRate;
	obj[QStringLiteral("retractDistance")]   = retractDistance;
	obj[QStringLiteral("maxTravelDistance")] = maxTravelDistance;
	obj[QStringLiteral("touchPlateThickness")] = touchPlateThickness;
	obj[QStringLiteral("edgeApproachDist")]  = edgeApproachDist;
	obj[QStringLiteral("edgeSafeHeight")]    = edgeSafeHeight;
	obj[QStringLiteral("edgeDirectionX")]    = edgeDirectionX;
	obj[QStringLiteral("edgeDirectionY")]    = edgeDirectionY;
	obj[QStringLiteral("gridRows")]          = gridRows;
	obj[QStringLiteral("gridCols")]          = gridCols;
	obj[QStringLiteral("gridWidth")]         = gridWidth;
	obj[QStringLiteral("gridHeight")]        = gridHeight;
	obj[QStringLiteral("targetWorkOffset")]  = targetWorkOffset;
	return obj;
}

ProbeConfig ProbeConfig::fromJson(const QJsonObject &obj)
{
	ProbeConfig c;
	c.type              = probeTypeFromString(obj.value(QStringLiteral("type")).toString());
	c.probeCommand      = obj.value(QStringLiteral("probeCommand")).toString(QStringLiteral("G38.2"));
	c.seekFeedRate      = obj.value(QStringLiteral("seekFeedRate")).toDouble(200.0);
	c.probeFeedRate     = obj.value(QStringLiteral("probeFeedRate")).toDouble(50.0);
	c.retractDistance   = obj.value(QStringLiteral("retractDistance")).toDouble(2.0);
	c.maxTravelDistance = obj.value(QStringLiteral("maxTravelDistance")).toDouble(30.0);
	c.touchPlateThickness = obj.value(QStringLiteral("touchPlateThickness")).toDouble(0.0);
	c.edgeApproachDist  = obj.value(QStringLiteral("edgeApproachDist")).toDouble(10.0);
	c.edgeSafeHeight    = obj.value(QStringLiteral("edgeSafeHeight")).toDouble(5.0);
	c.edgeDirectionX    = obj.value(QStringLiteral("edgeDirectionX")).toDouble(-1.0);
	c.edgeDirectionY    = obj.value(QStringLiteral("edgeDirectionY")).toDouble(-1.0);
	c.gridRows          = obj.value(QStringLiteral("gridRows")).toInt(3);
	c.gridCols          = obj.value(QStringLiteral("gridCols")).toInt(3);
	c.gridWidth         = obj.value(QStringLiteral("gridWidth")).toDouble(100.0);
	c.gridHeight        = obj.value(QStringLiteral("gridHeight")).toDouble(100.0);
	c.targetWorkOffset  = obj.value(QStringLiteral("targetWorkOffset")).toInt(0);
	return c;
}

// ---------------------------------------------------------------------------
// ProbeWorkflow
// ---------------------------------------------------------------------------

ProbeWorkflow::ProbeWorkflow(QObject *parent)
	: QObject(parent)
{
}

QStringList ProbeWorkflow::generateProbeGcode() const
{
	switch (config_.type) {
	case ProbeType::ZSurfaceTouch:    return generateZSurfaceTouch();
	case ProbeType::ToolLengthOffset: return generateToolLengthProbe();
	case ProbeType::XEdgeFinder:      return generateXEdgeFinder();
	case ProbeType::YEdgeFinder:      return generateYEdgeFinder();
	case ProbeType::CornerFinder:     return generateCornerFinder();
	case ProbeType::CenterFinder:     return generateCenterFinder();
	case ProbeType::ThreePointLevel:  return generateThreePointLevel();
	case ProbeType::GridLevel:        return generateGridLevel();
	}
	return {};
}

bool ProbeWorkflow::start(const ProbeConfig &config)
{
	if (!controller_ || !controller_->isConnected()) return false;
	if (running_) return false;

	config_ = config;
	running_ = true;
	emit started();

	const QStringList lines = generateProbeGcode();
	if (lines.isEmpty()) {
		running_ = false;
		emit failed(QStringLiteral("Probe G-code generation failed"));
		return false;
	}

	// Route G-code through the standard job queue via gcodeGenerated signal.
	// Do NOT also call controller_->sendCommand() — that would double-send every line.
	emit gcodeGenerated(lines);

	// The job runs asynchronously; running_ is cleared when the controller
	// signals job completion or cancellation.
	return true;
}

void ProbeWorkflow::cancel()
{
	if (!running_) return;
	running_ = false;
	if (controller_) {
		// Use the standard job cancel path — this sends real-time feed hold
		// and clears the GRBL command buffer safely.
		controller_->cancelJob();
	}
	emit failed(QStringLiteral("Probe cancelled by user"));
}

void ProbeWorkflow::markCompleted(double x, double y, double z)
{
	if (!running_) return;
	running_ = false;
	ProbeResult result;
	result.success = true;
	result.x = x;
	result.y = y;
	result.z = z;
	emit completed(result);
}

int ProbeWorkflow::expectedPrbCount(const ProbeConfig &cfg)
{
	switch (cfg.type) {
	case ProbeType::ZSurfaceTouch:    return 2;
	case ProbeType::ToolLengthOffset: return 2;
	case ProbeType::XEdgeFinder:      return 2;
	case ProbeType::YEdgeFinder:      return 2;
	case ProbeType::CornerFinder:     return 4;   // X then Y, 2 contacts each
	case ProbeType::CenterFinder:     return 8;   // +X, -X, +Y, -Y, 2 contacts each
	case ProbeType::ThreePointLevel:  return 6;   // 3 points × 2 contacts
	case ProbeType::GridLevel:        return cfg.gridRows * cfg.gridCols * 2;
	}
	return 2;
}

// ---------------------------------------------------------------------------
// Probe G-code generators
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// WCS activation helper
// ---------------------------------------------------------------------------

// Returns the modal G-word that selects a work coordinate system by its
// G10 P-index: 1=G54, 2=G55, ..., 6=G59, 7=G59.1, 8=G59.2, 9=G59.3.
static QString wcsActivateCommand(int pIndex)
{
	switch (pIndex) {
	case 1: return QStringLiteral("G54");
	case 2: return QStringLiteral("G55");
	case 3: return QStringLiteral("G56");
	case 4: return QStringLiteral("G57");
	case 5: return QStringLiteral("G58");
	case 6: return QStringLiteral("G59");
	case 7: return QStringLiteral("G59.1");
	case 8: return QStringLiteral("G59.2");
	case 9: return QStringLiteral("G59.3");
	default: return QString();
	}
}

QStringList ProbeWorkflow::generateZSurfaceTouch() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Z Surface Touch Probe"));
	lines.append(QStringLiteral("G21 ; Metric"));

	// Fast approach
	lines.append(QStringLiteral("%1 Z-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.maxTravelDistance, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Slow precision probe
	lines.append(QStringLiteral("%1 Z-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));

	// Set Z zero accounting for touch plate (only when a WCS is explicitly selected)
	if (config_.targetWorkOffset > 0) {
		const int wcsP = config_.targetWorkOffset;
		if (config_.touchPlateThickness > 0) {
			lines.append(QStringLiteral("G91"));
			lines.append(QStringLiteral("G10 L20 P%1 Z%2")
				.arg(wcsP)
				.arg(config_.touchPlateThickness, 0, 'f', 3));
			lines.append(QStringLiteral("G90"));
		} else {
			lines.append(QStringLiteral("G10 L20 P%1 Z0").arg(wcsP));
		}
		const QString act = wcsActivateCommand(wcsP);
		if (!act.isEmpty())
			lines.append(act + QStringLiteral(" ; Activate WCS"));
	}

	// Retract to safe height
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateToolLengthProbe() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Tool Length Probe"));
	lines.append(QStringLiteral("G21 ; Metric"));

	// Fast approach
	lines.append(QStringLiteral("%1 Z-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.maxTravelDistance, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Slow precision
	lines.append(QStringLiteral("%1 Z-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));

	// Set dynamic tool length offset from probe contact Z.
	// grblHAL stores the PRB contact position in parameter #5003;
	// G43.1 Z#5003 applies it as a dynamic TLO (grblHAL expression syntax).
	lines.append(QStringLiteral("G43.1 Z#5003 ; Set TLO from probe contact Z (grblHAL)"));
	if (config_.targetWorkOffset > 0) {
		const QString act = wcsActivateCommand(config_.targetWorkOffset);
		if (!act.isEmpty())
			lines.append(act + QStringLiteral(" ; Activate WCS"));
	}

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateXEdgeFinder() const
{
	QStringList lines;
	const double dir = config_.edgeDirectionX;   // +1 or -1
	const QString sign = (dir < 0.0) ? QStringLiteral("-") : QStringLiteral("");
	const QString retSign = (dir < 0.0) ? QStringLiteral("") : QStringLiteral("-");
	lines.append(QStringLiteral("; X Edge Finder (%1X direction)")
		.arg(dir < 0.0 ? QStringLiteral("-") : QStringLiteral("+")));
	lines.append(QStringLiteral("G21 ; Metric"));
	lines.append(QStringLiteral("G91 ; Incremental — probe distances are relative to current position"));

	// Fast approach
	lines.append(QStringLiteral("%1 X%2%3 F%4")
		.arg(config_.probeCommand)
		.arg(sign)
		.arg(config_.edgeApproachDist, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract (away from edge) — already in G91
	lines.append(QStringLiteral("G0 X%1%2").arg(retSign).arg(config_.retractDistance, 0, 'f', 3));

	// Slow precision probe
	lines.append(QStringLiteral("%1 X%2%3 F%4")
		.arg(config_.probeCommand)
		.arg(sign)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));
	lines.append(QStringLiteral("G90 ; Back to absolute"));

	// Set X zero at contact point
	if (config_.targetWorkOffset > 0) {
		lines.append(QStringLiteral("G10 L20 P%1 X0").arg(config_.targetWorkOffset));
		const QString act = wcsActivateCommand(config_.targetWorkOffset);
		if (!act.isEmpty())
			lines.append(act + QStringLiteral(" ; Activate WCS"));
	}

	// Retract away from edge
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X%1%2").arg(retSign).arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateYEdgeFinder() const
{
	QStringList lines;
	const double dir = config_.edgeDirectionY;   // +1 or -1
	const QString sign = (dir < 0.0) ? QStringLiteral("-") : QStringLiteral("");
	const QString retSign = (dir < 0.0) ? QStringLiteral("") : QStringLiteral("-");
	lines.append(QStringLiteral("; Y Edge Finder (%1Y direction)")
		.arg(dir < 0.0 ? QStringLiteral("-") : QStringLiteral("+")));
	lines.append(QStringLiteral("G21 ; Metric"));
	lines.append(QStringLiteral("G91 ; Incremental — probe distances are relative to current position"));

	// Fast approach
	lines.append(QStringLiteral("%1 Y%2%3 F%4")
		.arg(config_.probeCommand)
		.arg(sign)
		.arg(config_.edgeApproachDist, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract (away from edge) — already in G91
	lines.append(QStringLiteral("G0 Y%1%2").arg(retSign).arg(config_.retractDistance, 0, 'f', 3));

	// Slow precision probe
	lines.append(QStringLiteral("%1 Y%2%3 F%4")
		.arg(config_.probeCommand)
		.arg(sign)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));
	lines.append(QStringLiteral("G90 ; Back to absolute"));

	// Set Y zero at contact point
	if (config_.targetWorkOffset > 0) {
		lines.append(QStringLiteral("G10 L20 P%1 Y0").arg(config_.targetWorkOffset));
		const QString act = wcsActivateCommand(config_.targetWorkOffset);
		if (!act.isEmpty())
			lines.append(act + QStringLiteral(" ; Activate WCS"));
	}

	// Retract away from edge
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y%1%2").arg(retSign).arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateCornerFinder() const
{
	// Build the corner sequence by composing X and Y edge generators, then strip
	// the repeated G21/G91 preamble from the Y sub-sequence so the output is clean.
	QStringList xLines = generateXEdgeFinder();
	QStringList yLines = generateYEdgeFinder();

	// Drop the leading G21 and G91 lines from the Y sequence — G21 is already in
	// effect from the X sequence and G91 is re-entered explicitly below.
	while (!yLines.isEmpty() &&
	       (yLines.first().startsWith(QStringLiteral("G21")) ||
	        yLines.first().startsWith(QStringLiteral("G91")) ||
	        yLines.first().startsWith(QStringLiteral(";"))))  {
		yLines.removeFirst();
	}

	QStringList lines;
	lines.append(QStringLiteral("; Corner Finder (X then Y)"));
	lines.append(xLines);

	// Lift to safe height between the two edge probes (incremental from current Z).
	// X sequence ended in G90; switch to G91 for the relative Z lift, then the
	// Y sequence (preamble stripped) expects to start in G91.
	lines.append(QStringLiteral("G91 ; incremental for safe-Z lift and Y probe sequence"));
	lines.append(QStringLiteral("G0 Z%1 ; safe Z between X and Y probes").arg(config_.edgeSafeHeight, 0, 'f', 3));

	lines.append(yLines);
	return lines;
}

QStringList ProbeWorkflow::generateCenterFinder() const
{
	//
	// Center Finder — 4-touch XY bore/boss centering.
	//
	// GRBL stores each G38.x contact position in parameters #5061-#5063 (MCS).
	// We probe +X, -X, +Y, -Y in sequence, compute center with #5061 arithmetic,
	// then zero the WCS at the computed center.
	//
	// G-code parameter arithmetic (grblHAL / GRBL 1.1f+ with $N expressions):
	//   #<cx> = [#5061 + [dist - [#5061 - start_x]]]  — not universally portable.
	//
	// Portable fallback: do all four touches, retract to known positions, let the
	// host (ProbeWorkflow) read back each PRB report and compute centre in software.
	// That requires the host to parse probeTriggered signals between steps.
	//
	// The G-code below performs the four touches with intermediate retracts.
	// After the job finishes, the host reads the four contact X/Y values from the
	// probeTriggered signals and can call setWorkOffset to place G54 at the center.
	//
	QStringList lines;
	lines.append(QStringLiteral("; Center Finder (4-touch: +X, -X, +Y, -Y)"));
	const double dist = config_.edgeApproachDist;
	const double ff   = config_.seekFeedRate;
	const double sf   = config_.probeFeedRate;
	const double ret  = config_.retractDistance;
	const double safe = config_.edgeSafeHeight;
	lines.append(QStringLiteral("G21 ; Metric"));
	lines.append(QStringLiteral("G91 ; Incremental — all center-finder probe moves are relative"));

	// --- Touch +X ---
	lines.append(QStringLiteral("; Touch +X"));
	lines.append(QStringLiteral("%1 X%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G0 X-%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("%1 X%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
	// PRB result for +X is now in #5061 (MCS X at contact)
	lines.append(QStringLiteral("G0 X-%1 ; retract from +X").arg(dist, 0, 'f', 3));

	// --- Touch -X ---
	lines.append(QStringLiteral("; Touch -X"));
	lines.append(QStringLiteral("%1 X-%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G0 X%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("%1 X-%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
	lines.append(QStringLiteral("G0 X%1 ; retract from -X").arg(dist, 0, 'f', 3));

	// Lift to safe Z before moving in Y
	lines.append(QStringLiteral("G0 Z%1 ; safe Z for Y traverse").arg(safe, 0, 'f', 3));

	// --- Touch +Y ---
	lines.append(QStringLiteral("; Touch +Y"));
	lines.append(QStringLiteral("%1 Y%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G0 Y-%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("%1 Y%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
	lines.append(QStringLiteral("G0 Y-%1 ; retract from +Y").arg(dist, 0, 'f', 3));

	// --- Touch -Y ---
	lines.append(QStringLiteral("; Touch -Y"));
	lines.append(QStringLiteral("%1 Y-%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G0 Y%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("%1 Y-%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
	lines.append(QStringLiteral("G0 Y%1 ; retract from -Y").arg(dist, 0, 'f', 3));

	// Lift to safe Z and return to XY start position
	lines.append(QStringLiteral("G0 Z%1 ; final safe lift").arg(safe, 0, 'f', 3));
	lines.append(QStringLiteral("G90 ; Back to absolute"));

	lines.append(QStringLiteral("; Center Finder complete — host computes center from 4 PRB results"));
	return lines;
}

QStringList ProbeWorkflow::generateGridLevel() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Grid Leveling (%1x%2)").arg(config_.gridRows).arg(config_.gridCols));
	lines.append(QStringLiteral("G21 ; Metric"));
	lines.append(QStringLiteral("G90 ; Absolute positioning"));

	const double xStep = (config_.gridCols > 1) ? config_.gridWidth / (config_.gridCols - 1) : 0;
	const double yStep = (config_.gridRows > 1) ? config_.gridHeight / (config_.gridRows - 1) : 0;

	for (int row = 0; row < config_.gridRows; ++row) {
		for (int col = 0; col < config_.gridCols; ++col) {
			// Serpentine pattern: even rows left-to-right, odd rows right-to-left
			const int actualCol = (row % 2 == 0) ? col : (config_.gridCols - 1 - col);
			const double px = actualCol * xStep;
			const double py = row * yStep;

			lines.append(QStringLiteral("; Point [%1,%2]").arg(row).arg(actualCol));

			// Move to safe Z
			lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));

			// Move to XY position
			lines.append(QStringLiteral("G0 X%1 Y%2")
				.arg(px, 0, 'f', 3).arg(py, 0, 'f', 3));

			// Probe Z
			lines.append(QStringLiteral("%1 Z-%2 F%3")
				.arg(config_.probeCommand)
				.arg(config_.maxTravelDistance, 0, 'f', 3)
				.arg(config_.seekFeedRate, 0, 'f', 1));

			// Retract
			lines.append(QStringLiteral("G91"));
			lines.append(QStringLiteral("G0 Z%1").arg(config_.retractDistance, 0, 'f', 3));
			lines.append(QStringLiteral("G90"));

			// Slow precision
			lines.append(QStringLiteral("%1 Z-%2 F%3")
				.arg(config_.probeCommand)
				.arg(config_.retractDistance + 2.0, 0, 'f', 3)
				.arg(config_.probeFeedRate, 0, 'f', 1));

			// Retract to safe Z
			lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));
		}
	}

	lines.append(QStringLiteral("; Grid leveling complete"));
	return lines;
}

QStringList ProbeWorkflow::generateThreePointLevel() const
{
	// Three-Point Leveling — probe Z at a front-left, front-right, and back-center
	// position to characterise the bed plane. Each point is probed twice
	// (fast approach + slow precision), generating 6 PRB responses total.
	// The host reads the 3 slow PRB Z results and computes the tilt plane.
	QStringList lines;
	lines.append(QStringLiteral("; Three-Point Leveling"));
	lines.append(QStringLiteral("; P0=(0,0)  P1=(W,0)  P2=(W/2,H)  — 2 probes per point"));
	lines.append(QStringLiteral("G21 ; Metric"));
	lines.append(QStringLiteral("G90 ; Absolute — point coordinates are in WCS"));

	const double safe = config_.edgeSafeHeight;
	const double ff   = config_.seekFeedRate;
	const double sf   = config_.probeFeedRate;
	const double ret  = config_.retractDistance;
	const double mtr  = config_.maxTravelDistance;

	struct Pt { double x, y; const char *label; };
	const Pt pts[3] = {
		{ 0.0,                       0.0,                  "P0 (front-left)"  },
		{ config_.gridWidth,         0.0,                  "P1 (front-right)" },
		{ config_.gridWidth * 0.5,   config_.gridHeight,   "P2 (back-center)" },
	};

	for (const auto &p : pts) {
		lines.append(QStringLiteral("; --- %1 ---").arg(QString::fromLatin1(p.label)));
		lines.append(QStringLiteral("G0 Z%1").arg(safe, 0, 'f', 3));
		lines.append(QStringLiteral("G0 X%1 Y%2").arg(p.x, 0, 'f', 3).arg(p.y, 0, 'f', 3));
		// Fast approach
		lines.append(QStringLiteral("%1 Z-%2 F%3")
			.arg(config_.probeCommand).arg(mtr, 0, 'f', 3).arg(ff, 0, 'f', 1));
		// Retract
		lines.append(QStringLiteral("G91"));
		lines.append(QStringLiteral("G0 Z%1").arg(ret, 0, 'f', 3));
		lines.append(QStringLiteral("G90"));
		// Slow precision probe
		lines.append(QStringLiteral("%1 Z-%2 F%3")
			.arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
		// Raise to safe Z before moving to next point
		lines.append(QStringLiteral("G0 Z%1").arg(safe, 0, 'f', 3));
	}

	// Return to origin
	lines.append(QStringLiteral("; Return to origin"));
	lines.append(QStringLiteral("G0 X0 Y0"));
	lines.append(QStringLiteral("; Three-point leveling complete — host computes plane from PRB Z values"));
	return lines;
}

} // namespace laserapp
