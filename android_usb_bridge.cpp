// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "android_usb_bridge.h"

#include <QDebug>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace laserapp {

int AndroidUsbSerialBridge::consumePermissionResult(const QString &deviceId) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jint result = QJniObject::callStaticMethod<jint>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "consumePermissionResult",
        "(Ljava/lang/String;)I",
        jdeviceId.object<jstring>()
    );
    return static_cast<int>(result);
#else
    Q_UNUSED(deviceId);
    return 0;
#endif
}

int AndroidUsbSerialBridge::deviceChangeToken() {
#ifdef Q_OS_ANDROID
    const jint token = QJniObject::callStaticMethod<jint>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "deviceChangeToken",
        "()I"
    );
    return static_cast<int>(token);
#else
    return 0;
#endif
}

QStringList AndroidUsbSerialBridge::listDeviceIds() {
#ifdef Q_OS_ANDROID
    QJniObject array = QJniObject::callStaticObjectMethod(
        "com/axisglam/laserapp/UsbSerialBridge",
        "listDeviceIds",
        "()[Ljava/lang/String;"
    );
    if (!array.isValid()) {
        qWarning() << "USB: listDeviceIds returned null";
        return {};
    }

    QJniEnvironment env;
    jobjectArray jarray = array.object<jobjectArray>();
    if (!jarray) {
        return {};
    }

    const jsize len = env->GetArrayLength(jarray);
    QStringList out;
    out.reserve(len);

    for (jsize i = 0; i < len; ++i) {
        jstring jstr = static_cast<jstring>(env->GetObjectArrayElement(jarray, i));
        if (!jstr) {
            continue;
        }
        const char *chars = env->GetStringUTFChars(jstr, nullptr);
        if (chars) {
            out << QString::fromUtf8(chars);
            env->ReleaseStringUTFChars(jstr, chars);
        }
        env->DeleteLocalRef(jstr);
    }

    return out;
#else
    return {};
#endif
}

bool AndroidUsbSerialBridge::supportsSerial(const QString &deviceId) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "supportsSerial",
        "(Ljava/lang/String;)Z",
        jdeviceId.object<jstring>()
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(deviceId);
    return false;
#endif
}

bool AndroidUsbSerialBridge::supportsMassStorage(const QString &deviceId) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "supportsMassStorage",
        "(Ljava/lang/String;)Z",
        jdeviceId.object<jstring>()
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(deviceId);
    return false;
#endif
}

bool AndroidUsbSerialBridge::hasPermission(const QString &deviceId) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "hasPermission",
        "(Ljava/lang/String;)Z",
        jdeviceId.object<jstring>()
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(deviceId);
    return false;
#endif
}

bool AndroidUsbSerialBridge::requestPermission(const QString &deviceId) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "requestPermission",
        "(Ljava/lang/String;)Z",
        jdeviceId.object<jstring>()
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(deviceId);
    return false;
#endif
}

int AndroidUsbSerialBridge::openDevice(const QString &deviceId, int baudRate) {
#ifdef Q_OS_ANDROID
    QJniObject jdeviceId = QJniObject::fromString(deviceId);
    const jint handle = QJniObject::callStaticMethod<jint>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "openDevice",
        "(Ljava/lang/String;I)I",
        jdeviceId.object<jstring>(),
        static_cast<jint>(baudRate)
    );
    return static_cast<int>(handle);
#else
    Q_UNUSED(deviceId);
    Q_UNUSED(baudRate);
    return -1;
#endif
}

void AndroidUsbSerialBridge::closeDevice(int handle) {
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "closeDevice",
        "(I)V",
        static_cast<jint>(handle)
    );
#else
    Q_UNUSED(handle);
#endif
}

bool AndroidUsbSerialBridge::isHandleOpen(int handle) {
#ifdef Q_OS_ANDROID
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "isHandleOpen",
        "(I)Z",
        static_cast<jint>(handle)
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(handle);
    return false;
#endif
}

bool AndroidUsbSerialBridge::setDataTerminalReady(int handle, bool enabled) {
#ifdef Q_OS_ANDROID
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "setDataTerminalReady",
        "(IZ)Z",
        static_cast<jint>(handle),
        static_cast<jboolean>(enabled)
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(handle);
    Q_UNUSED(enabled);
    return false;
#endif
}

bool AndroidUsbSerialBridge::setRequestToSend(int handle, bool enabled) {
#ifdef Q_OS_ANDROID
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "setRequestToSend",
        "(IZ)Z",
        static_cast<jint>(handle),
        static_cast<jboolean>(enabled)
    );
    return result == JNI_TRUE;
#else
    Q_UNUSED(handle);
    Q_UNUSED(enabled);
    return false;
#endif
}

int AndroidUsbSerialBridge::writeData(int handle, const QByteArray &data, int timeoutMs) {
#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    jbyteArray jbytes = env->NewByteArray(data.size());
    if (!jbytes) {
        return -1;
    }
    env->SetByteArrayRegion(jbytes, 0, data.size(), reinterpret_cast<const jbyte *>(data.constData()));

    const jint written = QJniObject::callStaticMethod<jint>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "writeData",
        "(I[BI)I",
        static_cast<jint>(handle),
        jbytes,
        static_cast<jint>(timeoutMs)
    );

    env->DeleteLocalRef(jbytes);
    return static_cast<int>(written);
#else
    Q_UNUSED(handle);
    Q_UNUSED(data);
    Q_UNUSED(timeoutMs);
    return -1;
#endif
}

QByteArray AndroidUsbSerialBridge::readData(int handle, int maxLen, int timeoutMs) {
#ifdef Q_OS_ANDROID
    QJniObject jbytes = QJniObject::callStaticObjectMethod(
        "com/axisglam/laserapp/UsbSerialBridge",
        "readData",
        "(III)[B",
        static_cast<jint>(handle),
        static_cast<jint>(maxLen),
        static_cast<jint>(timeoutMs)
    );

    if (!jbytes.isValid()) {
        return {};
    }

    QJniEnvironment env;
    jbyteArray array = jbytes.object<jbyteArray>();
    if (!array) {
        return {};
    }

    const jsize len = env->GetArrayLength(array);
    QByteArray out;
    out.resize(len);
    env->GetByteArrayRegion(array, 0, len, reinterpret_cast<jbyte *>(out.data()));
    return out;
#else
    Q_UNUSED(handle);
    Q_UNUSED(maxLen);
    Q_UNUSED(timeoutMs);
    return {};
#endif
}

bool AndroidUsbSerialBridge::saveAndShareFile(const QString &suggestedName, const QByteArray &data) {
#ifdef Q_OS_ANDROID
    QJniObject jname = QJniObject::fromString(suggestedName);
    QJniEnvironment env;
    jbyteArray jbytes = env->NewByteArray(data.size());
    if (!jbytes) {
        return false;
    }
    env->SetByteArrayRegion(jbytes, 0, data.size(), reinterpret_cast<const jbyte *>(data.constData()));

    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/UsbSerialBridge",
        "saveAndShareFile",
        "(Ljava/lang/String;[B)Z",
        jname.object<jstring>(),
        jbytes
    );
    env->DeleteLocalRef(jbytes);
    return result == JNI_TRUE;
#else
    Q_UNUSED(suggestedName);
    Q_UNUSED(data);
    return false;
#endif
}

} // namespace laserapp
