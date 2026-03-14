// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "csi_camera_source.h"

#include <QTimer>

namespace laserapp {

CsiCameraSource::CsiCameraSource(QObject *parent)
	: CameraSource(parent) {
	captureTimer_ = new QTimer(this);
	connect(captureTimer_, &QTimer::timeout,
			this, &CsiCameraSource::onCaptureTimer);
}

CsiCameraSource::~CsiCameraSource() { stop(); }

void CsiCameraSource::setTargetFps(int fps) {
	const int ms = (fps > 0) ? (1000 / fps) : 200;
	captureTimer_->setInterval(ms);
	if (captureTimer_->isActive())
		captureTimer_->start(); // restart with new interval
}

bool CsiCameraSource::start() {
	if (!bridge_) {
		emit errorOccurred(QStringLiteral("No MCU bridge configured"));
		return false;
	}

	state_ = State::Connecting;
	emit stateChanged(state_);

	// Start polling at target FPS (default 5 FPS = 200 ms)
	if (captureTimer_->interval() <= 0)
		captureTimer_->setInterval(200);
	captureTimer_->start();

	state_ = State::Connected;
	emit stateChanged(state_);
	return true;
}

void CsiCameraSource::stop() {
	captureTimer_->stop();
	state_ = State::Disconnected;
	emit stateChanged(state_);
}

void CsiCameraSource::onCaptureTimer() {
	sendCaptureCommand();
}

void CsiCameraSource::sendCaptureCommand() {
	if (!bridge_) return;

	// TODO: Send "CAM_CAPTURE <channel>\n" via McuBridge and wire
	// the response callback to onFrameReceived().  The McuBridge class
	// (part of the planned auxiliary controller system) will provide:
	//   bridge_->sendCommand("CAM_CAPTURE " + QString::number(channel_),
	//                        [this](const QByteArray &data) { onFrameReceived(data); });
	//
	// Stub: emit error until McuBridge is implemented.
	Q_UNUSED(channel_);
}

void CsiCameraSource::onFrameReceived(const QByteArray &jpegData) {
	QImage img;
	if (!img.loadFromData(jpegData, "JPEG")) {
		emit errorOccurred(QStringLiteral("Failed to decode JPEG from MCU"));
		return;
	}
	lastFrame_ = std::move(img);
	emit frameReady(lastFrame_);
}

} // namespace laserapp
