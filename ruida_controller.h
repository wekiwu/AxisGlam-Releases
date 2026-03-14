// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// ruida_controller.h — Ruida DSP CO2 controller backend.
//
// Supports Ruida RDC6442G, RDC6445G, RDC6332G, and similar DSP boards.
// Communication: Ethernet (UDP default), USB Serial (FTDI), U-Disk file transfer.
// Protocol: Proprietary binary format ported from meerk40t (MIT license).
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)
//   Ruida community documentation

#include "laser_controller.h"
#include "ruida_protocol.h"

#include <QHostAddress>
#include <QTimer>
#include <QElapsedTimer>
#include <QMutex>
#include <memory>

class QUdpSocket;

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
class QSerialPort;
#endif

namespace laserapp {

class RuidaController : public LaserController {
    Q_OBJECT

public:
    explicit RuidaController(QObject *parent = nullptr);
    ~RuidaController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("ruida"); }
    QString displayName() const override { return QStringLiteral("Ruida DSP (RDC6442/6445)"); }
    ControllerFamily family() const override { return ControllerFamily::DspCO2; }
    ControllerCaps capabilities() const override;

    // -- Connection --
    ConnectionState connectionState() const override { return connState_; }
    QStringList availablePorts() const override;
    bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) override;
    bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
    bool connectUsb(QString *error = nullptr) override;
    void disconnect() override;
    void setAutoReconnect(bool enabled) override { autoReconnect_ = enabled; }
    bool autoReconnect() const override { return autoReconnect_; }

    // -- Status --
    ControllerStatus status() const override { return status_; }
    void requestStatusReport() override;

    // -- Job control (file upload) --
    bool uploadJobFile(const QByteArray &data, const QString &fileName) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Immediate --
    bool sendCommand(const QString &line) override;

    // -- Motion --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool home() override;
    bool setOrigin() override;
    bool goToOrigin() override;

    // -- Framing --
    bool frame(const QRectF &boundingBox, double feedRate = 1000) override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

    // -- Ruida-specific --
    /// Read device info (model, firmware version, work area).
    struct DeviceInfo {
        QString model;
        QString firmware;
        uint32_t cardId = 0;
        double workAreaX_mm = 0;
        double workAreaY_mm = 0;
    };
    DeviceInfo readDeviceInfo();

    /// Set the magic key (default 0x88). Use 0x11 for 634XG boards.
    void setMagicKey(uint8_t magic);

private slots:
    void onUdpReadyRead();
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    void onSerialReadyRead();
#endif
    void onPollTimer();
    void onTimeoutCheck();

private:
    // --- Connection state ---
    ConnectionState connState_ = ConnectionState::Disconnected;
    ControllerStatus status_;
    bool autoReconnect_ = false;

    // --- Transport ---
    enum class TransportType { None, Udp, Serial };
    TransportType transportType_ = TransportType::None;

    // UDP — data port (50200 / 40200)
    QUdpSocket *udpSend_   = nullptr;   // owner: this
    QUdpSocket *udpListen_ = nullptr;   // owner: this
    QHostAddress remoteAddr_;
    quint16 remotePort_ = ruida::UDP_SEND_PORT;
    quint16 listenPort_ = ruida::UDP_LISTEN_PORT;

    // UDP — jog/interface port (50207 / 40207)
    QUdpSocket *udpJogSend_   = nullptr;  // owner: this
    QUdpSocket *udpJogListen_ = nullptr;  // owner: this

    // Send raw command bytes on the jog/interface port (no ACK expected).
    bool sendJogRaw(const QByteArray &cmdData);

    // Serial (USB FTDI)
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    QSerialPort *serial_ = nullptr;     // owner: this
    QByteArray serialBuf_;
#endif

    // --- Protocol ---
    uint8_t magic_ = ruida::DEFAULT_MAGIC;
    ruida::SwizzleLUT encLut_;
    ruida::SwizzleLUT decLut_;
    void rebuildLUTs();

    // Send raw command bytes (will be framed for the active transport).
    bool sendRaw(const QByteArray &cmdData);
    // Send a command and wait for ACK. Returns true if ACK received.
    bool sendAndAck(const QByteArray &cmdData, int timeoutMs = 2000);
    // Send a GET_SETTING command and return the decoded reply payload.
    QByteArray querySetting(uint8_t memHi, uint8_t memLo, int timeoutMs = 2000);

    // Handle incoming data (post-unswizzle).
    void handleReply(const QByteArray &data);

    // --- Status polling ---
    QTimer pollTimer_;
    QTimer timeoutTimer_;
    QElapsedTimer lastResponseTime_;
    int pollIntervalMs_ = 250;
    int timeoutMs_ = 5000;
    int statusPhase_ = 0;  // cycles through status/position queries
    DeviceInfo deviceInfo_;

    // --- Handshaker ---
    enum class HandshakeState { Idle, AckPending, ReplyPending };
    HandshakeState hsState_ = HandshakeState::Idle;
    QByteArray pendingReply_;
    QMutex replyMutex_;

    // --- Job upload state ---
    bool jobSending_ = false;
    bool jobPaused_ = false;

    // Internal helpers
    void setConnectionState(ConnectionState s);
    bool performHandshake();  // send ENQ, wait for ACK
    void startPolling();
    void stopPolling();
};

} // namespace laserapp
