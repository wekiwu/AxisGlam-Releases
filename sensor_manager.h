// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "sensor_source.h"

#include <QObject>
#include <QSettings>
#include <QVector>
#include <map>
#include <memory>

namespace laserapp {

/// Central registry and lifecycle manager for all distance sensors.
class SensorManager : public QObject {
	Q_OBJECT
public:
	explicit SensorManager(QObject *parent = nullptr);
	~SensorManager() override = default;

	// ── Source management ──────────────────────────────────────────
	void addSource(std::unique_ptr<SensorSource> source);
	void removeSource(const QString &id);
	SensorSource *source(const QString &id) const;
	QVector<SensorSource *> allSources() const;
	int sourceCount() const { return static_cast<int>(sources_.size()); }

	/// The primary (active) sensor used for height mapping.
	SensorSource *primarySensor() const;
	void setPrimarySensorId(const QString &id) { primaryId_ = id; }
	QString primarySensorId() const { return primaryId_; }

	// ── Persistence ────────────────────────────────────────────────
	void saveConfiguration(QSettings &s) const;
	void loadConfiguration(QSettings &s);

signals:
	void sourceAdded(const QString &id);
	void sourceRemoved(const QString &id);
	void readingReady(const QString &id, const laserapp::SensorReading &reading);

private:
	std::map<QString, std::unique_ptr<SensorSource>> sources_;
	QString primaryId_;
};

} // namespace laserapp
