// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// chained_controller.h -- Virtual controller that chains multiple physical controllers.
//
// This controller lets AxisGlam act as the "brains" of a distributed machine:
// one logical machine composed of multiple real controllers. Axis words in
// G-code are routed to subcontrollers by a configurable global->local axis map.

#include "laser_controller.h"

#include <QJsonObject>
#include <QHash>
#include <QVector>
#include <vector>

namespace laserapp {

class ChainedController : public LaserController {
    Q_OBJECT

public:
    explicit ChainedController(QObject *parent = nullptr);
    ~ChainedController() override;

    // Configuration payload (typically MachineSessionConfig::extras):
    // {
    //   "segments": [
    //     {
    //       "id": "seg1",
    //       "controllerId": "grbl",
    //       "serialPort": "COM5",
    //       "baudRate": 115200,
    //       "axisMap": { "X1": "X", "Y1": "Y", "Z1": "Z", "A1": "A" }
    //     },
    //     {
    //       "id": "seg2",
    //       "controllerId": "grbl",
    //       "serialPort": "COM6",
    //       "baudRate": 115200,
    //       "axisMap": { "X2": "X", "Y2": "Y", "Z2": "Z", "A2": "A" }
    //     }
    //   ]
    // }
    void setChainConfig(const QJsonObject &obj);
    QJsonObject chainConfig() const { return chainConfig_; }

    QString name() const override { return QStringLiteral("chained"); }
    QString displayName() const override { return QStringLiteral("Chained Multi-Controller"); }
    ControllerFamily family() const override { return ControllerFamily::MultiAxisRobot; }
    ControllerCaps capabilities() const override;

    ConnectionState connectionState() const override { return connState_; }
    bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) override;
    bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
    bool autoDetect(QString *error = nullptr) override;
    void disconnect() override;

    ControllerStatus status() const override;
    void requestStatusReport() override;

    bool sendProgram(const QString &programText, int startLine = 0) override;
    void cancelJob() override;
    bool pause() override;
    bool resume() override;
    bool isSending() const override;
    bool isPaused() const override;

    bool sendCommand(const QString &line) override;
    bool sendCommands(const QStringList &lines) override;

    bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
    bool jogAxes(const QVector<QPair<char, double>> &moves, double feedRate = 1000) override;
    bool jogAxesNamed(const QVector<AxisMove> &moves, double feedRate = 1000) override;

    bool home() override;
    bool setOrigin() override;
    bool goToOrigin() override;

private:
    struct Segment {
        QString id;
        QString controllerId;
        QString serialPort;
        int baudRate = 115200;
        QString tcpHost;
        quint16 tcpPort = 0;
        QHash<QString, QString> axisMapGlobalToLocal;
        std::unique_ptr<LaserController> controller;
    };

    QJsonObject chainConfig_;
    std::vector<Segment> segments_;
    ConnectionState connState_ = ConnectionState::Disconnected;

    void setConnectionState(ConnectionState s);
    void rebuildFromConfig();
    bool connectSegment(Segment &seg, QString *error = nullptr);

    static QString normalizeAxisId(const QString &axis);
    bool routeAndSendLine(const QString &line);
};

} // namespace laserapp
