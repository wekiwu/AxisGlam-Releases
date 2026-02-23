#include "pch.h"
#include "fleet_job_router_compartment.h"
#include "fleet_manager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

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

static const char *kListStyle =
	"QListWidget { background: rgba(0,0,0,0.2); "
	"color: rgba(200,200,210,0.85); border: 1px solid rgba(100,180,255,0.12); "
	"border-radius: 4px; font-size: 9px; } "
	"QListWidget::item { padding: 3px 6px; }";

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
	connect(strategyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &FleetJobRouterCompartment::onStrategyChanged);
	layout->addWidget(strategyCombo_);
}

void FleetJobRouterCompartment::onStrategyChanged(int index)
{
	if (!router_ || index < 0) return;
	const auto strategy = static_cast<RoutingStrategy>(strategyCombo_->itemData(index).toInt());
	router_->setStrategy(strategy);
}

// ─── Utilisation ────────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setupUtilizationSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("MACHINE UTILIZATION"), getContentWidget()));
	layout->addSpacing(2);

	utilizationList_ = new QListWidget(getContentWidget());
	utilizationList_->setMaximumHeight(130);
	utilizationList_->setStyleSheet(QLatin1String(kListStyle));
	layout->addWidget(utilizationList_);
}

void FleetJobRouterCompartment::refreshUtilization()
{
	if (!utilizationList_ || !router_) return;
	utilizationList_->clear();

	const auto utils = router_->utilization(MachineCategory::LaserEngraver, true);
	for (const auto &u : utils) {
		QString status;
		if (!u.connected)
			status = QStringLiteral("Offline");
		else if (u.busy)
			status = QStringLiteral("Running");
		else
			status = QStringLiteral("Idle");

		const QString text = QStringLiteral("%1  [%2]  Queue: %3")
			.arg(u.label, status)
			.arg(u.queueDepth);
		utilizationList_->addItem(text);
	}

	if (utils.isEmpty())
		utilizationList_->addItem(QStringLiteral("No machines configured"));
}

// ─── Route action ───────────────────────────────────────────────────────────

void FleetJobRouterCompartment::setupRouteSection()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("ACTIONS"), getContentWidget()));
	layout->addSpacing(2);

	auto *row = new QHBoxLayout();
	row->setSpacing(6);

	routeBtn_ = new QPushButton(QStringLiteral("Refresh"), getContentWidget());
	routeBtn_->setFixedHeight(24);
	routeBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	connect(routeBtn_, &QPushButton::clicked, this, &FleetJobRouterCompartment::refreshUtilization);
	row->addWidget(routeBtn_);

	row->addStretch();
	layout->addLayout(row);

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

} // namespace laserapp
