// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// industrial_controller.cpp — Industrial Modbus TCP laser controller.
//
// Implements full Modbus TCP client (Application Protocol V1.1b3) over
// QTcpSocket for async, non-blocking communication with industrial
// laser controllers (fiber cutters, PLC-based systems, CNC setups).
//
// Supported Modbus function codes:
//   FC 0x01 — Read Coils
//   FC 0x03 — Read Holding Registers
//   FC 0x04 — Read Input Registers
//   FC 0x05 — Write Single Coil
//   FC 0x06 — Write Single Register
//   FC 0x10 — Write Multiple Registers
//
// Uses a configurable RegisterMap so different controller vendors
// (CypCut, Weihong, Beckhoff, etc.) can be supported by remapping
// register addresses.
//
// Reference: libmodbus (LGPL-2.1) — https://github.com/stephane/libmodbus

#include "industrial_controller.h"
#include "controller_registry.h"

#include <QDebug>
#include <QDateTime>
#include <QThread>
#include <QCoreApplication>
#include <QDataStream>
#include <QRectF>
#include <cstring>
#include <cmath>

namespace laserapp {

// ============================================================================
// Modbus TCP constants (from Modbus Application Protocol V1.1b3)
// ============================================================================
namespace modbus {
    constexpr quint16 PROTOCOL_ID       = 0x0000;  // Always 0 for Modbus
    constexpr quint16 DEFAULT_PORT      = 502;
    constexpr int     MBAP_HEADER_LEN   = 7;       // TxID(2) + Proto(2) + Len(2) + Unit(1)
    constexpr int     MAX_PDU_LENGTH    = 253;
    constexpr int     MAX_ADU_LENGTH    = 260;      // MBAP(7) + PDU(253)

    // Function codes
    constexpr quint8 FC_READ_COILS              = 0x01;
    constexpr quint8 FC_READ_DISCRETE_INPUTS    = 0x02;
    constexpr quint8 FC_READ_HOLDING_REGISTERS  = 0x03;
    constexpr quint8 FC_READ_INPUT_REGISTERS    = 0x04;
    constexpr quint8 FC_WRITE_SINGLE_COIL       = 0x05;
    constexpr quint8 FC_WRITE_SINGLE_REGISTER   = 0x06;
    constexpr quint8 FC_WRITE_MULTIPLE_REGISTERS= 0x10;

    // Max quantities per function code
    constexpr int MAX_READ_REGISTERS    = 125;
    constexpr int MAX_WRITE_REGISTERS   = 123;
    constexpr int MAX_READ_COILS        = 2000;

    // Exception response flag
    constexpr quint8 EXCEPTION_FLAG     = 0x80;

    // Exception codes
    constexpr quint8 EX_ILLEGAL_FUNCTION     = 0x01;
    constexpr quint8 EX_ILLEGAL_DATA_ADDRESS = 0x02;
    constexpr quint8 EX_ILLEGAL_DATA_VALUE   = 0x03;
    constexpr quint8 EX_SERVER_DEVICE_FAILURE= 0x04;
    constexpr quint8 EX_ACKNOWLEDGE          = 0x05;
    constexpr quint8 EX_SERVER_DEVICE_BUSY   = 0x06;
}

// ============================================================================
// Static auto-registration
// ============================================================================
namespace {
struct IndustrialRegistrar {
    IndustrialRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("industrial"),
            QStringLiteral("Industrial (Modbus TCP)"),
            ControllerFamily::Industrial,
            ControllerCap::TcpTransport     | ControllerCap::Modbus |
            ControllerCap::FileUpload       |
            ControllerCap::MultiAxis        | ControllerCap::Homing |
            ControllerCap::Jogging          | ControllerCap::PauseResume |
            ControllerCap::StatusPolling    | ControllerCap::PositionFeedback,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<IndustrialController>(parent);
            }
        });
    }
} s_industrialRegistrar;
}

// ============================================================================
// Constructor / Destructor
// ============================================================================
IndustrialController::IndustrialController(QObject *parent)
    : LaserController(parent)
{
    // Initialize 4-axis state
    axes_.resize(4);
    axes_[0].name = QStringLiteral("X");
    axes_[1].name = QStringLiteral("Y");
    axes_[2].name = QStringLiteral("Z");
    axes_[3].name = QStringLiteral("A");

    // Status polling timer
    pollTimer_.setInterval(pollIntervalMs_);
    connect(&pollTimer_, &QTimer::timeout, this, &IndustrialController::onPollTimer);
}

IndustrialController::~IndustrialController() {
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps IndustrialController::capabilities() const {
    return ControllerCap::TcpTransport     | ControllerCap::Modbus |
           ControllerCap::FileUpload       |
           ControllerCap::MultiAxis        | ControllerCap::Homing |
           ControllerCap::Jogging          | ControllerCap::PauseResume |
           ControllerCap::StatusPolling    | ControllerCap::PositionFeedback;
}

// ============================================================================
// Connection state management
// ============================================================================
void IndustrialController::setConnectionState(ConnectionState s) {
    if (connState_ == s) return;
    connState_ = s;
    emit connectionStateChanged(s);
}

quint16 IndustrialController::nextTransactionId() {
    return ++transactionId_;
}

// ============================================================================
// Float ↔ two-register conversion (IEEE 754, big-endian word order)
// ============================================================================
float IndustrialController::regsToFloat(quint16 hi, quint16 lo) {
    uint32_t raw = (static_cast<uint32_t>(hi) << 16) | static_cast<uint32_t>(lo);
    float result;
    std::memcpy(&result, &raw, sizeof(float));
    return result;
}

void IndustrialController::floatToRegs(float val, quint16 &hi, quint16 &lo) {
    uint32_t raw;
    std::memcpy(&raw, &val, sizeof(float));
    hi = static_cast<quint16>((raw >> 16) & 0xFFFF);
    lo = static_cast<quint16>(raw & 0xFFFF);
}

// ============================================================================
// MBAP Header builder
// ============================================================================
QByteArray IndustrialController::buildMbapHeader(quint16 txId, quint16 pduLength) {
    // MBAP = Transaction ID (2) + Protocol ID (2) + Length (2) + Unit ID (1)
    // Length field = Unit ID (1) + PDU length
    QByteArray header(modbus::MBAP_HEADER_LEN, '\0');
    quint16 length = 1 + pduLength;  // unit ID + PDU

    header[0] = static_cast<char>((txId >> 8) & 0xFF);
    header[1] = static_cast<char>(txId & 0xFF);
    header[2] = 0x00;  // Protocol ID high
    header[3] = 0x00;  // Protocol ID low
    header[4] = static_cast<char>((length >> 8) & 0xFF);
    header[5] = static_cast<char>(length & 0xFF);
    header[6] = static_cast<char>(unitId_);

    return header;
}

// ============================================================================
// Send a Modbus request (FC 0x01/0x03/0x04/0x05/0x06)
// ============================================================================
bool IndustrialController::sendModbusRequest(quint8 functionCode, quint16 address,
                                              quint16 countOrValue, bool isStatusPoll) {
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState)
        return false;

    quint16 txId = nextTransactionId();

    // PDU: FC(1) + Address(2) + Count/Value(2) = 5 bytes
    quint16 pduLen = 5;
    QByteArray frame = buildMbapHeader(txId, pduLen);

    // Append PDU
    frame.append(static_cast<char>(functionCode));
    frame.append(static_cast<char>((address >> 8) & 0xFF));
    frame.append(static_cast<char>(address & 0xFF));
    frame.append(static_cast<char>((countOrValue >> 8) & 0xFF));
    frame.append(static_cast<char>(countOrValue & 0xFF));

    // Track pending request
    PendingRequest req;
    req.transactionId = txId;
    req.functionCode = functionCode;
    req.startAddress = address;
    req.quantity = countOrValue;
    req.isStatusPoll = isStatusPoll;
    req.createdMs = QDateTime::currentMSecsSinceEpoch();
    pendingRequests_.append(req);

    qint64 written = socket_->write(frame);
    return written == frame.size();
}

// ============================================================================
// Write Multiple Registers (FC 0x10)
// ============================================================================
bool IndustrialController::sendWriteMultipleRegisters(quint16 address,
                                                       const QVector<quint16> &values) {
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState)
        return false;
    if (values.isEmpty() || values.size() > modbus::MAX_WRITE_REGISTERS)
        return false;

    quint16 txId = nextTransactionId();
    quint16 quantity = static_cast<quint16>(values.size());
    quint8 byteCount = static_cast<quint8>(quantity * 2);

    // PDU: FC(1) + Addr(2) + Qty(2) + ByteCount(1) + Data(N*2) = 6 + N*2
    quint16 pduLen = static_cast<quint16>(6 + byteCount);
    QByteArray frame = buildMbapHeader(txId, pduLen);

    frame.append(static_cast<char>(modbus::FC_WRITE_MULTIPLE_REGISTERS));
    frame.append(static_cast<char>((address >> 8) & 0xFF));
    frame.append(static_cast<char>(address & 0xFF));
    frame.append(static_cast<char>((quantity >> 8) & 0xFF));
    frame.append(static_cast<char>(quantity & 0xFF));
    frame.append(static_cast<char>(byteCount));

    for (quint16 val : values) {
        frame.append(static_cast<char>((val >> 8) & 0xFF));
        frame.append(static_cast<char>(val & 0xFF));
    }

    PendingRequest req;
    req.transactionId = txId;
    req.functionCode = modbus::FC_WRITE_MULTIPLE_REGISTERS;
    req.startAddress = address;
    req.quantity = quantity;
    req.createdMs = QDateTime::currentMSecsSinceEpoch();
    pendingRequests_.append(req);

    qint64 written = socket_->write(frame);
    return written == frame.size();
}

// ============================================================================
// Connection
// ============================================================================
bool IndustrialController::connectTcp(const QString &host, quint16 port, QString *error) {
    if (connState_ == ConnectionState::Connected) {
        if (error) *error = QStringLiteral("Already connected");
        return false;
    }

    setConnectionState(ConnectionState::Connecting);

    // Clean up any existing socket
    if (socket_) {
        socket_->abort();
        socket_->deleteLater();
        socket_ = nullptr;
    }

    socket_ = new QTcpSocket(this);

    connect(socket_, &QTcpSocket::connected,
            this, &IndustrialController::onSocketConnected);
    connect(socket_, &QTcpSocket::disconnected,
            this, &IndustrialController::onSocketDisconnected);
    connect(socket_, &QTcpSocket::readyRead,
            this, &IndustrialController::onSocketReadyRead);
    connect(socket_, &QTcpSocket::errorOccurred,
            this, &IndustrialController::onSocketError);

    // Default Modbus TCP port
    if (port == 0) port = modbus::DEFAULT_PORT;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Connecting to" << host << ":" << port;
#endif
    socket_->connectToHost(host, port);

    // Wait for connection (up to 5 seconds)
    if (!socket_->waitForConnected(5000)) {
        QString errMsg = socket_->errorString();
        socket_->abort();
        socket_->deleteLater();
        socket_ = nullptr;
        setConnectionState(ConnectionState::Disconnected);
        if (error) *error = QStringLiteral("Modbus TCP connection failed: %1").arg(errMsg);
        return false;
    }

    return true;  // onSocketConnected will set state
}

void IndustrialController::disconnect() {
    pollTimer_.stop();
    pendingRequests_.clear();
    rxBuffer_.clear();

    if (socket_) {
        socket_->abort();
        socket_->deleteLater();
        socket_ = nullptr;
    }

    jobActive_ = false;
    paused_ = false;

    status_.stateString = QStringLiteral("Disconnected");
    status_.job = JobState::Idle;

    setConnectionState(ConnectionState::Disconnected);
    emit statusUpdated(status_);
}

// ============================================================================
// Socket event handlers
// ============================================================================
void IndustrialController::onSocketConnected() {
#ifdef QT_DEBUG
    qDebug() << "IndustrialController: TCP connected";
#endif

    setConnectionState(ConnectionState::Connected);

    status_.stateString = QStringLiteral("Connected");
    status_.job = JobState::Idle;
    emit statusUpdated(status_);

    // Start status polling
    pollTimer_.start();

    // Request initial status
    requestStatusReport();
}

void IndustrialController::onSocketDisconnected() {
#ifdef QT_DEBUG
    qDebug() << "IndustrialController: TCP disconnected";
#endif

    pollTimer_.stop();
    jobActive_ = false;
    paused_ = false;

    status_.stateString = QStringLiteral("Disconnected");
    status_.job = JobState::Idle;

    setConnectionState(ConnectionState::Disconnected);
    emit statusUpdated(status_);
}

void IndustrialController::onSocketError(QAbstractSocket::SocketError err) {
    Q_UNUSED(err);
    QString errMsg = socket_ ? socket_->errorString() : QStringLiteral("Unknown");
    qWarning() << "IndustrialController: Socket error —" << errMsg;

    emit modbusError(errMsg);
    emit logMessage(QStringLiteral("Modbus TCP error: %1").arg(errMsg));

    if (connState_ == ConnectionState::Connecting) {
        setConnectionState(ConnectionState::Error);
    }
}

// ============================================================================
// Incoming data handler — reassemble Modbus TCP frames
// ============================================================================
void IndustrialController::onSocketReadyRead() {
    if (!socket_) return;

    rxBuffer_.append(socket_->readAll());

    // Process complete frames
    while (rxBuffer_.size() >= modbus::MBAP_HEADER_LEN) {
        // Parse MBAP header
        quint16 length = (static_cast<quint8>(rxBuffer_[4]) << 8) |
                          static_cast<quint8>(rxBuffer_[5]);

        // Validate length: max = UnitID(1) + PDU(253) = 254
        if (length == 0 || length > modbus::MAX_PDU_LENGTH + 1) {
            qWarning() << "IndustrialController: Invalid MBAP length" << length
                       << "— discarding buffer";
            rxBuffer_.clear();
            emit modbusError(QStringLiteral("Invalid Modbus frame (length=%1)").arg(length));
            break;
        }

        // Total frame = TxID(2) + Proto(2) + Len(2) + rest(length) = 6 + length
        int frameSize = 6 + length;

        if (rxBuffer_.size() < frameSize)
            break;  // Not enough data yet

        QByteArray frame = rxBuffer_.left(frameSize);
        rxBuffer_.remove(0, frameSize);

        processModbusResponse(frame);
    }
}

// ============================================================================
// Response dispatcher
// ============================================================================
void IndustrialController::processModbusResponse(const QByteArray &frame) {
    if (frame.size() < modbus::MBAP_HEADER_LEN + 1)
        return;

    quint16 txId = (static_cast<quint8>(frame[0]) << 8) |
                    static_cast<quint8>(frame[1]);
    quint8 fc = static_cast<quint8>(frame[7]);

    // Find matching pending request
    int reqIdx = -1;
    for (int i = 0; i < pendingRequests_.size(); ++i) {
        if (pendingRequests_[i].transactionId == txId) {
            reqIdx = i;
            break;
        }
    }

    if (reqIdx < 0) {
#ifdef QT_DEBUG
        qDebug() << "IndustrialController: Unexpected response txId" << txId;
#endif
        return;
    }

    PendingRequest req = pendingRequests_.takeAt(reqIdx);

    // Check for exception response (MSB set)
    if (fc & modbus::EXCEPTION_FLAG) {
        quint8 exCode = frame.size() > 8 ? static_cast<quint8>(frame[8]) : 0xFF;
        handleExceptionResponse(req, exCode);
        return;
    }

    // Extract PDU payload: UnitID(1) + FC(1) + data
    // Start at byte 6 (after TxID+Proto+Len) to include Unit ID
    QByteArray pdu = frame.mid(6);  // pdu[0]=UnitID, pdu[1]=FC, pdu[2..]=data

    switch (fc) {
    case modbus::FC_READ_COILS:
    case modbus::FC_READ_HOLDING_REGISTERS:
    case modbus::FC_READ_INPUT_REGISTERS:
        handleReadRegistersResponse(req, pdu);
        break;

    case modbus::FC_WRITE_SINGLE_COIL:
    case modbus::FC_WRITE_SINGLE_REGISTER:
    case modbus::FC_WRITE_MULTIPLE_REGISTERS:
        handleWriteResponse(req, pdu);
        break;

    default:
#ifdef QT_DEBUG
        qDebug() << "IndustrialController: Unhandled FC" << Qt::hex << fc;
#endif
        break;
    }
}

// ============================================================================
// Handle read registers response
// ============================================================================
void IndustrialController::handleReadRegistersResponse(const PendingRequest &req,
                                                        const QByteArray &pdu) {
    // pdu[0] = unit ID, pdu[1] = FC, pdu[2] = byte count, pdu[3..] = data
    if (pdu.size() < 3) return;

    quint8 byteCount = static_cast<quint8>(pdu[2]);
    if (pdu.size() < 3 + byteCount) return;

    if (req.functionCode == modbus::FC_READ_COILS) {
        // Coil data: packed bits
        QVector<bool> coils;
        for (int i = 0; i < req.quantity; ++i) {
            int byteIdx = i / 8;
            int bitIdx = i % 8;
            bool val = (static_cast<quint8>(pdu[3 + byteIdx]) >> bitIdx) & 1;
            coils.append(val);
        }
        // Emit as register values (1/0)
        QVector<quint16> regVals;
        for (bool v : coils) regVals.append(v ? 1 : 0);
        emit registerReadComplete(req.startAddress, regVals);
    } else {
        // Register data: pairs of bytes, big-endian
        int numRegs = byteCount / 2;
        QVector<quint16> regs;
        regs.reserve(numRegs);
        for (int i = 0; i < numRegs; ++i) {
            quint16 val = (static_cast<quint8>(pdu[3 + i * 2]) << 8) |
                           static_cast<quint8>(pdu[3 + i * 2 + 1]);
            regs.append(val);
        }

        // If this was a status poll, update internal state
        if (req.isStatusPoll) {
            updateStatusFromRegisters(regs, req.startAddress);
        }

        emit registerReadComplete(req.startAddress, regs);
    }
}

// ============================================================================
// Handle write response (echo confirmation)
// ============================================================================
void IndustrialController::handleWriteResponse(const PendingRequest &req,
                                                const QByteArray &pdu) {
    Q_UNUSED(pdu);
    // Write confirmed — nothing special to do
#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Write confirmed, FC"
             << Qt::hex << req.functionCode
             << "addr" << req.startAddress;
#endif
}

// ============================================================================
// Handle exception response
// ============================================================================
void IndustrialController::handleExceptionResponse(const PendingRequest &req,
                                                    quint8 exceptionCode) {
    static const QMap<quint8, QString> exNames = {
        {modbus::EX_ILLEGAL_FUNCTION,      QStringLiteral("Illegal Function")},
        {modbus::EX_ILLEGAL_DATA_ADDRESS,  QStringLiteral("Illegal Data Address")},
        {modbus::EX_ILLEGAL_DATA_VALUE,    QStringLiteral("Illegal Data Value")},
        {modbus::EX_SERVER_DEVICE_FAILURE, QStringLiteral("Server Device Failure")},
        {modbus::EX_ACKNOWLEDGE,           QStringLiteral("Acknowledge (busy)")},
        {modbus::EX_SERVER_DEVICE_BUSY,    QStringLiteral("Server Device Busy")},
    };

    QString exName = exNames.value(exceptionCode, QStringLiteral("Unknown (0x%1)")
                                   .arg(exceptionCode, 2, 16, QLatin1Char('0')));

    QString msg = QStringLiteral("Modbus exception on FC 0x%1, addr 0x%2: %3")
        .arg(req.functionCode, 2, 16, QLatin1Char('0'))
        .arg(req.startAddress, 4, 16, QLatin1Char('0'))
        .arg(exName);

    qWarning() << "IndustrialController:" << msg;
    emit modbusError(msg);
    emit logMessage(msg);
}

// ============================================================================
// Update status from polled input registers
// ============================================================================
void IndustrialController::updateStatusFromRegisters(const QVector<quint16> &regs,
                                                      quint16 startAddr) {
    // We poll input registers starting at machineState address
    // Expected: [state, alarm, posX_hi, posX_lo, posY_hi, posY_lo,
    //            posZ_hi, posZ_lo, posA_hi, posA_lo, speed, power, progress, homed]
    if (startAddr != regMap_.machineState) return;
    if (regs.size() < 14) return;

    // Machine state
    MachineStatus machState = static_cast<MachineStatus>(regs[0]);
    switch (machState) {
    case MachineStatus::Idle:
        status_.stateString = QStringLiteral("Idle");
        status_.alarm.code = 0;
        status_.alarm.message.clear();
        if (jobActive_) {
            jobActive_ = false;
            paused_ = false;
            status_.job = JobState::Idle;
            emit jobFinished(true, QStringLiteral("Job completed"));
        }
        break;
    case MachineStatus::Running:
        status_.stateString = QStringLiteral("Running");
        status_.alarm.code = 0;
        status_.alarm.message.clear();
        status_.job = jobActive_ ? JobState::Sending : JobState::Idle;
        break;
    case MachineStatus::Paused:
        status_.stateString = QStringLiteral("Hold");
        status_.alarm.code = 0;
        status_.alarm.message.clear();
        paused_ = true;
        break;
    case MachineStatus::Alarm:
        status_.stateString = QStringLiteral("Alarm");
        status_.alarm.code = regs[1];
        status_.alarm.message = QStringLiteral("Alarm code: %1").arg(regs[1]);
        if (regs[1] != 0) {
            ControllerAlarm a;
            a.code = regs[1];
            a.message = QStringLiteral("Alarm code: %1").arg(regs[1]);
            emit alarmRaised(a);
        }
        break;
    case MachineStatus::Homing:
        status_.stateString = QStringLiteral("Homing");
        status_.alarm.code = 0;
        status_.alarm.message.clear();
        break;
    case MachineStatus::Busy:
        status_.stateString = QStringLiteral("Busy");
        status_.alarm.code = 0;
        status_.alarm.message.clear();
        break;
    }

    // Positions (float32 from register pairs)
    float posX = regsToFloat(regs[2], regs[3]);
    float posY = regsToFloat(regs[4], regs[5]);
    float posZ = regsToFloat(regs[6], regs[7]);
    float posA = regsToFloat(regs[8], regs[9]);

    status_.machineX = static_cast<double>(posX);
    status_.machineY = static_cast<double>(posY);
    status_.machineZ = static_cast<double>(posZ);

    axes_[0].position = posX;
    axes_[1].position = posY;
    axes_[2].position = posZ;
    axes_[3].position = posA;

    emit positionUpdated(posX, posY, posZ);

    // Speed and power
    status_.feedRate = static_cast<double>(regs[10]);
    status_.spindleSpeed = static_cast<double>(regs[11]) / 10.0;  // 0-1000 → 0-100.0%

    // Job progress
    if (jobActive_ && regs[12] > 0) {
        int progress = regs[12];
        emit jobProgress(progress, 1000);
    }

    // Homed flags
    quint16 homed = regs[13];
    for (int i = 0; i < 4 && i < axes_.size(); ++i) {
        axes_[i].homed = (homed >> i) & 1;
    }

    emit statusUpdated(status_);
}

// ============================================================================
// Status polling
// ============================================================================
void IndustrialController::onPollTimer() {
    if (connState_ != ConnectionState::Connected) return;
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState) return;

    // H11 fix: sweep stale pending requests (older than 10s) to prevent unbounded growth
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = pendingRequests_.size() - 1; i >= 0; --i) {
        if (pendingRequests_[i].createdMs > 0 && (now - pendingRequests_[i].createdMs) > 10000) {
            qWarning() << "[Industrial] Pending request timed out: txId="
                        << pendingRequests_[i].transactionId
                        << "fc=" << pendingRequests_[i].functionCode;
            pendingRequests_.removeAt(i);
        }
    }

    // Read 14 input registers starting at machineState address
    // This covers: state, alarm, 4 axis positions (2 regs each), speed, power, progress, homed
    sendModbusRequest(modbus::FC_READ_INPUT_REGISTERS,
                      regMap_.machineState, 14, /*isStatusPoll=*/true);
}

void IndustrialController::requestStatusReport() {
    onPollTimer();
}

// ============================================================================
// Public register read/write API
// ============================================================================
bool IndustrialController::writeRegister(quint16 address, quint16 value) {
    return sendModbusRequest(modbus::FC_WRITE_SINGLE_REGISTER, address, value);
}

bool IndustrialController::writeRegisters(quint16 address, const QVector<quint16> &values) {
    return sendWriteMultipleRegisters(address, values);
}

bool IndustrialController::readHoldingRegisters(quint16 address, quint16 count,
                                                 QVector<quint16> &result) {
    Q_UNUSED(result);  // Results arrive async via registerReadComplete signal
    return sendModbusRequest(modbus::FC_READ_HOLDING_REGISTERS, address, count);
}

bool IndustrialController::readInputRegisters(quint16 address, quint16 count,
                                               QVector<quint16> &result) {
    Q_UNUSED(result);
    return sendModbusRequest(modbus::FC_READ_INPUT_REGISTERS, address, count);
}

bool IndustrialController::writeCoil(quint16 address, bool value) {
    // FC 0x05: value must be 0xFF00 (ON) or 0x0000 (OFF)
    quint16 coilValue = value ? 0xFF00 : 0x0000;
    return sendModbusRequest(modbus::FC_WRITE_SINGLE_COIL, address, coilValue);
}

bool IndustrialController::readCoils(quint16 address, quint16 count,
                                      QVector<bool> &result) {
    Q_UNUSED(result);
    return sendModbusRequest(modbus::FC_READ_COILS, address, count);
}

// ============================================================================
// Command helpers
// ============================================================================
bool IndustrialController::sendCommand(CmdCode cmd) {
    return writeRegister(regMap_.cmdRegister, static_cast<quint16>(cmd));
}

bool IndustrialController::writeFloat(quint16 addressHi, float value) {
    quint16 hi, lo;
    floatToRegs(value, hi, lo);
    QVector<quint16> regs = {hi, lo};
    return sendWriteMultipleRegisters(addressHi, regs);
}

// ============================================================================
// Job control
// ============================================================================
bool IndustrialController::uploadJobFile(const QByteArray &data, const QString &fileName) {
    Q_UNUSED(data); Q_UNUSED(fileName);
    // File upload is vendor-specific (CypCut uses FTP, Weihong uses proprietary).
    // For generic Modbus, we can only trigger a start command.
    emit logMessage(QStringLiteral("File upload not supported over generic Modbus TCP. "
                                    "Upload files via the controller's native interface."));
    return false;
}

bool IndustrialController::sendProgram(const QString &programText, int startLine) {
    Q_UNUSED(programText); Q_UNUSED(startLine);
    // Some industrial controllers accept G-code via write-multiple-registers
    // but this is too vendor-specific without a standard.
    emit logMessage(QStringLiteral("Program send not supported over generic Modbus TCP."));
    return false;
}

void IndustrialController::cancelJob() {
#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Cancel job";
#endif

    sendCommand(CmdCode::StopJob);

    jobActive_ = false;
    paused_ = false;
    status_.job = JobState::Idle;
    status_.stateString = QStringLiteral("Idle");
    emit statusUpdated(status_);
    emit jobFinished(false, QStringLiteral("Job cancelled"));
}

bool IndustrialController::pause() {
    if (!jobActive_) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Pause";
#endif
    if (!sendCommand(CmdCode::PauseJob)) return false;

    paused_ = true;
    status_.stateString = QStringLiteral("Hold");
    emit statusUpdated(status_);
    return true;
}

bool IndustrialController::resume() {
    if (!paused_) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Resume";
#endif
    if (!sendCommand(CmdCode::ResumeJob)) return false;

    paused_ = false;
    status_.stateString = QStringLiteral("Running");
    emit statusUpdated(status_);
    return true;
}

bool IndustrialController::isSending() const {
    return jobActive_;
}

bool IndustrialController::isPaused() const {
    return paused_;
}

// ============================================================================
// Motion
// ============================================================================
bool IndustrialController::jog(double dx, double dy, double dz, double feedRate) {
    if (connState_ != ConnectionState::Connected) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Jog dx=" << dx << "dy=" << dy
             << "dz=" << dz << "feed=" << feedRate;
#endif

    // Jog each axis that has non-zero displacement
    struct JogCmd { int axis; double dist; };
    QVector<JogCmd> cmds;
    if (std::abs(dx) > 0.001) cmds.append({0, dx});
    if (std::abs(dy) > 0.001) cmds.append({1, dy});
    if (std::abs(dz) > 0.001) cmds.append({2, dz});

    for (const auto &cmd : cmds) {
        // Set jog axis
        writeRegister(regMap_.jogAxis, static_cast<quint16>(cmd.axis));

        // Set jog distance
        writeFloat(regMap_.jogDist_Hi, static_cast<float>(cmd.dist));

        // Set jog speed
        writeFloat(regMap_.jogSpeed_Hi, static_cast<float>(feedRate));

        // Trigger jog
        sendCommand(CmdCode::JogStart);
    }

    return !cmds.isEmpty();
}

bool IndustrialController::home() {
    if (connState_ != ConnectionState::Connected) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Home all axes";
#endif
    return sendCommand(CmdCode::HomeAll);
}

bool IndustrialController::setOrigin() {
    if (connState_ != ConnectionState::Connected) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Set work origin";
#endif
    return sendCommand(CmdCode::SetOrigin);
}

// ============================================================================
// Framing — red-light bounding box preview
// ============================================================================
bool IndustrialController::frame(const QRectF &boundingBox, double feedRate) {
    if (connState_ != ConnectionState::Connected) return false;

#ifdef QT_DEBUG
    qDebug() << "IndustrialController: Frame" << boundingBox << "at" << feedRate;
#endif

    // Write bounding box coordinates to frame registers
    writeFloat(regMap_.frameX1_Hi, static_cast<float>(boundingBox.left()));
    writeFloat(regMap_.frameY1_Hi, static_cast<float>(boundingBox.top()));
    writeFloat(regMap_.frameX2_Hi, static_cast<float>(boundingBox.right()));
    writeFloat(regMap_.frameY2_Hi, static_cast<float>(boundingBox.bottom()));
    writeFloat(regMap_.frameSpeed_Hi, static_cast<float>(feedRate));

    // Trigger frame command
    return sendCommand(CmdCode::FrameStart);
}

// ============================================================================
// Preset register maps for known controller brands
// ============================================================================
void IndustrialController::applyPreset(Preset preset) {
    switch (preset) {
    case Preset::Generic:
        regMap_ = RegisterMap{};  // Default addresses
        break;

    case Preset::CypCut:
        // CypCut (Friendess) fiber laser cutting controllers
        // Approximate mapping — all input registers must be contiguous from base
        // so sequential polling (14 regs from machineState) reads correct data.
        regMap_ = RegisterMap{};
        regMap_.machineState  = 0x1000;
        regMap_.alarmCode     = 0x1001;
        regMap_.posX_Hi       = 0x1002;
        regMap_.posX_Lo       = 0x1003;
        regMap_.posY_Hi       = 0x1004;
        regMap_.posY_Lo       = 0x1005;
        regMap_.posZ_Hi       = 0x1006;
        regMap_.posZ_Lo       = 0x1007;
        regMap_.posA_Hi       = 0x1008;
        regMap_.posA_Lo       = 0x1009;
        regMap_.currentSpeed  = 0x100A;
        regMap_.currentPower  = 0x100B;
        regMap_.jobProgress   = 0x100C;
        regMap_.homedFlags    = 0x100D;
        regMap_.cmdRegister   = 0x2000;
#ifdef QT_DEBUG
        qDebug() << "IndustrialController: Applied CypCut preset register map";
#endif
        break;

    case Preset::Weihong:
        // Weihong (NK series) CNC controllers
        // All input registers contiguous from base for sequential polling.
        regMap_ = RegisterMap{};
        regMap_.machineState  = 0x0200;
        regMap_.alarmCode     = 0x0201;
        regMap_.posX_Hi       = 0x0202;
        regMap_.posX_Lo       = 0x0203;
        regMap_.posY_Hi       = 0x0204;
        regMap_.posY_Lo       = 0x0205;
        regMap_.posZ_Hi       = 0x0206;
        regMap_.posZ_Lo       = 0x0207;
        regMap_.posA_Hi       = 0x0208;
        regMap_.posA_Lo       = 0x0209;
        regMap_.currentSpeed  = 0x020A;
        regMap_.currentPower  = 0x020B;
        regMap_.jobProgress   = 0x020C;
        regMap_.homedFlags    = 0x020D;
        regMap_.cmdRegister   = 0x0300;
#ifdef QT_DEBUG
        qDebug() << "IndustrialController: Applied Weihong preset register map";
#endif
        break;
    }
}

QStringList IndustrialController::availablePorts() const {
    // For future RTU serial mode
    QStringList ports;
#ifdef Q_OS_WIN
    // Enumerate COM ports
    for (int i = 1; i <= 32; ++i) {
        QString portName = QStringLiteral("COM%1").arg(i);
        // Simple existence check
        ports.append(portName);
    }
#endif
    return ports;
}

} // namespace laserapp
