// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "photo_scan_dialog.h"
#include "scan_orchestrator.h"
#include "network_camera_source.h"
#include "photo_scan_camera_panel.h"
#include "rig_calibration.h"
#include <QFileDialog>
#include <QMessageBox>

namespace {
constexpr int kPhotoPathRole = Qt::UserRole;
constexpr int kPhotoImuRole  = Qt::UserRole + 1;
} // namespace

// ─── Multi-camera rig methods ─────────────────────────────────────────────────

void PhotoScanDialog::onCaptureAll()
{
    if (!orchestrator_ || !cameraPanel_) return;

    // Collect positions already captured for coverage-gap assignment.
    QVector<std::pair<float,float>> existing;
    existing.reserve(photoList_->count());
    for (int i = 0; i < photoList_->count(); ++i) {
        const QVariant v = photoList_->item(i)->data(kPhotoImuRole);
        if (!v.isValid()) continue;
        const QVariantMap imu = v.toMap();
        existing.append({
            float(imu.value(QStringLiteral("yawDeg")).toDouble()),
            float(imu.value(QStringLiteral("pitchDeg")).toDouble())
        });
    }

    // captureAll handles coverage assignment, flash trigger, and all extra cameras.
    orchestrator_->captureAll(0.0f, 0.0f, existing); // → onBurstCaptured (extra cameras)
    cameraPanel_->triggerCapture();                   // → onCapturedFromCamera (primary camera)
}

void PhotoScanDialog::onBurstCaptured(const QVector<laserapp::CapturedShot> &shots)
{
    for (const laserapp::CapturedShot &shot : shots) {
        if (shot.frame.isNull()) continue;

        const QString path = QStringLiteral("%1/burst_%2_%3.jpg")
            .arg(capturedFramesDir_.path())
            .arg(photoList_->count(), 4, 10, QLatin1Char('0'))
            .arg(shot.slotIndex);
        if (!shot.frame.save(path, "JPEG", 90)) continue;

        auto *item = new QListWidgetItem(
            tr("Cam%1 #%2").arg(shot.slotIndex + 2).arg(photoList_->count() + 1),
            photoList_);
        item->setToolTip(path);
        item->setData(kPhotoPathRole, path);

        // Store azimuth/elevation from coverage assignment as synthetic IMU.
        // Confidence is lower than real IMU to let bundle adjustment override it.
        QVariantMap imu;
        imu.insert(QStringLiteral("pitchDeg"),   double(shot.elevDeg));
        imu.insert(QStringLiteral("rollDeg"),    0.0);
        imu.insert(QStringLiteral("yawDeg"),     double(shot.azimuthDeg));
        imu.insert(QStringLiteral("confidence"), 0.60);
        item->setData(kPhotoImuRole, imu);

        const QPixmap thumb = QPixmap::fromImage(
            shot.frame.scaled(80, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        if (!thumb.isNull()) item->setIcon(QIcon(thumb));
    }

    if (!shots.isEmpty()) {
        reconstructBtn_->setEnabled(true);
        updatePhotoCountBadge();
        syncShotHistoryToPoseGuides();
    }
}

void PhotoScanDialog::updateCameraRigBar()
{
    if (!cameraRigBar_ || !orchestrator_) return;

    // Clear previous layout and all child widgets.
    if (QLayout *old = cameraRigBar_->layout()) {
        while (QLayoutItem *itm = old->takeAt(0)) {
            if (QWidget *w = itm->widget()) w->deleteLater();
            delete itm;
        }
        delete old;
    }

    const int n = orchestrator_->totalCount();
    auto *row = new QHBoxLayout(cameraRigBar_);
    row->setContentsMargins(0, 4, 0, 4);
    row->setSpacing(6);

    // Per-type colour coding: local=blue, network=green.
    auto dotColor = [&](int i) -> const char * {
        using T = laserapp::CaptureSource::Type;
        switch (orchestrator_->sourceType(i)) {
            case T::NetworkCamera:  return "#3ade7a";
            case T::DepthSensor:    return "#da8a3a";
            case T::LaserScanner:   return "#de3a6a";
            default:                return "#5a9a5a";
        }
    };

    for (int i = 0; i < n; ++i) {
        auto *col = new QWidget(cameraRigBar_);
        auto *vl  = new QVBoxLayout(col);
        vl->setContentsMargins(0, 0, 0, 0);
        vl->setSpacing(2);

        // Live preview label.
        auto *preview = new QLabel(col);
        preview->setMinimumSize(60, 52);
        preview->setMaximumHeight(52);
        preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        preview->setAlignment(Qt::AlignCenter);
        preview->setStyleSheet(QStringLiteral(
            "background:rgba(8,12,22,0.92); border:1px solid rgba(40,55,82,0.55);"
            "border-radius:3px; color:rgba(80,100,140,0.7); font-size:9px;"));
        preview->setText(tr("…"));
        vl->addWidget(preview);

        // Coloured dot + abbreviated source name.
        const QString color = QString::fromLatin1(dotColor(i));
        const QString name  = orchestrator_->sourceName(i).left(24);
        auto *lbl = new QLabel(
            QStringLiteral("<span style='color:%1;'>●</span> "
                           "<span style='color:#6888a8; font-size:9px;'>%2</span>")
                .arg(color, name.toHtmlEscaped()),
            col);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setStyleSheet(QStringLiteral("background:transparent; border:none;"));
        vl->addWidget(lbl);

        row->addWidget(col);
        orchestrator_->setPreviewTarget(i, preview);
    }

    cameraRigBar_->setFixedHeight(84);
    cameraRigBar_->setVisible(n > 0);

    if (captureShotBtn_) {
        captureShotBtn_->setText(
            n > 0 ? tr("📷  Capture (%1 cams)").arg(n + 1)
                  : tr("📷  Capture"));
    }
}

void PhotoScanDialog::onAddNetworkCamera()
{
    if (!orchestrator_) return;

    bool ok = false;
    const QString raw = QInputDialog::getText(
        this,
        tr("Add Network Camera"),
        tr("Enter camera URL, bare IP, or host:port\n\n"
           "Examples:\n"
           "  192.168.1.42           → Android AxisGlam companion (port 7891)\n"
           "  192.168.1.55:8080      → Custom port\n"
           "  http://192.168.1.55:8080/stream  → MJPEG stream URL\n"
           "  ws://192.168.1.55:7891 → WebSocket (AxisGlam companion)\n"
           "  http://192.168.1.100/video → WiFi DSLR LiveView"),
        QLineEdit::Normal,
        QString{},
        &ok);

    if (!ok || raw.trimmed().isEmpty()) return;

    const QString trimmed = raw.trimmed();

    // Auto-format bare IP or host:port into a full companion stream URL.
    QUrl url;
    if (!trimmed.contains(QLatin1String("://"))) {
        // Bare IP or host:port — default to AxisGlam Android companion
        const bool hasPort = trimmed.contains(QLatin1Char(':'));
        const QString host = hasPort ? trimmed.section(QLatin1Char(':'), 0, 0) : trimmed;
        const int     port = hasPort ? trimmed.section(QLatin1Char(':'), 1).toInt() : 7891;
        url = QUrl(QStringLiteral("ws://%1:%2").arg(host).arg(port));
    } else {
        url = QUrl(trimmed);
    }

    if (!url.isValid()) {
        QMessageBox::warning(this, tr("Invalid URL"),
            tr("Could not parse \"%1\" as a camera URL.").arg(trimmed));
        return;
    }

    laserapp::NetworkCameraSource *cam = orchestrator_->addNetworkCamera(url);
    cam->start();
    updateCameraRigBar();
    repositionOverlays();
}

// ─── Rig calibration slots ────────────────────────────────────────────────────

void PhotoScanDialog::onLoadRigCalibration()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load Rig Calibration"), QString(),
        tr("AxisGlam Rig Calibration (*.axisrig);;All files (*)"));
    if (path.isEmpty()) return;

    QString err;
    laserapp::RigCalibration cal = laserapp::RigCalibration::load(path, &err);
    if (!cal.valid) {
        QMessageBox::warning(this, tr("Load Failed"),
            err.isEmpty() ? tr("Invalid or empty calibration file.") : err);
        return;
    }
    rigCalib_ = QSharedPointer<laserapp::RigCalibration>::create(std::move(cal));
    updateRigCalibStatus();
}

void PhotoScanDialog::onRunRigCalibration()
{
    QMessageBox::information(this, tr("Rig Calibration - How To"),
        tr("To calibrate your multi-phone rig:\n\n"
           "1. Print a 10x7 checkerboard on A1 paper (9x6 inner corners, ~25 mm squares).\n"
           "   Laser-engrave on MDF for better flatness, or glue a printed sheet to foam board.\n"
           "2. Lay the board on a flat surface under even light (avoid shadows on squares).\n"
           "3. Hold your rig steady at 8-12 different positions and tilt angles.\n"
           "4. For each position, shoot one image from every camera simultaneously.\n"
           "5. Name them: pos01_cam0.jpg, pos01_cam1.jpg, pos02_cam0.jpg ...\n\n"
           "Then call RigCalibration::calibrate() in your post-processing tool "
           "and save the result as a .axisrig file.\n\n"
           "Load it here with \"Load .axisrig...\" to enable absolute-scale reconstruction.\n\n"
           "(Interactive in-app calibration wizard is planned for a future release.)"));
}

void PhotoScanDialog::updateRigCalibStatus()
{
    if (!rigCalibStatusLbl_) return;
    if (!rigCalib_ || !rigCalib_->valid) {
        rigCalibStatusLbl_->setText(tr("(none loaded)"));
        return;
    }
    const double bl = rigCalib_->numCameras() >= 2
                    ? rigCalib_->extrinsics[1].baselineMm() : 0.0;
    rigCalibStatusLbl_->setText(
        tr("\u2713 %1-camera rig  \u2022  baseline %2 mm  \u2022  %3")
        .arg(rigCalib_->numCameras())
        .arg(bl, 0, 'f', 1)
        .arg(rigCalib_->createdAt.left(10)));
}
