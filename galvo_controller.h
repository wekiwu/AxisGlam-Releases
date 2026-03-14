// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// galvo_controller.h — JCZ/BJJCZ galvo laser marking controller backend.
//
// Protocol reference: meerk40t BalorMK module (MIT license)
//   https://github.com/meerk40t/meerk40t/tree/main/meerk40t/balormk
//
// Supports JCZ/BJJCZ LMC (Laser Marking Controller) boards used in
// fiber, UV, CO2, and MOPA galvo laser marking systems.
// Communication: USB bulk transfer (VID 0x9588, PID 0x9899).
//
// Architecture:
//   - Single (immediate) commands: 12 bytes write, 8 bytes response
//   - List (buffered) commands: packed into 0xC00-byte list packets
//   - Galvo coords: 16-bit (0x0000-0xFFFF), center at 0x8000
//   - Requires libusb/WinUSB driver (installed via Zadig on Windows)

#include "laser_controller.h"
#include "galvo_protocol.h"

#include <QTimer>
#include <QElapsedTimer>
#include <QRectF>
#include <QVector>
#include <QMutex>
#include <atomic>
#include <memory>
#include <vector>

namespace laserapp {

class GalvoController : public LaserController {
    Q_OBJECT

public:
    explicit GalvoController(QObject *parent = nullptr);
    ~GalvoController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("galvo"); }
    QString displayName() const override { return QStringLiteral("Galvo (EZCAD / JCZ)"); }
    ControllerFamily family() const override { return ControllerFamily::Galvo; }
    ControllerCaps capabilities() const override;

    // -- Connection --
    ConnectionState connectionState() const override { return connState_; }
    bool connectUsb(QString *error = nullptr) override;
    void disconnect() override;

    // -- Status --
    ControllerStatus status() const override { return status_; }
    void requestStatusReport() override;

    // -- Job control (mark data) --
    bool sendMarkData(const QByteArray &data) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Laser test --
    bool testFire(double powerPercent, int durationMs) override;

    // -- Framing (red light preview) --
    bool frame(const QRectF &boundingBox, double feedRate = 1000) override;

    // -- Galvo-specific: mark parameters --
    struct MarkParams {
        double speed = 1000;        // mm/s
        double power = 50;          // percent (0-100)
        double frequency = 20.0;    // kHz
        double qPulseWidth = 10;    // µs
        int passes = 1;
        double hatchSpacing = 0.05; // mm
        double hatchAngle = 0;      // degrees
        bool bidirectional = true;
        int jumpDelay = 100;        // µs
        int laserOnDelay = 100;     // µs
        int laserOffDelay = 100;    // µs
        int polygonDelay = 100;     // µs
        int endDelay = 300;         // µs
    };
    void setMarkParams(const MarkParams &params) { markParams_ = params; }
    MarkParams markParams() const { return markParams_; }

    // Red-light pointer (preview/guide laser)
    bool enableRedPointer(bool on);

    // Lens / field size calibration
    struct LensConfig {
        double fieldSizeMm = 110;   // Marking field (e.g. 110x110, 175x175, 300x300)
        QString correctionFile;     // .cor file path for galvo distortion correction
    };
    void setLensConfig(const LensConfig &config) { lensConfig_ = config; }
    LensConfig lensConfig() const { return lensConfig_; }

    // Laser source type
    void setLaserSource(galvo::LaserSource src) { source_ = src; }
    galvo::LaserSource laserSource() const { return source_; }

    // Direct galvo position command
    bool gotoXY(double xMm, double yMm);

    // Get current galvo position
    bool getPositionXY(double &xMm, double &yMm);

    // Get firmware version
    QString firmwareVersion() const { return firmwareVersion_; }

    // Get serial number
    QString serialNumber() const { return serialNumber_; }

    // -----------------------------------------------------------------------
    // Low-level LMC protocol access (for advanced/debug use)
    // -----------------------------------------------------------------------

    // Send a single (immediate) command and read response
    QVector<uint16_t> sendSingleCommand(uint16_t cmd,
                                         uint16_t v1 = 0, uint16_t v2 = 0,
                                         uint16_t v3 = 0, uint16_t v4 = 0, uint16_t v5 = 0);

private slots:
    void onPollTimer();

private:
    // --- State ---
    ConnectionState connState_ = ConnectionState::Disconnected;
    ControllerStatus status_;
    MarkParams markParams_;
    LensConfig lensConfig_;
    galvo::LaserSource source_ = galvo::LaserSource::Fiber;
    galvo::DriverState driverState_ = galvo::DriverState::Rapid;
    galvo::GalvoDefaults defaults_;
    QString firmwareVersion_;
    QString serialNumber_;
    bool paused_ = false;
    // C6 fix: cancellation flag for wait loops (std::atomic for thread safety)
    std::atomic<bool> cancelRequested_{false};

    // --- USB transport (libusb via platform layer) ---
    struct UsbHandle;
    std::unique_ptr<UsbHandle> usb_;

    // --- List buffer management ---
    std::vector<uint8_t> listBuffer_;   // Active list packet (0xC00 bytes)
    int listIndex_ = 0;                 // Current write offset in listBuffer_
    int listPacketCount_ = 0;           // Number of list packets sent
    bool listExecuting_ = false;        // Whether a list is currently executing
    uint16_t portBits_ = 0;            // Current output port state
    uint8_t lightPin_ = 8;             // Red pointer port bit (typically bit 8)
    uint16_t lastGalvoX_ = 0x8000;    // Last known X galvo position (for gotoXY distance)
    uint16_t lastGalvoY_ = 0x8000;    // Last known Y galvo position (for gotoXY distance)

    // --- Status polling ---
    QTimer pollTimer_;
    int pollIntervalMs_ = 100;

    // --- Internal helpers ---
    void setConnectionState(ConnectionState s);

    // USB I/O
    bool usbWrite(const uint8_t *data, int len);
    QVector<uint16_t> usbWriteRead(const uint8_t *data, int len);

    // Single command wrapper
    QVector<uint16_t> command(uint16_t cmd,
                               uint16_t v1 = 0, uint16_t v2 = 0,
                               uint16_t v3 = 0, uint16_t v4 = 0, uint16_t v5 = 0);

    // List command buffer management
    void listNew();                     // Allocate a new list packet
    void listWrite(uint16_t cmd,
                   uint16_t v1 = 0, uint16_t v2 = 0,
                   uint16_t v3 = 0, uint16_t v4 = 0, uint16_t v5 = 0);
    void listEnd();                     // Flush the current list packet to USB
    void listEndOfList();               // Write EndOfList marker + flush

    // Initialization sequence
    bool initLaser();

    // Status queries
    bool isBusy();
    bool isReady();
    void waitIdle();
    void waitReady();

    // Port control
    void portOn(int bit);
    void portOff(int bit);
    void writePort();

    // Mode transitions
    void rapidMode();
    void programMode();
    void lightMode();
};

} // namespace laserapp
