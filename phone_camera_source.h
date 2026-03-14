// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

#include <QHash>

class QTcpServer;
class QTcpSocket;

namespace laserapp {

class PhoneCameraSource : public CameraSource {
	Q_OBJECT
public:
	explicit PhoneCameraSource(QObject *parent = nullptr);
	~PhoneCameraSource() override;

	QString sourceType() const override { return QStringLiteral("phone"); }
	CameraSourceInfo info() const override { return info_; }
	void setInfo(const CameraSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool start() override;
	void stop() override;
	QImage lastFrame() const override { return lastFrame_; }
	QSize resolution() const override { return lastFrame_.size(); }

	void setListenPort(int port) { listenPort_ = port; }
	int listenPort() const { return listenPort_; }
	QString pairingUrl() const { return pairingUrl_; }

private slots:
	void onNewConnection();
	void onSocketReadyRead();
	void onSocketDisconnected();

private:
	static constexpr int kMaxHeaderBytes = 16 * 1024;
	static constexpr int kMaxJpegBytes = 2 * 1024 * 1024;
	static constexpr int kMaxClients = 8;

	struct RequestState {
		QByteArray buffer;
		bool headerParsed = false;
		qint64 contentLength = 0;
		QByteArray method;
		QByteArray path;
		QByteArray token;
		QByteArray headerToken;
	};

	void processClientBuffer(QTcpSocket *socket);
	void respond(QTcpSocket *socket,
				 int status,
				 const QByteArray &contentType,
				 const QByteArray &body);
	bool decodeFrame(const QByteArray &jpegData);
	QByteArray makeSessionToken() const;
	QByteArray queryTokenFromPath(const QByteArray &path) const;
	bool hasValidToken(const RequestState &st) const;
	QString bestLanAddress() const;
	QByteArray buildPhonePage() const;

	CameraSourceInfo info_;
	State state_ = State::Disconnected;
	QImage lastFrame_;
	int listenPort_ = 8090;
	QString pairingUrl_;
	QByteArray sessionToken_;

	QTcpServer *server_ = nullptr;
	QHash<QTcpSocket *, RequestState> clients_;
};

} // namespace laserapp
