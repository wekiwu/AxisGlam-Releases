// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Split from photo_scan_dialog.cpp to keep that file under 1000 lines.
// Contains the 3D reconstruction pipeline launch and result handling.

#include "pch.h"
#include "photo_scan_dialog.h"
#include "photogrammetry_pipeline.h"
#include <QProgressBar>

#ifdef Q_OS_ANDROID
#  include "android_camera_fov_bridge.h"
#endif

namespace {
constexpr int kPhotoPathRole = Qt::UserRole;
constexpr int kPhotoImuRole  = Qt::UserRole + 1;
} // namespace

void PhotoScanDialog::onReconstruct()
{
    if (photoList_->count() == 0) return;

    QVector<QString> paths;
    QVector<laserapp::PhotogrammetryShotMetadata> shotMetadata;
    paths.reserve(photoList_->count());
    shotMetadata.reserve(photoList_->count());
    for (int i = 0; i < photoList_->count(); ++i) {
        QListWidgetItem *item = photoList_->item(i);
        paths.append(item->data(kPhotoPathRole).toString());

        laserapp::PhotogrammetryShotMetadata md;
        const QVariant v = item->data(kPhotoImuRole);
        if (v.isValid()) {
            const QVariantMap imu = v.toMap();
            md.hasOrientation = true;
            md.pitchDeg = float(imu.value(QStringLiteral("pitchDeg")).toDouble());
            md.rollDeg  = float(imu.value(QStringLiteral("rollDeg")).toDouble());
            md.yawDeg   = float(imu.value(QStringLiteral("yawDeg")).toDouble());
            md.orientationConfidence =
                float(imu.value(QStringLiteral("confidence"), 0.0).toDouble());
        }
        shotMetadata.append(md);
    }

    cancelRequested_->store(false, std::memory_order_release);

#ifdef Q_OS_ANDROID
    laserapp::PhotogrammetryParams params = laserapp::PhotogrammetryParams::mobilePreset();
#else
    laserapp::PhotogrammetryParams params;
#endif
    params.depthFovDeg    = float(fovSpin_->value());
    params.enableDenseMVS = denseMvsCheck_->isChecked();
    if (isoSplatCheck_)
        params.enableIsoSplatFusion = isoSplatCheck_->isChecked();

    // Inject rig calibration into params if one has been loaded.
    // imageCamera[] assigns each image to its rig camera by assuming the user
    // loaded photos in interleaved burst order: cam0, cam1, ..., camN-1 per position.
    if (rigCalib_ && rigCalib_->valid) {
        params.rigCalibration = rigCalib_;
        const int nc = rigCalib_->numCameras();
        params.imageCamera.resize(paths.size());
        for (int i = 0; i < paths.size(); ++i)
            params.imageCamera[i] = i % nc;
    }

    QPointer<PhotoScanDialog> self = this;
    auto progressFn = [self](const laserapp::PhotogrammetryProgress &p) {
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, p]() {
            if (!self) return;
            self->progressBar_->setValue(p.totalSteps > 0
                                         ? int(p.step * 100 / p.totalSteps) : 0);
            self->statusLabel_->setText(p.message);
        }, Qt::QueuedConnection);
    };

    setRunning(true);

    QSharedPointer<std::atomic<bool>> cancelPtr = cancelRequested_;
    auto future = QtConcurrent::run([paths, params, progressFn, cancelPtr, shotMetadata]()
                                     -> ReconResult {
        laserapp::PhotogrammetryProgressFn checkedProgress =
            [&progressFn, &cancelPtr](const laserapp::PhotogrammetryProgress &p) {
                if (cancelPtr->load(std::memory_order_acquire)) return;
                progressFn(p);
            };
        ReconResult r;
        r.mesh = laserapp::runPhotogrammetry(
            paths, params, &shotMetadata, checkedProgress, &r.error);
        return r;
    });
    watcher_.setFuture(future);
}

void PhotoScanDialog::onReconstructFinished()
{
    setRunning(false);

    if (cancelRequested_->load(std::memory_order_acquire)) {
        statusLabel_->setText(tr("Reconstruction cancelled."));
        progressBar_->setValue(0);
        return;
    }

    const ReconResult r = watcher_.result();

    if (!r.error.isEmpty() && !r.mesh.isValid()) {
        statusLabel_->setText(tr("Failed: %1").arg(r.error));
        QMessageBox::warning(this, tr("Reconstruction Failed"), r.error);
        return;
    }

    mesh_ = r.mesh;
    statusLabel_->setText(r.mesh.isValid()
        ? tr("Done — %n triangle(s).", nullptr, r.mesh.triangleCount())
        : tr("Reconstruction produced no geometry."));
    progressBar_->setValue(100);

    if (r.mesh.isValid()) {
        reconstructBtn_->setVisible(false);
        auto *useMesh = findChild<QPushButton*>(QStringLiteral("UseMeshBtn"));
        auto *discard = findChild<QPushButton*>(QStringLiteral("DiscardBtn"));
        if (useMesh) useMesh->setVisible(true);
        if (discard) discard->setVisible(true);
    }
}
