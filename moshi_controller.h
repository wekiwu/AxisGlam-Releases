// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// moshi_controller.h — Moshiboard MS10105 laser controller backend.
//
// The Moshiboard is an older CO2 laser controller (330×210 mm bed)
// that communicates via CH341 USB with a proprietary swizzled protocol.
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)

#include "laser_controller.h"
#include "moshi_protocol.h"

#include <QTimer>
#include <QMutex>

namespace laserapp {

class MoshiController : public LaserController {
    Q_OBJECT

public:
    explicit MoshiController(QObject *parent = nullptr);
    ~MoshiController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("moshi"); }
    QString displayName() const override {
        return QStringLiteral("Moshiboard MS10105 (CO2)");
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

    // -- Job control --
    bool uploadJobFile(const QByteArray &data, const QString &fileName) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Motion --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool home() override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

private slots:
    void onPollTimer();

private:
    void setConnectionState(ConnectionState s);
    bool openCH341();
    void closeCH341();
    bool writeUSB(const QByteArray &data);
    QByteArray readUSB(int maxBytes, int timeoutMs = 300);

    ConnectionState connState_ = ConnectionState::Disconnected;
    bool autoReconnect_ = false;
    ControllerStatus status_;

    void *usbHandle_ = nullptr;
    QTimer pollTimer_;
    QMutex usbMutex_;

    // Job state
    QByteArray jobData_;
    int jobOffset_ = 0;
    bool sending_ = false;
    bool paused_ = false;

    double currentX_ = 0, currentY_ = 0;
};

} // namespace laserapp
