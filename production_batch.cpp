// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "production_batch.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Singleton
// ---------------------------------------------------------------------------

ProductionManager &ProductionManager::instance()
{
	static ProductionManager s;
	return s;
}

ProductionManager::ProductionManager()
	: QObject(nullptr)
{
}

ProductionManager::~ProductionManager() = default;

// ---------------------------------------------------------------------------
// Batch lifecycle
// ---------------------------------------------------------------------------

ProductionBatch *ProductionManager::createBatch(const QString &name,
                                                 int targetQuantity,
                                                 const QString &jobPayload)
{
	ProductionBatch batch;
	batch.name = name;
	batch.targetQuantity = targetQuantity;
	batch.jobPayload = jobPayload;
	batch.createdAt = QDateTime::currentDateTimeUtc();

	// Pre-create part slots
	for (int i = 0; i < targetQuantity; ++i) {
		ProductionPart part;
		part.batchId = batch.id;
		part.sequenceNumber = i;
		batch.parts.append(part);
	}

	batches_.append(std::move(batch));
	emit batchCreated(batches_.last().id);
	return &batches_.last();
}

void ProductionManager::removeBatch(const QString &batchId)
{
	for (int i = 0; i < batches_.size(); ++i) {
		if (batches_[i].id == batchId) {
			batches_.removeAt(i);
			emit batchRemoved(batchId);
			return;
		}
	}
}

ProductionBatch *ProductionManager::batch(const QString &batchId)
{
	for (auto &b : batches_) {
		if (b.id == batchId)
			return &b;
	}
	return nullptr;
}

QVector<const ProductionBatch *> ProductionManager::allBatches() const
{
	QVector<const ProductionBatch *> result;
	for (const auto &b : batches_)
		result.append(&b);
	return result;
}

// ---------------------------------------------------------------------------
// Part tracking
// ---------------------------------------------------------------------------

void ProductionManager::recordPartStart(const QString &batchId,
                                         int sequenceNumber,
                                         const QString &machineSessionId)
{
	auto *b = batch(batchId);
	if (!b || sequenceNumber < 0 || sequenceNumber >= b->parts.size())
		return;

	auto &part = b->parts[sequenceNumber];
	part.status = PartStatus::InProgress;
	part.machineSessionId = machineSessionId;
	part.startTime = QDateTime::currentDateTimeUtc();

	emit partStarted(batchId, sequenceNumber);
	emit batchUpdated(batchId);
}

void ProductionManager::recordPartComplete(const QString &batchId,
                                            int sequenceNumber,
                                            bool success)
{
	auto *b = batch(batchId);
	if (!b || sequenceNumber < 0 || sequenceNumber >= b->parts.size())
		return;

	auto &part = b->parts[sequenceNumber];
	part.status = success ? PartStatus::Completed : PartStatus::Failed;
	part.endTime = QDateTime::currentDateTimeUtc();

	if (success)
		b->completedQuantity++;
	else
		b->failedQuantity++;

	emit partCompleted(batchId, sequenceNumber, success);
	emit batchUpdated(batchId);

	// Check if batch is finished
	if (b->completedQuantity + b->failedQuantity >= b->targetQuantity)
		emit batchFinished(batchId);
}

bool ProductionManager::verifyPartBarcode(const QString &batchId,
                                           int sequenceNumber,
                                           const QString &barcode)
{
	auto *b = batch(batchId);
	if (!b || sequenceNumber < 0 || sequenceNumber >= b->parts.size())
		return false;

	auto &part = b->parts[sequenceNumber];
	part.barcodeData = barcode;

	if (part.status == PartStatus::Completed) {
		part.status = PartStatus::Verified;
		emit partVerified(batchId, sequenceNumber);
		emit batchUpdated(batchId);
	}

	return true;
}

// ---------------------------------------------------------------------------
// Statistics
// ---------------------------------------------------------------------------

BatchStats ProductionManager::batchStats(const QString &batchId) const
{
	BatchStats stats;

	const ProductionBatch *b = nullptr;
	for (const auto &batch : batches_) {
		if (batch.id == batchId) {
			b = &batch;
			break;
		}
	}
	if (!b) return stats;

	qint64 totalTimeMs = 0;
	int timedParts = 0;

	for (const auto &part : b->parts) {
		switch (part.status) {
		case PartStatus::Pending:    stats.pending++; break;
		case PartStatus::InProgress: stats.inProgress++; break;
		case PartStatus::Completed:  stats.completed++; break;
		case PartStatus::Failed:     stats.failed++; break;
		case PartStatus::Verified:   stats.verified++; break;
		}

		if (part.startTime.isValid() && part.endTime.isValid()) {
			totalTimeMs += part.startTime.msecsTo(part.endTime);
			timedParts++;
		}
	}

	const int finished = stats.completed + stats.failed + stats.verified;
	if (b->targetQuantity > 0)
		stats.completionPercent = 100.0 * finished / b->targetQuantity;

	if (timedParts > 0) {
		stats.avgPartTimeMs = static_cast<double>(totalTimeMs) / timedParts;
		const int remaining = b->targetQuantity - finished;
		stats.estimatedRemainingMs = static_cast<qint64>(stats.avgPartTimeMs * remaining);
	}

	return stats;
}

} // namespace laserapp
