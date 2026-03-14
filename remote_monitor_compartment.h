// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// remote_monitor_compartment.h — UI for controlling the remote monitor server.
//
// Provides a server start/stop toggle, port configuration,
// a list of currently connected clients, and fleet status summary.

#include "canvas_compartment.h"
#include "remote_monitor_server.h"

#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QListWidget>
#include <QCheckBox>
#include <QTimer>
#include <QDateTime>

namespace laserapp {

class FleetManager;

class RemoteMonitorCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit RemoteMonitorCompartment(QWidget *parent = nullptr);

	/// Set the remote monitor server to control.
	void setServer(RemoteMonitorServer *server);

	/// Set the fleet manager for fleet summary display.
	void setFleetManager(FleetManager *fleet);

protected:
	void createContent() override;

private:
	void setupServerControls();
	void setupClientList();
	void setupFleetSummary();

	void onToggleServer();
	void updateServerUI();
	void refreshClientList();
	void updateFleetSummary();
	void onKickClient();
	void addLogEntry(const QString &entry);
	void updateUptime();

	RemoteMonitorServer *server_ = nullptr;
	FleetManager *fleet_ = nullptr;

	// Server controls
	QLabel *statusLabel_ = nullptr;
	QSpinBox *portSpin_ = nullptr;
	QPushButton *toggleBtn_ = nullptr;

	// Client list
	QLabel *clientsHeader_ = nullptr;
	QListWidget *clientList_ = nullptr;

	// Fleet summary
	QWidget *fleetSection_ = nullptr;
	QLabel *fleetSummaryLabel_ = nullptr;

	// Extended controls
	QCheckBox *autoStartCheck_ = nullptr;
	QPushButton *kickBtn_ = nullptr;
	QListWidget *connectionLog_ = nullptr;
	QLabel *uptimeLabel_ = nullptr;
	QTimer *uptimeTimer_ = nullptr;
	QDateTime serverStartTime_;
};

} // namespace laserapp
