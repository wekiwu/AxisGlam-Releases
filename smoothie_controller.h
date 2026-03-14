// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// smoothie_controller.h — Smoothieware / RepRapFirmware controller backend.
//
// Protocol reference: Smoothieware firmware (GPL-3.0)
//   https://github.com/Smoothieware/Smoothieware
//   https://github.com/Smoothieware/SmoothieV2
//
// Smoothieware v1 (LPC1768) and v2 (STM32H7) use the same host protocol:
//   - Status: GRBL-compatible '<state|MPos:x,y,z|WPos:x,y,z|F:...|L:...|S:...>'
//   - G-code streaming with 'ok\n' per line
//   - Realtime: '?' for status, '!' feed hold, '~' resume, Ctrl-X halt
//   - Jog: '$J X0.1 [Y0.2] [S0.5|Fnnn]' (cancel with Ctrl-Y)
//   - Homing: '$H' (GRBL mode) or 'G28.2'
//   - Serial: USB CDC at 115200 baud
//   - TCP: Telnet on port 23 (raw line protocol, same as serial)
//   - HTTP: Port 80 — GET /query for status, POST /command
//   - Halt: Ctrl-X (0x18), clear alarm with M999 or $X
//   - Laser: M3/M4 S<value>, M5 off, 'fire <pct> [ms]' for test pulse
//
// Also supports RepRapFirmware dialect (M408/M409 for JSON status).

#include "laser_controller.h"

#include <QHostAddress>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>

class QTcpSocket;
class QUdpSocket;

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
class QSerialPort;
#endif

namespace laserapp {

class SmoothieController : public LaserController {
    Q_OBJECT

public:
    explicit SmoothieController(QObject *parent = nullptr);
    ~SmoothieController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("smoothie"); }
    QString displayName() const override { return QStringLiteral("Smoothieware / RepRap"); }
    ControllerFamily family() const override { return ControllerFamily::GcodeStreaming; }
    ControllerCaps capabilities() const override;

    // -- Connection --
    ConnectionState connectionState() const override { return connState_; }
    QStringList availablePorts() const override;
    bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) override;
    bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
    bool autoDetect(QString *error = nullptr) override;
    void disconnect() override;
    void setAutoReconnect(bool enabled) override { autoReconnect_ = enabled; }
    bool autoReconnect() const override { return autoReconnect_; }

    // -- Status --
    ControllerStatus status() const override { return status_; }
    void requestStatusReport() override;

    // -- Job control (G-code streaming) --
    bool sendProgram(const QString &programText, int startLine = 0) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Immediate commands --
    bool sendCommand(const QString &line) override;
    bool sendCommands(const QStringList &lines) override;

    // -- Jogging --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool jogCancel() override;

    // -- Homing --
    bool home() override;
    bool unlock() override;
    bool setOrigin() override;
    bool goToOrigin() override;

    // -- Framing --
    bool frame(const QRectF &boundingBox, double feedRate = 1000) override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

    // -- Realtime overrides --
    bool overrideFeedRate(int percent) override;
    bool overrideLaserPower(int percent) override;

    // -- Firmware profiles --
    enum class Dialect { Smoothieware, RepRapFirmware };
    void setDialect(Dialect d) { dialect_ = d; }
    Dialect dialect() const { return dialect_; }

    QStringList firmwareProfiles() const override {
        return { QStringLiteral("Smoothieware"), QStringLiteral("RepRapFirmware") };
    }
    QString activeFirmwareProfile() const override {
        return dialect_ == Dialect::Smoothieware ?
            QStringLiteral("Smoothieware") : QStringLiteral("RepRapFirmware");
    }
    bool setFirmwareProfile(const QString &profile) override;

private slots:
    void onReadyRead();
    void onPollTimer();
    void onTimeoutCheck();

private:
    // --- State ---
    ConnectionState connState_ = ConnectionState::Disconnected;
    ControllerStatus status_;
    bool autoReconnect_ = false;
    Dialect dialect_ = Dialect::Smoothieware;

    // --- Transport ---
    enum class TransportType { None, Serial, Telnet };
    TransportType transportType_ = TransportType::None;

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    QSerialPort *serial_ = nullptr;
#endif
    QTcpSocket  *telnet_ = nullptr;

    // --- Line buffer for incoming data ---
    QByteArray rxBuf_;

    // --- Streaming state ---
    QStringList jobLines_;        // all lines of the current job
    int jobNextIndex_ = 0;        // next line index to send
    int okPending_ = 0;           // lines sent but not yet acked
    bool jobActive_ = false;
    bool jobPaused_ = false;
    static constexpr int MAX_PENDING = 4;  // max un-acked lines (flow control)

    // --- Status polling ---
    QTimer pollTimer_;
    QTimer timeoutTimer_;
    QElapsedTimer lastResponseTime_;
    int pollIntervalMs_ = 250;
    int timeoutMs_ = 5000;

    // --- Internal helpers ---
    void setConnectionState(ConnectionState s);
    bool writeRaw(const QByteArray &data);
    bool writeLine(const QString &line);
    void processIncomingData();
    void handleLine(const QString &line);
    void parseStatusReport(const QString &report);
    void sendNextJobLine();
    void startPolling();
    void stopPolling();
    void resetJobState();
};

} // namespace laserapp
