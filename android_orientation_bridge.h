// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

namespace laserapp {

class AndroidOrientationBridge {
public:
    static bool isAvailable();
    static bool start();
    static void stop();
    static bool latestDegrees(float &pitchDeg, float &rollDeg, float &yawDeg);
};

} // namespace laserapp
