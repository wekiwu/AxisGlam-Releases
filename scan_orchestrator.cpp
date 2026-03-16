// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "scan_orchestrator.h"
#include "network_camera_source.h"
#include "scan_illuminator.h"
#include "camera_utils.h"

#include <QLabel>
#include <climits>

namespace laserapp {

ScanOrchestrator::ScanOrchestrator(QObject *parent)
    : QObject(parent)
    , localSession_(new MultiCameraSession(this))
{}

ScanOrchestrator::~ScanOrchestrator() = default;

// ── Local cameras ─────────────────────────────────────────────────────────────

void ScanOrchestrator::refreshLocalCameras(const QByteArray &primaryDeviceId)
{
    localSession_->refreshDevices(primaryDeviceId);
    emit sourcesChanged();
}

int ScanOrchestrator::localCameraCount() const
{
    return localSession_->count();
}

// ── Network cameras ───────────────────────────────────────────────────────────

NetworkCameraSource *ScanOrchestrator::addNetworkCamera(
    const QUrl &url, const QString &name, float fovDeg)
{
    auto *src = new NetworkCameraSource(name, url, this);
    if (fovDeg > 0.0f) src->setFov(fovDeg);
    networkCams_.append(src);
    if (running_) src->start();
    emit sourcesChanged();
    return src;
}

void ScanOrchestrator::removeNetworkCamera(const QString &identifier)
{
    for (int i = 0; i < networkCams_.size(); ++i) {
        if (networkCams_[i]->identifier() == identifier) {
            networkCams_[i]->stop();
            networkCams_[i]->deleteLater();
            networkCams_.removeAt(i);
            emit sourcesChanged();
            return;
        }
    }
}

// ── Combined source info ──────────────────────────────────────────────────────

int ScanOrchestrator::totalCount() const
{
    return localSession_->count() + networkCams_.size();
}

CaptureSource::Type ScanOrchestrator::sourceType(int i) const
{
    if (i < localSession_->count()) return CaptureSource::Type::LocalWebcam;
    return CaptureSource::Type::NetworkCamera;
}

QString ScanOrchestrator::sourceName(int i) const
{
    if (i < localSession_->count()) return localSession_->deviceName(i);
    const int ni = i - localSession_->count();
    if (ni < networkCams_.size()) return networkCams_[ni]->displayName();
    return {};
}

float ScanOrchestrator::sourceFov(int i) const
{
    if (i < localSession_->count()) return localSession_->estimatedFov(i);
    const int ni = i - localSession_->count();
    if (ni < networkCams_.size()) return networkCams_[ni]->fovDeg();
    return 0.0f;
}

void ScanOrchestrator::setPreviewTarget(int i, QLabel *label)
{
    if (i < localSession_->count()) {
        localSession_->setPreviewTarget(i, label);
        return;
    }
    const int ni = i - localSession_->count();
    if (ni < networkCams_.size()) networkCams_[ni]->setPreviewWidget(label);
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void ScanOrchestrator::startAll()
{
    localSession_->startAll();
    for (auto *src : networkCams_) src->start();
    running_ = true;
}

void ScanOrchestrator::stopAll()
{
    localSession_->stopAll();
    for (auto *src : networkCams_) src->stop();
    running_ = false;
}

// ── Coverage assignment ───────────────────────────────────────────────────────

QVector<std::pair<float,float>> ScanOrchestrator::assignNextPositions(
    float primaryAz, float primaryEl,
    const QVector<std::pair<float,float>> &existing)
{
    static constexpr float kElDeg[3] = {-25.0f, 0.0f, 25.0f};
    auto ringFor = [](float el) { return (el < -12.f) ? 0 : (el > 12.f ? 2 : 1); };
    auto secFor  = [](float az) { return int((az + 360.f + 22.5f) / 45.f) % 8; };

    int occ[3][8] = {};
    for (const auto &[az, el] : existing) occ[ringFor(el)][secFor(az)]++;
    occ[ringFor(primaryEl)][secFor(primaryAz)]++;

    // Let MultiCameraSession assign its own slots (it updates its internal positions).
    const QVector<std::pair<float,float>> localPos =
        localSession_->assignNextPositions(primaryAz, primaryEl, existing);
    for (const auto &[az, el] : localPos) occ[ringFor(el)][secFor(az)]++;

    // Assign network cameras into remaining coverage gaps.
    QVector<std::pair<float,float>> netPos;
    for (auto *src : networkCams_) {
        int bestR = 1, bestS = 0, bestN = INT_MAX;
        for (int r = 0; r < 3; ++r)
            for (int s = 0; s < 8; ++s)
                if (occ[r][s] < bestN) { bestN = occ[r][s]; bestR = r; bestS = s; }
        const float az = float(bestS) * 45.0f;
        const float el = kElDeg[bestR];
        src->assignedAzimuthDeg = az;
        src->assignedElevDeg    = el;
        netPos.append({az, el});
        occ[bestR][bestS]++;
    }

    QVector<std::pair<float,float>> all = localPos;
    all += netPos;
    return all;
}

// ── Synchronized burst capture ────────────────────────────────────────────────

void ScanOrchestrator::captureAll(
    float primaryAz, float primaryEl,
    const QVector<std::pair<float,float>> &existing)
{
    assignNextPositions(primaryAz, primaryEl, existing);

    // Signal the dialog to show a flash overlay animation.
    emit captureFlashRequested();

    // Fire hardware flash/illumination (if connected) — all cameras see it.
    if (illuminator_ && illuminator_->isConnected())
        illuminator_->triggerFlash(25);

    QVector<CapturedShot> allShots;
    int slotIdx = 0;

    // Local cameras: grab buffered latestFrame from each slot.
    const int nLocal = localSession_->count();
    for (int i = 0; i < nLocal; ++i, ++slotIdx) {
        const QImage frame = localSession_->slotFrame(i);
        if (frame.isNull()) continue;
        CapturedShot s;
        s.frame      = frame;
        s.slotIndex  = slotIdx;
        s.fovDeg     = localSession_->estimatedFov(i);
        s.azimuthDeg = localSession_->slotAssignedAzimuth(i);
        s.elevDeg    = float(detectElevRingFromFrame(frame)) * 25.0f - 25.0f;
        allShots.append(std::move(s));
    }

    // Network cameras: grab latest buffered frame from each.
    for (auto *src : networkCams_) {
        ++slotIdx;
        if (!src->isRunning()) continue;
        const QImage frame = src->latestFrame();
        if (frame.isNull()) continue;
        CapturedShot s;
        s.frame      = frame;
        s.slotIndex  = slotIdx;
        s.fovDeg     = src->fovDeg();
        s.azimuthDeg = src->assignedAzimuthDeg;
        s.elevDeg    = float(detectElevRingFromFrame(frame)) * 25.0f - 25.0f;
        allShots.append(std::move(s));
    }

    if (!allShots.isEmpty())
        emit burstCaptured(allShots);
}

} // namespace laserapp
