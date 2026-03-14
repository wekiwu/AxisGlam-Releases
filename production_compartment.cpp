// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "production_compartment.h"
#include "production_batch.h"
#include "barcode_scanner.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(255, 180, 50);

static const char *kSectionStyle =
	"QLabel { color: rgba(255,180,50,0.50); font-size: 8px; font-weight: 700; "
	"letter-spacing: 1px; background: transparent; border: none; padding: 0px; }";

static const char *kInfoStyle =
	"QLabel { color: rgba(200,200,210,0.70); font-size: 9px; "
	"background: transparent; border: none; }";

static const char *kProgressStyle =
	"QProgressBar { background: rgba(255,255,255,0.06); "
	"border: 1px solid rgba(255,180,50,0.15); border-radius: 3px; "
	"height: 10px; text-align: center; font-size: 0px; }"
	"QProgressBar::chunk { background: qlineargradient("
	"x1:0,y1:0,x2:1,y2:0, stop:0 rgba(255,180,50,0.5), "
	"stop:1 rgba(255,220,80,0.7)); border-radius: 2px; }";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ─── Construction ───────────────────────────────────────────────────────────

ProductionCompartment::ProductionCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("PRODUCTION"), kAccent, 320, 500);
	createContent();
}

void ProductionCompartment::setProductionManager(ProductionManager *mgr)
{
	if (prodMgr_)
		disconnect(prodMgr_, nullptr, this, nullptr);

	prodMgr_ = mgr;
	if (prodMgr_) {
		connect(prodMgr_, &ProductionManager::batchCreated,
		        this, [this](const QString &) { refreshBatchList(); });
		connect(prodMgr_, &ProductionManager::batchRemoved,
		        this, [this](const QString &) { refreshBatchList(); });
		connect(prodMgr_, &ProductionManager::batchUpdated,
		        this, &ProductionCompartment::updatePartProgress);
	}
	refreshBatchList();
}

void ProductionCompartment::setBarcodeScanner(BarcodeScanner *scanner)
{
	if (scanner_)
		disconnect(scanner_, nullptr, this, nullptr);

	scanner_ = scanner;
	if (scanner_) {
		connect(scanner_, &BarcodeScanner::barcodeScanned,
		        this, [this](const QString &barcode) {
			if (lastBarcodeLabel_)
				lastBarcodeLabel_->setText(barcode);
		});
		connect(scanner_, &BarcodeScanner::connected,
		        this, &ProductionCompartment::updateScannerStatus);
		connect(scanner_, &BarcodeScanner::disconnected,
		        this, &ProductionCompartment::updateScannerStatus);
	}
	updateScannerStatus();
}

// ─── Content ────────────────────────────────────────────────────────────────

void ProductionCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupBatchList();
	layout->addSpacing(6);
	setupPartProgress();
	layout->addSpacing(6);
	setupScannerStatus();
	layout->addStretch();
}

void ProductionCompartment::setupBatchList()
{
	auto *layout = contentLayout();

	batchHeader_ = new QLabel(QStringLiteral("BATCHES (0)"), getContentWidget());
	batchHeader_->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(batchHeader_);
	layout->addSpacing(2);

	batchFilterCombo_ = new QComboBox(getContentWidget());
	batchFilterCombo_->addItems({QStringLiteral("All Batches"), QStringLiteral("Active"), QStringLiteral("Completed")});
	batchFilterCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background: rgba(255,255,255,0.06); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(255,180,50,0.2); "
		               "border-radius: 4px; font-size: 9px; padding: 3px 6px; }"
		               "QComboBox::drop-down { border: none; }"
		               "QComboBox QAbstractItemView { background: rgba(30,30,40,0.95); "
		               "color: rgba(200,200,210,0.85); selection-background-color: rgba(255,180,50,0.3); }"));
	batchFilterCombo_->setToolTip(QStringLiteral("Filter batches by status"));
	{
		QSettings settings;
		batchFilterCombo_->setCurrentIndex(settings.value(QStringLiteral("ProductionCompartment/filterIndex"), 0).toInt());
	}
	connect(batchFilterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, [this](int idx) {
		QSettings settings;
		settings.setValue(QStringLiteral("ProductionCompartment/filterIndex"), idx);
		refreshBatchList();
	});
	layout->addWidget(batchFilterCombo_);

	batchList_ = new QListWidget(getContentWidget());
	batchList_->setMaximumHeight(100);
	batchList_->setStyleSheet(
		QStringLiteral("QListWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(255,180,50,0.12); "
		               "border-radius: 4px; font-size: 9px; } "
		               "QListWidget::item { padding: 3px 6px; } "
		               "QListWidget::item:selected { background: rgba(255,180,50,0.2); }"));
	connect(batchList_, &QListWidget::itemSelectionChanged,
	        this, &ProductionCompartment::onBatchSelected);
	connect(batchList_, &QListWidget::itemDoubleClicked,
	        this, &ProductionCompartment::onEditBatch);
	layout->addWidget(batchList_);

	auto *batchBtnRow = new QHBoxLayout();
	batchBtnRow->setSpacing(4);

	const auto btnStyle = QStringLiteral(
		"QPushButton { background: rgba(255,180,50,0.15); "
		"color: rgba(255,180,50,0.85); border: 1px solid rgba(255,180,50,0.3); "
		"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 3px 8px; }"
		"QPushButton:hover { background: rgba(255,180,50,0.25); }"
		"QPushButton:disabled { color: rgba(255,180,50,0.3); }");

	createBatchBtn_ = new QPushButton(QStringLiteral("+ New Batch"), getContentWidget());
	createBatchBtn_->setStyleSheet(btnStyle);
	createBatchBtn_->setToolTip(QStringLiteral("Create a new production batch"));
	connect(createBatchBtn_, &QPushButton::clicked, this, &ProductionCompartment::onCreateBatch);
	batchBtnRow->addWidget(createBatchBtn_);

	deleteBatchBtn_ = new QPushButton(QStringLiteral("Delete"), getContentWidget());
	deleteBatchBtn_->setStyleSheet(btnStyle);
	deleteBatchBtn_->setToolTip(QStringLiteral("Delete selected batch"));
	deleteBatchBtn_->setEnabled(false);
	connect(deleteBatchBtn_, &QPushButton::clicked, this, &ProductionCompartment::onDeleteBatch);
	batchBtnRow->addWidget(deleteBatchBtn_);

	exportCsvBtn_ = new QPushButton(QStringLiteral("Export CSV"), getContentWidget());
	exportCsvBtn_->setStyleSheet(btnStyle);
	exportCsvBtn_->setToolTip(QStringLiteral("Export all batch data to CSV file"));
	connect(exportCsvBtn_, &QPushButton::clicked, this, &ProductionCompartment::onExportCsv);
	batchBtnRow->addWidget(exportCsvBtn_);

	layout->addLayout(batchBtnRow);
}

void ProductionCompartment::setupPartProgress()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("PART PROGRESS"), getContentWidget()));
	layout->addSpacing(2);

	partProgressLabel_ = new QLabel(QStringLiteral("No batch selected"), getContentWidget());
	partProgressLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(partProgressLabel_);

	partProgressBar_ = new QProgressBar(getContentWidget());
	partProgressBar_->setRange(0, 100);
	partProgressBar_->setValue(0);
	partProgressBar_->setTextVisible(false);
	partProgressBar_->setFixedHeight(10);
	partProgressBar_->setStyleSheet(QLatin1String(kProgressStyle));
	layout->addWidget(partProgressBar_);

	partStatsLabel_ = new QLabel(getContentWidget());
	partStatsLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	partStatsLabel_->setWordWrap(true);
	layout->addWidget(partStatsLabel_);

	etaLabel_ = new QLabel(getContentWidget());
	etaLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(etaLabel_);

	scrapRateLabel_ = new QLabel(getContentWidget());
	scrapRateLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,120,120,0.75); font-size: 9px; "
		               "background: transparent; }"));
	layout->addWidget(scrapRateLabel_);
}

void ProductionCompartment::setupScannerStatus()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("BARCODE SCANNER"), getContentWidget()));
	layout->addSpacing(2);

	scannerStatusLabel_ = new QLabel(QStringLiteral("Not connected"), getContentWidget());
	scannerStatusLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(scannerStatusLabel_);

	auto *lastRow = new QHBoxLayout();
	lastRow->setSpacing(4);
	auto *lastLabel = new QLabel(QStringLiteral("Last scan:"), getContentWidget());
	lastLabel->setStyleSheet(QLatin1String(kInfoStyle));
	lastRow->addWidget(lastLabel);

	lastBarcodeLabel_ = new QLabel(QStringLiteral("---"), getContentWidget());
	lastBarcodeLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,180,50,0.85); font-size: 10px; "
		               "font-weight: 600; font-family: 'Consolas', monospace; "
		               "background: transparent; }"));
	lastRow->addWidget(lastBarcodeLabel_, 1);
	layout->addLayout(lastRow);
}

// ─── Updates ────────────────────────────────────────────────────────────────

void ProductionCompartment::refreshBatchList()
{
	batchList_->clear();
	if (!prodMgr_) {
		batchHeader_->setText(QStringLiteral("BATCHES (0)"));
		return;
	}

	const auto batches = prodMgr_->allBatches();
	const int filterIdx = batchFilterCombo_ ? batchFilterCombo_->currentIndex() : 0;
	int shown = 0;

	for (auto *b : batches) {
		const bool completed = (b->completedQuantity >= b->targetQuantity && b->targetQuantity > 0);
		if (filterIdx == 1 && completed) continue;   // Active only
		if (filterIdx == 2 && !completed) continue;  // Completed only

		auto *item = new QListWidgetItem(batchList_);
		item->setData(Qt::UserRole, b->id);
		item->setText(QStringLiteral("%1  (%2/%3)")
			.arg(b->name)
			.arg(b->completedQuantity)
			.arg(b->targetQuantity));
		++shown;
	}

	batchHeader_->setText(QStringLiteral("BATCHES (%1)").arg(shown));
}

void ProductionCompartment::onBatchSelected()
{
	auto items = batchList_->selectedItems();
	if (items.isEmpty()) {
		selectedBatchId_.clear();
		partProgressLabel_->setText(QStringLiteral("No batch selected"));
		partProgressBar_->setValue(0);
		partStatsLabel_->clear();
		etaLabel_->clear();
		if (scrapRateLabel_) scrapRateLabel_->clear();
		if (deleteBatchBtn_) deleteBatchBtn_->setEnabled(false);
		return;
	}

	selectedBatchId_ = items.first()->data(Qt::UserRole).toString();
	updatePartProgress(selectedBatchId_);
	if (deleteBatchBtn_) deleteBatchBtn_->setEnabled(!selectedBatchId_.isEmpty());
}

void ProductionCompartment::updatePartProgress(const QString &batchId)
{
	if (batchId != selectedBatchId_) return;
	if (!prodMgr_) return;

	const auto stats = prodMgr_->batchStats(batchId);
	auto *b = prodMgr_->batch(batchId);
	if (!b) return;

	partProgressLabel_->setText(QStringLiteral("%1 — %2%")
		.arg(b->name)
		.arg(stats.completionPercent, 0, 'f', 1));

	partProgressBar_->setValue(static_cast<int>(stats.completionPercent));

	partStatsLabel_->setText(
		QStringLiteral("Completed: %1 | Failed: %2 | Verified: %3 | Pending: %4")
			.arg(stats.completed).arg(stats.failed)
			.arg(stats.verified).arg(stats.pending));

	if (stats.avgPartTimeMs > 0) {
		const int remainingSec = static_cast<int>(stats.estimatedRemainingMs / 1000);
		const int min = remainingSec / 60;
		const int sec = remainingSec % 60;
		etaLabel_->setText(QStringLiteral("ETA: %1:%2 | Avg: %3s/part")
			.arg(min).arg(sec, 2, 10, QLatin1Char('0'))
			.arg(stats.avgPartTimeMs / 1000.0, 0, 'f', 1));
	} else {
		etaLabel_->setText(QStringLiteral("ETA: calculating..."));
	}

	// Scrap rate
	if (scrapRateLabel_) {
		const int totalProcessed = stats.completed + stats.failed;
		if (totalProcessed > 0) {
			const double scrapRate = 100.0 * stats.failed / totalProcessed;
			scrapRateLabel_->setText(QStringLiteral("Scrap Rate: %1% (%2 failed / %3 processed)")
				.arg(scrapRate, 0, 'f', 1).arg(stats.failed).arg(totalProcessed));
		} else {
			scrapRateLabel_->setText(QStringLiteral("Scrap Rate: N/A"));
		}
	}
}

void ProductionCompartment::updateScannerStatus()
{
	if (!scannerStatusLabel_) return;

	if (!scanner_) {
		scannerStatusLabel_->setText(QStringLiteral("Not configured"));
		return;
	}

	if (scanner_->isConnected()) {
		scannerStatusLabel_->setText(QStringLiteral("Connected"));
		scannerStatusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(100,230,120,0.85); font-size: 9px; "
			               "background: transparent; }"));
	} else {
		scannerStatusLabel_->setText(QStringLiteral("Disconnected"));
		scannerStatusLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	}
}

void ProductionCompartment::onCreateBatch()
{
	QDialog dlg(this);
	dlg.setWindowTitle(QStringLiteral("Create Production Batch"));
	dlg.setMinimumWidth(320);
	dlg.setStyleSheet(QStringLiteral(
		"QDialog { background: #2b2b3d; color: #ddd; }"
		"QLabel { color: #ccc; }"
		"QLineEdit, QSpinBox { background: #363649; color: #ddd; "
		"border: 1px solid rgba(255,180,50,0.25); border-radius: 3px; padding: 3px; }"));

	auto *form = new QFormLayout(&dlg);

	auto *nameEdit = new QLineEdit();
	nameEdit->setPlaceholderText(QStringLiteral("Batch name..."));
	form->addRow(QStringLiteral("Name:"), nameEdit);

	auto *qtySpin = new QSpinBox();
	qtySpin->setRange(1, 999999);
	qtySpin->setValue(10);
	form->addRow(QStringLiteral("Target Qty:"), qtySpin);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(buttons);

	while (true) {
		if (dlg.exec() != QDialog::Accepted) return;
		if (nameEdit->text().trimmed().isEmpty()) {
			QMessageBox::warning(&dlg, QStringLiteral("Invalid Batch"),
				QStringLiteral("Batch name cannot be empty."));
			continue;
		}
		break;
	}

	if (prodMgr_)
		prodMgr_->createBatch(nameEdit->text().trimmed(), qtySpin->value(), QString());
}

void ProductionCompartment::onDeleteBatch()
{
	if (selectedBatchId_.isEmpty() || !prodMgr_) return;

	auto *b = prodMgr_->batch(selectedBatchId_);
	const QString name = b ? b->name : selectedBatchId_;

	auto ans = QMessageBox::question(this,
		QStringLiteral("Delete Batch"),
		QStringLiteral("Delete batch \"%1\"?\nThis cannot be undone.").arg(name));
	if (ans == QMessageBox::Yes) {
		prodMgr_->removeBatch(selectedBatchId_);
		selectedBatchId_.clear();
	}
}

void ProductionCompartment::onEditBatch()
{
	if (!batchList_ || batchList_->currentRow() < 0 || !prodMgr_) return;

	auto *curItem = batchList_->currentItem();
	if (!curItem) return;
	const QString batchId = curItem->data(Qt::UserRole).toString();
	auto *batch = prodMgr_->batch(batchId);
	if (!batch) return;

	QDialog dlg(this);
	dlg.setWindowTitle(QStringLiteral("Edit Batch"));
	dlg.setStyleSheet(QStringLiteral("QDialog { background: #2b2b3d; color: #ddd; }"));
	auto *form = new QFormLayout(&dlg);
	auto *nameEdit = new QLineEdit(batch->name, &dlg);
	auto *targetSpin = new QSpinBox(&dlg);
	targetSpin->setRange(1, 999999);
	targetSpin->setValue(batch->targetQuantity);
	form->addRow(QStringLiteral("Name:"), nameEdit);
	form->addRow(QStringLiteral("Target Qty:"), targetSpin);
	auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(btns);
	if (dlg.exec() == QDialog::Accepted) {
		batch->name = nameEdit->text().trimmed();
		batch->targetQuantity = targetSpin->value();
		refreshBatchList();
	}
}

void ProductionCompartment::onExportCsv()
{
	if (!prodMgr_) return;

	const QString path = QFileDialog::getSaveFileName(this,
		QStringLiteral("Export Production Data"),
		QStringLiteral("production_report.csv"),
		QStringLiteral("CSV Files (*.csv)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Export Failed"),
			QStringLiteral("Could not write to file."));
		return;
	}

	QTextStream out(&f);
	out << QStringLiteral("Batch,Target,Completed,Failed,Verified,Pending,Completion%,AvgPartTime(s),ScrapRate%\n");

	for (auto *b : prodMgr_->allBatches()) {
		const auto stats = prodMgr_->batchStats(b->id);
		const int totalProcessed = stats.completed + stats.failed;
		const double scrapRate = totalProcessed > 0 ? (100.0 * stats.failed / totalProcessed) : 0.0;
		out << QStringLiteral("\"%1\",%2,%3,%4,%5,%6,%7,%8,%9\n")
			.arg(b->name)
			.arg(b->targetQuantity)
			.arg(stats.completed)
			.arg(stats.failed)
			.arg(stats.verified)
			.arg(stats.pending)
			.arg(stats.completionPercent, 0, 'f', 1)
			.arg(stats.avgPartTimeMs / 1000.0, 0, 'f', 1)
			.arg(scrapRate, 0, 'f', 1);
	}
	f.close();
	if (scrapRateLabel_)
		scrapRateLabel_->setText(QStringLiteral("Exported to %1").arg(QFileInfo(path).fileName()));
}

} // namespace laserapp
