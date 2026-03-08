#include "pch.h"
#include "photo_scan_dialog.h"
#include <QFuture>
#include <QFutureWatcher>
#include <QProgressBar>
#include <QVector3D>
#include <QtConcurrent/QtConcurrentRun>

PhotoScanDialog::PhotoScanDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Photo Scan to 3D Mesh"));
    setMinimumSize(480, 360);
    buildUi();

    connect(&watcher_, &QFutureWatcher<ReconResult>::finished,
            this, &PhotoScanDialog::onReconstructFinished);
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

    // ── Photo list ────────────────────────────────────────────────────────────
    mainLayout->addWidget(new QLabel(tr("Photos (add in order of capture):")));
    photoList_ = new QListWidget(this);
    photoList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mainLayout->addWidget(photoList_, 1);

    auto *btnRow = new QHBoxLayout;
    addPhotosBtn_ = new QPushButton(tr("Add Photos…"), this);
    removeBtn_    = new QPushButton(tr("Remove Selected"), this);
    clearBtn_     = new QPushButton(tr("Clear All"), this);
    moveUpBtn_    = new QPushButton(tr("▲ Up"), this);
    moveDownBtn_  = new QPushButton(tr("▼ Down"), this);
    removeBtn_  ->setEnabled(false);
    moveUpBtn_  ->setEnabled(false);
    moveDownBtn_->setEnabled(false);
    btnRow->addWidget(addPhotosBtn_);
    btnRow->addWidget(removeBtn_);
    btnRow->addWidget(clearBtn_);
    btnRow->addStretch();
    btnRow->addWidget(moveUpBtn_);
    btnRow->addWidget(moveDownBtn_);
    mainLayout->addLayout(btnRow);

    // ── Availability notice ───────────────────────────────────────────────────
    QString notice;
    if (laserapp::isPhotogrammetryAvailable())
        notice = tr("✓ Full SfM enabled (OpenCV detected).");
    else
        notice = tr("⚠ OpenCV not found — single-image AI depth will be used for the first photo. "
                    "For best results, install OpenCV and rebuild.");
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
    reconstructBtn_ = new QPushButton(tr("Reconstruct 3D Mesh"), this);
    reconstructBtn_->setEnabled(false);
    mainLayout->addWidget(reconstructBtn_);

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    mainLayout->addWidget(buttonBox_);

    // ── Connections ───────────────────────────────────────────────────────────
    connect(addPhotosBtn_,  &QPushButton::clicked,  this, &PhotoScanDialog::onAddPhotos);
    connect(removeBtn_,      &QPushButton::clicked,  this, &PhotoScanDialog::onRemoveSelected);
    connect(clearBtn_,       &QPushButton::clicked,  this, &PhotoScanDialog::onClearPhotos);
    connect(moveUpBtn_,      &QPushButton::clicked,  this, &PhotoScanDialog::onMoveUp);
    connect(moveDownBtn_,    &QPushButton::clicked,  this, &PhotoScanDialog::onMoveDown);
    connect(reconstructBtn_, &QPushButton::clicked,  this, &PhotoScanDialog::onReconstruct);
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
    }
    reconstructBtn_->setEnabled(photoList_->count() > 0);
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
    removeBtn_  ->setEnabled(hasSel);
    moveUpBtn_  ->setEnabled(hasSel && row > 0);
    moveDownBtn_->setEnabled(hasSel && row >= 0 && row < count - 1);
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
    const laserapp::PhotogrammetryParams params;   // defaults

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
    moveUpBtn_     ->setEnabled(!running && photoList_->currentRow() > 0);
    moveDownBtn_   ->setEnabled(!running && photoList_->currentRow() >= 0
                                && photoList_->currentRow() < photoList_->count() - 1);
    reconstructBtn_->setEnabled(!running && photoList_->count() > 0);
    progressBar_   ->setVisible(running);
    if (running) {
        progressBar_->setValue(0);
        statusLabel_->setText(tr("Reconstructing…"));
        buttonBox_->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
}
