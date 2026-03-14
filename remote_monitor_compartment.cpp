// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "remote_monitor_compartment.h"
#include "fleet_manager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QSettings>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(180, 130, 255);

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(180, 130, 255, 0.50); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kPrimaryButtonStyle =
	"QPushButton { "
	"  color: rgba(220, 200, 255, 0.95); "
	"  background: rgba(180, 130, 255, 0.20); "
	"  border: 1px solid rgba(180, 130, 255, 0.40); "
	"  border-radius: 5px; "
	"  padding: 6px 10px; "
	"  font-size: 10px; "
	"  font-weight: 700; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(180, 130, 255, 0.30); "
	"  border: 1px solid rgba(180, 130, 255, 0.55); "
	"}";

static const char *kInfoLabelStyle =
	"QLabel { "
	"  color: rgba(200, 200, 210, 0.70); "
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

RemoteMonitorCompartment::RemoteMonitorCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("REMOTE MONITOR"), kAccent, 320, 400);
	createContent();
}

void RemoteMonitorCompartment::setServer(RemoteMonitorServer *server)
{
	server_ = server;

	if (server_) {
		connect(server_, &RemoteMonitorServer::started,
		        this, &RemoteMonitorCompartment::updateServerUI);
		connect(server_, &RemoteMonitorServer::stopped,
		        this, &RemoteMonitorCompartment::updateServerUI);
		connect(server_, &RemoteMonitorServer::started, this, [this]() {
			serverStartTime_ = QDateTime::currentDateTime();
			if (!uptimeTimer_) {
				uptimeTimer_ = new QTimer(this);
				uptimeTimer_->setInterval(1000);
				connect(uptimeTimer_, &QTimer::timeout, this, &RemoteMonitorCompartment::updateUptime);
			}
			uptimeTimer_->start();
			addLogEntry(QStringLiteral("Server started on port %1").arg(server_->port()));
		});
		connect(server_, &RemoteMonitorServer::stopped, this, [this]() {
			if (uptimeTimer_) uptimeTimer_->stop();
			if (uptimeLabel_) uptimeLabel_->setText(QStringLiteral("Uptime: \u2014"));
			addLogEntry(QStringLiteral("Server stopped"));
		});
		connect(server_, &RemoteMonitorServer::clientConnected,
		        this, [this](const QString &addr) {
			refreshClientList();
			addLogEntry(QStringLiteral("+ %1 connected").arg(addr));
		});
		connect(server_, &RemoteMonitorServer::clientDisconnected,
		        this, [this](const QString &addr) {
			refreshClientList();
			addLogEntry(QStringLiteral("- %1 disconnected").arg(addr));
		});
	}

	updateServerUI();
}

void RemoteMonitorCompartment::setFleetManager(FleetManager *fleet)
{
	fleet_ = fleet;

	if (fleet_) {
		connect(fleet_, &FleetManager::fleetStatusChanged,
		        this, [this](const FleetManager::FleetStatus &) {
			updateFleetSummary();
		});
		connect(fleet_, &FleetManager::sessionAdded,
		        this, [this](const QString &) { updateFleetSummary(); });
		connect(fleet_, &FleetManager::sessionRemoved,
		        this, [this](const QString &) { updateFleetSummary(); });
	}

	if (fleetSection_)
		fleetSection_->setVisible(fleet_ != nullptr);
	updateFleetSummary();
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void RemoteMonitorCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupServerControls();

	layout->addSpacing(6);

	setupClientList();

	layout->addSpacing(6);

	setupFleetSummary();

	layout->addStretch();

	updateServerUI();
}

void RemoteMonitorCompartment::setupServerControls()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("SERVER STATUS"), getContentWidget()));
	layout->addSpacing(2);

	statusLabel_ = new QLabel(QStringLiteral("Stopped"));
	statusLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,120,120,0.85); font-weight: 600; font-size: 10px; "
		               "padding: 3px 8px; background: rgba(255,100,100,0.08); "
		               "border: 1px solid rgba(255,100,100,0.15); border-radius: 4px; }"));
	layout->addWidget(statusLabel_);

	layout->addSpacing(6);

	layout->addWidget(makeSectionLabel(QStringLiteral("CONFIGURATION"), getContentWidget()));
	layout->addSpacing(2);

	auto *portRow = new QHBoxLayout();
	portRow->setContentsMargins(0, 0, 0, 0);
	auto *portLabel = new QLabel(QStringLiteral("Port:"));
	portLabel->setStyleSheet(QLatin1String(kInfoLabelStyle));

	portSpin_ = new QSpinBox();
	portSpin_->setRange(1024, 65535);
	portSpin_->setValue(QSettings().value(QStringLiteral("remoteMonitor/port"), 8765).toInt());
	portSpin_->setStyleSheet(
		QStringLiteral("QSpinBox { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(180,130,255,0.18); "
		               "border-radius: 3px; padding: 2px 4px; font-size: 10px; }"));
	portSpin_->setToolTip(QStringLiteral("WebSocket server port number"));
	connect(portSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int val) {
		QSettings s;
		s.setValue(QStringLiteral("remoteMonitor/port"), val);
	});

	portRow->addWidget(portLabel);
	portRow->addWidget(portSpin_, 1);
	layout->addLayout(portRow);

	layout->addSpacing(4);

	toggleBtn_ = new QPushButton(QStringLiteral("Start Server"));
	toggleBtn_->setStyleSheet(QLatin1String(kPrimaryButtonStyle));
	toggleBtn_->setCursor(Qt::PointingHandCursor);
	toggleBtn_->setMinimumHeight(32);
	toggleBtn_->setToolTip(QStringLiteral("Start or stop the WebSocket monitoring server"));
	connect(toggleBtn_, &QPushButton::clicked,
	        this, &RemoteMonitorCompartment::onToggleServer);
	layout->addWidget(toggleBtn_);

	autoStartCheck_ = new QCheckBox(QStringLiteral("Auto-start server on launch"), getContentWidget());
	autoStartCheck_->setStyleSheet(
		QStringLiteral("QCheckBox { color: rgba(200,200,210,0.7); font-size: 9px; }"
		               "QCheckBox::indicator { width: 14px; height: 14px; }"));
	autoStartCheck_->setToolTip(QStringLiteral("Automatically start server when application launches"));
	layout->addWidget(autoStartCheck_);
	{
		QSettings settings;
		autoStartCheck_->setChecked(settings.value(QStringLiteral("remoteMonitor/autoStart"), false).toBool());
	}
	connect(autoStartCheck_, &QCheckBox::toggled, this, [](bool checked) {
		QSettings s;
		s.setValue(QStringLiteral("remoteMonitor/autoStart"), checked);
	});

	uptimeLabel_ = new QLabel(QStringLiteral("Uptime: \u2014"), getContentWidget());
	uptimeLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	layout->addWidget(uptimeLabel_);
}

void RemoteMonitorCompartment::setupClientList()
{
	auto *layout = contentLayout();

	clientsHeader_ = new QLabel(QStringLiteral("CLIENTS (0)"));
	clientsHeader_->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(clientsHeader_);
	layout->addSpacing(2);

	clientList_ = new QListWidget();
	clientList_->setMaximumHeight(100);
	clientList_->setStyleSheet(
		QStringLiteral("QListWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(180,130,255,0.12); "
		               "border-radius: 4px; font-size: 9px; } "
		               "QListWidget::item { padding: 2px 6px; } "
		               "QListWidget::item:selected { background: rgba(180,130,255,0.2); }"));
	layout->addWidget(clientList_);

	kickBtn_ = new QPushButton(QStringLiteral("Kick Selected"), getContentWidget());
	kickBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,100,100,0.12); "
		"color: rgba(255,150,150,0.85); border: 1px solid rgba(255,100,100,0.25); "
		"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 3px 8px; }"
		"QPushButton:hover { background: rgba(255,100,100,0.2); }"
		"QPushButton:disabled { color: rgba(255,100,100,0.3); }"));
	kickBtn_->setToolTip(QStringLiteral("Disconnect selected client (restarts server)"));
	kickBtn_->setEnabled(false);
	connect(kickBtn_, &QPushButton::clicked, this, &RemoteMonitorCompartment::onKickClient);
	layout->addWidget(kickBtn_);

	connect(clientList_, &QListWidget::itemSelectionChanged, this, [this]() {
		if (kickBtn_)
			kickBtn_->setEnabled(!clientList_->selectedItems().isEmpty());
	});
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void RemoteMonitorCompartment::onToggleServer()
{
	if (!server_)
		return;

	if (server_->isListening()) {
		if (server_->clientCount() > 0) {
			auto answer = QMessageBox::question(this, QStringLiteral("Stop Server"),
				QStringLiteral("Stop server? %1 connected client(s) will be disconnected.")
					.arg(server_->clientCount()),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (answer != QMessageBox::Yes) return;
		}
		server_->stop();
	} else {
		server_->start(static_cast<quint16>(portSpin_->value()));
	}

	updateServerUI();
}

void RemoteMonitorCompartment::updateServerUI()
{
	const bool listening = server_ && server_->isListening();

	if (listening) {
		statusLabel_->setText(QStringLiteral("Listening on port %1")
			.arg(server_->port()));
		statusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(100,230,120,0.9); font-weight: 600; font-size: 10px; "
			               "padding: 3px 8px; background: rgba(100,230,120,0.08); "
			               "border: 1px solid rgba(100,230,120,0.15); border-radius: 4px; }"));
		toggleBtn_->setText(QStringLiteral("Stop Server"));
		portSpin_->setEnabled(false);
	} else {
		statusLabel_->setText(QStringLiteral("Stopped"));
		statusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(255,120,120,0.85); font-weight: 600; font-size: 10px; "
			               "padding: 3px 8px; background: rgba(255,100,100,0.08); "
			               "border: 1px solid rgba(255,100,100,0.15); border-radius: 4px; }"));
		toggleBtn_->setText(QStringLiteral("Start Server"));
		portSpin_->setEnabled(true);
	}

	refreshClientList();
}

void RemoteMonitorCompartment::refreshClientList()
{
	clientList_->clear();

	if (!server_) {
		clientsHeader_->setText(QStringLiteral("CLIENTS (0)"));
		return;
	}

	const auto addresses = server_->clientAddresses();
	clientsHeader_->setText(QStringLiteral("CLIENTS (%1)").arg(addresses.size()));

	for (const auto &addr : addresses)
		clientList_->addItem(addr);
}

void RemoteMonitorCompartment::setupFleetSummary()
{
	auto *layout = contentLayout();

	fleetSection_ = new QWidget(getContentWidget());
	auto *fleetLayout = new QVBoxLayout(fleetSection_);
	fleetLayout->setContentsMargins(0, 0, 0, 0);
	fleetLayout->setSpacing(2);

	fleetLayout->addWidget(makeSectionLabel(QStringLiteral("FLEET STATUS"), fleetSection_));

	fleetSummaryLabel_ = new QLabel(QStringLiteral("No fleet configured"), fleetSection_);
	fleetSummaryLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	fleetSummaryLabel_->setWordWrap(true);
	fleetLayout->addWidget(fleetSummaryLabel_);

	fleetSection_->setVisible(fleet_ != nullptr);
	layout->addWidget(fleetSection_);

	// Connection log
	layout->addSpacing(6);
	layout->addWidget(makeSectionLabel(QStringLiteral("CONNECTION LOG"), getContentWidget()));
	layout->addSpacing(2);

	connectionLog_ = new QListWidget(getContentWidget());
	connectionLog_->setMaximumHeight(80);
	connectionLog_->setStyleSheet(
		QStringLiteral("QListWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.65); border: 1px solid rgba(180,130,255,0.12); "
		               "border-radius: 4px; font-size: 8px; font-family: 'Consolas', monospace; } "
		               "QListWidget::item { padding: 1px 4px; }"));
	layout->addWidget(connectionLog_);
}

void RemoteMonitorCompartment::updateFleetSummary()
{
	if (!fleetSummaryLabel_) return;

	if (!fleet_) {
		fleetSummaryLabel_->setText(QStringLiteral("No fleet configured"));
		return;
	}

	const auto status = fleet_->fleetStatus();
	if (status.totalMachines == 0) {
		fleetSummaryLabel_->setText(QStringLiteral("No machines configured"));
		return;
	}

	QStringList parts;
	parts.append(QStringLiteral("%1 total").arg(status.totalMachines));
	parts.append(QStringLiteral("%1 connected").arg(status.connectedMachines));
	if (status.busyMachines > 0)
		parts.append(QStringLiteral("%1 running").arg(status.busyMachines));
	if (status.errorMachines > 0)
		parts.append(QStringLiteral("%1 error").arg(status.errorMachines));

	fleetSummaryLabel_->setText(parts.join(QStringLiteral(" | ")));
}

void RemoteMonitorCompartment::onKickClient()
{
	if (!server_ || !clientList_) return;
	auto items = clientList_->selectedItems();
	if (items.isEmpty()) return;

	const QString addr = items.first()->text();
	// No per-client disconnect API — restart server to drop all
	const quint16 p = server_->port();
	server_->stop();
	server_->start(p);
	addLogEntry(QStringLiteral("Kicked (server restart): %1").arg(addr));
}

void RemoteMonitorCompartment::addLogEntry(const QString &entry)
{
	if (!connectionLog_) return;
	const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
	connectionLog_->insertItem(0, QStringLiteral("[%1] %2").arg(timestamp, entry));
	while (connectionLog_->count() > 50)
		delete connectionLog_->takeItem(connectionLog_->count() - 1);
}

void RemoteMonitorCompartment::updateUptime()
{
	if (!uptimeLabel_ || serverStartTime_.isNull()) return;
	const qint64 sec = serverStartTime_.secsTo(QDateTime::currentDateTime());
	const int h = static_cast<int>(sec / 3600);
	const int m = static_cast<int>((sec % 3600) / 60);
	const int s = static_cast<int>(sec % 60);
	uptimeLabel_->setText(QStringLiteral("Uptime: %1:%2:%3")
		.arg(h, 2, 10, QChar('0'))
		.arg(m, 2, 10, QChar('0'))
		.arg(s, 2, 10, QChar('0')));
}

} // namespace laserapp
