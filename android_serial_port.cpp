// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "android_serial_port.h"
#include "android_usb_bridge.h"

#include <QDebug>

namespace laserapp {

static constexpr int kMaxAndroidReadBufferBytes = 256 * 1024;

AndroidSerialPort::AndroidSerialPort(QObject *parent)
    : QIODevice(parent)
{
    pollTimer_ = new QTimer(this);
    pollTimer_->setInterval(20); // 50Hz polling for responsive reads
    connect(pollTimer_, &QTimer::timeout, this, &AndroidSerialPort::pollRead);
}

AndroidSerialPort::~AndroidSerialPort()
{
    close();
}

void AndroidSerialPort::setPortName(const QString &name)
{
    if (isOpen()) {
        qWarning() << "AndroidSerialPort: cannot change port name while open";
        return;
    }
    portName_ = name;
}

QString AndroidSerialPort::portName() const
{
    return portName_;
}

bool AndroidSerialPort::setBaudRate(int baudRate)
{
    if (isOpen()) {
        qWarning() << "AndroidSerialPort: cannot change baud rate while open";
        return false;
    }
    baudRate_ = baudRate;
    return true;
}

int AndroidSerialPort::baudRate() const
{
    return baudRate_;
}

bool AndroidSerialPort::open()
{
    if (isOpen()) {
        return true;
    }

    clearError();

    if (portName_.isEmpty()) {
        setError(DeviceNotFoundError, "Port name is empty");
        return false;
    }

    // Check permission first
    if (!AndroidUsbSerialBridge::hasPermission(portName_)) {
        if (!AndroidUsbSerialBridge::requestPermission(portName_)) {
            setError(PermissionError, "Failed to request USB permission");
            return false;
        }

        // Non-blocking permission flow: caller retries after Android permission result.
        setError(PermissionError, "USB permission pending. Confirm the Android USB permission dialog, then retry.");
        return false;
    }

    // Open device
    handle_ = AndroidUsbSerialBridge::openDevice(portName_, baudRate_);
    if (handle_ < 0) {
        setError(OpenError, QString("Failed to open device: %1").arg(portName_));
        return false;
    }

    #ifdef QT_DEBUG
    qDebug() << "AndroidSerialPort: opened" << portName_ << "at" << baudRate_ << "baud, handle =" << handle_;
    #endif

    // Start polling for incoming data
    readBuffer_.clear();
    pollTimer_->start();

    return true;
}

void AndroidSerialPort::close()
{
    if (!isOpen()) {
        return;
    }

    pollTimer_->stop();

    AndroidUsbSerialBridge::closeDevice(handle_);
    #ifdef QT_DEBUG
    qDebug() << "AndroidSerialPort: closed" << portName_;
    #endif

    handle_ = -1;
    readBuffer_.clear();
    clearError();
}

bool AndroidSerialPort::isOpen() const
{
    return handle_ >= 0;
}

qint64 AndroidSerialPort::write(const QByteArray &data)
{
    if (!isOpen()) {
        setError(WriteError, "Port not open");
        return -1;
    }

    if (!AndroidUsbSerialBridge::isHandleOpen(handle_)) {
        setError(ResourceError, "USB device disconnected");
        close();
        return -1;
    }

    if (data.isEmpty()) {
        return 0;
    }

    const int written = AndroidUsbSerialBridge::writeData(handle_, data, 1000);
    if (written < 0) {
        setError(WriteError, "Write failed");
        return -1;
    }

    return written;
}

QByteArray AndroidSerialPort::readAll()
{
    if (!isOpen()) {
        return {};
    }
    if (readBuffer_.isEmpty()) {
        return {};
    }
    QByteArray out = readBuffer_;
    readBuffer_.clear();
    return out;
}

bool AndroidSerialPort::flush()
{
    // USB serial flush is implicit in write operation
    return isOpen();
}

void AndroidSerialPort::setDataTerminalReady(bool set)
{
    if (!isOpen()) {
        return;
    }
    if (!AndroidUsbSerialBridge::setDataTerminalReady(handle_, set)) {
        qWarning() << "AndroidSerialPort: failed to set DTR" << set;
    }
}

void AndroidSerialPort::setRequestToSend(bool set)
{
    if (!isOpen()) {
        return;
    }
    if (!AndroidUsbSerialBridge::setRequestToSend(handle_, set)) {
        qWarning() << "AndroidSerialPort: failed to set RTS" << set;
    }
}

AndroidSerialPort::SerialPortError AndroidSerialPort::error() const
{
    return lastError_;
}

QString AndroidSerialPort::errorString() const
{
    return lastErrorString_;
}

void AndroidSerialPort::clearError()
{
    lastError_ = NoError;
    lastErrorString_.clear();
}

void AndroidSerialPort::pollRead()
{
    if (!isOpen()) {
        return;
    }

    if (!AndroidUsbSerialBridge::isHandleOpen(handle_)) {
        setError(ResourceError, "USB device disconnected");
        close();
        return;
    }

    const QByteArray data = AndroidUsbSerialBridge::readData(handle_, 4096, 0);
    if (!data.isEmpty()) {
        readBuffer_.append(data);
        if (readBuffer_.size() > kMaxAndroidReadBufferBytes) {
            const int overflow = readBuffer_.size() - kMaxAndroidReadBufferBytes;
            readBuffer_.remove(0, overflow);
            qWarning() << "AndroidSerialPort: dropped" << overflow << "bytes due to read buffer cap";
        }
        emit readyRead();
    }
}

void AndroidSerialPort::setError(SerialPortError err, const QString &description)
{
    lastError_ = err;
    lastErrorString_ = description;
    
    if (err != NoError) {
        qWarning() << "AndroidSerialPort error:" << description;
        emit errorOccurred(err);
    }
}

qint64 AndroidSerialPort::readData(char *data, qint64 maxlen) {
    const qint64 len = qMin((qint64)readBuffer_.size(), maxlen);
    if (len > 0) {
        memcpy(data, readBuffer_.constData(), len);
        readBuffer_.remove(0, static_cast<int>(len));
    }
    return len;
}

qint64 AndroidSerialPort::writeData(const char *data, qint64 len) {
    return write(QByteArray(data, len));
}

} // namespace laserapp
