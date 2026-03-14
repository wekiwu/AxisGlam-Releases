// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// vacuum_table_controller.h -- Zone-based vacuum hold-down table controller.
//
// Controls multiple independently-switchable vacuum zones for material
// clamping on CNC routers and laser cutters.  Each zone has a relay pin
// and an optional pressure sensor pin for monitoring hold quality.

#include <QObject>
#include <QString>
#include <QVector>

namespace laserapp {

class AuxiliaryController;

/// Describes one vacuum zone on the table.
struct VacuumZone {
	QString label;           // User-visible name, e.g. "Zone A (left)"
	int relayPin = -1;       // Digital output pin controlling the zone valve
	int pressurePin = -1;    // Analog input pin for pressure sensor (-1 = none)
	bool enabled = false;    // Whether this zone is currently active
	double currentPressure = 0.0; // Last read pressure (arbitrary units)
};

/// Thin convenience wrapper around an AuxiliaryController for zone-based
/// vacuum table control.  Maps high-level operations to the text protocol
/// commands VACUUM ZONE/PUMP/PRESSURE.
class VacuumTableController : public QObject {
	Q_OBJECT
public:
	explicit VacuumTableController(AuxiliaryController *device, QObject *parent = nullptr);

	// Zone configuration
	int zoneCount() const { return zones_.size(); }
	VacuumZone zoneAt(int index) const;
	void setZones(const QVector<VacuumZone> &zones);

	// State queries
	bool isPumpRunning() const { return pumpRunning_; }
	double zonePressure(int index) const;

	// Commands
	bool enableZone(int index);
	bool disableZone(int index);
	bool enableAllZones();
	bool disableAllZones();
	bool startPump();
	bool stopPump();
	bool readPressure(int zoneIndex);

signals:
	void stateChanged();
	void zoneStateChanged(int index, bool enabled);
	void pressureUpdated(int index, double pressure);
	void pressureLow(int index, double pressure);

private:
	AuxiliaryController *device_;
	QVector<VacuumZone> zones_;
	bool pumpRunning_ = false;
};

} // namespace laserapp
