// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// gweike_controller.h — Gweike fiber laser controller backend.
//
// Extends IndustrialController for Gweike CNC fiber laser cutting machines
// (LF, GA, GH, GC, GCR series). These machines use CypCut (Friendess/BCS)
// control software running on an embedded Windows IPC, communicating via:
//   - Modbus TCP (port 502) for machine state, motion, and job control
//   - FTP (port 21) for cutting file upload to CypCut's file system
//
// The CypCut register map is auto-applied. Users only need the machine IP.
//
// Supported Gweike model families:
//   LF3015CN, LF3015E, LF3015L, LF3015LN — Mid-power (1-4 kW)
//   GA3015, GA4020 — High-power fully enclosed (1-8 kW)
//   GH4020, GH6025, GH8025, GH12025 — Ultra-high-power large format (6-15 kW)
//   GC3015, GCR3015 — Double platform / tube+plate combos
//   LF3015GAR, LF3015GAS, LF3015GAL — Auto-loading variants
//   LF3015MB — Coil-fed fiber cutter
//   LF1390 — Compact format

#include "industrial_controller.h"

#include <QVector>
#include <QString>

class QTcpSocket;

namespace laserapp {

// ============================================================================
// Gweike model database entry
// ============================================================================
struct GweikeModel {
    QString id;                // e.g. "LF3015CN"
    QString displayName;       // e.g. "LF3015CN Mid-Power Fiber Laser"
    QString series;            // e.g. "LF", "GA", "GH", "GC"
    double workAreaX_mm = 3000;
    double workAreaY_mm = 1500;
    int minPowerW  = 1000;
    int maxPowerW  = 4000;
    double maxSpeedMPerMin = 120.0;
    double maxAccelG = 1.0;
    double repeatAccuracyMm = 0.02;
    bool hasTubeAxis = false;  // Plate+tube combo (GCR, GAR series)
    bool hasAutoLoader = false; // GAS, GAL series
    bool hasCoilFeed = false;   // MB series
};

// ============================================================================
// Gas assist types (fiber cutting)
// ============================================================================
enum class AssistGas : quint16 {
    Off      = 0,
    Oxygen   = 1,    // O2 — carbon steel
    Nitrogen = 2,    // N2 — stainless, aluminum
    Air      = 3,    // Compressed air — thin sheet economy
};

// ============================================================================
// Pierce mode for fiber cutting
// ============================================================================
enum class PierceMode : quint16 {
    Normal     = 0,  // Standard pierce
    StepPierce = 1,  // Step/staged pierce for thick plate
    PrePierce  = 2,  // Pre-pierce all holes then cut
};

// ============================================================================
// GweikeController — Gweike fiber laser via CypCut Modbus TCP + FTP
// ============================================================================
class GweikeController : public IndustrialController {
    Q_OBJECT

public:
    explicit GweikeController(QObject *parent = nullptr);
    ~GweikeController() override;

    // -- Identity (override Industrial defaults) --
    QString name() const override { return QStringLiteral("gweike"); }
    QString displayName() const override { return QStringLiteral("Gweike Fiber Laser (CypCut)"); }

    // -- Connection (auto-applies CypCut preset) --
    bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;

    // -- File upload via FTP to CypCut IPC --
    bool uploadJobFile(const QByteArray &data, const QString &fileName) override;

    // -- Gas assist control --
    bool setAssistGas(AssistGas gas);
    bool setGasPressure(double barOrMpa);
    AssistGas currentGas() const { return currentGas_; }

    // -- Fiber-specific features --
    bool setFocusHeight(double mm);      // Autofocus head position
    bool setPierceDelay(double ms);      // Pierce dwell time
    bool setPierceMode(PierceMode mode);
    bool enableHeightFollowing(bool on); // Capacitive height follower

    // -- Model selection --
    void setModel(const QString &modelId);
    QString modelId() const { return modelId_; }
    GweikeModel modelInfo() const;

    // -- Model database --
    static QVector<GweikeModel> availableModels();
    static const GweikeModel *findModel(const QString &id);

    // -- CypCut extended register addresses --
    // These are beyond the base IndustrialController register map
    struct FiberRegisters {
        // Holding registers for fiber-specific control
        quint16 assistGasType    = 0x2010;  // AssistGas enum value
        quint16 gasPressure_Hi   = 0x2011;  // Gas pressure, float32
        quint16 gasPressure_Lo   = 0x2012;
        quint16 focusHeight_Hi   = 0x2013;  // Focus height, float32 (mm)
        quint16 focusHeight_Lo   = 0x2014;
        quint16 pierceDelay_Hi   = 0x2015;  // Pierce delay, float32 (ms)
        quint16 pierceDelay_Lo   = 0x2016;
        quint16 pierceMode       = 0x2017;  // PierceMode enum value
        quint16 heightFollowing  = 0x2018;  // 0=off, 1=on

        // Input registers for fiber-specific status
        quint16 laserTemp_Hi     = 0x1010;  // Laser source temperature, float32
        quint16 laserTemp_Lo     = 0x1011;
        quint16 nozzleHeight_Hi  = 0x1012;  // Current nozzle-to-plate distance
        quint16 nozzleHeight_Lo  = 0x1013;
        quint16 gasFlowRate      = 0x1014;  // Gas flow rate (L/min * 10)
    };
    FiberRegisters fiberRegs() const { return fiberRegs_; }
    void setFiberRegisters(const FiberRegisters &regs) { fiberRegs_ = regs; }

signals:
    void laserTemperatureUpdated(double celsius);
    void nozzleHeightUpdated(double mm);
    void gasFlowUpdated(double litersPerMin);

private:
    QString modelId_;
    QString ftpHost_;          // Same IP as Modbus, port 21
    AssistGas currentGas_ = AssistGas::Off;
    FiberRegisters fiberRegs_;

    // FTP file upload (blocking, called from background)
    bool ftpUploadFile(const QString &host, const QByteArray &data,
                       const QString &remoteFileName);
};

} // namespace laserapp
