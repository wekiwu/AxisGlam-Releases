// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

class QIODevice;
class QTimer;

namespace laserapp {

/// Sends photogrammetry illumination commands to an attached Arduino or ESP32.
///
/// This is a thin command layer — transport (serial/TCP) is managed internally
/// but independently of AuxiliaryManager. It is purpose-built for scan lighting
/// and does not implement pin I/O, script engines, or safety interlocks.
///
/// Arduino/ESP32 firmware protocol (plain-text, newline-terminated):
///
///   FLASH <ms>              Pulse all flash GPIO outputs for <ms> ms.
///                           Typical: 20–80ms for webcams (need longer exposure
///                           sync), 1–5ms for DSLRs with hardware sync socket.
///
///   LASER ON / LASER OFF    Enable/disable laser line projector (structured light).
///                           For 3D depth scanning: turn on, grab frame, turn off,
///                           grab background, subtract to isolate laser stripe.
///
///   LASER INDEX <i>         Activate laser channel i (0-based). Multi-laser rigs
///                           can have red, green, blue, and IR laser diodes on
///                           separate GPIO pins, each for a different spectral pass.
///
///   LASER COLOR <r> <g> <b> Set RGB laser color (DMX/PWM addressable laser).
///                           Color channels: 0–255. Use for multi-spectral capture
///                           (e.g., red pass → surface albedo, blue → fluorescence).
///
///   IR ON / IR OFF          Enable/disable IR illuminator for IR cameras.
///                           Useful for: night scanning, reflective surface reduction,
///                           NIR fluorescence capture.
///
///   STROBE <hz>             Start continuous strobe at <hz> Hz (max hardware limit).
///                           Useful for high-speed multi-flash sync.
///   STROBE OFF              Stop strobe.
///
/// Multiple lasers and colors simultaneously:
///   Call selectLaser(0, true) then selectLaser(1, true) — the Arduino firmware
///   decides whether to allow multi-channel activation.
///
/// Connection:
///   Serial: USB cable to Arduino Nano, Uno, Mega, Leonardo, etc.
///   TCP:    ESP32 WiFi module running the AxisGlam Illuminator sketch.
///           Default port: 7892. ESP32 announces itself via mDNS as
///           "axisglam-illum._tcp" on the local network.
///
class ScanIlluminator : public QObject
{
    Q_OBJECT
public:
    explicit ScanIlluminator(QObject *parent = nullptr);
    ~ScanIlluminator() override;

    bool isConnected() const { return connected_; }

    /// Returns names of all available serial ports on this machine.
    /// Returns an empty list on platforms without QSerialPort support.
    static QStringList availableSerialPorts();

    void connectSerial(const QString &portName, int baud = 115200);
    void connectTcp(const QString &host, quint16 port = 7892);
    void disconnectAll();

    void triggerFlash(int duration_ms = 20);
    void setLaserOn(bool on);
    void selectLaser(int index, bool on = true);
    void setLaserColor(const QColor &color);
    void setIrOn(bool on);
    void setStrobe(int hz);
    void stopStrobe();

signals:
    void connected();
    void disconnected();
    void errorOccurred(const QString &message);

private slots:
    void onReconnect();

private:
    void send(const QString &cmd);
    void hookupDevice(QIODevice *dev);
    void clearDevice();

    bool     connected_ = false;
    QObject *device_    = nullptr;  // QSerialPort or QTcpSocket (owned)
    QString  lastSerial_;
    int      lastBaud_  = 115200;
    QString  lastHost_;
    quint16  lastPort_  = 7892;
    bool     useTcp_    = false;
    QTimer  *reconnTimer_ = nullptr;
};

} // namespace laserapp
