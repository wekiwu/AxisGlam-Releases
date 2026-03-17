// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Split from photo_scan_dialog.cpp to keep that file under 1000 lines.
// Contains the 3D reconstruction pipeline launch and result handling.

#include "pch.h"
#include "photo_scan_dialog.h"
#include "photogrammetry_pipeline.h"
#include "mesh_import.h"
#include "mesh_texture.h"
#include <QProgressBar>
#include <QFileDialog>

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

    // Guard against memory exhaustion on large photo sets.
    const int photoCount = photoList_->count();
    if (photoCount > 150) {
        const auto btn = QMessageBox::warning(this, tr("Too Many Photos"),
            tr("%1 photos may exhaust device memory. Reduce to under 100 for"
               " reliable results.\n\nProceed anyway?").arg(photoCount),
            QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel);
        if (btn != QMessageBox::Ok) return;
    } else if (photoCount > 80) {
        statusLabel_->setText(tr("\u26a0  %1 photos \u2014 reconstruction may be slow.").arg(photoCount));
    }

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
        if (nc > 0 && paths.size() % nc != 0) {
            QMessageBox::warning(this, tr("Rig Mismatch"),
                tr("Photo count (%1) is not a multiple of rig camera count (%2). "
                   "Results may be incorrect. Ensure photos are loaded in "
                   "interleaved burst order: cam0, cam1, \u2026, camN-1 per position.")
                .arg(paths.size()).arg(nc));
        }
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
            self->lastProgressMsg_ = p.message;  // elapsed timer will format + display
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
        // Use Full pipeline: includes texture projection from BA-refined poses.
        laserapp::PhotogrammetryResult full =
            laserapp::runPhotogrammetryFull(paths, params, &shotMetadata, checkedProgress);

        // Apply Laplacian smoothing + hole filling to clean up Marching Cubes output.
        if (full.mesh.isValid()) {
            full.mesh = laserapp::smoothMesh(full.mesh, 3, 0.5f);
            full.mesh = laserapp::fillMeshHoles(full.mesh, 50);
        }
        ReconResult r;
        r.mesh         = std::move(full.mesh);
        r.texturedMesh = std::move(full.texturedMesh);
        r.error        = std::move(full.error);
        return r;
    });
    watcher_.setFuture(future);
}

// ─── Software mesh-preview renderer ────────────────────────────────────────────────────────────
QPixmap PhotoScanDialog::renderMeshPreview(const laserapp::TriangleMesh &mesh, QSize size)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(10, 15, 26, 230));
    if (!mesh.isValid() || mesh.triangleCount() == 0)
        return QPixmap::fromImage(img);

    const int W = size.width(), H = size.height();

    // Normalise to unit cube centred at origin
    QVector3D lo( 1e9f,  1e9f,  1e9f);
    QVector3D hi(-1e9f, -1e9f, -1e9f);
    for (const QVector3D &v : mesh.vertices) {
        lo.setX(qMin(lo.x(), v.x()));  hi.setX(qMax(hi.x(), v.x()));
        lo.setY(qMin(lo.y(), v.y()));  hi.setY(qMax(hi.y(), v.y()));
        lo.setZ(qMin(lo.z(), v.z()));  hi.setZ(qMax(hi.z(), v.z()));
    }
    const QVector3D centre = (lo + hi) * 0.5f;
    const float span  = std::max({hi.x()-lo.x(), hi.y()-lo.y(), hi.z()-lo.z()}) + 1e-6f;
    const float nscale = 1.7f / span;

    // Rotation: 30° around Y-axis then 20° tilt (X-axis) for an isometric feel
    const float ry = 0.52f, rx = 0.35f;
    const float cosY = std::cos(ry), sinY = std::sin(ry);
    const float cosX = std::cos(rx), sinX = std::sin(rx);
    auto rotVtx = [&](const QVector3D &v) -> QVector3D {
        const QVector3D n = (v - centre) * nscale;
        const float x1 =  n.x() * cosY + n.z() * sinY;
        const float z1 = -n.x() * sinY + n.z() * cosY;
        const float y2 =  n.y() * cosX - z1 * sinX;
        const float z2 =  n.y() * sinX + z1 * cosX;
        return QVector3D(x1, y2, z2);
    };
    auto proj = [&](const QVector3D &v) -> QPointF {
        return QPointF(W * 0.5 + v.x() * W * 0.43, H * 0.5 - v.y() * H * 0.43);
    };

    // Pre-rotate all vertices once
    QVector<QVector3D> rot(mesh.vertices.size());
    for (int i = 0; i < mesh.vertices.size(); ++i)
        rot[i] = rotVtx(mesh.vertices[i]);

    // Sort triangles back-to-front (painter’s algorithm, approximate)
    const int T = mesh.triangleCount();
    const int step = qMax(1, T / 6000);  // cap at ~6000 tris for speed
    struct SortedTri { int idx; float z; };
    QVector<SortedTri> sorted;
    sorted.reserve(T / step + 1);
    for (int i = 0; i < T; i += step)
        sorted.push_back({ i, (rot[mesh.indices[i*3]].z()
                             + rot[mesh.indices[i*3+1]].z()
                             + rot[mesh.indices[i*3+2]].z()) / 3.0f });
    std::sort(sorted.begin(), sorted.end(),
              [](const SortedTri &a, const SortedTri &b){ return a.z < b.z; });

    const QVector3D light = QVector3D(0.55f, 0.80f, 0.48f).normalized();
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, false);  // speed over quality for preview
    for (const SortedTri &st : sorted) {
        const int i = st.idx;
        const QVector3D &va = rot[mesh.indices[i*3+0]];
        const QVector3D &vb = rot[mesh.indices[i*3+1]];
        const QVector3D &vc = rot[mesh.indices[i*3+2]];
        const QVector3D n   = QVector3D::crossProduct(vb-va, vc-va).normalized();
        const float diff    = qBound(0.0f, QVector3D::dotProduct(n, light), 1.0f);
        const int   shade   = int(45 + 185 * diff);
        const QPointF pts[3] = { proj(va), proj(vb), proj(vc) };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(shade, int(shade * 0.80f), int(shade * 0.62f)));
        p.drawPolygon(pts, 3);
    }
    return QPixmap::fromImage(img);
}

// ─── Reconstruction callback ────────────────────────────────────────────────────────────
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

    mesh_         = r.mesh;
    texturedMesh_ = r.texturedMesh;
    statusLabel_->setText(r.mesh.isValid()
        ? tr("Done - %n triangle(s).", nullptr, r.mesh.triangleCount())
        : tr("Reconstruction produced no geometry."));
    progressBar_->setValue(100);

    if (r.mesh.isValid()) {
        reconstructBtn_->setVisible(false);
        auto *useMesh = findChild<QPushButton*>(QStringLiteral("UseMeshBtn"));
        auto *discard = findChild<QPushButton*>(QStringLiteral("DiscardBtn"));
        if (useMesh) useMesh->setVisible(true);
        if (discard) discard->setVisible(true);
        if (exportMeshBtn_) exportMeshBtn_->setVisible(true);

        // Show a software-rendered mesh preview in the bottom-left overlay area
        if (meshPreviewLabel_) {
            const QPixmap prev = renderMeshPreview(r.mesh, QSize(164, 164));
            meshPreviewLabel_->setPixmap(prev);
            meshPreviewLabel_->show();
            repositionOverlays();
        }
    }
}

// ─── Export ───────────────────────────────────────────────────────────────────

void PhotoScanDialog::onExportMesh()
{
    if (!mesh_.isValid()) return;

    const QString exportFilter =
        tr("Wavefront OBJ (*.obj);;PLY Mesh (*.ply);;Binary STL (*.stl)")
        + (texturedMesh_.isValid() ? tr(";;glTF 2.0 (*.gltf)") : QString());
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Mesh"),
        resultName().isEmpty() ? QStringLiteral("scan") : resultName(),
        exportFilter);
    if (path.isEmpty()) return;

    const QString ext = QFileInfo(path).suffix().toLower();
    bool ok = false;
    if (ext == QStringLiteral("obj")) {
        if (texturedMesh_.isValid()) {
            // Strip extension for base path so exportTexturedObj appends .obj/.mtl/.png
            const QString base = path.left(path.length() - 4);
            ok = laserapp::exportTexturedObj(base, texturedMesh_);
        } else {
            ok = laserapp::exportObj(path, mesh_);
        }
    } else if (ext == QStringLiteral("ply")) {
        if (texturedMesh_.isValid()) {
            const QString base = path.left(path.length() - 4);
            ok = laserapp::exportTexturedPly(base, texturedMesh_);
        } else {
            ok = laserapp::exportPly(path, mesh_);
        }
    } else if (ext == QStringLiteral("gltf")) {
        if (texturedMesh_.isValid()) {
            const QString base = path.left(path.length() - 5);  // strip .gltf
            ok = laserapp::exportGltf(base, texturedMesh_);
        } else {
            statusLabel_->setText(tr("glTF export requires a textured reconstruction."));
            return;
        }
    } else {
        ok = laserapp::exportStlBinary(path, mesh_);
    }

    if (!ok)
        QMessageBox::warning(this, tr("Export Failed"),
                             tr("Could not write to: %1").arg(path));
    else
        statusLabel_->setText(tr("Exported: %1").arg(QFileInfo(path).fileName()));
}
