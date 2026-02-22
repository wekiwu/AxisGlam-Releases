#pragma once

#include "canvas_compartment.h"

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QScrollArea;

namespace laserapp {
class AuxiliaryManager;
class FirmwareUploader;
}

class AuxiliaryIOControlsWidget;
class AuxiliaryEventBindingsWidget;
class AuxiliaryScriptWidget;

/// Floating overlay compartment for the Auxiliary I/O system.  Provides device
/// connection management (serial port selector, baud rate, connect/disconnect)
/// and sections for I/O controls and event bindings.
class AuxiliaryCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AuxiliaryCompartment(laserapp::AuxiliaryManager *manager, QWidget *parent = nullptr);

	void refreshPortList();

private slots:
	void onAddDevice();
	void onRemoveDevice();
	void onConnectDevice();
	void onDisconnectDevice();
	void onDevicesChanged();
	void onUploadFirmware();
	void onUploadSucceeded();
	void onUploadFailed(const QString &error);

protected:
	void createContent() override;

private:
	void updateConnectionState();

	laserapp::AuxiliaryManager *manager_;

	// Device management
	QListWidget *deviceList_ = nullptr;
	QComboBox *portCombo_ = nullptr;
	QComboBox *baudCombo_ = nullptr;
	QPushButton *refreshBtn_ = nullptr;
	QPushButton *addBtn_ = nullptr;
	QPushButton *removeBtn_ = nullptr;
	QPushButton *connectBtn_ = nullptr;
	QPushButton *disconnectBtn_ = nullptr;
	QLabel *statusLabel_ = nullptr;

	// Firmware upload
	QPushButton *uploadFirmwareBtn_ = nullptr;
	QLabel *uploadStatusLabel_ = nullptr;
	laserapp::FirmwareUploader *uploader_ = nullptr;

	// Section panels
	AuxiliaryIOControlsWidget *ioWidget_ = nullptr;
	AuxiliaryEventBindingsWidget *bindWidget_ = nullptr;

	// Section toggle buttons
	QPushButton *toggleConnectionBtn_ = nullptr;
	QPushButton *toggleIoBtn_ = nullptr;
	QPushButton *toggleBindingsBtn_ = nullptr;
	QPushButton *toggleScriptBtn_ = nullptr;
	QWidget *connectionSection_ = nullptr;
	QWidget *ioSection_ = nullptr;
	QWidget *bindingsSection_ = nullptr;
	QWidget *scriptSection_ = nullptr;
	AuxiliaryScriptWidget *scriptWidget_ = nullptr;
};
