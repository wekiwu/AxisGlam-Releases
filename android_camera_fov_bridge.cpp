// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "android_camera_fov_bridge.h"

#ifdef Q_OS_ANDROID
#  include <QJniObject>
#endif

namespace laserapp {

float AndroidCameraFovBridge::hfovForBackCamera()
{
#ifdef Q_OS_ANDROID
    return QJniObject::callStaticMethod<jfloat>(
        "com/axisglam/laserapp/LaserAppActivity",
        "getCameraHFOV",
        "(Z)F",
        JNI_FALSE);
#else
    return 0.0f;
#endif
}

float AndroidCameraFovBridge::hfovForFrontCamera()
{
#ifdef Q_OS_ANDROID
    return QJniObject::callStaticMethod<jfloat>(
        "com/axisglam/laserapp/LaserAppActivity",
        "getCameraHFOV",
        "(Z)F",
        JNI_TRUE);
#else
    return 0.0f;
#endif
}

} // namespace laserapp
