// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

namespace laserapp {

/// Reads the physical HFOV (horizontal field-of-view) of the device camera
/// directly from the Android Camera2 API using hardware characteristics.
///
/// Uses CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS and
/// SENSOR_INFO_PHYSICAL_SIZE to compute:
///   HFOV = 2 * atan(sensor_width / (2 * min_focal_length))
///
/// Reading camera characteristics does NOT require the CAMERA permission
/// (getCameraCharacteristics() has been open since API 21).
class AndroidCameraFovBridge
{
public:
    /// Returns the HFOV in degrees of the back-facing (main) camera, or 0.0
    /// if the device does not expose the required Camera2 characteristics.
    static float hfovForBackCamera();

    /// Returns the HFOV in degrees of the front-facing (selfie) camera, or
    /// 0.0 if unavailable.
    static float hfovForFrontCamera();
};

} // namespace laserapp
