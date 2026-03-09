#pragma once
#include <QDialog>
#include <QFutureWatcher>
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
    void onMoveUp();
    void onMoveDown();
    void onReconstruct();
    void onReconstructFinished();
    void onListSelectionChanged();

private:
    void buildUi();
    void setRunning(bool running);

    QListWidget     *photoList_      = nullptr;
    QPushButton     *addPhotosBtn_   = nullptr;
    QPushButton     *removeBtn_      = nullptr;
    QPushButton     *clearBtn_       = nullptr;
    QPushButton     *moveUpBtn_      = nullptr;
    QPushButton     *moveDownBtn_    = nullptr;
    QPushButton     *reconstructBtn_ = nullptr;
    QProgressBar    *progressBar_    = nullptr;
    QLabel          *statusLabel_    = nullptr;
    QDialogButtonBox *buttonBox_     = nullptr;
    QLineEdit       *objectNameEdit_ = nullptr;
    QDoubleSpinBox  *fovSpin_        = nullptr;
    QCheckBox       *denseMvsCheck_  = nullptr;

    static QPixmap loadThumbnail(const QString &path);

    struct ReconResult { laserapp::TriangleMesh mesh; QString error; };
    QFutureWatcher<ReconResult> watcher_;
    laserapp::TriangleMesh      mesh_;

    // Allows the worker to notice a cancellation request from the destructor.
    std::atomic<bool> cancelRequested_{false};
};
