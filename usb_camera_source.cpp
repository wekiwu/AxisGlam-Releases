// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "usb_camera_source.h"

#if defined(LASERAPP_USE_QT_MULTIMEDIA)

#include <QCamera>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoSink>

namespace laserapp {

UsbCameraSource::UsbCameraSource(const QString &deviceId, QObject *parent)
	: CameraSource(parent), deviceId_(deviceId) {}

UsbCameraSource::~UsbCameraSource() { stop(); }

bool UsbCameraSource::start() {
	if (state_ == State::Connected) return true;

	// Find the device
	QCameraDevice targetDevice;
	const auto devices = QMediaDevices::videoInputs();
	for (const auto &dev : devices) {
		if (dev.id() == deviceId_.toUtf8() || dev.description() == deviceId_) {
			targetDevice = dev;
			break;
		}
	}
	if (targetDevice.isNull() && !devices.isEmpty()) {
		// Fall back to first available device
		targetDevice = devices.first();
	}
	if (targetDevice.isNull()) {
		state_ = State::Error;
		emit stateChanged(state_);
		emit errorOccurred(QStringLiteral("No camera device found"));
		return false;
	}

	state_ = State::Connecting;
	emit stateChanged(state_);

	camera_ = new QCamera(targetDevice, this);
	session_ = new QMediaCaptureSession(this);
	sink_ = new QVideoSink(this);

	session_->setCamera(camera_);
	session_->setVideoSink(sink_);

	connect(sink_, &QVideoSink::videoFrameChanged,
			this, &UsbCameraSource::onVideoFrameChanged);

	connect(camera_, &QCamera::errorOccurred, this,
			[this](QCamera::Error /*err*/, const QString &msg) {
		state_ = State::Error;
		emit stateChanged(state_);
		emit errorOccurred(msg);
	});

	connect(camera_, &QCamera::activeChanged, this, [this](bool active) {
		if (active && state_ != State::Connected) {
			state_ = State::Connected;
			emit stateChanged(state_);
		}
	});

	camera_->start();
	return true;
}

void UsbCameraSource::stop() {
	if (camera_) {
		camera_->stop();
		camera_->deleteLater();
		camera_ = nullptr;
	}
	if (session_) {
		session_->deleteLater();
		session_ = nullptr;
	}
	if (sink_) {
		sink_->deleteLater();
		sink_ = nullptr;
	}
	state_ = State::Disconnected;
	emit stateChanged(state_);
}

void UsbCameraSource::onVideoFrameChanged(const QVideoFrame &frame) {
	QImage img = normalizeFrame(frame);
	if (img.isNull()) return;
	lastFrame_ = std::move(img);
	emit frameReady(lastFrame_);
}

QImage UsbCameraSource::normalizeFrame(const QVideoFrame &frame) const {
	// Map the frame to get pixel data
	QVideoFrame f = frame;
	if (!f.isValid()) return {};

	QImage img = f.toImage();
	if (img.isNull()) return {};

	// Normalize device pixel ratio
	if (img.devicePixelRatio() != 1.0)
		img.setDevicePixelRatio(1.0);

	// Apply rotation if reported by the camera format
	const QVideoFrameFormat fmt = f.surfaceFormat();
	const int rotDeg = int(fmt.rotation());
	if (rotDeg != 0) {
		QTransform t;
		t.rotate(rotDeg);
		img = img.transformed(t, Qt::SmoothTransformation);
	}

	// Apply mirroring if reported
	if (fmt.isMirrored())
		img = img.mirrored(true, false);

	return img;
}

} // namespace laserapp

#endif // LASERAPP_USE_QT_MULTIMEDIA
