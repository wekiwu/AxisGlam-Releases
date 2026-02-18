# Auxiliary Microcontroller I/O System Implementation Plan

## Overview
Add support for auxiliary microcontroller I/O (Arduino, Raspberry Pi, ESP32, etc.) to enable:
- Conveyor belt control
- Extra axes (rotary, U/V/W axes)
- Sensors & safety (door interlocks, temperature, flame detection)
- Auxiliary outputs (air assist, exhaust, lighting, vacuum table, coolant)
- All communication methods (USB/Serial and Network/WiFi)
- All complexity levels (simple on/off, PWM/analog, full axis control, sensor feedback)

**Status:** Planning complete, awaiting implementation
**Priority:** High (conveyor belt is immediate need)
**Estimated Effort:** Phase 1 = 3-4 weeks (core features)

---

## User Requirements (CONFIRMED)

- **Protocol:** Text protocol only (simple, Arduino-friendly)
- **Architecture:** Auxiliary Manager pattern (centralized, multi-device support)
- **Phase 1 Scope:** ALL features - Digital I/O, PWM, Job events, Manual commands, Conveyor
- **Communication:** Serial/USB first, then Network/WiFi
- **Conveyor:** High priority for Phase 1

---

## Architecture: Auxiliary Manager System

### System Diagram
```
MainWindow
    ↓ owns
AuxiliaryManager (singleton)
    ↓ manages
[AuxiliaryController]  [AuxiliaryController]  ...
    ↓ uses                  ↓ uses
[TextProtocol]         [TextProtocol]
    ↓ communicates          ↓ communicates
[SerialTransport]      [TcpTransport]
    ↓                       ↓
[Arduino USB]          [ESP32 WiFi]
```

### Event Flow
```
LaserController → jobStarted() signal
    ↓
AuxiliaryManager receives signal
    ↓
Looks up bound commands for "jobStarted" event
    ↓
Executes: "DIGITAL_WRITE 13 HIGH" on AuxiliaryController1
          "CONVEYOR START" on AuxiliaryController2
    ↓
Controllers send commands to hardware
```

---

## Key Components

### 1. AuxiliaryManager (Singleton)
- Registers auxiliary controllers
- Subscribes to main controller job events
- Routes commands to appropriate aux controller
- Provides UI with consolidated status

### 2. AuxiliaryController (Abstract Base)
- Inherits from QObject (not LaserController - different purpose)
- Methods: `connect()`, `disconnect()`, `sendCommand()`, `readInput()`, `writeOutput()`
- Signals: `connected()`, `disconnected()`, `inputChanged()`, `statusUpdated()`

### 3. Protocol Implementations
- `TextProtocolController` - Simple text commands (Arduino Serial)
- Future: `FirmataController`, `ModbusController`, `MqttController`

### 4. Job Event System
- Extend LaserController with signals:
  - `jobStarting()`, `jobStarted()`, `jobPaused()`, `jobResumed()`, `jobFinished()`
  - `layerStarting(int)`, `layerFinished(int)`

### 5. UI Components
- `AuxiliaryControlDock` - Main control panel
- Per-controller tabs with:
  - Connection controls (port/host selection, connect button)
  - Digital I/O grid (pin number, mode, state, toggle buttons)
  - PWM sliders (pin, frequency, duty cycle)
  - Analog input displays (pin, value, unit)
  - Manual command console
- Event binding panel: Link job events to aux commands

### 6. Configuration Storage
- Extend machine profiles with auxiliary device configs
- QSettings keys:
  - `AuxiliaryDevices/count`
  - `AuxiliaryDevices/<id>/name`
  - `AuxiliaryDevices/<id>/protocol`
  - `AuxiliaryDevices/<id>/connection` (serial/tcp/udp)
  - `AuxiliaryDevices/<id>/eventBindings`

---

## Text Protocol Specification

### Command Format
```
COMMAND [ARG1] [ARG2] ...\n
```

### Commands

| Command | Args | Description | Response |
|---------|------|-------------|----------|
| `PING` | - | Test connection | `PONG\n` |
| `VERSION` | - | Get firmware version | `VERSION <string>\n` |
| `PIN_MODE <pin> <mode>` | pin (int), mode (INPUT/OUTPUT/PWM) | Set pin mode | `OK\n` or `ERROR <msg>\n` |
| `DIGITAL_WRITE <pin> <value>` | pin (int), value (HIGH/LOW or 1/0) | Write digital pin | `OK\n` |
| `DIGITAL_READ <pin>` | pin (int) | Read digital pin | `<pin> <value>\n` |
| `ANALOG_WRITE <pin> <value>` | pin (int), value (0-255) | Write PWM | `OK\n` |
| `ANALOG_READ <pin>` | pin (int) | Read analog pin | `<pin> <value>\n` |
| `SERVO <pin> <angle>` | pin (int), angle (0-180) | Set servo position | `OK\n` |
| `CONVEYOR START` | - | Start conveyor | `OK\n` |
| `CONVEYOR STOP` | - | Stop conveyor | `OK\n` |
| `CONVEYOR SPEED <value>` | value (0-100) | Set speed % | `OK\n` |
| `ROTARY ANGLE <degrees>` | degrees (float) | Rotate to angle | `OK\n` |
| `STATUS` | - | Get all input states | `PIN <n> <state>[,PIN <n> <state>...]\n` |

---

## Phase 1 Implementation (3-4 weeks)

### Goal
Fully functional auxiliary I/O system with conveyor support, ready for production use.

### Features (ALL confirmed for Phase 1)
✅ Text protocol communication
✅ Serial/USB transport (QSerialPort)
✅ Digital I/O (read/write pins)
✅ PWM control (variable speed, 0-255)
✅ Job event binding system
✅ Manual command entry (debug console)
✅ Conveyor belt control (start/stop/speed)
✅ Multi-device support (connect multiple Arduinos/ESPs)
✅ Connection management (auto-reconnect)
✅ Status monitoring
✅ Configuration persistence (QSettings)

---

## Implementation Steps

### Step 1: Core Classes (Week 1, Days 1-3)

**Create: `auxiliary_controller.h/cpp` (300 lines)**
```cpp
class AuxiliaryController : public QObject {
    Q_OBJECT
public:
    enum class State { Disconnected, Connecting, Connected, Error };

    virtual bool connect(const QString &connectionString) = 0;
    virtual void disconnect() = 0;
    virtual void sendCommand(const QString &cmd) = 0;

    State state() const { return state_; }
    QString name() const { return name_; }

signals:
    void stateChanged(State newState);
    void commandSent(const QString &cmd);
    void responseReceived(const QString &response);
    void errorOccurred(const QString &error);

protected:
    State state_ = State::Disconnected;
    QString name_;
    QByteArray rxBuffer_;

    void processIncomingData(const QByteArray &data);
    void handleResponse(const QString &line);
};
```

**Create: `text_protocol_controller.h/cpp` (400 lines)**
```cpp
class TextProtocolController : public AuxiliaryController {
    Q_OBJECT
public:
    bool connect(const QString &portName, int baudRate = 115200);
    void sendCommand(const QString &cmd) override;

    // Convenience methods
    void pinMode(int pin, const QString &mode);  // "INPUT" or "OUTPUT"
    void digitalWrite(int pin, bool value);
    int digitalRead(int pin);
    void analogWrite(int pin, int value);  // PWM 0-255
    int analogRead(int pin);

private:
    std::unique_ptr<QSerialPort> serial_;
    QTimer *reconnectTimer_;
    QTimer *pingTimer_;  // Keep-alive
    QString lastPortName_;
    int lastBaudRate_;

    void onReadyRead();
    void attemptReconnect();
};
```

**Create: `auxiliary_manager.h/cpp` (500 lines)**
```cpp
class AuxiliaryManager : public QObject {
    Q_OBJECT
public:
    static AuxiliaryManager &instance();

    // Device management
    void addController(std::unique_ptr<AuxiliaryController> ctrl);
    void removeController(const QString &name);
    QVector<AuxiliaryController*> controllers() const;
    AuxiliaryController* controller(const QString &name) const;

    // Event binding
    struct EventBinding {
        QString eventName;       // "jobStarted", "jobFinished", etc.
        QString controllerName;  // Which controller to target
        QString command;         // Command to send
    };

    void bindEvent(const QString &eventName, const QString &ctrlName, const QString &cmd);
    void unbindEvent(const QString &eventName, const QString &ctrlName);
    QVector<EventBinding> bindings() const;

    // Event triggering
    void onJobStarted();
    void onJobFinished();
    void onJobPaused();
    void onJobResumed();
    void onLayerStarted(int layerIndex);
    void onLayerFinished(int layerIndex);

signals:
    void controllerAdded(const QString &name);
    void controllerRemoved(const QString &name);
    void eventExecuted(const QString &eventName, const QString &command);

private:
    AuxiliaryManager() = default;
    QMap<QString, std::unique_ptr<AuxiliaryController>> controllers_;
    QVector<EventBinding> bindings_;

    void executeBindings(const QString &eventName);
};
```

---

### Step 2: Job Event System (Week 1, Days 4-5)

**Modify: `laser_controller.h` (add 15 lines)**
Add signals to LaserController base class:
```cpp
signals:
    void jobStarting();   // Before job begins
    void jobStarted();    // Job has started
    void jobPaused();
    void jobResumed();
    void jobFinished(bool success);
    void layerStarting(int layerIndex);
    void layerFinished(int layerIndex);
```

**Modify: `grbl_controller.cpp` (add 50 lines)**
Emit events at key points:
- `startSendProgram()` → emit `jobStarting()`, then `jobStarted()`
- `pause()` → emit `jobPaused()`
- `resume()` → emit `jobResumed()`
- `sendNextIfPossible()` when queue empty → emit `jobFinished(true)`
- `cancelSendAndStop()` → emit `jobFinished(false)`

**Modify: `ruida_controller.cpp` (add 50 lines)**
Same event emissions at equivalent points in Ruida job lifecycle.

---

### Step 3: UI - Auxiliary Control Dock (Week 2)

**Create: `mainwindow_auxiliary_dock.cpp` (800 lines)**

**Main Dock Widget:**
```cpp
class AuxiliaryDockWidget : public QWidget {
    Q_OBJECT
public:
    explicit AuxiliaryDockWidget(QWidget *parent = nullptr);

private:
    QTabWidget *deviceTabs_;
    QPushButton *addDeviceBtn_;
    QPushButton *removeDeviceBtn_;

    void createDeviceTab(AuxiliaryController *ctrl);
    void onAddDevice();
    void onRemoveDevice();
};
```

**Per-Device Tab Contents:**
- **Connection Group**
  - Port/host combo box (auto-populated via QSerialPortInfo)
  - Baud rate combo (9600, 19200, 38400, 57600, 115200)
  - Connect/Disconnect button
  - Status indicator (green=connected, red=disconnected)

- **Manual Control Group**
  - Command text field
  - Send button
  - Response log (QTextEdit, read-only, scrolling)
  - Clear log button

- **Digital I/O Group**
  - Pin grid (12 rows for pins 2-13 on Arduino Uno)
  - Each row: Pin#, Mode combo (INPUT/OUTPUT), State indicator, Toggle button
  - "Read All" button

- **PWM Control Group**
  - Pin combo (3, 5, 6, 9, 10, 11 for Uno)
  - Value slider (0-255)
  - Value spin box
  - Set button

- **Conveyor Control Group** (if enabled)
  - Start button
  - Stop button
  - Speed slider (0-100%)
  - Speed display
  - Status label ("Running" / "Stopped")

**Create: `auxiliary_event_bindings_widget.h/cpp` (400 lines)**

**Event Binding Panel:**
- Table widget with columns: Event | Controller | Command | Actions
- Add Binding button
- Remove Binding button
- Edit Binding button

**Add Binding Dialog:**
- Event combo: "Job Started", "Job Finished", "Job Paused", "Job Resumed", "Layer Started", "Layer Finished"
- Controller combo: List of connected controllers
- Command text field with templates dropdown:
  - DIGITAL_WRITE 13 HIGH
  - DIGITAL_WRITE 13 LOW
  - ANALOG_WRITE 3 128
  - CONVEYOR START
  - CONVEYOR STOP
  - CONVEYOR SPEED 50
  - (Custom...)
- OK/Cancel buttons

---

### Step 4: Main Window Integration (Week 2)

**Modify: `mainwindow.h` (add 10 lines)**
```cpp
private:
    AuxiliaryDockWidget *auxiliaryDock_ = nullptr;
    AuxiliaryEventBindingsWidget *auxiliaryEventsWidget_ = nullptr;
    QDockWidget *auxiliaryDockContainer_ = nullptr;
```

**Modify: `mainwindow_init.cpp` (add 150 lines)**
Around line 3500 (after machine control panels):
```cpp
// Create Auxiliary Control Dock
auto *auxDockContainer = new QDockWidget("Auxiliary I/O", this);
auxiliaryDockContainer_ = auxDockContainer;

auto *auxWidget = new QWidget();
auto *auxLayout = new QVBoxLayout(auxWidget);

auxiliaryDock_ = new AuxiliaryDockWidget(auxWidget);
auxLayout->addWidget(auxiliaryDock_);

auxiliaryEventsWidget_ = new AuxiliaryEventBindingsWidget(auxWidget);
auxLayout->addWidget(auxiliaryEventsWidget_);

auxDockContainer->setWidget(auxWidget);
addDockWidget(Qt::RightDockWidgetArea, auxDockContainer);

// Connect to existing controllers
if (grblController_) {
    connect(grblController_, &GrblController::jobStarted,
            &AuxiliaryManager::instance(), &AuxiliaryManager::onJobStarted);
    connect(grblController_, &GrblController::jobFinished,
            &AuxiliaryManager::instance(), &AuxiliaryManager::onJobFinished);
    // ... other events
}
```

**Modify: `mainwindow_menus.cpp` (add 10 lines)**
Add to View menu:
```cpp
auto *auxDockAction = auxiliaryDockContainer_->toggleViewAction();
auxDockAction->setText("Auxiliary I/O");
viewMenu->addAction(auxDockAction);
```

---

### Step 5: Configuration Persistence (Week 3)

**Create: `auxiliary_settings.h/cpp` (300 lines)**

Load/save configuration:
```cpp
class AuxiliarySettings {
public:
    struct DeviceConfig {
        QString name;
        QString protocol;      // "text"
        QString connectionType; // "serial" or "tcp"
        QString connectionString; // "/dev/ttyUSB0" or "192.168.1.100:8080"
        int baudRate;          // For serial
        bool autoConnect;
    };

    struct EventBindingConfig {
        QString eventName;
        QString controllerName;
        QString command;
    };

    static QVector<DeviceConfig> loadDevices();
    static void saveDevices(const QVector<DeviceConfig> &devices);
    static QVector<EventBindingConfig> loadBindings();
    static void saveBindings(const QVector<EventBindingConfig> &bindings);
};
```

QSettings keys:
```
AuxiliaryDevices/count = 2
AuxiliaryDevices/1/name = "Arduino Exhaust"
AuxiliaryDevices/1/protocol = "text"
AuxiliaryDevices/1/connectionType = "serial"
AuxiliaryDevices/1/connectionString = "COM3"
AuxiliaryDevices/1/baudRate = 115200
AuxiliaryDevices/1/autoConnect = true

AuxiliaryBindings/count = 3
AuxiliaryBindings/1/event = "jobStarted"
AuxiliaryBindings/1/controller = "Arduino Exhaust"
AuxiliaryBindings/1/command = "DIGITAL_WRITE 13 HIGH"
```

Auto-load on startup in `mainwindow_init.cpp`:
```cpp
// Restore auxiliary devices
auto devices = AuxiliarySettings::loadDevices();
for (const auto &cfg : devices) {
    auto ctrl = std::make_unique<TextProtocolController>();
    ctrl->setName(cfg.name);
    if (cfg.autoConnect) {
        ctrl->connect(cfg.connectionString, cfg.baudRate);
    }
    AuxiliaryManager::instance().addController(std::move(ctrl));
}

// Restore event bindings
auto bindings = AuxiliarySettings::loadBindings();
for (const auto &b : bindings) {
    AuxiliaryManager::instance().bindEvent(b.eventName, b.controllerName, b.command);
}
```

---

### Step 6: Conveyor Controller (Week 3)

**Create: `conveyor_controller.h/cpp` (250 lines)**
```cpp
class ConveyorController : public QObject {
    Q_OBJECT
public:
    explicit ConveyorController(AuxiliaryController *auxCtrl, QObject *parent = nullptr);

    void start();
    void stop();
    void setSpeed(int speedPercent);  // 0-100

    bool isRunning() const { return running_; }
    int speed() const { return speed_; }

signals:
    void started();
    void stopped();
    void speedChanged(int newSpeed);

private:
    AuxiliaryController *auxCtrl_;
    bool running_ = false;
    int speed_ = 50;
};
```

Implementation sends:
- `start()` → `auxCtrl_->sendCommand("CONVEYOR START")`
- `stop()` → `auxCtrl_->sendCommand("CONVEYOR STOP")`
- `setSpeed(50)` → `auxCtrl_->sendCommand("CONVEYOR SPEED 50")`

Add to UI dock as optional "Conveyor" tab.

---

### Step 7: Testing & Documentation (Week 4)

**Create Example Arduino Sketch:**
`examples/auxiliary_io_basic.ino`:
```cpp
// Basic auxiliary I/O sketch for LaserApp
// Upload to Arduino Uno, Nano, or Mega
// Baud: 115200

#define CONVEYOR_PIN 9  // PWM pin for conveyor speed

bool conveyorRunning = false;
int conveyorSpeed = 50;  // 0-100%

void setup() {
  Serial.begin(115200);
  Serial.println("READY");
  pinMode(13, OUTPUT);  // Built-in LED
}

void loop() {
  if (!Serial.available()) return;

  String cmd = Serial.readStringUntil('\n');
  cmd.trim();

  if (cmd == "PING") {
    Serial.println("PONG");
  }
  else if (cmd == "VERSION") {
    Serial.println("VERSION LaserApp-Auxiliary-1.0");
  }
  else if (cmd == "CONVEYOR START") {
    conveyorRunning = true;
    analogWrite(CONVEYOR_PIN, map(conveyorSpeed, 0, 100, 0, 255));
    Serial.println("OK");
  }
  else if (cmd == "CONVEYOR STOP") {
    conveyorRunning = false;
    analogWrite(CONVEYOR_PIN, 0);
    Serial.println("OK");
  }
  else if (cmd.startsWith("CONVEYOR SPEED ")) {
    conveyorSpeed = cmd.substring(15).toInt();
    if (conveyorSpeed < 0) conveyorSpeed = 0;
    if (conveyorSpeed > 100) conveyorSpeed = 100;
    if (conveyorRunning) {
      analogWrite(CONVEYOR_PIN, map(conveyorSpeed, 0, 100, 0, 255));
    }
    Serial.println("OK");
  }
  else if (cmd.startsWith("PIN_MODE ")) {
    // Parse: PIN_MODE 13 OUTPUT
    int spaceIdx = cmd.indexOf(' ', 9);
    int pin = cmd.substring(9, spaceIdx).toInt();
    String mode = cmd.substring(spaceIdx + 1);

    if (mode == "OUTPUT") pinMode(pin, OUTPUT);
    else if (mode == "INPUT") pinMode(pin, INPUT);
    else if (mode == "INPUT_PULLUP") pinMode(pin, INPUT_PULLUP);

    Serial.println("OK");
  }
  else if (cmd.startsWith("DIGITAL_WRITE ")) {
    // Parse: DIGITAL_WRITE 13 HIGH
    int spaceIdx = cmd.indexOf(' ', 14);
    int pin = cmd.substring(14, spaceIdx).toInt();
    String value = cmd.substring(spaceIdx + 1);

    digitalWrite(pin, value == "HIGH" ? HIGH : LOW);
    Serial.println("OK");
  }
  else if (cmd.startsWith("DIGITAL_READ ")) {
    int pin = cmd.substring(13).toInt();
    int value = digitalRead(pin);
    Serial.print(pin);
    Serial.print(" ");
    Serial.println(value ? "HIGH" : "LOW");
  }
  else if (cmd.startsWith("ANALOG_WRITE ")) {
    // Parse: ANALOG_WRITE 9 128
    int spaceIdx = cmd.indexOf(' ', 13);
    int pin = cmd.substring(13, spaceIdx).toInt();
    int value = cmd.substring(spaceIdx + 1).toInt();

    analogWrite(pin, value);
    Serial.println("OK");
  }
  else if (cmd.startsWith("ANALOG_READ ")) {
    int pin = cmd.substring(12).toInt();
    int value = analogRead(pin);
    Serial.print(pin);
    Serial.print(" ");
    Serial.println(value);
  }
  else {
    Serial.println("ERROR Unknown command");
  }
}
```

**Create User Documentation:**
`AUXILIARY_IO_GUIDE.md`:
- Hardware setup instructions
- Arduino sketch upload guide
- Connection configuration
- Event binding examples
- Troubleshooting

**Testing Checklist:**
- [ ] Upload example sketch to Arduino Uno
- [ ] Connect via LaserApp, verify PING/PONG
- [ ] Toggle digital pins, verify LED responds
- [ ] Set PWM output, verify with multimeter
- [ ] Bind "Job Started" → "DIGITAL_WRITE 13 HIGH"
- [ ] Run laser job, verify pin 13 turns on
- [ ] Conveyor START command works
- [ ] Conveyor SPEED command adjusts PWM
- [ ] Conveyor STOP command works
- [ ] Auto-reconnect after cable disconnect
- [ ] Configuration persists across app restart
- [ ] Multiple devices can connect simultaneously
- [ ] Event bindings execute in correct order

---

## Files Summary

### New Files (7 files, ~3000 lines)

| File | Lines | Description |
|------|-------|-------------|
| `auxiliary_controller.h/cpp` | 300 | Abstract base class |
| `text_protocol_controller.h/cpp` | 400 | Serial protocol implementation |
| `auxiliary_manager.h/cpp` | 500 | Singleton coordinator |
| `mainwindow_auxiliary_dock.cpp` | 800 | UI dock widget |
| `auxiliary_event_bindings_widget.h/cpp` | 400 | Event binding UI |
| `auxiliary_settings.h/cpp` | 300 | Configuration persistence |
| `conveyor_controller.h/cpp` | 250 | Conveyor wrapper |
| **Total** | **~3000** | |

### Modified Files (7 files, ~300 lines)

| File | Lines | Changes |
|------|-------|---------|
| `laser_controller.h` | +15 | Add job event signals |
| `grbl_controller.cpp` | +50 | Emit job events |
| `ruida_controller.cpp` | +50 | Emit job events |
| `mainwindow.h` | +10 | Auxiliary manager member |
| `mainwindow_init.cpp` | +150 | Dock creation |
| `mainwindow_menus.cpp` | +10 | Menu item |
| `CMakeLists.txt` | +7 | New source files |
| **Total** | **~300** | |

---

## Risk Assessment

### Low Risk (Phase 1A - Core Classes Only)
Creating auxiliary_controller, text_protocol_controller, and auxiliary_manager files with NO modifications to existing code:
- **Risk:** Zero - only new files
- **Time:** 2-3 days
- **Benefit:** Can test architecture in isolation

### Medium Risk (Phase 1B - Job Events)
Adding signals to LaserController and emitting them in GRBL/Ruida:
- **Risk:** Low - additive changes only, no logic changes
- **Time:** 1-2 days
- **Benefit:** Enables event-driven auxiliary control

### High Value (Phase 1C - UI Integration)
Creating dock widgets and integrating with MainWindow:
- **Risk:** Low - mostly new UI code
- **Time:** 1 week
- **Benefit:** User-visible functionality

---

## Future Phases (Post Phase 1)

### Phase 2: Network Support (1-2 weeks)
- TCP/IP transport (WiFi/Ethernet)
- UDP broadcast commands
- MQTT pub/sub integration
- Network device discovery (mDNS)

### Phase 3: Advanced Protocols (2-3 weeks)
- Firmata controller (StandardFirmata compatibility)
- Modbus RTU/TCP (industrial PLCs)
- Custom binary protocol support

### Phase 4: Axis Control (2 weeks)
- Rotary axis configuration
- G-code generation for A/B/C/U/V/W axes
- Jog controls for auxiliary axes
- Coordinate transformation for cylindrical engraving

### Phase 5: Advanced Conveyor (1 week)
- Position tracking with encoder feedback
- Multi-part queuing (auto-advance)
- Belt limit switches
- Continuous feed mode (laser fires while belt moves)

---

## Git Workflow

**Current Status:** Plan complete, NOT implemented

**Next Steps:**
1. User fixes bugs on main branch first
2. Create feature branch: `git checkout -b feature/auxiliary-io`
3. Implement Phase 1A (core classes only) - zero risk
4. Test in isolation
5. Implement Phase 1B-D (full Phase 1)
6. Merge back to main when stable

**Branch Strategy:**
- Main branch: Bug fixes and stable features
- Feature branch: Auxiliary controller development
- Minimal merge conflicts expected (mostly new files)

---

## Notes

- **Plan source:** Generated from plan mode session on 2026-02-18
- **Original plan file:** `C:\Users\Wekiwu\.claude\plans\rippling-singing-patterson.md`
- **User confirmation:** All Phase 1 features confirmed, conveyor high priority
- **Architecture:** Option C (Auxiliary Manager) selected after design review
- **Protocol:** Text protocol only for Phase 1 (simple, Arduino-friendly)

---

**Ready to implement when user completes bug fixes on main branch.**
