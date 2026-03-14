// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>
#include <functional>

class AuxScriptEngine;

namespace laserapp {

class AuxiliaryController;
class ConveyorController;
class PlasmaThcController;
class VacuumTableController;
class DustCollectionController;
class EnclosureController;
class VariableAirAssistController;

/// Describes a job lifecycle event that can trigger auxiliary commands.
enum class AuxEvent {
	JobStarted = 0,
	JobPaused,
	JobResumed,
	JobCompletedSuccess,
	JobCompletedFailed,
	TransportRequested,
	TransportPickedUp,
	TransportDelivered,
	TransportFailed,
	RobotLowBattery,
	DroneEmergencyLand,
	Count, // sentinel
};

/// Returns a human-readable label for the given event.
QString auxEventLabel(AuxEvent event);

/// A single event binding: "when <event> fires, send <command> to device at <deviceIndex>."
struct EventBinding {
	AuxEvent event = AuxEvent::JobStarted;
	int deviceIndex = 0;
	QString command;
	bool enabled = true;
};

/// A safety interlock: monitors a pin on a device and triggers an action
/// when the pin reaches an unsafe state.
struct SafetyInterlock {
	int deviceIndex = 0;
	int pin = 2;
	int unsafeValue = 0;    // pin value that means "unsafe" (0 or 1)
	enum Action { Warn, Pause, Abort };
	Action action = Warn;
	QString label;           // e.g. "Door Switch", "Water Flow"
	bool enabled = true;
	bool tripped = false;
};

/// Manages multiple AuxiliaryController devices and routes job lifecycle events
/// to them according to a user-configured binding table.
class AuxiliaryManager : public QObject {
	Q_OBJECT
public:
	explicit AuxiliaryManager(QObject *parent = nullptr);
	~AuxiliaryManager() override;

	// Job context — metadata about the currently running job, available to scripts.
	struct JobContext {
		QString fileName;
		int layerCount = 0;
		int totalLines = 0;
	};

	void setJobContext(const QString &fileName, int layerCount, int totalLines);
	const JobContext &jobContext() const { return jobContext_; }

	// Device management
	int deviceCount() const;
	AuxiliaryController *deviceAt(int index) const;
	void addDevice(AuxiliaryController *device);
	void removeDevice(int index);
	void removeDevice(AuxiliaryController *device);

	// Event binding management
	int bindingCount() const;
	const EventBinding &bindingAt(int index) const;
	void addBinding(const EventBinding &binding);
	void updateBinding(int index, const EventBinding &binding);
	void removeBinding(int index);
	const QVector<EventBinding> &bindings() const;

	// Job lifecycle event handlers — called by MainWindow callback bridging.
	void onJobStarted();
	void onJobPaused();
	void onJobResumed();
	void onJobCompleted(bool success);

	// Fire a single binding manually (for testing).
	void fireBinding(int index);

	// Persistence
	void saveSettings(QSettings &s) const;
	void loadSettings(QSettings &s);

	// Serial port enumeration helper.
	static QStringList availableSerialPorts();

	// Scripting engine
	AuxScriptEngine *scriptEngine();

	// Safety interlocks
	int interlockCount() const;
	const SafetyInterlock &interlockAt(int index) const;
	void addInterlock(const SafetyInterlock &interlock);
	void removeInterlock(int index);
	const QVector<SafetyInterlock> &interlocks() const;

	// Callbacks set by MainWindow to pause/abort the laser job.
	std::function<void()> onInterlockPause;
	std::function<void()> onInterlockAbort;

	// -- Typed accessory controllers ----------------------------------------
	// These are lazily created wrappers around specific devices.

	ConveyorController *conveyor() const { return conveyor_; }
	void setConveyor(ConveyorController *c) { conveyor_ = c; }

	PlasmaThcController *plasmaTHC() const { return plasmaTHC_; }
	void setPlasmaTHC(PlasmaThcController *c) { plasmaTHC_ = c; }

	VacuumTableController *vacuumTable() const { return vacuumTable_; }
	void setVacuumTable(VacuumTableController *c) { vacuumTable_ = c; }

	DustCollectionController *dustCollection() const { return dustCollection_; }
	void setDustCollection(DustCollectionController *c) { dustCollection_ = c; }

	EnclosureController *enclosure() const { return enclosure_; }
	void setEnclosure(EnclosureController *c) { enclosure_ = c; }

	VariableAirAssistController *airAssist() const { return airAssist_; }
	void setAirAssist(VariableAirAssistController *c) { airAssist_ = c; }

signals:
	void devicesChanged();
	void bindingsChanged();
	void eventFired(AuxEvent event, const QString &command);
	void interlocksChanged();
	void interlockTripped(int index, const QString &label);
	void interlockCleared(int index, const QString &label);

private:
	void fireEvent(AuxEvent event);
	void onPinStateChanged(int deviceIndex, int pin, int value);
	void setupDeviceWatches(int deviceIndex);

	QVector<AuxiliaryController *> devices_;
	QVector<EventBinding> bindings_;
	QVector<SafetyInterlock> interlocks_;
	AuxScriptEngine *scriptEngine_ = nullptr;
	JobContext jobContext_;

	// Typed accessory controller pointers (not owned — caller manages lifetime)
	ConveyorController *conveyor_ = nullptr;
	PlasmaThcController *plasmaTHC_ = nullptr;
	VacuumTableController *vacuumTable_ = nullptr;
	DustCollectionController *dustCollection_ = nullptr;
	EnclosureController *enclosure_ = nullptr;
	VariableAirAssistController *airAssist_ = nullptr;
};

} // namespace laserapp
