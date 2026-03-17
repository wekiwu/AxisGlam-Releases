// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QDialog>
#include <QFutureWatcher>
#include <QSharedPointer>
#include <QTemporaryDir>
#include <atomic>
#include "mesh_import.h"
#include "mesh_texture.h"
#include "scan_orchestrator.h"
#include "scan_illuminator.h"
#include "photo_scan_camera_panel.h"
#include "photogrammetry_pipeline.h"
#include "rig_calibration.h"

class QDragEnterEvent;
class QDropEvent;
class QCheckBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;

/// Full-screen photogrammetry capture dialog.
///
/// The camera preview fills the entire window. All controls float as
/// semi-transparent overlay panels positioned with move() over the canvas,
/// matching the main-window compartment pattern.
class PhotoScanDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PhotoScanDialog(QWidget *parent = nullptr);
    ~PhotoScanDialog() override;

    /// The reconstructed mesh (valid only after QDialog::Accepted).
    const laserapp::TriangleMesh &resultMesh() const { return mesh_; }
    /// Object name entered by the user (falls back to "Photo Scan" if blank).
    QString resultName() const;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;  ///< Accept image file drops
    void dropEvent(QDropEvent *event) override;            ///< Load dropped image files

private slots:
    void onAddPhotos();
    void onRemoveSelected();
    void onClearPhotos();
    void onReconstruct();
    void onReconstructFinished();
    void onListSelectionChanged();
    void onCapturedFromCamera(const QImage &frame, float pitchDeg, float yawDeg, bool hasImu);
    void onCaptureAll();
    void onBurstCaptured(const QVector<laserapp::CapturedShot> &shots);
    void onAddNetworkCamera();  ///< "+ Camera" button in left panel
    void onLoadRigCalibration(); ///< Load .axisrig calibration file
    void onRunRigCalibration();  ///< Guide user through rig calibration capture
    void updateRigCalibStatus(); ///< Refresh the rig cal status label
    void onExportMesh();         ///< Export reconstructed mesh as OBJ (textured) or PLY

private:
    void buildUi();
    void buildAdvancedPanel();   ///< extracted to photo_scan_dialog_advanced.cpp
    void repositionOverlays();
    void setRunning(bool running);
    void setAdvancedVisible(bool visible);
    void updatePhotoCountBadge();
    void syncShotHistoryToPoseGuides();
    void updateOwnNextShotLabel();
    void updateCameraRigBar();
    void showCaptureFlash();          ///< triggered by orchestrator captureFlashRequested

    // ── Canvas (camera fills entire dialog) ───────────────────────────────────
    laserapp::PhotoScanCameraPanel *cameraPanel_         = nullptr;
    laserapp::ScanOrchestrator     *orchestrator_        = nullptr;  ///< local + network cameras + illumination
    laserapp::ScanIlluminator      *illuminator_         = nullptr;  ///< flash/laser/IR controller
    QWidget                        *captureFlashOverlay_ = nullptr;  ///< full-screen flash animation

    // ── Top bar overlay ───────────────────────────────────────────────────────
    QWidget     *topBar_             = nullptr;
    QLabel      *titleLabel_         = nullptr;
    QLabel      *photoCountBadge_    = nullptr;
    QToolButton *closeBtn_           = nullptr;

    // ── Left panel overlay (photo list) ───────────────────────────────────────
    QWidget     *leftPanel_          = nullptr;
    QWidget     *cameraRigBar_       = nullptr;  ///< mini-previews for extra cameras
    QListWidget *photoList_          = nullptr;
    QPushButton *addPhotosBtn_       = nullptr;
    QPushButton *removeBtn_          = nullptr;
    QPushButton *clearBtn_           = nullptr;

    // ── Right panel overlay (pose guide + elevation) ──────────────────────────
    QWidget                   *rightPanel_      = nullptr;
    laserapp::PoseGuideWidget *ownPoseGuide_    = nullptr;   ///< standalone guide in right panel
    QLabel                    *ownNextShotLabel_= nullptr;

    // ── Bottom bar overlay ────────────────────────────────────────────────────
    QWidget     *bottomBar_          = nullptr;
    QLineEdit   *objectNameEdit_     = nullptr;
    QPushButton *captureShotBtn_     = nullptr;  ///< fires all cameras simultaneously
    QPushButton *reconstructBtn_     = nullptr;
    QPushButton *cancelReconBtn_     = nullptr;
    QProgressBar *progressBar_       = nullptr;
    QLabel      *statusLabel_        = nullptr;
    QLabel      *noticeLabel_        = nullptr;
    QPushButton *exportMeshBtn_      = nullptr;  ///< "Export OBJ / PLY…" (shown after reconstruction)

    // ── Advanced panel overlay (collapsible, above bottom bar) ────────────────
    QWidget       *advPanel_         = nullptr;
    QToolButton   *advToggleBtn_     = nullptr;
    QDoubleSpinBox *fovSpin_         = nullptr;
    QCheckBox     *denseMvsCheck_    = nullptr;
    QCheckBox     *isoSplatCheck_    = nullptr;
    QComboBox     *illuminPortCombo_ = nullptr;  ///< serial port picker for scan illuminator
    QPushButton   *illuminConnectBtn_= nullptr;  ///< connect/disconnect illuminator
    bool           advVisible_       = false;
    // ── Rig calibration ───────────────────────────────────────────────────────────
    QPushButton *rigCalibLoadBtn_    = nullptr;  ///< "Load .axisrig…" file picker
    QPushButton *rigCalibRunBtn_     = nullptr;  ///< "Calibrate Rig…" wizard launcher
    QLabel      *rigCalibStatusLbl_  = nullptr;  ///< e.g. "✓ 3-camera rig  •  350.0 mm"
    QSharedPointer<laserapp::RigCalibration> rigCalib_;  ///< loaded calibration (null=none)
    QTemporaryDir  capturedFramesDir_;

#ifdef Q_OS_ANDROID
    QLabel    *sensorGuideLabel_  = nullptr;
    QTimer    *sensorTimer_       = nullptr;
    void setSensorGuidanceEnabled(bool enabled);
    void refreshSensorGuidance();
#endif

    static QPixmap loadThumbnail(const QString &path);
    static QPixmap renderMeshPreview(const laserapp::TriangleMesh &mesh, QSize size);

    // ── Reconstruction elapsed timer & mesh preview ───────────────────────────
    QTimer  *reconTimer_      = nullptr;  ///< 1-Hz tick during reconstruction
    qint64   reconStartMs_    = 0;        ///< QDateTime epoch ms when recon started
    QString  lastProgressMsg_;            ///< last phase message for elapsed display
    QLabel  *meshPreviewLabel_ = nullptr; ///< software-rendered mesh preview overlay

    struct ReconResult { laserapp::TriangleMesh mesh; laserapp::TexturedMesh texturedMesh; QString error; };
    QFutureWatcher<ReconResult> watcher_;
    laserapp::TriangleMesh      mesh_;
    laserapp::TexturedMesh      texturedMesh_;
    QSharedPointer<std::atomic<bool>> cancelRequested_;
};
