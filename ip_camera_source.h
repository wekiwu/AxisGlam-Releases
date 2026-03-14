// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace laserapp {

/// IP camera source supporting MJPEG-over-HTTP streams.
///
/// ConnectionString should be the full stream URL, e.g.:
///   "http://192.168.1.50:81/stream"   (MJPEG)
///   "http://192.168.1.50/capture"     (single JPEG snapshot poll)
class IpCameraSource : public CameraSource {
	Q_OBJECT
public:
	explicit IpCameraSource(QObject *parent = nullptr);
	~IpCameraSource() override;

	// CameraSource interface
	QString sourceType() const override { return QStringLiteral("ip"); }
	CameraSourceInfo info() const override { return info_; }
	void setInfo(const CameraSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool start() override;
	void stop() override;
	QImage lastFrame() const override { return lastFrame_; }
	QSize resolution() const override { return lastFrame_.size(); }

	/// Set stream URL directly (alternative to connectionString in info).
	void setStreamUrl(const QString &url);
	QString streamUrl() const { return streamUrl_; }

	/// Reconnect interval if stream drops (ms). 0 disables auto-reconnect.
	void setReconnectIntervalMs(int ms) { reconnectMs_ = ms; }

private slots:
	void onStreamData();
	void onStreamFinished();
	void onReconnectTimer();

private:
	void startMjpegStream();
	void stopStream();
	bool tryDecodeJpeg(const QByteArray &data);

	CameraSourceInfo info_;
	State state_ = State::Disconnected;
	QString streamUrl_;
	int reconnectMs_ = 5000;

	QNetworkAccessManager *nam_ = nullptr;
	QNetworkReply *reply_ = nullptr;
	QTimer *reconnectTimer_ = nullptr;
	QByteArray buffer_;
	QImage lastFrame_;
};

} // namespace laserapp
