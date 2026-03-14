// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QObject>
#include <QtCore/QIODevice>
#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QTimer>

namespace laserapp {

/**
 * @brief Android USB serial port wrapper with Qt signal/slot compatibility.
 * 
 * Mimics QSerialPort interface for drop-in compatibility with existing controllers.
 * Uses Android USB Host API via JNI bridge.
 */
class AndroidSerialPort : public QIODevice {
    Q_OBJECT

public:
    enum SerialPortError {
        NoError = 0,
        DeviceNotFoundError,
        PermissionError,
        OpenError,
        WriteError,
        ReadError,
        ResourceError,
        UnsupportedOperationError,
        UnknownError
    };
    Q_ENUM(SerialPortError)

    explicit AndroidSerialPort(QObject *parent = nullptr);
    ~AndroidSerialPort() override;

    void setPortName(const QString &name);
    QString portName() const;

    bool setBaudRate(int baudRate);
    int baudRate() const;

    bool open();
    void close() override;
    bool isOpen() const;

    qint64 write(const QByteArray &data);
    QByteArray readAll();
    bool flush();

    void setDataTerminalReady(bool set);
    void setRequestToSend(bool set);

    SerialPortError error() const;
    QString errorString() const;
    void clearError();

    // QIODevice pure virtual method implementations
    qint64 readData(char *data, qint64 maxlen) override;
    qint64 writeData(const char *data, qint64 len) override;

signals:
    void readyRead();
    void errorOccurred(AndroidSerialPort::SerialPortError error);

private slots:
    void pollRead();

private:
    QString portName_;
    int baudRate_ = 115200;
    int handle_ = -1;
    SerialPortError lastError_ = NoError;
    QString lastErrorString_;
    QTimer *pollTimer_ = nullptr;
    QByteArray readBuffer_;

    void setError(SerialPortError err, const QString &description);
};

} // namespace laserapp
