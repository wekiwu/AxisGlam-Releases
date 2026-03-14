// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// klipper_controller.h — Klipper/Moonraker 3D printer controller.
//
// Communicates with Klipper via the Moonraker HTTP/WebSocket API.
// Supports temperature management, G-code execution, file upload,
// real-time status subscriptions, and multi-extruder support.

#include "laser_controller.h"
#include "thermal_state.h"
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QWebSocket;

namespace laserapp {

class KlipperController : public LaserController {
	Q_OBJECT

public:
	explicit KlipperController(QObject *parent = nullptr);
	~KlipperController() override;

	// -- Identity --
	QString name() const override { return QStringLiteral("klipper"); }
	QString displayName() const override { return QStringLiteral("Klipper (Moonraker)"); }
	ControllerFamily family() const override { return ControllerFamily::Printer3D; }
	ControllerCaps capabilities() const override;

	// -- Connection (TCP / WebSocket) --
	ConnectionState connectionState() const override { return connState_; }
	bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
	void disconnect() override;
	void setAutoReconnect(bool enabled) override { autoReconnect_ = enabled; }
	bool autoReconnect() const override { return autoReconnect_; }

	// -- Status --
	ControllerStatus status() const override { return status_; }
	void requestStatusReport() override;

	// -- Job control --
	bool sendProgram(const QString &programText, int startLine = 0) override;
	bool uploadJobFile(const QByteArray &data, const QString &fileName) override;
	void cancelJob() override;
	bool pause() override;
	bool resume() override;
	bool isSending() const override { return jobActive_; }
	bool isPaused() const override { return jobPaused_; }

	// -- Immediate commands --
	bool sendCommand(const QString &line) override;

	// -- Motion --
	bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
	bool jogCancel() override;
	bool home() override;
	bool setOrigin() override;

	// -- Temperature --
	bool setExtruderTemp(int index, double celsius) override;
	bool setBedTemp(double celsius) override;
	bool setFanSpeed(int index, int speed0to255) override;

	// -- Klipper-specific --
	ThermalState thermalState() const { return thermal_; }

	// Moonraker API helpers
	QString moonrakerUrl() const;
	bool emergencyStop();

signals:
	void thermalStateUpdated(const laserapp::ThermalState &state);
	void klipperMessage(const QString &msg);

private slots:
#ifdef LASERAPP_USE_QT_WEBSOCKETS
	void onWebSocketConnected();
	void onWebSocketDisconnected();
	void onWebSocketTextReceived(const QString &message);
	void onWebSocketError();
#endif
	void onPollTimer();
	void onReconnectTimer();

private:
	// Connection
	ConnectionState connState_ = ConnectionState::Disconnected;
	QNetworkAccessManager *nam_ = nullptr;
#ifdef LASERAPP_USE_QT_WEBSOCKETS
	QWebSocket *ws_ = nullptr;
#endif
	QString host_;
	quint16 port_ = 7125;  // default Moonraker port
	bool autoReconnect_ = false;
	int reconnectAttempts_ = 0;

	// Status
	ControllerStatus status_;
	ThermalState thermal_;

	// Job state
	bool jobActive_ = false;
	bool jobPaused_ = false;
	QString activeJobFile_;

	// Timers
	QTimer pollTimer_;
	QTimer reconnectTimer_;
	int pollIntervalMs_ = 2000;

	// WebSocket subscription ID counter
	int wsRequestId_ = 1;

	void setConnectionState(ConnectionState s);

	// HTTP API calls
	QUrl apiUrl(const QString &path) const;
	void httpGet(const QString &path,
	             std::function<void(const QJsonObject &)> onSuccess,
	             std::function<void(const QString &)> onError = {});
	void httpPost(const QString &path,
	              const QJsonObject &body,
	              std::function<void(const QJsonObject &)> onSuccess = {},
	              std::function<void(const QString &)> onError = {});

#ifdef LASERAPP_USE_QT_WEBSOCKETS
	// WebSocket management
	void connectWebSocket();

	// WebSocket commands
	void wsSubscribeStatus();
	void wsSendJsonRpc(const QString &method, const QJsonObject &params = {});
#endif

	// Response parsing
	void handleStatusUpdate(const QJsonObject &result);
	void parseTemperatures(const QJsonObject &obj);
	void parsePosition(const QJsonObject &obj);
	void parsePrintStats(const QJsonObject &obj);

	// G-code execution via API
	void sendGcodeViaApi(const QString &gcode);
};

} // namespace laserapp
