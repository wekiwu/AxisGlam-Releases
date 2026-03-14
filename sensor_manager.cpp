// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sensor_manager.h"
#include "serial_tof_sensor.h"
#include "mcu_bridge_sensor.h"

namespace laserapp {

SensorManager::SensorManager(QObject *parent) : QObject(parent) {}

// ─── Source management ──────────────────────────────────────────────────────

void SensorManager::addSource(std::unique_ptr<SensorSource> source) {
	const QString id = source->info().id;
	if (id.isEmpty() || sources_.count(id)) return;

	SensorSource *raw = source.get();
	connect(raw, &SensorSource::readingReady, this,
			[this, id](const SensorReading &r) { emit readingReady(id, r); });

	// Auto-set primary if this is the first sensor
	if (primaryId_.isEmpty()) primaryId_ = id;

	sources_.emplace(id, std::move(source));
	emit sourceAdded(id);
}

void SensorManager::removeSource(const QString &id) {
	auto it = sources_.find(id);
	if (it == sources_.end()) return;

	it->second->disconnectSensor();
	sources_.erase(it);

	if (primaryId_ == id) {
		primaryId_ = sources_.empty() ? QString() : sources_.begin()->first;
	}
	emit sourceRemoved(id);
}

SensorSource *SensorManager::source(const QString &id) const {
	auto it = sources_.find(id);
	return (it != sources_.end()) ? it->second.get() : nullptr;
}

QVector<SensorSource *> SensorManager::allSources() const {
	QVector<SensorSource *> result;
	result.reserve(static_cast<int>(sources_.size()));
	for (const auto &[key, src] : sources_)
		result.push_back(src.get());
	return result;
}

SensorSource *SensorManager::primarySensor() const {
	return source(primaryId_);
}

// ─── Persistence ────────────────────────────────────────────────────────────

void SensorManager::saveConfiguration(QSettings &s) const {
	s.beginGroup(QStringLiteral("SensorManager"));
	s.setValue(QStringLiteral("primaryId"), primaryId_);
	s.beginWriteArray(QStringLiteral("sources"), static_cast<int>(sources_.size()));
	int idx = 0;
	for (const auto &[key, src] : sources_) {
		s.setArrayIndex(idx++);
		const auto si = src->info();
		s.setValue(QStringLiteral("id"), si.id);
		s.setValue(QStringLiteral("displayName"), si.displayName);
		s.setValue(QStringLiteral("connectionString"), si.connectionString);
		s.setValue(QStringLiteral("minRange"), si.minRangeMm);
		s.setValue(QStringLiteral("maxRange"), si.maxRangeMm);
		s.setValue(QStringLiteral("type"), src->sensorType());
	}
	s.endArray();
	s.endGroup();
}

void SensorManager::loadConfiguration(QSettings &s) {
	s.beginGroup(QStringLiteral("SensorManager"));
	primaryId_ = s.value(QStringLiteral("primaryId")).toString();
	const int count = s.beginReadArray(QStringLiteral("sources"));
	for (int i = 0; i < count; ++i) {
		s.setArrayIndex(i);
		SensorSourceInfo si;
		si.id = s.value(QStringLiteral("id")).toString();
		si.displayName = s.value(QStringLiteral("displayName")).toString();
		si.connectionString = s.value(QStringLiteral("connectionString")).toString();
		si.minRangeMm = s.value(QStringLiteral("minRange"), 0.0).toDouble();
		si.maxRangeMm = s.value(QStringLiteral("maxRange"), 2000.0).toDouble();
		const QString type = s.value(QStringLiteral("type")).toString();

		if (si.id.isEmpty()) continue;

		std::unique_ptr<SensorSource> src;
#if defined(LASERAPP_USE_QT_SERIALPORT)
		if (type == QStringLiteral("vl53l0x") || type == QStringLiteral("vl53l1x") ||
			type == QStringLiteral("generic_serial")) {
			auto *tof = new SerialToFSensor(this);
			tof->setPortName(si.connectionString);
			src.reset(tof);
		} else
#endif
		if (type == QStringLiteral("mcu_bridge")) {
			src = std::make_unique<McuBridgeSensor>(this);
		}

		if (src) {
			src->setInfo(si);
			addSource(std::move(src));
		}
	}
	s.endArray();
	s.endGroup();
}

} // namespace laserapp
