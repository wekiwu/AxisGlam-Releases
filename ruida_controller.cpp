// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
// ruida_controller.cpp — Ruida DSP controller implementation.
//
// Protocol ported from meerk40t (MIT license) by meerk40t contributors.
// https://github.com/meerk40t/meerk40t
//
// Implements:
//   - Swizzle (LUT-based) byte encoding/decoding
//   - UDP transport with checksum framing (send 50200, listen 40200)
//   - USB serial transport (FTDI VID 0x0403 / PID 0x6001, no checksums)
//   - ENQ/ACK handshake for connection validation
//   - Status polling (machine status, position, bed size)
//   - Process control (start, stop, pause, resume)
//   - Jog via keydown/keyup commands
//   - Homing (REF_POINT_2 = machine zero)
//   - Framing (rapid rectangle trace)
//   - Test-fire pulse

#include "pch.h"
#include "ruida_controller.h"
#include "controller_registry.h"

#include <QUdpSocket>
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
#include <QSerialPortInfo>
#endif
#include <QNetworkDatagram>
#include <QEventLoop>
#include <QCoreApplication>
#include <QRectF>
#include <QDebug>
#include <QThread>

namespace laserapp {

using namespace ruida;

// ===========================================================================
// Auto-register with the controller factory
// ===========================================================================
namespace {
struct RuidaRegistrar {
    RuidaRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("ruida"),
            QStringLiteral("Ruida DSP (CO2)"),
            ControllerFamily::DspCO2,
            ControllerCap::SerialTransport | ControllerCap::TcpTransport |
            ControllerCap::UdpTransport   | ControllerCap::UsbHid |
            ControllerCap::UDisk          | ControllerCap::FileUpload |
            ControllerCap::Framing        | ControllerCap::Homing |
            ControllerCap::Jogging        | ControllerCap::PauseResume |
            ControllerCap::StatusPolling  | ControllerCap::PositionFeedback |
            ControllerCap::LaserTest,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<RuidaController>(parent);
            }
        });
    }
} s_ruidaRegistrar;
} // anonymous

// ===========================================================================
// Construction / Destruction
// ===========================================================================
RuidaController::RuidaController(QObject *parent)
    : LaserController(parent)
{
    rebuildLUTs();

    connect(&pollTimer_, &QTimer::timeout, this, &RuidaController::onPollTimer);
    connect(&timeoutTimer_, &QTimer::timeout, this, &RuidaController::onTimeoutCheck);
}

RuidaController::~RuidaController() {
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps RuidaController::capabilities() const {
    return ControllerCap::SerialTransport | ControllerCap::TcpTransport |
           ControllerCap::UdpTransport   | ControllerCap::UsbHid |
           ControllerCap::UDisk          | ControllerCap::FileUpload |
           ControllerCap::Framing        | ControllerCap::Homing |
           ControllerCap::Jogging        | ControllerCap::PauseResume |
           ControllerCap::StatusPolling  | ControllerCap::PositionFeedback |
           ControllerCap::LaserTest;
}

void RuidaController::setMagicKey(uint8_t magic) {
    magic_ = magic;
    rebuildLUTs();
}

void RuidaController::rebuildLUTs() {
    buildSwizzleLUTs(magic_, encLut_, decLut_);
}

// ===========================================================================
// Connection state management
// ===========================================================================
void RuidaController::setConnectionState(ConnectionState s) {
    if (connState_ == s) return;
    connState_ = s;
    emit connectionStateChanged(connState_);
}

// ===========================================================================
// Port enumeration — list serial ports that match FTDI VID/PID
// ===========================================================================
QStringList RuidaController::availablePorts() const {
    QStringList result;
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    const auto ports = QSerialPortInfo::availablePorts();
    for (const auto &info : ports) {
        // Ruida boards use FTDI FT232 chips
        if (info.vendorIdentifier() == 0x0403 && info.productIdentifier() == 0x6001) {
            result << info.portName();
        }
    }
    // Also include any port that mentions "CH340" or "Prolific" (common clones)
    for (const auto &info : ports) {
        if ((info.description().contains(QStringLiteral("CH340"), Qt::CaseInsensitive) ||
             info.description().contains(QStringLiteral("Prolific"), Qt::CaseInsensitive)) &&
            !result.contains(info.portName())) {
            result << info.portName();
        }
    }
#endif
    return result;
}

// ===========================================================================
// Connect via Serial (USB FTDI)
// ===========================================================================
bool RuidaController::connectSerial(const QString &port, int baudRate, QString *error) {
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    disconnect();

    serial_ = new QSerialPort(this);
    serial_->setPortName(port);
    serial_->setBaudRate(baudRate > 0 ? baudRate : 9600);
    serial_->setDataBits(QSerialPort::Data8);
    serial_->setParity(QSerialPort::NoParity);
    serial_->setStopBits(QSerialPort::OneStop);
    serial_->setFlowControl(QSerialPort::NoFlowControl);

    if (!serial_->open(QIODevice::ReadWrite)) {
        if (error) *error = serial_->errorString();
        delete serial_;
        serial_ = nullptr;
        return false;
    }

    connect(serial_, &QSerialPort::readyRead, this, &RuidaController::onSerialReadyRead);

    transportType_ = TransportType::Serial;
    setConnectionState(ConnectionState::Connecting);

    // Serial Ruida: no handshake needed for USB serial, just send data.
    // But we still try ENQ to confirm the device is there.
    serial_->write(QByteArray(1, static_cast<char>(CMD_ENQ)));
    serial_->flush();

    // Give it a moment to respond
    if (serial_->waitForReadyRead(2000)) {
        QByteArray resp = serial_->readAll();
        if (!resp.isEmpty() && static_cast<uint8_t>(resp[0]) == CMD_ACK) {
            setConnectionState(ConnectionState::Connected);
            startPolling();
            return true;
        }
    }

    // Even without ACK, some Ruida serial boards just accept commands.
    // Consider connected if the port opened OK.
    qWarning() << "[Ruida] No ACK from serial, but port is open. Proceeding.";
    setConnectionState(ConnectionState::Connected);
    startPolling();
    return true;
#else
    Q_UNUSED(port); Q_UNUSED(baudRate);
    if (error) *error = QStringLiteral("Qt SerialPort module not available");
    return false;
#endif
}

// ===========================================================================
// Connect via UDP (primary Ruida network transport)
// ===========================================================================
bool RuidaController::connectTcp(const QString &host, quint16 port, QString *error) {
    // Despite the method name (from the base class), Ruida uses UDP, not TCP.
    // The host parameter is the Ruida board's IP address.
    disconnect();

    remoteAddr_ = QHostAddress(host);
    remotePort_ = (port > 0) ? port : UDP_SEND_PORT;
    listenPort_ = UDP_LISTEN_PORT;

    // Create listen socket (for replies from the Ruida board)
    udpListen_ = new QUdpSocket(this);
    if (!udpListen_->bind(QHostAddress::Any, listenPort_)) {
        // Try an ephemeral port if 40200 is busy
        if (!udpListen_->bind(QHostAddress::Any, 0)) {
            if (error) *error = QStringLiteral("Cannot bind UDP listen: ") + udpListen_->errorString();
            delete udpListen_;
            udpListen_ = nullptr;
            return false;
        }
        listenPort_ = udpListen_->localPort();
    }
    connect(udpListen_, &QUdpSocket::readyRead, this, &RuidaController::onUdpReadyRead);

    // Create send socket
    udpSend_ = new QUdpSocket(this);

    // Create jog/interface port sockets (50207 / 40207)
    udpJogSend_ = new QUdpSocket(this);
    udpJogListen_ = new QUdpSocket(this);
    if (!udpJogListen_->bind(QHostAddress::Any, UDP_JOG_LISTEN_PORT)) {
        // Non-fatal: jog will fall back to data port
        qWarning() << "[Ruida] Cannot bind jog listen port 40207:" << udpJogListen_->errorString();
        delete udpJogListen_;
        udpJogListen_ = nullptr;
    }

    transportType_ = TransportType::Udp;
    setConnectionState(ConnectionState::Connecting);

    // Perform ENQ handshake
    if (!performHandshake()) {
        if (error) *error = QStringLiteral("Ruida did not respond to ENQ handshake at %1:%2")
                                .arg(host).arg(remotePort_);
        disconnect();
        return false;
    }

    setConnectionState(ConnectionState::Connected);
    startPolling();
    return true;
}

// ===========================================================================
// Connect via USB HID (fallback — just wraps serial for now)
// ===========================================================================
bool RuidaController::connectUsb(QString *error) {
    // Try to auto-detect the FTDI port
    QStringList ports = availablePorts();
    if (ports.isEmpty()) {
        if (error) *error = QStringLiteral("No Ruida USB device found (FTDI VID:0403 PID:6001)");
        return false;
    }
    return connectSerial(ports.first(), 9600, error);
}

// ===========================================================================
// Disconnect
// ===========================================================================
void RuidaController::disconnect() {
    stopPolling();

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    if (serial_) {
        serial_->close();
        delete serial_;
        serial_ = nullptr;
    }
#endif
    if (udpSend_) {
        delete udpSend_;
        udpSend_ = nullptr;
    }
    if (udpListen_) {
        udpListen_->close();
        delete udpListen_;
        udpListen_ = nullptr;
    }
    if (udpJogSend_) {
        delete udpJogSend_;
        udpJogSend_ = nullptr;
    }
    if (udpJogListen_) {
        udpJogListen_->close();
        delete udpJogListen_;
        udpJogListen_ = nullptr;
    }

    transportType_ = TransportType::None;
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    serialBuf_.clear();
#endif
    hsState_ = HandshakeState::Idle;
    jobSending_ = false;
    jobPaused_ = false;

    setConnectionState(ConnectionState::Disconnected);
}

// ===========================================================================
// Handshake: send ENQ (0xCE), expect ACK (0xCC)
// ===========================================================================
bool RuidaController::performHandshake() {
    // Build ENQ packet
    QByteArray enqData(1, static_cast<char>(CMD_ENQ));

    for (int attempt = 0; attempt < 3; ++attempt) {
        if (transportType_ == TransportType::Udp && udpSend_) {
            QByteArray packet = buildUdpPacket(enqData, encLut_);
            udpSend_->writeDatagram(packet, remoteAddr_, remotePort_);

            // Wait for response
            if (udpListen_ && udpListen_->waitForReadyRead(1500)) {
                while (udpListen_->hasPendingDatagrams()) {
                    QNetworkDatagram dg = udpListen_->receiveDatagram();
                    QByteArray raw = dg.data();
                    if (raw.size() >= 3) {
                        // Skip 2-byte checksum, unswizzle
                        QByteArray payload = ruida::unswizzle(raw.mid(2), decLut_);
                        if (!payload.isEmpty() && static_cast<uint8_t>(payload[0]) == CMD_ACK) {
                            lastResponseTime_.start();
                            return true;
                        }
                    }
                }
            }
        }
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
        else if (transportType_ == TransportType::Serial && serial_) {
            serial_->write(enqData);
            serial_->flush();
            if (serial_->waitForReadyRead(1500)) {
                QByteArray resp = serial_->readAll();
                if (!resp.isEmpty() && static_cast<uint8_t>(resp[0]) == CMD_ACK) {
                    lastResponseTime_.start();
                    return true;
                }
            }
        }
#endif
        qWarning() << "[Ruida] Handshake attempt" << (attempt + 1) << "failed, retrying...";
    }
    return false;
}

// ===========================================================================
// Send raw command bytes (framed for the active transport)
// ===========================================================================
bool RuidaController::sendRaw(const QByteArray &cmdData) {
    if (connState_ != ConnectionState::Connected)
        return false;

    if (transportType_ == TransportType::Udp && udpSend_) {
        // UDP: swizzle + checksum framing
        QByteArray packet = buildUdpPacket(cmdData, encLut_);
        qint64 written = udpSend_->writeDatagram(packet, remoteAddr_, remotePort_);
        return written == packet.size();
    }
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    else if (transportType_ == TransportType::Serial && serial_) {
        // Serial: swizzle only, no checksum, no framing
        QByteArray swizzled = ruida::swizzle(cmdData, encLut_);
        return serial_->write(swizzled) == swizzled.size();
    }
#endif
    return false;
}

// ===========================================================================
// Send command and wait for ACK
// ===========================================================================
bool RuidaController::sendAndAck(const QByteArray &cmdData, int timeoutMs) {
    if (!sendRaw(cmdData))
        return false;

    // For UDP, we expect an ACK reply
    if (transportType_ == TransportType::Udp && udpListen_) {
        hsState_ = HandshakeState::AckPending;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            if (udpListen_->waitForReadyRead(100)) {
                while (udpListen_->hasPendingDatagrams()) {
                    QNetworkDatagram dg = udpListen_->receiveDatagram();
                    QByteArray raw = dg.data();
                    if (raw.size() >= 3) {
                        QByteArray payload = ruida::unswizzle(raw.mid(2), decLut_);
                        if (!payload.isEmpty() && static_cast<uint8_t>(payload[0]) == CMD_ACK) {
                            hsState_ = HandshakeState::Idle;
                            lastResponseTime_.start();
                            return true;
                        }
                    }
                }
            }
        }
        hsState_ = HandshakeState::Idle;
        qWarning() << "[Ruida] No ACK within" << timeoutMs << "ms";
        return false;
    }

    // Serial doesn't use ACK protocol
    return true;
}

// ===========================================================================
// Query a setting register and return the decoded reply
// ===========================================================================
QByteArray RuidaController::querySetting(uint8_t memHi, uint8_t memLo, int timeoutMs) {
    QByteArray cmd = buildGetSetting(memHi, memLo);
    if (!sendRaw(cmd))
        return {};

    QByteArray result;

    if (transportType_ == TransportType::Udp && udpListen_) {
        hsState_ = HandshakeState::ReplyPending;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            if (udpListen_->waitForReadyRead(100)) {
                while (udpListen_->hasPendingDatagrams()) {
                    QNetworkDatagram dg = udpListen_->receiveDatagram();
                    QByteArray raw = dg.data();
                    if (raw.size() >= 3) {
                        QByteArray payload = ruida::unswizzle(raw.mid(2), decLut_);
                        // Skip ACK bytes, look for data replies
                        if (!payload.isEmpty()) {
                            uint8_t first = static_cast<uint8_t>(payload[0]);
                            if (first == CMD_ACK) {
                                continue;  // just an ACK, keep waiting for data
                            }
                            result = payload;
                            lastResponseTime_.start();
                            hsState_ = HandshakeState::Idle;
                            return result;
                        }
                    }
                }
            }
        }
        hsState_ = HandshakeState::Idle;
    }
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    else if (transportType_ == TransportType::Serial && serial_) {
        if (serial_->waitForReadyRead(timeoutMs)) {
            QByteArray raw = serial_->readAll();
            // Serial data is swizzled but no checksum header
            result = ruida::unswizzle(raw, decLut_);
        }
    }
#endif
    return result;
}

// ===========================================================================
// UDP incoming data handler
// ===========================================================================
void RuidaController::onUdpReadyRead() {
    while (udpListen_ && udpListen_->hasPendingDatagrams()) {
        QNetworkDatagram dg = udpListen_->receiveDatagram();
        QByteArray raw = dg.data();
        if (raw.size() < 3) continue;

        // Skip 2-byte checksum, unswizzle payload
        QByteArray payload = ruida::unswizzle(raw.mid(2), decLut_);
        lastResponseTime_.start();

        if (payload.isEmpty()) continue;
        handleReply(payload);
    }
}

// ===========================================================================
// Serial incoming data handler
// ===========================================================================
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
void RuidaController::onSerialReadyRead() {
    if (!serial_) return;
    QByteArray raw = serial_->readAll();
    // Unswizzle
    QByteArray payload = ruida::unswizzle(raw, decLut_);
    if (!payload.isEmpty())
        handleReply(payload);
    lastResponseTime_.start();
}
#endif

// ===========================================================================
// Handle reply data (post-unswizzle)
// ===========================================================================
void RuidaController::handleReply(const QByteArray &data) {
    if (data.isEmpty()) return;

    uint8_t first = static_cast<uint8_t>(data[0]);

    // ACK / NAK / ERR
    if (first == CMD_ACK) {
        if (hsState_ == HandshakeState::AckPending)
            hsState_ = HandshakeState::Idle;
        return;
    }
    if (first == CMD_NAK || first == CMD_ERR) {
        qWarning() << "[Ruida] NAK/ERR received:" << Qt::hex << first;
        return;
    }

    // GET_SETTING reply: begins with 0xDA 0x01 + mem(2) + value(5)
    if (first == 0xDA && data.size() >= 2) {
        uint8_t sub = static_cast<uint8_t>(data[1]);
        if (sub == 0x01 && data.size() >= 9) {
            // Decode memory address
            uint8_t memHi = static_cast<uint8_t>(data[2]);
            uint8_t memLo = static_cast<uint8_t>(data[3]);
            const uint8_t *val = reinterpret_cast<const uint8_t*>(data.constData() + 4);

            // Machine status
            if (memHi == MEM_MACHINE_STATUS_0 && memLo == MEM_MACHINE_STATUS_1) {
                uint32_t st = decodeU35(val);
                if (st & STATUS_MOVING) {
                    status_.stateString = QStringLiteral("Run");
                } else {
                    status_.stateString = QStringLiteral("Idle");
                }
                if (st & STATUS_JOB_RUNNING) {
                    status_.job = jobPaused_ ? JobState::Paused : JobState::Sending;
                } else {
                    if (status_.job == JobState::Sending)
                        status_.job = JobState::Idle;
                }
                emit statusUpdated(status_);
            }
            // Current X position
            else if (memHi == MEM_CURRENT_X_0 && memLo == MEM_CURRENT_X_1) {
                status_.machineX = decode32(val) / 1000.0;  // microns → mm
            }
            // Current Y position
            else if (memHi == MEM_CURRENT_Y_0 && memLo == MEM_CURRENT_Y_1) {
                status_.machineY = decode32(val) / 1000.0;
                emit positionUpdated(status_.machineX, status_.machineY, status_.machineZ);
            }
            // Current Z position
            else if (memHi == MEM_CURRENT_Z_0 && memLo == MEM_CURRENT_Z_1) {
                status_.machineZ = decode32(val) / 1000.0;
            }
            // Current U position (rotary)
            else if (memHi == MEM_CURRENT_U_0 && memLo == MEM_CURRENT_U_1) {
                // U-axis stored but not yet exposed in ControllerStatus
#ifdef QT_DEBUG
                qDebug() << "[Ruida] U-axis position:" << decode32(val) / 1000.0 << "mm";
#endif
            }
            // Bed size X
            else if (memHi == MEM_BED_SIZE_X_0 && memLo == MEM_BED_SIZE_X_1) {
                deviceInfo_.workAreaX_mm = decode32(val) / 1000.0;
            }
            // Bed size Y
            else if (memHi == MEM_BED_SIZE_Y_0 && memLo == MEM_BED_SIZE_Y_1) {
                deviceInfo_.workAreaY_mm = decode32(val) / 1000.0;
            }
            // Card ID
            else if (memHi == MEM_CARD_ID_0 && memLo == MEM_CARD_ID_1) {
                deviceInfo_.cardId = decodeU35(val);
                deviceInfo_.model = cardIdToModel(deviceInfo_.cardId);
            }
        }
    }

    // Store reply for synchronous callers
    {
        QMutexLocker lock(&replyMutex_);
        pendingReply_ = data;
    }
    if (hsState_ == HandshakeState::ReplyPending)
        hsState_ = HandshakeState::Idle;
}

// ===========================================================================
// Status polling
// ===========================================================================
void RuidaController::startPolling() {
    statusPhase_ = 0;
    lastResponseTime_.start();
    pollTimer_.start(pollIntervalMs_);
    timeoutTimer_.start(1000);
}

void RuidaController::stopPolling() {
    pollTimer_.stop();
    timeoutTimer_.stop();
}

void RuidaController::onPollTimer() {
    if (connState_ != ConnectionState::Connected) return;

    // Cycle through different status queries each tick
    switch (statusPhase_ % 4) {
    case 0:
        // Machine status
        sendRaw(buildGetSetting(MEM_MACHINE_STATUS_0, MEM_MACHINE_STATUS_1));
        break;
    case 1:
        // Current X position
        sendRaw(buildGetSetting(MEM_CURRENT_X_0, MEM_CURRENT_X_1));
        break;
    case 2:
        // Current Y position
        sendRaw(buildGetSetting(MEM_CURRENT_Y_0, MEM_CURRENT_Y_1));
        break;
    case 3:
        // Keep-alive ENQ
        sendRaw(QByteArray(1, static_cast<char>(CMD_ENQ)));
        break;
    }
    statusPhase_++;
}

void RuidaController::onTimeoutCheck() {
    if (connState_ != ConnectionState::Connected) return;

    if (lastResponseTime_.elapsed() > timeoutMs_) {
        qWarning() << "[Ruida] Communication timeout after" << timeoutMs_ << "ms";
        if (autoReconnect_) {
            // Try to reconnect
            setConnectionState(ConnectionState::Connecting);
            if (performHandshake()) {
                setConnectionState(ConnectionState::Connected);
                lastResponseTime_.start();
            } else {
                setConnectionState(ConnectionState::Error);
                stopPolling();
            }
        } else {
            setConnectionState(ConnectionState::Error);
            stopPolling();
        }
    }
}

// ===========================================================================
// Status request (manual, one-shot)
// ===========================================================================
void RuidaController::requestStatusReport() {
    sendRaw(buildGetSetting(MEM_MACHINE_STATUS_0, MEM_MACHINE_STATUS_1));
    sendRaw(buildGetSetting(MEM_CURRENT_X_0, MEM_CURRENT_X_1));
    sendRaw(buildGetSetting(MEM_CURRENT_Y_0, MEM_CURRENT_Y_1));
}

// ===========================================================================
// Process control
// ===========================================================================
bool RuidaController::pause() {
    bool ok = sendAndAck(buildProcessCmd(CMD_PAUSE_PROCESS_1));
    if (ok) {
        jobPaused_ = true;
        status_.job = JobState::Paused;
        emit statusUpdated(status_);
    }
    return ok;
}

bool RuidaController::resume() {
    bool ok = sendAndAck(buildProcessCmd(CMD_RESUME_PROCESS_1));
    if (ok) {
        jobPaused_ = false;
        status_.job = JobState::Sending;
        emit statusUpdated(status_);
    }
    return ok;
}

void RuidaController::cancelJob() {
    // H4 fix: retry stop command up to 3 times — a single lost UDP packet
    // should not leave the laser running
    bool stopped = false;
    for (int attempt = 0; attempt < 3 && !stopped; ++attempt) {
        stopped = sendAndAck(buildProcessCmd(CMD_STOP_PROCESS_1));
        if (!stopped) {
            qWarning() << "[Ruida] Stop attempt" << (attempt + 1) << "failed, retrying...";
        }
    }
    if (!stopped) {
        qWarning() << "[Ruida] CRITICAL: All stop attempts failed!";
    }
    jobSending_ = false;
    jobPaused_ = false;
    status_.job = JobState::Idle;
    emit statusUpdated(status_);
}

bool RuidaController::isSending() const { return jobSending_; }
bool RuidaController::isPaused() const { return jobPaused_; }

// ===========================================================================
// Job upload — send raw .rd file data in chunks
// ===========================================================================
bool RuidaController::uploadJobFile(const QByteArray &data, const QString &fileName) {
    Q_UNUSED(fileName);
    if (connState_ != ConnectionState::Connected)
        return false;

    jobSending_ = true;
    status_.job = JobState::Sending;
    emit statusUpdated(status_);

    // The data is expected to be a raw Ruida job file (.rd format).
    // We chunk it into UDP_MAX_PAYLOAD-sized pieces.
    int offset = 0;
    while (offset < data.size()) {
        int chunkSize = qMin(static_cast<int>(UDP_MAX_PAYLOAD), data.size() - offset);
        QByteArray chunk = data.mid(offset, chunkSize);

        if (!sendAndAck(chunk, 3000)) {
            qWarning() << "[Ruida] Job upload failed at offset" << offset;
            jobSending_ = false;
            status_.job = JobState::Idle;
            emit statusUpdated(status_);
            return false;
        }
        offset += chunkSize;

        // Update progress
        // Approximate progress: total lines = chunks, sent = chunks so far
        int totalChunks = (data.size() + UDP_MAX_PAYLOAD - 1) / UDP_MAX_PAYLOAD;
        int sentChunks = (offset + UDP_MAX_PAYLOAD - 1) / UDP_MAX_PAYLOAD;
        emit jobProgress(sentChunks, totalChunks);
        QCoreApplication::processEvents();
    }

    // Start the job
    sendAndAck(buildProcessCmd(CMD_START_PROCESS_1));
    jobSending_ = false;
    status_.job = JobState::Sending;
    emit statusUpdated(status_);
    return true;
}

// ===========================================================================
// Immediate command (not typically used for Ruida, but provided for compat)
// ===========================================================================
bool RuidaController::sendCommand(const QString &line) {
    // Parse hex bytes from the string, e.g. "D8 00" for START
    QByteArray cmd;
    const auto parts = line.split(' ', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        bool ok;
        int val = part.toInt(&ok, 16);
        if (!ok) return false;
        cmd.append(static_cast<char>(val));
    }
    if (cmd.isEmpty()) return false;
    return sendAndAck(cmd);
}

// ===========================================================================
// Send raw command on the jog/interface port (50207).
// Falls back to data port if jog port not available.
// ===========================================================================
bool RuidaController::sendJogRaw(const QByteArray &cmdData) {
    if (connState_ != ConnectionState::Connected)
        return false;

    if (transportType_ == TransportType::Udp && udpJogSend_) {
        QByteArray packet = buildUdpPacket(cmdData, encLut_);
        qint64 written = udpJogSend_->writeDatagram(packet, remoteAddr_, UDP_JOG_SEND_PORT);
        return written == packet.size();
    }
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    else if (transportType_ == TransportType::Serial && serial_) {
        // Serial: jog commands go on the same port, just swizzled
        QByteArray swizzled = ruida::swizzle(cmdData, encLut_);
        return serial_->write(swizzled) == swizzled.size();
    }
#endif
    return false;
}

// ===========================================================================
// Jog — uses Ruida interface keydown/keyup commands (0xA5 0x50/0x51)
// Sent on jog port 50207, per meerk40t protocol.
// ===========================================================================
bool RuidaController::jog(double dx, double dy, double dz, double feedRate) {
    Q_UNUSED(feedRate);
    if (connState_ != ConnectionState::Connected)
        return false;

    // Ruida jog simulates the hardware panel buttons.
    // We send keydown on the jog/interface port, wait proportional to
    // distance, then keyup.

    // X axis
    if (qAbs(dx) > 0.01) {
        uint8_t dir = (dx > 0) ? JOG_DIR_X_PLUS : JOG_DIR_X_MINUS;

        sendJogRaw(buildJogKeyDown(dir));
        int delayMs = qMax(50, static_cast<int>(qAbs(dx) * 10));  // rough timing
        QThread::msleep(delayMs);
        sendJogRaw(buildJogKeyUp(dir));
    }

    // Y axis
    if (qAbs(dy) > 0.01) {
        uint8_t dir = (dy > 0) ? JOG_DIR_Y_PLUS : JOG_DIR_Y_MINUS;

        sendJogRaw(buildJogKeyDown(dir));
        int delayMs = qMax(50, static_cast<int>(qAbs(dy) * 10));
        QThread::msleep(delayMs);
        sendJogRaw(buildJogKeyUp(dir));
    }

    // Z axis
    if (qAbs(dz) > 0.01) {
        uint8_t dir = (dz > 0) ? JOG_DIR_Z_UP : JOG_DIR_Z_DOWN;

        sendJogRaw(buildJogKeyDown(dir));
        int delayMs = qMax(50, static_cast<int>(qAbs(dz) * 10));
        QThread::msleep(delayMs);
        sendJogRaw(buildJogKeyUp(dir));
    }

    return true;
}

// ===========================================================================
// Home — send REF_POINT_2 (machine zero) command (0xD8 0x10)
// ===========================================================================
bool RuidaController::home() {
    return sendAndAck(buildRefPointCmd(0x10));
}

// ===========================================================================
// Set user origin — REF_POINT_0 (current position as origin) (0xD8 0x12)
// ===========================================================================
bool RuidaController::setOrigin() {
    return sendAndAck(buildRefPointCmd(0x12));
}

// ===========================================================================
// Go to user origin — REF_POINT_1 (anchor point) (0xD8 0x11)
// ===========================================================================
bool RuidaController::goToOrigin() {
    return sendAndAck(buildRefPointCmd(0x11));
}

// ===========================================================================
// Frame — trace the bounding box on the laser bed.
// Uses the Ruida interface frame command (0xA5 0x53 0x00) on the jog port
// per meerk40t protocol. The controller uses the last-sent bounding box
// (from an uploaded job or from explicit bounds commands) to trace.
//
// If no job has been uploaded yet, we first send the process bounds so the
// controller knows what rectangle to trace, then invoke the interface frame.
// ===========================================================================
bool RuidaController::frame(const QRectF &boundingBox, double feedRate) {
    Q_UNUSED(feedRate);
    if (connState_ != ConnectionState::Connected)
        return false;

    // Convert mm to Ruida device units (microns)
    int32_t x1 = static_cast<int32_t>(boundingBox.left() * 1000.0);
    int32_t y1 = static_cast<int32_t>(boundingBox.top() * 1000.0);
    int32_t x2 = static_cast<int32_t>(boundingBox.right() * 1000.0);
    int32_t y2 = static_cast<int32_t>(boundingBox.bottom() * 1000.0);

    // Send process bounds so the controller knows the rectangle to trace.
    QByteArray bounds;

    // Process top-left: 0xE7 0x03 + x(5) + y(5)
    bounds.append(static_cast<char>(0xE7));
    bounds.append(static_cast<char>(0x03));
    bounds.append(encodeCoord(x1));
    bounds.append(encodeCoord(y1));

    // Process bottom-right: 0xE7 0x07 + x(5) + y(5)
    bounds.append(static_cast<char>(0xE7));
    bounds.append(static_cast<char>(0x07));
    bounds.append(encodeCoord(x2));
    bounds.append(encodeCoord(y2));

    // Send bounds on the data port
    if (!sendAndAck(bounds, 2000)) {
        qWarning() << "[Ruida] Failed to send process bounds for frame";
        return false;
    }

    // Now send the interface frame command on the jog port.
    // 0xA5 0x53 0x00 = run frame (traces the bounding box)
    return sendJogRaw(buildFrameCmd());
}

// ===========================================================================
// Test fire — pulse the laser at a given power for durationMs
// ===========================================================================
bool RuidaController::testFire(double powerPercent, int durationMs) {
    if (connState_ != ConnectionState::Connected)
        return false;

    // Build a minimal job that fires the laser at the current position:
    // Layer 0 settings + a tiny engrave segment

    QByteArray cmd;

    // Set layer 0 max power: 0xC6 0x02 + part(1 byte = 0x00) + power(2)
    cmd.append(static_cast<char>(0xC6));
    cmd.append(static_cast<char>(0x02));
    cmd.append(static_cast<char>(0x00));  // layer 0
    cmd.append(encodePower(powerPercent));

    // Set layer 0 min power (same):
    cmd.append(static_cast<char>(0xC6));
    cmd.append(static_cast<char>(0x05));
    cmd.append(static_cast<char>(0x00));
    cmd.append(encodePower(powerPercent));

    // TODO: A more accurate test-fire would create a full job.
    // For now, just send the power setting and start/stop.
    if (!sendAndAck(cmd))
        return false;

    // Start processing
    sendRaw(buildProcessCmd(CMD_START_PROCESS_1));

    // C5 fix: non-blocking wait that processes events (allows emergency stop)
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < durationMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(10);
    }

    // C5 fix: use sendAndAck for stop with retry — fire-and-forget stop
    // could leave the laser firing if UDP packet is dropped
    bool stopped = sendAndAck(buildProcessCmd(CMD_STOP_PROCESS_1), 2000);
    if (!stopped) {
        qWarning() << "[Ruida] testFire stop failed, retrying...";
        stopped = sendAndAck(buildProcessCmd(CMD_STOP_PROCESS_1), 2000);
        if (!stopped) {
            qWarning() << "[Ruida] CRITICAL: testFire stop retry failed!";
        }
    }

    return true;
}

// ===========================================================================
// Read device info
// ===========================================================================
RuidaController::DeviceInfo RuidaController::readDeviceInfo() {
    if (connState_ != ConnectionState::Connected)
        return deviceInfo_;

    // Query card ID
    querySetting(MEM_CARD_ID_0, MEM_CARD_ID_1, 2000);
    // Query bed size
    querySetting(MEM_BED_SIZE_X_0, MEM_BED_SIZE_X_1, 2000);
    querySetting(MEM_BED_SIZE_Y_0, MEM_BED_SIZE_Y_1, 2000);

    // The replies are handled asynchronously by handleReply(), which
    // populates deviceInfo_. Give it a moment.
    for (int i = 0; i < 10 && deviceInfo_.cardId == 0; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(100);
    }

    return deviceInfo_;
}

} // namespace laserapp
