#pragma once
// laser_controller.h — Abstract interface for all laser controller families.
//
// Every controller backend (GRBL, Ruida DSP, Galvo/EZCAD, Smoothieware,
// industrial PLC, etc.) implements this interface so the application UI
// and job pipeline can work with any machine without knowing the details.

#include <QObject>
#include <QString>
#include <QStringList>
#include <QPointF>
#include <QByteArray>
#include <functional>
#include <memory>

namespace laserapp {

// ---------------------------------------------------------------------------
// Capability flags — each controller advertises what it can do.
// ---------------------------------------------------------------------------
enum class ControllerCap : quint32 {
    None             = 0,
    SerialTransport  = 1 <<  0,   // USB-serial (COM / ttyUSB)
    TcpTransport     = 1 <<  1,   // TCP/IP (Ethernet / Wi-Fi)
    UdpTransport     = 1 <<  2,   // UDP (Ruida Ethernet)
    UsbHid           = 1 <<  3,   // USB HID (some DSPs)
    UDisk            = 1 <<  4,   // File transfer via USB flash drive
    GcodeStreaming   = 1 <<  5,   // Line-by-line G-code streaming
    FileUpload       = 1 <<  6,   // Whole-file upload to device memory
    Framing          = 1 <<  7,   // "Frame" / bounding-box trace
    Homing           = 1 <<  8,   // Machine homing cycle
    Jogging          = 1 <<  9,   // Manual jog controls
    PauseResume      = 1 << 10,   // Feed hold / cycle start
    RealtimeOverride = 1 << 11,   // Runtime feed/power/rapid override
    StatusPolling    = 1 << 12,   // Periodic machine status reports
    PositionFeedback = 1 << 13,   // Live MPos/WPos updates
    CheckMode        = 1 << 14,   // Dry-run / check mode
    AutoDetect       = 1 << 15,   // Can auto-detect on serial/network
    MultiAxis        = 1 << 16,   // More than X/Y (Z, A, B, C)
    Rotary           = 1 << 17,   // Rotary axis support
    CameraAlign      = 1 << 18,   // Camera-based alignment
    AirAssist        = 1 << 19,   // Air assist control (M7/M8/M9)
    LaserTest        = 1 << 20,   // Single-pulse / test fire
    GalvoXY2         = 1 << 21,   // XY2-100 galvo protocol
    Modbus           = 1 << 22,   // Modbus / EtherCAT industrial
    CANbus           = 1 << 23,   // CANbus transport
};
Q_DECLARE_FLAGS(ControllerCaps, ControllerCap)
Q_DECLARE_OPERATORS_FOR_FLAGS(ControllerCaps)

// ---------------------------------------------------------------------------
// Controller family — broad classification.
// ---------------------------------------------------------------------------
enum class ControllerFamily {
    GcodeStreaming,   // GRBL, grblHAL, FluidNC, Marlin, Smoothieware, RepRap
    DspCO2,          // Ruida, Trocen, TopWisdom
    Galvo,           // EZCAD/JCZ, SeaCAD, ScanMaster
    Industrial,      // CypCut, PLC/Servo, EtherCAT/Modbus
    FileExportOnly,  // No direct control — export job file for offline use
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
// Status report from the controller.
// ---------------------------------------------------------------------------
struct ControllerStatus {
    ConnectionState connection = ConnectionState::Disconnected;
    JobState job = JobState::Idle;
    QString stateString;          // Raw state string from firmware
    double machineX = 0, machineY = 0, machineZ = 0;
    double workX = 0, workY = 0, workZ = 0;
    double feedRate = 0;          // Current feed rate (mm/min)
    double spindleSpeed = 0;      // Current S value / laser power
    int lineNumber = 0;           // Current executing line
    int sentLines = 0;            // Lines sent so far
    int totalLines = 0;           // Total lines in job
    bool checkMode = false;
    ControllerAlarm alarm;
};

// ---------------------------------------------------------------------------
// LaserController — abstract base class.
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
