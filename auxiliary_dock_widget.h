// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "canvas_compartment.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QTableWidget;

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
	void onTerminalSend();
	void onTerminalClear();
	void onAddInterlock();
	void onRemoveInterlock();
	void onInterlockTripped(int index, const QString &label);
	void onInterlockCleared(int index, const QString &label);
	void refreshInterlockTable();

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

	// Terminal section
	QPushButton *toggleTerminalBtn_ = nullptr;
	QWidget *terminalSection_ = nullptr;
	QPlainTextEdit *terminalConsole_ = nullptr;
	QLineEdit *terminalInput_ = nullptr;
	QPushButton *terminalSendBtn_ = nullptr;
	QPushButton *terminalClearBtn_ = nullptr;

	// Safety section
	QPushButton *toggleSafetyBtn_ = nullptr;
	QWidget *safetySection_ = nullptr;
	QTableWidget *interlockTable_ = nullptr;
	QPushButton *addInterlockBtn_ = nullptr;
	QPushButton *removeInterlockBtn_ = nullptr;
};
