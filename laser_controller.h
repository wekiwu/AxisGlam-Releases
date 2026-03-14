// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// laser_controller.h — Abstract interface for all machine controller families.
//
// Every controller backend (GRBL, Ruida DSP, Galvo/EZCAD, Smoothieware,
// industrial PLC, Marlin, Klipper, CNC mills, 3D printers, robots, etc.)
// implements this interface so the application UI and job pipeline can work
// with any machine without knowing the details.

#include <QObject>
#include <QString>
#include <QStringList>
#include <QPointF>
#include <QRectF>
#include <QByteArray>
#include <QVector>
#include <QPair>
#include <functional>
#include <memory>

#include "thermal_state.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Capability flags — each controller advertises what it can do.
// ---------------------------------------------------------------------------
enum class ControllerCap : quint32 {
    None             = 0,
    // Transport
    SerialTransport  = (quint32(1) <<  0),   // USB-serial (COM / ttyUSB)
    TcpTransport     = (quint32(1) <<  1),   // TCP/IP (Ethernet / Wi-Fi)
    UdpTransport     = (quint32(1) <<  2),   // UDP (Ruida Ethernet)
    UsbHid           = (quint32(1) <<  3),   // USB HID (some DSPs)
    UDisk            = (quint32(1) <<  4),   // File transfer via USB flash drive
    // Job delivery
    GcodeStreaming   = (quint32(1) <<  5),   // Line-by-line G-code streaming
    FileUpload       = (quint32(1) <<  6),   // Whole-file upload to device memory
    // Motion
    Framing          = (quint32(1) <<  7),   // "Frame" / bounding-box trace
    Homing           = (quint32(1) <<  8),   // Machine homing cycle
    Jogging          = (quint32(1) <<  9),   // Manual jog controls
    PauseResume      = (quint32(1) << 10),   // Feed hold / cycle start
    RealtimeOverride = (quint32(1) << 11),   // Runtime feed/power/rapid override
    // Feedback
    StatusPolling    = (quint32(1) << 12),   // Periodic machine status reports
    PositionFeedback = (quint32(1) << 13),   // Live MPos/WPos updates
    CheckMode        = (quint32(1) << 14),   // Dry-run / check mode
    AutoDetect       = (quint32(1) << 15),   // Can auto-detect on serial/network
    // Axes
    MultiAxis        = (quint32(1) << 16),   // More than X/Y (Z, A, B, C)
    Rotary           = (quint32(1) << 17),   // Rotary axis support
    // Laser
    CameraAlign      = (quint32(1) << 18),   // Camera-based alignment
    AirAssist        = (quint32(1) << 19),   // Air assist control (M7/M8/M9)
    LaserTest        = (quint32(1) << 20),   // Single-pulse / test fire
    GalvoXY2         = (quint32(1) << 21),   // XY2-100 galvo protocol
    // Industrial
    Modbus           = (quint32(1) << 22),   // Modbus / EtherCAT industrial
    CANbus           = (quint32(1) << 23),   // CANbus transport
    // CNC / Mill
    SpindleControl   = (quint32(1) << 24),   // M3/M5 spindle on/off/speed
    CoolantControl   = (quint32(1) << 25),   // M7/M8/M9 coolant (mist/flood/off)
    ToolChange       = (quint32(1) << 27),   // M6 automatic tool change
    ProbingCycle     = (quint32(1) << 28),   // G38.x probing
    WorkOffsets      = (quint32(1) << 29),   // G54-G59 coordinate systems
    // 3D Printer / Thermal
    TemperatureCtrl  = (quint32(1) << 26),   // M104/M140 extruder/bed heaters
    // Network API
    WebSocketApi     = (quint32(1) << 30),   // WebSocket-based API (Klipper/Moonraker)
};
Q_DECLARE_FLAGS(ControllerCaps, ControllerCap)
Q_DECLARE_OPERATORS_FOR_FLAGS(ControllerCaps)

// ---------------------------------------------------------------------------
// Controller family — broad classification.
// ---------------------------------------------------------------------------
enum class ControllerFamily {
    GcodeStreaming,   // GRBL, grblHAL, FluidNC, Smoothieware, RepRap
    DspCO2,          // Ruida, Trocen, TopWisdom
    Galvo,           // EZCAD/JCZ, SeaCAD, ScanMaster
    Industrial,      // CypCut, PLC/Servo, EtherCAT/Modbus
    FileExportOnly,  // No direct control — export job file for offline use
    CncMill,         // Mach3/4, LinuxCNC, TinyG  (G-code but mill-centric)
    Printer3D,       // Klipper, standalone Marlin  (thermal + G-code)
    MultiAxisRobot,  // 6-axis, SCARA, Delta robots
};

// ---------------------------------------------------------------------------
// Connection state.
// ---------------------------------------------------------------------------
enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Error,
    Reconnecting,
};

// ---------------------------------------------------------------------------
// Job state.
// ---------------------------------------------------------------------------
enum class JobState {
    Idle,
    Sending,
    Paused,
    Stopping,
    Completed,
    Error,
};

// ---------------------------------------------------------------------------
// Machine alarm / error info.
// ---------------------------------------------------------------------------
struct ControllerAlarm {
    int code = 0;
    QString message;
    bool homingRequired = false;
};

// ---------------------------------------------------------------------------
// N-axis position entry.
// ---------------------------------------------------------------------------
struct AxisPosition {
    QString id;            // Preferred dynamic ID, e.g. "X", "J7", "AUX12"
    char   label = 'X';    // 'X','Y','Z','A','B','C','U','V','W','E'
    double machine = 0;    // Machine coordinate
    double work = 0;       // Work coordinate
};

using AxisMove = QPair<QString, double>; // axis ID + distance

// ---------------------------------------------------------------------------
// Status report from the controller.
// ---------------------------------------------------------------------------
struct ControllerStatus {
    ConnectionState connection = ConnectionState::Disconnected;
    JobState job = JobState::Idle;
    QString stateString;          // Raw state string from firmware

    // Fixed 3-axis positions (backward compat for existing controllers)
    double machineX = 0, machineY = 0, machineZ = 0;
    double workX = 0, workY = 0, workZ = 0;

    // N-axis positions (populated by controllers with >3 axes)
    QVector<AxisPosition> axes;

    double feedRate = 0;          // Current feed rate (mm/min)
    double spindleSpeed = 0;      // Current S value / laser power / spindle RPM
    int lineNumber = 0;           // Current executing line
    int sentLines = 0;            // Lines sent so far
    int totalLines = 0;           // Total lines in job
    bool checkMode = false;
    ControllerAlarm alarm;

    // Thermal state (3D printers, heated beds, laser cooling)
    QVector<ThermalReading> thermals;

    // Active tool number (CNC mills, tool changers)
    int activeTool = 0;

    // Active work coordinate system (0=G53 machine, 1=G54, ..., 6=G59)
    int activeWorkOffset = 1;
};

// ---------------------------------------------------------------------------
// LaserController — abstract base class for all machine controllers.
// ---------------------------------------------------------------------------
class LaserController : public QObject {
    Q_OBJECT

public:
    explicit LaserController(QObject *parent = nullptr) : QObject(parent) {}
    ~LaserController() override = default;

    // -- Identity ----------------------------------------------------------
    virtual QString name() const = 0;                     // e.g. "GRBL", "Ruida RDC6442"
    virtual QString displayName() const = 0;              // Human-readable label
    virtual ControllerFamily family() const = 0;
    virtual ControllerCaps capabilities() const = 0;
    bool hasCapability(ControllerCap cap) const { return capabilities().testFlag(cap); }

    // -- Connection --------------------------------------------------------
    virtual ConnectionState connectionState() const = 0;
    bool isConnected() const { return connectionState() == ConnectionState::Connected; }

    virtual QStringList availablePorts() const { return {}; }
    virtual bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) {
        Q_UNUSED(port); Q_UNUSED(baudRate);
        if (error) *error = QStringLiteral("Serial not supported");
        return false;
    }
    virtual bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) {
        Q_UNUSED(host); Q_UNUSED(port);
        if (error) *error = QStringLiteral("TCP not supported");
        return false;
    }
    virtual bool connectUsb(QString *error = nullptr) {
        Q_UNUSED(error);
        if (error) *error = QStringLiteral("USB not supported");
        return false;
    }
    virtual bool autoDetect(QString *error = nullptr) {
        Q_UNUSED(error);
        if (error) *error = QStringLiteral("Auto-detect not supported");
        return false;
    }
    virtual void disconnect() = 0;

    // -- Auto-reconnect ----------------------------------------------------
    virtual void setAutoReconnect(bool enabled) { Q_UNUSED(enabled); }
    virtual bool autoReconnect() const { return false; }

    // -- Status ------------------------------------------------------------
    virtual ControllerStatus status() const = 0;
    virtual void requestStatusReport() {}

    // -- Job control -------------------------------------------------------
    // For G-code streaming controllers:
    virtual bool sendProgram(const QString &programText, int startLine = 0) {
        Q_UNUSED(programText); Q_UNUSED(startLine); return false;
    }
    // For file-upload controllers (DSP):
    virtual bool uploadJobFile(const QByteArray &data, const QString &fileName) {
        Q_UNUSED(data); Q_UNUSED(fileName); return false;
    }
    // For galvo controllers:
    virtual bool sendMarkData(const QByteArray &data) {
        Q_UNUSED(data); return false;
    }

    virtual void cancelJob() {}
    virtual bool pause() { return false; }
    virtual bool resume() { return false; }
    virtual bool isSending() const { return false; }
    virtual bool isPaused() const { return false; }

    // -- Immediate commands ------------------------------------------------
    virtual bool sendCommand(const QString &line) { Q_UNUSED(line); return false; }
    virtual bool sendCommands(const QStringList &lines) {
        for (const auto &l : lines)
            if (!sendCommand(l)) return false;
        return true;
    }

    // -- Jogging -----------------------------------------------------------
    virtual bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) {
        Q_UNUSED(dx); Q_UNUSED(dy); Q_UNUSED(dz); Q_UNUSED(feedRate);
        return false;
    }
    virtual bool jogCancel() { return false; }

    // N-axis jog: list of (axis label, distance) pairs
    virtual bool jogAxes(const QVector<QPair<char, double>> &moves, double feedRate = 1000) {
        Q_UNUSED(moves); Q_UNUSED(feedRate);
        return false;
    }

    // Scalable N-axis jog: list of (axis ID, distance) pairs.
    // Default fallback maps single-letter IDs into jogAxes(char,...).
    virtual bool jogAxesNamed(const QVector<AxisMove> &moves, double feedRate = 1000) {
        QVector<QPair<char, double>> compat;
        compat.reserve(moves.size());
        for (const auto &m : moves) {
            if (m.first.size() == 1)
                compat.append(qMakePair(m.first.at(0).toLatin1(), m.second));
        }
        return !compat.isEmpty() ? jogAxes(compat, feedRate) : false;
    }

    // -- Homing / Origin ---------------------------------------------------
    virtual bool home() { return false; }
    virtual bool setOrigin() { return false; }
    virtual bool goToOrigin() { return false; }
    virtual bool unlock() { return false; }

    // -- Framing -----------------------------------------------------------
    virtual bool frame(const QRectF &boundingBox, double feedRate = 1000) {
        Q_UNUSED(boundingBox); Q_UNUSED(feedRate); return false;
    }

    // -- Laser test --------------------------------------------------------
    virtual bool testFire(double powerPercent, int durationMs) {
        Q_UNUSED(powerPercent); Q_UNUSED(durationMs); return false;
    }

    // -- Realtime overrides ------------------------------------------------
    virtual bool overrideFeedRate(int percent) { Q_UNUSED(percent); return false; }
    virtual bool overrideLaserPower(int percent) { Q_UNUSED(percent); return false; }
    virtual bool overrideRapidRate(int percent) { Q_UNUSED(percent); return false; }

    // -- Spindle / Tool (CNC mills) ----------------------------------------
    virtual bool setSpindleSpeed(double rpm) { Q_UNUSED(rpm); return false; }
    virtual bool spindleOn(bool clockwise = true) { Q_UNUSED(clockwise); return false; }
    virtual bool spindleOff() { return false; }

    // -- Coolant (CNC mills) -----------------------------------------------
    virtual bool setCoolant(bool mist, bool flood) {
        Q_UNUSED(mist); Q_UNUSED(flood); return false;
    }

    // -- Temperature (3D printers) -----------------------------------------
    virtual bool setExtruderTemp(int index, double celsius) {
        Q_UNUSED(index); Q_UNUSED(celsius); return false;
    }
    virtual bool setBedTemp(double celsius) { Q_UNUSED(celsius); return false; }
    virtual bool setFanSpeed(int index, int speed0to255) {
        Q_UNUSED(index); Q_UNUSED(speed0to255); return false;
    }

    // -- Probing (CNC) -----------------------------------------------------
    virtual bool probe(int axis, double feedRate, double maxDist) {
        Q_UNUSED(axis); Q_UNUSED(feedRate); Q_UNUSED(maxDist);
        return false;
    }

    // -- Work offsets (CNC) ------------------------------------------------
    virtual bool setWorkOffset(int index) { Q_UNUSED(index); return false; }
    virtual bool saveWorkOffset(int index) { Q_UNUSED(index); return false; }

    // -- Logging -----------------------------------------------------------
    virtual void setLogFilePath(const QString &path) { Q_UNUSED(path); }

    // -- Firmware-specific -------------------------------------------------
    virtual QStringList firmwareProfiles() const { return {}; }
    virtual QString activeFirmwareProfile() const { return {}; }
    virtual bool setFirmwareProfile(const QString &profile) { Q_UNUSED(profile); return false; }

signals:
    void connectionStateChanged(laserapp::ConnectionState state);
    void statusUpdated(const laserapp::ControllerStatus &status);
    void jobProgress(int sentLines, int totalLines);
    void jobFinished(bool success, const QString &message);
    void logMessage(const QString &line);
    void positionUpdated(double x, double y, double z);
    void alarmRaised(const laserapp::ControllerAlarm &alarm);
    void checkModeChanged(bool enabled);

    // New: thermal updates (3D printers, heated beds)
    void temperatureUpdated(int heaterIndex, double current, double target);

    // New: probe triggered with contact position
    void probeTriggered(double x, double y, double z);

    // New: work coordinate system changed
    void workOffsetChanged(int index);

    // New: tool changed
    void toolChanged(int toolNumber);
};

// ---------------------------------------------------------------------------
// ControllerInfo — metadata for registration in the controller factory.
// ---------------------------------------------------------------------------
struct ControllerInfo {
    QString id;                   // Unique key, e.g. "grbl", "ruida", "ezcad"
    QString displayName;          // "GRBL / grblHAL / FluidNC"
    ControllerFamily family;
    ControllerCaps defaultCaps;
    std::function<std::unique_ptr<LaserController>(QObject *)> factory;
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::ConnectionState)
Q_DECLARE_METATYPE(laserapp::JobState)
Q_DECLARE_METATYPE(laserapp::ControllerStatus)
Q_DECLARE_METATYPE(laserapp::ControllerAlarm)
Q_DECLARE_METATYPE(laserapp::AxisPosition)
