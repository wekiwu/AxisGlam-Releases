// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "robot_fleet_controller.h"
#include "robot_unit.h"
#include "transport_manager.h"

#include <QLineF>
#include <QUuid>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

RobotFleetController::RobotFleetController(QObject *parent)
	: QObject(parent)
{
}

RobotFleetController::~RobotFleetController()
{
	qDeleteAll(units_);
	units_.clear();
}

// ---------------------------------------------------------------------------
// Unit management
// ---------------------------------------------------------------------------

int RobotFleetController::addUnit(const TransportUnitInfo &config)
{
	auto *unit = new RobotUnit(config, this);
	int index = units_.size();
	units_.append(unit);
	connectUnitSignals(index);

	emit unitsChanged();
	return index;
}

void RobotFleetController::removeUnit(int index)
{
	if (index < 0 || index >= units_.size())
		return;

	auto *unit = units_.takeAt(index);
	unit->disconnectDevice();
	unit->deleteLater();

	emit unitsChanged();
}

RobotUnit *RobotFleetController::unitAt(int index) const
{
	if (index < 0 || index >= units_.size())
		return nullptr;
	return units_.at(index);
}

int RobotFleetController::unitCount() const
{
	return units_.size();
}

// ---------------------------------------------------------------------------
// Batch operations
// ---------------------------------------------------------------------------

void RobotFleetController::connectAll()
{
	for (auto *unit : std::as_const(units_)) {
		if (!unit->isConnected()) {
			QString err;
			if (!unit->connectDevice(&err)) {
				qWarning("RobotFleetController: failed to connect %s: %s",
				         qUtf8Printable(unit->info().name),
				         qUtf8Printable(err));
			}
		}
	}
}

void RobotFleetController::disconnectAll()
{
	for (auto *unit : std::as_const(units_))
		unit->disconnectDevice();
}

// ---------------------------------------------------------------------------
// Finding an available unit
// ---------------------------------------------------------------------------

int RobotFleetController::findAvailableUnit(QPointF nearPosition) const
{
	int bestIdx = -1;
	double bestDist = std::numeric_limits<double>::max();

	for (int i = 0; i < units_.size(); ++i) {
		const auto &info = units_.at(i)->info();
		if (info.status != TransportUnitInfo::Status::Idle)
			continue;
		// Reject units with critically low battery.
		if (info.batteryPercent != -1 && info.batteryPercent <= 20)
			continue;

		double dist = QLineF(nearPosition, info.position).length();
		if (dist < bestDist) {
			bestDist = dist;
			bestIdx = i;
		}
	}

	return bestIdx;
}

// ---------------------------------------------------------------------------
// Internal signal wiring
// ---------------------------------------------------------------------------

void RobotFleetController::connectUnitSignals(int index)
{
	auto *unit = units_.at(index);

	connect(unit, &RobotUnit::statusChanged, this,
	        [this, unit](TransportUnitInfo::Status) {
		        int idx = units_.indexOf(unit);
		        if (idx >= 0)
			        emit unitStatusChanged(idx);
	        });

	connect(unit, &RobotUnit::errorOccurred, this,
	        [this, unit](const QString &msg) {
		        int idx = units_.indexOf(unit);
		        if (idx >= 0) {
			        qWarning("RobotFleetController: unit %d error: %s", idx,
			                 qUtf8Printable(msg));
			        emit unitStatusChanged(idx);
		        }
	        });

	connect(unit, &RobotUnit::connected, this, [this, unit]() {
		int idx = units_.indexOf(unit);
		if (idx >= 0)
			emit unitStatusChanged(idx);
	});

	connect(unit, &RobotUnit::disconnected, this, [this, unit]() {
		int idx = units_.indexOf(unit);
		if (idx >= 0)
			emit unitStatusChanged(idx);
	});
}

} // namespace laserapp
