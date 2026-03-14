// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// job_history.h — Job history tracking and persistence.
//
// Records all job runs (start/end times, result, statistics) and provides
// query access for the monitoring dashboard.

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QUuid>
#include <QVector>
#include <QJsonObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// Job record — one completed or in-progress job
// ---------------------------------------------------------------------------
struct JobRecord {
	QString id;                      // UUID
	QDateTime startTime;
	QDateTime endTime;
	QString machineName;
	QString fileName;

	enum class Result { InProgress, Completed, Cancelled, Error };
	Result result = Result::InProgress;
	QString resultMessage;

	// Statistics
	int totalLines = 0;
	int sentLines = 0;
	double durationSeconds = 0.0;
	double travelDistanceMm = 0.0;
	double materialUsed = 0.0;      // mm (filament), mm² (laser area), etc.

	// Production tracking (optional)
	QString batchId;
	int partSequence = -1;           // -1 = not part of a batch

	QJsonObject toJson() const;
	static JobRecord fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// Job summary statistics
// ---------------------------------------------------------------------------
struct JobSummaryStats {
	int totalJobs = 0;
	int completedJobs = 0;
	int failedJobs = 0;
	int cancelledJobs = 0;
	double totalRunTimeHours = 0.0;
	double averageJobMinutes = 0.0;
	double totalMaterialUsed = 0.0;
};

// ---------------------------------------------------------------------------
// JobHistory singleton — records and queries job history
// ---------------------------------------------------------------------------
class JobHistory : public QObject {
	Q_OBJECT

public:
	static JobHistory &instance();

	/// Start recording a new job. Returns the job ID.
	QString recordStart(const QString &machineName, const QString &fileName,
	                     int totalLines);

	/// Update progress for an active job.
	void recordProgress(const QString &jobId, int sentLines);

	/// Mark a job as completed.
	void recordCompleted(const QString &jobId, const QString &message = {});

	/// Mark a job as cancelled.
	void recordCancelled(const QString &jobId, const QString &message = {});

	/// Mark a job as errored.
	void recordError(const QString &jobId, const QString &message);

	/// Get all records (most recent first).
	QVector<JobRecord> allRecords() const { return records_; }

	/// Get the N most recent records.
	QVector<JobRecord> recentRecords(int count) const;

	/// Get a specific record by ID.
	JobRecord record(const QString &id) const;

	/// Compute summary statistics.
	JobSummaryStats summaryStats() const;

	/// Clear all history.
	void clear();

	/// Persistence
	bool load(const QString &path = {});
	bool save(const QString &path = {}) const;

signals:
	void jobStarted(const QString &jobId);
	void jobProgressUpdated(const QString &jobId, int sentLines, int totalLines);
	void jobFinished(const QString &jobId, JobRecord::Result result);
	void historyChanged();

private:
	JobHistory();
	QString defaultFilePath() const;

	QVector<JobRecord> records_;
	QString filePath_;
	int maxRecords_ = 500; // cap to prevent unbounded growth
};

} // namespace laserapp
