// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_session.h"
#include "controller_registry.h"
#include "grbl_controller_adapter.h"
#include "chained_controller.h"
#include "auxiliary_manager.h"
#include "conveyor_controller.h"
#include "plasma_thc_controller.h"
#include "vacuum_table_controller.h"
#include "dust_collection_controller.h"
#include "enclosure_controller.h"
#include "variable_air_assist_controller.h"

#include <QJsonArray>

namespace laserapp {

// ---------------------------------------------------------------------------
// MachineSessionConfig serialization
// ---------------------------------------------------------------------------

QJsonObject MachineSessionConfig::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = id;
	obj[QStringLiteral("label")] = label;
	obj[QStringLiteral("machineType")] = static_cast<int>(machineType);
	obj[QStringLiteral("category")] = static_cast<int>(category);
	obj[QStringLiteral("controllerId")] = controllerId;
	obj[QStringLiteral("serialPort")] = serialPort;
	obj[QStringLiteral("baudRate")] = baudRate;
	obj[QStringLiteral("tcpHost")] = tcpHost;
	obj[QStringLiteral("tcpPort")] = static_cast<int>(tcpPort);
	obj[QStringLiteral("autoReconnect")] = autoReconnectEnabled;
	obj[QStringLiteral("autoReconnectMax")] = autoReconnectMaxAttempts;
	obj[QStringLiteral("logEnabled")] = logEnabled;
	obj[QStringLiteral("logPath")] = logPath;
	obj[QStringLiteral("firmwareProfile")] = firmwareProfile;
	if (!extras.isEmpty())
		obj[QStringLiteral("extras")] = extras;
	return obj;
}

MachineSessionConfig MachineSessionConfig::fromJson(const QJsonObject &obj)
{
	MachineSessionConfig c;
	c.id = obj[QStringLiteral("id")].toString();
	c.label = obj[QStringLiteral("label")].toString();
	c.machineType = static_cast<MachineType>(
		obj[QStringLiteral("machineType")].toInt(0));
	c.category = static_cast<MachineCategory>(
		obj[QStringLiteral("category")].toInt(0));
	c.controllerId = obj[QStringLiteral("controllerId")].toString();
	c.serialPort = obj[QStringLiteral("serialPort")].toString();
	c.baudRate = obj[QStringLiteral("baudRate")].toInt(115200);
	c.tcpHost = obj[QStringLiteral("tcpHost")].toString();
	c.tcpPort = static_cast<quint16>(
		obj[QStringLiteral("tcpPort")].toInt(0));
	c.autoReconnectEnabled = obj[QStringLiteral("autoReconnect")].toBool(true);
	c.autoReconnectMaxAttempts = obj[QStringLiteral("autoReconnectMax")].toInt(5);
	c.logEnabled = obj[QStringLiteral("logEnabled")].toBool(false);
	c.logPath = obj[QStringLiteral("logPath")].toString();
	c.firmwareProfile = obj[QStringLiteral("firmwareProfile")].toString();
	c.extras = obj[QStringLiteral("extras")].toObject();
	return c;
}

// ---------------------------------------------------------------------------
// MachineSession
// ---------------------------------------------------------------------------

MachineSession::MachineSession(const MachineSessionConfig &config,
                               QObject *parent)
	: QObject(parent)
	, config_(config)
{
	if (config_.id.isEmpty())
		config_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
}

MachineSession::~MachineSession()
{
	destroyController();
}

// -- Identity ---------------------------------------------------------------

QString MachineSession::id() const { return config_.id; }

QString MachineSession::label() const { return config_.label; }

void MachineSession::setLabel(const QString &label)
{
	config_.label = label;
}

MachineSessionConfig MachineSession::config() const { return config_; }

void MachineSession::setConfig(const MachineSessionConfig &config)
{
	config_ = config;
}

MachineCategory MachineSession::category() const { return config_.category; }

MachineType MachineSession::machineType() const { return config_.machineType; }

// -- Controller ------------------------------------------------------------

LaserController *MachineSession::controller() const
{
	return controller_.get();
}

void MachineSession::ensureControllerCreated()
{
	if (controller_)
		return;

	if (config_.controllerId == QStringLiteral("grbl")
		|| config_.controllerId.isEmpty()) {
		// GRBL uses the adapter
		auto *adapter = new GrblControllerAdapter(this);
		if (!config_.firmwareProfile.isEmpty())
			adapter->setFirmwareProfile(config_.firmwareProfile);
		controller_.reset(adapter);
	} else {
		// All other controllers come from the registry
		controller_ = ControllerRegistry::instance().create(
			config_.controllerId, this);
	}

	if (controller_) {
		if (auto *chain = dynamic_cast<ChainedController *>(controller_.get()))
			chain->setChainConfig(config_.extras);

		connectControllerSignals();
		if (config_.logEnabled && !config_.logPath.isEmpty())
			controller_->setLogFilePath(config_.logPath);
	}
}

void MachineSession::destroyController()
{
	if (!controller_)
		return;

	if (controller_->isConnected())
		controller_->disconnect();

	disconnectControllerSignals();
	controller_.reset();
	setState(State::Offline);
}

// -- State -----------------------------------------------------------------

MachineSession::State MachineSession::state() const { return state_; }

ControllerStatus MachineSession::lastStatus() const { return lastStatus_; }

void MachineSession::setState(State s)
{
	if (state_ == s) return;
	state_ = s;
	emit stateChanged(s);
}

// -- Connection ------------------------------------------------------------

bool MachineSession::connectMachine(QString *error)
{
	ensureControllerCreated();
	if (!controller_) {
		if (error) *error = QStringLiteral("Failed to create controller");
		setState(State::Error);
		return false;
	}

	setState(State::Connecting);

	bool ok = false;
	if (!config_.tcpHost.isEmpty() && config_.tcpPort > 0) {
		ok = controller_->connectTcp(config_.tcpHost, config_.tcpPort, error);
	} else if (!config_.serialPort.isEmpty()) {
		ok = controller_->connectSerial(config_.serialPort, config_.baudRate, error);
	} else {
		ok = controller_->autoDetect(error);
	}

	setState(ok ? State::Online : State::Error);
	return ok;
}

void MachineSession::disconnectMachine()
{
	if (controller_ && controller_->isConnected())
		controller_->disconnect();
	setState(State::Offline);
}

bool MachineSession::isConnected() const
{
	return controller_ && controller_->isConnected();
}

// -- Auto-reconnect --------------------------------------------------------

void MachineSession::setAutoReconnect(bool enabled)
{
	config_.autoReconnectEnabled = enabled;
	if (controller_)
		controller_->setAutoReconnect(enabled);
}

bool MachineSession::autoReconnect() const
{
	return config_.autoReconnectEnabled;
}

// -- Job queue -------------------------------------------------------------

int MachineSession::queueLength() const { return queue_.size(); }

void MachineSession::enqueueJob(const QueuedJob &job)
{
	QueuedJob j = job;
	if (j.id.isEmpty())
		j.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	queue_.append(j);
	emit queueChanged();
}

void MachineSession::removeJob(int index)
{
	if (index < 0 || index >= queue_.size()) return;
	if (index == activeJobIndex_) return; // can't remove active
	queue_.removeAt(index);
	if (activeJobIndex_ > index)
		--activeJobIndex_;
	emit queueChanged();
}

void MachineSession::clearQueue()
{
	if (queueRunning_) return;
	queue_.clear();
	activeJobIndex_ = -1;
	emit queueChanged();
}

QueuedJob MachineSession::jobAt(int index) const
{
	if (index < 0 || index >= queue_.size())
		return {};
	return queue_[index];
}

const QVector<QueuedJob> &MachineSession::queue() const
{
	return queue_;
}

int MachineSession::activeJobIndex() const { return activeJobIndex_; }

bool MachineSession::isQueueRunning() const { return queueRunning_; }

bool MachineSession::startQueue()
{
	if (queueRunning_ || queue_.isEmpty()) return false;
	if (!isConnected()) return false;
	queueRunning_ = true;
	activeJobIndex_ = -1;
	startNextJob();
	emit queueChanged();
	return true;
}

void MachineSession::stopQueue()
{
	if (!queueRunning_) return;
	queueRunning_ = false;
	if (controller_ && controller_->isSending())
		controller_->cancelJob();
	emit queueChanged();
}

void MachineSession::startNextJob()
{
	++activeJobIndex_;
	if (activeJobIndex_ >= queue_.size()) {
		// Queue finished
		queueRunning_ = false;
		activeJobIndex_ = -1;
		emit queueChanged();
		return;
	}

	const auto &job = queue_[activeJobIndex_];
	if (controller_)
		controller_->sendProgram(job.gcode, job.resumeLine);
	emit queueChanged();
}

// -- Accessories -----------------------------------------------------------

AuxiliaryManager *MachineSession::auxiliaryManager()
{
	return auxManager_;
}

void MachineSession::setAuxiliaryManager(AuxiliaryManager *mgr)
{
	auxManager_ = mgr;
}

ConveyorController *MachineSession::conveyor() const
{
	return auxManager_ ? auxManager_->conveyor() : nullptr;
}

PlasmaThcController *MachineSession::plasmaTHC() const
{
	return auxManager_ ? auxManager_->plasmaTHC() : nullptr;
}

VacuumTableController *MachineSession::vacuumTable() const
{
	return auxManager_ ? auxManager_->vacuumTable() : nullptr;
}

DustCollectionController *MachineSession::dustCollection() const
{
	return auxManager_ ? auxManager_->dustCollection() : nullptr;
}

EnclosureController *MachineSession::enclosure() const
{
	return auxManager_ ? auxManager_->enclosure() : nullptr;
}

VariableAirAssistController *MachineSession::airAssist() const
{
	return auxManager_ ? auxManager_->airAssist() : nullptr;
}

// -- Logging ---------------------------------------------------------------

void MachineSession::setLogEnabled(bool enabled)
{
	config_.logEnabled = enabled;
}

bool MachineSession::logEnabled() const
{
	return config_.logEnabled;
}

// ---------------------------------------------------------------------------
// Signal wiring
// ---------------------------------------------------------------------------

void MachineSession::connectControllerSignals()
{
	if (!controller_) return;

	connect(controller_.get(), &LaserController::connectionStateChanged,
		this, [this](ConnectionState st) {
			const bool connected = (st == ConnectionState::Connected);
			setState(connected ? State::Online : State::Offline);
			emit connectionChanged(connected);
		});

	connect(controller_.get(), &LaserController::statusUpdated,
		this, [this](const ControllerStatus &s) {
			lastStatus_ = s;
			emit statusUpdated(s);
		});

	connect(controller_.get(), &LaserController::jobProgress,
		this, [this](int sent, int total) {
			emit jobProgress(sent, total);
		});

	connect(controller_.get(), &LaserController::jobFinished,
		this, [this](bool success, const QString &msg) {
			emit jobFinished(success, msg);
			// Advance to next job in queue if running
			if (queueRunning_)
				startNextJob();
		});

	connect(controller_.get(), &LaserController::logMessage,
		this, &MachineSession::logMessage);

	connect(controller_.get(), &LaserController::alarmRaised,
		this, &MachineSession::alarmRaised);
}

void MachineSession::disconnectControllerSignals()
{
	if (!controller_) return;
	QObject::disconnect(controller_.get(), nullptr, this, nullptr);
}

} // namespace laserapp
