#pragma once

#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;

namespace laserapp {
class AuxiliaryManager;
}

/// Main dock content widget for the Auxiliary I/O system.  Provides device
/// connection management (serial port selector, baud rate, connect/disconnect)
/// and tabs for I/O controls and event bindings.
class AuxiliaryDockWidget : public QWidget {
	Q_OBJECT
public:
	explicit AuxiliaryDockWidget(laserapp::AuxiliaryManager *manager, QWidget *parent = nullptr);

	void refreshPortList();

private slots:
	void onAddDevice();
	void onRemoveDevice();
	void onConnectDevice();
	void onDisconnectDevice();
	void onDevicesChanged();

private:
	void buildUi();
	void updateConnectionState();

	laserapp::AuxiliaryManager *manager_;

	// Device management
	QListWidget *deviceList_ = nullptr;
	QComboBox *portCombo_ = nullptr;
	QSpinBox *baudSpin_ = nullptr;
	QPushButton *refreshBtn_ = nullptr;
	QPushButton *addBtn_ = nullptr;
	QPushButton *removeBtn_ = nullptr;
	QPushButton *connectBtn_ = nullptr;
	QPushButton *disconnectBtn_ = nullptr;
	QLabel *statusLabel_ = nullptr;

	// Tabs
	QTabWidget *tabWidget_ = nullptr;
};
