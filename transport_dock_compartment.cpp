// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "transport_dock_compartment.h"
#include "transport_manager.h"
#include "robot_fleet_controller.h"
#include "drone_fleet_controller.h"
#include "robot_unit.h"
#include "drone_unit.h"
#include "facility_graph.h"
#include "facility_map_widget.h"
#include "facility_station_dialog.h"
#include "ai_task_planner.h"
#include "auxiliary_manager.h"

#include <QTabWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QListWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolBar>
#include <QInputDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QTextStream>
#include <QDateTime>

namespace laserapp {

// ── helpers ────────────────────────────────────────────────────────────────

static QString unitStatusString(TransportUnitInfo::Status s)
{
    switch (s) {
    case TransportUnitInfo::Status::Offline:   return QStringLiteral("Offline");
    case TransportUnitInfo::Status::Idle:      return QStringLiteral("Idle");
    case TransportUnitInfo::Status::Moving:    return QStringLiteral("Moving");
    case TransportUnitInfo::Status::Loading:   return QStringLiteral("Loading");
    case TransportUnitInfo::Status::Unloading: return QStringLiteral("Unloading");
    case TransportUnitInfo::Status::Charging:  return QStringLiteral("Charging");
    case TransportUnitInfo::Status::Error:     return QStringLiteral("Error");
    }
    return QStringLiteral("Unknown");
}

static QString taskStatusString(TransportTask::Status s)
{
    switch (s) {
    case TransportTask::Status::Pending:          return QStringLiteral("Pending");
    case TransportTask::Status::Dispatched:       return QStringLiteral("Dispatched");
    case TransportTask::Status::EnRoute_Pickup:   return QStringLiteral("En Route (Pickup)");
    case TransportTask::Status::Loading:          return QStringLiteral("Loading");
    case TransportTask::Status::EnRoute_Delivery: return QStringLiteral("En Route (Delivery)");
    case TransportTask::Status::Unloading:        return QStringLiteral("Unloading");
    case TransportTask::Status::Completed:        return QStringLiteral("Completed");
    case TransportTask::Status::Failed:           return QStringLiteral("Failed");
    case TransportTask::Status::Cancelled:        return QStringLiteral("Cancelled");
    }
    return QStringLiteral("Unknown");
}

static QString unitTypeString(TransportUnitInfo::Type t)
{
    switch (t) {
    case TransportUnitInfo::Type::WheeledRobot: return QStringLiteral("Robot");
    case TransportUnitInfo::Type::Drone:        return QStringLiteral("Drone");
    }
    return QStringLiteral("Unknown");
}

// ── construction ───────────────────────────────────────────────────────────

TransportDockCompartment::TransportDockCompartment(QWidget *parent)
    : CanvasCompartment(parent)
{
    createContent();
}

void TransportDockCompartment::setTransportManager(TransportManager *manager)
{
    manager_ = manager;
    if (!manager_)
        return;

    // Wire manager signals to refresh helpers
    connect(manager_, &TransportManager::unitStatusChanged, this,
            [this](const QString &, TransportUnitInfo::Status) {
                refreshUnitsTable();
            });
    connect(manager_, &TransportManager::taskDispatched, this,
            [this](const TransportTask &) { refreshTasksTable(); });
    connect(manager_, &TransportManager::taskProgress, this,
            [this](const QString &, TransportTask::Status) {
                refreshTasksTable();
            });
    connect(manager_, &TransportManager::taskCompleted, this,
            [this](const QString &, bool) {
                refreshTasksTable();
                refreshHistoryTable();
            });
    connect(manager_, &TransportManager::facilityGraphChanged, this,
            [this]() {
                if (mapWidget_ && manager_)
                    mapWidget_->setFacilityGraph(manager_->facilityGraph());
            });

    // Wire AI planner signals
    if (auto *planner = manager_->planner()) {
        connect(planner, &AITaskPlanner::decisionMade, this,
                [this](const PlannerDecision &d) {
                    if (decisionLog_)
                        decisionLog_->insertItem(
                            0,
                            QStringLiteral("[%1] %2")
                                .arg(d.timestamp.toString(QStringLiteral("HH:mm:ss")),
                                     d.description));
                    refreshAIStatus();
                });
        connect(planner, &AITaskPlanner::rulesChanged, this,
                [this]() { refreshAIStatus(); });
    }

    // Initial population
    if (mapWidget_)
        mapWidget_->setFacilityGraph(manager_->facilityGraph());
    refreshUnitsTable();
    refreshTasksTable();
    refreshHistoryTable();
    refreshAIStatus();
}

// ── createContent ──────────────────────────────────────────────────────────

void TransportDockCompartment::createContent()
{
    setCompartmentStyle(QStringLiteral("Transport Manager"),
                        QColor(80, 200, 160), 340, 600);

    tabWidget_ = new QTabWidget(this);
    tabWidget_->addTab(createUnitsTab(),    QStringLiteral("Units"));
    tabWidget_->addTab(createTasksTab(),    QStringLiteral("Tasks"));
    tabWidget_->addTab(createFacilityTab(), QStringLiteral("Facility"));
    tabWidget_->addTab(createAIAgentTab(),  QStringLiteral("AI Agent"));
    tabWidget_->addTab(createHistoryTab(),  QStringLiteral("History"));

    contentLayout()->addWidget(tabWidget_);
}

// ── Units tab ──────────────────────────────────────────────────────────────

QWidget *TransportDockCompartment::createUnitsTab()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 4, 4, 4);

    unitsTable_ = new QTableWidget(0, 6, page);
    unitsTable_->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Type"),
         QStringLiteral("Status"), QStringLiteral("Position"),
         QStringLiteral("Battery%"), QStringLiteral("Connection")});
    unitsTable_->horizontalHeader()->setStretchLastSection(true);
    unitsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    unitsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(unitsTable_);

    auto *btnRow = new QHBoxLayout;
    addRobotBtn_     = new QPushButton(QStringLiteral("Add Robot"), page);
    addDroneBtn_     = new QPushButton(QStringLiteral("Add Drone"), page);
    removeUnitBtn_   = new QPushButton(QStringLiteral("Remove"),    page);
    connectBtn_      = new QPushButton(QStringLiteral("Connect"),   page);
    disconnectBtn_   = new QPushButton(QStringLiteral("Disconnect"), page);
    emergencyStopBtn_= new QPushButton(QStringLiteral("STOP ALL"),  page);
    emergencyStopBtn_->setStyleSheet(
        QStringLiteral("QPushButton{background:#d32f2f;color:white;"
                        "font-weight:bold;padding:4px 8px;}"));

    btnRow->addWidget(addRobotBtn_);
    btnRow->addWidget(addDroneBtn_);
    btnRow->addWidget(removeUnitBtn_);
    btnRow->addWidget(connectBtn_);
    btnRow->addWidget(disconnectBtn_);
    btnRow->addStretch();
    btnRow->addWidget(emergencyStopBtn_);
    lay->addLayout(btnRow);

    connect(addRobotBtn_,     &QPushButton::clicked, this, &TransportDockCompartment::onAddRobot);
    connect(addDroneBtn_,     &QPushButton::clicked, this, &TransportDockCompartment::onAddDrone);
    connect(removeUnitBtn_,   &QPushButton::clicked, this, &TransportDockCompartment::onRemoveUnit);
    connect(connectBtn_,      &QPushButton::clicked, this, &TransportDockCompartment::onConnectUnit);
    connect(disconnectBtn_,   &QPushButton::clicked, this, &TransportDockCompartment::onDisconnectUnit);
    connect(emergencyStopBtn_,&QPushButton::clicked, this, &TransportDockCompartment::onEmergencyStopAll);

    return page;
}

// ── Tasks tab ──────────────────────────────────────────────────────────────

QWidget *TransportDockCompartment::createTasksTab()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 4, 4, 4);

    tasksTable_ = new QTableWidget(0, 8, page);
    tasksTable_->setHorizontalHeaderLabels(
        {QStringLiteral("Task ID"), QStringLiteral("From"),
         QStringLiteral("To"), QStringLiteral("Unit"),
         QStringLiteral("Status"), QStringLiteral("Priority"),
         QStringLiteral("ETA"), QStringLiteral("Actions")});
    tasksTable_->horizontalHeader()->setStretchLastSection(true);
    tasksTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tasksTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(tasksTable_);

    auto *btnRow = new QHBoxLayout;
    manualDispatchBtn_ = new QPushButton(QStringLiteral("Manual Dispatch…"), page);
    btnRow->addWidget(manualDispatchBtn_);
    btnRow->addStretch();
    lay->addLayout(btnRow);

    connect(manualDispatchBtn_, &QPushButton::clicked, this,
            &TransportDockCompartment::onManualDispatch);

    return page;
}

// ── Facility tab ───────────────────────────────────────────────────────────

QWidget *TransportDockCompartment::createFacilityTab()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(0, 0, 0, 0);

    auto *toolbar = new QToolBar(page);
    auto *addStationAct  = toolbar->addAction(QStringLiteral("Add Station"));
    auto *editStationAct = toolbar->addAction(QStringLiteral("Edit Station"));
    auto *removeStationAct = toolbar->addAction(QStringLiteral("Remove Station"));
    toolbar->addSeparator();
    auto *addNoGoAct = toolbar->addAction(QStringLiteral("Add No-Go Zone"));
    auto *addPathAct = toolbar->addAction(QStringLiteral("Add Path"));
    toolbar->addSeparator();
    auto *editModeAct = toolbar->addAction(QStringLiteral("Edit Mode"));
    editModeAct->setCheckable(true);
    lay->addWidget(toolbar);

    mapWidget_ = new FacilityMapWidget(page);
    lay->addWidget(mapWidget_, 1);

    // Station clicked → show info
    connect(mapWidget_, &FacilityMapWidget::stationClicked, this,
            [this](const QString &stationId) {
                if (!manager_ || !manager_->facilityGraph()) return;
                auto st = manager_->facilityGraph()->station(stationId);
                QMessageBox::information(
                    this, QStringLiteral("Station Info"),
                    QStringLiteral("Name: %1\nID: %2\nPos: (%3, %4)")
                        .arg(st.name, st.id)
                        .arg(st.position.x(), 0, 'f', 2)
                        .arg(st.position.y(), 0, 'f', 2));
            });

    // Station double-clicked → edit dialog
    connect(mapWidget_, &FacilityMapWidget::stationDoubleClicked, this,
            [this](const QString &stationId) {
                if (!manager_ || !manager_->facilityGraph()) return;
                FacilityStationDialog dlg(this);
                auto st = manager_->facilityGraph()->station(stationId);
                dlg.setStation(st);
                if (dlg.exec() == QDialog::Accepted) {
                    manager_->facilityGraph()->updateStation(stationId,
                                                             dlg.station());
                }
            });

    // Add station
    connect(addStationAct, &QAction::triggered, this, [this]() {
        if (!manager_ || !manager_->facilityGraph()) return;
        FacilityStationDialog dlg(this);
        if (dlg.exec() == QDialog::Accepted) {
            manager_->facilityGraph()->addStation(dlg.station());
        }
    });

    // Edit selected station
    connect(editStationAct, &QAction::triggered, this, [this]() {
        if (!manager_ || !manager_->facilityGraph()) return;
        // Use last clicked station if available
        // For now, prompt for station name
        auto stations = manager_->facilityGraph()->stations();
        QStringList names;
        for (const auto &s : stations)
            names << s.name;
        bool ok = false;
        auto picked = QInputDialog::getItem(
            this, QStringLiteral("Edit Station"),
            QStringLiteral("Select station:"), names, 0, false, &ok);
        if (!ok || picked.isEmpty()) return;
        int idx = names.indexOf(picked);
        if (idx < 0) return;
        FacilityStationDialog dlg(this);
        dlg.setStation(stations[idx]);
        if (dlg.exec() == QDialog::Accepted) {
            manager_->facilityGraph()->updateStation(stations[idx].id,
                                                     dlg.station());
        }
    });

    // Remove station
    connect(removeStationAct, &QAction::triggered, this, [this]() {
        if (!manager_ || !manager_->facilityGraph()) return;
        auto stations = manager_->facilityGraph()->stations();
        QStringList names;
        for (const auto &s : stations)
            names << s.name;
        bool ok = false;
        auto picked = QInputDialog::getItem(
            this, QStringLiteral("Remove Station"),
            QStringLiteral("Select station:"), names, 0, false, &ok);
        if (!ok || picked.isEmpty()) return;
        int idx = names.indexOf(picked);
        if (idx < 0) return;
        manager_->facilityGraph()->removeStation(stations[idx].id);
    });

    // Add no-go zone
    connect(addNoGoAct, &QAction::triggered, this, [this]() {
        if (!manager_ || !manager_->facilityGraph()) return;
        bool ok = false;
        auto label = QInputDialog::getText(
            this, QStringLiteral("Add No-Go Zone"),
            QStringLiteral("Label:"), QLineEdit::Normal, QString(), &ok);
        if (!ok || label.isEmpty()) return;
        NoGoZone zone;
        zone.label = label;
        // Position at center of existing stations, or (5, 5) fallback
        QPointF center(5.0, 5.0);
        auto allStations = manager_->facilityGraph()->stations();
        if (!allStations.isEmpty()) {
            double cx = 0.0, cy = 0.0;
            for (const auto &st : allStations) {
                cx += st.position.x();
                cy += st.position.y();
            }
            center = QPointF(cx / allStations.size(), cy / allStations.size());
        }
        zone.bounds = QRectF(center.x() - 1.0, center.y() - 1.0, 2.0, 2.0);
        manager_->facilityGraph()->addNoGoZone(zone);
    });

    // Add path between two stations
    connect(addPathAct, &QAction::triggered, this, [this]() {
        if (!manager_ || !manager_->facilityGraph()) return;
        auto stations = manager_->facilityGraph()->stations();
        if (stations.size() < 2) {
            QMessageBox::information(this, QStringLiteral("Add Path"),
                                     QStringLiteral("Need at least 2 stations."));
            return;
        }
        QStringList names;
        for (const auto &s : stations)
            names << s.name;
        bool ok1 = false, ok2 = false;
        auto from = QInputDialog::getItem(
            this, QStringLiteral("Add Path"),
            QStringLiteral("From station:"), names, 0, false, &ok1);
        if (!ok1) return;
        auto to = QInputDialog::getItem(
            this, QStringLiteral("Add Path"),
            QStringLiteral("To station:"), names, 0, false, &ok2);
        if (!ok2 || from == to) return;
        int fromIdx = names.indexOf(from);
        int toIdx = names.indexOf(to);
        if (fromIdx < 0 || toIdx < 0) return;
        FacilityPath path;
        path.fromStationId = stations[fromIdx].id;
        path.toStationId = stations[toIdx].id;
        path.bidirectional = true;
        manager_->facilityGraph()->addPath(path);
    });

    // Toggle edit mode
    connect(editModeAct, &QAction::toggled, this, [this](bool on) {
        if (mapWidget_)
            mapWidget_->setEditMode(on);
    });

    return page;
}

// ── AI Agent tab ───────────────────────────────────────────────────────────

QWidget *TransportDockCompartment::createAIAgentTab()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 4, 4, 4);

    // Enable checkbox
    aiEnabledCheck_ = new QCheckBox(QStringLiteral("Enable AI Task Planner"), page);
    lay->addWidget(aiEnabledCheck_);

    // Mode combo
    auto *modeRow = new QHBoxLayout;
    modeRow->addWidget(new QLabel(QStringLiteral("Mode:"), page));
    aiModeCombo_ = new QComboBox(page);
    aiModeCombo_->addItems({QStringLiteral("Rule-Based"),
                            QStringLiteral("ONNX Model"),
                            QStringLiteral("Hybrid")});
    modeRow->addWidget(aiModeCombo_, 1);
    lay->addLayout(modeRow);

    // Rules table
    lay->addWidget(new QLabel(QStringLiteral("Rules:"), page));
    rulesTable_ = new QTableWidget(0, 7, page);
    rulesTable_->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Trigger Event"),
         QStringLiteral("Source Type"), QStringLiteral("Dest Type"),
         QStringLiteral("Unit Pref"), QStringLiteral("Priority"),
         QStringLiteral("Enabled")});
    rulesTable_->horizontalHeader()->setStretchLastSection(true);
    rulesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    rulesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(rulesTable_);

    auto *ruleBtnRow = new QHBoxLayout;
    addRuleBtn_    = new QPushButton(QStringLiteral("Add Rule"), page);
    removeRuleBtn_ = new QPushButton(QStringLiteral("Remove Rule"), page);
    evaluateBtn_   = new QPushButton(QStringLiteral("Evaluate Now"), page);
    ruleBtnRow->addWidget(addRuleBtn_);
    ruleBtnRow->addWidget(removeRuleBtn_);
    ruleBtnRow->addStretch();
    ruleBtnRow->addWidget(evaluateBtn_);
    lay->addLayout(ruleBtnRow);

    // Model status
    auto *modelRow = new QHBoxLayout;
    modelStatusLabel_ = new QLabel(QStringLiteral("Model: not loaded"), page);
    modelRow->addWidget(modelStatusLabel_, 1);
    auto *loadModelBtn = new QPushButton(QStringLiteral("Load Model…"), page);
    modelRow->addWidget(loadModelBtn);
    lay->addLayout(modelRow);

    // Decision log
    lay->addWidget(new QLabel(QStringLiteral("Decision Log:"), page));
    decisionLog_ = new QListWidget(page);
    lay->addWidget(decisionLog_);

    // Connections
    connect(aiEnabledCheck_, &QCheckBox::toggled, this, [this](bool on) {
        if (manager_) manager_->setAIPlannerEnabled(on);
    });

    connect(aiModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int idx) {
                if (!manager_ || !manager_->planner()) return;
                manager_->planner()->setMode(
                    static_cast<AITaskPlanner::Mode>(idx));
            });

    connect(addRuleBtn_,    &QPushButton::clicked, this, &TransportDockCompartment::onAddRule);
    connect(removeRuleBtn_, &QPushButton::clicked, this, &TransportDockCompartment::onRemoveRule);

    connect(evaluateBtn_, &QPushButton::clicked, this, [this]() {
        if (manager_ && manager_->planner())
            manager_->planner()->evaluate(QStringLiteral("Manual"));
    });

    connect(loadModelBtn, &QPushButton::clicked, this, [this]() {
        if (!manager_ || !manager_->planner()) return;
        auto path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Load ONNX Decision Model"),
            QString(), QStringLiteral("ONNX Models (*.onnx)"));
        if (path.isEmpty()) return;
        QString error;
        if (!manager_->planner()->loadDecisionModel(path, &error)) {
            QMessageBox::warning(this, QStringLiteral("Model Load Failed"), error);
        }
        refreshAIStatus();
    });

    return page;
}

// ── History tab ────────────────────────────────────────────────────────────

QWidget *TransportDockCompartment::createHistoryTab()
{
    auto *page = new QWidget;
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 4, 4, 4);

    historyTable_ = new QTableWidget(0, 7, page);
    historyTable_->setHorizontalHeaderLabels(
        {QStringLiteral("Date/Time"), QStringLiteral("From"),
         QStringLiteral("To"), QStringLiteral("Unit"),
         QStringLiteral("Duration"), QStringLiteral("Distance"),
         QStringLiteral("Status")});
    historyTable_->horizontalHeader()->setStretchLastSection(true);
    historyTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    historyTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(historyTable_);

    statsLabel_ = new QLabel(page);
    lay->addWidget(statsLabel_);

    auto *exportBtn = new QPushButton(QStringLiteral("Export CSV…"), page);
    lay->addWidget(exportBtn);

    connect(exportBtn, &QPushButton::clicked, this,
            &TransportDockCompartment::onExportHistory);

    return page;
}

// ── refresh helpers ────────────────────────────────────────────────────────

void TransportDockCompartment::refreshUnitsTable()
{
    if (!unitsTable_ || !manager_) return;

    unitsTable_->setRowCount(0);

    auto addRow = [&](const TransportUnitInfo &info) {
        int row = unitsTable_->rowCount();
        unitsTable_->insertRow(row);
        unitsTable_->setItem(row, 0, new QTableWidgetItem(info.name));
        unitsTable_->setItem(row, 1, new QTableWidgetItem(unitTypeString(info.type)));
        unitsTable_->setItem(row, 2, new QTableWidgetItem(unitStatusString(info.status)));
        unitsTable_->setItem(row, 3, new QTableWidgetItem(
            QStringLiteral("(%1, %2)").arg(info.position.x(), 0, 'f', 1)
                                       .arg(info.position.y(), 0, 'f', 1)));
        unitsTable_->setItem(row, 4, new QTableWidgetItem(
            info.batteryPercent >= 0
                ? QStringLiteral("%1%").arg(info.batteryPercent)
                : QStringLiteral("N/A")));
        unitsTable_->setItem(row, 5, new QTableWidgetItem(
            QStringLiteral("%1 @ %2").arg(info.connectionType, info.address)));
    };

    auto *robotFleet = manager_->robotFleet();
    if (robotFleet) {
        for (int i = 0; i < robotFleet->unitCount(); ++i) {
            auto *unit = robotFleet->unitAt(i);
            if (unit) addRow(unit->info());
        }
    }

    auto *droneFleet = manager_->droneFleet();
    if (droneFleet) {
        for (int i = 0; i < droneFleet->unitCount(); ++i) {
            auto *unit = droneFleet->unitAt(i);
            if (unit) addRow(unit->info());
        }
    }
}

void TransportDockCompartment::refreshTasksTable()
{
    if (!tasksTable_ || !manager_) return;
    tasksTable_->setRowCount(0);

    auto *graph = manager_->facilityGraph();
    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();

    auto tasks = manager_->activeTasks();

    // Build active route pairs for map visualization
    QVector<QPair<QString, QString>> routePairs;

    for (const auto &t : tasks) {
        int row = tasksTable_->rowCount();
        tasksTable_->insertRow(row);

        // Resolve station UUIDs to human-readable names
        QString fromName = t.sourceStationId;
        QString toName = t.destStationId;
        QString unitName = t.assignedUnitId;

        if (graph) {
            auto fromSt = graph->station(t.sourceStationId);
            if (!fromSt.id.isEmpty())
                fromName = fromSt.name;
            auto toSt = graph->station(t.destStationId);
            if (!toSt.id.isEmpty())
                toName = toSt.name;
        }

        // Resolve unit UUID to name
        if (robotFleet) {
            for (int u = 0; u < robotFleet->unitCount(); ++u) {
                if (robotFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = robotFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }
        if (droneFleet && unitName == t.assignedUnitId) {
            for (int u = 0; u < droneFleet->unitCount(); ++u) {
                if (droneFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = droneFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }

        tasksTable_->setItem(row, 0, new QTableWidgetItem(t.id.left(8)));
        tasksTable_->setItem(row, 1, new QTableWidgetItem(fromName));
        tasksTable_->setItem(row, 2, new QTableWidgetItem(toName));
        tasksTable_->setItem(row, 3, new QTableWidgetItem(unitName));
        tasksTable_->setItem(row, 4, new QTableWidgetItem(taskStatusString(t.status)));
        tasksTable_->setItem(row, 5, new QTableWidgetItem(QString::number(t.priority)));
        tasksTable_->setItem(row, 6, new QTableWidgetItem(QStringLiteral("\u2014")));

        // Cancel button for active tasks
        if (t.status == TransportTask::Status::Pending ||
            t.status == TransportTask::Status::Dispatched ||
            t.status == TransportTask::Status::EnRoute_Pickup ||
            t.status == TransportTask::Status::Loading ||
            t.status == TransportTask::Status::EnRoute_Delivery ||
            t.status == TransportTask::Status::Unloading) {
            auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"));
            cancelBtn->setFixedSize(60, 24);
            connect(cancelBtn, &QPushButton::clicked, this, [this, taskId = t.id]() {
                TransportManager::instance().cancelTask(taskId);
            });
            tasksTable_->setCellWidget(row, 7, cancelBtn);
        }

        // Collect active routes for map
        if (t.status == TransportTask::Status::EnRoute_Pickup ||
            t.status == TransportTask::Status::Loading ||
            t.status == TransportTask::Status::EnRoute_Delivery ||
            t.status == TransportTask::Status::Unloading) {
            routePairs.append({t.sourceStationId, t.destStationId});
        }
    }

    // Push active routes to facility map widget
    if (mapWidget_)
        mapWidget_->setActiveTaskRoutes(routePairs);
}

void TransportDockCompartment::refreshHistoryTable()
{
    if (!historyTable_ || !manager_) return;
    historyTable_->setRowCount(0);

    auto history = manager_->taskHistory();
    int successCount = 0;
    qint64 totalDurationMs = 0;

    auto *graph = manager_->facilityGraph();
    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();

    for (const auto &t : history) {
        int row = historyTable_->rowCount();
        historyTable_->insertRow(row);

        // Resolve station and unit UUIDs to names
        QString fromName = t.sourceStationId;
        QString toName = t.destStationId;
        QString unitName = t.assignedUnitId;
        if (graph) {
            auto fromSt = graph->station(t.sourceStationId);
            if (!fromSt.id.isEmpty()) fromName = fromSt.name;
            auto toSt = graph->station(t.destStationId);
            if (!toSt.id.isEmpty()) toName = toSt.name;
        }
        if (robotFleet) {
            for (int u = 0; u < robotFleet->unitCount(); ++u) {
                if (robotFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = robotFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }
        if (droneFleet && unitName == t.assignedUnitId) {
            for (int u = 0; u < droneFleet->unitCount(); ++u) {
                if (droneFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = droneFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }

        historyTable_->setItem(row, 0, new QTableWidgetItem(
            t.completedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        historyTable_->setItem(row, 1, new QTableWidgetItem(fromName));
        historyTable_->setItem(row, 2, new QTableWidgetItem(toName));
        historyTable_->setItem(row, 3, new QTableWidgetItem(unitName));
        historyTable_->setItem(row, 4, new QTableWidgetItem(
            QStringLiteral("%1s").arg(t.durationMs / 1000)));
        historyTable_->setItem(row, 5, new QTableWidgetItem(
            QStringLiteral("%1m").arg(t.distanceTraveled, 0, 'f', 1)));
        historyTable_->setItem(row, 6, new QTableWidgetItem(taskStatusString(t.status)));

        if (t.status == TransportTask::Status::Completed)
            ++successCount;
        totalDurationMs += t.durationMs;
    }

    int total = history.size();
    double rate = total > 0 ? (100.0 * successCount / total) : 0.0;
    double avgSec = total > 0 ? (totalDurationMs / 1000.0 / total) : 0.0;
    if (statsLabel_) {
        statsLabel_->setText(
            QStringLiteral("Total: %1 | Success: %2% | Avg duration: %3s")
                .arg(total)
                .arg(rate, 0, 'f', 1)
                .arg(avgSec, 0, 'f', 1));
    }
}

void TransportDockCompartment::refreshAIStatus()
{
    if (!manager_ || !manager_->planner()) return;
    auto *planner = manager_->planner();

    if (aiEnabledCheck_)
        aiEnabledCheck_->setChecked(planner->isEnabled());
    if (aiModeCombo_)
        aiModeCombo_->setCurrentIndex(static_cast<int>(planner->mode()));
    if (modelStatusLabel_) {
        modelStatusLabel_->setText(
            planner->isModelLoaded()
                ? QStringLiteral("Model: %1").arg(planner->modelPath())
                : QStringLiteral("Model: not loaded"));
    }

    // Refresh rules table
    if (!rulesTable_) return;
    rulesTable_->setRowCount(0);
    auto rules = planner->rules();
    for (const auto &r : rules) {
        int row = rulesTable_->rowCount();
        rulesTable_->insertRow(row);
        rulesTable_->setItem(row, 0, new QTableWidgetItem(r.name));
        rulesTable_->setItem(row, 1, new QTableWidgetItem(
            auxEventLabel(static_cast<AuxEvent>(r.triggerEvent))));
        rulesTable_->setItem(row, 2, new QTableWidgetItem(r.sourceStationType));
        rulesTable_->setItem(row, 3, new QTableWidgetItem(r.destStationType));
        QString unitPref;
        switch (r.preferredUnitType) {
        case 1: unitPref = QStringLiteral("Robot"); break;
        case 2: unitPref = QStringLiteral("Drone"); break;
        default: unitPref = QStringLiteral("Any"); break;
        }
        rulesTable_->setItem(row, 4, new QTableWidgetItem(unitPref));
        rulesTable_->setItem(row, 5, new QTableWidgetItem(QString::number(r.priority)));
        rulesTable_->setItem(row, 6, new QTableWidgetItem(
            r.enabled ? QStringLiteral("Yes") : QStringLiteral("No")));
    }
}

// ── actions ────────────────────────────────────────────────────────────────

void TransportDockCompartment::onAddRobot()
{
    if (!manager_ || !manager_->robotFleet()) return;
    bool ok = false;
    auto name = QInputDialog::getText(
        this, QStringLiteral("Add Robot"),
        QStringLiteral("Robot name:"), QLineEdit::Normal,
        QStringLiteral("Robot 1"), &ok);
    if (!ok || name.isEmpty()) return;

    auto address = QInputDialog::getText(
        this, QStringLiteral("Add Robot"),
        QStringLiteral("Serial port or TCP address (host:port):"),
        QLineEdit::Normal, QStringLiteral("COM3"), &ok);
    if (!ok || address.isEmpty()) return;

    TransportUnitInfo info;
    info.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    info.name = name;
    info.type = TransportUnitInfo::Type::WheeledRobot;
    info.address = address;
    info.connectionType = address.contains(QLatin1Char(':'))
                              ? QStringLiteral("tcp")
                              : QStringLiteral("serial");
    manager_->robotFleet()->addUnit(info);
    refreshUnitsTable();
}

void TransportDockCompartment::onAddDrone()
{
    if (!manager_ || !manager_->droneFleet()) return;
    bool ok = false;
    auto name = QInputDialog::getText(
        this, QStringLiteral("Add Drone"),
        QStringLiteral("Drone name:"), QLineEdit::Normal,
        QStringLiteral("Drone 1"), &ok);
    if (!ok || name.isEmpty()) return;

    auto address = QInputDialog::getText(
        this, QStringLiteral("Add Drone"),
        QStringLiteral("UDP address (host:port):"),
        QLineEdit::Normal, QStringLiteral("127.0.0.1:14550"), &ok);
    if (!ok || address.isEmpty()) return;

    TransportUnitInfo info;
    info.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    info.name = name;
    info.type = TransportUnitInfo::Type::Drone;
    info.address = address;
    info.connectionType = QStringLiteral("udp");
    manager_->droneFleet()->addUnit(info);
    refreshUnitsTable();
}

void TransportDockCompartment::onRemoveUnit()
{
    if (!unitsTable_ || !manager_) return;
    int row = unitsTable_->currentRow();
    if (row < 0) return;

    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();
    int robotCount = robotFleet ? robotFleet->unitCount() : 0;

    if (row < robotCount) {
        robotFleet->removeUnit(row);
    } else {
        droneFleet->removeUnit(row - robotCount);
    }
    refreshUnitsTable();
}

void TransportDockCompartment::onConnectUnit()
{
    if (!unitsTable_ || !manager_) return;
    int row = unitsTable_->currentRow();
    if (row < 0) return;

    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();
    int robotCount = robotFleet ? robotFleet->unitCount() : 0;

    QString error;
    bool ok = false;
    if (row < robotCount) {
        auto *unit = robotFleet->unitAt(row);
        if (unit) ok = unit->connectDevice(&error);
    } else {
        auto *unit = droneFleet->unitAt(row - robotCount);
        if (unit) ok = unit->connectDevice(&error);
    }
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Connect Failed"), error);
    }
    refreshUnitsTable();
}

void TransportDockCompartment::onDisconnectUnit()
{
    if (!unitsTable_ || !manager_) return;
    int row = unitsTable_->currentRow();
    if (row < 0) return;

    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();
    int robotCount = robotFleet ? robotFleet->unitCount() : 0;

    if (row < robotCount) {
        auto *unit = robotFleet->unitAt(row);
        if (unit) unit->disconnectDevice();
    } else {
        auto *unit = droneFleet->unitAt(row - robotCount);
        if (unit) unit->disconnectDevice();
    }
    refreshUnitsTable();
}

void TransportDockCompartment::onManualDispatch()
{
    if (!manager_ || !manager_->facilityGraph()) return;

    auto stations = manager_->facilityGraph()->stations();
    if (stations.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Manual Dispatch"),
                                 QStringLiteral("No stations defined."));
        return;
    }

    QStringList stationNames;
    for (const auto &s : stations)
        stationNames << s.name;

    bool ok = false;
    auto srcName = QInputDialog::getItem(
        this, QStringLiteral("Manual Dispatch"),
        QStringLiteral("Source station:"), stationNames, 0, false, &ok);
    if (!ok) return;

    auto dstName = QInputDialog::getItem(
        this, QStringLiteral("Manual Dispatch"),
        QStringLiteral("Destination station:"), stationNames, 0, false, &ok);
    if (!ok) return;

    int srcIdx = stationNames.indexOf(srcName);
    int dstIdx = stationNames.indexOf(dstName);
    if (srcIdx < 0 || dstIdx < 0 || srcIdx == dstIdx) return;

    TransportTask task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.sourceStationId = stations[srcIdx].id;
    task.destStationId   = stations[dstIdx].id;
    task.createdAt = QDateTime::currentDateTime();
    task.priority = 5;

    manager_->dispatch(task);
    refreshTasksTable();
}

void TransportDockCompartment::onAddRule()
{
    if (!manager_ || !manager_->planner()) return;
    bool ok = false;
    auto name = QInputDialog::getText(
        this, QStringLiteral("Add Rule"),
        QStringLiteral("Rule name:"), QLineEdit::Normal,
        QStringLiteral("New Rule"), &ok);
    if (!ok || name.isEmpty()) return;

    TransportRule rule;
    rule.name = name;
    manager_->planner()->addRule(rule);
    refreshAIStatus();
}

void TransportDockCompartment::onRemoveRule()
{
    if (!manager_ || !manager_->planner() || !rulesTable_) return;
    int row = rulesTable_->currentRow();
    if (row < 0) return;
    manager_->planner()->removeRule(row);
    refreshAIStatus();
}

void TransportDockCompartment::onExportHistory()
{
    if (!manager_) return;
    auto path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export Transport History"),
        QStringLiteral("transport_history.csv"),
        QStringLiteral("CSV Files (*.csv)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Export Failed"),
                             QStringLiteral("Could not open file for writing."));
        return;
    }

    QTextStream out(&file);
    out << QStringLiteral("Date/Time,From,To,Unit,Duration(s),Distance(m),Status\n");

    auto *graph = manager_->facilityGraph();
    auto *robotFleet = manager_->robotFleet();
    auto *droneFleet = manager_->droneFleet();

    auto history = manager_->taskHistory();
    for (const auto &t : history) {
        // Resolve UUIDs to human-readable names
        QString fromName = t.sourceStationId;
        QString toName = t.destStationId;
        QString unitName = t.assignedUnitId;
        if (graph) {
            auto fromSt = graph->station(t.sourceStationId);
            if (!fromSt.id.isEmpty()) fromName = fromSt.name;
            auto toSt = graph->station(t.destStationId);
            if (!toSt.id.isEmpty()) toName = toSt.name;
        }
        if (robotFleet) {
            for (int u = 0; u < robotFleet->unitCount(); ++u) {
                if (robotFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = robotFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }
        if (droneFleet && unitName == t.assignedUnitId) {
            for (int u = 0; u < droneFleet->unitCount(); ++u) {
                if (droneFleet->unitAt(u)->info().id == t.assignedUnitId) {
                    unitName = droneFleet->unitAt(u)->info().name;
                    break;
                }
            }
        }

        out << t.completedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
            << QLatin1Char(',') << fromName
            << QLatin1Char(',') << toName
            << QLatin1Char(',') << unitName
            << QLatin1Char(',') << (t.durationMs / 1000)
            << QLatin1Char(',') << t.distanceTraveled
            << QLatin1Char(',') << taskStatusString(t.status)
            << QLatin1Char('\n');
    }
}

void TransportDockCompartment::onEmergencyStopAll()
{
    if (!manager_) return;

    // Stop all drones immediately
    if (manager_->droneFleet())
        manager_->droneFleet()->emergencyStopAll();

    // Cancel all tasks
    manager_->cancelAll();

    // Disconnect all robots
    if (manager_->robotFleet())
        manager_->robotFleet()->disconnectAll();

    refreshUnitsTable();
    refreshTasksTable();
}

} // namespace laserapp
