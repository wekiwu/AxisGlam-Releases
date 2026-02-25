# Robotic Transport & AI Agent System — Implementation Plan

**Status:** Plan complete, NOT implemented  
**Priority:** Medium-High (R&D innovation, prize eligibility)  
**Depends on:** Auxiliary Controller system (AUXILIARY_CONTROLLER_PLAN.md)  
**Estimated effort:** 8–12 weeks across 4 phases

---

## 1. Overview

Add autonomous material transport to AxisGlam via wheeled robots (AGVs) and drones, coordinated by an AI decision-making agent. This extends the existing automation pipeline so that workpieces can be fetched, delivered, and routed between machines, storage, and inspection stations without manual intervention.

### Goals

1. **Wheeled robot control** — Drive AGVs/AMRs over serial or WiFi to move materials on the shop floor.
2. **Drone control** — Command small indoor drones (via MAVLink or vendor SDK) for vertical/overhead transport of lightweight materials.
3. **AI facility agent** — An ONNX-powered decision model that observes the job queue, machine states, material locations, and robot/drone availability to autonomously schedule transport tasks.
4. **R&D prize positioning** — Demonstrate a complete AI-driven smart-factory loop: design → cut/engrave → transport → inspect → store.

### Non-Goals (this plan)

- Outdoor or long-range drone flight.
- Full SLAM-based mapping (we rely on fiducial/beacon positioning).
- Robot arm manipulation (existing `KinematicsEngine` covers that separately).
- Hardware design of robots/drones (we control off-the-shelf units).

---

## 2. User Requirements

| # | Requirement |
|---|-------------|
| R1 | Add and configure wheeled robots (serial/WiFi) from the Auxiliary Controls UI. |
| R2 | Add and configure drones (MAVLink UDP or vendor serial) from a new drone panel. |
| R3 | Define facility layout: stations (machines, storage, inspection) and paths between them. |
| R4 | Manually command a robot/drone to move material from A to B. |
| R5 | AI agent automatically schedules transport when a job finishes or material is needed. |
| R6 | Monitor all robots/drones on a live facility map (position, battery, task, status). |
| R7 | Safety: geofencing, collision avoidance zones, low-battery auto-return, emergency stop. |
| R8 | Integration with AutomationPipeline: new stage types for fetch/deliver/drone-transport. |
| R9 | Logging and analytics for transport tasks (time, distance, success rate). |
| R10 | Works with zero robots configured (graceful no-op). |

---

## 3. Architecture

### 3.1 System Diagram

```
┌─────────────────────────────────────────────────────────────┐
│                        MainWindow                           │
│  ┌──────────────┐  ┌──────────────┐  ┌───────────────────┐  │
│  │ FleetManager │  │ Automation   │  │ Monitoring        │  │
│  │ (machines)   │  │ Pipeline     │  │ Dashboard         │  │
│  └──────┬───────┘  └──────┬───────┘  └───────┬───────────┘  │
│         │                 │                   │              │
│  ┌──────┴─────────────────┴───────────────────┴───────────┐  │
│  │                  TransportManager                      │  │
│  │  ┌─────────────┐ ┌──────────────┐ ┌─────────────────┐  │  │
│  │  │ RobotFleet  │ │ DroneFleet   │ │ FacilityGraph   │  │  │
│  │  │ Controller  │ │ Controller   │ │ (stations/paths)│  │  │
│  │  └──────┬──────┘ └──────┬───────┘ └────────┬────────┘  │  │
│  │         │               │                  │           │  │
│  │  ┌──────┴──────┐ ┌──────┴───────┐ ┌───────┴────────┐  │  │
│  │  │ RobotUnit[] │ │ DroneUnit[]  │ │ AITaskPlanner  │  │  │
│  │  └──────┬──────┘ └──────┬───────┘ └───────┬────────┘  │  │
│  └─────────┼───────────────┼─────────────────┼────────────┘  │
│            │               │                 │               │
└────────────┼───────────────┼─────────────────┼───────────────┘
             │               │                 │
        Serial/WiFi     MAVLink UDP      ONNX Runtime
        (AGV firmware)  (ArduPilot/PX4)  (decision model)
```

### 3.2 Integration Points with Existing Systems

| Existing System | Integration |
|-----------------|-------------|
| **AuxiliaryManager** | TransportManager registered as a typed accessory (like ConveyorController). Robot/drone devices can also be registered as AuxiliaryController instances for event binding. |
| **AutomationPipeline** | New `PipelineStageType` values: `RobotFetch`, `RobotDeliver`, `DroneTransport`, `AIDecision`. |
| **FleetManager** | Extended to relay transport status alongside machine status. TransportManager subscribes to `anySessionJobFinished` to trigger material pickup. |
| **MonitoringDashboard** | New tab/section showing transport unit positions, battery, active tasks. |
| **RemoteMonitorServer** | New REST/WebSocket endpoints for transport status and commands. |
| **KinematicsEngine** | Robot arm pick/place operations (already implemented) can be composed with AGV movement for full material handling. |
| **AiModelRunner** | Camera-based object detection (`detectObjectsYOLO`) used to verify material presence at stations. ONNX session infrastructure reused for AI planner model. |
| **AuxEvent** | New events: `TransportRequested`, `TransportCompleted`, `TransportFailed`, `RobotLowBattery`. |

### 3.3 Transport Task Flow

```
[Job finishes on Machine A]
        │
        ▼
[AuxEvent::JobCompletedSuccess fired]
        │
        ▼
[AITaskPlanner observes event]
  ├─ Checks: what material is at Machine A?
  ├─ Checks: where does it go next? (inspection? storage? Machine B?)
  ├─ Checks: which robot/drone is available and closest?
  └─ Decision: assign RobotUnit #2 to fetch from A, deliver to Storage Bay 3
        │
        ▼
[TransportManager::dispatch(task)]
  ├─ Sends navigation commands to RobotUnit #2
  ├─ Monitors position updates
  ├─ Confirms pickup (camera or sensor)
  ├─ Navigates to destination
  └─ Confirms delivery
        │
        ▼
[AuxEvent::TransportCompleted fired]
        │
        ▼
[AutomationPipeline advances to next stage]
```

---

## 4. Key Components

### 4.1 TransportManager (Singleton)

Central coordinator for all transport units and tasks.

```cpp
namespace laserapp {

class TransportManager : public QObject {
    Q_OBJECT
public:
    static TransportManager &instance();

    // Fleet access
    RobotFleetController *robotFleet() const;
    DroneFleetController *droneFleet() const;

    // Facility layout
    FacilityGraph *facilityGraph() const;

    // Task management
    QString dispatch(const TransportTask &task);   // returns task ID
    void cancelTask(const QString &taskId);
    void cancelAll();
    QVector<TransportTask> activeTasks() const;
    QVector<TransportTask> taskHistory() const;

    // AI planner
    AITaskPlanner *planner() const;
    void setAIPlannerEnabled(bool enabled);
    bool isAIPlannerEnabled() const;

    // Persistence
    void saveSettings(QSettings &s) const;
    void loadSettings(QSettings &s);

signals:
    void taskDispatched(const QString &taskId);
    void taskProgress(const QString &taskId, int percent, const QString &status);
    void taskCompleted(const QString &taskId, bool success);
    void unitStatusChanged(const QString &unitId);
    void facilityGraphChanged();
};

} // namespace laserapp
```

### 4.2 RobotUnit / DroneUnit

Represents a single physical transport device.

```cpp
struct TransportUnitInfo {
    QString id;              // UUID
    QString name;            // User label ("AGV-01", "Drone-Alpha")
    enum class Type { WheeledRobot, Drone };
    Type type;

    // Connection
    QString connectionType;  // "serial", "tcp", "udp"
    QString address;         // COM port, IP:port, etc.
    int baudRate = 115200;

    // State (read from device)
    enum class Status { Offline, Idle, Moving, Loading, Unloading, Charging, Error };
    Status status = Status::Offline;
    QPointF position;        // Current position in facility coords (meters)
    double heading = 0.0;    // Degrees
    int batteryPercent = -1; // -1 = unknown
    QString currentTaskId;

    // Capabilities
    double maxPayloadKg = 5.0;
    double maxSpeedMps = 1.0;     // meters/second
    double maxAltitudeM = 3.0;    // drones only
};
```

### 4.3 FacilityGraph

Describes the physical layout of the workshop/factory floor.

```cpp
struct FacilityStation {
    QString id;
    QString name;            // "Machine A", "Storage Bay 3", "Inspection"
    enum class Type { Machine, Storage, Inspection, ChargingDock, LoadingZone };
    Type type;
    QPointF position;        // Facility coords (meters)
    double radius = 0.5;     // Approach radius
    QString linkedSessionId; // For Machine type: MachineSession ID
};

struct FacilityPath {
    QString fromStationId;
    QString toStationId;
    double distance;         // meters (can be auto-calculated)
    bool bidirectional = true;
    bool droneOnly = false;  // e.g. over obstacles
    QVector<QPointF> waypoints; // Optional intermediate points
};

class FacilityGraph : public QObject {
    Q_OBJECT
public:
    // Station CRUD
    void addStation(const FacilityStation &station);
    void removeStation(const QString &id);
    void updateStation(const QString &id, const FacilityStation &station);
    QVector<FacilityStation> stations() const;

    // Path CRUD
    void addPath(const FacilityPath &path);
    void removePath(const QString &from, const QString &to);
    QVector<FacilityPath> paths() const;

    // Pathfinding
    QVector<QString> shortestRoute(const QString &from, const QString &to,
                                    bool droneCapable = false) const;
    double routeDistance(const QVector<QString> &route) const;

    // Geofence / no-go zones
    void addNoGoZone(const QRectF &zone, const QString &label);
    bool isInsideNoGoZone(const QPointF &pos) const;

    // Persistence
    QJsonObject toJson() const;
    static FacilityGraph fromJson(const QJsonObject &obj);

signals:
    void graphChanged();
};
```

### 4.4 Transport Protocols

#### 4.4.1 Wheeled Robot Protocol (Text-based, serial/TCP)

Extends the existing AuxiliaryController text protocol pattern:

```
>> GOTO X150.0 Y200.0          // Navigate to coordinates
<< OK MOVING
<< ARRIVED X150.0 Y200.0       // Async arrival notification

>> PICKUP                      // Actuate pickup mechanism
<< OK LOADED

>> DROPOFF                     // Actuate release mechanism
<< OK UNLOADED

>> POS?                        // Query position
<< POS X150.0 Y200.0 H90.0    // X, Y, Heading

>> BAT?                        // Query battery
<< BAT 78                      // Percent

>> STOP                        // Emergency stop
<< OK STOPPED

>> SPEED 0.5                   // Set speed (m/s)
<< OK SPEED 0.5

>> HOME                        // Return to charging dock
<< OK HOMING
```

#### 4.4.2 Drone Protocol (MAVLink subset)

For drones running ArduPilot or PX4:

| MAVLink Message | Purpose |
|-----------------|---------|
| `HEARTBEAT` | Connection keepalive, mode detection |
| `SET_POSITION_TARGET_LOCAL_NED` | Navigate to XYZ position |
| `COMMAND_LONG (MAV_CMD_NAV_TAKEOFF)` | Take off to altitude |
| `COMMAND_LONG (MAV_CMD_NAV_LAND)` | Land at current position |
| `COMMAND_LONG (MAV_CMD_NAV_RETURN_TO_LAUNCH)` | Return to home |
| `GLOBAL_POSITION_INT` / `LOCAL_POSITION_NED` | Position telemetry |
| `SYS_STATUS` | Battery voltage, remaining |
| `COMMAND_LONG (MAV_CMD_COMPONENT_ARM_DISARM)` | Arm/disarm motors |
| `STATUSTEXT` | Status messages from autopilot |

We implement a lightweight MAVLink v2 parser (header + CRC only, ~500 lines) rather than pulling the full MAVLink C library. Only the ~10 messages above are needed.

### 4.5 AITaskPlanner

The AI decision engine observes facility state and dispatches transport tasks.

```cpp
class AITaskPlanner : public QObject {
    Q_OBJECT
public:
    explicit AITaskPlanner(TransportManager *manager, QObject *parent = nullptr);

    // Enable/disable autonomous operation
    void setEnabled(bool enabled);
    bool isEnabled() const;

    // Decision mode
    enum class Mode {
        RuleBased,    // Simple if/then rules (no ONNX needed)
        ONNXModel,    // Neural network decision model
        Hybrid        // Rules + model confidence weighting
    };
    void setMode(Mode mode);
    Mode mode() const;

    // Manual trigger (also called automatically from event hooks)
    void evaluate();

    // Rule-based configuration
    struct Rule {
        QString name;
        AuxEvent triggerEvent;
        QString sourceStationType;   // "Machine", "Storage", etc.
        QString destStationType;
        TransportUnitInfo::Type preferredUnit; // Robot or Drone
        int priority = 5;           // 1=highest, 10=lowest
        bool enabled = true;
    };
    void addRule(const Rule &rule);
    void removeRule(int index);
    QVector<Rule> rules() const;

    // ONNX model for advanced decisions
    bool loadDecisionModel(const QString &modelPath, QString *error = nullptr);

signals:
    void decisionMade(const QString &description, const TransportTask &task);
    void evaluationComplete(int tasksDispatched);

private:
    // Gather state snapshot for decision input
    struct FacilityState {
        QVector<TransportUnitInfo> units;
        QVector<FacilityStation> stations;
        QVector<TransportTask> pendingJobs;
        QVector<TransportTask> activeTasks;
        QMap<QString, QString> materialLocations; // materialId -> stationId
    };
    FacilityState gatherState() const;

    // Decision methods
    QVector<TransportTask> evaluateRules(const FacilityState &state);
    QVector<TransportTask> evaluateONNX(const FacilityState &state);
    TransportTask selectBestUnit(const TransportTask &task,
                                  const FacilityState &state);
};
```

#### AI Model Input/Output Format

**Input tensor** (facility state vector):
```
[n_units × 6]  — for each robot/drone: x, y, battery%, is_idle, is_robot, speed
[n_stations × 4] — for each station: x, y, has_material, needs_material
[n_pending × 4]  — for each pending need: src_station, dst_station, priority, age_seconds
```

**Output tensor**:
```
[n_pending × n_units] — assignment probability matrix
```

The planner picks the highest-probability assignment per task with greedy matching, subject to constraints (battery > 20%, no-go zones, payload capacity).

### 4.6 TransportTask

```cpp
struct TransportTask {
    QString id;                // UUID
    QString sourceStationId;
    QString destStationId;
    QString assignedUnitId;    // Which robot/drone
    QString materialId;        // Optional: specific workpiece tracking

    enum class Status {
        Pending, Dispatched, EnRoute_Pickup, Loading,
        EnRoute_Delivery, Unloading, Completed, Failed, Cancelled
    };
    Status status = Status::Pending;

    int priority = 5;
    QDateTime createdAt;
    QDateTime completedAt;
    QString failureReason;

    // Metrics
    double distanceTraveled = 0.0;
    int durationMs = 0;
};
```

---

## 5. New Pipeline Stage Types

Extend `PipelineStageType` in `automation_pipeline.h`:

```cpp
enum class PipelineStageType {
    ConveyorAdvance,
    BarcodeVerify,
    JobExecute,
    CooldownWait,
    ConveyorEject,
    CustomScript,
    // --- New transport stages ---
    RobotFetch,         // Robot picks up material from a station
    RobotDeliver,       // Robot delivers material to a station
    DroneTransport,     // Drone carries material between stations
    AIDecision,         // AI planner evaluates and dispatches automatically
};
```

New fields in `PipelineStage`:
```cpp
struct PipelineStage {
    // ... existing fields ...
    QString sourceStationId;    // For RobotFetch, DroneTransport
    QString destStationId;      // For RobotDeliver, DroneTransport
    QString preferredUnitId;    // Optional: specific unit preference
    int timeoutMs = 120000;     // Max wait for transport completion
};
```

---

## 6. New AuxEvent Values

```cpp
enum class AuxEvent {
    JobStarted = 0,
    JobPaused,
    JobResumed,
    JobCompletedSuccess,
    JobCompletedFailed,
    // --- New transport events ---
    TransportRequested,
    TransportPickedUp,
    TransportDelivered,
    TransportFailed,
    RobotLowBattery,
    DroneEmergencyLand,
    Count,
};
```

---

## 7. UI Components

### 7.1 Facility Map Widget (`facility_map_widget.h/.cpp`)

A 2D overhead view of the workshop showing:
- Station positions (icons by type: machine, storage, inspection, dock)
- Robot/drone positions (animated dots with heading arrows)
- Paths between stations (lines, highlighted when in use)
- No-go zones (red shaded rectangles)
- Active task routes (animated dashed lines from source to destination)
- Click station to see details; click unit to see status
- Drag-and-drop to manually reposition stations in edit mode

### 7.2 Transport Dock (`transport_dock_compartment.h/.cpp`)

A `CanvasCompartment` (follows existing compartment pattern) with tabs:

| Tab | Content |
|-----|---------|
| **Units** | List of registered robots/drones with status badges, battery bars, connect/disconnect buttons. Add/remove/configure. |
| **Tasks** | Active transport tasks table (source, dest, unit, status, ETA). Manual dispatch button. |
| **Facility** | Embedded FacilityMapWidget with edit controls for stations and paths. |
| **AI Agent** | Enable/disable toggle, mode selector (Rule/ONNX/Hybrid), rule editor, decision log. |
| **History** | Completed task table with metrics (duration, distance, success rate). Export CSV. |

### 7.3 MainWindow Integration

- New menu item: **Automation → Transport Manager**
- New toolbar button group for transport (optional, can be in dock only)
- Status bar indicator when transport tasks are active
- MonitoringDashboard gets a "Transport" section

---

## 8. Safety System

| Safety Feature | Implementation |
|----------------|----------------|
| **Geofencing** | `FacilityGraph::isInsideNoGoZone()` checked before every GOTO command. Movement refused if destination or path intersects a no-go zone. |
| **Low battery auto-return** | `RobotUnit`/`DroneUnit` monitors battery. Below 20%: finish current task then return to charging dock. Below 10%: abort task, return immediately. |
| **Emergency stop** | Global E-stop button in transport dock sends `STOP` to all robots, `MAV_CMD_NAV_LAND` to all drones. Also triggered by safety interlocks. |
| **Collision avoidance** | Software-level: units report positions; TransportManager refuses overlapping GOTO targets. Hardware-level: relies on onboard sensors (ultrasonic, LiDAR). |
| **Communication timeout** | If no heartbeat/position update for 10 seconds: mark unit as Error, pause dependent pipeline stages, alert user. |
| **Drone altitude limit** | Configurable max altitude (default 3m). Enforced in MAVLink command generation. |
| **Payload weight check** | Task assignment checks `maxPayloadKg` before dispatching. |

---

## 9. Phase Plan

### Phase 1: Wheeled Robot Controller (Weeks 1–3)

**Goal:** Connect to AGVs, send navigation commands, track position.

| Step | Description | Files |
|------|-------------|-------|
| 1.1 | Create `TransportManager` singleton with settings persistence | `transport_manager.h/cpp` |
| 1.2 | Create `RobotUnit` class with text protocol (serial/TCP) | `robot_unit.h/cpp` |
| 1.3 | Create `RobotFleetController` managing multiple `RobotUnit` instances | `robot_fleet_controller.h/cpp` |
| 1.4 | Create `TransportTask` struct and task queue in `TransportManager` | `transport_manager.h/cpp` |
| 1.5 | Manual dispatch: send robot from station A to station B | `transport_manager.cpp` |
| 1.6 | Basic transport dock UI (Units tab, Tasks tab) | `transport_dock_compartment.h/cpp` |
| 1.7 | Add `RobotFetch` / `RobotDeliver` to `PipelineStageType` | `automation_pipeline.h/cpp` |
| 1.8 | Add transport `AuxEvent` values | `auxiliary_manager.h/cpp` |
| 1.9 | Wire into `MainWindow` (dock registration, menu item) | `mainwindow_docks_transport.cpp` |

**Deliverable:** User can add a wheeled robot, connect over serial, and dispatch fetch/deliver tasks manually or via AutomationPipeline.

### Phase 2: Facility Graph & Map (Weeks 3–5)

**Goal:** Define workshop layout, pathfinding, visual map.

| Step | Description | Files |
|------|-------------|-------|
| 2.1 | `FacilityGraph` class with station/path CRUD and Dijkstra routing | `facility_graph.h/cpp` |
| 2.2 | `FacilityMapWidget` 2D overhead view with Qt painting | `facility_map_widget.h/cpp` |
| 2.3 | Station editor dialog (add/edit station properties) | `facility_station_dialog.h/cpp` |
| 2.4 | No-go zone editor | `facility_graph.cpp` |
| 2.5 | Integrate map into transport dock (Facility tab) | `transport_dock_compartment.cpp` |
| 2.6 | Link stations to `MachineSession` IDs | `facility_graph.h` |
| 2.7 | Persistence: save/load facility graph to JSON | `facility_graph.cpp` |
| 2.8 | PathNavigator: translate station-to-station route into GOTO commands | `robot_unit.cpp` |

**Deliverable:** User can design facility layout, see robots on the map, and robots follow graph paths.

### Phase 3: Drone Controller (Weeks 5–8)

**Goal:** Add drone support via MAVLink protocol.

| Step | Description | Files |
|------|-------------|-------|
| 3.1 | MAVLink v2 minimal parser (pack/unpack ~10 message types) | `mavlink_parser.h/cpp` |
| 3.2 | `DroneUnit` class wrapping MAVLink over UDP socket | `drone_unit.h/cpp` |
| 3.3 | `DroneFleetController` managing multiple drones | `drone_fleet_controller.h/cpp` |
| 3.4 | Takeoff / land / navigate / RTL commands | `drone_unit.cpp` |
| 3.5 | Battery and position telemetry | `drone_unit.cpp` |
| 3.6 | `DroneTransport` pipeline stage | `automation_pipeline.cpp` |
| 3.7 | Safety: altitude limit, geofencing, emergency land | `drone_unit.cpp`, `transport_manager.cpp` |
| 3.8 | Drone icons on facility map | `facility_map_widget.cpp` |
| 3.9 | Drone configuration UI in transport dock | `transport_dock_compartment.cpp` |

**Deliverable:** User can add indoor drones, fly transport missions between stations, with safety enforcement.

### Phase 4: AI Task Planner (Weeks 8–12)

**Goal:** Autonomous transport scheduling via rule engine and ONNX model.

| Step | Description | Files |
|------|-------------|-------|
| 4.1 | `AITaskPlanner` class with rule-based evaluation | `ai_task_planner.h/cpp` |
| 4.2 | Rule editor UI (trigger event → source → dest → unit preference) | `transport_dock_compartment.cpp` |
| 4.3 | Hook planner to `AuxEvent` signals (auto-evaluate on job complete, etc.) | `ai_task_planner.cpp` |
| 4.4 | State snapshot serialization (facility state → tensor) | `ai_task_planner.cpp` |
| 4.5 | ONNX decision model loading and inference | `ai_task_planner.cpp` |
| 4.6 | Hybrid mode: merge rule output with model confidence | `ai_task_planner.cpp` |
| 4.7 | Decision log UI (what the AI decided and why) | `transport_dock_compartment.cpp` |
| 4.8 | Camera verification: use `AiModelRunner::detectObjectsYOLO()` to confirm material presence at stations before/after transport | `ai_task_planner.cpp` |
| 4.9 | `AIDecision` pipeline stage type | `automation_pipeline.cpp` |
| 4.10 | Transport analytics: success rate, avg time, distance stats | `transport_manager.cpp` |
| 4.11 | REST API endpoints for remote transport commands | `remote_monitor_server.cpp` |

**Deliverable:** Full autonomous material transport loop. AI observes job completions, dispatches the best available robot/drone, verifies delivery with camera, and logs analytics.

---

## 10. File Summary

### New Files (~5500 lines)

| File | Lines (est.) | Purpose |
|------|-------------|---------|
| `transport_manager.h` | 120 | TransportManager singleton, TransportTask struct |
| `transport_manager.cpp` | 400 | Task dispatch, unit coordination, safety checks, persistence |
| `robot_unit.h` | 80 | RobotUnit class, TransportUnitInfo struct |
| `robot_unit.cpp` | 350 | Text protocol communication, navigation, position tracking |
| `robot_fleet_controller.h` | 50 | Fleet of wheeled robots |
| `robot_fleet_controller.cpp` | 200 | Multi-robot management |
| `drone_unit.h` | 80 | DroneUnit class |
| `drone_unit.cpp` | 400 | MAVLink communication, flight commands, telemetry |
| `drone_fleet_controller.h` | 50 | Fleet of drones |
| `drone_fleet_controller.cpp` | 200 | Multi-drone management |
| `mavlink_parser.h` | 100 | MAVLink v2 message definitions and CRC |
| `mavlink_parser.cpp` | 400 | Pack/unpack/validate MAVLink frames |
| `facility_graph.h` | 100 | FacilityStation, FacilityPath, FacilityGraph |
| `facility_graph.cpp` | 350 | CRUD, Dijkstra pathfinding, no-go zones, JSON persistence |
| `facility_map_widget.h` | 60 | 2D facility map QWidget |
| `facility_map_widget.cpp` | 500 | Painting, interaction, drag-drop editing |
| `facility_station_dialog.h` | 30 | Station editor dialog |
| `facility_station_dialog.cpp` | 150 | Station properties form |
| `ai_task_planner.h` | 100 | AITaskPlanner class, Rule struct |
| `ai_task_planner.cpp` | 500 | Rule evaluation, ONNX inference, event hooks |
| `transport_dock_compartment.h` | 60 | Transport dock UI |
| `transport_dock_compartment.cpp` | 600 | 5-tab UI (Units, Tasks, Facility, AI Agent, History) |
| `mainwindow_docks_transport.cpp` | 150 | MainWindow integration for transport dock |

### Modified Files (~400 lines changed)

| File | Changes |
|------|---------|
| `automation_pipeline.h/cpp` | Add `RobotFetch`, `RobotDeliver`, `DroneTransport`, `AIDecision` stage types + execution logic (~80 lines) |
| `auxiliary_manager.h/cpp` | Add transport `AuxEvent` values + labels (~30 lines) |
| `mainwindow.h` | Add `TransportManager*` member, transport dock pointer, menu action (~15 lines) |
| `mainwindow_init.cpp` | Create and register transport dock (~20 lines) |
| `mainwindow_menus.cpp` | Add Automation → Transport Manager menu item (~10 lines) |
| `monitoring_dashboard.h/cpp` | Add transport status section (~60 lines) |
| `remote_monitor_server.h/cpp` | Add `/api/transport/*` REST endpoints (~80 lines) |
| `fleet_manager.h/cpp` | Relay transport signals alongside machine signals (~30 lines) |
| `CMakeLists.txt` | Add new source files (~25 lines) |

---

## 11. Risk Assessment

| Risk | Likelihood | Impact | Mitigation |
|------|-----------|--------|------------|
| No standardized AGV protocol | Medium | Medium | Our text protocol is simple enough to implement on any Arduino/ESP32. Provide reference firmware. |
| MAVLink complexity | Medium | Medium | We only implement ~10 message types. Full MAVLink library not needed. |
| Indoor drone GPS unreliability | High | High | Use local NED coordinates, not GPS. Rely on companion computer positioning (ArUco markers, UWB beacons). |
| AI model training data scarcity | Medium | Low | Rule-based mode works without any model. ONNX model is optional enhancement. |
| Safety liability | Low | High | Software-enforced geofencing, altitude limits, E-stop. Recommend safety enclosures for drones. Clear disclaimers. |
| Feature scope creep | Medium | Medium | Strict phase boundaries. Phase 1 is useful standalone (robots only, no AI). |

---

## 12. R&D Prize Positioning

This system demonstrates several AI/automation innovations:

1. **AI-driven autonomous logistics** — Neural network observes factory state and makes real-time transport decisions.
2. **Multi-modal transport** — Seamless coordination of ground robots and aerial drones.
3. **Computer vision verification** — YOLO object detection confirms material presence, closing the automation loop.
4. **Digital twin facility model** — Graph-based workshop representation enables simulation and optimization.
5. **End-to-end smart manufacturing** — Design → fabrication → transport → inspection → storage, all orchestrated by AI.
6. **Open protocol design** — Simple text protocol means any maker can build a compatible robot with an Arduino.

### Talking Points for Grant/Prize Applications

- "AxisGlam is the first open laser cutter software to integrate autonomous material transport with AI scheduling."
- "Our facility graph model enables simulation of transport efficiency before purchasing physical robots."
- "The system reduces human handling of hot/sharp laser-cut materials, improving workplace safety."
- "Rule-based fallback ensures reliability even without AI model training — the AI enhances, not replaces."

---

## 13. Future Extensions (Post-Plan)

| Extension | Description |
|-----------|-------------|
| Multi-floor support | Elevator stations in facility graph; drones for inter-floor transport |
| Fleet optimization | Traveling salesman / vehicle routing algorithms for batch transport |
| Predictive scheduling | AI predicts when jobs will finish and pre-positions robots |
| Digital twin simulation | Run transport simulation on facility graph without physical robots |
| ROS2 bridge | Optional ROS2 node for integration with industrial robot ecosystems |
| Mobile app | Monitor transport fleet from phone via RemoteMonitorServer API |
| Workpiece tracking | RFID/barcode tags on materials; full chain-of-custody logging |

---

## 14. Git Workflow

```
main
 └── feature/robotic-transport
      ├── Phase 1 commits (robot controller + basic UI)
      ├── Phase 2 commits (facility graph + map)
      ├── Phase 3 commits (drone controller)
      └── Phase 4 commits (AI planner)
```

Each phase ends with a buildable, testable milestone. Merge to `main` after each phase if stable.
