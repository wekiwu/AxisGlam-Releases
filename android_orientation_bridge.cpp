// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "android_orientation_bridge.h"

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace laserapp {

bool AndroidOrientationBridge::isAvailable()
{
#ifdef Q_OS_ANDROID
    const jboolean available = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/LaserAppActivity",
        "isOrientationAvailable",
        "()Z");
    return available == JNI_TRUE;
#else
    return false;
#endif
}

bool AndroidOrientationBridge::start()
{
#ifdef Q_OS_ANDROID
    const jboolean started = QJniObject::callStaticMethod<jboolean>(
        "com/axisglam/laserapp/LaserAppActivity",
        "startOrientationUpdates",
        "()Z");
    return started == JNI_TRUE;
#else
    return false;
#endif
}

void AndroidOrientationBridge::stop()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(
        "com/axisglam/laserapp/LaserAppActivity",
        "stopOrientationUpdates",
        "()V");
#endif
}

bool AndroidOrientationBridge::latestDegrees(float &pitchDeg, float &rollDeg, float &yawDeg)
{
#ifdef Q_OS_ANDROID
    QJniObject values = QJniObject::callStaticObjectMethod(
        "com/axisglam/laserapp/LaserAppActivity",
        "latestOrientationDegrees",
        "()[F");
    if (!values.isValid()) {
        return false;
    }

    QJniEnvironment env;
    jfloatArray arr = values.object<jfloatArray>();
    if (!arr) {
        return false;
    }

    const jsize len = env->GetArrayLength(arr);
    if (len < 3) {
        return false;
    }

    jfloat data[3] = {0.0f, 0.0f, 0.0f};
    env->GetFloatArrayRegion(arr, 0, 3, data);

    pitchDeg = data[0];
    rollDeg = data[1];
    yawDeg = data[2];
    return true;
#else
    (void)pitchDeg;
    (void)rollDeg;
    (void)yawDeg;
    return false;
#endif
}

} // namespace laserapp
