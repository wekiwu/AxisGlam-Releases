// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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
#include <QTableWidget>
#include <QProgressBar>
#include <QSpinBox>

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
	void onRouteJob();
	void onDistributeBatch();

	FleetJobRouter *router_ = nullptr;
	FleetManager *fleet_ = nullptr;

	// Strategy
	QComboBox *strategyCombo_ = nullptr;
	QLabel *strategyDescLabel_ = nullptr;

	// Utilization
	QTableWidget *utilizationTable_ = nullptr;

	// Preferred machine
	QComboBox *preferredMachineCombo_ = nullptr;

	// Route action
	QPushButton *routeBtn_ = nullptr;
	QLabel *routeStatusLabel_ = nullptr;
	QPushButton *routeJobBtn_ = nullptr;
	QSpinBox *batchSizeSpin_ = nullptr;
	QPushButton *distributeBatchBtn_ = nullptr;
	QLabel *queueSummaryLabel_ = nullptr;

signals:
	void routeJobRequested(const QString &gcode);
};

} // namespace laserapp
