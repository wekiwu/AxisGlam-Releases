// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"
#include "text_protocol_controller.h"
#include "aux_script_engine.h"

#if defined(LASERAPP_USE_QT_SERIALPORT)
	#include <QSerialPortInfo>
#endif

namespace laserapp {

QString auxEventLabel(AuxEvent event) {
	switch (event) {
	case AuxEvent::JobStarted:          return QStringLiteral("Job Started");
	case AuxEvent::JobPaused:           return QStringLiteral("Job Paused");
	case AuxEvent::JobResumed:          return QStringLiteral("Job Resumed");
	case AuxEvent::JobCompletedSuccess: return QStringLiteral("Job Completed (Success)");
	case AuxEvent::JobCompletedFailed:  return QStringLiteral("Job Completed (Failed)");
	case AuxEvent::TransportRequested:  return QStringLiteral("Transport Requested");
	case AuxEvent::TransportPickedUp:   return QStringLiteral("Transport Picked Up");
	case AuxEvent::TransportDelivered:  return QStringLiteral("Transport Delivered");
	case AuxEvent::TransportFailed:     return QStringLiteral("Transport Failed");
	case AuxEvent::RobotLowBattery:     return QStringLiteral("Robot Low Battery");
	case AuxEvent::DroneEmergencyLand:  return QStringLiteral("Drone Emergency Land");
	default: return QStringLiteral("Unknown");
	}
}

AuxiliaryManager::AuxiliaryManager(QObject *parent)
	: QObject(parent)
	, scriptEngine_(new AuxScriptEngine(this, this)) {}

AuxiliaryManager::~AuxiliaryManager() {
	// Disconnect all devices
	for (AuxiliaryController *dev : devices_) {
		if (dev->isConnected()) {
			dev->disconnectDevice();
		}
	}
	qDeleteAll(devices_);
	devices_.clear();
}

int AuxiliaryManager::deviceCount() const {
	return devices_.size();
}

AuxiliaryController *AuxiliaryManager::deviceAt(int index) const {
	if (index < 0 || index >= devices_.size()) return nullptr;
	return devices_[index];
}

void AuxiliaryManager::addDevice(AuxiliaryController *device) {
	if (!device || devices_.contains(device)) return;
	device->setParent(this);
	const int devIdx = devices_.size();
	devices_.push_back(device);

	// Wire pin state changes for safety interlocks
	connect(device, &AuxiliaryController::pinStateChanged,
			this, [this, devIdx](int pin, int value) {
				onPinStateChanged(devIdx, pin, value);
			});

	// When device connects, set up watches for any interlocks on this device
	connect(device, &AuxiliaryController::connected,
			this, [this, devIdx]() {
				setupDeviceWatches(devIdx);
			});

	emit devicesChanged();
}

void AuxiliaryManager::removeDevice(int index) {
	if (index < 0 || index >= devices_.size()) return;
	AuxiliaryController *dev = devices_.takeAt(index);
	if (dev->isConnected()) {
		dev->disconnectDevice();
	}
	dev->deleteLater();

	// Adjust binding indices
	for (int i = bindings_.size() - 1; i >= 0; --i) {
		if (bindings_[i].deviceIndex == index) {
			bindings_.removeAt(i);
		} else if (bindings_[i].deviceIndex > index) {
			bindings_[i].deviceIndex--;
		}
	}

	// Adjust interlock indices
	for (int i = interlocks_.size() - 1; i >= 0; --i) {
		if (interlocks_[i].deviceIndex == index) {
			interlocks_.removeAt(i);
		} else if (interlocks_[i].deviceIndex > index) {
			interlocks_[i].deviceIndex--;
		}
	}

	emit devicesChanged();
	emit bindingsChanged();
	emit interlocksChanged();
}

void AuxiliaryManager::removeDevice(AuxiliaryController *device) {
	const int idx = devices_.indexOf(device);
	if (idx >= 0) {
		removeDevice(idx);
	}
}

int AuxiliaryManager::bindingCount() const {
	return bindings_.size();
}

const EventBinding &AuxiliaryManager::bindingAt(int index) const {
	return bindings_[index];
}

void AuxiliaryManager::addBinding(const EventBinding &binding) {
	bindings_.push_back(binding);
	emit bindingsChanged();
}

void AuxiliaryManager::updateBinding(int index, const EventBinding &binding) {
	if (index < 0 || index >= bindings_.size()) return;
	bindings_[index] = binding;
	emit bindingsChanged();
}

void AuxiliaryManager::removeBinding(int index) {
	if (index < 0 || index >= bindings_.size()) return;
	bindings_.removeAt(index);
	emit bindingsChanged();
}

const QVector<EventBinding> &AuxiliaryManager::bindings() const {
	return bindings_;
}

AuxScriptEngine *AuxiliaryManager::scriptEngine() {
	return scriptEngine_;
}

void AuxiliaryManager::setJobContext(const QString &fileName, int layerCount, int totalLines) {
	jobContext_.fileName = fileName;
	jobContext_.layerCount = layerCount;
	jobContext_.totalLines = totalLines;
}

// --- Safety interlocks ---

int AuxiliaryManager::interlockCount() const {
	return interlocks_.size();
}

const SafetyInterlock &AuxiliaryManager::interlockAt(int index) const {
	return interlocks_[index];
}

void AuxiliaryManager::addInterlock(const SafetyInterlock &interlock) {
	interlocks_.push_back(interlock);
	// Start watching the pin if the device is connected
	setupDeviceWatches(interlock.deviceIndex);
	emit interlocksChanged();
}

void AuxiliaryManager::removeInterlock(int index) {
	if (index < 0 || index >= interlocks_.size()) return;
	interlocks_.removeAt(index);
	emit interlocksChanged();
}

const QVector<SafetyInterlock> &AuxiliaryManager::interlocks() const {
	return interlocks_;
}

void AuxiliaryManager::setupDeviceWatches(int deviceIndex) {
	auto *dev = deviceAt(deviceIndex);
	if (!dev || !dev->isConnected()) return;
	for (const auto &il : interlocks_) {
		if (il.deviceIndex == deviceIndex && il.enabled) {
			dev->watchPin(il.pin);
		}
	}
}

void AuxiliaryManager::onPinStateChanged(int deviceIndex, int pin, int value) {
	for (int i = 0; i < interlocks_.size(); ++i) {
		auto &il = interlocks_[i];
		if (il.deviceIndex != deviceIndex || il.pin != pin || !il.enabled) continue;

		const bool unsafe = (value == il.unsafeValue);
		if (unsafe && !il.tripped) {
			il.tripped = true;
			emit interlockTripped(i, il.label);
			switch (il.action) {
			case SafetyInterlock::Pause:
				if (onInterlockPause) onInterlockPause();
				break;
			case SafetyInterlock::Abort:
				if (onInterlockAbort) onInterlockAbort();
				break;
			case SafetyInterlock::Warn:
				break;
			}
		} else if (!unsafe && il.tripped) {
			il.tripped = false;
			emit interlockCleared(i, il.label);
		}
	}
}

// --- Job lifecycle event handlers ---

void AuxiliaryManager::onJobStarted() {
	fireEvent(AuxEvent::JobStarted);
}

void AuxiliaryManager::onJobPaused() {
	fireEvent(AuxEvent::JobPaused);
}

void AuxiliaryManager::onJobResumed() {
	fireEvent(AuxEvent::JobResumed);
}

void AuxiliaryManager::onJobCompleted(bool success) {
	fireEvent(success ? AuxEvent::JobCompletedSuccess : AuxEvent::JobCompletedFailed);
}

void AuxiliaryManager::fireBinding(int index) {
	if (index < 0 || index >= bindings_.size()) return;
	const EventBinding &b = bindings_[index];
	if (!b.enabled) return;
	AuxiliaryController *dev = deviceAt(b.deviceIndex);
	if (!dev || !dev->isConnected()) return;
	dev->sendCommandAsync(b.command);
	emit eventFired(b.event, b.command);
}

void AuxiliaryManager::fireEvent(AuxEvent event) {
	for (int i = 0; i < bindings_.size(); ++i) {
		const EventBinding &b = bindings_[i];
		if (b.event != event || !b.enabled) continue;
		AuxiliaryController *dev = deviceAt(b.deviceIndex);
		if (!dev || !dev->isConnected()) continue;
		dev->sendCommandAsync(b.command);
		emit eventFired(event, b.command);
	}

	// Run event script if configured
	if (scriptEngine_ && !scriptEngine_->script().isEmpty() && !scriptEngine_->isRunning()) {
		scriptEngine_->runScript(scriptEngine_->script(), 0, auxEventLabel(event));
	}
}

// --- Persistence ---

void AuxiliaryManager::saveSettings(QSettings &s) const {
	s.beginGroup(QStringLiteral("AuxiliaryIO"));

	// Save devices
	s.beginWriteArray(QStringLiteral("Devices"), devices_.size());
	for (int i = 0; i < devices_.size(); ++i) {
		s.setArrayIndex(i);
		s.setValue(QStringLiteral("name"), devices_[i]->deviceName());
		// Save connection info for TextProtocolController
		if (auto *tpc = qobject_cast<TextProtocolController *>(devices_[i])) {
			s.setValue(QStringLiteral("portName"), tpc->portName());
			s.setValue(QStringLiteral("baudRate"), tpc->baudRate());
			s.setValue(QStringLiteral("transport"), QStringLiteral("serial"));
		}
	}
	s.endArray();

	// Save bindings
	s.beginWriteArray(QStringLiteral("Bindings"), bindings_.size());
	for (int i = 0; i < bindings_.size(); ++i) {
		s.setArrayIndex(i);
		s.setValue(QStringLiteral("event"), static_cast<int>(bindings_[i].event));
		s.setValue(QStringLiteral("deviceIndex"), bindings_[i].deviceIndex);
		s.setValue(QStringLiteral("command"), bindings_[i].command);
		s.setValue(QStringLiteral("enabled"), bindings_[i].enabled);
	}
	s.endArray();

	// Save script
	if (scriptEngine_) {
		s.setValue(QStringLiteral("Script"), scriptEngine_->script());
	}

	// Save interlocks
	s.beginWriteArray(QStringLiteral("Interlocks"), interlocks_.size());
	for (int i = 0; i < interlocks_.size(); ++i) {
		s.setArrayIndex(i);
		s.setValue(QStringLiteral("label"), interlocks_[i].label);
		s.setValue(QStringLiteral("deviceIndex"), interlocks_[i].deviceIndex);
		s.setValue(QStringLiteral("pin"), interlocks_[i].pin);
		s.setValue(QStringLiteral("unsafeValue"), interlocks_[i].unsafeValue);
		s.setValue(QStringLiteral("action"), static_cast<int>(interlocks_[i].action));
		s.setValue(QStringLiteral("enabled"), interlocks_[i].enabled);
	}
	s.endArray();

	s.endGroup();
}

void AuxiliaryManager::loadSettings(QSettings &s) {
	s.beginGroup(QStringLiteral("AuxiliaryIO"));

	// Load devices
	const int devCount = s.beginReadArray(QStringLiteral("Devices"));
	for (int i = 0; i < devCount; ++i) {
		s.setArrayIndex(i);
		const QString transport = s.value(QStringLiteral("transport")).toString();
		if (transport == QStringLiteral("serial")) {
			auto *tpc = new TextProtocolController(this);
			tpc->setPortName(s.value(QStringLiteral("portName")).toString());
			tpc->setBaudRate(s.value(QStringLiteral("baudRate"), 115200).toInt());
			devices_.push_back(tpc);
		}
	}
	s.endArray();

	// Load bindings
	bindings_.clear();
	const int bindCount = s.beginReadArray(QStringLiteral("Bindings"));
	for (int i = 0; i < bindCount; ++i) {
		s.setArrayIndex(i);
		EventBinding b;
		b.event = static_cast<AuxEvent>(s.value(QStringLiteral("event"), 0).toInt());
		b.deviceIndex = s.value(QStringLiteral("deviceIndex"), 0).toInt();
		b.command = s.value(QStringLiteral("command")).toString();
		b.enabled = s.value(QStringLiteral("enabled"), true).toBool();
		// Validate device index
		if (b.deviceIndex >= 0 && b.deviceIndex < devices_.size()) {
			bindings_.push_back(b);
		}
	}
	s.endArray();

	// Load script
	if (scriptEngine_) {
		scriptEngine_->setScript(s.value(QStringLiteral("Script")).toString());
	}

	// Load interlocks
	interlocks_.clear();
	const int ilCount = s.beginReadArray(QStringLiteral("Interlocks"));
	for (int i = 0; i < ilCount; ++i) {
		s.setArrayIndex(i);
		SafetyInterlock il;
		il.label = s.value(QStringLiteral("label")).toString();
		il.deviceIndex = s.value(QStringLiteral("deviceIndex"), 0).toInt();
		il.pin = s.value(QStringLiteral("pin"), 2).toInt();
		il.unsafeValue = s.value(QStringLiteral("unsafeValue"), 0).toInt();
		il.action = static_cast<SafetyInterlock::Action>(
			s.value(QStringLiteral("action"), 0).toInt());
		il.enabled = s.value(QStringLiteral("enabled"), true).toBool();
		if (il.deviceIndex >= 0 && il.deviceIndex < devices_.size()) {
			interlocks_.push_back(il);
		}
	}
	s.endArray();

	s.endGroup();

	if (!devices_.isEmpty()) emit devicesChanged();
	if (!bindings_.isEmpty()) emit bindingsChanged();
	if (!interlocks_.isEmpty()) emit interlocksChanged();
}

QStringList AuxiliaryManager::availableSerialPorts() {
#if defined(LASERAPP_USE_QT_SERIALPORT)
	QStringList result;
	const auto ports = QSerialPortInfo::availablePorts();
	result.reserve(ports.size());
	for (const auto &p : ports) {
		result.push_back(QStringLiteral("%1 (%2)").arg(p.portName(), p.description()));
	}
	result.sort();
	return result;
#else
	return {};
#endif
}

} // namespace laserapp
