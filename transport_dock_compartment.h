// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "canvas_compartment.h"

class QTabWidget;
class QTableWidget;
class QPushButton;
class QComboBox;
class QCheckBox;
class QListWidget;
class QLabel;

namespace laserapp {

class TransportManager;
class FacilityMapWidget;
class AITaskPlanner;

class TransportDockCompartment : public CanvasCompartment {
    Q_OBJECT
public:
    explicit TransportDockCompartment(QWidget *parent = nullptr);

    void setTransportManager(TransportManager *manager);

protected:
    void createContent() override;

private:
    // Tab creation helpers
    QWidget *createUnitsTab();
    QWidget *createTasksTab();
    QWidget *createFacilityTab();
    QWidget *createAIAgentTab();
    QWidget *createHistoryTab();

    // Refresh methods
    void refreshUnitsTable();
    void refreshTasksTable();
    void refreshHistoryTable();
    void refreshAIStatus();

    // Actions
    void onAddRobot();
    void onAddDrone();
    void onRemoveUnit();
    void onConnectUnit();
    void onDisconnectUnit();
    void onManualDispatch();
    void onAddRule();
    void onRemoveRule();
    void onExportHistory();
    void onEmergencyStopAll();

    TransportManager *manager_ = nullptr;
    QTabWidget *tabWidget_ = nullptr;

    // Units tab
    QTableWidget *unitsTable_ = nullptr;
    QPushButton *addRobotBtn_ = nullptr;
    QPushButton *addDroneBtn_ = nullptr;
    QPushButton *removeUnitBtn_ = nullptr;
    QPushButton *connectBtn_ = nullptr;
    QPushButton *disconnectBtn_ = nullptr;
    QPushButton *emergencyStopBtn_ = nullptr;

    // Tasks tab
    QTableWidget *tasksTable_ = nullptr;
    QPushButton *manualDispatchBtn_ = nullptr;

    // Facility tab
    FacilityMapWidget *mapWidget_ = nullptr;

    // AI Agent tab
    QCheckBox *aiEnabledCheck_ = nullptr;
    QComboBox *aiModeCombo_ = nullptr;
    QTableWidget *rulesTable_ = nullptr;
    QListWidget *decisionLog_ = nullptr;
    QPushButton *addRuleBtn_ = nullptr;
    QPushButton *removeRuleBtn_ = nullptr;
    QPushButton *evaluateBtn_ = nullptr;
    QLabel *modelStatusLabel_ = nullptr;

    // History tab
    QTableWidget *historyTable_ = nullptr;
    QLabel *statsLabel_ = nullptr;
};

} // namespace laserapp
