// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gweike_controller.h"
#include "controller_registry.h"

#include <QTcpSocket>
#include <QTimer>
#include <QDataStream>

namespace laserapp {

// ============================================================================
// Auto-registration — makes "gweike" available via ControllerRegistry
// ============================================================================
namespace {
struct GweikeRegistrar {
    GweikeRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("gweike"),
            QStringLiteral("Gweike Fiber Laser (CypCut)"),
            ControllerFamily::Industrial,
            ControllerCap::TcpTransport | ControllerCap::FileUpload |
            ControllerCap::Homing | ControllerCap::Jogging |
            ControllerCap::PauseResume | ControllerCap::StatusPolling |
            ControllerCap::PositionFeedback | ControllerCap::Framing |
            ControllerCap::RealtimeOverride | ControllerCap::MultiAxis,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<GweikeController>(parent);
            }
        });
    }
} s_gweikeRegistrar;
} // anonymous namespace

// ============================================================================
// Gweike model database
// ============================================================================
static const QVector<GweikeModel> &gweikeModelDb() {
    static const QVector<GweikeModel> db = {
        // Mid-power series
        { QStringLiteral("LF1390"),
          QStringLiteral("LF1390 Compact Fiber Laser"),
          QStringLiteral("LF"), 1300, 900, 1000, 2000, 100.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("LF3015CN"),
          QStringLiteral("LF3015CN Mid-Power Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 4000, 120.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("LF3015E"),
          QStringLiteral("LF3015E Economic Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 3000, 100.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("LF3015E_PRO"),
          QStringLiteral("LF3015E PRO Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 4000, 120.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("LF3015L"),
          QStringLiteral("LF3015L Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 3000, 120.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("LF3015LN"),
          QStringLiteral("LF3015LN Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 4000, 120.0, 1.0, 0.02,
          false, false, false },

        // Plate + Tube combos
        { QStringLiteral("LF3015CNR"),
          QStringLiteral("LF3015CNR Plate & Tube Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 4000, 120.0, 1.0, 0.02,
          true, false, false },
        { QStringLiteral("LF3015LNR"),
          QStringLiteral("LF3015LNR Plate & Tube Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 4000, 120.0, 1.0, 0.02,
          true, false, false },

        // GA series — fully enclosed, high power
        { QStringLiteral("GA3015"),
          QStringLiteral("GA Series 3015 Enclosed Fiber Laser"),
          QStringLiteral("GA"), 3000, 1500, 1000, 8000, 120.0, 1.5, 0.02,
          false, false, false },
        { QStringLiteral("GA4020"),
          QStringLiteral("GA Series 4020 Enclosed Fiber Laser"),
          QStringLiteral("GA"), 4000, 2000, 2000, 8000, 120.0, 1.5, 0.02,
          false, false, false },
        { QStringLiteral("GA6025"),
          QStringLiteral("GA Series 6025 Enclosed Fiber Laser"),
          QStringLiteral("GA"), 6000, 2500, 3000, 8000, 120.0, 1.5, 0.02,
          false, false, false },

        // GA tube+plate variants
        { QStringLiteral("LF3015GAR"),
          QStringLiteral("GAR Series Tube & Plate Fiber Laser"),
          QStringLiteral("GA"), 3000, 1500, 1000, 6000, 120.0, 1.5, 0.02,
          true, false, false },
        { QStringLiteral("LF4020GAR"),
          QStringLiteral("GAR Series 4020 Tube & Plate Fiber Laser"),
          QStringLiteral("GA"), 4000, 2000, 2000, 6000, 120.0, 1.5, 0.02,
          true, false, false },

        // Auto-loading variants
        { QStringLiteral("LF3015GAS"),
          QStringLiteral("GAS Auto Loading/Unloading Fiber Laser"),
          QStringLiteral("GA"), 3000, 1500, 1000, 8000, 120.0, 1.5, 0.02,
          false, true, false },
        { QStringLiteral("LF3015GAL"),
          QStringLiteral("GAL Loading Device Dual Fiber Laser"),
          QStringLiteral("GA"), 3000, 1500, 1000, 8000, 120.0, 1.5, 0.02,
          false, true, false },

        // Coil-fed
        { QStringLiteral("LF3015MB"),
          QStringLiteral("LF3015MB Coiled Material Fiber Laser"),
          QStringLiteral("LF"), 3000, 1500, 1000, 6000, 120.0, 1.0, 0.02,
          false, false, true },

        // GH series — ultra-high-power, large format
        { QStringLiteral("GH4020"),
          QStringLiteral("GH4020 High-Power Large Format Fiber Laser"),
          QStringLiteral("GH"), 4000, 2000, 6000, 15000, 120.0, 1.5, 0.02,
          false, false, false },
        { QStringLiteral("GH6025"),
          QStringLiteral("GH6025 High-Power Large Format Fiber Laser"),
          QStringLiteral("GH"), 6000, 2500, 6000, 15000, 120.0, 1.5, 0.02,
          false, false, false },
        { QStringLiteral("GH8025"),
          QStringLiteral("GH8025 High-Power Large Format Fiber Laser"),
          QStringLiteral("GH"), 8000, 2500, 8000, 15000, 120.0, 1.5, 0.02,
          false, false, false },
        { QStringLiteral("GH12025"),
          QStringLiteral("GH12025 High-Power Large Format Fiber Laser"),
          QStringLiteral("GH"), 12000, 2500, 10000, 15000, 120.0, 1.5, 0.02,
          false, false, false },

        // GC / GCR — double platform, plate+tube
        { QStringLiteral("GC3015"),
          QStringLiteral("GC Series Double Platform Fiber Laser"),
          QStringLiteral("GC"), 3000, 1500, 1000, 6000, 120.0, 1.0, 0.02,
          false, false, false },
        { QStringLiteral("GCR3015"),
          QStringLiteral("GCR Series Plate & Tube Fiber Laser"),
          QStringLiteral("GC"), 3000, 1500, 1000, 6000, 120.0, 1.0, 0.02,
          true, false, false },

        // P series — CE enclosed
        { QStringLiteral("P3015"),
          QStringLiteral("P Series CE Enclosed Fiber Laser"),
          QStringLiteral("P"), 3000, 1500, 1000, 6000, 120.0, 1.0, 0.02,
          false, false, false },

        // Tube-only machines
        { QStringLiteral("GKS9036T3L"),
          QStringLiteral("GKS9036T3L Three-Chuck Tube Laser"),
          QStringLiteral("GKS"), 9000, 360, 1000, 6000, 120.0, 1.0, 0.02,
          true, false, false },
        { QStringLiteral("GKS6024T2"),
          QStringLiteral("GKS6024T2 Professional Tube Laser"),
          QStringLiteral("GKS"), 6000, 240, 1000, 4000, 120.0, 1.0, 0.02,
          true, false, false },

        // Dual-use
        { QStringLiteral("LF1325LC"),
          QStringLiteral("LF1325LC Fiber & CO2 Dual-Use Laser"),
          QStringLiteral("LF"), 1300, 2500, 500, 2000, 100.0, 1.0, 0.02,
          false, false, false },

        // 3D 5-axis robot cutter
        { QStringLiteral("LF1800_3D"),
          QStringLiteral("LF1800 3D Five-Axis Laser Cutting Robot"),
          QStringLiteral("LF"), 1800, 1800, 1000, 4000, 60.0, 1.0, 0.05,
          false, false, false },
    };
    return db;
}

// ============================================================================
// Construction
// ============================================================================
GweikeController::GweikeController(QObject *parent)
    : IndustrialController(parent)
{
    // Auto-apply CypCut register preset — Gweike machines use CypCut
    applyPreset(Preset::CypCut);
}

GweikeController::~GweikeController() = default;

// ============================================================================
// Connection — stores host for FTP and delegates to IndustrialController
// ============================================================================
bool GweikeController::connectTcp(const QString &host, quint16 port, QString *error) {
    // Store the host for FTP file upload (same machine, port 21)
    ftpHost_ = host;

    // Delegate Modbus TCP connection to IndustrialController
    return IndustrialController::connectTcp(host, port, error);
}

// ============================================================================
// File upload via FTP to CypCut's Windows IPC filesystem
// ============================================================================
bool GweikeController::uploadJobFile(const QByteArray &data, const QString &fileName) {
    if (ftpHost_.isEmpty()) {
        emit logMessage(QStringLiteral("Gweike: Cannot upload — not connected."));
        return false;
    }

    emit logMessage(QStringLiteral("Gweike: Uploading %1 (%2 bytes) via FTP...")
                        .arg(fileName).arg(data.size()));

    if (!ftpUploadFile(ftpHost_, data, fileName)) {
        emit logMessage(QStringLiteral("Gweike: FTP upload failed for %1").arg(fileName));
        return false;
    }

    emit logMessage(QStringLiteral("Gweike: Upload complete — %1").arg(fileName));

    // After upload, trigger CypCut to start the job via Modbus command
    return sendCommand(CmdCode::StartJob);
}

// ============================================================================
// FTP upload implementation using raw TCP (Qt doesn't have QFtp in Qt6)
//
// FTP active mode, plain text (CypCut IPC is on a local/private network).
// Uploads to CypCut's default import directory.
// ============================================================================
bool GweikeController::ftpUploadFile(const QString &host, const QByteArray &data,
                                     const QString &remoteFileName) {
    // CypCut FTP default credentials (machine-local, not internet-facing)
    const QString user = QStringLiteral("cypcut");
    const QString pass = QStringLiteral("cypcut");
    const quint16 ftpPort = 21;
    const int timeout = 5000;

    // --- Control connection ---
    QTcpSocket ctrl;
    ctrl.connectToHost(host, ftpPort);
    if (!ctrl.waitForConnected(timeout)) {
        emit logMessage(QStringLiteral("Gweike FTP: Connection failed — %1").arg(ctrl.errorString()));
        return false;
    }

    auto readResponse = [&ctrl, timeout]() -> QString {
        if (!ctrl.waitForReadyRead(timeout)) return QString();
        return QString::fromUtf8(ctrl.readAll()).trimmed();
    };

    auto sendCmd = [&ctrl](const QString &cmd) {
        ctrl.write((cmd + QStringLiteral("\r\n")).toUtf8());
        ctrl.flush();
    };

    // Read server banner
    QString resp = readResponse();
    if (resp.isEmpty() || !resp.startsWith(QLatin1Char('2'))) {
        emit logMessage(QStringLiteral("Gweike FTP: Bad banner — %1").arg(resp));
        return false;
    }

    // Login
    sendCmd(QStringLiteral("USER %1").arg(user));
    resp = readResponse();
    if (!resp.startsWith(QLatin1String("331"))) {
        emit logMessage(QStringLiteral("Gweike FTP: USER rejected — %1").arg(resp));
        return false;
    }

    sendCmd(QStringLiteral("PASS %1").arg(pass));
    resp = readResponse();
    if (!resp.startsWith(QLatin1Char('2'))) {
        emit logMessage(QStringLiteral("Gweike FTP: Login failed — %1").arg(resp));
        return false;
    }

    // Binary mode
    sendCmd(QStringLiteral("TYPE I"));
    resp = readResponse();

    // Passive mode — get data port
    sendCmd(QStringLiteral("PASV"));
    resp = readResponse();
    if (!resp.startsWith(QLatin1String("227"))) {
        emit logMessage(QStringLiteral("Gweike FTP: PASV failed — %1").arg(resp));
        return false;
    }

    // Parse PASV response: 227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)
    int start = resp.indexOf(QLatin1Char('('));
    int end = resp.indexOf(QLatin1Char(')'));
    if (start < 0 || end < 0) {
        emit logMessage(QStringLiteral("Gweike FTP: Cannot parse PASV response"));
        return false;
    }
    QStringList parts = resp.mid(start + 1, end - start - 1).split(QLatin1Char(','));
    if (parts.size() < 6) {
        emit logMessage(QStringLiteral("Gweike FTP: Malformed PASV response"));
        return false;
    }
    quint16 dataPort = static_cast<quint16>(parts[4].toInt() * 256 + parts[5].toInt());

    // Open data connection
    QTcpSocket dataSock;
    dataSock.connectToHost(host, dataPort);
    if (!dataSock.waitForConnected(timeout)) {
        emit logMessage(QStringLiteral("Gweike FTP: Data connection failed"));
        return false;
    }

    // STOR command — upload to CypCut import directory
    const QString remotePath = QStringLiteral("/CypCut/Import/%1").arg(remoteFileName);
    sendCmd(QStringLiteral("STOR %1").arg(remotePath));
    resp = readResponse();
    if (!resp.startsWith(QLatin1String("150")) && !resp.startsWith(QLatin1String("125"))) {
        emit logMessage(QStringLiteral("Gweike FTP: STOR rejected — %1").arg(resp));
        dataSock.disconnectFromHost();
        return false;
    }

    // Send file data
    dataSock.write(data);
    dataSock.flush();
    dataSock.waitForBytesWritten(timeout);
    dataSock.disconnectFromHost();
    dataSock.waitForDisconnected(timeout);

    // Read transfer confirmation
    resp = readResponse();
    bool ok = resp.startsWith(QLatin1Char('2'));

    // Logout
    sendCmd(QStringLiteral("QUIT"));
    ctrl.disconnectFromHost();

    return ok;
}

// ============================================================================
// Gas assist control
// ============================================================================
bool GweikeController::setAssistGas(AssistGas gas) {
    if (!writeRegister(fiberRegs_.assistGasType, static_cast<quint16>(gas)))
        return false;
    currentGas_ = gas;

    const char *names[] = {"Off", "Oxygen (O2)", "Nitrogen (N2)", "Compressed Air"};
    emit logMessage(QStringLiteral("Gweike: Assist gas set to %1")
                        .arg(QLatin1String(names[static_cast<int>(gas)])));
    return true;
}

bool GweikeController::setGasPressure(double barOrMpa) {
    quint16 hi, lo;
    floatToRegs(static_cast<float>(barOrMpa), hi, lo);
    QVector<quint16> regs = {hi, lo};
    return sendWriteMultipleRegisters(fiberRegs_.gasPressure_Hi, regs);
}

// ============================================================================
// Fiber-specific features
// ============================================================================
bool GweikeController::setFocusHeight(double mm) {
    quint16 hi, lo;
    floatToRegs(static_cast<float>(mm), hi, lo);
    QVector<quint16> regs = {hi, lo};
    bool ok = sendWriteMultipleRegisters(fiberRegs_.focusHeight_Hi, regs);
    if (ok)
        emit logMessage(QStringLiteral("Gweike: Focus height set to %1 mm").arg(mm, 0, 'f', 2));
    return ok;
}

bool GweikeController::setPierceDelay(double ms) {
    quint16 hi, lo;
    floatToRegs(static_cast<float>(ms), hi, lo);
    QVector<quint16> regs = {hi, lo};
    return sendWriteMultipleRegisters(fiberRegs_.pierceDelay_Hi, regs);
}

bool GweikeController::setPierceMode(PierceMode mode) {
    return writeRegister(fiberRegs_.pierceMode, static_cast<quint16>(mode));
}

bool GweikeController::enableHeightFollowing(bool on) {
    bool ok = writeRegister(fiberRegs_.heightFollowing, on ? 1 : 0);
    if (ok)
        emit logMessage(QStringLiteral("Gweike: Height following %1")
                            .arg(on ? QStringLiteral("enabled") : QStringLiteral("disabled")));
    return ok;
}

// ============================================================================
// Model selection
// ============================================================================
void GweikeController::setModel(const QString &modelId) {
    modelId_ = modelId;
    emit logMessage(QStringLiteral("Gweike: Model set to %1").arg(modelId));
}

GweikeModel GweikeController::modelInfo() const {
    const GweikeModel *m = findModel(modelId_);
    if (m) return *m;
    // Default to LF3015CN if model not found
    return gweikeModelDb().first();
}

QVector<GweikeModel> GweikeController::availableModels() {
    return gweikeModelDb();
}

const GweikeModel *GweikeController::findModel(const QString &id) {
    const auto &db = gweikeModelDb();
    for (const auto &m : db) {
        if (m.id == id)
            return &m;
    }
    return nullptr;
}

} // namespace laserapp
