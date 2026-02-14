#pragma once

#include <QByteArray>
#include <QStringList>

namespace laserapp {

class AndroidUsbSerialBridge {
public:
    static QStringList listDeviceIds();
    static bool hasPermission(const QString &deviceId);
    static bool requestPermission(const QString &deviceId);
    static int openDevice(const QString &deviceId, int baudRate);
    static void closeDevice(int handle);
    static int writeData(int handle, const QByteArray &data, int timeoutMs);
    static QByteArray readData(int handle, int maxLen, int timeoutMs);
};

} // namespace laserapp
