// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

namespace laserapp {

// ─── Camera roles ───────────────────────────────────────────────────────────

enum class CameraRole {
	Overview,    // Full-bed wide-angle view for alignment
	CloseUp,     // Head-mounted close-up for positioning
	Alignment,   // Dedicated fiducial/registration camera
	Auxiliary,   // User-defined extra view
};

// ─── Source descriptor ──────────────────────────────────────────────────────

struct CameraSourceInfo {
	QString id;                // Unique persistent ID (e.g. "usb:0", "ip:192.168.1.50")
	QString displayName;       // Human-readable label
	CameraRole role = CameraRole::Overview;
	QString connectionString;  // Backend-specific (device path, URL, MCU channel, etc.)
};

// ─── Abstract camera source ────────────────────────────────────────────────

class CameraSource : public QObject {
	Q_OBJECT
public:
	enum class State { Disconnected, Connecting, Connected, Error };

	explicit CameraSource(QObject *parent = nullptr) : QObject(parent) {}
	~CameraSource() override = default;

	/// Backend type tag: "usb", "ip", "phone", or "csi".
	virtual QString sourceType() const = 0;

	/// Descriptor for this source.
	virtual CameraSourceInfo info() const = 0;
	virtual void setInfo(const CameraSourceInfo &info) = 0;

	/// Current connection state.
	virtual State state() const = 0;

	/// Start capturing frames.  Returns false on immediate failure.
	virtual bool start() = 0;

	/// Stop capturing and release resources.
	virtual void stop() = 0;

	/// Most recent frame (may be null if not yet captured).
	virtual QImage lastFrame() const = 0;

	/// Native resolution (0x0 until first frame).
	virtual QSize resolution() const = 0;

signals:
	void stateChanged(laserapp::CameraSource::State newState);
	void frameReady(const QImage &frame);
	void errorOccurred(const QString &message);
};

} // namespace laserapp
