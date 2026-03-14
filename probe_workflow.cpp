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
	case ProbeType::ThreePointLevel:  return generateGridLevel(); // simplified to grid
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
	emit gcodeGenerated(lines);

	// Send commands to controller
	for (const auto &line : lines)
		controller_->sendCommand(line);

	running_ = false;
	return true;
}

void ProbeWorkflow::cancel()
{
	if (!running_) return;
	running_ = false;
	if (controller_)
		controller_->sendCommand(QStringLiteral("M0 ; Probe cancelled"));
	emit failed(QStringLiteral("Probe cancelled by user"));
}

// ---------------------------------------------------------------------------
// Probe G-code generators
// ---------------------------------------------------------------------------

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

	// Set Z zero accounting for touch plate
	if (config_.touchPlateThickness > 0) {
		lines.append(QStringLiteral("G91"));
		lines.append(QStringLiteral("G10 L20 P%1 Z%2")
			.arg(qMax(1, config_.targetWorkOffset))
			.arg(config_.touchPlateThickness, 0, 'f', 3));
		lines.append(QStringLiteral("G90"));
	} else {
		lines.append(QStringLiteral("G10 L20 P%1 Z0")
			.arg(qMax(1, config_.targetWorkOffset)));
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

	// Set tool length offset from contact position
	lines.append(QStringLiteral("G43.1 Z0 ; Set TLO from probe"));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateXEdgeFinder() const
{
	QStringList lines;
	lines.append(QStringLiteral("; X Edge Finder"));

	// Probe in -X direction
	lines.append(QStringLiteral("%1 X-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.edgeApproachDist, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Slow precision
	lines.append(QStringLiteral("%1 X-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));

	// Set X zero
	if (config_.targetWorkOffset > 0)
		lines.append(QStringLiteral("G10 L20 P%1 X0").arg(config_.targetWorkOffset));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateYEdgeFinder() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Y Edge Finder"));

	// Probe in -Y direction
	lines.append(QStringLiteral("%1 Y-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.edgeApproachDist, 0, 'f', 3)
		.arg(config_.seekFeedRate, 0, 'f', 1));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Slow precision
	lines.append(QStringLiteral("%1 Y-%2 F%3")
		.arg(config_.probeCommand)
		.arg(config_.retractDistance + 2.0, 0, 'f', 3)
		.arg(config_.probeFeedRate, 0, 'f', 1));

	// Set Y zero
	if (config_.targetWorkOffset > 0)
		lines.append(QStringLiteral("G10 L20 P%1 Y0").arg(config_.targetWorkOffset));

	// Retract
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y%1").arg(config_.retractDistance, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	return lines;
}

QStringList ProbeWorkflow::generateCornerFinder() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Corner Finder (X then Y)"));

	// Probe X edge first
	lines.append(generateXEdgeFinder());

	// Move up to safe height
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Z%1").arg(config_.edgeSafeHeight, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Then probe Y edge
	lines.append(generateYEdgeFinder());

	return lines;
}

QStringList ProbeWorkflow::generateCenterFinder() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Center Finder (probe +X, -X, +Y, -Y)"));
	const double dist = config_.edgeApproachDist;
	const double ff = config_.seekFeedRate;
	const double sf = config_.probeFeedRate;
	const double ret = config_.retractDistance;

	// Probe +X
	lines.append(QStringLiteral("%1 X%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X-%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));
	lines.append(QStringLiteral("%1 X%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));
	// Store X+ position (firmware-dependent, using #5061)

	// Retract to start
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X-%1").arg(dist, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	// Probe -X
	lines.append(QStringLiteral("%1 X-%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 X%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));
	lines.append(QStringLiteral("%1 X-%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));

	// Move to center X (simplified — real impl needs firmware probe result vars)
	lines.append(QStringLiteral("; Move to computed X center"));

	// Repeat for Y
	lines.append(QStringLiteral("%1 Y%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y-%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));
	lines.append(QStringLiteral("%1 Y%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));

	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y-%1").arg(dist, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));

	lines.append(QStringLiteral("%1 Y-%2 F%3").arg(config_.probeCommand).arg(dist, 0, 'f', 3).arg(ff, 0, 'f', 1));
	lines.append(QStringLiteral("G91"));
	lines.append(QStringLiteral("G0 Y%1").arg(ret, 0, 'f', 3));
	lines.append(QStringLiteral("G90"));
	lines.append(QStringLiteral("%1 Y-%2 F%3").arg(config_.probeCommand).arg(ret + 2.0, 0, 'f', 3).arg(sf, 0, 'f', 1));

	lines.append(QStringLiteral("; Move to computed Y center"));

	return lines;
}

QStringList ProbeWorkflow::generateGridLevel() const
{
	QStringList lines;
	lines.append(QStringLiteral("; Grid Leveling (%1x%2)").arg(config_.gridRows).arg(config_.gridCols));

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

} // namespace laserapp
