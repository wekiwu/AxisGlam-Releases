// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fleet_job_router.h"
#include "fleet_manager.h"
#include "production_batch.h"

#include <QUuid>

namespace laserapp {

FleetJobRouter::FleetJobRouter(QObject *parent)
	: QObject(parent)
{
	prodMgr_ = &ProductionManager::instance();
}

void FleetJobRouter::setFleetManager(FleetManager *mgr)
{
	fleet_ = mgr;
}

void FleetJobRouter::setStrategy(RoutingStrategy s)
{
	if (strategy_ == s) return;
	strategy_ = s;
	emit strategyChanged(s);
}

void FleetJobRouter::setPreferredSession(const QString &sessionId)
{
	preferredSessionId_ = sessionId;
}

// ---------------------------------------------------------------------------
// Finding best machine
// ---------------------------------------------------------------------------

QString FleetJobRouter::findBestMachine(MachineCategory requiredCategory) const
{
	if (!fleet_) return {};

	switch (strategy_) {
	case RoutingStrategy::RoundRobin:
		return findRoundRobin(requiredCategory);

	case RoutingStrategy::LeastBusy:
		return findLeastBusy(requiredCategory);

	case RoutingStrategy::Preferred: {
		// Try preferred first
		if (!preferredSessionId_.isEmpty()) {
			auto *s = fleet_->session(preferredSessionId_);
			if (s && s->isConnected() && s->config().category == requiredCategory)
				return preferredSessionId_;
		}
		// Fallback to least busy
		return findLeastBusy(requiredCategory);
	}

	case RoutingStrategy::TypeMatch:
		return findLeastBusy(requiredCategory);
	}

	return {};
}

QString FleetJobRouter::findRoundRobin(MachineCategory cat) const
{
	const auto sessions = fleet_->allSessions();
	if (sessions.isEmpty()) return {};

	// Collect eligible machines
	QVector<MachineSession *> eligible;
	for (auto *s : sessions) {
		if (s->isConnected() && s->config().category == cat)
			eligible.append(s);
	}
	if (eligible.isEmpty()) return {};

	// Advance round-robin index
	roundRobinIndex_ = roundRobinIndex_ % eligible.size();
	auto *chosen = eligible[roundRobinIndex_];
	roundRobinIndex_ = (roundRobinIndex_ + 1) % eligible.size();
	return chosen->id();
}

QString FleetJobRouter::findLeastBusy(MachineCategory cat) const
{
	const auto sessions = fleet_->allSessions();
	if (sessions.isEmpty()) return {};

	QString bestId;
	int bestQueueLen = INT_MAX;

	for (auto *s : sessions) {
		if (!s->isConnected()) continue;
		if (s->config().category != cat) continue;

		const int qLen = s->queueLength();
		if (qLen < bestQueueLen) {
			bestQueueLen = qLen;
			bestId = s->id();
		}
	}

	return bestId;
}

// ---------------------------------------------------------------------------
// Routing
// ---------------------------------------------------------------------------

QString FleetJobRouter::routeJob(const QueuedJob &job,
                                  MachineCategory requiredCategory,
                                  const QString &preferredId)
{
	if (!fleet_) {
		emit routingFailed(QStringLiteral("No fleet manager configured"));
		return {};
	}

	// If a preference is given, try it first
	if (!preferredId.isEmpty()) {
		auto *s = fleet_->session(preferredId);
		if (s && s->isConnected() && s->config().category == requiredCategory) {
			s->enqueueJob(job);
			emit jobRouted(preferredId, job.id);
			return preferredId;
		}
	}

	const QString targetId = findBestMachine(requiredCategory);
	if (targetId.isEmpty()) {
		emit routingFailed(QStringLiteral("No available machine for category"));
		return {};
	}

	auto *target = fleet_->session(targetId);
	if (!target) {
		emit routingFailed(QStringLiteral("Session disappeared during routing"));
		return {};
	}

	target->enqueueJob(job);
	emit jobRouted(targetId, job.id);
	return targetId;
}

int FleetJobRouter::routeBatch(const QString &batchId,
                                const QString &gcode,
                                MachineCategory requiredCategory)
{
	if (!fleet_ || !prodMgr_) return 0;

	auto *batch = prodMgr_->batch(batchId);
	if (!batch) return 0;

	int routed = 0;
	for (auto &part : batch->parts) {
		if (part.status != PartStatus::Pending) continue;

		QueuedJob job;
		job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		job.name = QStringLiteral("%1 #%2").arg(batch->name).arg(part.sequenceNumber);
		job.gcode = gcode;
		job.totalLines = gcode.count(QLatin1Char('\n')) + 1;

		const QString targetId = findBestMachine(requiredCategory);
		if (targetId.isEmpty()) break;

		auto *target = fleet_->session(targetId);
		if (!target) break;

		part.jobId = job.id;
		part.machineSessionId = targetId;
		target->enqueueJob(job);
		routed++;
	}

	if (routed > 0)
		emit batchDistributed(batchId, routed);

	return routed;
}

// ---------------------------------------------------------------------------
// Utilisation
// ---------------------------------------------------------------------------

QVector<MachineUtilization> FleetJobRouter::utilization(MachineCategory filter,
                                                         bool allCategories) const
{
	QVector<MachineUtilization> result;
	if (!fleet_) return result;

	const auto sessions = fleet_->allSessions();
	for (auto *s : sessions) {
		if (!allCategories && s->config().category != filter)
			continue;

		MachineUtilization u;
		u.sessionId = s->id();
		u.label = s->label();
		u.category = s->config().category;
		u.queueDepth = s->queueLength();
		u.connected = s->isConnected();
		u.busy = s->isQueueRunning();
		result.append(u);
	}

	return result;
}

} // namespace laserapp
