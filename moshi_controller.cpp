// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// moshi_controller.cpp — Moshiboard MS10105 controller implementation.

#include "moshi_controller.h"
#include "controller_registry.h"

#include <QDebug>
#include <QThread>

namespace laserapp {

MoshiController::MoshiController(QObject *parent)
    : LaserController(parent)
{
    pollTimer_.setInterval(300);
    connect(&pollTimer_, &QTimer::timeout, this, &MoshiController::onPollTimer);
}

MoshiController::~MoshiController()
{
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps MoshiController::capabilities() const
{
    return ControllerCap::UsbHid
         | ControllerCap::Homing
         | ControllerCap::PauseResume
         | ControllerCap::StatusPolling
         | ControllerCap::LaserTest
         | ControllerCap::FileUpload;
}

// ── Connection ──────────────────────────────────────────────────────────

bool MoshiController::connectUsb(QString *error)
{
    QMutexLocker lock(&usbMutex_);
    if (connState_ == ConnectionState::Connected) return true;
    setConnectionState(ConnectionState::Connecting);

    if (!openCH341()) {
        QString msg = QStringLiteral(
            "Could not open Moshiboard CH341 USB device. "
            "Check USB cable, drivers (Zadig/CH341), and permissions.");
        if (error) *error = msg;
        setConnectionState(ConnectionState::Error);
        emit logMessage(msg);
        return false;
    }

    setConnectionState(ConnectionState::Connected);
    pollTimer_.start();
    emit logMessage(QStringLiteral("Moshiboard connected (MS10105)"));
    return true;
}

void MoshiController::disconnect()
{
    QMutexLocker lock(&usbMutex_);
    pollTimer_.stop();
    closeCH341();
    sending_ = false; paused_ = false;
    setConnectionState(ConnectionState::Disconnected);
    emit logMessage(QStringLiteral("Moshiboard disconnected"));
}

void MoshiController::setConnectionState(ConnectionState s)
{
    if (connState_ == s) return;
    connState_ = s;
    status_.connection = s;
    emit connectionStateChanged(s);
}

// ── USB stubs ───────────────────────────────────────────────────────────

bool MoshiController::openCH341()
{
    emit logMessage(QStringLiteral(
        "Moshiboard USB backend stub — connect a CH341 driver library "
        "to enable real hardware control."));
    return false;
}

void MoshiController::closeCH341() { usbHandle_ = nullptr; }

bool MoshiController::writeUSB(const QByteArray &data)
{
    if (!usbHandle_) return false;
    Q_UNUSED(data);
    return false;
}

QByteArray MoshiController::readUSB(int maxBytes, int timeoutMs)
{
    Q_UNUSED(maxBytes); Q_UNUSED(timeoutMs);
    return {};
}

// ── Status ──────────────────────────────────────────────────────────────

void MoshiController::requestStatusReport()
{
    QMutexLocker lock(&usbMutex_);
    if (!usbHandle_) return;

    writeUSB(moshi::cmdStatusQuery());
    QByteArray resp = readUSB(6, moshi::CH341_TIMEOUT);
    if (!resp.isEmpty()) {
        uint8_t code = static_cast<uint8_t>(resp[0]);
        status_.stateString = moshi::statusString(code);
        if (code == moshi::STATUS_OK) {
            status_.job = sending_ ? JobState::Sending : JobState::Idle;
        } else if (code == moshi::STATUS_PROCESSING) {
            status_.job = JobState::Sending;
        } else if (code == moshi::STATUS_ERROR) {
            status_.job = JobState::Error;
            ControllerAlarm alarm;
            alarm.code = code;
            alarm.message = QStringLiteral("Moshiboard error");
            status_.alarm = alarm;
            emit alarmRaised(alarm);
        }
        emit statusUpdated(status_);
    }
}

void MoshiController::onPollTimer() { requestStatusReport(); }

// ── Job control ─────────────────────────────────────────────────────────

bool MoshiController::uploadJobFile(const QByteArray &data, const QString &fileName)
{
    Q_UNUSED(fileName);
    QMutexLocker lock(&usbMutex_);
    if (!usbHandle_) return false;

    // Send prologue → swizzled data → epilogue
    writeUSB(moshi::cmdPrologue());
    // Send data in chunks
    for (int i = 0; i < data.size(); i += 32) {
        QByteArray chunk = data.mid(i, 32);
        writeUSB(moshi::swizzle(chunk));
    }
    writeUSB(moshi::cmdEpilogue());

    sending_ = true;
    paused_ = false;
    status_.job = JobState::Sending;
    emit statusUpdated(status_);
    emit logMessage(QStringLiteral("Moshi job uploaded (%1 bytes)").arg(data.size()));
    return true;
}

void MoshiController::cancelJob()
{
    QMutexLocker lock(&usbMutex_);
    writeUSB(moshi::cmdAbort());
    sending_ = false; paused_ = false;
    status_.job = JobState::Idle;
    emit statusUpdated(status_);
    emit jobFinished(false, QStringLiteral("Cancelled"));
}

bool MoshiController::pause()
{
    paused_ = true;
    status_.job = JobState::Paused;
    emit statusUpdated(status_);
    return true;
}

bool MoshiController::resume()
{
    paused_ = false;
    if (sending_) status_.job = JobState::Sending;
    emit statusUpdated(status_);
    return true;
}

bool MoshiController::isSending() const { return sending_; }
bool MoshiController::isPaused() const { return paused_; }

// ── Motion ──────────────────────────────────────────────────────────────

bool MoshiController::jog(double dx, double dy, double dz, double feedRate)
{
    Q_UNUSED(dz); Q_UNUSED(feedRate);
    QMutexLocker lock(&usbMutex_);
    double nx = currentX_ + dx, ny = currentY_ + dy;
    bool ok = writeUSB(moshi::cmdMoveTo(nx, ny));
    if (ok) { currentX_ = nx; currentY_ = ny; }
    return ok;
}

bool MoshiController::home()
{
    QMutexLocker lock(&usbMutex_);
    bool ok = writeUSB(moshi::cmdHome());
    if (ok) { currentX_ = 0; currentY_ = 0; }
    return ok;
}

bool MoshiController::testFire(double powerPercent, int durationMs)
{
    QMutexLocker lock(&usbMutex_);
    writeUSB(moshi::cmdSetPower(powerPercent));
    writeUSB(moshi::cmdCutTo(currentX_, currentY_));  // fire in place
    QThread::msleep(durationMs);
    return true;
}

// ── Registration ────────────────────────────────────────────────────────

namespace {
struct MoshiRegistrar {
    MoshiRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("moshi"),
            QStringLiteral("Moshiboard MS10105 (CO2)"),
            ControllerFamily::DspCO2,
            ControllerCap::UsbHid | ControllerCap::Homing
                | ControllerCap::PauseResume | ControllerCap::StatusPolling
                | ControllerCap::FileUpload | ControllerCap::LaserTest,
            [](QObject *p) -> std::unique_ptr<LaserController> {
                return std::make_unique<MoshiController>(p);
            }
        });
    }
};
static MoshiRegistrar s_moshiRegistrar;
}

} // namespace laserapp
