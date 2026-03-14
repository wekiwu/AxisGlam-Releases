// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "vacuum_table_controller.h"
#include "auxiliary_controller.h"

namespace laserapp {

VacuumTableController::VacuumTableController(AuxiliaryController *device, QObject *parent)
	: QObject(parent)
	, device_(device) {}

VacuumZone VacuumTableController::zoneAt(int index) const
{
	if (index < 0 || index >= zones_.size())
		return {};
	return zones_[index];
}

void VacuumTableController::setZones(const QVector<VacuumZone> &zones)
{
	zones_ = zones;
	emit stateChanged();
}

double VacuumTableController::zonePressure(int index) const
{
	if (index < 0 || index >= zones_.size())
		return 0.0;
	return zones_[index].currentPressure;
}

bool VacuumTableController::enableZone(int index)
{
	if (!device_ || !device_->isConnected()) return false;
	if (index < 0 || index >= zones_.size()) return false;
	const QString resp = device_->sendCommand(
		QStringLiteral("VACUUM ZONE %1 ON").arg(index));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		zones_[index].enabled = true;
		emit zoneStateChanged(index, true);
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::disableZone(int index)
{
	if (!device_ || !device_->isConnected()) return false;
	if (index < 0 || index >= zones_.size()) return false;
	const QString resp = device_->sendCommand(
		QStringLiteral("VACUUM ZONE %1 OFF").arg(index));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		zones_[index].enabled = false;
		emit zoneStateChanged(index, false);
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::enableAllZones()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("VACUUM ZONE ALL ON"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		for (int i = 0; i < zones_.size(); ++i) {
			zones_[i].enabled = true;
			emit zoneStateChanged(i, true);
		}
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::disableAllZones()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("VACUUM ZONE ALL OFF"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		for (int i = 0; i < zones_.size(); ++i) {
			zones_[i].enabled = false;
			emit zoneStateChanged(i, false);
		}
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::startPump()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("VACUUM PUMP ON"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		pumpRunning_ = true;
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::stopPump()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("VACUUM PUMP OFF"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		pumpRunning_ = false;
		emit stateChanged();
		return true;
	}
	return false;
}

bool VacuumTableController::readPressure(int zoneIndex)
{
	if (!device_ || !device_->isConnected()) return false;
	if (zoneIndex < 0 || zoneIndex >= zones_.size()) return false;

	const int pin = zones_[zoneIndex].pressurePin;
	if (pin < 0) return false;

	const int rawValue = device_->analogRead(pin);
	const double pressure = rawValue / 1023.0 * 100.0; // Normalize to 0-100%
	zones_[zoneIndex].currentPressure = pressure;
	emit pressureUpdated(zoneIndex, pressure);

	if (pressure < 20.0 && zones_[zoneIndex].enabled)
		emit pressureLow(zoneIndex, pressure);

	return true;
}

} // namespace laserapp
