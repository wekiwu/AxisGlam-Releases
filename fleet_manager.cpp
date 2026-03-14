// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fleet_manager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// Singleton
// ---------------------------------------------------------------------------

FleetManager &FleetManager::instance()
{
	static FleetManager mgr;
	return mgr;
}

FleetManager::FleetManager()
	: QObject(nullptr)
{
}

FleetManager::~FleetManager()
{
	qDeleteAll(sessions_);
	sessions_.clear();
}

// ---------------------------------------------------------------------------
// Session lifecycle
// ---------------------------------------------------------------------------

MachineSession *FleetManager::createSession(const MachineSessionConfig &config)
{
	auto *session = new MachineSession(config, this);
	sessions_.append(session);
	connectSessionSignals(session);

	// First session becomes active automatically
	if (sessions_.size() == 1)
		activeSessionId_ = session->id();

	emit sessionAdded(session->id());
	emitFleetStatus();
	return session;
}

void FleetManager::removeSession(const QString &sessionId)
{
	for (int i = 0; i < sessions_.size(); ++i) {
		if (sessions_[i]->id() == sessionId) {
			auto *session = sessions_.takeAt(i);
			const bool wasActive = (activeSessionId_ == sessionId);

			session->disconnectMachine();
			session->deleteLater();

			if (wasActive) {
				const QString oldId = activeSessionId_;
				activeSessionId_ = sessions_.isEmpty()
					? QString() : sessions_.first()->id();
				emit activeSessionChanged(oldId, activeSessionId_);
			}

			emit sessionRemoved(sessionId);
			emitFleetStatus();
			return;
		}
	}
}

MachineSession *FleetManager::session(const QString &id) const
{
	for (auto *s : sessions_)
		if (s->id() == id) return s;
	return nullptr;
}

MachineSession *FleetManager::sessionByLabel(const QString &label) const
{
	for (auto *s : sessions_)
		if (s->label() == label) return s;
	return nullptr;
}

QVector<MachineSession *> FleetManager::allSessions() const
{
	return sessions_;
}

int FleetManager::sessionCount() const
{
	return sessions_.size();
}

// ---------------------------------------------------------------------------
// Active session
// ---------------------------------------------------------------------------

MachineSession *FleetManager::activeSession() const
{
	for (auto *s : sessions_)
		if (s->id() == activeSessionId_) return s;
	return sessions_.isEmpty() ? nullptr : sessions_.first();
}

void FleetManager::setActiveSession(const QString &id)
{
	if (activeSessionId_ == id) return;
	if (!session(id)) return;

	const QString oldId = activeSessionId_;
	activeSessionId_ = id;
	emit activeSessionChanged(oldId, id);
}

QString FleetManager::activeSessionId() const
{
	return activeSessionId_;
}

LaserController *FleetManager::activeController() const
{
	auto *s = activeSession();
	return s ? s->controller() : nullptr;
}

// ---------------------------------------------------------------------------
// Bulk operations
// ---------------------------------------------------------------------------

void FleetManager::connectAll()
{
	for (auto *s : sessions_)
		s->connectMachine();
}

void FleetManager::disconnectAll()
{
	for (auto *s : sessions_)
		s->disconnectMachine();
}

// ---------------------------------------------------------------------------
// Fleet status
// ---------------------------------------------------------------------------

FleetManager::FleetStatus FleetManager::fleetStatus() const
{
	FleetStatus fs;
	fs.totalMachines = sessions_.size();
	for (const auto *s : sessions_) {
		switch (s->state()) {
		case MachineSession::State::Online:
			++fs.connectedMachines;
			if (s->isQueueRunning() ||
				(s->controller() && s->controller()->isSending()))
				++fs.busyMachines;
			else
				++fs.idleMachines;
			break;
		case MachineSession::State::Error:
			++fs.errorMachines;
			break;
		default:
			break;
		}
	}
	return fs;
}

void FleetManager::emitFleetStatus()
{
	emit fleetStatusChanged(fleetStatus());
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

void FleetManager::saveToSettings(QSettings &s) const
{
	QJsonArray arr;
	for (const auto *session : sessions_)
		arr.append(session->config().toJson());

	s.beginGroup(QStringLiteral("Fleet"));
	s.setValue(QStringLiteral("sessions"),
		QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
	s.setValue(QStringLiteral("activeSessionId"), activeSessionId_);
	s.endGroup();
}

void FleetManager::loadFromSettings(QSettings &s)
{
	s.beginGroup(QStringLiteral("Fleet"));

	const QString json = s.value(QStringLiteral("sessions")).toString();
	const QString savedActiveId = s.value(QStringLiteral("activeSessionId")).toString();
	s.endGroup();

	if (json.isEmpty()) return;

	const QJsonArray arr = QJsonDocument::fromJson(json.toUtf8()).array();
	for (const auto &val : arr) {
		auto config = MachineSessionConfig::fromJson(val.toObject());
		createSession(config);
	}

	if (!savedActiveId.isEmpty() && session(savedActiveId))
		activeSessionId_ = savedActiveId;
}

// ---------------------------------------------------------------------------
// Signal relay
// ---------------------------------------------------------------------------

void FleetManager::connectSessionSignals(MachineSession *session)
{
	const QString sid = session->id();

	connect(session, &MachineSession::statusUpdated,
		this, [this, sid](const ControllerStatus &status) {
			emit anySessionStatusUpdated(sid, status);
		});

	connect(session, &MachineSession::jobProgress,
		this, [this, sid](int sent, int total) {
			emit anySessionJobProgress(sid, sent, total);
		});

	connect(session, &MachineSession::jobFinished,
		this, [this, sid](bool success, const QString &msg) {
			emit anySessionJobFinished(sid, success, msg);
			emitFleetStatus();
		});

	connect(session, &MachineSession::connectionChanged,
		this, [this, sid](bool connected) {
			emit anySessionConnectionChanged(sid, connected);
			emitFleetStatus();
		});

	connect(session, &MachineSession::stateChanged,
		this, [this](MachineSession::State) {
			emitFleetStatus();
		});
}

} // namespace laserapp
