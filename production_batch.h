// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// production_batch.h -- Batch/part management and production tracking.
//
// ProductionPart tracks individual parts through the manufacturing process.
// ProductionBatch groups parts into a batch with target quantities.
// ProductionManager is a singleton that manages all active batches.

#include <QObject>
#include <QString>
#include <QVector>
#include <QDateTime>
#include <QUuid>

namespace laserapp {

// ---------------------------------------------------------------------------
// Part status within a batch.
// ---------------------------------------------------------------------------

enum class PartStatus {
	Pending,
	InProgress,
	Completed,
	Failed,
	Verified
};

// ---------------------------------------------------------------------------
// A single production part.
// ---------------------------------------------------------------------------

struct ProductionPart {
	QString partId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	QString batchId;
	int sequenceNumber = 0;
	QString jobId;
	QString machineSessionId;
	PartStatus status = PartStatus::Pending;
	QString barcodeData;
	QDateTime startTime;
	QDateTime endTime;
};

// ---------------------------------------------------------------------------
// A production batch containing N parts.
// ---------------------------------------------------------------------------

struct ProductionBatch {
	QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	QString name;
	int targetQuantity = 0;
	int completedQuantity = 0;
	int failedQuantity = 0;
	QString jobPayload;          // G-code for each part
	QVector<ProductionPart> parts;
	QDateTime createdAt;
};

// ---------------------------------------------------------------------------
// Batch statistics.
// ---------------------------------------------------------------------------

struct BatchStats {
	double completionPercent = 0.0;
	double avgPartTimeMs = 0.0;
	qint64 estimatedRemainingMs = 0;
	int pending = 0;
	int inProgress = 0;
	int completed = 0;
	int failed = 0;
	int verified = 0;
};

// ---------------------------------------------------------------------------
// ProductionManager -- singleton managing all active batches.
// ---------------------------------------------------------------------------

class ProductionManager : public QObject {
	Q_OBJECT
public:
	static ProductionManager &instance();

	// -- Batch lifecycle ----------------------------------------------------

	ProductionBatch *createBatch(const QString &name, int targetQuantity,
	                             const QString &jobPayload);
	void removeBatch(const QString &batchId);
	ProductionBatch *batch(const QString &batchId);
	QVector<const ProductionBatch *> allBatches() const;

	// -- Part tracking ------------------------------------------------------

	void recordPartStart(const QString &batchId, int sequenceNumber,
	                     const QString &machineSessionId);
	void recordPartComplete(const QString &batchId, int sequenceNumber,
	                        bool success);
	bool verifyPartBarcode(const QString &batchId, int sequenceNumber,
	                       const QString &barcode);

	// -- Statistics ---------------------------------------------------------

	BatchStats batchStats(const QString &batchId) const;

signals:
	void batchCreated(const QString &batchId);
	void batchRemoved(const QString &batchId);
	void batchUpdated(const QString &batchId);
	void partStarted(const QString &batchId, int sequenceNumber);
	void partCompleted(const QString &batchId, int sequenceNumber, bool success);
	void partVerified(const QString &batchId, int sequenceNumber);
	void batchFinished(const QString &batchId);

private:
	ProductionManager();
	~ProductionManager() override;

	QVector<ProductionBatch> batches_;
};

} // namespace laserapp
