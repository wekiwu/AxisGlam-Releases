// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// ruida_emulator.h — Ruida DSP emulation server.
//
// Emulates a Ruida controller on UDP ports 50200 (data) and 50207 (jog),
// allowing software like LightBurn or RDWorks to send jobs to LaserApp.
// LaserApp then translates the Ruida commands into its internal job
// pipeline and routes them to whatever real laser is connected.
//
// This is also used for the LB2RD TCP bridge (port 5005) and for
// man-in-the-middle sniffing between real Ruida hardware and host software.
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)
//   Ruida protocol reverse-engineering community

#include <QObject>
#include <QByteArray>
#include <QHostAddress>
#include <QPointF>
#include <QRectF>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>

class QUdpSocket;
class QTcpServer;
class QTcpSocket;

namespace laserapp {

// ── Ruida command types we recognise ────────────────────────────────────
enum class RuidaCmd : uint16_t {
    // Real-time / jog
    KeyHome      = 0xDA06,
    KeyPause     = 0xDA01,
    KeyStop      = 0xDA00,
    KeyOrigin    = 0xDA08,
    JogUp        = 0xDA0A,
    JogDown      = 0xDA0B,
    JogLeft      = 0xDA0C,
    JogRight     = 0xDA0D,
    // File data
    FileStart    = 0xE500,
    FileEnd      = 0xE502,
    FileData     = 0xE501,
    // Status queries
    StatusReq    = 0xDA04,
    MemRead      = 0xDA05,
    // Movement
    MoveAbs      = 0x8801,
    MoveRel      = 0x8901,
    CutAbs       = 0xA801,
    CutRel       = 0xA901,
    // Layer settings
    LayerSpeed   = 0xC604,
    LayerPower   = 0xC601,
};

// ── Emulator configuration ──────────────────────────────────────────────
struct RuidaEmulatorConfig {
    uint16_t dataPort  = 50200;   // Main data channel
    uint16_t jogPort   = 50207;   // Jog / realtime channel
    uint16_t bridgePort = 5005;   // LB2RD TCP bridge
    QHostAddress bindAddress = QHostAddress::Any;
    uint8_t magicKey = 0x88;      // Swizzle key (0x88 default, 0x11 for 634XG)
    bool verbose = false;
};

// ── Callback for processed commands ─────────────────────────────────────
// The emulator parses incoming Ruida data and calls these to route
// actions to the active laser device.
struct RuidaEmulatorCallbacks {
    std::function<void(double x, double y, double speed)> onMoveTo;
    std::function<void(double x, double y, double speed, double power)> onCutTo;
    std::function<void()> onHome;
    std::function<void()> onPause;
    std::function<void()> onStop;
    std::function<void()> onOrigin;
    std::function<void(double dx, double dy)> onJog;
    std::function<void(const QByteArray &fileData)> onFileReceived;
    std::function<QPointF()> getCurrentPosition;
    std::function<bool()> isBusy;
};

// ── RuidaEmulator class ─────────────────────────────────────────────────
class RuidaEmulator : public QObject {
    Q_OBJECT

public:
    explicit RuidaEmulator(QObject *parent = nullptr);
    ~RuidaEmulator() override;

    /// Start listening on configured ports.
    bool start(const RuidaEmulatorConfig &config = {});

    /// Stop the emulator.
    void stop();

    bool isRunning() const { return running_; }

    /// Set callbacks for routing commands to the real laser.
    void setCallbacks(const RuidaEmulatorCallbacks &cb) { callbacks_ = cb; }

    /// Get the current config.
    const RuidaEmulatorConfig &config() const { return config_; }

signals:
    void started();
    void stopped();
    void logMessage(const QString &msg);
    void commandReceived(const QString &description);
    void fileReceived(const QByteArray &data);

private slots:
    void onDatagramReady();
    void onJogDatagramReady();
    void onBridgeNewConnection();
    void onBridgeDataReady();

private:
    // ── Swizzle LUT for encoding/decoding ──────────────────────
    using SwizzleLUT = std::array<uint8_t, 256>;
    SwizzleLUT lutSwizzle_;
    SwizzleLUT lutUnswizzle_;
    void buildSwizzleTables(uint8_t magic);

    QByteArray swizzle(const QByteArray &data) const;
    QByteArray unswizzle(const QByteArray &data) const;

    // ── Protocol parsing ───────────────────────────────────────
    void processPacket(const QByteArray &raw, const QHostAddress &sender, quint16 senderPort);
    void processRealtime(const QByteArray &data, const QHostAddress &sender, quint16 senderPort);
    void sendReply(const QByteArray &data, const QHostAddress &addr, quint16 port);

    // ── Member state ───────────────────────────────────────────
    RuidaEmulatorConfig config_;
    RuidaEmulatorCallbacks callbacks_;
    bool running_ = false;

    QUdpSocket *dataSocket_ = nullptr;
    QUdpSocket *jogSocket_  = nullptr;
    QTcpServer *bridgeServer_ = nullptr;
    QTcpSocket *bridgeClient_ = nullptr;

    // File accumulation buffer
    QByteArray fileBuffer_;
    bool fileActive_ = false;

    // Emulated state
    double posX_ = 0, posY_ = 0;
    double speed_ = 100.0;
    double power_ = 50.0;
};

} // namespace laserapp
