// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "camera_manager.h"
#include "usb_camera_source.h"
#include "ip_camera_source.h"
#include "phone_camera_source.h"
#include "csi_camera_source.h"

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
#include <QMediaDevices>
#include <QCameraDevice>
#endif

namespace laserapp {

CameraManager::CameraManager(QObject *parent) : QObject(parent) {}

// ─── Discovery ──────────────────────────────────────────────────────────────

QVector<CameraSourceInfo> CameraManager::discoverUsbCameras() const {
	QVector<CameraSourceInfo> result;
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
	const auto devices = QMediaDevices::videoInputs();
	for (const auto &dev : devices) {
		CameraSourceInfo ci;
		ci.id = QStringLiteral("usb:") + QString::fromUtf8(dev.id());
		ci.displayName = dev.description();
		ci.role = CameraRole::Overview;
		ci.connectionString = QString::fromUtf8(dev.id());
		result.push_back(std::move(ci));
	}
#endif
	return result;
}

// ─── Source management ──────────────────────────────────────────────────────

void CameraManager::addSource(std::unique_ptr<CameraSource> source) {
	const QString id = source->info().id;
	if (id.isEmpty() || sources_.count(id)) return;

	CameraSource *raw = source.get();
	connect(raw, &CameraSource::stateChanged, this,
			[this, id](CameraSource::State s) { emit sourceStateChanged(id, s); });

	sources_.emplace(id, std::move(source));
	emit sourceAdded(id);
}

void CameraManager::removeSource(const QString &id) {
	auto it = sources_.find(id);
	if (it == sources_.end()) return;

	it->second->stop();
	sources_.erase(it);
	emit sourceRemoved(id);
}

CameraSource *CameraManager::source(const QString &id) const {
	auto it = sources_.find(id);
	return (it != sources_.end()) ? it->second.get() : nullptr;
}

QVector<CameraSource *> CameraManager::allSources() const {
	QVector<CameraSource *> result;
	result.reserve(static_cast<int>(sources_.size()));
	for (const auto &[key, src] : sources_)
		result.push_back(src.get());
	return result;
}

QVector<CameraSource *> CameraManager::sourcesByRole(CameraRole role) const {
	QVector<CameraSource *> result;
	for (const auto &[key, src] : sources_) {
		if (src->info().role == role)
			result.push_back(src.get());
	}
	return result;
}

// ─── Persistence ────────────────────────────────────────────────────────────

void CameraManager::saveConfiguration(QSettings &s) const {
	s.beginGroup(QStringLiteral("CameraManager"));
	s.beginWriteArray(QStringLiteral("sources"), static_cast<int>(sources_.size()));
	int idx = 0;
	for (const auto &[key, src] : sources_) {
		s.setArrayIndex(idx++);
		const auto ci = src->info();
		s.setValue(QStringLiteral("id"), ci.id);
		s.setValue(QStringLiteral("displayName"), ci.displayName);
		s.setValue(QStringLiteral("role"), static_cast<int>(ci.role));
		s.setValue(QStringLiteral("connectionString"), ci.connectionString);
		s.setValue(QStringLiteral("type"), src->sourceType());
	}
	s.endArray();
	s.endGroup();
}

void CameraManager::loadConfiguration(QSettings &s) {
	s.beginGroup(QStringLiteral("CameraManager"));
	const int count = s.beginReadArray(QStringLiteral("sources"));
	for (int i = 0; i < count; ++i) {
		s.setArrayIndex(i);
		CameraSourceInfo ci;
		ci.id = s.value(QStringLiteral("id")).toString();
		ci.displayName = s.value(QStringLiteral("displayName")).toString();
		ci.role = static_cast<CameraRole>(s.value(QStringLiteral("role"), 0).toInt());
		ci.connectionString = s.value(QStringLiteral("connectionString")).toString();
		const QString type = s.value(QStringLiteral("type")).toString();

		if (ci.id.isEmpty()) continue;

		std::unique_ptr<CameraSource> src;
		if (type == QStringLiteral("ip")) {
			auto *ip = new IpCameraSource(this);
			ip->setStreamUrl(ci.connectionString);
			src.reset(ip);
		} else if (type == QStringLiteral("phone")) {
			auto *phone = new PhoneCameraSource(this);
			src.reset(phone);
		} else if (type == QStringLiteral("csi")) {
			src = std::make_unique<CsiCameraSource>(this);
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
		} else if (type == QStringLiteral("usb")) {
			auto *usb = new UsbCameraSource(ci.connectionString, this);
			src.reset(usb);
#endif
		}

		if (src) {
			src->setInfo(ci);
			addSource(std::move(src));
		}
	}
	s.endArray();
	s.endGroup();
}

} // namespace laserapp
