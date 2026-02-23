#pragma once
// fleet_job_router_compartment.h — UI for fleet job routing.
//
// Shows routing strategy selector, machine utilisation table,
// and a quick-route form for distributing jobs across the fleet.

#include "canvas_compartment.h"
#include "fleet_job_router.h"

#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QListWidget>
#include <QProgressBar>

namespace laserapp {

class FleetJobRouter;
class FleetManager;

class FleetJobRouterCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit FleetJobRouterCompartment(QWidget *parent = nullptr);

	void setRouter(FleetJobRouter *router);
	void setFleetManager(FleetManager *mgr);

protected:
	void createContent() override;

private:
	void setupStrategySection();
	void setupUtilizationSection();
	void setupRouteSection();

	void onStrategyChanged(int index);
	void refreshUtilization();

	FleetJobRouter *router_ = nullptr;
	FleetManager *fleet_ = nullptr;

	// Strategy
	QComboBox *strategyCombo_ = nullptr;

	// Utilization
	QListWidget *utilizationList_ = nullptr;

	// Route action
	QPushButton *routeBtn_ = nullptr;
	QLabel *routeStatusLabel_ = nullptr;
};

} // namespace laserapp
