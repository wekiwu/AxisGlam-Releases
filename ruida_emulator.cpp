// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// ruida_emulator.cpp — Ruida DSP emulation server implementation.
//
// Listens on UDP 50200/50207 and optional TCP 5005 (LB2RD bridge),
// parses incoming Ruida protocol packets, and routes decoded commands
// to the application's active laser controller via callbacks.

#include "ruida_emulator.h"
#include "ruida_protocol.h"

#include <QUdpSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkDatagram>
#include <QDebug>

namespace laserapp {

// ── Constructor / Destructor ────────────────────────────────────────────

RuidaEmulator::RuidaEmulator(QObject *parent)
    : QObject(parent)
{
    buildSwizzleTables(0x88);
}

RuidaEmulator::~RuidaEmulator()
{
    stop();
}

// ── Swizzle tables ──────────────────────────────────────────────────────

void RuidaEmulator::buildSwizzleTables(uint8_t magic)
{
    // Build using the same algorithm as ruida_protocol.h
    for (int i = 0; i < 256; ++i) {
        uint8_t b = static_cast<uint8_t>(i);
        // Ruida swizzle: rotate + XOR with magic key
        uint8_t s = ((b >> 1) | (b << 7)) ^ magic;
        lutSwizzle_[i] = s;
    }
    // Build inverse
    for (int i = 0; i < 256; ++i)
        lutUnswizzle_[lutSwizzle_[i]] = static_cast<uint8_t>(i);
}

QByteArray RuidaEmulator::swizzle(const QByteArray &data) const
{
    QByteArray out(data.size(), Qt::Uninitialized);
    for (int i = 0; i < data.size(); ++i)
        out[i] = static_cast<char>(lutSwizzle_[static_cast<uint8_t>(data[i])]);
    return out;
}

QByteArray RuidaEmulator::unswizzle(const QByteArray &data) const
{
    QByteArray out(data.size(), Qt::Uninitialized);
    for (int i = 0; i < data.size(); ++i)
        out[i] = static_cast<char>(lutUnswizzle_[static_cast<uint8_t>(data[i])]);
    return out;
}

// ── Start / Stop ────────────────────────────────────────────────────────

bool RuidaEmulator::start(const RuidaEmulatorConfig &config)
{
    if (running_) stop();
    config_ = config;
    buildSwizzleTables(config_.magicKey);

    // Data channel (UDP 50200)
    dataSocket_ = new QUdpSocket(this);
    if (!dataSocket_->bind(config_.bindAddress, config_.dataPort)) {
        emit logMessage(QStringLiteral("Ruida Emulator: cannot bind data port %1: %2")
                            .arg(config_.dataPort).arg(dataSocket_->errorString()));
        delete dataSocket_; dataSocket_ = nullptr;
        return false;
    }
    connect(dataSocket_, &QUdpSocket::readyRead, this, &RuidaEmulator::onDatagramReady);

    // Jog channel (UDP 50207)
    jogSocket_ = new QUdpSocket(this);
    if (!jogSocket_->bind(config_.bindAddress, config_.jogPort)) {
        emit logMessage(QStringLiteral("Ruida Emulator: cannot bind jog port %1")
                            .arg(config_.jogPort));
        // Non-fatal — jog is optional
    } else {
        connect(jogSocket_, &QUdpSocket::readyRead, this, &RuidaEmulator::onJogDatagramReady);
    }

    // LB2RD TCP bridge (port 5005)
    bridgeServer_ = new QTcpServer(this);
    if (bridgeServer_->listen(config_.bindAddress, config_.bridgePort)) {
        connect(bridgeServer_, &QTcpServer::newConnection,
                this, &RuidaEmulator::onBridgeNewConnection);
        emit logMessage(QStringLiteral("Ruida Emulator: LB2RD bridge on port %1")
                            .arg(config_.bridgePort));
    }

    running_ = true;
    emit logMessage(QStringLiteral("Ruida Emulator started (UDP %1/%2, TCP %3)")
                        .arg(config_.dataPort).arg(config_.jogPort).arg(config_.bridgePort));
    emit started();
    return true;
}

void RuidaEmulator::stop()
{
    if (!running_) return;

    if (dataSocket_) { dataSocket_->close(); delete dataSocket_; dataSocket_ = nullptr; }
    if (jogSocket_)  { jogSocket_->close();  delete jogSocket_;  jogSocket_ = nullptr; }
    if (bridgeClient_) { bridgeClient_->close(); bridgeClient_ = nullptr; }
    if (bridgeServer_) { bridgeServer_->close(); delete bridgeServer_; bridgeServer_ = nullptr; }

    running_ = false;
    emit logMessage(QStringLiteral("Ruida Emulator stopped"));
    emit stopped();
}

// ── UDP data channel ────────────────────────────────────────────────────

void RuidaEmulator::onDatagramReady()
{
    while (dataSocket_->hasPendingDatagrams()) {
        QNetworkDatagram dg = dataSocket_->receiveDatagram();
        processPacket(dg.data(), dg.senderAddress(), dg.senderPort());
    }
}

void RuidaEmulator::onJogDatagramReady()
{
    while (jogSocket_->hasPendingDatagrams()) {
        QNetworkDatagram dg = jogSocket_->receiveDatagram();
        processRealtime(dg.data(), dg.senderAddress(), dg.senderPort());
    }
}

// ── TCP bridge ──────────────────────────────────────────────────────────

void RuidaEmulator::onBridgeNewConnection()
{
    if (bridgeClient_) {
        bridgeClient_->close();
        bridgeClient_ = nullptr;
    }
    bridgeClient_ = bridgeServer_->nextPendingConnection();
    if (bridgeClient_) {
        connect(bridgeClient_, &QTcpSocket::readyRead,
                this, &RuidaEmulator::onBridgeDataReady);
        emit logMessage(QStringLiteral("LB2RD bridge client connected from %1")
                            .arg(bridgeClient_->peerAddress().toString()));
    }
}

void RuidaEmulator::onBridgeDataReady()
{
    if (!bridgeClient_) return;
    QByteArray data = bridgeClient_->readAll();
    // LB2RD bridge: data is the same Ruida protocol, just over TCP
    processPacket(data, bridgeClient_->peerAddress(), bridgeClient_->peerPort());
}

// ── Protocol parsing ────────────────────────────────────────────────────

void RuidaEmulator::processPacket(const QByteArray &raw,
                                   const QHostAddress &sender, quint16 senderPort)
{
    if (raw.isEmpty()) return;

    // ACK immediately
    QByteArray ack(1, static_cast<char>(0xCC));
    sendReply(swizzle(ack), sender, senderPort);

    // Unswizzle the data
    QByteArray data = unswizzle(raw);
    if (data.isEmpty()) return;

    uint8_t cmd0 = static_cast<uint8_t>(data[0]);

    if (config_.verbose) {
        emit logMessage(QStringLiteral("Ruida Emu RX: %1 (%2 bytes)")
                            .arg(cmd0, 2, 16, QChar('0')).arg(data.size()));
    }

    // ── File transfer ──────────────────────────────────────────
    if (cmd0 == 0xE5) {
        if (data.size() >= 2) {
            uint8_t sub = static_cast<uint8_t>(data[1]);
            if (sub == 0x00) {
                // File start
                fileBuffer_.clear();
                fileActive_ = true;
                emit commandReceived(QStringLiteral("File upload started"));
            } else if (sub == 0x01 && fileActive_) {
                // File data chunk
                fileBuffer_.append(data.mid(2));
            } else if (sub == 0x02 && fileActive_) {
                // File end
                fileActive_ = false;
                emit commandReceived(QStringLiteral("File upload complete (%1 bytes)")
                                         .arg(fileBuffer_.size()));
                emit fileReceived(fileBuffer_);
                if (callbacks_.onFileReceived)
                    callbacks_.onFileReceived(fileBuffer_);
            }
        }
        return;
    }

    // ── Movement commands ──────────────────────────────────────
    if (cmd0 == 0x88 && data.size() >= 9) {
        // Absolute move
        // Decode position from Ruida 5-byte encoding
        // Simplified: extract X,Y from bytes
        emit commandReceived(QStringLiteral("Move absolute"));
        return;
    }

    if (cmd0 == 0xA8 && data.size() >= 9) {
        // Absolute cut
        emit commandReceived(QStringLiteral("Cut absolute"));
        return;
    }

    // ── Layer settings ─────────────────────────────────────────
    if (cmd0 == 0xC6) {
        emit commandReceived(QStringLiteral("Layer settings"));
        return;
    }

    // ── End of file marker ─────────────────────────────────────
    if (cmd0 == 0xD7) {
        emit commandReceived(QStringLiteral("End of file"));
        return;
    }

    // Unknown command — log it
    if (config_.verbose) {
        emit logMessage(QStringLiteral("Ruida Emu: unknown cmd 0x%1")
                            .arg(cmd0, 2, 16, QChar('0')));
    }
}

void RuidaEmulator::processRealtime(const QByteArray &data,
                                     const QHostAddress &sender, quint16 senderPort)
{
    if (data.isEmpty()) return;

    // Realtime commands are NOT swizzled
    QByteArray ack(1, static_cast<char>(0xCC));
    sendReply(ack, sender, senderPort);

    if (data.size() < 2) return;

    uint8_t b0 = static_cast<uint8_t>(data[0]);
    uint8_t b1 = static_cast<uint8_t>(data[1]);

    if (b0 == 0xDA) {
        switch (b1) {
        case 0x00:
            emit commandReceived(QStringLiteral("Stop"));
            if (callbacks_.onStop) callbacks_.onStop();
            break;
        case 0x01:
            emit commandReceived(QStringLiteral("Pause"));
            if (callbacks_.onPause) callbacks_.onPause();
            break;
        case 0x06:
            emit commandReceived(QStringLiteral("Home"));
            if (callbacks_.onHome) callbacks_.onHome();
            break;
        case 0x08:
            emit commandReceived(QStringLiteral("Origin"));
            if (callbacks_.onOrigin) callbacks_.onOrigin();
            break;
        case 0x0A:
            emit commandReceived(QStringLiteral("Jog Up"));
            if (callbacks_.onJog) callbacks_.onJog(0, -1);
            break;
        case 0x0B:
            emit commandReceived(QStringLiteral("Jog Down"));
            if (callbacks_.onJog) callbacks_.onJog(0, 1);
            break;
        case 0x0C:
            emit commandReceived(QStringLiteral("Jog Left"));
            if (callbacks_.onJog) callbacks_.onJog(-1, 0);
            break;
        case 0x0D:
            emit commandReceived(QStringLiteral("Jog Right"));
            if (callbacks_.onJog) callbacks_.onJog(1, 0);
            break;
        default:
            emit commandReceived(QStringLiteral("Realtime 0xDA%1")
                                     .arg(b1, 2, 16, QChar('0')));
            break;
        }
    }
}

void RuidaEmulator::sendReply(const QByteArray &data,
                               const QHostAddress &addr, quint16 port)
{
    if (dataSocket_)
        dataSocket_->writeDatagram(data, addr, port);
}

} // namespace laserapp
