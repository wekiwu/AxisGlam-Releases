// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "multi_camera_session.h"
#include "camera_utils.h"

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
#  include <QCamera>
#  include <QCameraDevice>
#  include <QLabel>
#  include <QMediaCaptureSession>
#  include <QMediaDevices>
#  include <QVideoFrame>
#  include <QVideoSink>
#endif

#include <climits>

namespace laserapp {

MultiCameraSession::MultiCameraSession(QObject *parent)
    : QObject(parent)
{}

MultiCameraSession::~MultiCameraSession()
{
    stopAll();
}

void MultiCameraSession::refreshDevices(const QByteArray &primaryDeviceId)
{
    stopAll();
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    slots_.clear();
    for (const QCameraDevice &dev : QMediaDevices::videoInputs()) {
        if (dev.id() == primaryDeviceId) continue;
        CameraSlot s;
        s.deviceId    = dev.id();
        s.description = dev.description();
        s.fovDeg      = fovForDevice(dev.description());
        slots_.append(std::move(s));
    }
#else
    Q_UNUSED(primaryDeviceId)
#endif
}

int MultiCameraSession::count() const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    return slots_.size();
#else
    return 0;
#endif
}

QString MultiCameraSession::deviceName(int i) const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) return slots_[i].description;
#else
    Q_UNUSED(i)
#endif
    return {};
}

float MultiCameraSession::estimatedFov(int i) const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) return slots_[i].fovDeg;
#else
    Q_UNUSED(i)
#endif
    return 0.0f;
}

void MultiCameraSession::setPreviewTarget(int i, QLabel *label)
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) slots_[i].preview = label;
#else
    Q_UNUSED(i) Q_UNUSED(label)
#endif
}

void MultiCameraSession::startAll()
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (running_) return;
    for (int i = 0; i < slots_.size(); ++i) startSlot(i);
    running_ = !slots_.isEmpty();
#endif
}

void MultiCameraSession::stopAll()
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    for (int i = 0; i < slots_.size(); ++i) {
        stopSlot(i);
        slots_[i].preview = nullptr;  // sever reference; dialog owns the label
    }
#endif
    running_ = false;
}

#if defined(LASERAPP_USE_QT_MULTIMEDIA)

void MultiCameraSession::startSlot(int idx)
{
    CameraSlot &s = slots_[idx];
    if (s.camera) return;

    QCameraDevice dev;
    for (const QCameraDevice &d : QMediaDevices::videoInputs())
        if (d.id() == s.deviceId) { dev = d; break; }
    if (dev.isNull()) return;

    s.camera  = new QCamera(dev, this);
    s.session = new QMediaCaptureSession(this);
    s.sink    = new QVideoSink(this);
    s.session->setCamera(s.camera);
    s.session->setVideoSink(s.sink);

    connect(s.sink, &QVideoSink::videoFrameChanged, this,
        [this, idx](const QVideoFrame &vf) {
            if (!vf.isValid() || idx >= slots_.size()) return;
            const QImage img = vf.toImage();
            if (img.isNull()) return;
            CameraSlot &slot = slots_[idx];
            slot.latestFrame = img;
            if (slot.preview && slot.preview->isVisible()) {
                const QImage scaled = img.scaled(
                    slot.preview->width(), slot.preview->height(),
                    Qt::KeepAspectRatio, Qt::FastTransformation);
                slot.preview->setPixmap(QPixmap::fromImage(scaled));
            }
        }, Qt::QueuedConnection);

    s.camera->start();
}

void MultiCameraSession::stopSlot(int idx)
{
    CameraSlot &s = slots_[idx];
    if (s.camera)  { s.camera->stop();        s.camera->deleteLater();  s.camera  = nullptr; }
    if (s.session) { s.session->deleteLater(); s.session = nullptr; }
    if (s.sink)    { s.sink->deleteLater();    s.sink    = nullptr; }
}

#endif // LASERAPP_USE_QT_MULTIMEDIA

QVector<std::pair<float,float>> MultiCameraSession::assignNextPositions(
    float primaryAz, float primaryEl,
    const QVector<std::pair<float,float>> &existingShots)
{
    // Greedy min-fill on 8 azimuth sectors × 3 elevation rings.
    static constexpr float kElDeg[3] = {-25.0f, 0.0f, 25.0f};
    auto elevRingFor = [](float el) -> int {
        return (el < -12.0f) ? 0 : (el > 12.0f ? 2 : 1);
    };
    auto sectorFor = [](float az) -> int {
        return int((az + 360.0f + 22.5f) / 45.0f) % 8;
    };

    int occ[3][8] = {};
    for (const auto &[az, el] : existingShots)
        occ[elevRingFor(el)][sectorFor(az)]++;
    occ[elevRingFor(primaryEl)][sectorFor(primaryAz)]++;

    QVector<std::pair<float,float>> result;
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    for (int i = 0; i < slots_.size(); ++i) {
        int bestRing = 1, bestSec = 0, bestN = INT_MAX;
        for (int r = 0; r < 3; ++r)
            for (int s = 0; s < 8; ++s)
                if (occ[r][s] < bestN) { bestN = occ[r][s]; bestRing = r; bestSec = s; }
        const float az = bestSec * 45.0f;
        const float el = kElDeg[bestRing];
        slots_[i].assignedAz = az;
        slots_[i].assignedEl = el;
        result.append({az, el});
        occ[bestRing][bestSec]++;
    }
#endif
    return result;
}

void MultiCameraSession::captureAll()
{
    QVector<CapturedShot> shots;
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    for (int i = 0; i < slots_.size(); ++i) {
        const CameraSlot &s = slots_[i];
        if (s.latestFrame.isNull()) continue;
        CapturedShot shot;
        shot.frame      = s.latestFrame;
        shot.slotIndex  = i;
        shot.fovDeg     = s.fovDeg;
        shot.azimuthDeg = s.assignedAz;
        // Ring index (0/1/2) → elevation degree (−25°/0°/+25°)
        shot.elevDeg    = float(detectElevRingFromFrame(s.latestFrame)) * 25.0f - 25.0f;
        shots.append(std::move(shot));
    }
#endif
    if (!shots.isEmpty())
        emit burstCaptured(shots);
}

// ── Frame accessors for ScanOrchestrator ─────────────────────────────────────

QImage MultiCameraSession::slotFrame(int i) const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) return slots_[i].latestFrame;
#else
    Q_UNUSED(i)
#endif
    return {};
}

float MultiCameraSession::slotAssignedAzimuth(int i) const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) return slots_[i].assignedAz;
#else
    Q_UNUSED(i)
#endif
    return 0.0f;
}

float MultiCameraSession::slotAssignedElevation(int i) const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (i >= 0 && i < slots_.size()) return slots_[i].assignedEl;
#else
    Q_UNUSED(i)
#endif
    return 0.0f;
}

} // namespace laserapp
