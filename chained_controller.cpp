// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "chained_controller.h"

#include "controller_registry.h"
#include "grbl_controller_adapter.h"

#include <QJsonArray>
#include <QSet>

namespace laserapp {

namespace {
struct ChainedRegistrar {
    ChainedRegistrar() {
        ControllerRegistry::instance().registerController({
            QStringLiteral("chained"),
            QStringLiteral("Chained Multi-Controller"),
            ControllerFamily::MultiAxisRobot,
            ControllerCap::SerialTransport | ControllerCap::TcpTransport |
            ControllerCap::GcodeStreaming | ControllerCap::MultiAxis |
            ControllerCap::Jogging | ControllerCap::PauseResume |
            ControllerCap::StatusPolling | ControllerCap::PositionFeedback |
            ControllerCap::ToolChange | ControllerCap::ProbingCycle |
            ControllerCap::WorkOffsets,
            [](QObject *parent) -> std::unique_ptr<LaserController> {
                return std::make_unique<ChainedController>(parent);
            }
        });
    }
} s_chainedRegistrar;
} // namespace

ChainedController::ChainedController(QObject *parent)
    : LaserController(parent)
{
}

ChainedController::~ChainedController() = default;

ControllerCaps ChainedController::capabilities() const
{
    return ControllerCap::SerialTransport | ControllerCap::TcpTransport |
           ControllerCap::GcodeStreaming | ControllerCap::MultiAxis |
           ControllerCap::Jogging | ControllerCap::PauseResume |
           ControllerCap::StatusPolling | ControllerCap::PositionFeedback |
           ControllerCap::ToolChange | ControllerCap::ProbingCycle |
           ControllerCap::WorkOffsets;
}

void ChainedController::setConnectionState(ConnectionState s)
{
    if (connState_ == s) return;
    connState_ = s;
    emit connectionStateChanged(s);
}

QString ChainedController::normalizeAxisId(const QString &axis)
{
    return axis.trimmed().toUpper();
}

void ChainedController::setChainConfig(const QJsonObject &obj)
{
    chainConfig_ = obj;
    rebuildFromConfig();
}

void ChainedController::rebuildFromConfig()
{
    segments_.clear();

    const QJsonArray segs = chainConfig_.value(QStringLiteral("segments")).toArray();
    for (const auto &v : segs) {
        const QJsonObject o = v.toObject();
        Segment seg;
        seg.id = o.value(QStringLiteral("id")).toString();
        seg.controllerId = o.value(QStringLiteral("controllerId")).toString();
        seg.serialPort = o.value(QStringLiteral("serialPort")).toString();
        seg.baudRate = o.value(QStringLiteral("baudRate")).toInt(115200);
        seg.tcpHost = o.value(QStringLiteral("tcpHost")).toString();
        seg.tcpPort = static_cast<quint16>(o.value(QStringLiteral("tcpPort")).toInt(0));

        const QJsonObject axisMap = o.value(QStringLiteral("axisMap")).toObject();
        for (auto it = axisMap.begin(); it != axisMap.end(); ++it)
            seg.axisMapGlobalToLocal.insert(normalizeAxisId(it.key()), it.value().toString().toUpper());

        if (!seg.controllerId.isEmpty()) {
            seg.controller = ControllerRegistry::instance().create(seg.controllerId, this);
            if (!seg.controller && seg.controllerId == QStringLiteral("grbl"))
                seg.controller = std::make_unique<GrblControllerAdapter>(this);
        }

        if (seg.controller)
            segments_.push_back(std::move(seg));
    }
}

bool ChainedController::connectSegment(Segment &seg, QString *error)
{
    if (!seg.controller) {
        if (error) *error = QStringLiteral("Null segment controller");
        return false;
    }

    if (!seg.tcpHost.isEmpty() && seg.tcpPort > 0)
        return seg.controller->connectTcp(seg.tcpHost, seg.tcpPort, error);
    if (!seg.serialPort.isEmpty())
        return seg.controller->connectSerial(seg.serialPort, seg.baudRate, error);
    return seg.controller->autoDetect(error);
}

bool ChainedController::connectSerial(const QString &port, int baudRate, QString *error)
{
    if (segments_.empty()) rebuildFromConfig();
    if (segments_.empty()) {
        if (error) *error = QStringLiteral("No chain segments configured");
        return false;
    }

    // Override first segment with supplied serial endpoint.
    segments_[0].serialPort = port;
    segments_[0].baudRate = baudRate;
    return autoDetect(error);
}

bool ChainedController::connectTcp(const QString &host, quint16 port, QString *error)
{
    if (segments_.empty()) rebuildFromConfig();
    if (segments_.empty()) {
        if (error) *error = QStringLiteral("No chain segments configured");
        return false;
    }

    // Override first segment with supplied TCP endpoint.
    segments_[0].tcpHost = host;
    segments_[0].tcpPort = port;
    return autoDetect(error);
}

bool ChainedController::autoDetect(QString *error)
{
    if (segments_.empty()) rebuildFromConfig();
    if (segments_.empty()) {
        if (error) *error = QStringLiteral("No chain segments configured");
        return false;
    }

    setConnectionState(ConnectionState::Connecting);

    bool okAll = true;
    QString lastError;
    for (auto &seg : segments_) {
        QString localErr;
        if (!connectSegment(seg, &localErr)) {
            okAll = false;
            lastError = localErr;
        }
    }

    setConnectionState(okAll ? ConnectionState::Connected : ConnectionState::Error);
    if (!okAll && error) *error = lastError;
    return okAll;
}

void ChainedController::disconnect()
{
    for (auto &seg : segments_) {
        if (seg.controller)
            seg.controller->disconnect();
    }
    setConnectionState(ConnectionState::Disconnected);
}

ControllerStatus ChainedController::status() const
{
    ControllerStatus out;
    out.connection = connState_;
    out.job = JobState::Idle;
    out.stateString = QStringLiteral("Chained");

    int connectedCount = 0;
    for (const auto &seg : segments_) {
        if (!seg.controller) continue;
        const auto s = seg.controller->status();
        if (seg.controller->connectionState() == ConnectionState::Connected)
            ++connectedCount;

        if (s.job == JobState::Sending)
            out.job = JobState::Sending;
        else if (out.job != JobState::Sending && s.job == JobState::Paused)
            out.job = JobState::Paused;

        out.feedRate = qMax(out.feedRate, s.feedRate);
        out.spindleSpeed = qMax(out.spindleSpeed, s.spindleSpeed);
        out.sentLines = qMax(out.sentLines, s.sentLines);
        out.totalLines = qMax(out.totalLines, s.totalLines);

        for (const auto &ap : s.axes) {
            AxisPosition mapped = ap;
            const QString localKey = normalizeAxisId(mapped.id.isEmpty() ? QString(QChar(mapped.label)) : mapped.id);
            QString globalKey = localKey;
            for (auto it = seg.axisMapGlobalToLocal.begin(); it != seg.axisMapGlobalToLocal.end(); ++it) {
                if (normalizeAxisId(it.value()) == localKey) {
                    globalKey = it.key();
                    break;
                }
            }
            mapped.id = globalKey;
            if (!globalKey.isEmpty())
                mapped.label = globalKey.front().toLatin1();
            out.axes.append(mapped);
        }
    }

    out.stateString = QStringLiteral("Chained (%1/%2 connected)")
        .arg(connectedCount)
        .arg(static_cast<int>(segments_.size()));

    return out;
}

void ChainedController::requestStatusReport()
{
    for (auto &seg : segments_) {
        if (seg.controller)
            seg.controller->requestStatusReport();
    }
    emit statusUpdated(status());
}

bool ChainedController::sendProgram(const QString &programText, int startLine)
{
    Q_UNUSED(startLine);
    const QStringList lines = programText.split(QChar('\n'));
    return sendCommands(lines);
}

void ChainedController::cancelJob()
{
    for (auto &seg : segments_) {
        if (seg.controller)
            seg.controller->cancelJob();
    }
}

bool ChainedController::pause()
{
    bool ok = true;
    for (auto &seg : segments_) {
        if (seg.controller)
            ok = seg.controller->pause() && ok;
    }
    return ok;
}

bool ChainedController::resume()
{
    bool ok = true;
    for (auto &seg : segments_) {
        if (seg.controller)
            ok = seg.controller->resume() && ok;
    }
    return ok;
}

bool ChainedController::isSending() const
{
    for (const auto &seg : segments_) {
        if (seg.controller && seg.controller->isSending())
            return true;
    }
    return false;
}

bool ChainedController::isPaused() const
{
    for (const auto &seg : segments_) {
        if (seg.controller && seg.controller->isPaused())
            return true;
    }
    return false;
}

bool ChainedController::routeAndSendLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) return true;

    // Comments and non-motion lines are broadcast to all children.
    if (trimmed.startsWith(QChar(';')) || trimmed.startsWith(QChar('('))) {
        bool okComment = true;
        for (auto &seg : segments_) {
            if (seg.controller)
                okComment = seg.controller->sendCommand(trimmed) && okComment;
        }
        return okComment;
    }

    const QStringList tokens = trimmed.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) return true;

    struct RoutedToken {
        bool routed = false;
        int index = -1;
        QString token;
    };
    QVector<RoutedToken> routedTokens;
    routedTokens.reserve(tokens.size());
    QSet<int> touched;
    const int segCount = static_cast<int>(segments_.size());

    // Support both classic words (e.g. X12.3) and scalable explicit words
    // (e.g. X7=12.3), where X7 is a logical axis ID from axisMap.
    for (const QString &tok : tokens) {
        QString axisId;
        QString valueSuffix;
        bool candidateAxisToken = false;

        const int eqPos = tok.indexOf(QChar('='));
        if (eqPos > 0) {
            axisId = normalizeAxisId(tok.left(eqPos));
            valueSuffix = tok.mid(eqPos + 1);
            candidateAxisToken = !axisId.isEmpty();
        } else {
            int k = 0;
            while (k < tok.size() && tok[k].isLetter()) ++k;
            axisId = normalizeAxisId(tok.left(k));
            valueSuffix = tok.mid(k);
            candidateAxisToken = !axisId.isEmpty() && !valueSuffix.isEmpty();
        }

        int routedIndex = -1;
        QString routedPrefix;
        if (candidateAxisToken) {
            for (int i = 0; i < segCount; ++i) {
                const auto it = segments_[i].axisMapGlobalToLocal.find(axisId);
                if (it != segments_[i].axisMapGlobalToLocal.end()) {
                    routedIndex = i;
                    routedPrefix = normalizeAxisId(it.value());
                    break;
                }
            }
        }

        if (routedIndex >= 0) {
            routedTokens.push_back({true, routedIndex, routedPrefix + valueSuffix});
            touched.insert(routedIndex);
        } else {
            routedTokens.push_back({false, -1, tok});
        }
    }

    // If nothing was axis-routed, broadcast whole line.
    if (touched.isEmpty()) {
        bool okBroadcast = true;
        for (auto &seg : segments_) {
            if (seg.controller)
                okBroadcast = seg.controller->sendCommand(trimmed) && okBroadcast;
        }
        return okBroadcast;
    }

    QVector<QStringList> perSeg(segCount);
    for (const auto &rt : routedTokens) {
        if (rt.routed) {
            perSeg[rt.index].append(rt.token);
            continue;
        }
        for (int idx : touched)
            perSeg[idx].append(rt.token);
    }

    bool ok = true;
    for (int i = 0; i < segCount; ++i) {
        if (!touched.contains(i)) continue;
        if (!segments_[i].controller) continue;
        const QString outLine = perSeg[i].join(QChar(' '));
        if (!outLine.isEmpty())
            ok = segments_[i].controller->sendCommand(outLine) && ok;
    }
    return ok;
}

bool ChainedController::sendCommand(const QString &line)
{
    return routeAndSendLine(line);
}

bool ChainedController::sendCommands(const QStringList &lines)
{
    bool ok = true;
    for (const auto &l : lines)
        ok = routeAndSendLine(l) && ok;
    return ok;
}

bool ChainedController::jog(double dx, double dy, double dz, double feedRate)
{
    QVector<QPair<char, double>> moves;
    if (qAbs(dx) > 1e-9) moves.append(qMakePair('X', dx));
    if (qAbs(dy) > 1e-9) moves.append(qMakePair('Y', dy));
    if (qAbs(dz) > 1e-9) moves.append(qMakePair('Z', dz));
    return jogAxes(moves, feedRate);
}

bool ChainedController::jogAxes(const QVector<QPair<char, double>> &moves, double feedRate)
{
    if (moves.isEmpty()) return true;

    // Reuse routing by generating one jog line in global axis space.
    QStringList words;
    words << QStringLiteral("$J=G91");
    for (const auto &m : moves)
        words << QStringLiteral("%1%2").arg(QChar(m.first)).arg(m.second, 0, 'f', 3);
    words << QStringLiteral("F%1").arg(feedRate, 0, 'f', 0);

    return sendCommand(words.join(QChar(' ')));
}

bool ChainedController::jogAxesNamed(const QVector<AxisMove> &moves, double feedRate)
{
    if (moves.isEmpty()) return true;

    QStringList words;
    words << QStringLiteral("$J=G91");
    for (const auto &m : moves) {
        const QString axisId = normalizeAxisId(m.first);
        if (axisId.isEmpty())
            continue;
        words << QStringLiteral("%1=%2").arg(axisId).arg(m.second, 0, 'f', 3);
    }
    words << QStringLiteral("F%1").arg(feedRate, 0, 'f', 0);

    if (words.size() <= 2)
        return false;
    return sendCommand(words.join(QChar(' ')));
}

bool ChainedController::home()
{
    bool ok = true;
    for (auto &seg : segments_) {
        if (seg.controller)
            ok = seg.controller->home() && ok;
    }
    return ok;
}

bool ChainedController::setOrigin()
{
    bool ok = true;
    for (auto &seg : segments_) {
        if (seg.controller)
            ok = seg.controller->setOrigin() && ok;
    }
    return ok;
}

bool ChainedController::goToOrigin()
{
    bool ok = true;
    for (auto &seg : segments_) {
        if (seg.controller)
            ok = seg.controller->goToOrigin() && ok;
    }
    return ok;
}

} // namespace laserapp
