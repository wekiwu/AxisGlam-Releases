#include "pch.h"
#include "auxiliary_dock_widget.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"
#include "text_protocol_controller.h"
#include "auxiliary_io_controls_widget.h"
#include "auxiliary_event_bindings_widget.h"

#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

AuxiliaryDockWidget::AuxiliaryDockWidget(laserapp::AuxiliaryManager *manager, QWidget *parent)
	: QWidget(parent)
	, manager_(manager)
{
	buildUi();
	connect(manager_, &laserapp::AuxiliaryManager::devicesChanged,
			this, &AuxiliaryDockWidget::onDevicesChanged);
}

void AuxiliaryDockWidget::buildUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(6, 6, 6, 6);
	mainLayout->setSpacing(4);

	// --- Connection group ---
	auto *connGroup = new QGroupBox(QStringLiteral("Device Connection"), this);
	auto *connLayout = new QVBoxLayout(connGroup);
	connLayout->setContentsMargins(6, 6, 6, 6);
	connLayout->setSpacing(4);

	// Port selector row
	auto *portRow = new QHBoxLayout;
	portRow->addWidget(new QLabel(QStringLiteral("Port:"), this));
	portCombo_ = new QComboBox(this);
	portCombo_->setMinimumWidth(120);
	portRow->addWidget(portCombo_, 1);
	refreshBtn_ = new QPushButton(QStringLiteral("Refresh"), this);
	refreshBtn_->setFixedWidth(60);
	portRow->addWidget(refreshBtn_);
	connLayout->addLayout(portRow);

	// Baud rate row
	auto *baudRow = new QHBoxLayout;
	baudRow->addWidget(new QLabel(QStringLiteral("Baud:"), this));
	baudSpin_ = new QSpinBox(this);
	baudSpin_->setRange(9600, 2000000);
	baudSpin_->setValue(115200);
	baudSpin_->setSingleStep(9600);
	baudRow->addWidget(baudSpin_, 1);
	connLayout->addLayout(baudRow);

	// Button row
	auto *btnRow = new QHBoxLayout;
	addBtn_ = new QPushButton(QStringLiteral("Add"), this);
	removeBtn_ = new QPushButton(QStringLiteral("Remove"), this);
	connectBtn_ = new QPushButton(QStringLiteral("Connect"), this);
	disconnectBtn_ = new QPushButton(QStringLiteral("Disconnect"), this);
	btnRow->addWidget(addBtn_);
	btnRow->addWidget(removeBtn_);
	btnRow->addWidget(connectBtn_);
	btnRow->addWidget(disconnectBtn_);
	connLayout->addLayout(btnRow);

	// Status
	statusLabel_ = new QLabel(QStringLiteral("No devices"), this);
	statusLabel_->setStyleSheet(QStringLiteral("color: #999; font-size: 11px;"));
	connLayout->addWidget(statusLabel_);

	mainLayout->addWidget(connGroup);

	// --- Device list ---
	auto *devGroup = new QGroupBox(QStringLiteral("Devices"), this);
	auto *devLayout = new QVBoxLayout(devGroup);
	devLayout->setContentsMargins(6, 6, 6, 6);
	deviceList_ = new QListWidget(this);
	deviceList_->setMaximumHeight(100);
	devLayout->addWidget(deviceList_);
	mainLayout->addWidget(devGroup);

	// --- Tabs ---
	tabWidget_ = new QTabWidget(this);
	auto *ioWidget = new AuxiliaryIOControlsWidget(manager_, this);
	auto *bindWidget = new AuxiliaryEventBindingsWidget(manager_, this);
	tabWidget_->addTab(ioWidget, QStringLiteral("I/O Controls"));
	tabWidget_->addTab(bindWidget, QStringLiteral("Event Bindings"));
	mainLayout->addWidget(tabWidget_, 1);

	// Connections
	connect(refreshBtn_, &QPushButton::clicked, this, &AuxiliaryDockWidget::refreshPortList);
	connect(addBtn_, &QPushButton::clicked, this, &AuxiliaryDockWidget::onAddDevice);
	connect(removeBtn_, &QPushButton::clicked, this, &AuxiliaryDockWidget::onRemoveDevice);
	connect(connectBtn_, &QPushButton::clicked, this, &AuxiliaryDockWidget::onConnectDevice);
	connect(disconnectBtn_, &QPushButton::clicked, this, &AuxiliaryDockWidget::onDisconnectDevice);

	// Connect deviceList selection to update I/O controls
	connect(deviceList_, &QListWidget::currentRowChanged, ioWidget,
			&AuxiliaryIOControlsWidget::setCurrentDeviceIndex);

	// Initial state
	refreshPortList();
	updateConnectionState();
}

void AuxiliaryDockWidget::refreshPortList() {
	portCombo_->clear();
	const QStringList ports = laserapp::AuxiliaryManager::availableSerialPorts();
	for (const QString &p : ports) {
		// Extract port name before parenthetical description
		const int parenIdx = p.indexOf('(');
		const QString portName = (parenIdx > 0) ? p.left(parenIdx).trimmed() : p;
		portCombo_->addItem(p, portName);
	}
	if (portCombo_->count() == 0) {
		portCombo_->addItem(QStringLiteral("(no ports found)"));
	}
}

void AuxiliaryDockWidget::onAddDevice() {
	if (portCombo_->count() == 0 || portCombo_->currentData().isNull()) {
		return;
	}
	const QString portName = portCombo_->currentData().toString();
	const int baud = baudSpin_->value();

	auto *tpc = new laserapp::TextProtocolController;
	tpc->setPortName(portName);
	tpc->setBaudRate(baud);
	manager_->addDevice(tpc);
}

void AuxiliaryDockWidget::onRemoveDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	manager_->removeDevice(idx);
}

void AuxiliaryDockWidget::onConnectDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	auto *dev = manager_->deviceAt(idx);
	if (!dev || dev->isConnected()) return;
	if (!dev->connectDevice()) {
		statusLabel_->setText(QStringLiteral("Connection failed"));
		statusLabel_->setStyleSheet(QStringLiteral("color: #e55; font-size: 11px;"));
	} else {
		updateConnectionState();
	}
}

void AuxiliaryDockWidget::onDisconnectDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	auto *dev = manager_->deviceAt(idx);
	if (!dev) return;
	dev->disconnectDevice();
	updateConnectionState();
}

void AuxiliaryDockWidget::onDevicesChanged() {
	deviceList_->clear();
	for (int i = 0; i < manager_->deviceCount(); ++i) {
		auto *dev = manager_->deviceAt(i);
		const QString label = QStringLiteral("%1 [%2]")
			.arg(dev->deviceName())
			.arg(dev->isConnected() ? QStringLiteral("Connected") : QStringLiteral("Disconnected"));
		deviceList_->addItem(label);
	}
	updateConnectionState();
}

void AuxiliaryDockWidget::updateConnectionState() {
	const int idx = deviceList_->currentRow();
	const bool hasDevice = (idx >= 0 && idx < manager_->deviceCount());
	const bool isConn = hasDevice && manager_->deviceAt(idx)->isConnected();

	removeBtn_->setEnabled(hasDevice);
	connectBtn_->setEnabled(hasDevice && !isConn);
	disconnectBtn_->setEnabled(hasDevice && isConn);

	if (manager_->deviceCount() == 0) {
		statusLabel_->setText(QStringLiteral("No devices added"));
		statusLabel_->setStyleSheet(QStringLiteral("color: #999; font-size: 11px;"));
	} else if (isConn) {
		statusLabel_->setText(QStringLiteral("Connected: %1").arg(manager_->deviceAt(idx)->deviceName()));
		statusLabel_->setStyleSheet(QStringLiteral("color: #5c5; font-size: 11px;"));
	} else {
		statusLabel_->setText(QStringLiteral("%1 device(s), none connected").arg(manager_->deviceCount()));
		statusLabel_->setStyleSheet(QStringLiteral("color: #cc5; font-size: 11px;"));
	}
}
