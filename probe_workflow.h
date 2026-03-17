// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// probe_workflow.h — CNC probing workflows for tool length, edge finding, etc.
//
// Generates G-code for various probing operations (G38.2/G38.3) and
// manages the state machine for multi-step probing sequences.

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QVector>

namespace laserapp {

class LaserController;

// ---------------------------------------------------------------------------
// Probe type — the kind of probing operation.
// ---------------------------------------------------------------------------
enum class ProbeType {
	ZSurfaceTouch,    // Touch workpiece surface with probe/tool
	ToolLengthOffset, // Probe fixed plate for tool length offset
	XEdgeFinder,      // Find X edge of workpiece
	YEdgeFinder,      // Find Y edge of workpiece
	CornerFinder,     // Find corner (XY) of workpiece
	CenterFinder,     // Find center of hole/boss
	ThreePointLevel,  // 3-point bed leveling
	GridLevel,        // Grid-based bed leveling
};

QString probeTypeToString(ProbeType t);
ProbeType probeTypeFromString(const QString &s);
QString probeTypeDisplayName(ProbeType t);

// ---------------------------------------------------------------------------
// Probe configuration.
// ---------------------------------------------------------------------------
struct ProbeConfig {
	ProbeType type = ProbeType::ZSurfaceTouch;

	// Probing command family (G38.2/G38.3/G38.4/G38.5)
	// Default is G38.2 (toward, error on miss).
	QString probeCommand = QStringLiteral("G38.2");

	// Movement
	double seekFeedRate = 200.0;      // mm/min, initial fast approach
	double probeFeedRate = 50.0;      // mm/min, slow precision probe
	double retractDistance = 2.0;      // mm, retract after first contact
	double maxTravelDistance = 30.0;   // mm, max probe travel before error

	// Z-specific
	double touchPlateThickness = 0.0;  // mm, subtracted from Z result

	// Edge/corner finder
	double edgeApproachDist = 10.0;    // mm, distance to move toward edge
	double edgeSafeHeight = 5.0;       // mm, Z clearance for moving between probes
	// Edge direction sign: +1.0 = positive axis, -1.0 = negative axis
	// For XEdgeFinder: sign on X; for YEdgeFinder: sign on Y; for CornerFinder: applies to both
	double edgeDirectionX = -1.0;      // default: probe toward -X
	double edgeDirectionY = -1.0;      // default: probe toward -Y

	// Grid level
	int gridRows = 3;
	int gridCols = 3;
	double gridWidth = 100.0;          // mm
	double gridHeight = 100.0;         // mm

	// Target work offset (1-6 = G54-G59, 0 = no change)
	int targetWorkOffset = 0;

	QJsonObject toJson() const;
	static ProbeConfig fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// Probe result.
// ---------------------------------------------------------------------------
struct ProbeResult {
	bool success = false;
	double x = 0, y = 0, z = 0;
	QString message;
	QVector<QVector<double>> gridData;  // For grid leveling
};

// ---------------------------------------------------------------------------
// ProbeWorkflow — state machine for multi-step probing sequences.
// ---------------------------------------------------------------------------
class ProbeWorkflow : public QObject {
	Q_OBJECT

public:
	explicit ProbeWorkflow(QObject *parent = nullptr);

	void setController(LaserController *ctrl) { controller_ = ctrl; }
	void setConfig(const ProbeConfig &config) { config_ = config; }
	ProbeConfig config() const { return config_; }

	bool isRunning() const { return running_; }

	// Generate G-code for the configured probe operation (no state machine)
	QStringList generateProbeGcode() const;

	// Start a probe workflow (sends commands via controller)
	bool start(const ProbeConfig &config);
	void cancel();
	// Called by the host (ProbeCompartment) when all expected PRB contacts have
	// been received — clears running_ and emits completed() with the result.
	void markCompleted(double x, double y, double z);

	// Number of [PRB:] responses expected for the given config.
	// Each probe point generates 2 signals (fast approach + slow precision).
	static int expectedPrbCount(const ProbeConfig &config);

signals:
	void started();
	void progress(const QString &step, int current, int total);
	void completed(const laserapp::ProbeResult &result);
	void failed(const QString &message);
	void gcodeGenerated(const QStringList &lines);

private:
	LaserController *controller_ = nullptr;
	ProbeConfig config_;
	bool running_ = false;

	QStringList generateZSurfaceTouch() const;
	QStringList generateToolLengthProbe() const;
	QStringList generateXEdgeFinder() const;
	QStringList generateYEdgeFinder() const;
	QStringList generateCornerFinder() const;
	QStringList generateCenterFinder() const;
	QStringList generateGridLevel() const;
	QStringList generateThreePointLevel() const;
};

} // namespace laserapp
