// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// industrial_controller.h — Industrial laser controller backend.
//
// Implements Modbus TCP (port 502) communication for industrial laser
// controllers — large-format fiber cutters, CNC-driven multi-axis
// setups, PLC-based machines (CypCut, Weihong, Beckhoff, etc.).
//
// Architecture:
//   - Modbus TCP via QTcpSocket (async, Qt event-loop friendly)
//   - Configurable register map: every vendor uses different addresses
//   - Standard Modbus function codes: FC 0x01/0x02/0x03/0x04/0x05/0x06/0x10
//   - MBAP header: Transaction ID (2) + Protocol (2) + Length (2) + Unit (1)
//   - Big-endian 16-bit registers; 32-bit floats via two consecutive regs
//
// Reference:
//   - Modbus Application Protocol Specification V1.1b3 (open, royalty-free)
//   - libmodbus (LGPL-2.1) — https://github.com/stephane/libmodbus

#include "laser_controller.h"

#include <QTcpSocket>
#include <QTimer>
#include <QVector>
#include <QMap>
#include <QMutex>
#include <memory>

namespace laserapp {

// ============================================================================
// RegisterMap — Configurable Modbus address table
//
// Different industrial controllers use different register layouts.
// A RegisterMap lets users configure addresses for their specific hardware.
// Default values follow a common generic convention.
// ============================================================================
struct RegisterMap {
    // --- Input Registers (FC 0x04 — read-only status & feedback) ---
    quint16 machineState    = 0x0000;  // 0=Idle,1=Running,2=Paused,3=Alarm,4=Homing
    quint16 alarmCode       = 0x0001;  // Active alarm/fault code (0=none)
    quint16 posX_Hi         = 0x0002;  // X position, float32 high word
    quint16 posX_Lo         = 0x0003;  //                        low word
    quint16 posY_Hi         = 0x0004;  // Y position
    quint16 posY_Lo         = 0x0005;
    quint16 posZ_Hi         = 0x0006;  // Z position
    quint16 posZ_Lo         = 0x0007;
    quint16 posA_Hi         = 0x0008;  // 4th axis (rotary, optional)
    quint16 posA_Lo         = 0x0009;
    quint16 currentSpeed    = 0x000A;  // Current feed rate (mm/min)
    quint16 currentPower    = 0x000B;  // Current laser power (0-1000 = 0-100.0%)
    quint16 jobProgress     = 0x000C;  // Job progress (0-1000 = 0-100.0%)
    quint16 homedFlags      = 0x000D;  // Bit field: bit0=X, bit1=Y, bit2=Z, bit3=A

    // --- Holding Registers (FC 0x03/0x06 — read/write config & control) ---
    quint16 cmdRegister     = 0x0100;  // Write command code here (see CmdCode enum)
    quint16 jogAxis         = 0x0101;  // Axis for next jog (0=X,1=Y,2=Z,3=A)
    quint16 jogDist_Hi      = 0x0102;  // Jog distance, float32 high word
    quint16 jogDist_Lo      = 0x0103;  //                        low word
    quint16 jogSpeed_Hi     = 0x0104;  // Jog speed (mm/min), float32
    quint16 jogSpeed_Lo     = 0x0105;
    quint16 laserPowerSet   = 0x0106;  // Laser power setpoint (0-1000)
    quint16 feedOverride    = 0x0107;  // Feed rate override (0-2000 = 0-200%)
    quint16 originX_Hi      = 0x0108;  // Work origin X, float32
    quint16 originX_Lo      = 0x0109;
    quint16 originY_Hi      = 0x010A;  // Work origin Y, float32
    quint16 originY_Lo      = 0x010B;
    quint16 frameX1_Hi      = 0x010C;  // Frame bounding box, float32
    quint16 frameX1_Lo      = 0x010D;
    quint16 frameY1_Hi      = 0x010E;
    quint16 frameY1_Lo      = 0x010F;
    quint16 frameX2_Hi      = 0x0110;
    quint16 frameX2_Lo      = 0x0111;
    quint16 frameY2_Hi      = 0x0112;
    quint16 frameY2_Lo      = 0x0113;
    quint16 frameSpeed_Hi   = 0x0114;  // Frame travel speed, float32
    quint16 frameSpeed_Lo   = 0x0115;
};

// Command codes written to cmdRegister to trigger actions
enum class CmdCode : quint16 {
    None        = 0x0000,
    StartJob    = 0x0001,
    StopJob     = 0x0002,   // E-Stop / abort
    PauseJob    = 0x0003,
    ResumeJob   = 0x0004,
    HomeAll     = 0x0010,
    HomeX       = 0x0011,
    HomeY       = 0x0012,
    HomeZ       = 0x0013,
    HomeA       = 0x0014,
    SetOrigin   = 0x0020,
    JogStart    = 0x0030,   // Jog using jogAxis/jogDist/jogSpeed
    LaserOn     = 0x0040,   // Enable laser (test fire)
    LaserOff    = 0x0041,
    RedPointerOn  = 0x0050,
    RedPointerOff = 0x0051,
    FrameStart  = 0x0060,   // Red-light frame bounding box
    Reset       = 0x00FF,
};

// Machine state values read from machineState register
enum class MachineStatus : quint16 {
    Idle    = 0,
    Running = 1,
    Paused  = 2,
    Alarm   = 3,
    Homing  = 4,
    Busy    = 5,
};

// ============================================================================
// IndustrialController — Modbus TCP industrial laser controller
// ============================================================================
class IndustrialController : public LaserController {
    Q_OBJECT

public:
    explicit IndustrialController(QObject *parent = nullptr);
    ~IndustrialController() override;

    // -- Identity --
    QString name() const override { return QStringLiteral("industrial"); }
    QString displayName() const override { return QStringLiteral("Industrial (Modbus TCP)"); }
    ControllerFamily family() const override { return ControllerFamily::Industrial; }
    ControllerCaps capabilities() const override;

    // -- Connection --
    ConnectionState connectionState() const override { return connState_; }
    bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
    void disconnect() override;

    // -- Status --
    ControllerStatus status() const override { return status_; }
    void requestStatusReport() override;

    // -- Job control --
    bool uploadJobFile(const QByteArray &data, const QString &fileName) override;
    bool sendProgram(const QString &programText, int startLine = 0) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    // -- Motion --
    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool home() override;
    bool setOrigin() override;

    // -- Framing --
    bool frame(const QRectF &boundingBox, double feedRate = 1000) override;

    // -- Industrial-specific --
    enum class Protocol { ModbusTcp, ModbusRtu };
    void setProtocol(Protocol p) { protocol_ = p; }
    Protocol protocol() const { return protocol_; }

    // Modbus register read/write (raw, for diagnostics / custom integration)
    bool writeRegister(quint16 address, quint16 value);
    bool writeRegisters(quint16 address, const QVector<quint16> &values);
    bool readHoldingRegisters(quint16 address, quint16 count, QVector<quint16> &result);
    bool readInputRegisters(quint16 address, quint16 count, QVector<quint16> &result);
    bool writeCoil(quint16 address, bool value);
    bool readCoils(quint16 address, quint16 count, QVector<bool> &result);

    // Register map configuration
    void setRegisterMap(const RegisterMap &map) { regMap_ = map; }
    RegisterMap registerMap() const { return regMap_; }

    // Modbus unit ID (slave address, default 1)
    void setUnitId(quint8 id) { unitId_ = id; }
    quint8 unitId() const { return unitId_; }

    // Multi-axis state
    struct AxisState {
        QString name;
        double position = 0;
        double velocity = 0;
        bool homed = false;
        bool alarm = false;
    };
    QVector<AxisState> axisStates() const { return axes_; }

    // Preset register maps for known brands
    enum class Preset { Generic, CypCut, Weihong };
    void applyPreset(Preset preset);

    // Available serial ports (for future RTU mode)
    QStringList availablePorts() const override;

signals:
    void registerReadComplete(quint16 address, QVector<quint16> values);
    void modbusError(const QString &message);

private slots:
    void onPollTimer();
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError err);
    void onSocketReadyRead();

private:
    // State
    ConnectionState connState_ = ConnectionState::Disconnected;
    ControllerStatus status_;
    RegisterMap regMap_;
    Protocol protocol_ = Protocol::ModbusTcp;
    quint8 unitId_ = 1;
    bool paused_ = false;
    bool jobActive_ = false;

    // TCP transport
    QTcpSocket *socket_ = nullptr;

    // Modbus transaction management
    quint16 transactionId_ = 0;
    struct PendingRequest {
        quint16 transactionId;
        quint8  functionCode;
        quint16 startAddress;
        quint16 quantity;
        bool    isStatusPoll = false;
        qint64  createdMs = 0;  // H11 fix: timestamp for timeout sweep
    };
    QVector<PendingRequest> pendingRequests_;
    QByteArray rxBuffer_;

    // Status polling
    QTimer pollTimer_;
    int pollIntervalMs_ = 200;

    // Multi-axis
    QVector<AxisState> axes_;

    protected:
    // --- Internal helpers ---
    void setConnectionState(ConnectionState s);
    quint16 nextTransactionId();

    // Modbus PDU builders
    QByteArray buildMbapHeader(quint16 txId, quint16 pduLength);
    bool sendModbusRequest(quint8 functionCode, quint16 address, quint16 countOrValue,
                           bool isStatusPoll = false);
    bool sendWriteMultipleRegisters(quint16 address, const QVector<quint16> &values);

    // Response parsing
    void processModbusResponse(const QByteArray &frame);
    void handleReadRegistersResponse(const PendingRequest &req, const QByteArray &pdu);
    void handleWriteResponse(const PendingRequest &req, const QByteArray &pdu);
    void handleExceptionResponse(const PendingRequest &req, quint8 exceptionCode);

    // Status register interpretation
    void updateStatusFromRegisters(const QVector<quint16> &regs, quint16 startAddr);

    // Float helpers (two 16-bit registers ↔ IEEE 754 float)
    static float regsToFloat(quint16 hi, quint16 lo);
    static void floatToRegs(float val, quint16 &hi, quint16 &lo);

    // Write a command code to the command register
    bool sendCommand(CmdCode cmd);

    // Write float32 to two consecutive registers
    bool writeFloat(quint16 addressHi, float value);
};

} // namespace laserapp
