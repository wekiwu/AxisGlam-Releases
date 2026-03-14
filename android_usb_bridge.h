// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QStringList>

namespace laserapp {

class AndroidUsbSerialBridge {
public:
    // Returns: 1=granted, 0=pending/unknown, -1=denied.
    static int consumePermissionResult(const QString &deviceId);
    static int deviceChangeToken();
    static QStringList listDeviceIds();
    static bool supportsSerial(const QString &deviceId);
    static bool supportsMassStorage(const QString &deviceId);
    static bool hasPermission(const QString &deviceId);
    static bool requestPermission(const QString &deviceId);
    static int openDevice(const QString &deviceId, int baudRate);
    static void closeDevice(int handle);
    static bool isHandleOpen(int handle);
    static bool setDataTerminalReady(int handle, bool enabled);
    static bool setRequestToSend(int handle, bool enabled);
    static int writeData(int handle, const QByteArray &data, int timeoutMs);
    static QByteArray readData(int handle, int maxLen, int timeoutMs);
    static bool saveAndShareFile(const QString &suggestedName, const QByteArray &data);
};

} // namespace laserapp
