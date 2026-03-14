// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// k40_controller.h — Lihuiyu M2/M3-Nano (K40) laser controller backend.
//
// The K40 is the world's most popular budget CO2 laser cutter.
// It uses a CH341 USB-parallel chip (VID 0x1A86, PID 0x5512)
// with the LHYMicro-GL command protocol.
//
// Supported boards: M2-Nano (PPI power), M3-Nano (hardware PWM),
//                   B2 (older revision).
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)
//   K40 Whisperer by Scorch

#include "laser_controller.h"
#include "k40_protocol.h"

#include <QTimer>
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>

namespace laserapp {

class K40Controller : public LaserController {
    Q_OBJECT

public:
    explicit K40Controller(QObject *parent = nullptr);
    ~K40Controller() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("k40"); }
    QString displayName() const override {
        return QStringLiteral("K40 / Lihuiyu M2/M3-Nano");
    }
    ControllerFamily family() const override { return ControllerFamily::DspCO2; }
    ControllerCaps capabilities() const override;

    // -- Connection (USB via CH341) --
    ConnectionState connectionState() const override { return connState_; }
    bool connectUsb(QString *error = nullptr) override;
    void disconnect() override;
    void setAutoReconnect(bool enabled) override { autoReconnect_ = enabled; }
    bool autoReconnect() const override { return autoReconnect_; }

    // -- Status --
    ControllerStatus status() const override { return status_; }
    void requestStatusReport() override;

    // -- Job control (streaming packets over USB) --
    bool sendProgram(const QString &programText, int startLine = 0) override;
    bool uploadJobFile(const QByteArray &data, const QString &fileName) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Immediate commands --
    bool sendCommand(const QString &line) override;

    // -- Motion --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool home() override;
    bool setOrigin() override;
    bool goToOrigin() override;
    bool unlock() override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

    // -- K40-specific --
    k40::BoardVariant boardVariant() const { return boardVariant_; }
    void setBoardVariant(k40::BoardVariant v) { boardVariant_ = v; }

    /// Send raw bytes to the CH341 USB device.
    bool sendRawPacket(const QByteArray &data);

    /// Bed size is typically 320×220 mm on the K40.
    double bedWidth_mm() const { return bedWidth_; }
    double bedHeight_mm() const { return bedHeight_; }
    void setBedSize(double w_mm, double h_mm) { bedWidth_ = w_mm; bedHeight_ = h_mm; }

    /// PPI power scaling (M2) or PWM duty (M3).
    void setLaserPower(int ppiOrPercent);
    int laserPower() const { return laserPower_; }

private slots:
    void onPollTimer();

private:
    void setConnectionState(ConnectionState s);
    bool openCH341();
    void closeCH341();
    bool writeUSB(const QByteArray &data);
    QByteArray readUSB(int maxBytes, int timeoutMs = 500);

    ConnectionState connState_ = ConnectionState::Disconnected;
    bool autoReconnect_ = false;
    ControllerStatus status_;

    k40::BoardVariant boardVariant_ = k40::BoardVariant::M2;
    double bedWidth_ = 320.0;
    double bedHeight_ = 220.0;
    int laserPower_ = 1000;  // PPI (M2) or percent*10 (M3)

    // USB handle (platform-specific; libusb or WinUSB)
    void *usbHandle_ = nullptr;
    int usbInterface_ = 0;
    uint8_t epOut_ = 0x02;   // Bulk OUT endpoint
    uint8_t epIn_  = 0x82;   // Bulk IN endpoint

    QTimer pollTimer_;
    QMutex usbMutex_;

    // Job state
    QByteArray jobData_;
    int jobOffset_ = 0;
    bool sending_ = false;
    bool paused_  = false;

    double currentX_ = 0, currentY_ = 0;
    double originX_ = 0, originY_ = 0;
};

} // namespace laserapp
