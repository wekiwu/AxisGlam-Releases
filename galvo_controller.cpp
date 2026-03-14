// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
// galvo_controller.cpp — JCZ/BJJCZ galvo laser marking controller backend.
//
// Protocol reference: meerk40t BalorMK module (MIT license)
//   https://github.com/meerk40t/meerk40t/tree/main/meerk40t/balormk
//
// Implements direct USB bulk-transfer communication with JCZ/BJJCZ LMC boards
// (VID 0x9588, PID 0x9899). No vendor SDK/DLL required.
//
// USB transport: uses WinUSB via SetupAPI on Windows.
// The UsbHandle abstraction isolates platform-specific code so the
// controller logic is portable.
//
// Architecture:
//   - Single commands: 12-byte packet → 8-byte response (immediate)
//   - List commands: packed into 0xC00-byte list packets, 256 cmds each
//   - Coordinate system: 0x0000–0xFFFF, center 0x8000
//   - Driver states: Rapid(idle), Light(preview), Program(marking), Raw(debug)

#include "pch.h"
#include "galvo_controller.h"
#include "controller_registry.h"

#include <QDebug>
#include <QThread>
#include <QCoreApplication>
#include <cstring>
#include <cmath>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winusb.h>
#include <SetupAPI.h>
// Link against: SetupAPI.lib, WinUsb.lib
#pragma comment(lib, "SetupAPI.lib")
#pragma comment(lib, "WinUsb.lib")
#endif

namespace laserapp {

using namespace galvo;

// ===========================================================================
// USB Handle — platform-specific USB bulk transfer implementation
// ===========================================================================
struct GalvoController::UsbHandle {
#ifdef Q_OS_WIN
    HANDLE deviceHandle = INVALID_HANDLE_VALUE;
    WINUSB_INTERFACE_HANDLE winUsbHandle = nullptr;
    bool valid = false;
#else
    // Stub for non-Windows — would use libusb on Linux/macOS
    bool valid = false;
#endif

    bool open() {
#ifdef Q_OS_WIN
        // Find device by VID/PID using SetupAPI
        // Device interface GUID for WinUSB devices
        // {DEE824EF-729B-4A0E-9C14-B7117D33A817} is the default WinUSB GUID
        GUID winUsbGuid = { 0xDEE824EF, 0x729B, 0x4A0E,
                            { 0x9C, 0x14, 0xB7, 0x11, 0x7D, 0x33, 0xA8, 0x17 } };

        HDEVINFO devInfo = SetupDiGetClassDevs(&winUsbGuid, nullptr, nullptr,
                                                DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (devInfo == INVALID_HANDLE_VALUE)
            return false;

        SP_DEVICE_INTERFACE_DATA ifData;
        ifData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

        bool found = false;
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &winUsbGuid, i, &ifData); ++i) {
            DWORD reqSize = 0;
            SetupDiGetDeviceInterfaceDetail(devInfo, &ifData, nullptr, 0, &reqSize, nullptr);

            std::vector<uint8_t> buf(reqSize);
            auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA *>(buf.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

            if (!SetupDiGetDeviceInterfaceDetail(devInfo, &ifData, detail, reqSize, nullptr, nullptr))
                continue;

            // Open the device
            deviceHandle = CreateFileW(detail->DevicePath,
                                       GENERIC_READ | GENERIC_WRITE,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       nullptr, OPEN_EXISTING,
                                       FILE_FLAG_OVERLAPPED, nullptr);
            if (deviceHandle == INVALID_HANDLE_VALUE)
                continue;

            // Initialize WinUSB
            if (!WinUsb_Initialize(deviceHandle, &winUsbHandle)) {
                CloseHandle(deviceHandle);
                deviceHandle = INVALID_HANDLE_VALUE;
                continue;
            }

            // Check VID/PID via USB device descriptor
            USB_DEVICE_DESCRIPTOR desc;
            ULONG descLen = 0;
            if (WinUsb_GetDescriptor(winUsbHandle, USB_DEVICE_DESCRIPTOR_TYPE,
                                     0, 0, reinterpret_cast<PUCHAR>(&desc),
                                     sizeof(desc), &descLen)) {
                if (desc.idVendor == USB_VID && desc.idProduct == USB_PID) {
                    found = true;
                    break;
                }
            }

            // Not our device — clean up and try next
            WinUsb_Free(winUsbHandle);
            winUsbHandle = nullptr;
            CloseHandle(deviceHandle);
            deviceHandle = INVALID_HANDLE_VALUE;
        }

        SetupDiDestroyDeviceInfoList(devInfo);

        if (!found)
            return false;

        // Set pipe policies for performance
        ULONG timeout = 1000; // 1 second
        WinUsb_SetPipePolicy(winUsbHandle, USB_EP_WRITE,
                             PIPE_TRANSFER_TIMEOUT, sizeof(timeout), &timeout);
        WinUsb_SetPipePolicy(winUsbHandle, USB_EP_READ,
                             PIPE_TRANSFER_TIMEOUT, sizeof(timeout), &timeout);

        valid = true;
        return true;
#else
        qWarning() << "GalvoController: USB not implemented on this platform";
        return false;
#endif
    }

    void close() {
#ifdef Q_OS_WIN
        if (winUsbHandle) {
            WinUsb_Free(winUsbHandle);
            winUsbHandle = nullptr;
        }
        if (deviceHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(deviceHandle);
            deviceHandle = INVALID_HANDLE_VALUE;
        }
#endif
        valid = false;
    }

    bool write(const uint8_t *data, int len) {
#ifdef Q_OS_WIN
        if (!valid) return false;
        ULONG written = 0;
        return WinUsb_WritePipe(winUsbHandle, USB_EP_WRITE,
                                const_cast<PUCHAR>(data), static_cast<ULONG>(len),
                                &written, nullptr) && static_cast<int>(written) == len;
#else
        Q_UNUSED(data); Q_UNUSED(len);
        return false;
#endif
    }

    int read(uint8_t *buf, int maxLen) {
#ifdef Q_OS_WIN
        if (!valid) return -1;
        ULONG bytesRead = 0;
        if (!WinUsb_ReadPipe(winUsbHandle, USB_EP_READ,
                             buf, static_cast<ULONG>(maxLen),
                             &bytesRead, nullptr))
            return -1;
        return static_cast<int>(bytesRead);
#else
        Q_UNUSED(buf); Q_UNUSED(maxLen);
        return -1;
#endif
    }

    ~UsbHandle() { close(); }
};

// ===========================================================================
// Auto-register with the controller factory
// ===========================================================================
namespace {
struct GalvoRegistrar {
    GalvoRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("galvo"),
            QStringLiteral("Galvo (EZCAD / Fiber)"),
            ControllerFamily::Galvo,
            ControllerCap::UsbHid    | ControllerCap::FileUpload |
            ControllerCap::GalvoXY2  | ControllerCap::LaserTest |
            ControllerCap::StatusPolling | ControllerCap::PauseResume |
            ControllerCap::PositionFeedback | ControllerCap::Framing,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<GalvoController>(parent);
            }
        });
    }
} s_galvoRegistrar;
} // anonymous

// ===========================================================================
// Construction / Destruction
// ===========================================================================
GalvoController::GalvoController(QObject *parent)
    : LaserController(parent)
{
    pollTimer_.setInterval(pollIntervalMs_);
    connect(&pollTimer_, &QTimer::timeout, this, &GalvoController::onPollTimer);
}

GalvoController::~GalvoController() {
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps GalvoController::capabilities() const {
    return ControllerCap::UsbHid    | ControllerCap::FileUpload |
           ControllerCap::GalvoXY2  | ControllerCap::LaserTest |
           ControllerCap::StatusPolling | ControllerCap::PauseResume |
           ControllerCap::PositionFeedback | ControllerCap::Framing;
}

// ===========================================================================
// State helpers
// ===========================================================================
void GalvoController::setConnectionState(ConnectionState s) {
    if (connState_ == s) return;
    connState_ = s;
    emit connectionStateChanged(s);
}

// ===========================================================================
// USB I/O wrappers
// ===========================================================================
bool GalvoController::usbWrite(const uint8_t *data, int len) {
    if (!usb_ || !usb_->valid) return false;
    return usb_->write(data, len);
}

QVector<uint16_t> GalvoController::usbWriteRead(const uint8_t *data, int len) {
    QVector<uint16_t> result;
    if (!usb_ || !usb_->valid) return result;

    if (!usb_->write(data, len))
        return result;

    uint8_t resp[RESPONSE_SIZE] = {};
    int n = usb_->read(resp, RESPONSE_SIZE);
    if (n < RESPONSE_SIZE)
        return result;

    // Unpack 4 little-endian uint16 values from 8-byte response
    result.resize(4);
    for (int i = 0; i < 4; ++i) {
        result[i] = static_cast<uint16_t>(resp[i * 2] | (resp[i * 2 + 1] << 8));
    }
    return result;
}

// ===========================================================================
// Single command — send 12-byte packet, receive 8-byte response
// ===========================================================================
QVector<uint16_t> GalvoController::command(uint16_t cmd,
                                            uint16_t v1, uint16_t v2,
                                            uint16_t v3, uint16_t v4, uint16_t v5) {
    uint8_t pkt[CMD_SIZE];
    packCommand(pkt, cmd, v1, v2, v3, v4, v5);
    return usbWriteRead(pkt, CMD_SIZE);
}

QVector<uint16_t> GalvoController::sendSingleCommand(uint16_t cmd,
                                                       uint16_t v1, uint16_t v2,
                                                       uint16_t v3, uint16_t v4, uint16_t v5) {
    return command(cmd, v1, v2, v3, v4, v5);
}

// ===========================================================================
// List buffer management
// ===========================================================================

// Allocate a new list packet buffer, filled with NOP (EndOfList 0x8002)
void GalvoController::listNew() {
    listBuffer_.resize(LIST_PACKET_SIZE, 0);
    // Pre-fill with NOP commands (EndOfList with zero params)
    for (int i = 0; i < LIST_CMDS_PER_PACKET; ++i) {
        packCommand(listBuffer_.data() + i * CMD_SIZE,
                    NOP_CMD, 0, 0, 0, 0, 0);
    }
    listIndex_ = 0;
}

// Write a single list command into the current list packet.
// If the packet is full, flush it to USB and start a new one.
void GalvoController::listWrite(uint16_t cmd,
                                 uint16_t v1, uint16_t v2,
                                 uint16_t v3, uint16_t v4, uint16_t v5) {
    if (listBuffer_.empty())
        listNew();

    if (listIndex_ >= LIST_CMDS_PER_PACKET) {
        // Packet is full — flush and allocate a new one
        listEnd();
        listNew();
    }

    packCommand(listBuffer_.data() + listIndex_ * CMD_SIZE,
                cmd, v1, v2, v3, v4, v5);
    listIndex_++;
}

// Flush the current list packet to USB
void GalvoController::listEnd() {
    if (listBuffer_.empty()) return;

    // H8 fix: check USB write result — abort marking on failure
    if (!usbWrite(listBuffer_.data(), LIST_PACKET_SIZE)) {
        qWarning() << "GalvoController: USB write failed in listEnd — aborting";
        cancelRequested_ = true;
    }
    listPacketCount_++;
    listBuffer_.clear();
    listIndex_ = 0;
}

// Write EndOfList marker and flush
void GalvoController::listEndOfList() {
    listWrite(ListEndOfList, 0, 0, 0, 0, 0);
    listEnd();
}

// ===========================================================================
// Status queries
// ===========================================================================
bool GalvoController::isBusy() {
    auto resp = command(GetListStatus);
    if (resp.isEmpty()) return true;  // assume busy if we can't read
    return (resp[1] & STATUS_BUSY) != 0;
}

bool GalvoController::isReady() {
    auto resp = command(GetListStatus);
    if (resp.isEmpty()) return false;
    return (resp[1] & STATUS_READY) != 0;
}

void GalvoController::waitIdle() {
    // Poll until not busy, with timeout
    QElapsedTimer timer;
    timer.start();
    while (isBusy() && !cancelRequested_) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (timer.elapsed() > 30000) {
            qWarning() << "GalvoController::waitIdle() — timeout after 30s";
            break;
        }
        QThread::msleep(5);
    }
}

void GalvoController::waitReady() {
    QElapsedTimer timer;
    timer.start();
    while (!isReady() && !cancelRequested_) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (timer.elapsed() > 10000) {
            qWarning() << "GalvoController::waitReady() — timeout after 10s";
            break;
        }
        QThread::msleep(5);
    }
}

// ===========================================================================
// Port control
// ===========================================================================
void GalvoController::portOn(int bit) {
    portBits_ |= static_cast<uint16_t>(1 << bit);
}

void GalvoController::portOff(int bit) {
    portBits_ &= static_cast<uint16_t>(~(1 << bit));
}

void GalvoController::writePort() {
    command(WritePort, portBits_);
}

// ===========================================================================
// Mode transitions (meerk40t driver states)
// ===========================================================================
void GalvoController::rapidMode() {
    if (driverState_ == DriverState::Rapid) return;

    // Ensure any executing list finishes
    waitIdle();

    // Close MO for fiber lasers
    if (source_ == LaserSource::Fiber || source_ == LaserSource::MOPA)
        command(Fiber_SetMo, 0);  // Close MO

    driverState_ = DriverState::Rapid;
}

void GalvoController::programMode() {
    if (driverState_ == DriverState::Program) return;

    // Make sure we're idle first
    if (driverState_ == DriverState::Light)
        rapidMode();

    // Open MO for fiber lasers
    if (source_ == LaserSource::Fiber || source_ == LaserSource::MOPA) {
        command(Fiber_SetMo, 1);  // Open MO
        QThread::msleep(defaults_.delayOpenMo);
    }

    driverState_ = DriverState::Program;
}

void GalvoController::lightMode() {
    if (driverState_ == DriverState::Light) return;

    // If we're in program mode, finish first
    if (driverState_ == DriverState::Program)
        rapidMode();

    driverState_ = DriverState::Light;
}

// ===========================================================================
// Initialization sequence (from meerk40t init_laser)
// ===========================================================================
bool GalvoController::initLaser() {
#ifdef QT_DEBUG
    qDebug() << "GalvoController: Initializing laser...";
#endif

    // 1. Get serial number
    auto sn = command(GetSerialNo);
    if (sn.size() >= 4) {
        serialNumber_ = QString::number((uint32_t(sn[1]) << 16) | sn[2]);
#ifdef QT_DEBUG
        qDebug() << "  Serial number:" << serialNumber_;
#endif
    }

    // 2. Get firmware version
    auto ver = command(GetVersion, 0, 0, 0, 1);
    if (ver.size() >= 4) {
        firmwareVersion_ = QStringLiteral("%1.%2.%3")
                               .arg(ver[1]).arg(ver[2]).arg(ver[3]);
#ifdef QT_DEBUG
        qDebug() << "  Firmware version:" << firmwareVersion_;
#endif
    }

    // 3. Reset controller
    command(Reset);
    QThread::msleep(50);

    // 4. Write correction file (if configured)
    if (!lensConfig_.correctionFile.isEmpty()) {
        // TODO: parse .cor file and send via WriteCorLine / WriteCorTable
#ifdef QT_DEBUG
        qDebug() << "  Correction file:" << lensConfig_.correctionFile
                 << "(loading not yet implemented)";
#endif
    }

    // 5. Enable laser
    command(EnableLaser);

    // 6. Set control mode
    command(SetControlMode, defaults_.controlMode);

    // 7. Set laser mode
    command(SetLaserMode, defaults_.laserMode);

    // 8. Set delay mode
    command(SetDelayMode, defaults_.delayMode);

    // 9. Set timing
    command(SetTiming, defaults_.timingMode);

    // 10. Set standby parameters
    command(SetStandby, defaults_.standbyParam1, defaults_.standbyParam2);

    // 11. Set first pulse killer
    command(SetFirstPulseKiller, defaults_.firstPulseKiller);

    // 12. Set PWM half period
    command(SetPwmHalfPeriod, defaults_.pwmHalfPeriod);

    // 13. Set PWM pulse width
    command(SetPwmPulseWidth, defaults_.pwmPulseWidth);

    // 14. Close MO initially (fiber)
    if (source_ == LaserSource::Fiber || source_ == LaserSource::MOPA)
        command(Fiber_SetMo, 0);

    // 15. Set FPK param 2
    command(SetFpkParam2, defaults_.fpk2_p1, defaults_.fpk2_p2,
            defaults_.fpk2_p3, defaults_.fpk2_p4);

    // 16. Set fly resolution
    command(SetFlyRes, defaults_.flyRes1, defaults_.flyRes2,
            defaults_.flyRes3, defaults_.flyRes4);

    // 17. Enable Z axis
    command(EnableZ);

    // 18. Set analog port 1 (default power reference)
    command(WriteAnalogPort1, 0x07FF);

    // 19. Enable Z axis again (firmware quirk)
    command(EnableZ);

    // 20. Short settling delay
    QThread::msleep(50);

#ifdef QT_DEBUG
    qDebug() << "GalvoController: Initialization complete.";
#endif
    return true;
}

// ===========================================================================
// Connection
// ===========================================================================
bool GalvoController::connectUsb(QString *error) {
    if (connState_ == ConnectionState::Connected) {
        if (error) *error = QStringLiteral("Already connected");
        return false;
    }

    setConnectionState(ConnectionState::Connecting);

    usb_ = std::make_unique<UsbHandle>();
    if (!usb_->open()) {
        usb_.reset();
        setConnectionState(ConnectionState::Disconnected);
        if (error) *error = QStringLiteral(
            "JCZ/BJJCZ galvo board not found (VID 0x9588 / PID 0x9899). "
            "Make sure:\n"
            "  1. The board is connected via USB\n"
            "  2. WinUSB driver is installed (use Zadig if needed)\n"
            "  3. No other software (EZCAD) is using the device");
        return false;
    }

    // Initialize the laser controller
    if (!initLaser()) {
        usb_->close();
        usb_.reset();
        setConnectionState(ConnectionState::Disconnected);
        if (error) *error = QStringLiteral("Failed to initialize galvo controller");
        return false;
    }

    setConnectionState(ConnectionState::Connected);

    // Start status polling
    pollTimer_.start();

    // Update initial status
    status_.stateString = QStringLiteral("Idle");
    status_.job = JobState::Idle;
    emit statusUpdated(status_);

    #ifdef QT_DEBUG
    qDebug() << "GalvoController: Connected — FW" << firmwareVersion_
             << "SN" << serialNumber_;
    #endif
    return true;
}

void GalvoController::disconnect() {
    pollTimer_.stop();

    // Safely shut down laser
    if (usb_ && usb_->valid) {
        if (driverState_ != DriverState::Rapid)
            rapidMode();

        command(DisableLaser);
    }

    usb_.reset();
    driverState_ = DriverState::Rapid;
    paused_ = false;
    listExecuting_ = false;

    status_.stateString = QStringLiteral("Disconnected");
    status_.job = JobState::Idle;

    setConnectionState(ConnectionState::Disconnected);
    emit statusUpdated(status_);
}

// ===========================================================================
// Status polling
// ===========================================================================
void GalvoController::onPollTimer() {
    if (connState_ != ConnectionState::Connected) return;
    if (!usb_ || !usb_->valid) return;

    // Read list status
    auto resp = command(GetListStatus);
    if (resp.isEmpty()) return;

    bool busy = (resp[1] & STATUS_BUSY) != 0;

    if (listExecuting_ && !busy) {
        // Job just finished — disarm laser output port for safety
        portOff(0);
        writePort();

        listExecuting_ = false;
        status_.job = JobState::Idle;
        status_.stateString = QStringLiteral("Idle");
        emit statusUpdated(status_);
        emit jobFinished(true, QStringLiteral("Mark completed successfully"));
    }

    // Read current position
    auto pos = command(GetPositionXY);
    if (pos.size() >= 4) {
        double xMm = (static_cast<int>(pos[1]) - GALVO_CENTER) *
                      lensConfig_.fieldSizeMm / 65535.0;
        double yMm = (static_cast<int>(pos[2]) - GALVO_CENTER) *
                      lensConfig_.fieldSizeMm / 65535.0;
        status_.machineX = xMm;
        status_.machineY = yMm;
    }
}

void GalvoController::requestStatusReport() {
    onPollTimer();
}

// ===========================================================================
// Job control — Mark data
//
// The QByteArray data is expected to be a sequence of simple marking commands:
//   - 'J' x y       — jump (rapid move) to position
//   - 'M' x y       — mark (engrave) to position
//   - 'S' speed      — set speed (mm/s)
//   - 'P' power      — set power (percent)
//   - 'F' freq       — set frequency (kHz)
//   - 'D' delay      — delay (microseconds)
//
// All coordinates are in mm, relative to field center (0, 0).
// This provides a simple, controller-independent job format.
// ===========================================================================
bool GalvoController::sendMarkData(const QByteArray &data) {
    if (connState_ != ConnectionState::Connected) return false;
    if (!usb_ || !usb_->valid) return false;

    // Parse the mark data commands
    QList<QByteArray> lines = data.split('\n');
    if (lines.isEmpty()) return false;

    status_.job = JobState::Sending;
    status_.stateString = QStringLiteral("Running");
    emit statusUpdated(status_);

    // Enter program mode
    programMode();

    // Reset and start a new list
    command(ResetList);
    portOn(0);   // Enable laser output port
    writePort();

    listNew();
    listWrite(ListReadyMark, 0, 0, 0, 0, 0);

    // Set default parameters
    double fieldMm = lensConfig_.fieldSizeMm;
    listWrite(ListJumpSpeed,
              speedToHw(markParams_.speed * 2, fieldMm), 0, 0, 0, 0);
    listWrite(ListMarkSpeed,
              speedToHw(markParams_.speed, fieldMm), 0, 0, 0, 0);
    listWrite(ListMarkFreq,
              freqToHw(markParams_.frequency), 0, 0, 0, 0);
    listWrite(ListMarkPowerRatio,
              powerToHw(markParams_.power), 0, 0, 0, 0);

    // Set delay parameters
    uint16_t jumpDelay = static_cast<uint16_t>(markParams_.jumpDelay / 10);
    uint16_t laserOnDelay = static_cast<uint16_t>(markParams_.laserOnDelay);
    uint16_t laserOffDelay = static_cast<uint16_t>(markParams_.laserOffDelay);
    uint16_t polygonDelay = static_cast<uint16_t>(markParams_.polygonDelay / 10);

    listWrite(ListJumpDelay, jumpDelay, 0, 0, 0, 0);
    listWrite(ListLaserOnDelay, laserOnDelay, 0, 0, 0, 0);
    listWrite(ListLaserOffDelay, laserOffDelay, 0, 0, 0, 0);
    listWrite(ListPolygonDelay, polygonDelay, 0, 0, 0, 0);

    // Parse and convert drawing commands
    for (const QByteArray &line : lines) {
        QByteArray trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;

        char cmd = trimmed.at(0);
        QList<QByteArray> parts = trimmed.mid(1).trimmed().split(' ');

        switch (cmd) {
        case 'J': case 'j': {
            // Jump to position
            if (parts.size() >= 2) {
                double x = parts[0].toDouble();
                double y = parts[1].toDouble();
                // M8 fix: clamp to valid field range to prevent uint16 wrap
                double halfField = fieldMm / 2.0;
                x = qBound(-halfField, x, halfField);
                y = qBound(-halfField, y, halfField);
                uint16_t gx = mmToGalvo(x, fieldMm);
                uint16_t gy = mmToGalvo(y, fieldMm);
                listWrite(ListJumpTo, gx, gy, 0, 0, 0);
            }
            break;
        }
        case 'M': case 'm': {
            // Mark to position
            if (parts.size() >= 2) {
                double x = parts[0].toDouble();
                double y = parts[1].toDouble();
                // M8 fix: clamp to valid field range to prevent uint16 wrap
                double halfField = fieldMm / 2.0;
                x = qBound(-halfField, x, halfField);
                y = qBound(-halfField, y, halfField);
                uint16_t gx = mmToGalvo(x, fieldMm);
                uint16_t gy = mmToGalvo(y, fieldMm);
                listWrite(ListMarkTo, gx, gy, 0, 0, 0);
            }
            break;
        }
        case 'S': case 's': {
            // Set speed
            if (!parts.isEmpty()) {
                double speed = parts[0].toDouble();
                listWrite(ListMarkSpeed, speedToHw(speed, fieldMm), 0, 0, 0, 0);
            }
            break;
        }
        case 'P': case 'p': {
            // Set power
            if (!parts.isEmpty()) {
                double power = parts[0].toDouble();
                listWrite(ListMarkPowerRatio, powerToHw(power), 0, 0, 0, 0);
            }
            break;
        }
        case 'F': case 'f': {
            // Set frequency
            if (!parts.isEmpty()) {
                double freq = parts[0].toDouble();
                listWrite(ListMarkFreq, freqToHw(freq), 0, 0, 0, 0);
            }
            break;
        }
        case 'D': case 'd': {
            // Delay (microseconds)
            if (!parts.isEmpty()) {
                int us = parts[0].toInt();
                uint16_t ticks = static_cast<uint16_t>(us / 10);
                listWrite(ListDelayTime, ticks, 0, 0, 0, 0);
            }
            break;
        }
        case 'L': case 'l': {
            // Laser-on-point: fire at current position for duration (10µs ticks)
            // Used by SSLE subsurface engraving for single-point pulses
            if (!parts.isEmpty()) {
                uint16_t ticks = static_cast<uint16_t>(parts[0].toInt());
                listWrite(ListLaserOnPoint, ticks, 0, 0, 0, 0);
            }
            break;
        }
        case 'Z': case 'z': {
            // Set Z focus depth (mm) — for SSLE subsurface engraving
            if (!parts.isEmpty()) {
                double zMm = parts[0].toDouble();
                // Convert mm to 16-bit DAC value
                // DAC range 0-65535 maps to ±fieldSizeMm/2 by convention
                // For Z-axis, scale relative to field size
                uint16_t zDac = static_cast<uint16_t>(
                    qBound(0.0, (zMm / fieldMm + 0.5) * 65535.0, 65535.0));
                listWrite(ListSetDaZWord, zDac, 0, 0, 0, 0);
            }
            break;
        }
        default:
            // Unknown command — skip
            break;
        }
    }

    // End the list and execute
    listEndOfList();

    command(ExecuteList);
    listExecuting_ = true;

    status_.job = JobState::Sending;
    emit statusUpdated(status_);

    return true;
}

void GalvoController::cancelJob() {
    if (!usb_ || !usb_->valid) return;

    #ifdef QT_DEBUG
    qDebug() << "GalvoController: Cancelling job";
    #endif

    // C6 fix: set cancel flag first so wait loops exit immediately
    cancelRequested_ = true;

    // Stop execution immediately
    command(StopExecute);

    // Close MO (fiber safety)
    if (source_ == LaserSource::Fiber || source_ == LaserSource::MOPA)
        command(Fiber_SetMo, 0);

    // Reset list and send dummy end-of-list
    command(ResetList);
    listNew();
    listEndOfList();

    // Execute the empty list to flush/reset the pipeline (always, per meerk40t)
    command(ExecuteList);

    // Disable laser output port
    portOff(0);
    writePort();

    // Return to idle
    listExecuting_ = false;
    paused_ = false;
    driverState_ = DriverState::Rapid;
    cancelRequested_ = false;  // C6 fix: reset cancel flag

    status_.job = JobState::Idle;
    status_.stateString = QStringLiteral("Idle");
    emit statusUpdated(status_);
    emit jobFinished(false, QStringLiteral("Job cancelled"));
}

bool GalvoController::pause() {
    if (!usb_ || !usb_->valid) return false;
    if (!listExecuting_) return false;

    command(StopList);   // 0x0020 — pause list execution
    paused_ = true;

    status_.stateString = QStringLiteral("Hold");
    emit statusUpdated(status_);
    return true;
}

bool GalvoController::resume() {
    if (!usb_ || !usb_->valid) return false;
    if (!paused_) return false;

    command(RestartList);  // 0x0013 — resume list execution
    paused_ = false;

    status_.stateString = QStringLiteral("Running");
    emit statusUpdated(status_);
    return true;
}

bool GalvoController::isSending() const {
    return listExecuting_;
}

bool GalvoController::isPaused() const {
    return paused_;
}

// ===========================================================================
// Test fire — fire laser at current position for a duration
// ===========================================================================
bool GalvoController::testFire(double powerPercent, int durationMs) {
    if (connState_ != ConnectionState::Connected) return false;
    if (!usb_ || !usb_->valid) return false;

    #ifdef QT_DEBUG
    qDebug() << "GalvoController: Test fire" << powerPercent << "% for"
             << durationMs << "ms";
    #endif

    programMode();

    command(ResetList);
    listNew();
    listWrite(ListReadyMark, 0, 0, 0, 0, 0);

    // Set frequency and power
    listWrite(ListMarkFreq, freqToHw(markParams_.frequency), 0, 0, 0, 0);
    listWrite(ListMarkPowerRatio, powerToHw(powerPercent), 0, 0, 0, 0);

    // Fire at current point for specified duration (10µs ticks, clamped to uint16 max)
    int64_t rawTicks = static_cast<int64_t>(durationMs) * 100;
    uint16_t durTicks = static_cast<uint16_t>((std::min)(rawTicks, int64_t{65535}));
    listWrite(ListLaserOnPoint, durTicks, 0, 0, 0, 0);

    // End delay
    uint16_t endDelayTicks = static_cast<uint16_t>(defaults_.delayEnd / 10);
    listWrite(ListDelayTime, endDelayTicks, 0, 0, 0, 0);

    listEndOfList();

    command(ExecuteList);
    waitIdle();

    rapidMode();
    return true;
}

// ===========================================================================
// Framing — red light preview of bounding box
// ===========================================================================
bool GalvoController::frame(const QRectF &boundingBox, double feedRate) {
    Q_UNUSED(feedRate);
    if (connState_ != ConnectionState::Connected) return false;
    if (!usb_ || !usb_->valid) return false;

    double fieldMm = lensConfig_.fieldSizeMm;

    // Convert bounding box corners to galvo coordinates
    double x1 = boundingBox.left();
    double y1 = boundingBox.top();
    double x2 = boundingBox.right();
    double y2 = boundingBox.bottom();

    uint16_t gx1 = mmToGalvo(x1, fieldMm);
    uint16_t gy1 = mmToGalvo(y1, fieldMm);
    uint16_t gx2 = mmToGalvo(x2, fieldMm);
    uint16_t gy2 = mmToGalvo(y2, fieldMm);

#ifdef QT_DEBUG
    qDebug() << "GalvoController: Frame preview" << boundingBox;
#endif

    lightMode();

    // Enable red pointer (port bit — varies by board, typically bit 8 or custom)
    enableRedPointer(true);

    command(ResetList);
    listNew();
    listWrite(ListReadyMark, 0, 0, 0, 0, 0);

    // Set jump speed for preview
    listWrite(ListJumpSpeed,
              speedToHw(defaults_.defaultRapidSpeed, fieldMm), 0, 0, 0, 0);

    // Trace the bounding box with jumps (no laser firing)
    listWrite(ListJumpTo, gx1, gy1, 0, 0, 0);
    listWrite(ListDelayTime, 100, 0, 0, 0, 0);  // 1ms settle

    listWrite(ListJumpTo, gx2, gy1, 0, 0, 0);
    listWrite(ListDelayTime, 50, 0, 0, 0, 0);

    listWrite(ListJumpTo, gx2, gy2, 0, 0, 0);
    listWrite(ListDelayTime, 50, 0, 0, 0, 0);

    listWrite(ListJumpTo, gx1, gy2, 0, 0, 0);
    listWrite(ListDelayTime, 50, 0, 0, 0, 0);

    listWrite(ListJumpTo, gx1, gy1, 0, 0, 0);
    listWrite(ListDelayTime, 50, 0, 0, 0, 0);

    listEndOfList();

    command(ExecuteList);
    waitIdle();

    enableRedPointer(false);
    rapidMode();

    return true;
}

// ===========================================================================
// Red pointer control
// ===========================================================================
bool GalvoController::enableRedPointer(bool on) {
    if (!usb_ || !usb_->valid) return false;

    // Red pointer is controlled via output port bit (lightPin_, typically bit 8)
    // per meerk40t: port_on(light_pin) / port_off(light_pin) + write_port()
    if (on) {
        portOn(lightPin_);
    } else {
        portOff(lightPin_);
    }
    writePort();
    return true;
}

// ===========================================================================
// Direct galvo position control
// ===========================================================================
bool GalvoController::gotoXY(double xMm, double yMm) {
    if (!usb_ || !usb_->valid) return false;

    uint16_t gx = mmToGalvo(xMm, lensConfig_.fieldSizeMm);
    uint16_t gy = mmToGalvo(yMm, lensConfig_.fieldSizeMm);

    // meerk40t: goto_xy sends distance as first param for move timing
    int dx = static_cast<int>(gx) - static_cast<int>(lastGalvoX_);
    int dy = static_cast<int>(gy) - static_cast<int>(lastGalvoY_);
    uint16_t dist = static_cast<uint16_t>(
        (std::min)(static_cast<int>(std::sqrt(dx * dx + dy * dy)), 65535));

    command(GotoXY, dist, gx, gy);

    lastGalvoX_ = gx;
    lastGalvoY_ = gy;
    return true;
}

bool GalvoController::getPositionXY(double &xMm, double &yMm) {
    if (!usb_ || !usb_->valid) return false;

    auto pos = command(GetPositionXY);
    if (pos.size() < 4) return false;

    xMm = (static_cast<int>(pos[1]) - GALVO_CENTER) *
           lensConfig_.fieldSizeMm / 65535.0;
    yMm = (static_cast<int>(pos[2]) - GALVO_CENTER) *
           lensConfig_.fieldSizeMm / 65535.0;
    return true;
}

} // namespace laserapp
