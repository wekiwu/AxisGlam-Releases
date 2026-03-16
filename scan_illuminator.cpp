// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "scan_illuminator.h"

#include <QAbstractSocket>
#include <QTcpSocket>
#include <QTimer>

#ifdef LASERAPP_USE_QT_SERIALPORT
#  include <QSerialPort>
#  include <QSerialPortInfo>
#endif

namespace laserapp {

ScanIlluminator::ScanIlluminator(QObject *parent)
    : QObject(parent)
    , reconnTimer_(new QTimer(this))
{
    reconnTimer_->setSingleShot(true);
    reconnTimer_->setInterval(3000);
    connect(reconnTimer_, &QTimer::timeout, this, &ScanIlluminator::onReconnect);
}

ScanIlluminator::~ScanIlluminator()
{
    clearDevice();
}

// static
QStringList ScanIlluminator::availableSerialPorts()
{
    QStringList result;
#ifdef LASERAPP_USE_QT_SERIALPORT
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts())
        result.append(info.portName());
#endif
    return result;
}

void ScanIlluminator::connectSerial(const QString &portName, int baud)
{
    clearDevice();
    useTcp_     = false;
    lastSerial_ = portName;
    lastBaud_   = baud;
#ifdef LASERAPP_USE_QT_SERIALPORT
    auto *sp = new QSerialPort(portName, this);
    sp->setBaudRate(baud);
    sp->setDataBits(QSerialPort::Data8);
    sp->setParity(QSerialPort::NoParity);
    sp->setStopBits(QSerialPort::OneStop);
    sp->setFlowControl(QSerialPort::NoFlowControl);
    if (!sp->open(QIODevice::WriteOnly)) {
        sp->deleteLater();
        emit errorOccurred(tr("Cannot open %1: %2").arg(portName, sp->errorString()));
        return;
    }
    device_    = sp;
    connected_ = true;
    emit connected();
#else
    emit errorOccurred(tr("Serial port support not compiled in."));
#endif
}

void ScanIlluminator::connectTcp(const QString &host, quint16 port)
{
    clearDevice();
    useTcp_   = true;
    lastHost_ = host;
    lastPort_ = port;

    auto *sock = new QTcpSocket(this);
    hookupDevice(sock);
    sock->connectToHost(host, port);
}

void ScanIlluminator::hookupDevice(QIODevice *dev)
{
    device_ = dev;
    auto *sock = qobject_cast<QAbstractSocket*>(dev);
    if (!sock) return;
    connect(sock, &QAbstractSocket::connected, this, [this]() {
        connected_ = true;
        emit connected();
    });
    connect(sock, &QAbstractSocket::disconnected, this, [this]() {
        clearDevice();
        reconnTimer_->start();
    });
    connect(sock, &QAbstractSocket::errorOccurred, this,
            [this, sock](QAbstractSocket::SocketError) {
        emit errorOccurred(sock->errorString());
        clearDevice();
        reconnTimer_->start();
    });
}

void ScanIlluminator::clearDevice()
{
    reconnTimer_->stop();
    if (device_) {
        if (auto *dev = qobject_cast<QIODevice*>(device_)) dev->close();
        device_->deleteLater();
        device_ = nullptr;
    }
    if (connected_) {
        connected_ = false;
        emit disconnected();
    }
}

void ScanIlluminator::disconnectAll()
{
    clearDevice();
}

void ScanIlluminator::onReconnect()
{
    if (connected_) return;
    if (useTcp_) connectTcp(lastHost_, lastPort_);
    else         connectSerial(lastSerial_, lastBaud_);
}

void ScanIlluminator::send(const QString &cmd)
{
    if (!device_) return;
    auto *dev = qobject_cast<QIODevice*>(device_);
    if (!dev || !dev->isOpen()) return;
    dev->write((cmd + QLatin1Char('\n')).toUtf8());
}

void ScanIlluminator::triggerFlash(int ms)         { send(QStringLiteral("FLASH %1").arg(ms)); }
void ScanIlluminator::setLaserOn(bool on)          { send(on ? QStringLiteral("LASER ON") : QStringLiteral("LASER OFF")); }
void ScanIlluminator::selectLaser(int i, bool on)  { send(QStringLiteral("LASER INDEX %1").arg(i)); if (on) setLaserOn(true); }
void ScanIlluminator::setLaserColor(const QColor &c) {
    send(QStringLiteral("LASER COLOR %1 %2 %3").arg(c.red()).arg(c.green()).arg(c.blue()));
}
void ScanIlluminator::setIrOn(bool on)  { send(on ? QStringLiteral("IR ON") : QStringLiteral("IR OFF")); }
void ScanIlluminator::setStrobe(int hz) { send(QStringLiteral("STROBE %1").arg(hz)); }
void ScanIlluminator::stopStrobe()      { send(QStringLiteral("STROBE OFF")); }

} // namespace laserapp
