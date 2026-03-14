// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ip_camera_source.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace laserapp {

// ─── MJPEG boundary constants ───────────────────────────────────────────────

static constexpr char kJpegSOI[] = { '\xFF', '\xD8' };
static constexpr char kJpegEOI[] = { '\xFF', '\xD9' };

// ─── Construction ───────────────────────────────────────────────────────────

IpCameraSource::IpCameraSource(QObject *parent)
	: CameraSource(parent) {
	nam_ = new QNetworkAccessManager(this);
	reconnectTimer_ = new QTimer(this);
	reconnectTimer_->setSingleShot(true);
	connect(reconnectTimer_, &QTimer::timeout,
			this, &IpCameraSource::onReconnectTimer);
}

IpCameraSource::~IpCameraSource() { stop(); }

void IpCameraSource::setStreamUrl(const QString &url) {
	streamUrl_ = url;
	if (info_.connectionString.isEmpty())
		info_.connectionString = url;
}

// ─── CameraSource interface ────────────────────────────────────────────────

bool IpCameraSource::start() {
	if (state_ == State::Connected) return true;

	const QString url = streamUrl_.isEmpty() ? info_.connectionString : streamUrl_;
	if (url.isEmpty()) {
		emit errorOccurred(QStringLiteral("No stream URL configured"));
		return false;
	}
	streamUrl_ = url;

	state_ = State::Connecting;
	emit stateChanged(state_);
	startMjpegStream();
	return true;
}

void IpCameraSource::stop() {
	stopStream();
	reconnectTimer_->stop();
	state_ = State::Disconnected;
	emit stateChanged(state_);
}

// ─── MJPEG stream handling ─────────────────────────────────────────────────

void IpCameraSource::startMjpegStream() {
	stopStream();
	buffer_.clear();

	QUrl streamUrl{streamUrl_};
	QNetworkRequest req{streamUrl};
	req.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("keep-alive"));
	reply_ = nam_->get(req);

	connect(reply_, &QNetworkReply::readyRead,
			this, &IpCameraSource::onStreamData);
	connect(reply_, &QNetworkReply::finished,
			this, &IpCameraSource::onStreamFinished);
}

void IpCameraSource::stopStream() {
	if (reply_) {
		reply_->abort();
		reply_->deleteLater();
		reply_ = nullptr;
	}
}

void IpCameraSource::onStreamData() {
	if (!reply_) return;

	buffer_.append(reply_->readAll());

	if (state_ == State::Connecting) {
		state_ = State::Connected;
		emit stateChanged(state_);
	}

	// Extract complete JPEG frames from the buffer.
	// MJPEG streams typically use multipart boundaries, but we can
	// also detect raw JPEG SOI/EOI markers as a fallback.
	while (true) {
		const int soiIdx = buffer_.indexOf(QByteArray(kJpegSOI, 2));
		if (soiIdx < 0) break;

		const int eoiIdx = buffer_.indexOf(QByteArray(kJpegEOI, 2), soiIdx + 2);
		if (eoiIdx < 0) break; // incomplete frame, wait for more data

		const int frameEnd = eoiIdx + 2;
		const QByteArray jpegData = buffer_.mid(soiIdx, frameEnd - soiIdx);
		buffer_.remove(0, frameEnd);

		tryDecodeJpeg(jpegData);
	}

	// Prevent unbounded buffer growth if no frames found
	constexpr int kMaxBuffer = 4 * 1024 * 1024; // 4 MB
	if (buffer_.size() > kMaxBuffer)
		buffer_.remove(0, buffer_.size() - kMaxBuffer);
}

void IpCameraSource::onStreamFinished() {
	const bool wasConnected = (state_ == State::Connected);
	if (reply_) {
		if (reply_->error() != QNetworkReply::NoError &&
			reply_->error() != QNetworkReply::OperationCanceledError) {
			emit errorOccurred(reply_->errorString());
		}
		reply_->deleteLater();
		reply_ = nullptr;
	}

	// Auto-reconnect if the stream dropped while connected
	if (wasConnected && reconnectMs_ > 0) {
		state_ = State::Connecting;
		emit stateChanged(state_);
		reconnectTimer_->start(reconnectMs_);
	} else if (state_ != State::Disconnected) {
		state_ = State::Error;
		emit stateChanged(state_);
	}
}

void IpCameraSource::onReconnectTimer() {
	if (state_ == State::Disconnected) return;
	startMjpegStream();
}

bool IpCameraSource::tryDecodeJpeg(const QByteArray &data) {
	QImage img;
	if (!img.loadFromData(data, "JPEG")) return false;
	lastFrame_ = std::move(img);
	emit frameReady(lastFrame_);
	return true;
}

} // namespace laserapp
