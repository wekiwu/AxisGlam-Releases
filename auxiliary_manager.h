#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>

class AuxScriptEngine;

namespace laserapp {

class AuxiliaryController;

/// Describes a job lifecycle event that can trigger auxiliary commands.
enum class AuxEvent {
	JobStarted = 0,
	JobPaused,
	JobResumed,
	JobCompletedSuccess,
	JobCompletedFailed,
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

/// Manages multiple AuxiliaryController devices and routes job lifecycle events
/// to them according to a user-configured binding table.
class AuxiliaryManager : public QObject {
	Q_OBJECT
public:
	explicit AuxiliaryManager(QObject *parent = nullptr);
	~AuxiliaryManager() override;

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

signals:
	void devicesChanged();
	void bindingsChanged();
	void eventFired(AuxEvent event, const QString &command);

private:
	void fireEvent(AuxEvent event);

	QVector<AuxiliaryController *> devices_;
	QVector<EventBinding> bindings_;
	AuxScriptEngine *scriptEngine_ = nullptr;
};

} // namespace laserapp
