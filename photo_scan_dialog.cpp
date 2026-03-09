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

PhotoScanDialog::PhotoScanDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Photo Scan to 3D Mesh"));
    setMinimumSize(540, 520);
    buildUi();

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
    // Signal the worker to stop at its next check-point, then wait.
    cancelRequested_.store(true, std::memory_order_release);
    if (watcher_.isRunning())
        watcher_.waitForFinished();
}

void PhotoScanDialog::buildUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(6);

    // ── Shooting tips ─────────────────────────────────────────────────────────
    auto *tipsFrame = new QFrame(this);
    tipsFrame->setFrameShape(QFrame::StyledPanel);
    auto *tipsRow = new QHBoxLayout(tipsFrame);
    tipsRow->setContentsMargins(8, 8, 8, 8);
    auto *tipsIcon = new QLabel(QStringLiteral("💡"), tipsFrame);
    tipsIcon->setStyleSheet(QStringLiteral("font-size:16px;"));
    auto *tipsText = new QLabel(
        tr("Walk fully around the object taking <b>10–30 overlapping photos</b> "
           "(≥50% overlap per shot). Avoid reflective, transparent, or textureless "
           "surfaces. File order doesn't matter — the best starting pair is "
           "selected automatically."), tipsFrame);
    tipsText->setWordWrap(true);
    tipsRow->addWidget(tipsIcon, 0, Qt::AlignTop);
    tipsRow->addWidget(tipsText, 1);
    mainLayout->addWidget(tipsFrame);

    // ── Object name ───────────────────────────────────────────────────────────
    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(tr("Object name:"), this));
    objectNameEdit_ = new QLineEdit(this);
    objectNameEdit_->setPlaceholderText(tr("Photo Scan"));
    nameRow->addWidget(objectNameEdit_, 1);
    mainLayout->addLayout(nameRow);

    // ── Photo list ────────────────────────────────────────────────────────────
    mainLayout->addWidget(new QLabel(tr("Photos:"), this));
    photoList_ = new QListWidget(this);
    photoList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    photoList_->setIconSize(QSize(80, 60));
    mainLayout->addWidget(photoList_, 1);

    auto *btnRow = new QHBoxLayout;
    addPhotosBtn_ = new QPushButton(tr("Add Photos…"), this);
    removeBtn_    = new QPushButton(tr("Remove"), this);
    clearBtn_     = new QPushButton(tr("Clear All"), this);
#ifndef Q_OS_ANDROID
    // ▲▼ ordering buttons: not shown on Android — file order is always ignored
    // by the all-pairs matcher, and the buttons are fiddly on a touch screen.
    moveUpBtn_   = new QPushButton(tr("▲"), this);
    moveDownBtn_ = new QPushButton(tr("▼"), this);
    moveUpBtn_  ->setEnabled(false);
    moveDownBtn_->setEnabled(false);
    moveUpBtn_  ->setFixedWidth(30);
    moveDownBtn_->setFixedWidth(30);
#endif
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
#ifndef Q_OS_ANDROID
    btnRow->addStretch();
    btnRow->addWidget(moveUpBtn_);
    btnRow->addWidget(moveDownBtn_);
#endif
    mainLayout->addLayout(btnRow);

    // ── Advanced options ──────────────────────────────────────────────────────
    auto *advBox = new QGroupBox(tr("Advanced options"), this);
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
    mainLayout->addWidget(advBox);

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
    auto *noticeLabel = new QLabel(notice, this);
    noticeLabel->setWordWrap(true);
    mainLayout->addWidget(noticeLabel);

    // ── Progress ──────────────────────────────────────────────────────────────
    progressBar_ = new QProgressBar(this);
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressBar_->setVisible(false);
    mainLayout->addWidget(progressBar_);

    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    mainLayout->addWidget(statusLabel_);

    // ── Reconstruct button + dialog buttons ───────────────────────────────────
    reconstructBtn_ = new QPushButton(tr("🔺 Reconstruct 3D Mesh"), this);
    reconstructBtn_->setEnabled(false);
#ifdef Q_OS_ANDROID
    reconstructBtn_->setMinimumHeight(52);
#endif
    mainLayout->addWidget(reconstructBtn_);

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    mainLayout->addWidget(buttonBox_);

    // ── Connections ───────────────────────────────────────────────────────────
    connect(addPhotosBtn_,   &QPushButton::clicked, this, &PhotoScanDialog::onAddPhotos);
    connect(removeBtn_,      &QPushButton::clicked, this, &PhotoScanDialog::onRemoveSelected);
    connect(clearBtn_,       &QPushButton::clicked, this, &PhotoScanDialog::onClearPhotos);
#ifndef Q_OS_ANDROID
    connect(moveUpBtn_,      &QPushButton::clicked, this, &PhotoScanDialog::onMoveUp);
    connect(moveDownBtn_,    &QPushButton::clicked, this, &PhotoScanDialog::onMoveDown);
#endif
    connect(reconstructBtn_, &QPushButton::clicked, this, &PhotoScanDialog::onReconstruct);
    connect(photoList_, &QListWidget::itemSelectionChanged,
            this, &PhotoScanDialog::onListSelectionChanged);
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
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
            if (photoList_->item(i)->data(Qt::UserRole).toString() == f) { dup = true; break; }
        if (dup) continue;
        auto *item = new QListWidgetItem(QFileInfo(f).fileName(), photoList_);
        item->setToolTip(f);
        item->setData(Qt::UserRole, f);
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

void PhotoScanDialog::onMoveUp()
{
    const int row = photoList_->currentRow();
    if (row < 1) return;
    QListWidgetItem *item = photoList_->takeItem(row);
    photoList_->insertItem(row - 1, item);
    photoList_->setCurrentItem(item);
}

void PhotoScanDialog::onMoveDown()
{
    const int row = photoList_->currentRow();
    if (row < 0 || row >= photoList_->count() - 1) return;
    QListWidgetItem *item = photoList_->takeItem(row);
    photoList_->insertItem(row + 1, item);
    photoList_->setCurrentItem(item);
}

void PhotoScanDialog::onListSelectionChanged()
{
    const bool hasSel     = !photoList_->selectedItems().isEmpty();
    const int  row        = photoList_->currentRow();
    const int  count      = photoList_->count();
    removeBtn_->setEnabled(hasSel);
#ifndef Q_OS_ANDROID
    moveUpBtn_  ->setEnabled(hasSel && row > 0);
    moveDownBtn_->setEnabled(hasSel && row >= 0 && row < count - 1);
#else
    (void)row; (void)count;
#endif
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
    paths.reserve(photoList_->count());
    for (int i = 0; i < photoList_->count(); ++i)
        paths.append(photoList_->item(i)->data(Qt::UserRole).toString());

    cancelRequested_.store(false, std::memory_order_release);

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

    // Progress callback — marshals updates to the main thread via invokeMethod.
    auto progressFn = [this](const laserapp::PhotogrammetryProgress &p) {
        QMetaObject::invokeMethod(this, [this, p]() {
            progressBar_->setValue(p.totalSteps > 0
                                   ? int(p.step * 100 / p.totalSteps)
                                   : 0);
            statusLabel_->setText(p.message);
        }, Qt::QueuedConnection);
    };

    setRunning(true);

    // Pass a raw pointer to cancelRequested_; the lambda holds a pointer (safe:
    // the dialog's destructor calls waitForFinished() after setting the flag).
    const std::atomic<bool> *cancelPtr = &cancelRequested_;
    auto future = QtConcurrent::run([paths, params, progressFn, cancelPtr]() -> ReconResult {
        // Wrap progress so we can bail out early if cancelled.
        laserapp::PhotogrammetryProgressFn checkedProgress =
            [&progressFn, cancelPtr](const laserapp::PhotogrammetryProgress &p) {
                if (cancelPtr->load(std::memory_order_acquire)) return;
                progressFn(p);
            };
        ReconResult r;
        r.mesh = laserapp::runPhotogrammetry(paths, params, checkedProgress, &r.error);
        return r;
    });
    watcher_.setFuture(future);
}

void PhotoScanDialog::onReconstructFinished()
{
    setRunning(false);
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
    addPhotosBtn_  ->setEnabled(!running);
    removeBtn_     ->setEnabled(!running && !photoList_->selectedItems().isEmpty());
    clearBtn_      ->setEnabled(!running);
#ifndef Q_OS_ANDROID
    moveUpBtn_     ->setEnabled(!running && photoList_->currentRow() > 0);
    moveDownBtn_   ->setEnabled(!running && photoList_->currentRow() >= 0
                                && photoList_->currentRow() < photoList_->count() - 1);
#endif
    reconstructBtn_->setEnabled(!running && photoList_->count() > 0);
    progressBar_   ->setVisible(running);
    if (running) {
        progressBar_->setValue(0);
        statusLabel_->setText(tr("Reconstructing…"));
        buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
}
