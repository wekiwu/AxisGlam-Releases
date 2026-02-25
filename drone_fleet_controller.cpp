#include "pch.h"
#include "drone_fleet_controller.h"
#include "drone_unit.h"
#include "transport_manager.h"

#include <QLineF>
#include <QUuid>
#include <limits>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

DroneFleetController::DroneFleetController(QObject *parent)
	: QObject(parent)
{
}

DroneFleetController::~DroneFleetController()
{
	qDeleteAll(units_);
	units_.clear();
}

// ---------------------------------------------------------------------------
// Unit management
// ---------------------------------------------------------------------------

int DroneFleetController::addUnit(const TransportUnitInfo &config)
{
	auto *unit = new DroneUnit(config, this);
	int index = units_.size();
	units_.append(unit);
	connectUnitSignals(index);

	emit unitsChanged();
	return index;
}

void DroneFleetController::removeUnit(int index)
{
	if (index < 0 || index >= units_.size())
		return;

	auto *unit = units_.takeAt(index);
	unit->disconnectDevice();
	unit->deleteLater();

	emit unitsChanged();
}

DroneUnit *DroneFleetController::unitAt(int index) const
{
	if (index < 0 || index >= units_.size())
		return nullptr;
	return units_.at(index);
}

int DroneFleetController::unitCount() const
{
	return units_.size();
}

// ---------------------------------------------------------------------------
// Batch operations
// ---------------------------------------------------------------------------

void DroneFleetController::connectAll()
{
	for (auto *unit : std::as_const(units_)) {
		if (!unit->isConnected()) {
			QString err;
			if (!unit->connectDevice(&err)) {
				qWarning("DroneFleetController: failed to connect %s: %s",
				         qUtf8Printable(unit->info().name),
				         qUtf8Printable(err));
			}
		}
	}
}

void DroneFleetController::disconnectAll()
{
	for (auto *unit : std::as_const(units_))
		unit->disconnectDevice();
}

// ---------------------------------------------------------------------------
// Finding an available unit
// ---------------------------------------------------------------------------

int DroneFleetController::findAvailableUnit(QPointF nearPosition) const
{
	int bestIdx = -1;
	double bestDist = std::numeric_limits<double>::max();

	for (int i = 0; i < units_.size(); ++i) {
		const auto info = units_.at(i)->info();
		if (info.status != TransportUnitInfo::Status::Idle)
			continue;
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
// Emergency stop
// ---------------------------------------------------------------------------

void DroneFleetController::emergencyStopAll()
{
	for (auto *unit : std::as_const(units_)) {
		if (unit->isConnected())
			unit->emergencyStop();
	}
}

// ---------------------------------------------------------------------------
// Internal signal wiring
// ---------------------------------------------------------------------------

void DroneFleetController::connectUnitSignals(int index)
{
	auto *unit = units_.at(index);

	connect(unit, &DroneUnit::statusChanged, this,
	        [this, index](TransportUnitInfo::Status) {
		        emit unitStatusChanged(index);
	        });

	connect(unit, &DroneUnit::errorOccurred, this,
	        [this, index](const QString &msg) {
		        qWarning("DroneFleetController: unit %d error: %s", index,
		                 qUtf8Printable(msg));
		        emit unitStatusChanged(index);
	        });

	connect(unit, &DroneUnit::connected, this, [this, index]() {
		emit unitStatusChanged(index);
	});

	connect(unit, &DroneUnit::disconnected, this, [this, index]() {
		emit unitStatusChanged(index);
	});

	connect(unit, &DroneUnit::batteryUpdated, this,
	        [this, index](int, double) {
		        emit unitStatusChanged(index);
	        });
}

} // namespace laserapp
