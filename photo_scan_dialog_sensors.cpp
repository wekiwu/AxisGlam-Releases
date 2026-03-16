// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Android IMU sensor integration for the photogrammetry dialog.
// Provides real-time orientation guidance and auto elevation-ring selection.

#include "pch.h"
#include "photo_scan_dialog.h"

#ifdef Q_OS_ANDROID
#include "android_orientation_bridge.h"
#include "photo_scan_camera_panel.h"

void PhotoScanDialog::setSensorGuidanceEnabled(bool enabled)
{
    if (!sensorTimer_) return;
    if (enabled) {
        if (!laserapp::AndroidOrientationBridge::start()) {
            if (sensorGuideLabel_)
                sensorGuideLabel_->setText(tr("Orientation sensor unavailable."));
            sensorTimer_->stop();
            return;
        }
        sensorTimer_->start();
        return;
    }
    sensorTimer_->stop();
    laserapp::AndroidOrientationBridge::stop();
}

void PhotoScanDialog::refreshSensorGuidance()
{
    if (!sensorGuideLabel_) return;

    float pitchDeg = 0.0f, rollDeg = 0.0f, yawDeg = 0.0f;
    if (!laserapp::AndroidOrientationBridge::latestDegrees(pitchDeg, rollDeg, yawDeg)) {
        sensorGuideLabel_->setText(tr("Waiting for orientation data..."));
        return;
    }

    const float targetPitch = (pitchDeg < -12.0f) ? -25.0f
                             : (pitchDeg > 12.0f  ?  25.0f : 0.0f);
    const QString ring = (targetPitch < -0.5f) ? tr("low ring")
                        : (targetPitch > 0.5f  ? tr("high ring") : tr("middle ring"));
    const float rollPenalty  = qMin(45.0f, qAbs(rollDeg)  * 2.4f);
    const float pitchPenalty = qMin(35.0f, qAbs(pitchDeg - targetPitch) * 1.5f);
    const int   stability    = qBound(0, int(100.0f - rollPenalty - pitchPenalty), 100);

    // Two-pass label: first compass/ring info, then the cleaner "Height · Stability" format.
    sensorGuideLabel_->setText(
        tr("Pitch %1° Roll %2° — %3 · %4/100")
            .arg(QString::number(pitchDeg, 'f', 0))
            .arg(QString::number(rollDeg,  'f', 0))
            .arg(ring).arg(stability));

    // Auto-select elevation ring from IMU pitch — no manual buttons needed on mobile.
    const int autoRing   = (targetPitch < -0.5f) ? 0 : (targetPitch > 0.5f ? 2 : 1);
    const QString ringName = (autoRing == 0) ? tr("Low") : (autoRing == 2 ? tr("High") : tr("Mid"));
    sensorGuideLabel_->setText(
        tr("Height: %1  ·  Stability: %2 / 100").arg(ringName).arg(stability));

    if (cameraPanel_) {
        cameraPanel_->setCurrentElevationRing(autoRing);
        cameraPanel_->setLiveOrientation(yawDeg, pitchDeg);
    }
    if (ownPoseGuide_) ownPoseGuide_->setLiveOrientation(yawDeg, pitchDeg);
}
#endif // Q_OS_ANDROID
