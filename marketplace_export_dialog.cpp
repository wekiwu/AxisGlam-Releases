// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "marketplace_export_dialog.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

// ============================================================================
//  MarketplaceExportWorker
// ============================================================================

MarketplaceExportWorker::MarketplaceExportWorker(QObject *parent)
    : QObject(parent) {}

void MarketplaceExportWorker::runFromSpec(const QString &specPath, const QString &outDir) {
    QFile f(specPath);
    if (!f.open(QIODevice::ReadOnly)) {
        laserapp::marketplace::ExportResult r;
        r.success = false;
        r.error = QStringLiteral("Cannot open spec file: %1").arg(specPath);
        emit logLine(r.error);
        emit finished(r);
        return;
    }
    QJsonParseError pe;
    const auto jdoc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!jdoc.isObject()) {
        laserapp::marketplace::ExportResult r;
        r.success = false;
        r.error = QStringLiteral("JSON parse error: %1").arg(pe.errorString());
        emit logLine(r.error);
        emit finished(r);
        return;
    }
    emit logLine(QStringLiteral("Loaded spec: %1").arg(QFileInfo(specPath).fileName()));
    const auto result = laserapp::marketplace::exportListingAssets(jdoc.object(), outDir);
    emit logLine(result.success
                     ? QStringLiteral("Generator export succeeded.")
                     : QStringLiteral("Generator export failed: %1").arg(result.error));
    emit finished(result);
}

void MarketplaceExportWorker::runFromDocument(laserapp::SvgDocument doc,
                                               const QString &title,
                                               const QString &subtitle,
                                               const QString &outDir) {
    emit logLine(QStringLiteral("Rendering current document: %1").arg(title));
    const auto result = laserapp::marketplace::exportListingFromDocument(
        std::move(doc), title, subtitle, outDir);
    emit logLine(result.success
                     ? QStringLiteral("Export succeeded.")
                     : QStringLiteral("Export failed: %1").arg(result.error));
    emit finished(result);
}

// ============================================================================
//  MarketplaceExportDialog
// ============================================================================

MarketplaceExportDialog::MarketplaceExportDialog(
    const std::optional<laserapp::SvgDocument> &doc,
    QWidget *parent)
    : QDialog(parent)
    , doc_(doc) {
    setWindowTitle(QStringLiteral("Export Listing Pack"));
    setMinimumWidth(660);
    setModal(true);

    worker_ = new MarketplaceExportWorker;
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(worker_, &MarketplaceExportWorker::logLine,
            this,   &MarketplaceExportDialog::onWorkerLog,
            Qt::QueuedConnection);
    connect(worker_, &MarketplaceExportWorker::finished,
            this,   &MarketplaceExportDialog::onWorkerFinished,
            Qt::QueuedConnection);
    workerThread_.start();

    buildUi();
    onSourceChanged();
}

MarketplaceExportDialog::~MarketplaceExportDialog() {
    workerThread_.quit();
    workerThread_.wait();
}

void MarketplaceExportDialog::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);

    // ── Source ────────────────────────────────────────────────────────────
    auto *sourceBox = new QGroupBox(QStringLiteral("Source"), this);
    auto *sourceLayout = new QVBoxLayout(sourceBox);
    fromDocRadio_  = new QRadioButton(QStringLiteral("Use current document"), sourceBox);
    fromSpecRadio_ = new QRadioButton(QStringLiteral("From listing spec file (JSON)"), sourceBox);
    fromDocRadio_->setChecked(doc_.has_value());
    fromSpecRadio_->setChecked(!doc_.has_value());
    connect(fromDocRadio_, &QRadioButton::toggled,
            this, &MarketplaceExportDialog::onSourceChanged);
    sourceLayout->addWidget(fromDocRadio_);
    sourceLayout->addWidget(fromSpecRadio_);

    specRow_ = new QWidget(sourceBox);
    auto *specRowLayout = new QHBoxLayout(specRow_);
    specRowLayout->setContentsMargins(20, 0, 0, 0);
    specEdit_ = new QLineEdit(specRow_);
    specEdit_->setPlaceholderText(QStringLiteral("Path to listing_spec.json or catalog.example.json…"));
    auto *specBrowse = new QPushButton(QStringLiteral("Browse…"), specRow_);
    connect(specBrowse, &QPushButton::clicked, this, &MarketplaceExportDialog::onBrowseSpec);
    specRowLayout->addWidget(specEdit_);
    specRowLayout->addWidget(specBrowse);
    sourceLayout->addWidget(specRow_);
    root->addWidget(sourceBox);

    // ── Listing Details (shown when using current document) ──────────────
    docDetailsBox_ = new QGroupBox(QStringLiteral("Listing Details"), this);
    auto *detailsLayout = new QVBoxLayout(docDetailsBox_);

    auto *titleRow = new QHBoxLayout;
    auto *titleLabel = new QLabel(QStringLiteral("Title:"), docDetailsBox_);
    titleLabel->setFixedWidth(70);
    titleEdit_ = new QLineEdit(docDetailsBox_);
    titleEdit_->setPlaceholderText(QStringLiteral("e.g. Custom Map Sign — Austin TX"));
    titleRow->addWidget(titleLabel);
    titleRow->addWidget(titleEdit_);

    auto *subtitleRow = new QHBoxLayout;
    auto *subtitleLabel = new QLabel(QStringLiteral("Subtitle:"), docDetailsBox_);
    subtitleLabel->setFixedWidth(70);
    subtitleEdit_ = new QLineEdit(docDetailsBox_);
    subtitleEdit_->setPlaceholderText(QStringLiteral("e.g. Personalised Laser Cut Wood Sign"));
    subtitleRow->addWidget(subtitleLabel);
    subtitleRow->addWidget(subtitleEdit_);

    detailsLayout->addLayout(titleRow);
    detailsLayout->addLayout(subtitleRow);
    root->addWidget(docDetailsBox_);

    // ── Output Folder ────────────────────────────────────────────────────
    auto *outBox = new QGroupBox(QStringLiteral("Output Folder"), this);
    auto *outLayout = new QHBoxLayout(outBox);
    outDirEdit_ = new QLineEdit(outBox);
    outDirEdit_->setPlaceholderText(QStringLiteral("Choose an empty folder for the generated listing assets…"));
    auto *outBrowse = new QPushButton(QStringLiteral("Browse…"), outBox);
    connect(outBrowse, &QPushButton::clicked, this, &MarketplaceExportDialog::onBrowseOut);
    {
        QSettings s;
        const QString last = s.value(QStringLiteral("MarketplaceExport/lastOutDir")).toString();
        if (!last.isEmpty()) outDirEdit_->setText(last);
    }
    outLayout->addWidget(outDirEdit_);
    outLayout->addWidget(outBrowse);
    root->addWidget(outBox);

    // ── Buttons ──────────────────────────────────────────────────────────
    auto *btnRow = new QHBoxLayout;
    exportButton_ = new QPushButton(QStringLiteral("Export Listing Pack"), this);
    exportButton_->setDefault(true);
    connect(exportButton_, &QPushButton::clicked, this, &MarketplaceExportDialog::onExport);
    closeButton_ = new QPushButton(QStringLiteral("Close"), this);
    connect(closeButton_, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addStretch();
    btnRow->addWidget(exportButton_);
    btnRow->addWidget(closeButton_);
    root->addLayout(btnRow);

    // ── Progress ─────────────────────────────────────────────────────────
    progressBar_ = new QProgressBar(this);
    progressBar_->setRange(0, 0); // indeterminate spinner
    progressBar_->setVisible(false);
    root->addWidget(progressBar_);

    // ── Log ──────────────────────────────────────────────────────────────
    logEdit_ = new QTextEdit(this);
    logEdit_->setReadOnly(true);
    logEdit_->setMinimumHeight(150);
    logEdit_->setMaximumHeight(220);
    logEdit_->setPlaceholderText(QStringLiteral("Export progress will appear here…"));
    root->addWidget(logEdit_);

    // ── Result summary ───────────────────────────────────────────────────
    resultLabel_ = new QLabel(this);
    resultLabel_->setWordWrap(true);
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    openFolderButton_ = new QPushButton(QStringLiteral("Open Output Folder"), this);
    openFolderButton_->setVisible(false);
    connect(openFolderButton_, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(lastOutputDir_));
    });
    root->addWidget(openFolderButton_);
}

void MarketplaceExportDialog::onSourceChanged() {
    const bool useDoc = fromDocRadio_->isChecked();
    docDetailsBox_->setVisible(useDoc);
    specRow_->setVisible(!useDoc);
    adjustSize();
}

void MarketplaceExportDialog::onBrowseSpec() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Open Listing Spec"),
        QString(),
        QStringLiteral("JSON Files (*.json);;All Files (*)"));
    if (!path.isEmpty())
        specEdit_->setText(path);
}

void MarketplaceExportDialog::onBrowseOut() {
    const QString current = outDirEdit_->text().trimmed();
    const QString path = QFileDialog::getExistingDirectory(
        this,
        QStringLiteral("Select Output Folder"),
        current.isEmpty() ? QDir::homePath() : current);
    if (!path.isEmpty())
        outDirEdit_->setText(path);
}

void MarketplaceExportDialog::onExport() {
    const QString outDir = outDirEdit_->text().trimmed();
    if (outDir.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("Please choose an output folder first."));
        return;
    }

    logEdit_->clear();
    resultLabel_->setVisible(false);
    openFolderButton_->setVisible(false);
    lastOutputDir_ = outDir;
    setExporting(true);

    QSettings s;
    s.setValue(QStringLiteral("MarketplaceExport/lastOutDir"), outDir);

    if (fromDocRadio_->isChecked()) {
        if (!doc_.has_value()) {
            logEdit_->append(QStringLiteral("No document is open — please open or create a file first."));
            setExporting(false);
            return;
        }
        const QString title    = titleEdit_->text().trimmed().isEmpty()
                                     ? QStringLiteral("Untitled Design")
                                     : titleEdit_->text().trimmed();
        const QString subtitle = subtitleEdit_->text().trimmed();
        // Capture by value for cross-thread safety.
        laserapp::SvgDocument docCopy = *doc_;
        QMetaObject::invokeMethod(worker_,
            [worker = worker_, d = std::move(docCopy), title, subtitle, outDir]() mutable {
                worker->runFromDocument(std::move(d), title, subtitle, outDir);
            },
            Qt::QueuedConnection);
    } else {
        const QString specPath = specEdit_->text().trimmed();
        if (specPath.isEmpty()) {
            QMessageBox::warning(this, windowTitle(),
                                 QStringLiteral("Please choose a listing spec JSON file."));
            setExporting(false);
            return;
        }
        QMetaObject::invokeMethod(worker_,
            [worker = worker_, specPath, outDir]() {
                worker->runFromSpec(specPath, outDir);
            },
            Qt::QueuedConnection);
    }
}

void MarketplaceExportDialog::setExporting(bool exporting) {
    exportButton_->setEnabled(!exporting);
    fromDocRadio_->setEnabled(!exporting);
    fromSpecRadio_->setEnabled(!exporting);
    progressBar_->setVisible(exporting);
}

void MarketplaceExportDialog::onWorkerLog(const QString &line) {
    logEdit_->append(line);
}

void MarketplaceExportDialog::onWorkerFinished(const laserapp::marketplace::ExportResult &result) {
    setExporting(false);

    if (result.success) {
        const int totalFiles  = result.galleryImages.size()
                              + result.preview3dImages.size()
                              + result.digitalFiles.size()
                              + result.instructionPreviewImages.size();
        resultLabel_->setText(
            QStringLiteral("<b>Done!</b> %1 gallery images, %2 mockup(s), "
                           "%3 download(s), %4 instruction preview(s).<br>"
                           "Output: <code>%5</code>")
                .arg(result.galleryImages.size())
                .arg(result.preview3dImages.size())
                .arg(result.digitalFiles.size())
                .arg(result.instructionPreviewImages.size())
                .arg(lastOutputDir_.toHtmlEscaped()));
        resultLabel_->setVisible(true);
        openFolderButton_->setVisible(true);
        logEdit_->append(QStringLiteral("--- Done: %1 file(s) generated ---").arg(totalFiles));
    } else {
        logEdit_->append(
            QStringLiteral("--- Export FAILED: %1 ---").arg(result.error));
    }
}
