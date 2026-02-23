#include "pch.h"
#include "production_compartment.h"
#include "production_batch.h"
#include "barcode_scanner.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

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
	layout->addWidget(batchList_);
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
	batchHeader_->setText(QStringLiteral("BATCHES (%1)").arg(batches.size()));

	for (auto *b : batches) {
		auto *item = new QListWidgetItem(batchList_);
		item->setData(Qt::UserRole, b->id);
		item->setText(QStringLiteral("%1  (%2/%3)")
			.arg(b->name)
			.arg(b->completedQuantity)
			.arg(b->targetQuantity));
	}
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
		return;
	}

	selectedBatchId_ = items.first()->data(Qt::UserRole).toString();
	updatePartProgress(selectedBatchId_);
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

} // namespace laserapp
