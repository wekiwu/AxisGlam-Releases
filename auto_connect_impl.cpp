// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

/**
 * Auto-Discovery & Auto-Connect Implementation
 * 
 * This file contains the core implementation for:
 * 1. Startup auto-discovery - scans network for machines when library is empty
 * 2. Auto-connect single machine - immediately connects if only 1 is found
 * 3. Multiple machine picker - shows UI for user to select which to add
 * 4. Active machine auto-connect - connects to saved active machine on startup
 * 5. Auto-reconnect - monitors connection state and reconnects on power-on
 * 
 * Add these methods to MainWindow class and call from constructor/startup
 */

// ============================================================================
// 1. STARTUP AUTO-DISCOVERY (Call this after ProfilesManager loads)
// ============================================================================

void MainWindow::triggerStartupAutoDiscovery() {
    // If machine library is already populated, skip discovery
    if (!ProfilesManager::instance().machines().isEmpty()) {
        connectToActiveMachine();  // Just connect to the active one
        return;
    }

    // Library is empty - start auto-discovery
#ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Starting startup discovery (empty library)";
#endif
    
    // Create discovery compartment if not already existing
    if (!autoDiscoveryCompartment_) {
        autoDiscoveryCompartment_ = new DiscoveredMachinesCompartment(this);
        compartmentManager_->addCompartment(autoDiscoveryCompartment_);
    }

    // Connect signals for auto-discovery flow
    connect(autoDiscoveryCompartment_, &DiscoveredMachinesCompartment::machineAdded,
            this, &MainWindow::onAutoDiscoveredMachineAdded, Qt::UniqueConnection);

    // Start the scan
    autoDiscoveryCompartment_->startNetworkScan();
}

// ============================================================================
// 2. HANDLE DISCOVERED MACHINES (Single vs Multiple)
// ============================================================================

void MainWindow::onAutoDiscoveredMachineAdded(const QString &machineName) {
    #ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Machine discovered and added:" << machineName;
    #endif

    // Get the latest machine list after discovery
    const auto machines = ProfilesManager::instance().machines();
    
    if (machines.size() == 1) {
        // First and only machine - auto-select and connect
        #ifdef QT_DEBUG
        qDebug() << "[AutoConnect] Single machine detected, auto-connecting";
        #endif
        ProfilesManager::instance().setActiveMachine(machineName);
        connectToActiveMachine();
        
        // Close discovery UI after successful single-machine setup
        if (autoDiscoveryCompartment_) {
            autoDiscoveryCompartment_->hide();
        }
    } else if (machines.size() > 1) {
        // Multiple machines - show picker for user to choose active one
        showMachinePickerDialog();
    }
}

// ============================================================================
// 3. MACHINE PICKER DIALOG (for multiple discovered machines)
// ============================================================================

void MainWindow::showMachinePickerDialog() {
#ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Showing machine picker for multiple machines";
#endif

    QDialog *pickerDlg = new QDialog(this);
    pickerDlg->setWindowTitle("Select Active Machine");
    pickerDlg->setMinimumWidth(400);

    auto *layout = new QVBoxLayout(pickerDlg);
    layout->addWidget(new QLabel("Multiple machines detected. Which one should be active?", pickerDlg));

    auto *machineList = new QListWidget(pickerDlg);
    const auto machines = ProfilesManager::instance().machines();
    
    for (const auto &m : machines) {
        machineList->addItem(m.name);
    }
    machineList->setCurrentRow(0);
    layout->addWidget(machineList);

    auto *btnLayout = new QHBoxLayout();
    auto *selectBtn = new QPushButton("Select", pickerDlg);
    auto *cancelBtn = new QPushButton("Cancel", pickerDlg);
    
    btnLayout->addStretch();
    btnLayout->addWidget(selectBtn);
    btnLayout->addWidget(cancelBtn);
    layout->addLayout(btnLayout);

    connect(selectBtn, &QPushButton::clicked, pickerDlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, pickerDlg, &QDialog::reject);

    if (pickerDlg->exec() == QDialog::Accepted) {
        const QString selectedMachine = machineList->currentItem()->text();
#ifdef QT_DEBUG
        qDebug() << "[AutoConnect] User selected machine:" << selectedMachine;
#endif
        ProfilesManager::instance().setActiveMachine(selectedMachine);
        connectToActiveMachine();
        
        if (autoDiscoveryCompartment_) {
            autoDiscoveryCompartment_->hide();
        }
    }

    pickerDlg->deleteLater();
}

// ============================================================================
// 4. CONNECT TO ACTIVE MACHINE
// ============================================================================

void MainWindow::connectToActiveMachine() {
    const QString activeName = ProfilesManager::instance().activeMachineName();
    
    if (activeName.trimmed().isEmpty()) {
        #ifdef QT_DEBUG
        qDebug() << "[AutoConnect] No active machine set, skipping auto-connect";
        #endif
        updateConnectionStatusPill("No Machine", false);
        return;
    }

    const auto activeProfile = ProfilesManager::instance().machineByName(activeName);
    if (activeProfile.name.trimmed().isEmpty()) {
        qWarning() << "[AutoConnect] Active machine not found in library:" << activeName;
        updateConnectionStatusPill("Invalid Machine", false);
        return;
    }

    #ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Connecting to active machine:" << activeName;
    #endif
    
    // Get machine type
    const QString machineType = activeProfile.extras.value("machineType").toString("grbl_laser");
    
    // Determine connection type (serial vs network)
    bool isNetworkMachine = activeProfile.serialPort.isEmpty() || 
                           activeProfile.extras.contains("ipAddress");
    
    if (isNetworkMachine) {
        const QString ipAddr = activeProfile.extras.value("ipAddress").toString();
        connectToNetworkMachine(machineType, ipAddr);
    } else {
        // Serial connection
        connectToSerialMachine(machineType, activeProfile.serialPort);
    }
}

// ============================================================================
// 5. SERIAL MACHINE CONNECTION
// ============================================================================

void MainWindow::connectToSerialMachine(const QString &machineType, const QString &serialPort) {
    #ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Connecting to serial machine" << machineType << "on" << serialPort;
    #endif
    
    if (!grbl_ || serialPort.isEmpty()) {
        updateConnectionStatusPill("Connection Failed", false);
        return;
    }

    // Attempt connection
    grbl_->tryConnectSerialPort(serialPort.toStdString());
    
    // Update pill after small delay to let connection attempt complete
    QTimer::singleShot(500, this, [this]() {
        updateConnectionStatusPill(grbl_->isConnected() ? "Connected" : "Disconnected",
                                   grbl_->isConnected());
    });

    // Set up auto-reconnect monitor
    if (!autoReconnectTimer_) {
        autoReconnectTimer_ = new QTimer(this);
        connect(autoReconnectTimer_, &QTimer::timeout, this, &MainWindow::monitorAutoReconnect);
        autoReconnectTimer_->start(5000);  // Check every 5 seconds
    }
}

// ============================================================================
// 6. NETWORK MACHINE CONNECTION (xTool WiFi, etc.)
// ============================================================================

void MainWindow::connectToNetworkMachine(const QString &machineType, const QString &ipAddr) {
    #ifdef QT_DEBUG
    qDebug() << "[AutoConnect] Connecting to network machine" << machineType << "at" << ipAddr;
    #endif
    
    if (machineType == "xtool_wifi") {
        if (!xtoolWifiController_) {
            xtoolWifiController_ = new XToolWifiController();  // Pseudo-code - actual class may differ
        }
        xtoolWifiController_->connect(ipAddr);
        updateConnectionStatusPill("Connecting XTool...", false);
    } else {
        // Generic network (Ruida, etc.)
        // This would depend on actual controller implementation
        updateConnectionStatusPill("Network Connection Not Implemented", false);
    }

    // Set up auto-reconnect monitor
    if (!autoReconnectTimer_) {
        autoReconnectTimer_ = new QTimer(this);
        connect(autoReconnectTimer_, &QTimer::timeout, this, &MainWindow::monitorAutoReconnect);
        autoReconnectTimer_->start(5000);
    }
}

// ============================================================================
// 7. AUTO-RECONNECT MONITORING (detect power-on and reconnect)
// ============================================================================

void MainWindow::monitorAutoReconnect() {
    const QString activeName = ProfilesManager::instance().activeMachineName();
    if (activeName.trimmed().isEmpty()) return;

    const auto activeProfile = ProfilesManager::instance().machineByName(activeName);
    if (activeProfile.name.trimmed().isEmpty()) return;

    // Check current connection state
    bool isCurrentlyConnected = grbl_ ? grbl_->isConnected() : false;

    // If disconnected, attempt to reconnect
    if (!isCurrentlyConnected) {
#ifdef QT_DEBUG
        qDebug() << "[AutoConnect] Machine disconnected, attempting auto-reconnect";
#endif
        connectToActiveMachine();
    } else {
        // Still connected - update status pill to green
        updateConnectionStatusPill("Connected", true);
    }
}

// ============================================================================
// 8. STATUS PILL UPDATE (show connection state in UI)
// ============================================================================

void MainWindow::updateConnectionStatusPill(const QString &status, bool isConnected) {
    // Update machine manager compartment if it exists
    if (machineManagerCompartment_) {
        machineManagerCompartment_->setConnectionStatus(status, isConnected);
    }
}

// ============================================================================
// 9. MEMBER VARIABLES (Add to MainWindow class header/private section)
// ============================================================================

/*
    // Add these to MainWindow class private section:
    
    DiscoveredMachinesCompartment *autoDiscoveryCompartment_ = nullptr;
    QTimer *autoReconnectTimer_ = nullptr;
    bool autoDiscoveryInProgress_ = false;
    
    // Methods to declare:
    void triggerStartupAutoDiscovery();
    void onAutoDiscoveredMachineAdded(const QString &machineName);
    void showMachinePickerDialog();
    void connectToActiveMachine();
    void connectToSerialMachine(const QString &machineType, const QString &serialPort);
    void connectToNetworkMachine(const QString &machineType, const QString &ipAddr);
    void monitorAutoReconnect();
    void updateConnectionStatusPill(const QString &status, bool isConnected);
*/

// ============================================================================
// 10. INITIALIZATION (Call from MainWindow constructor after ProfilesManager loads)
// ============================================================================

/*
    // Add to MainWindow constructor, after UI is set up:
    
    // Set up machine manager compartment
    machineManagerCompartment_ = new MachineManagerCompartment(canvasContainer_);
    compartmentManager_->addCompartment(machineManagerCompartment_);
    
    // Connect to profile changes
    connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged,
            this, &MainWindow::onProfilesChanged, Qt::UniqueConnection);
    
    // Trigger startup auto-discovery and auto-connect
    QTimer::singleShot(100, this, &MainWindow::triggerStartupAutoDiscovery);
*/
