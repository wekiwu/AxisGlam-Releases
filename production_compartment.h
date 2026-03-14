// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// production_compartment.h -- Production tracking UI compartment.
//
// CanvasCompartment showing active batches, part progress,
// and barcode scanner status.

#include "canvas_compartment.h"

#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QListWidget>
#include <QComboBox>

namespace laserapp {

class ProductionManager;
class BarcodeScanner;

class ProductionCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit ProductionCompartment(QWidget *parent = nullptr);

	void setProductionManager(ProductionManager *mgr);
	void setBarcodeScanner(BarcodeScanner *scanner);

protected:
	void createContent() override;

private:
	void setupBatchList();
	void setupPartProgress();
	void setupScannerStatus();

	void refreshBatchList();
	void onBatchSelected();
	void onEditBatch();
	void onCreateBatch();
	void onDeleteBatch();
	void onExportCsv();
	void updatePartProgress(const QString &batchId);
	void updateScannerStatus();

	ProductionManager *prodMgr_ = nullptr;
	BarcodeScanner *scanner_ = nullptr;

	// Batch list
	QLabel *batchHeader_ = nullptr;
	QComboBox *batchFilterCombo_ = nullptr;
	QListWidget *batchList_ = nullptr;

	// Part progress
	QLabel *partProgressLabel_ = nullptr;
	QProgressBar *partProgressBar_ = nullptr;
	QLabel *partStatsLabel_ = nullptr;
	QLabel *etaLabel_ = nullptr;

	// Batch actions
	QPushButton *createBatchBtn_ = nullptr;
	QPushButton *deleteBatchBtn_ = nullptr;
	QPushButton *exportCsvBtn_ = nullptr;
	QLabel *scrapRateLabel_ = nullptr;

	// Scanner
	QLabel *scannerStatusLabel_ = nullptr;
	QLabel *lastBarcodeLabel_ = nullptr;

	QString selectedBatchId_;
};

} // namespace laserapp
