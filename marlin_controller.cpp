// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "marlin_controller.h"

#ifdef LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
#include <QSerialPortInfo>
#endif

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

MarlinController::MarlinController(QObject *parent)
	: LaserController(parent)
{
	pollTimer_.setInterval(pollIntervalMs_);
	connect(&pollTimer_, &QTimer::timeout, this, &MarlinController::onPollTimer);

	timeoutTimer_.setInterval(timeoutMs_);
	timeoutTimer_.setSingleShot(true);
	connect(&timeoutTimer_, &QTimer::timeout, this, &MarlinController::onTimeoutCheck);
}

MarlinController::~MarlinController()
{
	disconnect();
}

// ---------------------------------------------------------------------------
// Capabilities
// ---------------------------------------------------------------------------

ControllerCaps MarlinController::capabilities() const
{
	return ControllerCap::SerialTransport
	     | ControllerCap::GcodeStreaming
	     | ControllerCap::Homing
	     | ControllerCap::Jogging
	     | ControllerCap::PauseResume
	     | ControllerCap::StatusPolling
	     | ControllerCap::PositionFeedback
	     | ControllerCap::TemperatureCtrl
	     | ControllerCap::MultiAxis;
}

// ---------------------------------------------------------------------------
// Connection state helper
// ---------------------------------------------------------------------------

void MarlinController::setConnectionState(ConnectionState s)
{
	if (connState_ == s) return;
	connState_ = s;
	status_.connection = s;
	emit connectionStateChanged(s);
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------

QStringList MarlinController::availablePorts() const
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	QStringList ports;
	for (const auto &info : QSerialPortInfo::availablePorts())
		ports.append(info.portName());
	return ports;
#else
	return {};
#endif
}

bool MarlinController::connectSerial(const QString &port, int baudRate, QString *error)
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (serial_) disconnect();

	serial_ = new QSerialPort(this);
	serial_->setPortName(port);
	serial_->setBaudRate(baudRate);
	serial_->setDataBits(QSerialPort::Data8);
	serial_->setParity(QSerialPort::NoParity);
	serial_->setStopBits(QSerialPort::OneStop);
	serial_->setFlowControl(QSerialPort::NoFlowControl);

	setConnectionState(ConnectionState::Connecting);

	if (!serial_->open(QIODevice::ReadWrite)) {
		const QString msg = serial_->errorString();
		if (error) *error = msg;
		emit logMessage(QStringLiteral("[Marlin] Failed to open %1: %2").arg(port, msg));
		delete serial_;
		serial_ = nullptr;
		setConnectionState(ConnectionState::Disconnected);
		return false;
	}

	connect(serial_, &QSerialPort::readyRead, this, &MarlinController::onReadyRead);

	rxBuf_.clear();
	lineNumberCounter_ = 1;
	setConnectionState(ConnectionState::Connected);
	emit logMessage(QStringLiteral("[Marlin] Connected to %1 @ %2").arg(port).arg(baudRate));

	// Start temperature polling
	pollTimer_.start();

	// Request initial status
	sendRawLine(QStringLiteral("M115"));  // Firmware info
	sendRawLine(QStringLiteral("M105"));  // Temperature
	sendRawLine(QStringLiteral("M114"));  // Position

	return true;
#else
	Q_UNUSED(port); Q_UNUSED(baudRate);
	if (error) *error = QStringLiteral("Serial port not available on this platform");
	return false;
#endif
}

void MarlinController::disconnect()
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	pollTimer_.stop();
	timeoutTimer_.stop();

	if (jobActive_)
		finishJob(false, QStringLiteral("Disconnected"));

	if (serial_) {
		serial_->close();
		serial_->deleteLater();
		serial_ = nullptr;
	}

	rxBuf_.clear();
	setConnectionState(ConnectionState::Disconnected);
#endif
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

void MarlinController::requestStatusReport()
{
	if (!isConnected()) return;
	sendRawLine(QStringLiteral("M105")); // temperature
	sendRawLine(QStringLiteral("M114")); // position
}

// ---------------------------------------------------------------------------
// Job control
// ---------------------------------------------------------------------------

bool MarlinController::sendProgram(const QString &programText, int startLine)
{
	if (!isConnected() || jobActive_) return false;

	jobLines_.clear();
	const auto rawLines = programText.split(QChar('\n'), Qt::SkipEmptyParts);
	for (const auto &line : rawLines) {
		const QString trimmed = line.trimmed();
		if (trimmed.isEmpty() || trimmed.startsWith(QChar(';')))
			continue;
		// Strip inline comments
		const int commentIdx = trimmed.indexOf(QChar(';'));
		if (commentIdx > 0)
			jobLines_.append(trimmed.left(commentIdx).trimmed());
		else
			jobLines_.append(trimmed);
	}

	if (jobLines_.isEmpty()) return false;

	jobLineIndex_ = qMax(0, startLine);
	jobSentCount_ = 0;
	jobAckedCount_ = 0;
	okPending_ = 0;
	jobActive_ = true;
	jobPaused_ = false;
	lineNumberCounter_ = 1;

	status_.job = JobState::Sending;
	status_.totalLines = jobLines_.size();
	status_.sentLines = 0;
	emit statusUpdated(status_);
	emit logMessage(QStringLiteral("[Marlin] Starting job: %1 lines").arg(jobLines_.size()));

	sendNextJobLines();
	return true;
}

void MarlinController::cancelJob()
{
	if (!jobActive_) return;

	// Emergency stop
	sendRawLine(QStringLiteral("M112"));
	QTimer::singleShot(500, this, [this]() {
		sendRawLine(QStringLiteral("M999")); // reset after emergency
		sendRawLine(QStringLiteral("M5"));   // laser/spindle off
		sendRawLine(QStringLiteral("M104 S0")); // extruder off
		sendRawLine(QStringLiteral("M140 S0")); // bed off
	});

	finishJob(false, QStringLiteral("Cancelled by user"));
}

bool MarlinController::pause()
{
	if (!jobActive_ || jobPaused_) return false;
	jobPaused_ = true;
	status_.job = JobState::Paused;
	sendRawLine(QStringLiteral("M0")); // Marlin unconditional stop
	emit statusUpdated(status_);
	emit logMessage(QStringLiteral("[Marlin] Job paused"));
	return true;
}

bool MarlinController::resume()
{
	if (!jobActive_ || !jobPaused_) return false;
	jobPaused_ = false;
	status_.job = JobState::Sending;
	emit statusUpdated(status_);
	emit logMessage(QStringLiteral("[Marlin] Job resumed"));
	sendNextJobLines();
	return true;
}

// ---------------------------------------------------------------------------
// Immediate commands
// ---------------------------------------------------------------------------

bool MarlinController::sendCommand(const QString &line)
{
	if (!isConnected()) return false;
	sendRawLine(line.trimmed());
	return true;
}

// ---------------------------------------------------------------------------
// Motion
// ---------------------------------------------------------------------------

bool MarlinController::jog(double dx, double dy, double dz, double feedRate)
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("G91")); // relative
	QString cmd = QStringLiteral("G0");
	if (dx != 0) cmd += QStringLiteral(" X%1").arg(dx, 0, 'f', 3);
	if (dy != 0) cmd += QStringLiteral(" Y%1").arg(dy, 0, 'f', 3);
	if (dz != 0) cmd += QStringLiteral(" Z%1").arg(dz, 0, 'f', 3);
	cmd += QStringLiteral(" F%1").arg(feedRate, 0, 'f', 0);
	sendRawLine(cmd);
	sendRawLine(QStringLiteral("G90")); // back to absolute
	return true;
}

bool MarlinController::jogCancel()
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("M410")); // Quickstop
	return true;
}

bool MarlinController::home()
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("G28"));
	return true;
}

bool MarlinController::autoHome(bool x, bool y, bool z)
{
	if (!isConnected()) return false;
	QString cmd = QStringLiteral("G28");
	if (x) cmd += QStringLiteral(" X");
	if (y) cmd += QStringLiteral(" Y");
	if (z) cmd += QStringLiteral(" Z");
	sendRawLine(cmd);
	return true;
}

bool MarlinController::setOrigin()
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("G92 X0 Y0 Z0"));
	return true;
}

bool MarlinController::unlock()
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("M17")); // enable steppers
	return true;
}

bool MarlinController::disableSteppers()
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("M84"));
	return true;
}

// ---------------------------------------------------------------------------
// Temperature control
// ---------------------------------------------------------------------------

bool MarlinController::setExtruderTemp(int index, double celsius)
{
	if (!isConnected()) return false;
	if (index == 0)
		sendRawLine(QStringLiteral("M104 S%1").arg(celsius, 0, 'f', 1));
	else
		sendRawLine(QStringLiteral("M104 T%1 S%2").arg(index).arg(celsius, 0, 'f', 1));
	return true;
}

bool MarlinController::setBedTemp(double celsius)
{
	if (!isConnected()) return false;
	sendRawLine(QStringLiteral("M140 S%1").arg(celsius, 0, 'f', 1));
	return true;
}

bool MarlinController::setFanSpeed(int index, int speed0to255)
{
	if (!isConnected()) return false;
	if (index == 0)
		sendRawLine(QStringLiteral("M106 S%1").arg(speed0to255));
	else
		sendRawLine(QStringLiteral("M106 P%1 S%2").arg(index).arg(speed0to255));
	return true;
}

// ---------------------------------------------------------------------------
// Serial I/O
// ---------------------------------------------------------------------------

void MarlinController::sendRawLine(const QString &line)
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (!serial_ || !serial_->isOpen()) return;
	const QByteArray data = line.toUtf8() + "\n";
	serial_->write(data);
	emit logMessage(QStringLiteral("> %1").arg(line));
#else
	Q_UNUSED(line);
#endif
}

void MarlinController::sendWithLineNumber(const QString &line)
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (!serial_ || !serial_->isOpen()) return;

	// Format: N<num> <gcode>*<checksum>
	const QString numbered = QStringLiteral("N%1 %2").arg(lineNumberCounter_).arg(line);
	const QByteArray raw = numbered.toUtf8();
	const QByteArray cs = computeChecksum(raw);
	const QByteArray full = raw + '*' + cs + '\n';

	serial_->write(full);
	lineNumberCounter_++;
	emit logMessage(QStringLiteral("> %1").arg(QString::fromUtf8(full.trimmed())));
#else
	Q_UNUSED(line);
#endif
}

QByteArray MarlinController::computeChecksum(const QByteArray &line)
{
	uint8_t cs = 0;
	for (char c : line)
		cs ^= static_cast<uint8_t>(c);
	return QByteArray::number(cs);
}

void MarlinController::onReadyRead()
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (!serial_) return;
	rxBuf_.append(serial_->readAll());

	while (true) {
		const int idx = rxBuf_.indexOf('\n');
		if (idx < 0) break;
		const QByteArray raw = rxBuf_.left(idx).trimmed();
		rxBuf_.remove(0, idx + 1);
		if (raw.isEmpty()) continue;

		const QString line = QString::fromUtf8(raw);
		emit logMessage(QStringLiteral("< %1").arg(line));
		handleLine(line);
	}
#endif
}

void MarlinController::handleLine(const QString &line)
{
	// Temperature report: "ok T:200.0 /200.0 B:60.0 /60.0" or standalone "T:..."
	if (line.contains(QStringLiteral("T:")) || line.contains(QStringLiteral("T0:")))
		parseTemperatureReport(line);

	// Position report from M114: "X:10.00 Y:20.00 Z:5.00 E:0.00"
	if (line.contains(QStringLiteral("X:")) && line.contains(QStringLiteral("Y:")))
		parsePositionReport(line);

	// ok response
	if (line.startsWith(QStringLiteral("ok"), Qt::CaseInsensitive)) {
		timeoutTimer_.stop();

		if (jobActive_ && okPending_ > 0) {
			okPending_--;
			jobAckedCount_++;
			status_.sentLines = jobAckedCount_;
			emit jobProgress(jobAckedCount_, jobLines_.size());
			emit statusUpdated(status_);

			if (jobAckedCount_ >= jobLines_.size()) {
				finishJob(true);
			} else if (!jobPaused_) {
				sendNextJobLines();
			}
		}
	}

	// Error/resend
	if (line.startsWith(QStringLiteral("Error"), Qt::CaseInsensitive)) {
		emit logMessage(QStringLiteral("[Marlin] Error: %1").arg(line));
		if (jobActive_) {
			finishJob(false, line);
		}
	}

	if (line.startsWith(QStringLiteral("Resend:"), Qt::CaseInsensitive)) {
		// Marlin requests re-send of a line number
		emit logMessage(QStringLiteral("[Marlin] Resend requested: %1").arg(line));
		// For simplicity, abort job on resend (proper impl would re-send the line)
		if (jobActive_)
			finishJob(false, QStringLiteral("Resend error"));
	}
}

void MarlinController::parseTemperatureReport(const QString &line)
{
	static const QRegularExpression rxTemp(
		QStringLiteral("T(\\d*):\\s*([\\d.]+)\\s*/\\s*([\\d.]+)"));
	static const QRegularExpression rxBed(
		QStringLiteral("B:\\s*([\\d.]+)\\s*/\\s*([\\d.]+)"));

	thermal_.readings.clear();

	auto it = rxTemp.globalMatch(line);
	while (it.hasNext()) {
		auto m = it.next();
		ThermalReading tr;
		tr.type = ThermalReading::HeaterType::Extruder;
		tr.index = m.captured(1).isEmpty() ? 0 : m.captured(1).toInt();
		tr.current = m.captured(2).toDouble();
		tr.target = m.captured(3).toDouble();
		tr.label = QStringLiteral("Extruder %1").arg(tr.index);
		thermal_.readings.append(tr);
	}

	auto bedMatch = rxBed.match(line);
	if (bedMatch.hasMatch()) {
		ThermalReading tr;
		tr.type = ThermalReading::HeaterType::Bed;
		tr.index = 0;
		tr.current = bedMatch.captured(1).toDouble();
		tr.target = bedMatch.captured(2).toDouble();
		tr.label = QStringLiteral("Bed");
		thermal_.readings.append(tr);
	}

	// Update status
	status_.thermals = thermal_.readings;
	emit thermalStateUpdated(thermal_);
}

void MarlinController::parsePositionReport(const QString &line)
{
	static const QRegularExpression rxPos(
		QStringLiteral("X:\\s*([\\d.-]+)\\s+Y:\\s*([\\d.-]+)\\s+Z:\\s*([\\d.-]+)"));

	auto m = rxPos.match(line);
	if (m.hasMatch()) {
		status_.machineX = m.captured(1).toDouble();
		status_.machineY = m.captured(2).toDouble();
		status_.machineZ = m.captured(3).toDouble();
		status_.workX = status_.machineX;
		status_.workY = status_.machineY;
		status_.workZ = status_.machineZ;
		emit positionUpdated(status_.machineX, status_.machineY, status_.machineZ);
		emit statusUpdated(status_);
	}
}

// ---------------------------------------------------------------------------
// Job streaming
// ---------------------------------------------------------------------------

void MarlinController::sendNextJobLines()
{
	if (!jobActive_ || jobPaused_) return;

	while (okPending_ < kMaxPending && jobLineIndex_ < jobLines_.size()) {
		const QString &line = jobLines_[jobLineIndex_];
		sendWithLineNumber(line);
		jobLineIndex_++;
		jobSentCount_++;
		okPending_++;
		timeoutTimer_.start();
	}
}

void MarlinController::finishJob(bool success, const QString &msg)
{
	jobActive_ = false;
	jobPaused_ = false;
	okPending_ = 0;
	timeoutTimer_.stop();

	status_.job = success ? JobState::Completed : JobState::Error;
	emit statusUpdated(status_);
	emit jobFinished(success, msg);
	emit logMessage(QStringLiteral("[Marlin] Job %1: %2")
		.arg(success ? QStringLiteral("completed") : QStringLiteral("failed"))
		.arg(msg));
}

// ---------------------------------------------------------------------------
// Timers
// ---------------------------------------------------------------------------

void MarlinController::onPollTimer()
{
	if (!isConnected()) return;
	sendRawLine(QStringLiteral("M105")); // temperature poll
}

void MarlinController::onTimeoutCheck()
{
	if (!isConnected() || !jobActive_) return;
	emit logMessage(QStringLiteral("[Marlin] Response timeout — aborting job"));
	finishJob(false, QStringLiteral("Response timeout"));
}

} // namespace laserapp

// ---------------------------------------------------------------------------
// Controller registry self-registration
// ---------------------------------------------------------------------------
#include "controller_registry.h"
namespace {
struct MarlinRegistrar {
	MarlinRegistrar() {
		using namespace laserapp;
		ControllerRegistry::instance().registerController({
			QStringLiteral("marlin"),
			QStringLiteral("Marlin (3D Printer)"),
			ControllerFamily::Printer3D,
			ControllerCap::SerialTransport | ControllerCap::GcodeStreaming
				| ControllerCap::Homing | ControllerCap::Jogging | ControllerCap::PauseResume
				| ControllerCap::StatusPolling | ControllerCap::PositionFeedback
				| ControllerCap::TemperatureCtrl | ControllerCap::MultiAxis,
			[](QObject *parent) -> std::unique_ptr<LaserController> {
				return std::make_unique<MarlinController>(parent);
			}
		});
	}
};
static MarlinRegistrar marlinRegistrar_;
}
