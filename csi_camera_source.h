// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

class QTimer;

namespace laserapp {

class McuBridge;  // forward — shared serial transport for auxiliary MCU

/// CSI ribbon camera bridged via an auxiliary microcontroller.
///
/// The MCU captures JPEG frames from its CSI/SPI camera and sends them
/// over serial using the text protocol:
///   Request:  CAM_CAPTURE [channel]\n
///   Response: CAM_FRAME <length>\n<binary JPEG data>
class CsiCameraSource : public CameraSource {
	Q_OBJECT
public:
	explicit CsiCameraSource(QObject *parent = nullptr);
	~CsiCameraSource() override;

	// CameraSource interface
	QString sourceType() const override { return QStringLiteral("csi"); }
	CameraSourceInfo info() const override { return info_; }
	void setInfo(const CameraSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool start() override;
	void stop() override;
	QImage lastFrame() const override { return lastFrame_; }
	QSize resolution() const override { return lastFrame_.size(); }

	/// Set the MCU bridge that carries the serial transport.
	void setMcuBridge(McuBridge *bridge) { bridge_ = bridge; }

	/// Camera channel on the MCU (0-based, for multi-camera MCUs).
	void setChannel(int ch) { channel_ = ch; }
	int channel() const { return channel_; }

	/// Target capture rate (default 5 FPS).
	void setTargetFps(int fps);

private slots:
	void onCaptureTimer();

private:
	void sendCaptureCommand();
	void onFrameReceived(const QByteArray &jpegData);

	CameraSourceInfo info_;
	State state_ = State::Disconnected;

	McuBridge *bridge_ = nullptr;
	int channel_ = 0;
	QTimer *captureTimer_ = nullptr;
	QImage lastFrame_;
};

} // namespace laserapp
