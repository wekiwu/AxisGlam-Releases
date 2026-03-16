// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "capture_source.h"
#include "multi_camera_session.h"   // CapturedShot, MultiCameraSession
#include <QObject>
#include <QVector>
#include <utility>

class QLabel;

namespace laserapp {
class NetworkCameraSource;
class ScanIlluminator;
}

namespace laserapp {

/// Central coordinator for all photogrammetry capture sources.
///
/// Manages three independent source classes simultaneously:
///
///   1. Local USB/built-in webcams (MultiCameraSession internally)
///      — discovered via QMediaDevices::videoInputs()
///      — excludes the primary camera (PhotoScanCameraPanel slot 0)
///
///   2. Network cameras (Android, iPhone, WiFi DSLR, IP cam, ESP32-CAM)
///      — added via addNetworkCamera(url)
///      — each is an independent NetworkCameraSource on any protocol
///      — unlimited quantity: add as many as are on the WiFi network
///
///   3. Illumination (flash, laser, IR) via ScanIlluminator
///      — optional; no-op when no illuminator is connected
///      — calls triggerFlash() before every captureAll() burst so ALL
///        cameras (local + network) see the same light at the same instant
///
/// Primary camera (PhotoScanCameraPanel) is NOT managed here — it is handled
/// by the dialog directly. ScanOrchestrator manages cameras 1..N only.
///
class ScanOrchestrator : public QObject
{
    Q_OBJECT
public:
    explicit ScanOrchestrator(QObject *parent = nullptr);
    ~ScanOrchestrator() override;

    // ── Local cameras ─────────────────────────────────────────────────────────
    void refreshLocalCameras(const QByteArray &primaryDeviceId = {});
    int  localCameraCount() const;

    // ── Network cameras ───────────────────────────────────────────────────────
    /// Add a network camera. Started immediately if startAll() was already called.
    /// Returns the source pointer (still owned by this orchestrator).
    NetworkCameraSource *addNetworkCamera(const QUrl &url,
                                          const QString &name = {},
                                          float fovDeg = 0.0f);
    void removeNetworkCamera(const QString &identifier);
    int  networkCameraCount() const { return networkCams_.size(); }

    // ── Combined source info (local[0..nLocal-1] then network[0..nNet-1]) ─────
    int                 totalCount()  const;
    CaptureSource::Type sourceType(int i)  const;
    QString             sourceName(int i)  const;
    float               sourceFov(int i)   const;
    void                setPreviewTarget(int i, QLabel *label);

    // ── Illumination ──────────────────────────────────────────────────────────
    /// Attach/detach a scan illuminator. Does NOT take ownership.
    void             setIlluminator(ScanIlluminator *illum) { illuminator_ = illum; }
    ScanIlluminator *illuminator() const                    { return illuminator_; }

    // ── Lifecycle ─────────────────────────────────────────────────────────────
    void startAll();
    void stopAll();
    bool isRunning() const { return running_; }

    // ── Multi-source synchronized burst ───────────────────────────────────────
    /// Executes one full-rig capture in this order:
    ///   1. assignNextPositions — hemisphere coverage assignment
    ///   2. emit captureFlashRequested — dialog shows flash overlay
    ///   3. triggerFlash via illuminator (if connected) — hardware fires flash
    ///   4. grab latest buffered frame from every running source
    ///   5. emit burstCaptured with all non-null shots
    void captureAll(float primaryAzimuth = 0.0f, float primaryElevation = 0.0f,
                    const QVector<std::pair<float,float>> &existingShots = {});

    /// Assign hemisphere positions (azimuth/elevation) to all sources and
    /// return the position list (local + network in source order).
    QVector<std::pair<float,float>> assignNextPositions(
        float primaryAz, float primaryEl,
        const QVector<std::pair<float,float>> &existing);

signals:
    void burstCaptured(const QVector<laserapp::CapturedShot> &shots);
    void sourcesChanged();
    void captureFlashRequested();  ///< triggers PhotoScanDialog::showCaptureFlash()

private:
    MultiCameraSession           *localSession_  = nullptr;
    QVector<NetworkCameraSource*> networkCams_;
    ScanIlluminator              *illuminator_   = nullptr;
    bool                          running_       = false;
};

} // namespace laserapp
