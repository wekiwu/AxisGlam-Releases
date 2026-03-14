// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fleet_job_router_compartment.h"
#include "fleet_manager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QSettings>
#include <QMessageBox>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(100, 180, 255);

static const char *kSectionStyle =
	"QLabel { color: rgba(100,180,255,0.50); font-size: 8px; font-weight: 700; "
	"letter-spacing: 1px; background: transparent; border: none; padding: 0px; }";

static const char *kInfoStyle =
	"QLabel { color: rgba(200,200,210,0.70); font-size: 9px; "
	"background: transparent; border: none; }";

static const char *kComboStyle =
	"QComboBox { background: rgba(255,255,255,0.06); "
	"color: rgba(200,200,210,0.85); border: 1px solid rgba(100,180,255,0.2); "
	"border-radius: 4px; font-size: 9px; padding: 3px 6px; }"
	"QComboBox::drop-down { border: none; }"
	"QComboBox QAbstractItemView { background: rgba(30,30,40,0.95); "
	"color: rgba(200,200,210,0.85); selection-background-color: rgba(100,180,255,0.3); }";

static const char *kTableStyle =
	"QTableWidget { background: rgba(0,0,0,0.2); "
	"color: rgba(200,200,210,0.85); border: 1px solid rgba(100,180,255,0.12); "
	"border-radius: 4px; font-size: 9px; gridline-color: rgba(100,180,255,0.08); } "
	"QHeaderView::section { background: rgba(100,180,255,0.1); "
	"color: rgba(100,180,255,0.7); font-size: 8px; font-weight: 700; "
	"border: none; padding: 3px 6px; } "
	"QTableWidget::item { padding: 2px 4px; } "
	"QTableWidget::item:selected { background: rgba(100,180,255,0.2); }";

static const char *kBtnStyle =
	"QPushButton { background: rgba(100,180,255,0.15); "
	"color: rgba(100,180,255,0.85); border: 1px solid rgba(100,180,255,0.3); "
	"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 4px 12px; }"
	"QPushButton:hover { background: rgba(100,180,255,0.25); }"
	"QPushButton:disabled { color: rgba(100,180,255,0.3); "
	"border-color: rgba(100,180,255,0.1); }";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ─── Construction ───────────────────────────────────────────────────────────

FleetJobRouterCompartment::FleetJobRouterCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("JOB ROUTING"), kAccent, 320, 500);
	createContent();

	// Restore persisted settings
	QSettings settings;
	settings.beginGroup(QStringLiteral("FleetJobRouter"));
	if (strategyCombo_) strategyCombo_->setCurrentIndex(settings.value(QStringLiteral("strategy"), 1).toInt());
	if (batchSizeSpin_) batchSizeSpin_->setValue(settings.value(QStringLiteral("batchSize"), 10).toInt());
	settings.endGroup();
}

void FleetJobRouterCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupStrategySection();
	layout->addSpacing(6);
	setupUtilizationSection();
	layout->addSpacing(6);
	setupRouteSection();
	layout->addStretch();
}

// ─── Strategy ───────────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setupStrategySection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("ROUTING STRATEGY"), getContentWidget()));
	layout->addSpacing(2);

	strategyCombo_ = new QComboBox(getContentWidget());
	strategyCombo_->addItem(QStringLiteral("Round Robin"), static_cast<int>(RoutingStrategy::RoundRobin));
	strategyCombo_->addItem(QStringLiteral("Least Busy"), static_cast<int>(RoutingStrategy::LeastBusy));
	strategyCombo_->addItem(QStringLiteral("Preferred Machine"), static_cast<int>(RoutingStrategy::Preferred));
	strategyCombo_->addItem(QStringLiteral("Type Match"), static_cast<int>(RoutingStrategy::TypeMatch));
	strategyCombo_->setCurrentIndex(1); // Default: LeastBusy
	strategyCombo_->setStyleSheet(QLatin1String(kComboStyle));
	strategyCombo_->setToolTip(QStringLiteral("Select the strategy used to assign jobs to machines"));
	connect(strategyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &FleetJobRouterCompartment::onStrategyChanged);
	connect(strategyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, [](int index) {
		QSettings s;
		s.setValue(QStringLiteral("FleetJobRouter/strategy"), index);
	});
	layout->addWidget(strategyCombo_);

	strategyDescLabel_ = new QLabel(getContentWidget());
	strategyDescLabel_->setWordWrap(true);
	strategyDescLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(200,200,210,0.55); font-size: 8px; "
		               "font-style: italic; background: transparent; border: none; }"));
	strategyDescLabel_->setText(QStringLiteral("Routes to the machine with the shortest job queue."));
	layout->addWidget(strategyDescLabel_);

	preferredMachineCombo_ = new QComboBox(getContentWidget());
	preferredMachineCombo_->setStyleSheet(QLatin1String(kComboStyle));
	preferredMachineCombo_->setToolTip(QStringLiteral("Select the preferred machine for the Preferred routing strategy"));
	preferredMachineCombo_->setVisible(false);
	connect(preferredMachineCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, [this](int) {
		if (router_ && preferredMachineCombo_)
			router_->setPreferredSession(preferredMachineCombo_->currentData().toString());
	});
	layout->addWidget(preferredMachineCombo_);
}

void FleetJobRouterCompartment::onStrategyChanged(int index)
{
	if (!router_ || index < 0) return;
	const auto strategy = static_cast<RoutingStrategy>(strategyCombo_->itemData(index).toInt());
	router_->setStrategy(strategy);

	// Show preferred machine combo only for Preferred strategy
	// Update strategy description
	if (strategyDescLabel_) {
		static const QStringList descs = {
			QStringLiteral("Cycles through machines sequentially, distributing work evenly."),
			QStringLiteral("Routes to the machine with the shortest job queue."),
			QStringLiteral("Uses a preferred machine, falls back to least-busy."),
			QStringLiteral("Matches machines by type and capabilities.")
		};
		strategyDescLabel_->setText(descs.value(index));
	}

	const bool isPreferred = (strategy == RoutingStrategy::Preferred);
	if (preferredMachineCombo_) {
		preferredMachineCombo_->setVisible(isPreferred);
		if (isPreferred && fleet_) {
			preferredMachineCombo_->blockSignals(true);
			preferredMachineCombo_->clear();
			for (auto *s : fleet_->allSessions())
				preferredMachineCombo_->addItem(s->label(), s->id());
			preferredMachineCombo_->blockSignals(false);
		}
	}
}

// ─── Utilisation ────────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setupUtilizationSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("MACHINE UTILIZATION"), getContentWidget()));
	layout->addSpacing(2);

	utilizationTable_ = new QTableWidget(0, 4, getContentWidget());
	utilizationTable_->setHorizontalHeaderLabels({
		QStringLiteral("Machine"), QStringLiteral("Status"),
		QStringLiteral("Queue"), QStringLiteral("Util%")
	});
	utilizationTable_->horizontalHeader()->setStretchLastSection(true);
	utilizationTable_->verticalHeader()->setVisible(false);
	utilizationTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	utilizationTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	utilizationTable_->setMaximumHeight(130);
	utilizationTable_->setStyleSheet(QLatin1String(kTableStyle));
	utilizationTable_->setToolTip(QStringLiteral("Machine utilization overview — shows status, queue depth, and load"));
	layout->addWidget(utilizationTable_);
}

void FleetJobRouterCompartment::refreshUtilization()
{
	if (!utilizationTable_ || !router_) return;

	const auto utils = router_->utilization(MachineCategory::LaserEngraver, true);
	utilizationTable_->setRowCount(0);

	for (int row = 0; row < utils.size(); ++row) {
		const auto &u = utils[row];
		utilizationTable_->insertRow(row);

		QString status;
		if (!u.connected)
			status = QStringLiteral("Offline");
		else if (u.busy)
			status = QStringLiteral("Running");
		else
			status = QStringLiteral("Idle");

		const int utilPct = (u.connected && u.busy) ? 100 : (u.connected ? 0 : -1);
		const QString utilText = (utilPct >= 0)
			? QStringLiteral("%1%").arg(utilPct)
			: QStringLiteral("—");

		utilizationTable_->setItem(row, 0, new QTableWidgetItem(u.label));
		utilizationTable_->setItem(row, 1, new QTableWidgetItem(status));
		utilizationTable_->setItem(row, 2, new QTableWidgetItem(QString::number(u.queueDepth)));
		utilizationTable_->setItem(row, 3, new QTableWidgetItem(utilText));
	}

	if (utils.isEmpty()) {
		utilizationTable_->insertRow(0);
		auto *item = new QTableWidgetItem(QStringLiteral("No machines configured"));
		utilizationTable_->setItem(0, 0, item);
		utilizationTable_->setSpan(0, 0, 1, 4);
	}

	// Update queue summary
	if (queueSummaryLabel_) {
		int totalQueued = 0;
		int machinesAvailable = 0;
		for (const auto &u : utils) {
			totalQueued += u.queueDepth;
			if (u.connected && !u.busy)
				++machinesAvailable;
		}
		queueSummaryLabel_->setText(QStringLiteral("%1 jobs queued | %2 machines idle")
			.arg(totalQueued).arg(machinesAvailable));
	}
}

// ─── Route action ───────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setupRouteSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("ACTIONS"), getContentWidget()));
	layout->addSpacing(2);

	auto *row1 = new QHBoxLayout();
	row1->setSpacing(4);

	routeJobBtn_ = new QPushButton(QStringLiteral("Route Current Job"), getContentWidget());
	routeJobBtn_->setFixedHeight(28);
	routeJobBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(100,180,255,0.20); "
		"color: rgba(180,220,255,0.95); border: 1px solid rgba(100,180,255,0.4); "
		"border-radius: 5px; font-size: 10px; font-weight: 700; padding: 4px 12px; }"
		"QPushButton:hover { background: rgba(100,180,255,0.30); }"));
	routeJobBtn_->setToolTip(QStringLiteral("Route the current job to the best available machine"));
	routeJobBtn_->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
	connect(routeJobBtn_, &QPushButton::clicked, this, &FleetJobRouterCompartment::onRouteJob);
	row1->addWidget(routeJobBtn_);

	routeBtn_ = new QPushButton(QStringLiteral("Refresh"), getContentWidget());
	routeBtn_->setFixedHeight(28);
	routeBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	routeBtn_->setToolTip(QStringLiteral("Refresh machine utilization data"));
	connect(routeBtn_, &QPushButton::clicked, this, &FleetJobRouterCompartment::refreshUtilization);
	row1->addWidget(routeBtn_);

	layout->addLayout(row1);

	layout->addSpacing(4);

	// Batch distribution
	layout->addWidget(makeSectionLabel(QStringLiteral("BATCH DISTRIBUTION"), getContentWidget()));
	layout->addSpacing(2);

	auto *batchRow = new QHBoxLayout();
	batchRow->setSpacing(4);
	auto *batchLabel = new QLabel(QStringLiteral("Parts:"), getContentWidget());
	batchLabel->setStyleSheet(QLatin1String(kInfoStyle));
	batchRow->addWidget(batchLabel);

	batchSizeSpin_ = new QSpinBox(getContentWidget());
	batchSizeSpin_->setRange(1, 99999);
	batchSizeSpin_->setValue(10);
	batchSizeSpin_->setStyleSheet(
		QStringLiteral("QSpinBox { background: rgba(255,255,255,0.06); "
		"color: rgba(200,200,210,0.85); border: 1px solid rgba(100,180,255,0.2); "
		"border-radius: 4px; font-size: 9px; padding: 2px 4px; }"));
	batchSizeSpin_->setToolTip(QStringLiteral("Number of parts to distribute across the fleet"));
	connect(batchSizeSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int val) {
		QSettings s;
		s.setValue(QStringLiteral("FleetJobRouter/batchSize"), val);
	});
	batchRow->addWidget(batchSizeSpin_);

	distributeBatchBtn_ = new QPushButton(QStringLiteral("Distribute"), getContentWidget());
	distributeBatchBtn_->setFixedHeight(24);
	distributeBatchBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	distributeBatchBtn_->setToolTip(QStringLiteral("Distribute batch parts evenly across available machines"));
	connect(distributeBatchBtn_, &QPushButton::clicked, this, &FleetJobRouterCompartment::onDistributeBatch);
	batchRow->addWidget(distributeBatchBtn_);
	layout->addLayout(batchRow);

	layout->addSpacing(4);

	// Queue summary
	queueSummaryLabel_ = new QLabel(getContentWidget());
	queueSummaryLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	queueSummaryLabel_->setWordWrap(true);
	layout->addWidget(queueSummaryLabel_);

	// Status
	routeStatusLabel_ = new QLabel(getContentWidget());
	routeStatusLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	routeStatusLabel_->setWordWrap(true);
	layout->addWidget(routeStatusLabel_);
}

// ─── Connections ────────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setRouter(FleetJobRouter *router)
{
	router_ = router;
	if (!router_) return;

	connect(router_, &FleetJobRouter::jobRouted,
	        this, [this](const QString &sessionId, const QString &) {
		if (routeStatusLabel_)
			routeStatusLabel_->setText(QStringLiteral("Job routed to %1").arg(sessionId));
		refreshUtilization();
	});
	connect(router_, &FleetJobRouter::batchDistributed,
	        this, [this](const QString &, int count) {
		if (routeStatusLabel_)
			routeStatusLabel_->setText(QStringLiteral("%1 parts distributed").arg(count));
		refreshUtilization();
	});
	connect(router_, &FleetJobRouter::routingFailed,
	        this, [this](const QString &reason) {
		if (routeStatusLabel_)
			routeStatusLabel_->setText(QStringLiteral("Routing failed: %1").arg(reason));
	});
	connect(router_, &FleetJobRouter::strategyChanged,
	        this, [this](RoutingStrategy s) {
		if (strategyCombo_)
			strategyCombo_->setCurrentIndex(static_cast<int>(s));
	});

	refreshUtilization();
}

void FleetJobRouterCompartment::setFleetManager(FleetManager *mgr)
{
	fleet_ = mgr;
	if (!fleet_) return;

	connect(fleet_, &FleetManager::sessionAdded, this, [this](const QString &) {
		refreshUtilization();
	});
	connect(fleet_, &FleetManager::sessionRemoved, this, [this](const QString &) {
		refreshUtilization();
	});
	connect(fleet_, &FleetManager::anySessionConnectionChanged,
	        this, [this](const QString &, bool) {
		refreshUtilization();
	});
	connect(fleet_, &FleetManager::anySessionJobProgress,
	        this, [this](const QString &, int, int) {
		refreshUtilization();
	});

	refreshUtilization();
}

void FleetJobRouterCompartment::onRouteJob()
{
	if (!router_) {
		if (routeStatusLabel_)
			routeStatusLabel_->setText(QStringLiteral("No router configured"));
		return;
	}
	emit routeJobRequested(QString());
	if (routeStatusLabel_)
		routeStatusLabel_->setText(QStringLiteral("Routing job..."));
}

void FleetJobRouterCompartment::onDistributeBatch()
{
	if (!router_) {
		if (routeStatusLabel_)
			routeStatusLabel_->setText(QStringLiteral("No router configured"));
		return;
	}
	const int count = batchSizeSpin_ ? batchSizeSpin_->value() : 1;
	if (count > 50) {
		auto answer = QMessageBox::question(this, QStringLiteral("Distribute Batch"),
			QStringLiteral("Distribute %1 parts across the fleet?").arg(count),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (answer != QMessageBox::Yes) return;
	}
	// Route individual jobs for each part in the batch
	int routed = 0;
	for (int i = 0; i < count; ++i) {
		QueuedJob job;
		job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		job.name = QStringLiteral("Batch part %1/%2").arg(i + 1).arg(count);
		const QString sid = router_->routeJob(job);
		if (!sid.isEmpty()) ++routed;
	}
	if (routeStatusLabel_)
		routeStatusLabel_->setText(QStringLiteral("Distributed %1/%2 parts across fleet.").arg(routed).arg(count));
}

} // namespace laserapp
