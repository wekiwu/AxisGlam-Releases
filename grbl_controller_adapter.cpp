// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "grbl_controller_adapter.h"

namespace laserapp {

GrblControllerAdapter::GrblControllerAdapter(QObject *parent)
	: LaserController(parent)
	, grbl_(QSharedPointer<GrblController>::create(this))
{
	installCallbacks();
}

GrblControllerAdapter::~GrblControllerAdapter() = default;

GrblController *GrblControllerAdapter::grbl() { return grbl_.data(); }
const GrblController *GrblControllerAdapter::grbl() const { return grbl_.data(); }

// ---------------------------------------------------------------------------
// Callback bridge: std::function -> Qt signals
// ---------------------------------------------------------------------------

void GrblControllerAdapter::installCallbacks()
{
	grbl_->onConnectionChanged = [this](bool connected) {
		cachedStatus_.connection = connected
			? ConnectionState::Connected
			: ConnectionState::Disconnected;
		emit connectionStateChanged(cachedStatus_.connection);
	};

	grbl_->onSendProgress = [this](int sent, int total) {
		cachedStatus_.sentLines = sent;
		cachedStatus_.totalLines = total;
		cachedStatus_.job = (sent < total)
			? JobState::Sending
			: JobState::Idle;
		emit jobProgress(sent, total);
	};

	grbl_->onLogLine = [this](const QString &line) {
		emit logMessage(line);
	};

	grbl_->onPositionUpdate = [this](double x, double y, double z) {
		cachedStatus_.machineX = x;
		cachedStatus_.machineY = y;
		cachedStatus_.machineZ = z;
		cachedStatus_.workX = x;
		cachedStatus_.workY = y;
		cachedStatus_.workZ = z;
		emit positionUpdated(x, y, z);
		emit statusUpdated(cachedStatus_);
	};

	grbl_->onCheckModeChanged = [this](bool enabled) {
		cachedStatus_.checkMode = enabled;
		emit checkModeChanged(enabled);
	};

	grbl_->onJobStarted = [this]() {
		cachedStatus_.job = JobState::Sending;
		emit statusUpdated(cachedStatus_);
	};

	grbl_->onJobPaused = [this]() {
		cachedStatus_.job = JobState::Paused;
		emit statusUpdated(cachedStatus_);
	};

	grbl_->onJobResumed = [this]() {
		cachedStatus_.job = JobState::Sending;
		emit statusUpdated(cachedStatus_);
	};

	grbl_->onJobCompleted = [this](bool success) {
		cachedStatus_.job = success ? JobState::Completed : JobState::Error;
		emit jobFinished(success, success
			? QStringLiteral("Job completed")
			: QStringLiteral("Job failed"));
		cachedStatus_.job = JobState::Idle;
	};

	grbl_->onProbeTriggered = [this](double x, double y, double z, bool contact) {
		if (contact)
			emit probeTriggered(x, y, z);
	};

	grbl_->onControllerReset = [this](int approximateLine) {
		emit logMessage(QStringLiteral("[reset] Controller reset at line %1 — job position saved").arg(approximateLine));
	};
}

// ---------------------------------------------------------------------------
// Identity
// ---------------------------------------------------------------------------

QString GrblControllerAdapter::name() const
{
	return QStringLiteral("grbl");
}

QString GrblControllerAdapter::displayName() const
{
	return QStringLiteral("GRBL / grblHAL / FluidNC");
}

ControllerFamily GrblControllerAdapter::family() const
{
	return ControllerFamily::GcodeStreaming;
}

ControllerCaps GrblControllerAdapter::capabilities() const
{
	return ControllerCap::SerialTransport
		 | ControllerCap::TcpTransport
		 | ControllerCap::GcodeStreaming
		 | ControllerCap::Framing
		 | ControllerCap::Homing
		 | ControllerCap::Jogging
		 | ControllerCap::PauseResume
		 | ControllerCap::RealtimeOverride
		 | ControllerCap::StatusPolling
		 | ControllerCap::PositionFeedback
		 | ControllerCap::CheckMode
		 | ControllerCap::AutoDetect
		 | ControllerCap::MultiAxis
		 | ControllerCap::AirAssist
		 | ControllerCap::LaserTest
		 | ControllerCap::SpindleControl
		 | ControllerCap::CoolantControl
		 | ControllerCap::ProbingCycle
		 | ControllerCap::WorkOffsets;
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------

ConnectionState GrblControllerAdapter::connectionState() const
{
	return grbl_->isConnected()
		? ConnectionState::Connected
		: ConnectionState::Disconnected;
}

QStringList GrblControllerAdapter::availablePorts() const
{
	return grbl_->availablePorts();
}

bool GrblControllerAdapter::connectSerial(const QString &port, int baudRate, QString *error)
{
	return grbl_->connectTo(port, baudRate, error);
}

bool GrblControllerAdapter::connectTcp(const QString &host, quint16 port, QString *error)
{
	return grbl_->connectToTcp(host, port, error);
}

bool GrblControllerAdapter::autoDetect(QString *error)
{
	return grbl_->autoDetectAndConnect(QList<int>(), error);
}

void GrblControllerAdapter::disconnect()
{
	grbl_->disconnect();
}

void GrblControllerAdapter::setAutoReconnect(bool enabled)
{
	grbl_->setAutoReconnect(enabled);
}

bool GrblControllerAdapter::autoReconnect() const
{
	return grbl_->autoReconnect();
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

ControllerStatus GrblControllerAdapter::status() const
{
	ControllerStatus s = cachedStatus_;
	s.connection = grbl_->isConnected()
		? ConnectionState::Connected
		: ConnectionState::Disconnected;
	s.stateString = grbl_->lastStatusState();
	s.checkMode = grbl_->isCheckMode();

	if (grbl_->lastAlarmCode() > 0) {
		s.alarm.code = grbl_->lastAlarmCode();
		s.alarm.homingRequired = grbl_->homingRequired();
	}

	return s;
}

void GrblControllerAdapter::requestStatusReport()
{
	grbl_->requestStatusReport();
}

// ---------------------------------------------------------------------------
// Job control
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::sendProgram(const QString &programText, int startLine)
{
	if (startLine > 0)
		grbl_->startSendProgramFromLine(programText, startLine);
	else
		grbl_->startSendProgram(programText);
	return true;
}

void GrblControllerAdapter::cancelJob()
{
	grbl_->cancelSendAndStop();
}

bool GrblControllerAdapter::pause()
{
	return grbl_->pause();
}

bool GrblControllerAdapter::resume()
{
	return grbl_->resume();
}

bool GrblControllerAdapter::isSending() const
{
	return grbl_->isSending();
}

bool GrblControllerAdapter::isPaused() const
{
	return grbl_->isPaused();
}

// ---------------------------------------------------------------------------
// Immediate commands
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::sendCommand(const QString &line)
{
	return grbl_->sendImmediateLine(line);
}

bool GrblControllerAdapter::sendCommands(const QStringList &lines)
{
	return grbl_->sendImmediateLines(lines);
}

// ---------------------------------------------------------------------------
// Jogging
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::jog(double dx, double dy, double dz, double feedRate)
{
	const QString cmd = QStringLiteral("$J=G91 X%1 Y%2 Z%3 F%4")
		.arg(dx, 0, 'f', 3)
		.arg(dy, 0, 'f', 3)
		.arg(dz, 0, 'f', 3)
		.arg(feedRate, 0, 'f', 0);
	return grbl_->sendImmediateLine(cmd);
}

bool GrblControllerAdapter::jogCancel()
{
	return grbl_->sendImmediateLine(QStringLiteral("\x85"));
}

// ---------------------------------------------------------------------------
// Homing / Origin
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::home()
{
	return grbl_->sendImmediateLine(QStringLiteral("$H"));
}

bool GrblControllerAdapter::setOrigin()
{
	return grbl_->sendImmediateLine(QStringLiteral("G10 L20 P0 X0 Y0 Z0"));
}

bool GrblControllerAdapter::goToOrigin()
{
	return grbl_->sendImmediateLine(QStringLiteral("G90 G0 X0 Y0"));
}

bool GrblControllerAdapter::unlock()
{
	return grbl_->sendImmediateLine(QStringLiteral("$X"));
}

// ---------------------------------------------------------------------------
// Framing
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::frame(const QRectF &bbox, double feedRate)
{
	const QStringList lines = {
		QStringLiteral("G90 G0 X%1 Y%2 F%3").arg(bbox.left(), 0, 'f', 3)
			.arg(bbox.top(), 0, 'f', 3).arg(feedRate, 0, 'f', 0),
		QStringLiteral("G1 X%1 Y%2 F%3").arg(bbox.right(), 0, 'f', 3)
			.arg(bbox.top(), 0, 'f', 3).arg(feedRate, 0, 'f', 0),
		QStringLiteral("G1 X%1 Y%2").arg(bbox.right(), 0, 'f', 3)
			.arg(bbox.bottom(), 0, 'f', 3),
		QStringLiteral("G1 X%1 Y%2").arg(bbox.left(), 0, 'f', 3)
			.arg(bbox.bottom(), 0, 'f', 3),
		QStringLiteral("G1 X%1 Y%2").arg(bbox.left(), 0, 'f', 3)
			.arg(bbox.top(), 0, 'f', 3),
	};
	return grbl_->sendImmediateLines(lines);
}

// ---------------------------------------------------------------------------
// Laser test
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::testFire(double powerPercent, int durationMs)
{
	Q_UNUSED(durationMs);
	const double sValue = powerPercent * 10.0;
	return grbl_->sendImmediateLine(
		QStringLiteral("M3 S%1").arg(sValue, 0, 'f', 0));
}

// ---------------------------------------------------------------------------
// Realtime overrides (GRBL 0x9n byte commands)
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::overrideFeedRate(int percent)
{
	// GRBL real-time feed override bytes:
	// 0x90 = reset to 100%, 0x91 = +10%, 0x92 = -10%, 0x93 = +1%, 0x94 = -1%
	// We reset to 100% first, then step to the desired value.
	if (!grbl_) return false;
	grbl_->sendRealtimeChar(char(0x90)); // reset to 100%
	const int delta = percent - 100;
	const int bigSteps = delta / 10;
	const int smallSteps = delta % 10;
	for (int i = 0; i < qAbs(bigSteps); ++i)
		grbl_->sendRealtimeChar(bigSteps > 0 ? char(0x91) : char(0x92));
	for (int i = 0; i < qAbs(smallSteps); ++i)
		grbl_->sendRealtimeChar(smallSteps > 0 ? char(0x93) : char(0x94));
	return true;
}

bool GrblControllerAdapter::overrideLaserPower(int percent)
{
	// GRBL real-time spindle/laser override bytes:
	// 0x99 = reset to 100%, 0x9A = +10%, 0x9B = -10%, 0x9C = +1%, 0x9D = -1%
	if (!grbl_) return false;
	grbl_->sendRealtimeChar(char(0x99)); // reset to 100%
	const int delta = percent - 100;
	const int bigSteps = delta / 10;
	const int smallSteps = delta % 10;
	for (int i = 0; i < qAbs(bigSteps); ++i)
		grbl_->sendRealtimeChar(bigSteps > 0 ? char(0x9A) : char(0x9B));
	for (int i = 0; i < qAbs(smallSteps); ++i)
		grbl_->sendRealtimeChar(smallSteps > 0 ? char(0x9C) : char(0x9D));
	return true;
}

bool GrblControllerAdapter::overrideRapidRate(int percent)
{
	// GRBL rapid overrides: 0x95 = 100%, 0x96 = 50%, 0x97 = 25%
	if (!grbl_) return false;
	if (percent >= 100)     grbl_->sendRealtimeChar(char(0x95));
	else if (percent >= 50) grbl_->sendRealtimeChar(char(0x96));
	else                    grbl_->sendRealtimeChar(char(0x97));
	return true;
}

// ---------------------------------------------------------------------------
// Spindle / Coolant / Tool
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::setSpindleSpeed(double rpm)
{
	return grbl_->sendImmediateLine(QStringLiteral("S%1").arg(rpm, 0, 'f', 0));
}

bool GrblControllerAdapter::spindleOn(bool clockwise)
{
	return grbl_->sendImmediateLine(clockwise
		? QStringLiteral("M3")
		: QStringLiteral("M4"));
}

bool GrblControllerAdapter::spindleOff()
{
	return grbl_->sendImmediateLine(QStringLiteral("M5"));
}

bool GrblControllerAdapter::setCoolant(bool mist, bool flood)
{
	if (!mist && !flood)
		return grbl_->sendImmediateLine(QStringLiteral("M9"));
	QStringList cmds;
	if (mist) cmds << QStringLiteral("M7");
	if (flood) cmds << QStringLiteral("M8");
	return grbl_->sendImmediateLines(cmds);
}

// ---------------------------------------------------------------------------
// Probing / Work Offsets
// ---------------------------------------------------------------------------

bool GrblControllerAdapter::probe(int axis, double feedRate, double maxDist)
{
	const char axisLetter = (axis == 0) ? 'X' : (axis == 1) ? 'Y' : 'Z';
	return grbl_->sendImmediateLine(
		QStringLiteral("G38.2 %1%2 F%3")
			.arg(QChar(axisLetter))
			.arg(maxDist, 0, 'f', 3)
			.arg(feedRate, 0, 'f', 0));
}

bool GrblControllerAdapter::setWorkOffset(int index)
{
	if (index < 1 || index > 6) return false;
	return grbl_->sendImmediateLine(
		QStringLiteral("G%1").arg(53 + index));
}

bool GrblControllerAdapter::saveWorkOffset(int index)
{
	if (index < 1 || index > 6) return false;
	return grbl_->sendImmediateLine(
		QStringLiteral("G10 L20 P%1 X0 Y0 Z0").arg(index));
}

// ---------------------------------------------------------------------------
// Logging / Firmware
// ---------------------------------------------------------------------------

void GrblControllerAdapter::setLogFilePath(const QString &path)
{
	grbl_->setLogFilePath(path);
}

QStringList GrblControllerAdapter::firmwareProfiles() const
{
	return { QStringLiteral("GrblLike"), QStringLiteral("Marlin") };
}

QString GrblControllerAdapter::activeFirmwareProfile() const
{
	return grbl_->firmwareProfile() == GrblController::FirmwareProfile::Marlin
		? QStringLiteral("Marlin")
		: QStringLiteral("GrblLike");
}

bool GrblControllerAdapter::setFirmwareProfile(const QString &profile)
{
	if (profile == QStringLiteral("Marlin"))
		grbl_->setFirmwareProfile(GrblController::FirmwareProfile::Marlin);
	else
		grbl_->setFirmwareProfile(GrblController::FirmwareProfile::GrblLike);
	return true;
}

} // namespace laserapp
