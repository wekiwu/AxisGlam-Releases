// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// newly_controller.cpp — NewlyDraw / RayLaser controller implementation.
//
// Uses USB (VID 0x0471, PID 0x0999) with semi-colon delimited HPGL-like
// ASCII commands.  Three-step write protocol: length → confirm → data.

#include "newly_controller.h"
#include "controller_registry.h"

#include <QDebug>
#include <QThread>

namespace laserapp {

// ── USB constants ───────────────────────────────────────────────────────
namespace {
constexpr uint16_t NEWLY_VID = 0x0471;   // Philips chip
constexpr uint16_t NEWLY_PID = 0x0999;
}

// ── Constructor / destructor ────────────────────────────────────────────

NewlyController::NewlyController(QObject *parent)
    : LaserController(parent)
{
    pollTimer_.setInterval(250);
    connect(&pollTimer_, &QTimer::timeout, this, &NewlyController::onPollTimer);
}

NewlyController::~NewlyController()
{
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps NewlyController::capabilities() const
{
    return ControllerCap::UsbHid
         | ControllerCap::Homing
         | ControllerCap::PauseResume
         | ControllerCap::StatusPolling
         | ControllerCap::FileUpload
         | ControllerCap::LaserTest
         | ControllerCap::MultiAxis;     // Z-axis
}

// ── Connection ──────────────────────────────────────────────────────────

bool NewlyController::connectUsb(QString *error)
{
    QMutexLocker lock(&usbMutex_);
    if (connState_ == ConnectionState::Connected) return true;
    setConnectionState(ConnectionState::Connecting);

    if (!openUSB()) {
        QString msg = QStringLiteral(
            "Could not open NewlyDraw USB device (VID=0x%1, PID=0x%2). "
            "Check USB cable, drivers, and permissions.")
            .arg(NEWLY_VID, 4, 16, QChar('0'))
            .arg(NEWLY_PID, 4, 16, QChar('0'));
        if (error) *error = msg;
        setConnectionState(ConnectionState::Error);
        emit logMessage(msg);
        return false;
    }

    setConnectionState(ConnectionState::Connected);
    pollTimer_.start();
    emit logMessage(QStringLiteral("NewlyDraw controller connected"));

    // Initialize laser with default settings
    sendNewlyCommand(buildCommand(QStringLiteral("BT1")));   // board type
    if (pwmEnabled_)
        sendNewlyCommand(buildCommand(QStringLiteral("BC0")));
    return true;
}

void NewlyController::disconnect()
{
    QMutexLocker lock(&usbMutex_);
    pollTimer_.stop();
    closeUSB();
    sending_ = false; paused_ = false;
    setConnectionState(ConnectionState::Disconnected);
    emit logMessage(QStringLiteral("NewlyDraw disconnected"));
}

void NewlyController::setConnectionState(ConnectionState s)
{
    if (connState_ == s) return;
    connState_ = s;
    status_.connection = s;
    emit connectionStateChanged(s);
}

// ── USB stubs ───────────────────────────────────────────────────────────

bool NewlyController::openUSB()
{
    emit logMessage(QStringLiteral(
        "NewlyDraw USB backend stub — connect a pyusb/libusb driver to "
        "enable real hardware control."));
    return false;
}

void NewlyController::closeUSB() { usbHandle_ = nullptr; }

bool NewlyController::writeUSB(const QByteArray &data)
{
    if (!usbHandle_) return false;
    Q_UNUSED(data);
    // Stub: three-step write protocol
    // 1. Write data length as 4 bytes
    // 2. Read confirmation byte
    // 3. Write actual data
    return false;
}

QByteArray NewlyController::readUSB(int maxBytes, int timeoutMs)
{
    Q_UNUSED(maxBytes); Q_UNUSED(timeoutMs);
    return {};
}

// ── Command protocol ────────────────────────────────────────────────────

QByteArray NewlyController::buildCommand(const QString &cmd)
{
    // Commands are semi-colon terminated
    return (cmd + QStringLiteral(";")).toLatin1();
}

bool NewlyController::sendNewlyCommand(const QByteArray &cmd)
{
    QMutexLocker lock(&usbMutex_);
    return writeUSB(cmd);
}

// ── Status ──────────────────────────────────────────────────────────────

void NewlyController::requestStatusReport()
{
    // The Newly device reports status via USB interrupt endpoint.
    // We poll periodically and parse the response.
    QMutexLocker lock(&usbMutex_);
    if (!usbHandle_) return;

    QByteArray resp = readUSB(64, 500);
    if (!resp.isEmpty()) {
        // Parse status — simplified
        status_.stateString = sending_ ? QStringLiteral("Run") : QStringLiteral("Idle");
        status_.job = sending_ ? JobState::Sending : JobState::Idle;
        if (paused_) {
            status_.job = JobState::Paused;
            status_.stateString = QStringLiteral("Hold");
        }
        status_.machineX = currentX_;
        status_.machineY = currentY_;
        status_.machineZ = currentZ_;
        emit statusUpdated(status_);
    }
}

void NewlyController::onPollTimer() { requestStatusReport(); }

// ── Job control ─────────────────────────────────────────────────────────

bool NewlyController::uploadJobFile(const QByteArray &data, const QString &fileName)
{
    Q_UNUSED(fileName);
    QMutexLocker lock(&usbMutex_);
    if (!usbHandle_) return false;

    // The Newly protocol sends the job as semi-colon-delimited commands
    // with a ZED terminator.  The data is expected to already be in
    // the Newly command format.
    bool ok = writeUSB(data);
    if (ok) {
        sending_ = true;
        paused_ = false;
        status_.job = JobState::Sending;
        emit statusUpdated(status_);
        emit logMessage(QStringLiteral("Newly job uploaded (%1 bytes)").arg(data.size()));
    }
    return ok;
}

void NewlyController::cancelJob()
{
    QMutexLocker lock(&usbMutex_);
    sendNewlyCommand(buildCommand(QStringLiteral("ZP")));  // stop/abort
    sending_ = false; paused_ = false;
    status_.job = JobState::Idle;
    emit statusUpdated(status_);
    emit jobFinished(false, QStringLiteral("Cancelled"));
}

bool NewlyController::pause()
{
    sendNewlyCommand(buildCommand(QStringLiteral("PA")));  // pause
    paused_ = true;
    status_.job = JobState::Paused;
    emit statusUpdated(status_);
    return true;
}

bool NewlyController::resume()
{
    sendNewlyCommand(buildCommand(QStringLiteral("PR")));  // resume
    paused_ = false;
    if (sending_) status_.job = JobState::Sending;
    emit statusUpdated(status_);
    return true;
}

bool NewlyController::isSending() const { return sending_; }
bool NewlyController::isPaused() const { return paused_; }

// ── Immediate commands ──────────────────────────────────────────────────

bool NewlyController::sendCommand(const QString &line)
{
    return sendNewlyCommand(buildCommand(line));
}

// ── Motion ──────────────────────────────────────────────────────────────

bool NewlyController::jog(double dx, double dy, double dz, double feedRate)
{
    Q_UNUSED(dz);
    double tgtX = currentX_ + dx;
    double tgtY = currentY_ + dy;

    // Find speed chart entry for acceleration
    double speed = feedRate / 60.0;  // mm/min → mm/s
    int vsVal = qMax(1, static_cast<int>(speed / 10.0));

    QByteArray cmd;
    cmd.append(buildCommand(QStringLiteral("VS%1").arg(vsVal)));
    // Encode absolute position move
    int ix = static_cast<int>(tgtX * hDPI_ / 25.4);
    int iy = static_cast<int>(tgtY * vDPI_ / 25.4);
    cmd.append(buildCommand(QStringLiteral("PD%1,%2").arg(ix).arg(iy)));

    QMutexLocker lock(&usbMutex_);
    bool ok = writeUSB(cmd);
    if (ok) { currentX_ = tgtX; currentY_ = tgtY; }
    return ok;
}

bool NewlyController::home()
{
    QMutexLocker lock(&usbMutex_);
    bool ok = writeUSB(buildCommand(QStringLiteral("PU0,0")));
    if (ok) { currentX_ = 0; currentY_ = 0; }
    return ok;
}

bool NewlyController::setOrigin()
{
    originX_ = currentX_;
    originY_ = currentY_;
    return true;
}

bool NewlyController::goToOrigin()
{
    return jog(originX_ - currentX_, originY_ - currentY_, 0, 6000);
}

bool NewlyController::moveZ(double z_mm, double speed_mm_s)
{
    int vsVal = qMax(1, static_cast<int>(speed_mm_s / 10.0));
    QByteArray cmd;
    cmd.append(buildCommand(QStringLiteral("VS%1").arg(vsVal)));
    int iz = static_cast<int>(z_mm * hDPI_ / 25.4);
    cmd.append(buildCommand(QStringLiteral("ZA%1").arg(iz)));
    QMutexLocker lock(&usbMutex_);
    bool ok = writeUSB(cmd);
    if (ok) currentZ_ = z_mm;
    return ok;
}

// ── Laser test ──────────────────────────────────────────────────────────

bool NewlyController::testFire(double powerPercent, int durationMs)
{
    int pv = static_cast<int>(powerPercent * 2.55);
    QByteArray cmd;
    cmd.append(buildCommand(QStringLiteral("DA%1").arg(pv)));  // power
    cmd.append(buildCommand(QStringLiteral("DW")));             // laser on
    sendNewlyCommand(cmd);
    QThread::msleep(durationMs);
    sendNewlyCommand(buildCommand(QStringLiteral("PU")));       // laser off
    return true;
}

// ── Registration ────────────────────────────────────────────────────────

namespace {
struct NewlyRegistrar {
    NewlyRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("newly"),
            QStringLiteral("NewlyDraw / RayLaser (CO2)"),
            ControllerFamily::DspCO2,
            ControllerCap::UsbHid | ControllerCap::Homing
                | ControllerCap::PauseResume | ControllerCap::StatusPolling
                | ControllerCap::FileUpload | ControllerCap::LaserTest
                | ControllerCap::MultiAxis,
            [](QObject *p) -> std::unique_ptr<LaserController> {
                return std::make_unique<NewlyController>(p);
            }
        });
    }
};
static NewlyRegistrar s_newlyRegistrar;
}

} // namespace laserapp
