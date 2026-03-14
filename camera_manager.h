// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

#include <QObject>
#include <QSettings>
#include <QVector>
#include <map>
#include <memory>

namespace laserapp {

/// Central registry and lifecycle manager for all camera sources.
class CameraManager : public QObject {
	Q_OBJECT
public:
	explicit CameraManager(QObject *parent = nullptr);
	~CameraManager() override = default;

	// ── Discovery ──────────────────────────────────────────────────
	/// Enumerate USB cameras reported by the OS.
	QVector<CameraSourceInfo> discoverUsbCameras() const;

	// ── Source management ──────────────────────────────────────────
	void addSource(std::unique_ptr<CameraSource> source);
	void removeSource(const QString &id);
	CameraSource *source(const QString &id) const;
	QVector<CameraSource *> allSources() const;
	QVector<CameraSource *> sourcesByRole(CameraRole role) const;
	int sourceCount() const { return static_cast<int>(sources_.size()); }

	// ── Persistence ────────────────────────────────────────────────
	void saveConfiguration(QSettings &s) const;
	void loadConfiguration(QSettings &s);

signals:
	void sourceAdded(const QString &id);
	void sourceRemoved(const QString &id);
	void sourceStateChanged(const QString &id, laserapp::CameraSource::State state);

private:
	std::map<QString, std::unique_ptr<CameraSource>> sources_;
};

} // namespace laserapp
