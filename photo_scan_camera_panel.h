// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPolygonF>
#include <QVector>
#include <QWidget>
#include <utility>
#include "camera_utils.h"

class QComboBox;
class QLabel;
class QPushButton;

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
class QCamera;
class QMediaCaptureSession;
class QVideoSink;
class QVideoFrame;
#endif

#ifdef Q_OS_ANDROID
class QTimer;
#endif

namespace laserapp {

// ─── PoseGuideWidget ─────────────────────────────────────────────────────────

/// Hemisphere coverage diagram rendered as an azimuthal top-down projection.
///
/// The circle represents a bird's-eye view above the scanned object.
/// Shots are bucketed into 8 azimuth sectors × 3 elevation rings (Low/Mid/High).
///
///   - Blue filled sector  = at least one shot taken here
///   - Green highlighted sector = recommended next camera position (largest gap)
///   - Yellow dot = current live orientation from IMU (optional)
///   - "N" label = azimuth 0° (facing the front of the object)
///
/// Inner ring = High angle shots (+25°), outer ring = Low angle shots (−25°).
class PoseGuideWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PoseGuideWidget(QWidget *parent = nullptr);

    /// Record a captured shot. azimuthDeg is 0–360° (0 = front of object),
    /// elevationDeg is the camera tilt: −25°=tilted up slightly (captures bottom
    /// of object), 0°=horizontal, +25°=tilted down slightly (captures top).
    void addShot(float azimuthDeg, float elevationDeg);

    /// Remove all recorded shots.
    void resetShots();

    /// Update the live IMU orientation dot. Pass azimuthDeg < 0 to hide it.
    void setLiveOrientation(float azimuthDeg, float elevationDeg);

    /// Returns the center azimuth of the recommended next sector (0–360°).
    float nextBestAzimuth() const;

    /// Returns the recommended elevation ring center: −25°, 0°, or +25°.
    float nextBestElevation() const;

    QSize sizeHint()        const override { return QSize(150, 150); }
    QSize minimumSizeHint() const override { return QSize(110, 110); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    struct ShotRecord { float az; float el; };
    QVector<ShotRecord> shots_;
    float liveAz_ = -1.0f;
    float liveEl_  = 0.0f;

    static constexpr int kAzSectors = 8;
    static constexpr int kElRings   = 3;

    /// Returns elevation ring index: 0=Low (−25°), 1=Mid (0°), 2=High (+25°).
    static int   elevRing(float el);
    int          coverage(int azIdx, int ring) const;
    bool         bestEmptyCell(int &outAzIdx, int &outRing) const;

    /// Build a filled polygon representing an annular sector.
    /// az0deg/az1deg are compass azimuths (clockwise from North).
    static QPolygonF makeAnnularSector(float cx, float cy, float r0, float r1,
                                       float az0deg, float az1deg);
};

// ─── PhotoScanCameraPanel ────────────────────────────────────────────────────

/// Live camera preview + hemisphere pose guide for embedding in PhotoScanDialog.
///
/// Desktop (LASERAPP_USE_QT_MULTIMEDIA):
///   Camera selector combo → Start/Stop → live preview label → Capture button.
///   Elevation ring buttons set the current shooting height since desktop devices
///   have no orientation sensor.
///
/// Android:
///   No live preview (device camera is outside app scope). Shows pose guide only,
///   with IMU orientation fed via setLiveOrientation() from the dialog's sensor timer.
///   Elevation ring buttons give a manual height hint.
class PhotoScanCameraPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PhotoScanCameraPanel(QWidget *parent = nullptr);
    ~PhotoScanCameraPanel() override;

    /// Populate the pose guide from shots already in the dialog's photo list.
    /// Each pair is (azimuthDeg, elevationDeg).
    void setShotHistory(const QVector<std::pair<float, float>> &shots);

    /// Forward an IMU orientation reading to the live dot on the pose guide.
    /// Called by the dialog's sensor timer (Android) or can be ignored on desktop.
    void setLiveOrientation(float azimuthDeg, float elevationDeg);

    PoseGuideWidget     *poseGuide()     const { return poseGuide_; }
    bool                 isCameraRunning() const { return running_; }

    /// Set the active elevation ring from an external caller (e.g. the dialog's
    /// right-panel overlay elevation buttons). ring: 0=Low(−25°), 1=Mid(0°),
    /// 2=High(+25°). Clamps to [0,2].
    void setCurrentElevationRing(int ring);

    /// Auto-select and start the first available camera. No-op if already running.
    void autoStart();
    /// Trigger capture programmatically (equivalent to the user clicking Capture).
    void triggerCapture();
    /// Returns the currently selected camera device ID (empty on non-multimedia platforms).
    QByteArray currentDeviceId() const;

    /// Hide all built-in controls and let the preview fill the panel.
    /// Call with canvas=true when embedding the panel as a full-screen canvas
    /// background behind overlay widgets.
    void setCanvasMode(bool canvas);

signals:
    /// Emitted when the user clicks Capture.
    /// hasImu is true only when real sensor data is available (Android IMU) —
    /// callers should not store (pitchDeg, yawDeg) as IMU metadata when false.
    void shotCaptured(const QImage &frame, float pitchDeg, float yawDeg, bool hasImu);

    /// Emitted whenever a camera is selected in the combo.
    /// fovDeg is the estimated diagonal FOV from a model-name lookup table;
    /// it is 0.0 if the model is unknown (caller should pick its own default).
    void fovEstimated(float fovDeg);
    /// Emitted when the camera starts (running=true) or stops (running=false).
    void cameraStateChanged(bool running);

private slots:
    void onCaptureClicked();

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    void onCameraComboChanged(int index);
    void onStartStopClicked();
    void onVideoFrameChanged(const QVideoFrame &frame);
#endif

private:
    void buildUi();
    void startCamera();
    void stopCamera();
    void updateNextShotLabel();
    void setElevRing(int ring);

    PoseGuideWidget *poseGuide_     = nullptr;
    QLabel          *previewLabel_  = nullptr;
    QLabel          *nextShotLabel_ = nullptr;
    QPushButton     *captureBtn_    = nullptr;
    QPushButton     *elevBtns_[3]   = {};   // Low / Mid / High
    QLabel          *elevLabel_     = nullptr;  // "Height:" label beside elev buttons
#if !defined(LASERAPP_USE_QT_MULTIMEDIA)
    QLabel          *infoPlatformLabel_ = nullptr;
#endif

    bool running_       = false;
    bool autoElev_      = false;  // auto-detect elevation on capture (set by setCanvasMode)
    int  currentElRing_ = 1;   // 0 = Low(−25°), 1 = Mid(0°), 2 = High(+25°)

    static constexpr float kElDeg[3] = {-25.0f, 0.0f, 25.0f};

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    QComboBox            *cameraCombo_   = nullptr;
    QPushButton          *startStopBtn_  = nullptr;
    QCamera              *camera_        = nullptr;
    QMediaCaptureSession *session_       = nullptr;
    QVideoSink           *sink_          = nullptr;
    QImage                currentFrame_;
#endif
};

} // namespace laserapp
