// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "photo_scan_dialog.h"
#include <QFuture>
#include <QFutureWatcher>
#include <QProgressBar>
#include <QVector3D>
#include <QtConcurrent/QtConcurrentRun>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QImageReader>
#include <QLineEdit>
#include <QScrollArea>
#include <QScreen>
#include <QTimer>
#include <QVariantMap>
#ifdef Q_OS_ANDROID
#include "android_orientation_bridge.h"
#endif

namespace {
constexpr int kPhotoPathRole = Qt::UserRole;
constexpr int kPhotoImuRole = Qt::UserRole + 1;
}

PhotoScanDialog::PhotoScanDialog(QWidget *parent)
    : QDialog(parent)
    , cancelRequested_(QSharedPointer<std::atomic<bool>>::create(false))
{
    setWindowTitle(tr("Photo Scan to 3D Mesh"));
#ifdef Q_OS_ANDROID
    setMinimumSize(320, 320);
#else
    setMinimumSize(540, 520);
#endif
    buildUi();

#ifdef Q_OS_ANDROID
    QTimer::singleShot(0, this, [this]() {
        QScreen *screen = this->screen();
        if (!screen) {
            screen = QGuiApplication::primaryScreen();
        }
        if (!screen) return;

        const QRect avail = screen->availableGeometry();
        const int margin = 8;
        const QSize target(qMax(320, avail.width() - margin * 2),
                           qMax(320, avail.height() - margin * 2));
        setMaximumSize(target);
        resize(target);
        move(avail.x() + margin, avail.y() + margin);
    });

    sensorTimer_ = new QTimer(this);
    sensorTimer_->setInterval(250);
    connect(sensorTimer_, &QTimer::timeout, this, &PhotoScanDialog::refreshSensorGuidance);
    setSensorGuidanceEnabled(true);
#endif

    connect(&watcher_, &QFutureWatcher<ReconResult>::finished,
            this, &PhotoScanDialog::onReconstructFinished);
}

QString PhotoScanDialog::resultName() const
{
    const QString n = objectNameEdit_->text().trimmed();
    return n.isEmpty() ? tr("Photo Scan") : n;
}

PhotoScanDialog::~PhotoScanDialog()
{
    // Disconnect first — prevents onReconstructFinished being invoked from
    // inside the event-loop that waitForFinished() would pump, which would
    // be a use-after-free of the dialog's widgets.
    disconnect(&watcher_, &QFutureWatcher<ReconResult>::finished,
               this, &PhotoScanDialog::onReconstructFinished);
    // Signal the worker to stop at its next checkpoint.
    cancelRequested_->store(true, std::memory_order_release);
    // Do NOT call waitForFinished() — the worker holds a QSharedPointer to
    // cancelRequested_ and will finish on its own.  Blocking here would freeze
    // the main thread for minutes during a dense MVS run.
#ifdef Q_OS_ANDROID
    setSensorGuidanceEnabled(false);
#endif
}

void PhotoScanDialog::buildUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(6);

    QWidget *contentHost = this;
    auto *contentLayout = mainLayout;
#ifdef Q_OS_ANDROID
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *scrollContent = new QWidget(scroll);
    scroll->setWidget(scrollContent);
    mainLayout->addWidget(scroll, 1);
    contentHost = scrollContent;
    contentLayout = new QVBoxLayout(scrollContent);
    contentLayout->setSpacing(6);
    contentLayout->setContentsMargins(0, 0, 0, 0);
#endif

    // ── Shooting tips ─────────────────────────────────────────────────────────
    auto *tipsFrame = new QFrame(contentHost);
    tipsFrame->setFrameShape(QFrame::StyledPanel);
    auto *tipsRow = new QHBoxLayout(tipsFrame);
    tipsRow->setContentsMargins(8, 8, 8, 8);
    auto *tipsIcon = new QLabel(QStringLiteral("💡"), tipsFrame);
    tipsIcon->setStyleSheet(QStringLiteral("font-size:16px;"));
    auto *tipsText = new QLabel(
#ifdef Q_OS_ANDROID
        tr("Take 10-30 overlapping photos (~50% overlap) around the object. "
           "Avoid reflective and transparent surfaces."),
#else
        tr("Walk fully around the object taking <b>10–30 overlapping photos</b> "
           "(≥50% overlap per shot). Avoid reflective, transparent, or textureless "
           "surfaces. File order doesn't matter — the best starting pair is "
           "selected automatically."),
#endif
        tipsFrame);
    tipsText->setWordWrap(true);
    tipsRow->addWidget(tipsIcon, 0, Qt::AlignTop);
    tipsRow->addWidget(tipsText, 1);
    contentLayout->addWidget(tipsFrame);

#ifdef Q_OS_ANDROID
    auto *sensorBox = new QGroupBox(tr("Shot angle guidance"), contentHost);
    auto *sensorLayout = new QVBoxLayout(sensorBox);
    sensorGuideCheck_ = new QCheckBox(tr("Use phone tilt sensors for elevation guidance"), sensorBox);
    sensorGuideCheck_->setChecked(true);
    sensorGuideLabel_ = new QLabel(tr("Starting orientation sensor..."), sensorBox);
    sensorGuideLabel_->setWordWrap(true);
    sensorHintLabel_ = new QLabel(
        tr("Target rings: low (-25 deg), middle (0 deg), high (+25 deg). "
           "Keep roll near 0 deg for stable matching."),
        sensorBox);
    sensorHintLabel_->setWordWrap(true);
    sensorLayout->addWidget(sensorGuideCheck_);
    sensorLayout->addWidget(sensorGuideLabel_);
    sensorLayout->addWidget(sensorHintLabel_);
    contentLayout->addWidget(sensorBox);

    connect(sensorGuideCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
        setSensorGuidanceEnabled(enabled);
        refreshSensorGuidance();
    });
#endif

    // ── Object name ───────────────────────────────────────────────────────────
    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(tr("Object name:"), contentHost));
    objectNameEdit_ = new QLineEdit(contentHost);
    objectNameEdit_->setPlaceholderText(tr("Photo Scan"));
    nameRow->addWidget(objectNameEdit_, 1);
    contentLayout->addLayout(nameRow);

    // ── Photo list ────────────────────────────────────────────────────────────
    contentLayout->addWidget(new QLabel(tr("Photos:"), contentHost));
    photoList_ = new QListWidget(contentHost);
    photoList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    photoList_->setIconSize(QSize(80, 60));
#ifdef Q_OS_ANDROID
    photoList_->setMinimumHeight(140);
    photoList_->setMaximumHeight(220);
#endif
    contentLayout->addWidget(photoList_, 1);

    auto *btnRow = new QHBoxLayout;
    addPhotosBtn_ = new QPushButton(tr("Add Photos…"), contentHost);
    removeBtn_    = new QPushButton(tr("Remove"), contentHost);
    clearBtn_     = new QPushButton(tr("Clear All"), contentHost);
    removeBtn_->setEnabled(false);
#ifdef Q_OS_ANDROID
    // Larger touch targets for finger-friendly interaction.
    const int kTouchH = 48;
    for (QPushButton *b : {addPhotosBtn_, removeBtn_, clearBtn_})
        b->setMinimumHeight(kTouchH);
#endif
    btnRow->addWidget(addPhotosBtn_);
    btnRow->addWidget(removeBtn_);
    btnRow->addWidget(clearBtn_);
    contentLayout->addLayout(btnRow);

    // ── Advanced options ──────────────────────────────────────────────────────
    auto *advBox = new QGroupBox(tr("Advanced options"), contentHost);
    auto *advLayout = new QFormLayout(advBox);
    advLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    fovSpin_ = new QDoubleSpinBox(advBox);
    fovSpin_->setRange(30.0, 150.0);
    fovSpin_->setSingleStep(1.0);
    fovSpin_->setValue(75.0);
    fovSpin_->setSuffix(tr("°"));
    fovSpin_->setToolTip(tr(
        "Camera horizontal field-of-view. 75° suits most phone cameras. "
        "Bundle adjustment refines this automatically — leave at default unless "
        "you know your camera's exact FOV."));
    advLayout->addRow(tr("Camera FOV (initial):"), fovSpin_);

    denseMvsCheck_ = new QCheckBox(tr("Dense depth pass — adds 5–30× more surface points"), advBox);
#ifdef Q_OS_ANDROID
    denseMvsCheck_->setChecked(false);  // too slow on-device; user can opt in
    denseMvsCheck_->setToolTip(tr(
        "Run stereo disparity on all matched image pairs after SfM. "
        "Produces a much denser point cloud but takes significantly longer "
        "on mobile hardware. Recommended to leave off for on-device scans."));
#else
    denseMvsCheck_->setChecked(true);
    denseMvsCheck_->setToolTip(tr(
        "Run stereo disparity on all matched image pairs after SfM. "
        "Produces a much denser point cloud. Disable to speed up reconstruction."));
#endif
    advLayout->addRow(denseMvsCheck_);

    isoSplatCheck_ = new QCheckBox(tr("Iso-Splat Fusion \u2014 sparse TSDF + Gaussian splats (experimental)"), advBox);
    isoSplatCheck_->setChecked(false);
    isoSplatCheck_->setToolTip(tr(
        "Use Iso-Splat Fusion instead of dense TSDF. Produces per-vertex colour "
        "from Gaussian splats anchored to the SDF surface. Experimental."));
    advLayout->addRow(isoSplatCheck_);
    contentLayout->addWidget(advBox);

    // ── Availability notice ───────────────────────────────────────────────────
#ifdef Q_OS_ANDROID
    const QString notice = laserapp::isPhotogrammetryAvailable()
        ? tr("✓ On-device SfM enabled — runs fully offline, no PC required.")
        : tr("⚠ OpenCV not compiled in — on-device SfM unavailable.");
#else
    const QString notice = laserapp::isPhotogrammetryAvailable()
        ? tr("✓ Full SfM + bundle adjustment enabled.")
        : tr("⚠ OpenCV not found — single-image AI depth will be used. "
             "Rebuild with OpenCV for multi-photo SfM.");
#endif
    auto *noticeLabel = new QLabel(notice, contentHost);
    noticeLabel->setWordWrap(true);
    contentLayout->addWidget(noticeLabel);

    // ── Progress ──────────────────────────────────────────────────────────────
    progressBar_ = new QProgressBar(contentHost);
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressBar_->setVisible(false);
    contentLayout->addWidget(progressBar_);

    statusLabel_ = new QLabel(contentHost);
    statusLabel_->setWordWrap(true);
    contentLayout->addWidget(statusLabel_);

    // ── Reconstruct button + dialog buttons ───────────────────────────────────
    reconstructBtn_ = new QPushButton(tr("🔺 Reconstruct 3D Mesh"), contentHost);
    reconstructBtn_->setEnabled(false);
#ifdef Q_OS_ANDROID
    reconstructBtn_->setMinimumHeight(52);
#endif
    contentLayout->addWidget(reconstructBtn_);

    cancelReconBtn_ = new QPushButton(tr("⏹ Cancel Reconstruction"), contentHost);
    cancelReconBtn_->setVisible(false);
    contentLayout->addWidget(cancelReconBtn_);

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, contentHost);
    buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    contentLayout->addWidget(buttonBox_);

    // ── Connections ───────────────────────────────────────────────────────────
    connect(addPhotosBtn_,   &QPushButton::clicked, this, &PhotoScanDialog::onAddPhotos);
    connect(removeBtn_,      &QPushButton::clicked, this, &PhotoScanDialog::onRemoveSelected);
    connect(clearBtn_,       &QPushButton::clicked, this, &PhotoScanDialog::onClearPhotos);
    connect(reconstructBtn_, &QPushButton::clicked, this, &PhotoScanDialog::onReconstruct);
    connect(cancelReconBtn_, &QPushButton::clicked, this, [this]() {
        cancelRequested_->store(true, std::memory_order_release);
        cancelReconBtn_->setEnabled(false);
        statusLabel_->setText(tr("Cancelling…"));
    });
    connect(photoList_, &QListWidget::itemSelectionChanged,
            this, &PhotoScanDialog::onListSelectionChanged);
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);

#ifdef Q_OS_ANDROID
    refreshSensorGuidance();
#endif
}

void PhotoScanDialog::onAddPhotos()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this,
        tr("Select Photos"),
        QString(),
        tr("Images (*.jpg *.jpeg *.png *.webp *.bmp *.tif *.tiff);;All Files (*)"));

    for (const auto &f : files) {
        // Avoid duplicates
        bool dup = false;
        for (int i = 0; i < photoList_->count(); ++i)
            if (photoList_->item(i)->data(kPhotoPathRole).toString() == f) { dup = true; break; }
        if (dup) continue;
        auto *item = new QListWidgetItem(QFileInfo(f).fileName(), photoList_);
        item->setToolTip(f);
        item->setData(kPhotoPathRole, f);
#ifdef Q_OS_ANDROID
        float pitchDeg = 0.0f;
        float rollDeg = 0.0f;
        float yawDeg = 0.0f;
        if (laserapp::AndroidOrientationBridge::latestDegrees(pitchDeg, rollDeg, yawDeg)) {
            QVariantMap imu;
            imu.insert(QStringLiteral("pitchDeg"), pitchDeg);
            imu.insert(QStringLiteral("rollDeg"), rollDeg);
            imu.insert(QStringLiteral("yawDeg"), yawDeg);
            imu.insert(QStringLiteral("confidence"), 0.85);
            item->setData(kPhotoImuRole, imu);
        }
#endif
        const QPixmap thumb = loadThumbnail(f);
        if (!thumb.isNull()) item->setIcon(QIcon(thumb));
    }
    reconstructBtn_->setEnabled(photoList_->count() > 0);
}

// static
QPixmap PhotoScanDialog::loadThumbnail(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);   // respect EXIF orientation
    const QSize full = reader.size();
    if (full.isValid() && (full.width() > 320 || full.height() > 240))
        reader.setScaledSize(full.scaled(320, 240, Qt::KeepAspectRatio));
    const QImage img = reader.read();
    if (img.isNull()) return {};
    return QPixmap::fromImage(
        img.scaled(80, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void PhotoScanDialog::onRemoveSelected()
{
    // Remove in reverse-index order to avoid index shifting.
    const QList<QListWidgetItem *> sel = photoList_->selectedItems();
    for (QListWidgetItem *item : sel)
        delete photoList_->takeItem(photoList_->row(item));
    reconstructBtn_->setEnabled(photoList_->count() > 0);
    onListSelectionChanged();
}

void PhotoScanDialog::onListSelectionChanged()
{
    const bool hasSel = !photoList_->selectedItems().isEmpty();
    removeBtn_->setEnabled(hasSel);
}

void PhotoScanDialog::onClearPhotos()
{
    photoList_->clear();
    reconstructBtn_->setEnabled(false);
    buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    statusLabel_->clear();
    onListSelectionChanged();
}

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
            md.rollDeg = float(imu.value(QStringLiteral("rollDeg")).toDouble());
            md.yawDeg = float(imu.value(QStringLiteral("yawDeg")).toDouble());
            md.orientationConfidence = float(imu.value(QStringLiteral("confidence"), 0.0).toDouble());
        }
        shotMetadata.append(md);
    }

    cancelRequested_->store(false, std::memory_order_release);

    // Build params from UI controls.
    // On Android start from the conservative mobile preset (lower resolution,
    // no dense MVS) and then apply the FOV the user has selected.
#ifdef Q_OS_ANDROID
    laserapp::PhotogrammetryParams params = laserapp::PhotogrammetryParams::mobilePreset();
#else
    laserapp::PhotogrammetryParams params;
#endif
    params.depthFovDeg    = float(fovSpin_->value());
    params.enableDenseMVS = denseMvsCheck_->isChecked();
    if (isoSplatCheck_)
        params.enableIsoSplatFusion = isoSplatCheck_->isChecked();

    // Progress callback — guards against use-after-free if the dialog is closed
    // while the worker is running by checking the QPointer before dispatching.
    QPointer<PhotoScanDialog> self = this;
    auto progressFn = [self](const laserapp::PhotogrammetryProgress &p) {
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, p]() {
            if (!self) return;
            self->progressBar_->setValue(p.totalSteps > 0
                                         ? int(p.step * 100 / p.totalSteps)
                                         : 0);
            self->statusLabel_->setText(p.message);
        }, Qt::QueuedConnection);
    };

    setRunning(true);

    // Share cancel ownership with the worker via QSharedPointer so the atomic
    // remains valid even if the dialog is destroyed before the worker finishes.
    QSharedPointer<std::atomic<bool>> cancelPtr = cancelRequested_;
    auto future = QtConcurrent::run([paths, params, progressFn, cancelPtr, shotMetadata]() -> ReconResult {
        laserapp::PhotogrammetryProgressFn checkedProgress =
            [&progressFn, &cancelPtr](const laserapp::PhotogrammetryProgress &p) {
                if (cancelPtr->load(std::memory_order_acquire)) return;
                progressFn(p);
            };
        ReconResult r;
        r.mesh = laserapp::runPhotogrammetry(paths, params, &shotMetadata, checkedProgress, &r.error);
        return r;
    });
    watcher_.setFuture(future);
}

void PhotoScanDialog::onReconstructFinished()
{
    setRunning(false);

    // User hit "Cancel Reconstruction" — discard the result silently.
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
    const QString msg = r.mesh.isValid()
        ? tr("Done — %n triangle(s).", nullptr, r.mesh.triangleCount())
        : tr("Reconstruction produced no geometry.");
    statusLabel_->setText(msg);
    progressBar_->setValue(100);

    buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(r.mesh.isValid());
}

void PhotoScanDialog::setRunning(bool running)
{
    addPhotosBtn_   ->setEnabled(!running);
    removeBtn_      ->setEnabled(!running && !photoList_->selectedItems().isEmpty());
    clearBtn_       ->setEnabled(!running);
    reconstructBtn_ ->setVisible(!running);
    reconstructBtn_ ->setEnabled(!running && photoList_->count() > 0);
    cancelReconBtn_ ->setVisible(running);
    cancelReconBtn_ ->setEnabled(running);
    progressBar_    ->setVisible(running);
    if (running) {
        progressBar_->setValue(0);
        statusLabel_->setText(tr("Reconstructing…"));
        buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
}

#ifdef Q_OS_ANDROID
void PhotoScanDialog::setSensorGuidanceEnabled(bool enabled)
{
    if (!sensorTimer_) return;

    if (enabled) {
        if (!laserapp::AndroidOrientationBridge::start()) {
            if (sensorGuideLabel_) {
                sensorGuideLabel_->setText(
                    tr("Orientation sensor unavailable on this device."));
            }
            sensorTimer_->stop();
            return;
        }
        sensorTimer_->start();
        return;
    }

    sensorTimer_->stop();
    laserapp::AndroidOrientationBridge::stop();
}

void PhotoScanDialog::refreshSensorGuidance()
{
    if (!sensorGuideLabel_) return;
    if (!sensorGuideCheck_ || !sensorGuideCheck_->isChecked()) {
        sensorGuideLabel_->setText(tr("Sensor guidance disabled."));
        return;
    }

    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
    float yawDeg = 0.0f;
    if (!laserapp::AndroidOrientationBridge::latestDegrees(pitchDeg, rollDeg, yawDeg)) {
        sensorGuideLabel_->setText(tr("Waiting for orientation data..."));
        return;
    }

    const float targetPitch = (pitchDeg < -12.0f) ? -25.0f : (pitchDeg > 12.0f ? 25.0f : 0.0f);
    const QString ring = (targetPitch < -0.5f)
        ? tr("low ring")
        : (targetPitch > 0.5f ? tr("high ring") : tr("middle ring"));

    const float rollPenalty = qMin(45.0f, qAbs(rollDeg) * 2.4f);
    const float pitchPenalty = qMin(35.0f, qAbs(pitchDeg - targetPitch) * 1.5f);
    const int stability = qBound(0, int(100.0f - rollPenalty - pitchPenalty), 100);

    sensorGuideLabel_->setText(
        tr("Pitch %1 deg, Roll %2 deg, Yaw %3 deg\n"
           "Best match now: %4. Stability score: %5/100")
            .arg(QString::number(pitchDeg, 'f', 1))
            .arg(QString::number(rollDeg, 'f', 1))
            .arg(QString::number(yawDeg, 'f', 1))
            .arg(ring)
            .arg(stability));
}
#endif
