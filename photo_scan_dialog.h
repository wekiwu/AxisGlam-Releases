// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QDialog>
#include <QFutureWatcher>
#include <QSharedPointer>
#include <atomic>
#include "mesh_import.h"
#include "photogrammetry_pipeline.h"

class QCheckBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTimer;

/// Modal dialog that lets the user load phone photos and trigger a local
/// photogrammetry reconstruction. The resulting 3D mesh is available via
/// resultMesh() after the dialog is accepted.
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

private slots:
    void onAddPhotos();
    void onRemoveSelected();
    void onClearPhotos();
    void onReconstruct();
    void onReconstructFinished();
    void onListSelectionChanged();

private:
    void buildUi();
    void setRunning(bool running);
#ifdef Q_OS_ANDROID
    void setSensorGuidanceEnabled(bool enabled);
    void refreshSensorGuidance();
#endif

    QListWidget     *photoList_      = nullptr;
    QPushButton     *addPhotosBtn_   = nullptr;
    QPushButton     *removeBtn_      = nullptr;
    QPushButton     *clearBtn_       = nullptr;
    QPushButton     *cancelReconBtn_ = nullptr;
    QPushButton     *reconstructBtn_ = nullptr;
    QProgressBar    *progressBar_    = nullptr;
    QLabel          *statusLabel_    = nullptr;
    QDialogButtonBox *buttonBox_     = nullptr;
    QLineEdit       *objectNameEdit_ = nullptr;
    QDoubleSpinBox  *fovSpin_        = nullptr;
    QCheckBox       *denseMvsCheck_  = nullptr;
    QCheckBox       *isoSplatCheck_  = nullptr;
#ifdef Q_OS_ANDROID
    QCheckBox       *sensorGuideCheck_ = nullptr;
    QLabel          *sensorGuideLabel_ = nullptr;
    QLabel          *sensorHintLabel_  = nullptr;
    QTimer          *sensorTimer_      = nullptr;
#endif

    static QPixmap loadThumbnail(const QString &path);

    struct ReconResult { laserapp::TriangleMesh mesh; QString error; };
    QFutureWatcher<ReconResult> watcher_;
    laserapp::TriangleMesh      mesh_;

    // Shared with the worker via QSharedPointer so the pointer stays valid even
    // if the dialog is destroyed before the background thread finishes.
    QSharedPointer<std::atomic<bool>> cancelRequested_;
};
