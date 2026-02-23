#pragma once
// remote_monitor_compartment.h — UI for controlling the remote monitor server.
//
// Provides a server start/stop toggle, port configuration,
// and a list of currently connected clients.

#include "canvas_compartment.h"
#include "remote_monitor_server.h"

#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QListWidget>

namespace laserapp {

class RemoteMonitorCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit RemoteMonitorCompartment(QWidget *parent = nullptr);

	/// Set the remote monitor server to control.
	void setServer(RemoteMonitorServer *server);

protected:
	void createContent() override;

private:
	void setupServerControls();
	void setupClientList();

	void onToggleServer();
	void updateServerUI();
	void refreshClientList();

	RemoteMonitorServer *server_ = nullptr;

	// Server controls
	QLabel *statusLabel_ = nullptr;
	QSpinBox *portSpin_ = nullptr;
	QPushButton *toggleBtn_ = nullptr;

	// Client list
	QLabel *clientsHeader_ = nullptr;
	QListWidget *clientList_ = nullptr;
};

} // namespace laserapp
