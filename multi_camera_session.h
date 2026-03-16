// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QImage>
#include <QVector>
#include <utility>

class QLabel;

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
class QCamera;
class QMediaCaptureSession;
class QVideoSink;
#endif

namespace laserapp {

/// One frame captured from one extra camera slot in a simultaneous burst.
struct CapturedShot {
    QImage  frame;
    int     slotIndex  = 0;    ///< 0-based index into MultiCameraSession slots
    float   fovDeg     = 0.0f; ///< estimated HFOV; 0 = unknown
    float   azimuthDeg = 0.0f; ///< hemisphere sector assigned by assignNextPositions()
    float   elevDeg    = 0.0f; ///< elevation (−25°/0°/+25°) auto-detected from frame
};

/// Manages simultaneous live capture from all webcams EXCEPT the primary camera
/// (camera 0, managed by PhotoScanCameraPanel).
///
/// Desktop workflow:
///   refreshDevices(primaryId) → startAll() → captureAll() → burstCaptured signal
///
/// On platforms without LASERAPP_USE_QT_MULTIMEDIA, count() returns 0 and
/// captureAll() is a no-op.
class MultiCameraSession : public QObject
{
    Q_OBJECT
public:
    explicit MultiCameraSession(QObject *parent = nullptr);
    ~MultiCameraSession() override;

    /// (Re-)discover cameras, excluding the primary device already in use.
    void refreshDevices(const QByteArray &primaryDeviceId = {});

    /// Number of extra cameras found by the last refreshDevices() call.
    int count() const;

    /// Human-readable device name for slot i (e.g. "Logitech C920").
    QString deviceName(int i) const;

    /// Estimated HFOV for slot i from the name lookup table (0 = unknown).
    float estimatedFov(int i) const;

    /// Assign a caller-owned QLabel for slot i to receive live frame updates.
    /// Pass nullptr to disconnect. Call after building the rig bar UI.
    void setPreviewTarget(int i, QLabel *label);

    void startAll();
    void stopAll();
    bool isRunning() const { return running_; }

    /// Greedy hemisphere assignment: given the primary camera's next-best
    /// position and the existing shot history, assign each extra camera a
    /// unique azimuth/elevation sector. Returns the assigned (az, el) pairs.
    QVector<std::pair<float,float>> assignNextPositions(
        float primaryAz, float primaryEl,
        const QVector<std::pair<float,float>> &existingShots);

    /// Direct frame access for ScanOrchestrator::captureAll().
    QImage slotFrame(int i) const;
    float  slotAssignedAzimuth(int i) const;
    float  slotAssignedElevation(int i) const;

signals:
    /// Emitted when captureAll() finishes collecting a frame from each slot.
    void burstCaptured(const QVector<laserapp::CapturedShot> &shots);

public slots:
    /// Trigger simultaneous capture from all managed cameras.
    void captureAll();

private:
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    struct CameraSlot {
        QByteArray            deviceId;
        QString               description;
        float                 fovDeg      = 0.0f;
        QCamera              *camera      = nullptr;
        QMediaCaptureSession *session     = nullptr;
        QVideoSink           *sink        = nullptr;
        QLabel               *preview     = nullptr;  // NOT owned; set by caller
        QImage                latestFrame;
        float                 assignedAz  = 0.0f;
        float                 assignedEl  = 0.0f;
    };
    QVector<CameraSlot> slots_;
    void startSlot(int idx);
    void stopSlot(int idx);
#endif
    bool running_ = false;
};

} // namespace laserapp
