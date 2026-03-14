// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// monitoring_dashboard.h — Job monitoring CanvasCompartment.
//
// Shows connection status, job progress with ETA, elapsed/remaining time,
// recent job history table, and summary statistics.

#include "canvas_compartment.h"
#include "job_history.h"

#include <QLabel>
#include <QProgressBar>
#include <QTableWidget>
#include <QPushButton>
#include <QListWidget>
#include <QLineEdit>
#include <QTimer>

namespace laserapp {

class LaserController;

class MonitoringDashboard : public CanvasCompartment {
	Q_OBJECT

public:
	explicit MonitoringDashboard(QWidget *parent = nullptr);

	void setController(LaserController *ctrl);

	/// Update from controller status.
	void updateConnectionState(bool connected, const QString &machineName);

	/// Update job progress.
	void updateJobProgress(int sentLines, int totalLines);

	/// Mark job as started.
	void onJobStarted(const QString &jobId);

	/// Mark job as finished.
	void onJobFinished(const QString &jobId, bool success, const QString &message);

protected:
	void createContent() override;

private:
	void setupConnectionIndicator();
	void setupProgressSection();
	void setupHistoryTable();
	void setupStatsSection();

	void refreshHistoryTable();
	void refreshStats();
	void onClearHistory();
	void onExportHistory();
	void updateSuccessRate();
public:
	void updateMachineState(const QString &state);
	void addAlarm(const QString &alarm);

private:
	void updateElapsedTime();

	LaserController *controller_ = nullptr;
	QString activeJobId_;
	QDateTime jobStartTime_;

	// Connection
	QLabel *connectionLabel_ = nullptr;

	// Progress
	QProgressBar *progressBar_ = nullptr;
	QLabel *progressLabel_ = nullptr;
	QLabel *elapsedLabel_ = nullptr;
	QLabel *etaLabel_ = nullptr;
	QTimer *elapsedTimer_;

	// History
	QTableWidget *historyTable_ = nullptr;

	// Stats
	QLabel *statsLabel_ = nullptr;
	QLabel *stateLabel_ = nullptr;
	QLabel *successRateLabel_ = nullptr;
	QPushButton *clearHistoryBtn_ = nullptr;
	QPushButton *exportHistoryBtn_ = nullptr;
	QLineEdit *historySearchEdit_ = nullptr;
	QListWidget *alarmLog_ = nullptr;
};

} // namespace laserapp
