// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// fleet_job_router.h — Fleet-wide job routing engine.
//
// Routes jobs to the best available machine using configurable strategies:
// round-robin, least-busy, preferred, or type-match.  Also distributes
// production batches across compatible machines.

#include <QObject>
#include <QString>
#include <QVector>

#include "machine_category.h"
#include "machine_session.h"

namespace laserapp {

class FleetManager;
class ProductionManager;

// ---------------------------------------------------------------------------
// Routing strategy
// ---------------------------------------------------------------------------

enum class RoutingStrategy {
	RoundRobin,     // Cycle through machines sequentially
	LeastBusy,      // Pick the machine with the shortest queue
	Preferred,      // Use a preferred machine, fallback to LeastBusy
	TypeMatch,      // Match on MachineCategory + capabilities
};

// ---------------------------------------------------------------------------
// Machine utilisation snapshot
// ---------------------------------------------------------------------------

struct MachineUtilization {
	QString sessionId;
	QString label;
	MachineCategory category = MachineCategory::LaserEngraver;
	int queueDepth = 0;
	bool connected = false;
	bool busy = false;
};

// ---------------------------------------------------------------------------
// FleetJobRouter
// ---------------------------------------------------------------------------

class FleetJobRouter : public QObject {
	Q_OBJECT
public:
	explicit FleetJobRouter(QObject *parent = nullptr);

	void setFleetManager(FleetManager *mgr);

	// Strategy
	RoutingStrategy strategy() const { return strategy_; }
	void setStrategy(RoutingStrategy s);
	void setPreferredSession(const QString &sessionId);

	/// Find the best machine for the given constraints.
	/// Returns an empty string if no suitable machine is available.
	QString findBestMachine(MachineCategory requiredCategory = MachineCategory::LaserEngraver) const;

	/// Enqueue a job on the best available machine.
	/// Returns the session ID the job was sent to, or empty on failure.
	QString routeJob(const QueuedJob &job,
	                 MachineCategory requiredCategory = MachineCategory::LaserEngraver,
	                 const QString &preferredId = {});

	/// Distribute a production batch across compatible machines.
	/// Returns the number of parts successfully enqueued.
	int routeBatch(const QString &batchId,
	               const QString &gcode,
	               MachineCategory requiredCategory = MachineCategory::LaserEngraver);

	/// Get utilisation snapshots for all machines (optionally filtered).
	QVector<MachineUtilization> utilization(MachineCategory filter = MachineCategory::LaserEngraver,
	                                        bool allCategories = true) const;

signals:
	void jobRouted(const QString &sessionId, const QString &jobId);
	void batchDistributed(const QString &batchId, int partsRouted);
	void strategyChanged(RoutingStrategy newStrategy);
	void routingFailed(const QString &reason);

private:
	QString findRoundRobin(MachineCategory cat) const;
	QString findLeastBusy(MachineCategory cat) const;

	FleetManager *fleet_ = nullptr;
	ProductionManager *prodMgr_ = nullptr;
	RoutingStrategy strategy_ = RoutingStrategy::LeastBusy;
	QString preferredSessionId_;
	mutable int roundRobinIndex_ = 0;
};

} // namespace laserapp
