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
