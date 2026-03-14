// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

#if defined(LASERAPP_USE_QT_MULTIMEDIA)

class QCamera;
class QMediaCaptureSession;
class QVideoSink;
class QVideoFrame;

namespace laserapp {

/// USB webcam source using Qt Multimedia (QCamera / QVideoSink).
class UsbCameraSource : public CameraSource {
	Q_OBJECT
public:
	explicit UsbCameraSource(const QString &deviceId = QString(),
							 QObject *parent = nullptr);
	~UsbCameraSource() override;

	// CameraSource interface
	QString sourceType() const override { return QStringLiteral("usb"); }
	CameraSourceInfo info() const override { return info_; }
	void setInfo(const CameraSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool start() override;
	void stop() override;
	QImage lastFrame() const override { return lastFrame_; }
	QSize resolution() const override { return lastFrame_.size(); }

	/// Set the Qt camera device ID (from QMediaDevices::videoInputs()).
	void setDeviceId(const QString &id) { deviceId_ = id; }
	QString deviceId() const { return deviceId_; }

private:
	void onVideoFrameChanged(const QVideoFrame &frame);
	QImage normalizeFrame(const QVideoFrame &frame) const;

	CameraSourceInfo info_;
	State state_ = State::Disconnected;
	QString deviceId_;

	QCamera *camera_ = nullptr;
	QMediaCaptureSession *session_ = nullptr;
	QVideoSink *sink_ = nullptr;
	QImage lastFrame_;
};

} // namespace laserapp

#endif // LASERAPP_USE_QT_MULTIMEDIA
