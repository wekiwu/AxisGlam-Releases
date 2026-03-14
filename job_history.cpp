// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "job_history.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QStandardPaths>

namespace laserapp {

// ---------------------------------------------------------------------------
// JobRecord JSON
// ---------------------------------------------------------------------------

static QString resultToString(JobRecord::Result r)
{
	switch (r) {
	case JobRecord::Result::InProgress: return QStringLiteral("in_progress");
	case JobRecord::Result::Completed:  return QStringLiteral("completed");
	case JobRecord::Result::Cancelled:  return QStringLiteral("cancelled");
	case JobRecord::Result::Error:      return QStringLiteral("error");
	}
	return QStringLiteral("in_progress");
}

static JobRecord::Result resultFromString(const QString &s)
{
	if (s == QStringLiteral("completed"))  return JobRecord::Result::Completed;
	if (s == QStringLiteral("cancelled"))  return JobRecord::Result::Cancelled;
	if (s == QStringLiteral("error"))      return JobRecord::Result::Error;
	return JobRecord::Result::InProgress;
}

QJsonObject JobRecord::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("id")]            = id;
	obj[QStringLiteral("startTime")]     = startTime.toString(Qt::ISODate);
	obj[QStringLiteral("endTime")]       = endTime.toString(Qt::ISODate);
	obj[QStringLiteral("machine")]       = machineName;
	obj[QStringLiteral("file")]          = fileName;
	obj[QStringLiteral("result")]        = resultToString(result);
	obj[QStringLiteral("resultMessage")] = resultMessage;
	obj[QStringLiteral("totalLines")]    = totalLines;
	obj[QStringLiteral("sentLines")]     = sentLines;
	obj[QStringLiteral("duration")]      = durationSeconds;
	obj[QStringLiteral("travel")]        = travelDistanceMm;
	obj[QStringLiteral("material")]      = materialUsed;
	if (!batchId.isEmpty()) {
		obj[QStringLiteral("batchId")]       = batchId;
		obj[QStringLiteral("partSequence")]  = partSequence;
	}
	return obj;
}

JobRecord JobRecord::fromJson(const QJsonObject &obj)
{
	JobRecord r;
	r.id               = obj.value(QStringLiteral("id")).toString();
	r.startTime        = QDateTime::fromString(obj.value(QStringLiteral("startTime")).toString(), Qt::ISODate);
	r.endTime          = QDateTime::fromString(obj.value(QStringLiteral("endTime")).toString(), Qt::ISODate);
	r.machineName      = obj.value(QStringLiteral("machine")).toString();
	r.fileName         = obj.value(QStringLiteral("file")).toString();
	r.result           = resultFromString(obj.value(QStringLiteral("result")).toString());
	r.resultMessage    = obj.value(QStringLiteral("resultMessage")).toString();
	r.totalLines       = obj.value(QStringLiteral("totalLines")).toInt();
	r.sentLines        = obj.value(QStringLiteral("sentLines")).toInt();
	r.durationSeconds  = obj.value(QStringLiteral("duration")).toDouble();
	r.travelDistanceMm = obj.value(QStringLiteral("travel")).toDouble();
	r.materialUsed     = obj.value(QStringLiteral("material")).toDouble();
	r.batchId          = obj.value(QStringLiteral("batchId")).toString();
	r.partSequence     = obj.value(QStringLiteral("partSequence")).toInt(-1);
	return r;
}

// ---------------------------------------------------------------------------
// JobHistory singleton
// ---------------------------------------------------------------------------

JobHistory::JobHistory()
{
	load();
}

JobHistory &JobHistory::instance()
{
	static JobHistory hist;
	return hist;
}

QString JobHistory::defaultFilePath() const
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + QStringLiteral("/job_history.json");
}

// ---------------------------------------------------------------------------
// Recording
// ---------------------------------------------------------------------------

QString JobHistory::recordStart(const QString &machineName, const QString &fileName,
                                 int totalLines)
{
	JobRecord r;
	r.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	r.startTime = QDateTime::currentDateTime();
	r.machineName = machineName;
	r.fileName = fileName;
	r.totalLines = totalLines;
	r.result = JobRecord::Result::InProgress;

	records_.prepend(r);

	// Cap records
	while (records_.size() > maxRecords_)
		records_.removeLast();

	save();
	emit jobStarted(r.id);
	emit historyChanged();
	return r.id;
}

void JobHistory::recordProgress(const QString &jobId, int sentLines)
{
	for (auto &r : records_) {
		if (r.id == jobId) {
			r.sentLines = sentLines;
			emit jobProgressUpdated(jobId, sentLines, r.totalLines);
			return;
		}
	}
}

void JobHistory::recordCompleted(const QString &jobId, const QString &message)
{
	for (auto &r : records_) {
		if (r.id == jobId) {
			r.result = JobRecord::Result::Completed;
			r.resultMessage = message;
			r.endTime = QDateTime::currentDateTime();
			r.sentLines = r.totalLines;
			r.durationSeconds = r.startTime.secsTo(r.endTime);
			save();
			emit jobFinished(jobId, JobRecord::Result::Completed);
			emit historyChanged();
			return;
		}
	}
}

void JobHistory::recordCancelled(const QString &jobId, const QString &message)
{
	for (auto &r : records_) {
		if (r.id == jobId) {
			r.result = JobRecord::Result::Cancelled;
			r.resultMessage = message;
			r.endTime = QDateTime::currentDateTime();
			r.durationSeconds = r.startTime.secsTo(r.endTime);
			save();
			emit jobFinished(jobId, JobRecord::Result::Cancelled);
			emit historyChanged();
			return;
		}
	}
}

void JobHistory::recordError(const QString &jobId, const QString &message)
{
	for (auto &r : records_) {
		if (r.id == jobId) {
			r.result = JobRecord::Result::Error;
			r.resultMessage = message;
			r.endTime = QDateTime::currentDateTime();
			r.durationSeconds = r.startTime.secsTo(r.endTime);
			save();
			emit jobFinished(jobId, JobRecord::Result::Error);
			emit historyChanged();
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

QVector<JobRecord> JobHistory::recentRecords(int count) const
{
	return records_.mid(0, qMin(count, records_.size()));
}

JobRecord JobHistory::record(const QString &id) const
{
	for (const auto &r : records_)
		if (r.id == id) return r;
	return {};
}

JobSummaryStats JobHistory::summaryStats() const
{
	JobSummaryStats s;
	s.totalJobs = records_.size();

	double totalMinutes = 0.0;
	for (const auto &r : records_) {
		switch (r.result) {
		case JobRecord::Result::Completed: s.completedJobs++; break;
		case JobRecord::Result::Error:     s.failedJobs++; break;
		case JobRecord::Result::Cancelled: s.cancelledJobs++; break;
		default: break;
		}
		s.totalRunTimeHours += r.durationSeconds / 3600.0;
		totalMinutes += r.durationSeconds / 60.0;
		s.totalMaterialUsed += r.materialUsed;
	}

	if (s.totalJobs > 0)
		s.averageJobMinutes = totalMinutes / s.totalJobs;

	return s;
}

void JobHistory::clear()
{
	records_.clear();
	save();
	emit historyChanged();
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

bool JobHistory::load(const QString &path)
{
	filePath_ = path.isEmpty() ? defaultFilePath() : path;

	QFile f(filePath_);
	if (!f.open(QIODevice::ReadOnly))
		return false;

	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return false;

	const QJsonArray arr = doc.object().value(QStringLiteral("records")).toArray();
	records_.clear();
	records_.reserve(arr.size());
	for (const auto &val : arr)
		records_.append(JobRecord::fromJson(val.toObject()));

	emit historyChanged();
	return true;
}

bool JobHistory::save(const QString &path) const
{
	const QString savePath = path.isEmpty() ? filePath_ : path;
	if (savePath.isEmpty())
		return false;

	QJsonArray arr;
	for (const auto &r : records_)
		arr.append(r.toJson());

	QJsonObject root;
	root[QStringLiteral("version")] = 1;
	root[QStringLiteral("records")] = arr;

	QFile f(savePath);
	if (!f.open(QIODevice::WriteOnly))
		return false;

	f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return true;
}

} // namespace laserapp
