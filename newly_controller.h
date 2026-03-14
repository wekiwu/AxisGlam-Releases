// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// newly_controller.h — NewlyDraw System 8.1 laser controller backend.
//
// NewlyDraw controllers (RayLaser/U-SET family) are older CO2 laser
// boards using USB (VID 0x0471, PID 0x0999) with an HPGL-like command
// protocol.  They support vector/raster modes with speed charts,
// acceleration compensation, backlash correction, PWM frequency control,
// Z-axis, and multi-pen operation.
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)

#include "laser_controller.h"

#include <QTimer>
#include <QMutex>

namespace laserapp {

class NewlyController : public LaserController {
    Q_OBJECT

public:
    explicit NewlyController(QObject *parent = nullptr);
    ~NewlyController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("newly"); }
    QString displayName() const override {
        return QStringLiteral("NewlyDraw / RayLaser (CO2)");
    }
    ControllerFamily family() const override { return ControllerFamily::DspCO2; }
    ControllerCaps capabilities() const override;

    // -- Connection (USB) --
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

    // -- Immediate commands --
    bool sendCommand(const QString &line) override;

    // -- Motion --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool home() override;
    bool setOrigin() override;
    bool goToOrigin() override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

    // -- Newly-specific --
    /// Bed size is typically 900×600 mm or 600×400 mm.
    double bedWidth_mm() const { return bedWidth_; }
    double bedHeight_mm() const { return bedHeight_; }
    void setBedSize(double w_mm, double h_mm) { bedWidth_ = w_mm; bedHeight_ = h_mm; }

    /// DPI settings (default 1000 horizontal, 1000 vertical).
    void setDPI(double h, double v) { hDPI_ = h; vDPI_ = v; }

    /// PWM control
    void setPWMFrequency(double freqHz) { pwmFreq_ = freqHz; }
    void setPWMEnabled(bool enabled) { pwmEnabled_ = enabled; }

    /// Z-axis movement
    bool moveZ(double z_mm, double speed_mm_s = 100.0);

    /// Machine index (for multi-machine setups)
    void setMachineIndex(int idx) { machineIndex_ = idx; }

private slots:
    void onPollTimer();

private:
    // ── Newly command protocol ─────────────────────────────────
    // Commands are semi-colon delimited ASCII strings sent over USB.
    // Examples: "VS18" (vector speed 18), "DA77" (power 77%),
    //           "ZG1" (replay file 1), "ZED" (end data).

    struct NewlyCommand {
        QByteArray data;
    };

    QByteArray buildCommand(const QString &cmd);
    bool sendNewlyCommand(const QByteArray &cmd);

    void setConnectionState(ConnectionState s);
    bool openUSB();
    void closeUSB();
    bool writeUSB(const QByteArray &data);
    QByteArray readUSB(int maxBytes, int timeoutMs = 500);

    ConnectionState connState_ = ConnectionState::Disconnected;
    bool autoReconnect_ = false;
    ControllerStatus status_;

    void *usbHandle_ = nullptr;
    QTimer pollTimer_;
    QMutex usbMutex_;

    double bedWidth_ = 900.0;
    double bedHeight_ = 600.0;
    double hDPI_ = 1000.0;
    double vDPI_ = 1000.0;
    double pwmFreq_ = 20000.0;
    bool pwmEnabled_ = false;
    int machineIndex_ = 0;

    // Job state
    QByteArray jobData_;
    bool sending_ = false;
    bool paused_ = false;

    double currentX_ = 0, currentY_ = 0, currentZ_ = 0;
    double originX_ = 0, originY_ = 0;

    // Speed chart for the device
    struct SpeedChartEntry {
        double speed;              // mm/s
        double accelerationLength; // mm
        double backlash;           // mm
        double cornerSpeed;        // mm/s
    };
    QVector<SpeedChartEntry> speedChart_ = {
        {100, 8, 0, 20},
        {200, 12, 0, 20},
        {300, 14, 0, 20},
        {400, 16, 0, 20},
        {500, 18, 0, 20},
    };
};

} // namespace laserapp
