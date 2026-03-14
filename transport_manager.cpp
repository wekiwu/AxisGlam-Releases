// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "transport_manager.h"
#include "ai_task_planner.h"
#include "drone_fleet_controller.h"
#include "drone_unit.h"
#include "facility_graph.h"
#include "robot_fleet_controller.h"
#include "robot_unit.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QSettings>
#include <QTimer>
#include <QUuid>

namespace laserapp {

// ---------------------------------------------------------------------------
// Singleton
// ---------------------------------------------------------------------------

TransportManager &TransportManager::instance()
{
	static TransportManager s_instance;
	return s_instance;
}

TransportManager::TransportManager(QObject *parent)
	: QObject(parent)
	, robotFleet_(new RobotFleetController(this))
	, droneFleet_(new DroneFleetController(this))
	, facilityGraph_(new FacilityGraph(this))
	, planner_(new AITaskPlanner(this, this))
{
	// Connect robot fleet status relay.
	connect(robotFleet_, &RobotFleetController::unitStatusChanged, this,
	        [this](int index) {
		        auto *unit = robotFleet_->unitAt(index);
		        if (!unit)
			        return;
		        const auto &ui = unit->info();
		        emit unitStatusChanged(ui.id, ui.status);
	        });

	// Connect drone fleet status relay.
	connect(droneFleet_, &DroneFleetController::unitStatusChanged, this,
	        [this](int index) {
		        auto *unit = droneFleet_->unitAt(index);
		        if (!unit)
			        return;
		        const auto &ui = unit->info();
		        emit unitStatusChanged(ui.id, ui.status);
	        });

	// Wire position tracking whenever fleet composition changes.
	auto wireRobotPositions = [this]() {
		for (int i = 0; i < robotFleet_->unitCount(); ++i) {
			auto *unit = robotFleet_->unitAt(i);
			if (!unit) continue;
			connect(unit, &RobotUnit::positionUpdated, this,
			        [this, id = unit->info().id](QPointF pos, double heading) {
				        onUnitPositionUpdated(id, pos, heading);
			        }, Qt::UniqueConnection);
		}
	};
	auto wireDronePositions = [this]() {
		for (int i = 0; i < droneFleet_->unitCount(); ++i) {
			auto *unit = droneFleet_->unitAt(i);
			if (!unit) continue;
			connect(unit, &DroneUnit::positionUpdated, this,
			        [this, id = unit->info().id](QPointF pos, double, double heading) {
				        onUnitPositionUpdated(id, pos, heading);
			        }, Qt::UniqueConnection);
		}
	};
	connect(robotFleet_, &RobotFleetController::unitsChanged, this, wireRobotPositions);
	connect(droneFleet_, &DroneFleetController::unitsChanged, this, wireDronePositions);
}

TransportManager::~TransportManager() = default;

// ---------------------------------------------------------------------------
// Task dispatch
// ---------------------------------------------------------------------------

QString TransportManager::dispatch(const TransportTask &task)
{
	TransportTask t = task;

	// Assign a UUID if not already set.
	if (t.id.isEmpty())
		t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	if (t.createdAt.isNull())
		t.createdAt = QDateTime::currentDateTime();

	// --- Safety checks -----------------------------------------------------

	// Battery check — refuse dispatch if assigned unit battery ≤ 20%.
	if (!t.assignedUnitId.isEmpty()) {
		for (int i = 0; i < robotFleet_->unitCount(); ++i) {
			auto *unit = robotFleet_->unitAt(i);
			if (unit && unit->info().id == t.assignedUnitId) {
				int bat = unit->info().batteryPercent;
				if (bat != -1 && bat <= 20) {
					t.status = TransportTask::Status::Failed;
					t.failureReason = QStringLiteral("Battery too low (%1%)")
					                      .arg(bat);
					history_.append(t);
					return t.id;
				}
				break;
			}
		}
		// Also check drone fleet for battery
		for (int i = 0; i < droneFleet_->unitCount(); ++i) {
			auto *unit = droneFleet_->unitAt(i);
			if (unit && unit->info().id == t.assignedUnitId) {
				int bat = unit->info().batteryPercent;
				if (bat != -1 && bat <= 20) {
					t.status = TransportTask::Status::Failed;
					t.failureReason = QStringLiteral("Battery too low (%1%)").arg(bat);
					history_.append(t);
					return t.id;
				}
				break;
			}
		}
	}

	// --- Auto-assign if no unit specified ----------------------------------

	if (t.assignedUnitId.isEmpty()) {
		QPointF sourcePos;
		if (facilityGraph_ && !t.sourceStationId.isEmpty()) {
			auto src = facilityGraph_->station(t.sourceStationId);
			if (!src.id.isEmpty())
				sourcePos = src.position;
		}
		int idx = findAvailableRobot(sourcePos);
		if (idx >= 0) {
			t.assignedUnitId = robotFleet_->unitAt(idx)->info().id;
		} else {
			// Try drone fleet as fallback
			int droneIdx = findAvailableDrone(sourcePos);
			if (droneIdx >= 0) {
				t.assignedUnitId = droneFleet_->unitAt(droneIdx)->info().id;
			} else {
				t.status = TransportTask::Status::Failed;
				t.failureReason = QStringLiteral("No available transport unit");
				history_.append(t);
				return t.id;
			}
		}
	}

	t.status = TransportTask::Status::EnRoute_Pickup;
	tasks_.append(t);

	emit taskDispatched(t);
	emit taskProgress(t.id, t.status);

	// Instruct the assigned unit to navigate to the source station.
	QPointF sourceCoords;
	if (facilityGraph_ && !t.sourceStationId.isEmpty()) {
		auto src = facilityGraph_->station(t.sourceStationId);
		if (!src.id.isEmpty())
			sourceCoords = src.position;
	}

	// Try to find and dispatch from robot fleet
	bool unitFound = false;
	for (int i = 0; i < robotFleet_->unitCount(); ++i) {
		auto *unit = robotFleet_->unitAt(i);
		if (unit && unit->info().id == t.assignedUnitId) {
			QVector<QMetaObject::Connection> conns;
			conns.append(connect(unit, &RobotUnit::arrived, this,
			                     [this, taskId = t.id]() { onUnitArrived(taskId); }));
			conns.append(connect(unit, &RobotUnit::loaded, this,
			                     [this, taskId = t.id]() { onUnitLoaded(taskId); }));
			conns.append(connect(unit, &RobotUnit::unloaded, this,
			                     [this, taskId = t.id]() { onUnitUnloaded(taskId); }));
			taskConnections_[t.id] = conns;

			auto *timer = new QTimer(this);
			timer->setSingleShot(true);
			connect(timer, &QTimer::timeout, this,
			        [this, taskId = t.id]() { onTaskTimeout(taskId); });
			taskTimeouts_[t.id] = timer;
			timer->start(kTaskTimeoutMs);

			unit->navigateTo(sourceCoords);
			unitFound = true;
			break;
		}
	}
	// If not found in robots, try drone fleet
	if (!unitFound) {
		for (int i = 0; i < droneFleet_->unitCount(); ++i) {
			auto *unit = droneFleet_->unitAt(i);
			if (unit && unit->info().id == t.assignedUnitId) {
				QVector<QMetaObject::Connection> conns;
				conns.append(connect(unit, &DroneUnit::arrivedAtTarget, this,
				                     [this, taskId = t.id]() { onUnitArrived(taskId); }));
				// Drones don't have loaded/unloaded — we auto-advance on arrival
				taskConnections_[t.id] = conns;

				auto *timer = new QTimer(this);
				timer->setSingleShot(true);
				connect(timer, &QTimer::timeout, this,
				        [this, taskId = t.id]() { onTaskTimeout(taskId); });
				taskTimeouts_[t.id] = timer;
				timer->start(kTaskTimeoutMs);

				unit->navigateTo(sourceCoords, 2.0);
				unitFound = true;
				break;
			}
		}
	}

	return t.id;
}

// ---------------------------------------------------------------------------
// Cancel
// ---------------------------------------------------------------------------

void TransportManager::cancelTask(const QString &taskId)
{
	TransportTask *t = findTask(taskId);
	if (!t)
		return;

	// Tell the assigned unit to stop.
	for (int i = 0; i < robotFleet_->unitCount(); ++i) {
		auto *unit = robotFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->stop();
			break;
		}
	}
	for (int i = 0; i < droneFleet_->unitCount(); ++i) {
		auto *unit = droneFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->emergencyStop();
			break;
		}
	}

	t->status = TransportTask::Status::Cancelled;
	t->completedAt = QDateTime::currentDateTime();

	cleanupTaskConnections(taskId);

	TransportTask finished = *t;
	tasks_.removeAll(*t);
	history_.append(finished);

	emit taskProgress(finished.id, finished.status);
	emit taskCompleted(finished.id, false);
}

void TransportManager::cancelAll()
{
	// Collect IDs first to avoid mutating while iterating.
	QStringList ids;
	ids.reserve(tasks_.size());
	for (const auto &t : std::as_const(tasks_))
		ids << t.id;

	for (const auto &id : std::as_const(ids))
		cancelTask(id);
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

QVector<TransportTask> TransportManager::activeTasks() const
{
	return tasks_;
}

QVector<TransportTask> TransportManager::taskHistory() const
{
	return history_;
}

// ---------------------------------------------------------------------------
// AI Planner toggle
// ---------------------------------------------------------------------------

void TransportManager::setAIPlannerEnabled(bool enabled)
{
	aiPlannerEnabled_ = enabled;
}

bool TransportManager::isAIPlannerEnabled() const
{
	return aiPlannerEnabled_;
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

void TransportManager::saveSettings(QSettings &s) const
{
	s.beginGroup(QStringLiteral("TransportManager"));
	s.setValue(QStringLiteral("aiPlannerEnabled"), aiPlannerEnabled_);

	// Save fleet unit configs.
	s.beginWriteArray(QStringLiteral("RobotUnits"));
	for (int i = 0; i < robotFleet_->unitCount(); ++i) {
		s.setArrayIndex(i);
		const auto &info = robotFleet_->unitAt(i)->info();
		s.setValue(QStringLiteral("id"), info.id);
		s.setValue(QStringLiteral("name"), info.name);
		s.setValue(QStringLiteral("connectionType"), info.connectionType);
		s.setValue(QStringLiteral("address"), info.address);
		s.setValue(QStringLiteral("baudRate"), info.baudRate);
		s.setValue(QStringLiteral("maxPayloadKg"), info.maxPayloadKg);
		s.setValue(QStringLiteral("maxSpeedMps"), info.maxSpeedMps);
	}
	s.endArray();

	// Save drone unit configs.
	s.beginWriteArray(QStringLiteral("DroneUnits"));
	for (int i = 0; i < droneFleet_->unitCount(); ++i) {
		s.setArrayIndex(i);
		const auto info = droneFleet_->unitAt(i)->info();
		s.setValue(QStringLiteral("id"), info.id);
		s.setValue(QStringLiteral("name"), info.name);
		s.setValue(QStringLiteral("connectionType"), info.connectionType);
		s.setValue(QStringLiteral("address"), info.address);
		s.setValue(QStringLiteral("maxPayloadKg"), info.maxPayloadKg);
		s.setValue(QStringLiteral("maxSpeedMps"), info.maxSpeedMps);
		s.setValue(QStringLiteral("maxAltitudeM"), info.maxAltitudeM);
	}
	s.endArray();

	// Save facility graph.
	if (facilityGraph_) {
		QJsonDocument doc(facilityGraph_->toJson());
		s.setValue(QStringLiteral("FacilityGraph"),
		           QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
	}

	// Save task history (last 100 entries).
	int histCount = qMin(history_.size(), 100);
	s.beginWriteArray(QStringLiteral("TaskHistory"), histCount);
	for (int i = 0; i < histCount; ++i) {
		s.setArrayIndex(i);
		const auto &t = history_[history_.size() - histCount + i];
		s.setValue(QStringLiteral("id"), t.id);
		s.setValue(QStringLiteral("source"), t.sourceStationId);
		s.setValue(QStringLiteral("dest"), t.destStationId);
		s.setValue(QStringLiteral("unit"), t.assignedUnitId);
		s.setValue(QStringLiteral("status"), static_cast<int>(t.status));
		s.setValue(QStringLiteral("created"), t.createdAt);
		s.setValue(QStringLiteral("completed"), t.completedAt);
		s.setValue(QStringLiteral("failure"), t.failureReason);
		s.setValue(QStringLiteral("distance"), t.distanceTraveled);
		s.setValue(QStringLiteral("durationMs"), t.durationMs);
	}
	s.endArray();

	s.endGroup();
}

void TransportManager::loadSettings(QSettings &s)
{
	s.beginGroup(QStringLiteral("TransportManager"));
	aiPlannerEnabled_ = s.value(QStringLiteral("aiPlannerEnabled"), false).toBool();

	// Load fleet unit configs.
	int unitCount = s.beginReadArray(QStringLiteral("RobotUnits"));
	for (int i = 0; i < unitCount; ++i) {
		s.setArrayIndex(i);
		TransportUnitInfo info;
		info.id = s.value(QStringLiteral("id")).toString();
		info.name = s.value(QStringLiteral("name")).toString();
		info.type = TransportUnitInfo::Type::WheeledRobot;
		info.connectionType = s.value(QStringLiteral("connectionType")).toString();
		info.address = s.value(QStringLiteral("address")).toString();
		info.baudRate = s.value(QStringLiteral("baudRate"), 115200).toInt();
		info.maxPayloadKg = s.value(QStringLiteral("maxPayloadKg"), 5.0).toDouble();
		info.maxSpeedMps = s.value(QStringLiteral("maxSpeedMps"), 1.0).toDouble();
		robotFleet_->addUnit(info);
	}
	s.endArray();

	// Load drone unit configs.
	int droneCount = s.beginReadArray(QStringLiteral("DroneUnits"));
	for (int i = 0; i < droneCount; ++i) {
		s.setArrayIndex(i);
		TransportUnitInfo info;
		info.id = s.value(QStringLiteral("id")).toString();
		info.name = s.value(QStringLiteral("name")).toString();
		info.type = TransportUnitInfo::Type::Drone;
		info.connectionType = s.value(QStringLiteral("connectionType")).toString();
		info.address = s.value(QStringLiteral("address")).toString();
		info.maxPayloadKg = s.value(QStringLiteral("maxPayloadKg"), 2.0).toDouble();
		info.maxSpeedMps = s.value(QStringLiteral("maxSpeedMps"), 5.0).toDouble();
		info.maxAltitudeM = s.value(QStringLiteral("maxAltitudeM"), 3.0).toDouble();
		droneFleet_->addUnit(info);
	}
	s.endArray();

	// Load facility graph.
	QString graphJson = s.value(QStringLiteral("FacilityGraph")).toString();
	if (!graphJson.isEmpty() && facilityGraph_) {
		QJsonDocument doc = QJsonDocument::fromJson(graphJson.toUtf8());
		if (doc.isObject())
			facilityGraph_->loadFromJson(doc.object());
	}

	// Load task history.
	int histCount = s.beginReadArray(QStringLiteral("TaskHistory"));
	history_.reserve(histCount);
	for (int i = 0; i < histCount; ++i) {
		s.setArrayIndex(i);
		TransportTask t;
		t.id = s.value(QStringLiteral("id")).toString();
		t.sourceStationId = s.value(QStringLiteral("source")).toString();
		t.destStationId = s.value(QStringLiteral("dest")).toString();
		t.assignedUnitId = s.value(QStringLiteral("unit")).toString();
		t.status = static_cast<TransportTask::Status>(
		    s.value(QStringLiteral("status"), 0).toInt());
		t.createdAt = s.value(QStringLiteral("created")).toDateTime();
		t.completedAt = s.value(QStringLiteral("completed")).toDateTime();
		t.failureReason = s.value(QStringLiteral("failure")).toString();
		t.distanceTraveled = s.value(QStringLiteral("distance"), 0.0).toDouble();
		t.durationMs = s.value(QStringLiteral("durationMs"), 0).toLongLong();
		history_.append(t);
	}
	s.endArray();

	s.endGroup();
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

void TransportManager::onUnitPositionUpdated(const QString &unitId,
                                             QPointF pos, double heading)
{
	Q_UNUSED(heading)
	// Accumulate distance for active tasks assigned to this unit.
	QPointF prev = lastUnitPositions_.value(unitId);
	if (!prev.isNull() && prev != pos) {
		double segmentDist = QLineF(prev, pos).length();
		for (auto &t : tasks_) {
			if (t.assignedUnitId == unitId)
				t.distanceTraveled += segmentDist;
		}
	}
	lastUnitPositions_[unitId] = pos;
}

void TransportManager::onTaskStateChanged(const QString &taskId,
                                          TransportTask::Status newStatus)
{
	TransportTask *t = findTask(taskId);
	if (!t)
		return;

	t->status = newStatus;
	emit taskProgress(taskId, newStatus);

	if (newStatus == TransportTask::Status::Completed ||
	    newStatus == TransportTask::Status::Failed) {
		t->completedAt = QDateTime::currentDateTime();
		if (!t->createdAt.isNull())
			t->durationMs = t->createdAt.msecsTo(t->completedAt);

		cleanupTaskConnections(taskId);

		TransportTask finished = *t;
		tasks_.removeAll(*t);
		history_.append(finished);

		emit taskCompleted(taskId,
		                   newStatus == TransportTask::Status::Completed);
	}
}

TransportTask *TransportManager::findTask(const QString &taskId)
{
	for (auto &t : tasks_) {
		if (t.id == taskId)
			return &t;
	}
	return nullptr;
}

int TransportManager::findAvailableRobot(QPointF nearPos) const
{
	return robotFleet_->findAvailableUnit(nearPos);
}

int TransportManager::findAvailableDrone(QPointF nearPos) const
{
	return droneFleet_->findAvailableUnit(nearPos);
}

// ---------------------------------------------------------------------------
// Internal callbacks wired during dispatch()
// ---------------------------------------------------------------------------

void TransportManager::onUnitArrived(const QString &taskId)
{
	TransportTask *t = findTask(taskId);
	if (!t)
		return;

	switch (t->status) {
	case TransportTask::Status::Dispatched:
	case TransportTask::Status::EnRoute_Pickup:
		// Arrived at source — begin loading.
		onTaskStateChanged(taskId, TransportTask::Status::Loading);
		// Tell unit to pick up.
		for (int i = 0; i < robotFleet_->unitCount(); ++i) {
			auto *unit = robotFleet_->unitAt(i);
			if (unit && unit->info().id == t->assignedUnitId) {
				unit->pickup();
				break;
			}
		}
		// For drones, auto-advance through loading since they don't have physical pickup
		for (int i = 0; i < droneFleet_->unitCount(); ++i) {
			auto *unit = droneFleet_->unitAt(i);
			if (unit && unit->info().id == t->assignedUnitId) {
				// Drone skips physical loading — immediately navigate to dest
				onUnitLoaded(taskId);
				return;
			}
		}
		break;

	case TransportTask::Status::EnRoute_Delivery:
		// Arrived at destination — begin unloading.
		onTaskStateChanged(taskId, TransportTask::Status::Unloading);
		for (int i = 0; i < robotFleet_->unitCount(); ++i) {
			auto *unit = robotFleet_->unitAt(i);
			if (unit && unit->info().id == t->assignedUnitId) {
				unit->dropoff();
				break;
			}
		}
		for (int i = 0; i < droneFleet_->unitCount(); ++i) {
			auto *unit = droneFleet_->unitAt(i);
			if (unit && unit->info().id == t->assignedUnitId) {
				unit->land();
				onUnitUnloaded(taskId);
				return;
			}
		}
		break;

	default:
		break;
	}
}

void TransportManager::onUnitLoaded(const QString &taskId)
{
	TransportTask *t = findTask(taskId);
	if (!t)
		return;

	// Loading complete — navigate to destination.
	onTaskStateChanged(taskId, TransportTask::Status::EnRoute_Delivery);

	// Resolve destination station coordinates from FacilityGraph.
	QPointF destCoords;
	if (facilityGraph_ && !t->destStationId.isEmpty()) {
		auto dst = facilityGraph_->station(t->destStationId);
		if (!dst.id.isEmpty())
			destCoords = dst.position;
	}

	for (int i = 0; i < robotFleet_->unitCount(); ++i) {
		auto *unit = robotFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->navigateTo(destCoords);
			break;
		}
	}
	for (int i = 0; i < droneFleet_->unitCount(); ++i) {
		auto *unit = droneFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->navigateTo(destCoords, 2.0);
			break;
		}
	}
}

void TransportManager::onUnitUnloaded(const QString &taskId)
{
	// Unloading complete — task finished successfully.
	onTaskStateChanged(taskId, TransportTask::Status::Completed);
}

// ---------------------------------------------------------------------------
// Comparison operator for QVector::removeAll
// ---------------------------------------------------------------------------

void TransportManager::cleanupTaskConnections(const QString &taskId)
{
	// Disconnect all per-task signal connections.
	auto conns = taskConnections_.take(taskId);
	for (auto &c : conns)
		QObject::disconnect(c);

	// Stop and delete the timeout timer.
	if (auto *timer = taskTimeouts_.take(taskId)) {
		timer->stop();
		timer->deleteLater();
	}
}

void TransportManager::onTaskTimeout(const QString &taskId)
{
	TransportTask *t = findTask(taskId);
	if (!t)
		return;

	t->failureReason = QStringLiteral("Task timed out after %1 seconds")
	                       .arg(kTaskTimeoutMs / 1000);

	// Stop the assigned unit.
	for (int i = 0; i < robotFleet_->unitCount(); ++i) {
		auto *unit = robotFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->stop();
			break;
		}
	}
	for (int i = 0; i < droneFleet_->unitCount(); ++i) {
		auto *unit = droneFleet_->unitAt(i);
		if (unit && unit->info().id == t->assignedUnitId) {
			unit->emergencyStop();
			break;
		}
	}

	onTaskStateChanged(taskId, TransportTask::Status::Failed);
}

} // namespace laserapp
