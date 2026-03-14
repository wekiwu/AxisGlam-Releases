// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "marketplace_asset_exporter.h"
#include "svg_structured.h"

#include <QDialog>
#include <QThread>
#include <optional>

class QGroupBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QTextEdit;

// ---------------------------------------------------------------------------
//  Worker — runs the export on a dedicated thread so the main UI stays live.
// ---------------------------------------------------------------------------
class MarketplaceExportWorker : public QObject {
    Q_OBJECT
public:
    explicit MarketplaceExportWorker(QObject *parent = nullptr);

    // Called via QMetaObject::invokeMethod(worker_, lambda, Qt::QueuedConnection)
    // from the dialog — direct member calls are fine because the thread owns this object.
    void runFromSpec(const QString &specPath, const QString &outDir);
    void runFromDocument(laserapp::SvgDocument doc,
                         const QString &title,
                         const QString &subtitle,
                         const QString &outDir);

signals:
    void logLine(const QString &line);
    void finished(const laserapp::marketplace::ExportResult &result);
};

// ---------------------------------------------------------------------------
//  MarketplaceExportDialog
// ---------------------------------------------------------------------------
class MarketplaceExportDialog : public QDialog {
    Q_OBJECT
public:
    /// Pass the current document (or std::nullopt when no document is open).
    explicit MarketplaceExportDialog(const std::optional<laserapp::SvgDocument> &doc,
                                     QWidget *parent = nullptr);
    ~MarketplaceExportDialog() override;

private slots:
    void onExport();
    void onBrowseSpec();
    void onBrowseOut();
    void onSourceChanged();
    void onWorkerLog(const QString &line);
    void onWorkerFinished(const laserapp::marketplace::ExportResult &result);

private:
    void buildUi();
    void setExporting(bool exporting);

    std::optional<laserapp::SvgDocument> doc_;

    QRadioButton *fromDocRadio_      = nullptr;
    QRadioButton *fromSpecRadio_     = nullptr;
    QGroupBox    *docDetailsBox_     = nullptr;
    QLineEdit    *titleEdit_         = nullptr;
    QLineEdit    *subtitleEdit_      = nullptr;
    QWidget      *specRow_           = nullptr;
    QLineEdit    *specEdit_          = nullptr;
    QLineEdit    *outDirEdit_        = nullptr;
    QProgressBar *progressBar_       = nullptr;
    QTextEdit    *logEdit_           = nullptr;
    QPushButton  *exportButton_      = nullptr;
    QPushButton  *closeButton_       = nullptr;
    QPushButton  *openFolderButton_  = nullptr;
    QLabel       *resultLabel_       = nullptr;

    QThread                  workerThread_;
    MarketplaceExportWorker *worker_        = nullptr;
    QString                  lastOutputDir_;
};
