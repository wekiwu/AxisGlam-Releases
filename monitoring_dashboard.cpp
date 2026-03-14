// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "monitoring_dashboard.h"
#include "laser_controller.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(100, 200, 255);

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(100, 200, 255, 0.50); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kInfoLabelStyle =
	"QLabel { "
	"  color: rgba(200, 200, 210, 0.75); "
	"  font-size: 9px; "
	"  background: transparent; "
	"  border: none; "
	"}";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

MonitoringDashboard::MonitoringDashboard(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("MONITORING"), kAccent, 380, 560);

	elapsedTimer_ = new QTimer(this);
	elapsedTimer_->setInterval(1000);
	connect(elapsedTimer_, &QTimer::timeout, this, &MonitoringDashboard::updateElapsedTime);

	connect(&JobHistory::instance(), &JobHistory::historyChanged,
	        this, &MonitoringDashboard::refreshHistoryTable);
	connect(&JobHistory::instance(), &JobHistory::historyChanged,
	        this, &MonitoringDashboard::refreshStats);

	createContent();
}

void MonitoringDashboard::setController(LaserController *ctrl)
{
	controller_ = ctrl;
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void MonitoringDashboard::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupConnectionIndicator();

	layout->addSpacing(6);

	setupProgressSection();

	layout->addSpacing(6);

	setupHistoryTable();

	layout->addSpacing(6);

	setupStatsSection();

	layout->addStretch();

	refreshHistoryTable();
	refreshStats();
}

void MonitoringDashboard::setupConnectionIndicator()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("CONNECTION"), getContentWidget()));
	layout->addSpacing(2);

	connectionLabel_ = new QLabel(QStringLiteral("Disconnected"));
	connectionLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,120,120,0.85); font-weight: 600; font-size: 10px; "
		               "padding: 3px 8px; background: rgba(255,100,100,0.08); "
		               "border: 1px solid rgba(255,100,100,0.15); border-radius: 4px; }"));
	layout->addWidget(connectionLabel_);

	stateLabel_ = new QLabel(QStringLiteral("State: Unknown"));
	stateLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	layout->addWidget(stateLabel_);
}

void MonitoringDashboard::setupProgressSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("JOB PROGRESS"), getContentWidget()));
	layout->addSpacing(2);

	progressLabel_ = new QLabel(QStringLiteral("No active job"));
	progressLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	layout->addWidget(progressLabel_);

	progressBar_ = new QProgressBar();
	progressBar_->setRange(0, 100);
	progressBar_->setValue(0);
	progressBar_->setMaximumHeight(12);
	progressBar_->setTextVisible(false);
	progressBar_->setStyleSheet(
		QStringLiteral("QProgressBar { background: rgba(0,0,0,0.25); "
		               "border: 1px solid rgba(100,200,255,0.15); border-radius: 3px; } "
		               "QProgressBar::chunk { background: rgba(100,200,255,0.45); "
		               "border-radius: 2px; }"));
	layout->addWidget(progressBar_);

	auto *timeRow = new QHBoxLayout();
	timeRow->setContentsMargins(0, 0, 0, 0);
	elapsedLabel_ = new QLabel(QStringLiteral("Elapsed: --:--:--"));
	etaLabel_ = new QLabel(QStringLiteral("ETA: --:--:--"));
	elapsedLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	etaLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	timeRow->addWidget(elapsedLabel_);
	timeRow->addStretch();
	timeRow->addWidget(etaLabel_);
	layout->addLayout(timeRow);
}

void MonitoringDashboard::setupHistoryTable()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("RECENT JOBS"), getContentWidget()));
	layout->addSpacing(2);

	historySearchEdit_ = new QLineEdit(getContentWidget());
	historySearchEdit_->setPlaceholderText(QStringLiteral("Filter history..."));
	historySearchEdit_->setClearButtonEnabled(true);
	historySearchEdit_->setStyleSheet(
		QStringLiteral("QLineEdit { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(100,200,255,0.18); "
		               "border-radius: 4px; font-size: 9px; padding: 3px 6px; }"));
	historySearchEdit_->setToolTip(QStringLiteral("Filter history by filename or result"));
	connect(historySearchEdit_, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int r = 0; r < historyTable_->rowCount(); ++r) {
			bool match = text.isEmpty();
			for (int c = 0; c < historyTable_->columnCount() && !match; ++c) {
				auto *item = historyTable_->item(r, c);
				if (item && item->text().contains(text, Qt::CaseInsensitive))
					match = true;
			}
			historyTable_->setRowHidden(r, !match);
		}
	});
	layout->addWidget(historySearchEdit_);

	historyTable_ = new QTableWidget(0, 4);
	historyTable_->setHorizontalHeaderLabels({
		QStringLiteral("File"),
		QStringLiteral("Result"),
		QStringLiteral("Duration"),
		QStringLiteral("Date"),
	});

	historyTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	historyTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	historyTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	historyTable_->verticalHeader()->setVisible(false);
	historyTable_->horizontalHeader()->setStretchLastSection(true);
	historyTable_->setColumnWidth(0, 100);
	historyTable_->setColumnWidth(1, 55);
	historyTable_->setColumnWidth(2, 50);
	historyTable_->setMaximumHeight(140);

	historyTable_->setStyleSheet(
		QStringLiteral("QTableWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(100,200,255,0.12); "
		               "border-radius: 4px; font-size: 9px; } "
		               "QTableWidget::item { padding: 1px 3px; } "
		               "QTableWidget::item:selected { background: rgba(100,200,255,0.2); } "
		               "QHeaderView::section { background: rgba(0,0,0,0.3); "
		               "color: rgba(100,200,255,0.55); font-size: 8px; font-weight: 600; "
		               "border: none; padding: 2px; }"));

	layout->addWidget(historyTable_);
}

void MonitoringDashboard::setupStatsSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("STATISTICS"), getContentWidget()));
	layout->addSpacing(2);

	statsLabel_ = new QLabel();
	statsLabel_->setWordWrap(true);
	statsLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(200,200,210,0.65); font-size: 9px; "
		               "padding: 3px 6px; background: rgba(0,0,0,0.12); "
		               "border: 1px solid rgba(100,200,255,0.08); border-radius: 4px; }"));
	layout->addWidget(statsLabel_);

	successRateLabel_ = new QLabel(QStringLiteral("Success: \xe2\x80\x94"));
	successRateLabel_->setAlignment(Qt::AlignCenter);
	successRateLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(100,230,120,0.85); font-size: 18px; font-weight: 700; "
		               "padding: 6px; background: rgba(100,230,120,0.06); "
		               "border: 1px solid rgba(100,230,120,0.12); border-radius: 6px; }"));
	layout->addWidget(successRateLabel_);

	layout->addSpacing(4);

	// Alarm log
	layout->addWidget(makeSectionLabel(QStringLiteral("ALARMS"), getContentWidget()));
	layout->addSpacing(2);

	alarmLog_ = new QListWidget();
	alarmLog_->setMaximumHeight(60);
	alarmLog_->setStyleSheet(
		QStringLiteral("QListWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(255,150,120,0.75); border: 1px solid rgba(255,100,100,0.12); "
		               "border-radius: 4px; font-size: 8px; font-family: 'Consolas', monospace; }"));
	layout->addWidget(alarmLog_);

	layout->addSpacing(4);

	exportHistoryBtn_ = new QPushButton(QStringLiteral("Export History"), getContentWidget());
	exportHistoryBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(100,200,255,0.12); "
		               "color: rgba(100,200,255,0.85); border: 1px solid rgba(100,200,255,0.25); "
		               "border-radius: 4px; padding: 4px 8px; font-size: 9px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(100,200,255,0.2); }"));
	exportHistoryBtn_->setToolTip(QStringLiteral("Export job history to CSV file"));
	exportHistoryBtn_->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
	connect(exportHistoryBtn_, &QPushButton::clicked, this, &MonitoringDashboard::onExportHistory);
	layout->addWidget(exportHistoryBtn_);

	layout->addSpacing(2);

	clearHistoryBtn_ = new QPushButton(QStringLiteral("Clear Job History"));
	clearHistoryBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,100,100,0.1); "
		               "color: rgba(255,150,150,0.8); border: 1px solid rgba(255,100,100,0.2); "
		               "border-radius: 4px; padding: 4px 8px; font-size: 9px; } "
		               "QPushButton:hover { background: rgba(255,100,100,0.2); }"));
	clearHistoryBtn_->setToolTip(QStringLiteral("Clear all job history records"));
	connect(clearHistoryBtn_, &QPushButton::clicked, this, &MonitoringDashboard::onClearHistory);
	layout->addWidget(clearHistoryBtn_);
}

// ---------------------------------------------------------------------------
// Updates
// ---------------------------------------------------------------------------

void MonitoringDashboard::updateConnectionState(bool connected, const QString &machineName)
{
	if (connected) {
		connectionLabel_->setText(QStringLiteral("Connected: %1").arg(machineName));
		connectionLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(100,230,120,0.9); font-weight: 600; font-size: 10px; "
			               "padding: 3px 8px; background: rgba(100,230,120,0.08); "
			               "border: 1px solid rgba(100,230,120,0.15); border-radius: 4px; }"));
	} else {
		connectionLabel_->setText(QStringLiteral("Disconnected"));
		connectionLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(255,120,120,0.85); font-weight: 600; font-size: 10px; "
			               "padding: 3px 8px; background: rgba(255,100,100,0.08); "
			               "border: 1px solid rgba(255,100,100,0.15); border-radius: 4px; }"));
	}
}

void MonitoringDashboard::updateJobProgress(int sentLines, int totalLines)
{
	if (totalLines <= 0) return;

	const int pct = static_cast<int>(100.0 * sentLines / totalLines);
	progressBar_->setValue(pct);
	progressLabel_->setText(QStringLiteral("Sending: %1 / %2 (%3%)")
		.arg(sentLines).arg(totalLines).arg(pct));

	// Compute ETA
	if (sentLines > 0 && !jobStartTime_.isNull()) {
		const qint64 elapsedSec = jobStartTime_.secsTo(QDateTime::currentDateTime());
		const double ratePerSec = static_cast<double>(sentLines) / qMax(elapsedSec, qint64(1));
		const int remaining = totalLines - sentLines;
		const int etaSec = static_cast<int>(remaining / qMax(ratePerSec, 0.001));
		const int etaH = etaSec / 3600;
		const int etaM = (etaSec % 3600) / 60;
		const int etaS = etaSec % 60;
		etaLabel_->setText(QStringLiteral("ETA: %1:%2:%3")
			.arg(etaH, 2, 10, QChar('0'))
			.arg(etaM, 2, 10, QChar('0'))
			.arg(etaS, 2, 10, QChar('0')));
	}
}

void MonitoringDashboard::onJobStarted(const QString &jobId)
{
	activeJobId_ = jobId;
	jobStartTime_ = QDateTime::currentDateTime();
	progressBar_->setValue(0);
	progressLabel_->setText(QStringLiteral("Job starting..."));
	etaLabel_->setText(QStringLiteral("ETA: --:--:--"));
	elapsedLabel_->setText(QStringLiteral("Elapsed: 00:00:00"));
	elapsedTimer_->start();
}

void MonitoringDashboard::onJobFinished(const QString &jobId, bool success,
                                         const QString &message)
{
	Q_UNUSED(jobId);
	elapsedTimer_->stop();
	activeJobId_.clear();

	if (success) {
		progressBar_->setValue(100);
		progressLabel_->setText(QStringLiteral("Job completed: %1").arg(message));
	} else {
		progressLabel_->setText(QStringLiteral("Job failed: %1").arg(message));
	}

	refreshHistoryTable();
	refreshStats();
}

void MonitoringDashboard::updateElapsedTime()
{
	if (jobStartTime_.isNull()) return;
	const qint64 sec = jobStartTime_.secsTo(QDateTime::currentDateTime());
	const int h = static_cast<int>(sec / 3600);
	const int m = static_cast<int>((sec % 3600) / 60);
	const int s = static_cast<int>(sec % 60);
	elapsedLabel_->setText(QStringLiteral("Elapsed: %1:%2:%3")
		.arg(h, 2, 10, QChar('0'))
		.arg(m, 2, 10, QChar('0'))
		.arg(s, 2, 10, QChar('0')));
}

// ---------------------------------------------------------------------------
// Refresh
// ---------------------------------------------------------------------------

void MonitoringDashboard::refreshHistoryTable()
{
	const auto records = JobHistory::instance().recentRecords(20);
	historyTable_->setRowCount(records.size());

	for (int i = 0; i < records.size(); ++i) {
		const auto &r = records[i];

		// File name (just base name)
		const QString baseName = r.fileName.isEmpty()
			? QStringLiteral("(unnamed)")
			: r.fileName.section(QChar('/'), -1).section(QChar('\\'), -1);
		historyTable_->setItem(i, 0, new QTableWidgetItem(baseName));

		// Result
		QString resultStr;
		switch (r.result) {
		case JobRecord::Result::Completed:  resultStr = QStringLiteral("OK"); break;
		case JobRecord::Result::Cancelled:  resultStr = QStringLiteral("Cancel"); break;
		case JobRecord::Result::Error:      resultStr = QStringLiteral("Error"); break;
		case JobRecord::Result::InProgress: resultStr = QStringLiteral("Active"); break;
		}
		auto *resultItem = new QTableWidgetItem(resultStr);
		if (r.result == JobRecord::Result::Completed)
			resultItem->setForeground(QColor(100, 230, 120));
		else if (r.result == JobRecord::Result::Error)
			resultItem->setForeground(QColor(255, 120, 120));
		historyTable_->setItem(i, 1, resultItem);

		// Duration
		const int sec = static_cast<int>(r.durationSeconds);
		const int min = sec / 60;
		historyTable_->setItem(i, 2, new QTableWidgetItem(
			QStringLiteral("%1:%2").arg(min).arg(sec % 60, 2, 10, QChar('0'))));

		// Date
		historyTable_->setItem(i, 3, new QTableWidgetItem(
			r.startTime.toString(QStringLiteral("MM/dd HH:mm"))));

		historyTable_->setRowHeight(i, 20);
	}
}

void MonitoringDashboard::refreshStats()
{
	const auto s = JobHistory::instance().summaryStats();
	statsLabel_->setText(QStringLiteral(
		"Total: %1 jobs | OK: %2 | Fail: %3 | Cancel: %4\n"
		"Run time: %5h | Avg: %6 min")
		.arg(s.totalJobs)
		.arg(s.completedJobs)
		.arg(s.failedJobs)
		.arg(s.cancelledJobs)
		.arg(s.totalRunTimeHours, 0, 'f', 1)
		.arg(s.averageJobMinutes, 0, 'f', 1));
	updateSuccessRate();
}

void MonitoringDashboard::onClearHistory()
{
	auto answer = QMessageBox::question(this, QStringLiteral("Clear History"),
		QStringLiteral("Clear all job history? This cannot be undone."),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;

	JobHistory::instance().clear();
	refreshHistoryTable();
	refreshStats();
}

void MonitoringDashboard::onExportHistory()
{
	const QString path = QFileDialog::getSaveFileName(this,
		QStringLiteral("Export Job History"),
		QStringLiteral("job_history.csv"),
		QStringLiteral("CSV Files (*.csv)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Export Failed"),
			QStringLiteral("Could not write to file."));
		return;
	}

	QTextStream out(&f);
	out << QStringLiteral("File,Result,Duration (s),Date\n");
	const auto records = JobHistory::instance().recentRecords(10000);
	for (const auto &r : records) {
		QString resultStr;
		switch (r.result) {
		case JobRecord::Result::Completed:  resultStr = QStringLiteral("Completed"); break;
		case JobRecord::Result::Cancelled:  resultStr = QStringLiteral("Cancelled"); break;
		case JobRecord::Result::Error:      resultStr = QStringLiteral("Error"); break;
		case JobRecord::Result::InProgress: resultStr = QStringLiteral("InProgress"); break;
		}
		out << '"' << r.fileName << QStringLiteral("\",\"")
		    << resultStr << QStringLiteral("\",\"")
		    << r.durationSeconds << QStringLiteral("\",\"")
		    << r.startTime.toString(Qt::ISODate) << QStringLiteral("\"\n");
	}
	f.close();
	if (statsLabel_)
		statsLabel_->setText(statsLabel_->text() + QStringLiteral("\nExported %1 records").arg(records.size()));
}

void MonitoringDashboard::updateSuccessRate()
{
	if (!successRateLabel_) return;
	const auto s = JobHistory::instance().summaryStats();
	if (s.totalJobs > 0) {
		const double rate = 100.0 * s.completedJobs / s.totalJobs;
		successRateLabel_->setText(QStringLiteral("%1%").arg(rate, 0, 'f', 1));
		if (rate >= 95.0)
			successRateLabel_->setStyleSheet(
				QStringLiteral("QLabel { color: rgba(100,230,120,0.9); font-size: 18px; font-weight: 700; "
				               "padding: 6px; background: rgba(100,230,120,0.06); "
				               "border: 1px solid rgba(100,230,120,0.12); border-radius: 6px; }"));
		else if (rate >= 80.0)
			successRateLabel_->setStyleSheet(
				QStringLiteral("QLabel { color: rgba(255,200,50,0.9); font-size: 18px; font-weight: 700; "
				               "padding: 6px; background: rgba(255,200,50,0.06); "
				               "border: 1px solid rgba(255,200,50,0.12); border-radius: 6px; }"));
		else
			successRateLabel_->setStyleSheet(
				QStringLiteral("QLabel { color: rgba(255,100,100,0.9); font-size: 18px; font-weight: 700; "
				               "padding: 6px; background: rgba(255,100,100,0.06); "
				               "border: 1px solid rgba(255,100,100,0.12); border-radius: 6px; }"));
	} else {
		successRateLabel_->setText(QStringLiteral("No Data"));
	}
}

void MonitoringDashboard::updateMachineState(const QString &state)
{
	if (!stateLabel_) return;
	stateLabel_->setText(QStringLiteral("State: %1").arg(state));

	QString color = QStringLiteral("rgba(200,200,210,0.7)");
	if (state == QStringLiteral("Idle"))
		color = QStringLiteral("rgba(100,230,120,0.85)");
	else if (state == QStringLiteral("Run"))
		color = QStringLiteral("rgba(100,200,255,0.85)");
	else if (state == QStringLiteral("Hold"))
		color = QStringLiteral("rgba(255,200,50,0.85)");
	else if (state == QStringLiteral("Alarm") || state == QStringLiteral("Door"))
		color = QStringLiteral("rgba(255,100,100,0.85)");

	stateLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: %1; font-size: 10px; font-weight: 600; "
		"background: transparent; }").arg(color));
}

void MonitoringDashboard::addAlarm(const QString &alarm)
{
	if (!alarmLog_) return;
	const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
	alarmLog_->insertItem(0, QStringLiteral("[%1] %2").arg(ts, alarm));
	while (alarmLog_->count() > 30)
		delete alarmLog_->takeItem(alarmLog_->count() - 1);
}

} // namespace laserapp
