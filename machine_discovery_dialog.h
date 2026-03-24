// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QSet>
#include <QVector>
#include <memory>
#include <algorithm>
#include <QNetworkAccessManager>
#include "profiles_manager.h"
#include "grbl_settings_parser.h"
#include "machine_database.h"

class QTimer;

/**
 * MachineDiscoveryDialog - Auto-detects laser/CNC machines and creates profiles
 * 
 * Discovers machines via:
 * - Serial port enumeration and probing (GRBL, K40, etc.)
 * - Network scanning (WiFi, Modbus TCP, etc.)
 * 
 * Shows discovered machines and allows:
 * - Automatic profile creation
 * - Manual configuration
 * - Skip/ignore
 */
class MachineDiscoveryDialog : public QDialog {
	Q_OBJECT

public:
	struct DiscoveredMachine {
		QString id;                  // Unique identifier
		QString displayName;         // "GRBL Laser on COM3" or "xTool WiFi (192.168.1.50)"
		QString machineType;         // "grbl_laser", "xtool_wifi", "ruida_dsp", etc.
		QString connectionStr;       // "COM3", "192.168.1.50:5555", etc.
		QString details;             // Firmware version, model, etc.
		int confidence = 50;         // 0-100, higher = more certain
	};

	explicit MachineDiscoveryDialog(QWidget *parent = nullptr);
	~MachineDiscoveryDialog();
	
	// Start scanning for machines
	void startScan();
	
	// Get list of newly created machine profiles from this session
	QVector<QString> newMachineNames() const { return newMachineNames_; }

private:
	void setupUi();
	void scanSerialPorts();
	void scanNetwork();
	void probeNetworkHost(const QString &host);
	void finishNetworkProbe();
	void onScanComplete();
	void onMachineSelected();
	void onAddMachine();
	void onIgnoreMachine();
	void onConfigure();
	
	void addDiscoveredMachine(const DiscoveredMachine &machine);
	ProfilesManager::MachineProfile discoveredToProfile(
		const DiscoveredMachine &m,
		const QString &selectedDbId = QString(),
		const laserapp::GrblParsedSettings &hw = laserapp::GrblParsedSettings());
	QString showModelSelectionDialog(const DiscoveredMachine &m);

	// UI
	QLabel *statusLabel_ = nullptr;
	QProgressBar *progressBar_ = nullptr;
	QListWidget *machineList_ = nullptr;
	QLabel *detailsLabel_ = nullptr;
	QPushButton *addBtn_ = nullptr;
	QPushButton *configureBtn_ = nullptr;
	QPushButton *ignoreBtn_ = nullptr;
	QPushButton *closeBtn_ = nullptr;
	
	// State
	QVector<DiscoveredMachine> discovered_;
	QSet<QString> ignored_;
	QVector<QString> newMachineNames_;
	bool scanning_ = false;
	int portsScanned_ = 0;
	int portsTotal_ = 0;
	QTimer *timeoutTimer_ = nullptr;
	// Network scan state
	QNetworkAccessManager *networkNam_ = nullptr;
	int networkPending_ = 0;
	QSet<QString> networkProbed_;
};
