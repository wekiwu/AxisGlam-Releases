// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
// smoothie_controller.cpp — Smoothieware / RepRapFirmware controller implementation.
//
// Protocol ported from Smoothieware firmware (GPL-3.0).
// https://github.com/Smoothieware/Smoothieware
// https://github.com/Smoothieware/SmoothieV2
//
// Implements:
//   - USB serial (115200 baud) and TCP/telnet (port 23) transport
//   - GRBL-compatible status reporting via '?' realtime character
//   - G-code streaming with ok/error line-by-line handshake (max 4 pending)
//   - $J jog commands with cancel (Ctrl-Y)
//   - Feed hold (!) / resume (~) / halt (Ctrl-X)
//   - Homing via $H / G28.2
//   - Framing via G91 rapid rectangle trace
//   - Test-fire via 'fire' console command
//   - RepRapFirmware dialect stub (M408/M409 for JSON status)

#include "pch.h"
#include "smoothie_controller.h"
#include "controller_registry.h"

#include <QTcpSocket>
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
#include <QSerialPortInfo>
#endif
#include <QCoreApplication>
#include <QRectF>
#include <QDebug>
#include <QPointer>
#include <QRegularExpression>

namespace laserapp {

static constexpr int kMaxRxBufferSize = 65536;  // 64KB cap for incoming data

// ===========================================================================
// Auto-register with the controller factory
// ===========================================================================
namespace {
struct SmoothieRegistrar {
    SmoothieRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("smoothie"),
            QStringLiteral("Smoothieware / RepRap"),
            ControllerFamily::GcodeStreaming,
            ControllerCap::SerialTransport  | ControllerCap::TcpTransport |
            ControllerCap::GcodeStreaming    | ControllerCap::Homing |
            ControllerCap::Jogging          | ControllerCap::PauseResume |
            ControllerCap::StatusPolling    | ControllerCap::PositionFeedback |
            ControllerCap::AutoDetect       | ControllerCap::AirAssist |
            ControllerCap::Framing          | ControllerCap::LaserTest,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<SmoothieController>(parent);
            }
        });
    }
} s_smoothieRegistrar;
} // anonymous

// ===========================================================================
// Construction / Destruction
// ===========================================================================
SmoothieController::SmoothieController(QObject *parent)
    : LaserController(parent)
{
    connect(&pollTimer_, &QTimer::timeout, this, &SmoothieController::onPollTimer);
    connect(&timeoutTimer_, &QTimer::timeout, this, &SmoothieController::onTimeoutCheck);
}

SmoothieController::~SmoothieController() {
    if (connState_ != ConnectionState::Disconnected)
        disconnect();
}

ControllerCaps SmoothieController::capabilities() const {
    return ControllerCap::SerialTransport  | ControllerCap::TcpTransport |
           ControllerCap::GcodeStreaming    | ControllerCap::Homing |
           ControllerCap::Jogging          | ControllerCap::PauseResume |
           ControllerCap::StatusPolling    | ControllerCap::PositionFeedback |
           ControllerCap::AutoDetect       | ControllerCap::AirAssist |
           ControllerCap::Framing          | ControllerCap::LaserTest;
}

// ===========================================================================
// Connection state management
// ===========================================================================
void SmoothieController::setConnectionState(ConnectionState s) {
    if (connState_ == s) return;
    connState_ = s;
    status_.connection = s;
    emit connectionStateChanged(connState_);
}

// ===========================================================================
// Port enumeration
// ===========================================================================
QStringList SmoothieController::availablePorts() const {
    QStringList result;
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    const auto ports = QSerialPortInfo::availablePorts();
    for (const auto &info : ports) {
        // Smoothieboard uses LPC CDC or any generic USB serial
        result << info.portName();
    }
#endif
    return result;
}

// ===========================================================================
// Connect via Serial (USB)
// ===========================================================================
bool SmoothieController::connectSerial(const QString &port, int baudRate, QString *error) {
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    disconnect();

    serial_ = new QSerialPort(this);
    serial_->setPortName(port);
    serial_->setBaudRate(baudRate > 0 ? baudRate : 115200);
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

    connect(serial_, &QSerialPort::readyRead, this, &SmoothieController::onReadyRead);

    transportType_ = TransportType::Serial;
    setConnectionState(ConnectionState::Connecting);

    // Wait for the "Smoothie\r\nok\r\n" banner
    if (serial_->waitForReadyRead(3000)) {
        QByteArray banner = serial_->readAll();
        #ifdef QT_DEBUG
        qDebug() << "[Smoothie] Banner:" << banner.trimmed();
        #endif
        // H6 fix: warn if banner looks unexpected
        if (banner.trimmed().isEmpty()) {
            emit logMessage(QStringLiteral("[Smoothie] Warning: empty banner received — device may not be a Smoothie controller"));
        }
    } else {
        emit logMessage(QStringLiteral("[Smoothie] Warning: no banner received within 3s — proceeding anyway"));
    }

    setConnectionState(ConnectionState::Connected);
    startPolling();
    emit logMessage(QStringLiteral("[Smoothie] Connected via serial: %1 @ %2").arg(port).arg(baudRate));
    return true;
#else
    Q_UNUSED(port); Q_UNUSED(baudRate);
    if (error) *error = QStringLiteral("Qt SerialPort module not available");
    return false;
#endif
}

// ===========================================================================
// Connect via TCP/Telnet (port 23)
// ===========================================================================
bool SmoothieController::connectTcp(const QString &host, quint16 port, QString *error) {
    disconnect();

    telnet_ = new QTcpSocket(this);
    const quint16 effectivePort = (port > 0) ? port : 23;

    telnet_->connectToHost(host, effectivePort);
    if (!telnet_->waitForConnected(5000)) {
        if (error) *error = QStringLiteral("Cannot connect to %1:%2 — %3")
                                .arg(host).arg(effectivePort).arg(telnet_->errorString());
        delete telnet_;
        telnet_ = nullptr;
        return false;
    }

    connect(telnet_, &QTcpSocket::readyRead, this, &SmoothieController::onReadyRead);
    connect(telnet_, &QTcpSocket::disconnected, this, [this] {
        setConnectionState(ConnectionState::Disconnected);
        stopPolling();
    });

    transportType_ = TransportType::Telnet;
    setConnectionState(ConnectionState::Connecting);

    // Wait for the "Smoothie command shell" banner
    if (telnet_->waitForReadyRead(3000)) {
        QByteArray banner = telnet_->readAll();
        #ifdef QT_DEBUG
        qDebug() << "[Smoothie] Telnet banner:" << banner.trimmed();
        #endif
    }

    setConnectionState(ConnectionState::Connected);
    startPolling();
    emit logMessage(QStringLiteral("[Smoothie] Connected via telnet: %1:%2").arg(host).arg(effectivePort));
    return true;
}

// ===========================================================================
// Auto-detect — scan serial ports for Smoothieboard
// ===========================================================================
bool SmoothieController::autoDetect(QString *error) {
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    const auto ports = QSerialPortInfo::availablePorts();
    for (const auto &info : ports) {
        // Smoothieboard typically shows up as LPC USB or "Smoothie"
        if (info.description().contains(QStringLiteral("Smoothie"), Qt::CaseInsensitive) ||
            info.manufacturer().contains(QStringLiteral("Smoothie"), Qt::CaseInsensitive) ||
            info.description().contains(QStringLiteral("LPC"), Qt::CaseInsensitive)) {
            return connectSerial(info.portName(), 115200, error);
        }
    }
    if (error) *error = QStringLiteral("No Smoothieboard found on any serial port");
    return false;
#else
    if (error) *error = QStringLiteral("Serial port not available for auto-detect");
    return false;
#endif
}

// ===========================================================================
// Disconnect
// ===========================================================================
void SmoothieController::disconnect() {
    stopPolling();

    // H7 fix: send laser-off safety commands before closing transport
    if (connState_ == ConnectionState::Connected) {
        if (!writeLine(QStringLiteral("M5")))  // Laser off
            qWarning() << "SmoothieController::disconnect() — failed to send M5 (laser off)";
        if (!writeLine(QStringLiteral("M9")))  // Air assist off
            qWarning() << "SmoothieController::disconnect() — failed to send M9 (air assist off)";
    }

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    if (serial_) {
        serial_->close();
        delete serial_;
        serial_ = nullptr;
    }
#endif
    if (telnet_) {
        telnet_->disconnectFromHost();
        delete telnet_;
        telnet_ = nullptr;
    }

    transportType_ = TransportType::None;
    rxBuf_.clear();
    resetJobState();
    setConnectionState(ConnectionState::Disconnected);
}

// ===========================================================================
// Raw write to active transport
// ===========================================================================
bool SmoothieController::writeRaw(const QByteArray &data) {
    // Allow writes during Connected and Reconnecting (for keepalive probes)
    if (connState_ != ConnectionState::Connected &&
        connState_ != ConnectionState::Reconnecting)
        return false;

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    if (transportType_ == TransportType::Serial && serial_) {
        return serial_->write(data) == data.size();
    }
#endif
    if (transportType_ == TransportType::Telnet && telnet_) {
        return telnet_->write(data) == data.size();
    }
    return false;
}

// ===========================================================================
// Write a G-code line (appends \n)
// ===========================================================================
bool SmoothieController::writeLine(const QString &line) {
    QByteArray data = line.toLatin1() + '\n';
    bool ok = writeRaw(data);
    if (ok)
        emit logMessage(QStringLiteral("> %1").arg(line));
    return ok;
}

// ===========================================================================
// Incoming data handler (called from serial or telnet readyRead)
// ===========================================================================
void SmoothieController::onReadyRead() {
    QByteArray incoming;

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
    if (transportType_ == TransportType::Serial && serial_) {
        incoming = serial_->readAll();
    }
#endif
    if (transportType_ == TransportType::Telnet && telnet_) {
        incoming = telnet_->readAll();
    }

    if (incoming.isEmpty()) return;

    rxBuf_.append(incoming);
    // M4 fix: cap buffer at 64KB to prevent OOM from malfunctioning devices
    if (rxBuf_.size() > kMaxRxBufferSize) {
        emit logMessage(QStringLiteral("[Smoothie] rxBuf overflow (>64KB), clearing"));
        rxBuf_.clear();
        return;
    }
    lastResponseTime_.start();
    processIncomingData();
}

// ===========================================================================
// Split rxBuf_ into lines and process each
// ===========================================================================
void SmoothieController::processIncomingData() {
    while (true) {
        int nlPos = rxBuf_.indexOf('\n');
        if (nlPos < 0) break;

        QByteArray rawLine = rxBuf_.left(nlPos).trimmed();
        rxBuf_.remove(0, nlPos + 1);

        if (rawLine.isEmpty()) continue;

        QString line = QString::fromLatin1(rawLine);
        handleLine(line);
    }
}

// ===========================================================================
// Handle a single parsed line from the controller
// ===========================================================================
void SmoothieController::handleLine(const QString &line) {
    emit logMessage(QStringLiteral("< %1").arg(line));

    // --- Status report: <Idle|MPos:0.000,0.000,0.000|WPos:...> ---
    if (line.startsWith(QLatin1Char('<')) && line.endsWith(QLatin1Char('>'))) {
        parseStatusReport(line.mid(1, line.length() - 2));
        return;
    }

    // --- ok ---
    if (line == QLatin1String("ok") || line.startsWith(QLatin1String("ok "))) {
        // Only decrement okPending_ if we're actually tracking job oks.
        // Ad-hoc commands (sendCommand / manual) also produce 'ok' responses;
        // if no job is active, just ignore the counter.
        if (jobActive_ && okPending_ > 0) {
            --okPending_;
            if (!jobPaused_)
                sendNextJobLine();
        }
        return;
    }

    // --- error:... ---
    if (line.startsWith(QLatin1String("error:"))) {
        if (jobActive_ && okPending_ > 0)
            --okPending_;
        emit logMessage(QStringLiteral("[Smoothie] Error: %1").arg(line));

        // If job is active, abort on error
        if (jobActive_) {
            resetJobState();
            status_.job = JobState::Error;
            emit statusUpdated(status_);
            emit jobFinished(false, line);
        }
        return;
    }

    // --- ALARM: ... ---
    if (line.startsWith(QLatin1String("ALARM")) || line.startsWith(QLatin1String("HALTED"))) {
        ControllerAlarm alarm;
        alarm.message = line;
        alarm.homingRequired = line.contains(QLatin1String("Home"), Qt::CaseInsensitive);
        status_.alarm = alarm;
        status_.stateString = QStringLiteral("Alarm");
        emit alarmRaised(alarm);
        emit statusUpdated(status_);
        return;
    }

    // --- [GC:...] parser state ---
    // --- [PRB:...] probe result ---
    // Just log these, no special handling needed
}

// ===========================================================================
// Parse the GRBL-compatible status report string
// Format: Idle|MPos:x,y,z|WPos:x,y,z|F:feed,requested,override|L:power|S:sval
// ===========================================================================
void SmoothieController::parseStatusReport(const QString &report) {
    // Split by '|'
    const QStringList fields = report.split(QLatin1Char('|'));
    if (fields.isEmpty()) return;

    // First field is the state name
    QString state = fields[0];
    status_.stateString = state;

    // Map to connection/job state.
    // IMPORTANT: Do NOT let status reports override the streaming state machine.
    // A status of "Idle" can arrive while we still have pending ok's in the
    // pipeline (the machine finished executing moves faster than we received
    // acknowledgements).  The job-complete transition is handled exclusively
    // by sendNextJobLine() when all ok's have been received.
    if (state == QLatin1String("Idle")) {
        // Only mark idle if we're not actively streaming
        if (!jobActive_ && status_.job == JobState::Sending)
            status_.job = JobState::Idle;
    } else if (state == QLatin1String("Hold")) {
        // feed hold active — sync our paused flag
        if (jobActive_ && !jobPaused_) {
            jobPaused_ = true;
            status_.job = JobState::Paused;
        }
    }

    // Parse remaining fields
    for (int i = 1; i < fields.size(); ++i) {
        const QString &f = fields[i];
        int colonPos = f.indexOf(QLatin1Char(':'));
        if (colonPos < 0) continue;

        QString key = f.left(colonPos);
        QString val = f.mid(colonPos + 1);

        if (key == QLatin1String("MPos")) {
            QStringList coords = val.split(QLatin1Char(','));
            if (coords.size() >= 3) {
                status_.machineX = coords[0].toDouble();
                status_.machineY = coords[1].toDouble();
                status_.machineZ = coords[2].toDouble();
                emit positionUpdated(status_.machineX, status_.machineY, status_.machineZ);
            }
        } else if (key == QLatin1String("WPos")) {
            QStringList coords = val.split(QLatin1Char(','));
            if (coords.size() >= 3) {
                status_.workX = coords[0].toDouble();
                status_.workY = coords[1].toDouble();
                status_.workZ = coords[2].toDouble();
            }
        } else if (key == QLatin1String("F")) {
            // F can be "feed" or "feed,requested,override"
            QStringList parts = val.split(QLatin1Char(','));
            status_.feedRate = parts[0].toDouble();
        } else if (key == QLatin1String("L")) {
            // Laser power
            status_.spindleSpeed = val.toDouble() * 100.0;  // normalize to percent
        } else if (key == QLatin1String("S")) {
            // Spindle/S value
            status_.spindleSpeed = val.toDouble();
        }
    }

    emit statusUpdated(status_);
}

// ===========================================================================
// Status polling
// ===========================================================================
void SmoothieController::startPolling() {
    lastResponseTime_.start();
    pollTimer_.start(pollIntervalMs_);
    timeoutTimer_.start(1000);
}

void SmoothieController::stopPolling() {
    pollTimer_.stop();
    timeoutTimer_.stop();
}

void SmoothieController::onPollTimer() {
    if (connState_ != ConnectionState::Connected) return;

    // Smoothieware supports the '?' realtime character for GRBL-compatible status
    // This does NOT need a newline — it's a realtime character intercepted by the UART handler.
    writeRaw(QByteArray(1, '?'));
}

void SmoothieController::onTimeoutCheck() {
    if (connState_ != ConnectionState::Connected) return;

    if (lastResponseTime_.elapsed() > timeoutMs_) {
        qWarning() << "[Smoothie] Communication timeout after" << timeoutMs_ << "ms";
        if (autoReconnect_) {
            setConnectionState(ConnectionState::Reconnecting);
            // Try a keepalive
            writeRaw(QByteArray(1, '?'));
            lastResponseTime_.start();
        } else {
            setConnectionState(ConnectionState::Error);
            stopPolling();
        }
    }
}

// ===========================================================================
// Status request (manual, one-shot)
// ===========================================================================
void SmoothieController::requestStatusReport() {
    writeRaw(QByteArray(1, '?'));
}

// ===========================================================================
// Job streaming
// ===========================================================================
void SmoothieController::resetJobState() {
    jobLines_.clear();
    jobNextIndex_ = 0;
    okPending_ = 0;
    jobActive_ = false;
    jobPaused_ = false;
}

bool SmoothieController::sendProgram(const QString &programText, int startLine) {
    if (connState_ != ConnectionState::Connected)
        return false;

    resetJobState();

    // Split program into lines, skip empty and comments
    const QStringList rawLines = programText.split(QLatin1Char('\n'));
    for (const QString &raw : rawLines) {
        QString trimmed = raw.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) ||
            trimmed.startsWith(QLatin1Char('(')))
            continue;
        // Strip inline comments
        int commentPos = trimmed.indexOf(QLatin1Char(';'));
        if (commentPos > 0)
            trimmed = trimmed.left(commentPos).trimmed();
        jobLines_.append(trimmed);
    }

    if (jobLines_.isEmpty())
        return false;

    jobNextIndex_ = qMax(0, startLine);
    jobActive_ = true;
    status_.job = JobState::Sending;
    status_.totalLines = jobLines_.size();
    status_.sentLines = 0;
    emit statusUpdated(status_);

    // Send initial batch of lines (up to MAX_PENDING)
    for (int i = 0; i < MAX_PENDING && jobNextIndex_ < jobLines_.size(); ++i) {
        sendNextJobLine();
    }

    return true;
}

void SmoothieController::sendNextJobLine() {
    if (!jobActive_ || jobPaused_) return;
    if (okPending_ >= MAX_PENDING) return;  // flow control
    if (jobNextIndex_ >= jobLines_.size()) {
        // All lines sent — wait for remaining oks
        if (okPending_ == 0) {
            jobActive_ = false;
            status_.job = JobState::Completed;
            emit statusUpdated(status_);
            emit jobFinished(true, QStringLiteral("Job completed successfully"));
        }
        return;
    }

    const QString &line = jobLines_[jobNextIndex_];
    if (writeLine(line)) {
        ++okPending_;
        ++jobNextIndex_;
        status_.sentLines = jobNextIndex_;
        status_.lineNumber = jobNextIndex_;
        emit jobProgress(jobNextIndex_, jobLines_.size());
    }
}

void SmoothieController::cancelJob() {
    if (!jobActive_) return;

    // Send Ctrl-X (0x18) to halt immediately
    writeRaw(QByteArray(1, '\x18'));

    resetJobState();
    status_.job = JobState::Idle;
    emit statusUpdated(status_);
    emit logMessage(QStringLiteral("[Smoothie] Job cancelled"));

    // Ctrl-X puts the board into HALT state — send M999 to recover.
    // Use a short delay so the board has time to process the halt.
    QTimer::singleShot(500, this, [this] {
        if (connState_ == ConnectionState::Connected)
            writeLine(QStringLiteral("M999"));
    });
}

bool SmoothieController::pause() {
    if (connState_ != ConnectionState::Connected) return false;

    // Feed hold: '!' realtime character
    writeRaw(QByteArray(1, '!'));
    jobPaused_ = true;
    status_.job = JobState::Paused;
    emit statusUpdated(status_);
    return true;
}

bool SmoothieController::resume() {
    if (connState_ != ConnectionState::Connected) return false;

    // Resume: '~' realtime character
    writeRaw(QByteArray(1, '~'));
    jobPaused_ = false;
    if (jobActive_)
        status_.job = JobState::Sending;
    emit statusUpdated(status_);

    // Continue sending queued lines
    sendNextJobLine();
    return true;
}

bool SmoothieController::isSending() const { return jobActive_; }
bool SmoothieController::isPaused() const { return jobPaused_; }

// ===========================================================================
// Immediate commands
// ===========================================================================
bool SmoothieController::sendCommand(const QString &line) {
    return writeLine(line);
}

bool SmoothieController::sendCommands(const QStringList &lines) {
    for (const auto &l : lines)
        if (!writeLine(l)) return false;
    return true;
}

// ===========================================================================
// Jog — uses Smoothie $J command (GRBL-compatible)
// Format: $J X0.1 Y0.2 S0.5  OR  $J X0.1 Y0.2 F1000
// ===========================================================================
bool SmoothieController::jog(double dx, double dy, double dz, double feedRate) {
    if (connState_ != ConnectionState::Connected) return false;

    // Build $J command
    QString cmd = QStringLiteral("$J");
    if (qAbs(dx) > 0.001)
        cmd += QStringLiteral(" X%1").arg(dx, 0, 'f', 3);
    if (qAbs(dy) > 0.001)
        cmd += QStringLiteral(" Y%1").arg(dy, 0, 'f', 3);
    if (qAbs(dz) > 0.001)
        cmd += QStringLiteral(" Z%1").arg(dz, 0, 'f', 3);
    cmd += QStringLiteral(" F%1").arg(feedRate, 0, 'f', 0);

    return writeLine(cmd);
}

// ===========================================================================
// Jog cancel — sends Ctrl-Y (0x19) = stop request
// ===========================================================================
bool SmoothieController::jogCancel() {
    if (connState_ != ConnectionState::Connected) return false;
    return writeRaw(QByteArray(1, '\x19'));
}

// ===========================================================================
// Homing
// ===========================================================================
bool SmoothieController::home() {
    if (connState_ != ConnectionState::Connected) return false;
    // Smoothieware in GRBL mode: $H
    // Alternative: G28.2 (force homing cycle)
    return writeLine(QStringLiteral("$H"));
}

// ===========================================================================
// Unlock — clears HALT state
// ===========================================================================
bool SmoothieController::unlock() {
    if (connState_ != ConnectionState::Connected) return false;
    // M999 clears halt state, $X also works in GRBL mode
    return writeLine(QStringLiteral("$X"));
}

// ===========================================================================
// Set origin — G92 to set current position as work zero
// ===========================================================================
bool SmoothieController::setOrigin() {
    if (connState_ != ConnectionState::Connected) return false;
    return writeLine(QStringLiteral("G92 X0 Y0 Z0"));
}

// ===========================================================================
// Go to origin — G0 to work zero
// ===========================================================================
bool SmoothieController::goToOrigin() {
    if (connState_ != ConnectionState::Connected) return false;
    return writeLine(QStringLiteral("G90 G0 X0 Y0"));
}

// ===========================================================================
// Frame — trace a rectangle at rapid speed using G0 moves
// ===========================================================================
bool SmoothieController::frame(const QRectF &boundingBox, double feedRate) {
    if (connState_ != ConnectionState::Connected) return false;

    double x1 = boundingBox.left();
    double y1 = boundingBox.top();
    double x2 = boundingBox.right();
    double y2 = boundingBox.bottom();

    // Build a small program to trace the rectangle
    QStringList cmds;
    cmds << QStringLiteral("G90");  // absolute mode
    cmds << QStringLiteral("G0 X%1 Y%2 F%3").arg(x1, 0, 'f', 3).arg(y1, 0, 'f', 3).arg(feedRate, 0, 'f', 0);
    cmds << QStringLiteral("G0 X%1 Y%2").arg(x2, 0, 'f', 3).arg(y1, 0, 'f', 3);
    cmds << QStringLiteral("G0 X%1 Y%2").arg(x2, 0, 'f', 3).arg(y2, 0, 'f', 3);
    cmds << QStringLiteral("G0 X%1 Y%2").arg(x1, 0, 'f', 3).arg(y2, 0, 'f', 3);
    cmds << QStringLiteral("G0 X%1 Y%2").arg(x1, 0, 'f', 3).arg(y1, 0, 'f', 3);

    return sendCommands(cmds);
}

// ===========================================================================
// Test fire — uses Smoothie's 'fire' console command
// ===========================================================================
bool SmoothieController::testFire(double powerPercent, int durationMs) {
    if (connState_ != ConnectionState::Connected) return false;

    if (dialect_ == Dialect::Smoothieware) {
        // Smoothieware has a built-in 'fire' command:
        //   fire <power%> [durationMs]
        //   fire off
        // The firmware handles the timed pulse safely.
        QString cmd = QStringLiteral("fire %1 %2").arg(powerPercent, 0, 'f', 1).arg(durationMs);
        return writeLine(cmd);
    } else {
        // RepRapFirmware: use M3 S<power>, timed M5 via event loop (non-blocking)
        double sVal = powerPercent * 10.0;  // assuming S1000 max
        writeLine(QStringLiteral("M3 S%1").arg(sVal, 0, 'f', 0));
        // H7 fix: use QPointer guard to prevent dangling this in lambda
        QPointer<SmoothieController> guard(this);
        QTimer::singleShot(durationMs, this, [guard] {
            if (guard && guard->connState_ == ConnectionState::Connected)
                guard->writeLine(QStringLiteral("M5"));
        });
        return true;
    }
}

// ===========================================================================
// Realtime overrides
// ===========================================================================
bool SmoothieController::overrideFeedRate(int percent) {
    // Smoothieware: M220 S<percent>
    if (connState_ != ConnectionState::Connected) return false;
    return writeLine(QStringLiteral("M220 S%1").arg(percent));
}

bool SmoothieController::overrideLaserPower(int percent) {
    // Smoothieware: M221 S<percent> (laser power scale)
    if (connState_ != ConnectionState::Connected) return false;
    return writeLine(QStringLiteral("M221 S%1").arg(percent));
}

// ===========================================================================
// Firmware profile switching
// ===========================================================================
bool SmoothieController::setFirmwareProfile(const QString &profile) {
    if (profile == QStringLiteral("Smoothieware")) {
        dialect_ = Dialect::Smoothieware;
        return true;
    }
    if (profile == QStringLiteral("RepRapFirmware")) {
        dialect_ = Dialect::RepRapFirmware;
        return true;
    }
    return false;
}

} // namespace laserapp
