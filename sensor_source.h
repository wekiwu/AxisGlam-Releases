// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>

namespace laserapp {

// ─── Sensor reading ─────────────────────────────────────────────────────────

struct SensorReading {
	double distanceMm = 0.0;     // Measured distance in millimetres
	bool valid = false;           // True if reading is trustworthy
	int signalStrength = 0;       // Sensor-specific quality metric (0-255 typical)
	qint64 timestampMs = 0;       // QDateTime::currentMSecsSinceEpoch()
};

// ─── Source descriptor ──────────────────────────────────────────────────────

struct SensorSourceInfo {
	QString id;                   // Unique persistent ID
	QString displayName;          // Human-readable label
	QString connectionString;     // COM port or MCU channel
	double minRangeMm = 0.0;
	double maxRangeMm = 2000.0;
};

// ─── Abstract sensor source ────────────────────────────────────────────────

class SensorSource : public QObject {
	Q_OBJECT
public:
	enum class State { Disconnected, Connecting, Connected, Error };

	explicit SensorSource(QObject *parent = nullptr) : QObject(parent) {}
	~SensorSource() override = default;

	/// Sensor type tag: "vl53l0x", "vl53l1x", "generic_serial", "mcu_bridge".
	virtual QString sensorType() const = 0;

	/// Descriptor for this source.
	virtual SensorSourceInfo info() const = 0;
	virtual void setInfo(const SensorSourceInfo &info) = 0;

	/// Current connection state.
	virtual State state() const = 0;

	/// Open the connection.  Returns false on immediate failure.
	virtual bool connectSensor() = 0;

	/// Close the connection and release resources.
	virtual void disconnectSensor() = 0;

	/// Most recent reading (may be invalid if none taken yet).
	virtual SensorReading lastReading() const = 0;

	/// Trigger a single measurement.  Result delivered via readingReady().
	virtual bool requestSingleReading() = 0;

	/// Start continuous measurements at the given interval.
	virtual bool startContinuous(int intervalMs = 50) = 0;

	/// Stop continuous measurements.
	virtual void stopContinuous() = 0;

signals:
	void stateChanged(laserapp::SensorSource::State newState);
	void readingReady(const laserapp::SensorReading &reading);
	void errorOccurred(const QString &message);
};

} // namespace laserapp
