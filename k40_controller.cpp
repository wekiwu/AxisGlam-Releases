// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// k40_controller.cpp — Lihuiyu M2/M3-Nano (K40) laser controller implementation.
//
// Communicates with the K40 CO2 laser via CH341 USB chip using the
// LHYMicro-GL protocol.  Supports M2-Nano (PPI power) and M3-Nano (PWM).
//
// USB I/O uses WinUSB on Windows and libusb on Linux/macOS.
// When neither USB backend is available the controller still compiles
// but connectUsb() will return false with a descriptive error.

#include "k40_controller.h"
#include "controller_registry.h"

#include <QDebug>
#include <QThread>

// ── Platform USB abstraction ───────────────────────────────────────────
// In a full implementation this would call libusb or WinUSB.  Here we
// provide a portable stub layer so the controller compiles everywhere;
// actual USB calls can be wired in when a CH341 driver DLL is available.

namespace laserapp {

// ── Constructor / destructor ────────────────────────────────────────────

K40Controller::K40Controller(QObject *parent)
    : LaserController(parent)
{
    pollTimer_.setInterval(250);
    connect(&pollTimer_, &QTimer::timeout, this, &K40Controller::onPollTimer);
}

K40Controller::~K40Controller()
{
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

// ── Capabilities ────────────────────────────────────────────────────────

ControllerCaps K40Controller::capabilities() const
{
    return ControllerCap::UsbHid
         | ControllerCap::Homing
         | ControllerCap::PauseResume
         | ControllerCap::StatusPolling
         | ControllerCap::PositionFeedback
         | ControllerCap::LaserTest;
}

// ── Connection ──────────────────────────────────────────────────────────

bool K40Controller::connectUsb(QString *error)
{
    QMutexLocker lock(&usbMutex_);
    if (connState_ == ConnectionState::Connected)
        return true;

    setConnectionState(ConnectionState::Connecting);

    if (!openCH341()) {
        QString msg = QStringLiteral(
            "Could not open CH341 USB device (VID=0x%1, PID=0x%2). "
            "Check USB cable, drivers (Zadig/CH341 driver), and permissions.")
            .arg(k40::CH341_VID, 4, 16, QChar('0'))
            .arg(k40::CH341_PID, 4, 16, QChar('0'));
        if (error) *error = msg;
        setConnectionState(ConnectionState::Error);
        emit logMessage(msg);
        return false;
    }

    setConnectionState(ConnectionState::Connected);
    pollTimer_.start();
    emit logMessage(QStringLiteral("K40 connected (%1)")
                        .arg(k40::boardVariantString(boardVariant_)));

    // Send unlock / init sequence
    writeUSB(k40::cmdUnlock());
    return true;
}

void K40Controller::disconnect()
{
    QMutexLocker lock(&usbMutex_);
    pollTimer_.stop();
    closeCH341();
    sending_ = false;
    paused_ = false;
    setConnectionState(ConnectionState::Disconnected);
    emit logMessage(QStringLiteral("K40 disconnected"));
}

void K40Controller::setConnectionState(ConnectionState s)
{
    if (connState_ == s) return;
    connState_ = s;
    status_.connection = s;
    emit connectionStateChanged(s);
}

// ── USB primitives (stubs — wire to real CH341 driver as needed) ────────

bool K40Controller::openCH341()
{
    // Stub: In production this calls libusb_open_device_with_vid_pid()
    // or WinUSB's CreateFile + WinUsb_Initialize.
    //
    // For now, always fail so no one accidentally fires a laser
    // without proper USB backend wiring:
    emit logMessage(QStringLiteral(
        "K40 USB backend stub — connect a CH341 driver library (libusb/WinUSB) "
        "to enable real hardware control."));
    return false;
}

void K40Controller::closeCH341()
{
    // Stub: libusb_close / WinUsb_Free
    usbHandle_ = nullptr;
}

bool K40Controller::writeUSB(const QByteArray &data)
{
    if (!usbHandle_) return false;
    Q_UNUSED(data);
    // Stub: libusb_bulk_transfer(..., epOut_, ...)
    return false;
}

QByteArray K40Controller::readUSB(int maxBytes, int timeoutMs)
{
    Q_UNUSED(maxBytes);
    Q_UNUSED(timeoutMs);
    // Stub: libusb_bulk_transfer(..., epIn_, ...)
    return {};
}

bool K40Controller::sendRawPacket(const QByteArray &data)
{
    QMutexLocker lock(&usbMutex_);
    return writeUSB(data);
}

// ── Status polling ──────────────────────────────────────────────────────

void K40Controller::requestStatusReport()
{
    QMutexLocker lock(&usbMutex_);
    if (!usbHandle_) return;

    writeUSB(k40::cmdStatusQuery());
    QByteArray resp = readUSB(6, k40::CH341_TIMEOUT);
    if (!resp.isEmpty()) {
        auto ks = k40::parseStatusByte(static_cast<uint8_t>(resp[0]));
        status_.stateString = ks.busy ? QStringLiteral("Run") : QStringLiteral("Idle");
        status_.job = ks.busy ? JobState::Sending : JobState::Idle;
        if (ks.paused) {
            status_.job = JobState::Paused;
            status_.stateString = QStringLiteral("Hold");
        }
        if (ks.eStop || ks.lidOpen || ks.waterProtect) {
            ControllerAlarm alarm;
            if (ks.eStop) { alarm.code = 1; alarm.message = QStringLiteral("Emergency stop"); }
            else if (ks.lidOpen) { alarm.code = 2; alarm.message = QStringLiteral("Lid open"); }
            else { alarm.code = 3; alarm.message = QStringLiteral("Water protect"); }
            status_.alarm = alarm;
            emit alarmRaised(alarm);
        }
        emit statusUpdated(status_);
    }
}

void K40Controller::onPollTimer()
{
    requestStatusReport();
}

// ── Job control ─────────────────────────────────────────────────────────

bool K40Controller::sendProgram(const QString &programText, int startLine)
{
    Q_UNUSED(startLine);
    // Convert the G-code text into K40 LHYMicro-GL packets.
    // For the K40 the GCode exporter would ideally produce native K40
    // byte streams.  As a bridging measure we accept raw K40 protocol
    // data passed as the "program".
    jobData_ = programText.toLatin1();
    jobOffset_ = 0;
    sending_ = true;
    paused_ = false;
    status_.job = JobState::Sending;
    emit statusUpdated(status_);
    emit logMessage(QStringLiteral("K40 job started (%1 bytes)").arg(jobData_.size()));

    // Stream packets in small chunks from the poll timer
    return true;
}

bool K40Controller::uploadJobFile(const QByteArray &data, const QString &fileName)
{
    Q_UNUSED(fileName);
    jobData_ = data;
    jobOffset_ = 0;
    sending_ = true;
    paused_ = false;
    status_.job = JobState::Sending;
    emit statusUpdated(status_);
    return true;
}

void K40Controller::cancelJob()
{
    QMutexLocker lock(&usbMutex_);
    writeUSB(k40::cmdReset());
    sending_ = false;
    paused_ = false;
    jobData_.clear();
    status_.job = JobState::Idle;
    emit statusUpdated(status_);
    emit jobFinished(false, QStringLiteral("Cancelled"));
}

bool K40Controller::pause()
{
    paused_ = true;
    status_.job = JobState::Paused;
    emit statusUpdated(status_);
    return true;
}

bool K40Controller::resume()
{
    paused_ = false;
    if (sending_)
        status_.job = JobState::Sending;
    emit statusUpdated(status_);
    return true;
}

bool K40Controller::isSending() const { return sending_; }
bool K40Controller::isPaused()  const { return paused_; }

// ── Immediate commands ──────────────────────────────────────────────────

bool K40Controller::sendCommand(const QString &line)
{
    QMutexLocker lock(&usbMutex_);
    return writeUSB(line.toLatin1());
}

// ── Motion ──────────────────────────────────────────────────────────────

bool K40Controller::jog(double dx, double dy, double dz, double feedRate)
{
    Q_UNUSED(dz);
    QMutexLocker lock(&usbMutex_);
    double nx = currentX_ + dx;
    double ny = currentY_ + dy;
    auto pkt = k40::cmdMoveAbsolute(nx, ny, feedRate / 60.0); // feed in mm/min
    bool ok = writeUSB(pkt);
    if (ok) { currentX_ = nx; currentY_ = ny; }
    return ok;
}

bool K40Controller::home()
{
    QMutexLocker lock(&usbMutex_);
    bool ok = writeUSB(k40::cmdHome());
    if (ok) { currentX_ = 0; currentY_ = 0; }
    return ok;
}

bool K40Controller::setOrigin()
{
    originX_ = currentX_;
    originY_ = currentY_;
    return true;
}

bool K40Controller::goToOrigin()
{
    return jog(originX_ - currentX_, originY_ - currentY_, 0, 6000);
}

bool K40Controller::unlock()
{
    QMutexLocker lock(&usbMutex_);
    return writeUSB(k40::cmdUnlock());
}

// ── Laser test ──────────────────────────────────────────────────────────

bool K40Controller::testFire(double powerPercent, int durationMs)
{
    QMutexLocker lock(&usbMutex_);
    int ppi = static_cast<int>(powerPercent * 10.0); // 0–100% → 0–1000 PPI
    writeUSB(k40::framePacket(k40::encodePPI(ppi)));
    writeUSB(k40::cmdLaserOn());
    QThread::msleep(durationMs);
    writeUSB(k40::cmdLaserOff());
    return true;
}

void K40Controller::setLaserPower(int ppiOrPercent)
{
    laserPower_ = ppiOrPercent;
    QMutexLocker lock(&usbMutex_);
    writeUSB(k40::framePacket(k40::encodePPI(laserPower_)));
}

// ── Registration ────────────────────────────────────────────────────────

namespace {
struct K40Registrar {
    K40Registrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("k40"),
            QStringLiteral("K40 / Lihuiyu M2/M3-Nano"),
            ControllerFamily::DspCO2,
            ControllerCap::UsbHid | ControllerCap::Homing
                | ControllerCap::PauseResume | ControllerCap::StatusPolling
                | ControllerCap::LaserTest,
            [](QObject *p) -> std::unique_ptr<LaserController> {
                return std::make_unique<K40Controller>(p);
            }
        });
    }
};
static K40Registrar s_k40Registrar;
}

} // namespace laserapp
