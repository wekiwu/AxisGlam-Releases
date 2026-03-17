// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "grbl_controller.h"

#include <QtCore/QIODevice>
#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <QDateTime>
#include <QThread>
#include <QtNetwork/QAbstractSocket>
#include <QtNetwork/QTcpSocket>

#if defined(LASERAPP_USE_QT_SERIALPORT)
	#include <QtSerialPort/QSerialPort>
	#include <QtSerialPort/QSerialPortInfo>
#endif

#if defined(LASERAPP_USE_ANDROID_SERIAL)
	#include "android_serial_port.h"
	#include "android_usb_bridge.h"
#endif

namespace laserapp {

// Named constants for timeouts and buffer limits
static constexpr int kMaxRxBufferSize = 65536;       // 64KB cap for incoming data
static constexpr int kOkTimeoutSerialMs = 8000;       // Default timeout waiting for 'ok' (serial)
static constexpr int kOkTimeoutTcpMs = 15000;         // Timeout for TCP/WiFi connections
static constexpr int kHomingTimeoutMs = 120000;       // Timeout for $H / G28 homing
static constexpr int kSettingsTimeoutMs = 15000;      // Timeout for $ settings commands
static constexpr int kResetSettlingMs = 500;          // Wait after soft reset before sending commands

struct GrblLineTransport {
	virtual ~GrblLineTransport() = default;
	virtual QIODevice *device() = 0;
	virtual QString displayName() const = 0;
	virtual bool isConnected() const = 0;
	virtual bool isTcp() const = 0;
	virtual void flush() = 0;
	virtual void disconnect() = 0;
	virtual bool supportsDtrRts() const { return false; }
	virtual void setAssertDtrRts(bool) {}
};

#if defined(LASERAPP_USE_QT_SERIALPORT)
struct SerialLineTransport final : public GrblLineTransport {
	QSerialPort port;
	QString lastPortName;

	QIODevice *device() override { return &port; }
	QString displayName() const override { return port.isOpen() ? port.portName() : lastPortName; }
	bool isConnected() const override { return port.isOpen(); }
	bool isTcp() const override { return false; }
	void flush() override { if (port.isOpen()) port.flush(); }
	void disconnect() override { if (port.isOpen()) port.close(); }
	bool supportsDtrRts() const override { return true; }
	void setAssertDtrRts(bool enabled) override {
		if (port.isOpen()) {
			port.setDataTerminalReady(enabled);
			port.setRequestToSend(enabled);
		}
	}

	bool connectTo(const QString &portName, int baudRate, bool assertDtrRts, QString *error) {
		if (port.isOpen()) {
			port.close();
		}
		lastPortName = portName;
		port.setPortName(portName);
		port.setBaudRate(baudRate);
		port.setDataBits(QSerialPort::Data8);
		port.setParity(QSerialPort::NoParity);
		port.setStopBits(QSerialPort::OneStop);
		port.setFlowControl(QSerialPort::NoFlowControl);
		if (!port.open(QIODevice::ReadWrite)) {
			if (error) {
				*error = port.errorString();
			}
			return false;
		}
		setAssertDtrRts(assertDtrRts);
		return true;
	}
};
#endif

#if defined(LASERAPP_USE_ANDROID_SERIAL)
struct AndroidSerialLineTransport final : public GrblLineTransport {
	laserapp::AndroidSerialPort port;
	QString lastPortName;

	QIODevice *device() override { return &port; }
	QString displayName() const override { return port.isOpen() ? port.portName() : lastPortName; }
	bool isConnected() const override { return port.isOpen(); }
	bool isTcp() const override { return false; }
	void flush() override { if (port.isOpen()) port.flush(); }
	void disconnect() override { if (port.isOpen()) port.close(); }
	bool supportsDtrRts() const override { return true; }
	void setAssertDtrRts(bool enabled) override {
		if (port.isOpen()) {
			port.setDataTerminalReady(enabled);
			port.setRequestToSend(enabled);
		}
	}

	bool connectTo(const QString &portName, int baudRate, bool assertDtrRts, QString *error) {
		if (port.isOpen()) {
			port.close();
		}
		lastPortName = portName;
		port.setPortName(portName);
		if (!port.setBaudRate(baudRate)) {
			if (error) {
				*error = "Failed to set baud rate";
			}
			return false;
		}
		if (!port.open()) {
			if (error) {
				*error = port.errorString();
			}
			return false;
		}
		setAssertDtrRts(assertDtrRts);
		return true;
	}
};
#endif

struct TcpLineTransport final : public GrblLineTransport {
	QTcpSocket sock;
	QString host;
	quint16 port = 0;

	QIODevice *device() override { return &sock; }
	QString displayName() const override {
		if (!host.trimmed().isEmpty() && port != 0) {
			return QString("%1:%2").arg(host).arg(port);
		}
		return sock.state() == QAbstractSocket::ConnectedState ? QStringLiteral("tcp") : QString();
	}
	bool isConnected() const override { return sock.state() == QAbstractSocket::ConnectedState; }
	bool isTcp() const override { return true; }
	void flush() override { if (sock.state() == QAbstractSocket::ConnectedState) sock.flush(); }
	void disconnect() override {
		if (sock.state() == QAbstractSocket::UnconnectedState) {
			return;
		}
		sock.disconnectFromHost();
		if (sock.state() != QAbstractSocket::UnconnectedState) {
			sock.waitForDisconnected(1000);
		}
	}

	bool connectTo(const QString &h, quint16 p, QString *error) {
		host = h.trimmed();
		port = p;
		if (host.isEmpty() || port == 0) {
			if (error) {
				*error = "Missing host or port.";
			}
			return false;
		}
		if (sock.state() != QAbstractSocket::UnconnectedState) {
			disconnect();
		}
		sock.connectToHost(host, port);
		if (!sock.waitForConnected(5000)) {
			if (error) {
				*error = sock.errorString();
			}
			return false;
		}
		return true;
	}
};

void GrblController::installTransportConnections() {
	QIODevice *dev = ioDevice();
	if (!dev) {
		return;
	}
	QObject::connect(dev, &QIODevice::readyRead, this, [this, dev] {
		handleReadyReadFrom(dev);
	});
	if (auto *sock = qobject_cast<QAbstractSocket *>(dev)) {
		QObject::connect(sock, &QAbstractSocket::errorOccurred, this, [this, sock](QAbstractSocket::SocketError err) {
			Q_UNUSED(err);
			log(QString("[tcp error] %1").arg(sock->errorString()));
		});
		QObject::connect(sock, &QAbstractSocket::disconnected, this, [this] {
			if (isSending()) {
				log("[tcp] disconnected during send");
			}
			clearSendState();
			if (onSendProgress) {
				onSendProgress(0, 0);
			}
			if (onConnectionChanged) {
				onConnectionChanged(false);
			}
			// Trigger auto-reconnect if enabled
			scheduleAutoReconnect();
		});
	}
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (auto *sp = qobject_cast<QSerialPort *>(dev)) {
		// M1 fix: removed auto attemptAlarmRecovery() — alarm recovery should only
		// happen via explicit user action, not automatically on connect.
		QObject::connect(sp, &QSerialPort::errorOccurred, this, [this, sp](QSerialPort::SerialPortError err) {
			if (err == QSerialPort::NoError) {
				return;
			}
			log(QString("[serial error] %1").arg(sp->errorString()));
			// Resource error means USB disconnected / machine powered off.
			// Clean up state and notify the UI, matching what TCP disconnect does.
			if (err == QSerialPort::ResourceError) {
				log("[serial] device lost (ResourceError) — closing transport");
				clearSendState();
				if (transport_) {
					transport_->disconnect();
					transport_.reset();
				}
				rxBuffer_.clear();
				isCheckMode_ = false;
				if (onSendProgress) {
					onSendProgress(0, 0);
				}
				if (onConnectionChanged) {
					onConnectionChanged(false);
				}
				scheduleAutoReconnect();
			}
		});
	}
#endif
}

bool GrblController::autoDetectAndConnect(const QList<int> &baudRates, QString *error) {
#if defined(LASERAPP_USE_ANDROID_SERIAL)
	const QList<int> rates = baudRates.isEmpty() ? QList<int>{115200, 250000, 57600, 38400, 19200, 9600} : baudRates;
	const auto ports = AndroidUsbSerialBridge::listDeviceIds();
	QString lastErr;
	bool permissionPending = false;
	for (const auto &portName : ports) {
		if (!AndroidUsbSerialBridge::supportsSerial(portName)) {
			continue;
		}
		if (!AndroidUsbSerialBridge::hasPermission(portName)) {
			if (!AndroidUsbSerialBridge::requestPermission(portName)) {
				lastErr = QStringLiteral("failed to request USB permission for %1").arg(portName);
				continue;
			}
			permissionPending = true;
			lastErr = QStringLiteral("USB permission pending for %1").arg(portName);
			continue;
		}
		for (int baud : rates) {
			QString localErr;
			if (connectTo(portName, baud, &localErr)) {
				log(QString("[autodetect] connected %1 @ %2").arg(portName).arg(baud));
				return true;
			}
			lastErr = localErr;
		}
	}
	if (permissionPending && lastErr.isEmpty()) {
		lastErr = QStringLiteral("USB permission pending");
	}
	if (error) *error = lastErr.isEmpty() ? QStringLiteral("no USB devices detected") : lastErr;
	return false;
#elif defined(LASERAPP_USE_QT_SERIALPORT)
	const QList<int> rates = baudRates.isEmpty() ? QList<int>{115200, 250000, 57600, 38400, 19200, 9600} : baudRates;
	const auto ports = QSerialPortInfo::availablePorts();
	QString lastErr;
	for (const auto &p : ports) {
		const QString portName = p.portName();
		for (int baud : rates) {
			QString localErr;
			if (connectTo(portName, baud, &localErr)) {
				log(QString("[autodetect] connected %1 @ %2").arg(portName).arg(baud));
				return true;
			}
			lastErr = localErr;
		}
	}
	if (error) *error = lastErr.isEmpty() ? QStringLiteral("no ports detected") : lastErr;
	return false;
#else
	Q_UNUSED(baudRates);
	if (error) {
		*error = "Serial autoconnect not available: neither Qt SerialPort nor Android serial is enabled.";
	}
	return false;
#endif
}

void GrblController::setFirmwareProfile(FirmwareProfile p) {
	firmwareProfile_ = p;
}

GrblController::FirmwareProfile GrblController::firmwareProfile() const {
	return firmwareProfile_;
}

GrblController::GrblController(QObject *parent)
	: QObject(parent) {
}

GrblController::~GrblController() = default;

QStringList GrblController::availablePorts() const {
#if defined(LASERAPP_USE_ANDROID_SERIAL)
	return AndroidUsbSerialBridge::listDeviceIds();
#elif defined(LASERAPP_USE_QT_SERIALPORT)
	QStringList out;
	const auto ports = QSerialPortInfo::availablePorts();
	out.reserve(ports.size());
	for (const auto &p : ports) {
		out.push_back(p.portName());
	}
	out.sort();
	return out;
#else
	return {};
#endif
}

QIODevice *GrblController::ioDevice() const {
	return transport_ ? transport_->device() : nullptr;
}

bool GrblController::isConnected() const {
	return transport_ && transport_->isConnected();
}

QString GrblController::portName() const {
	if (!transport_) {
		return {};
	}
	return transport_->displayName();
}

void GrblController::setAssertDtrRts(bool enabled) {
	assertDtrRts_ = enabled;
	if (transport_ && transport_->supportsDtrRts()) {
		transport_->setAssertDtrRts(enabled);
	}
}

bool GrblController::assertDtrRts() const {
	return assertDtrRts_;
}

bool GrblController::connectTo(const QString &portName, int baudRate, QString *error) {
#if defined(LASERAPP_USE_ANDROID_SERIAL)
	if (isConnected()) {
		disconnect();
	}
	rxBuffer_.clear();
	auto t = std::make_unique<AndroidSerialLineTransport>();
	QString errLocal;
	QString *errPtr = error ? error : &errLocal;
	if (!t->connectTo(portName, baudRate, assertDtrRts_, errPtr)) {
		log(QString("[connect failed] %1").arg(*errPtr));
		if (onConnectionChanged) {
			onConnectionChanged(false);
		}
		return false;
	}
	transport_ = std::move(t);
	installTransportConnections();
#elif defined(LASERAPP_USE_QT_SERIALPORT)
	if (isConnected()) {
		disconnect();
	}
	rxBuffer_.clear();
	auto t = std::make_unique<SerialLineTransport>();
	QString errLocal;
	QString *errPtr = error ? error : &errLocal;
	if (!t->connectTo(portName, baudRate, assertDtrRts_, errPtr)) {
		log(QString("[connect failed] %1").arg(*errPtr));
		if (onConnectionChanged) {
			onConnectionChanged(false);
		}
		return false;
	}
	transport_ = std::move(t);
	installTransportConnections();
#else
	Q_UNUSED(portName);
	Q_UNUSED(baudRate);
	const QString msg =
		"GRBL serial support is not available because neither Qt SerialPort nor Android serial is enabled.";
	if (error) {
		*error = msg;
	}
	log("[connect failed] " + msg);
	if (onConnectionChanged) {
		onConnectionChanged(false);
	}
	return false;
#endif

#if defined(LASERAPP_USE_QT_SERIALPORT) || defined(LASERAPP_USE_ANDROID_SERIAL)

	// Wake up GRBL.
	writeBytes("\r\n");
	flushIo();
	log(QString("[connected] %1 @ %2").arg(portName).arg(baudRate));
	
	// Store connection info for auto-reconnect
	lastConnectedPort_ = portName;
	lastConnectedBaudRate_ = baudRate;
	lastConnectionWasTcp_ = false;
	autoReconnectAttempts_ = 0; // Reset attempts on successful connection
	isCheckMode_ = false; // Reset check mode state
	
	// Request status report to detect if GRBL is in check mode
	QTimer::singleShot(200, this, [this] {
		if (isConnected()) {
			requestStatusReport();
		}
	});
	
	if (onConnectionChanged) {
		onConnectionChanged(true);
	}
	return true;
#endif
}

bool GrblController::connectToTcp(const QString &host, quint16 port, QString *error) {
	if (isConnected()) {
		disconnect();
	}
	rxBuffer_.clear();
	auto t = std::make_unique<TcpLineTransport>();
	QString errLocal;
	QString *errPtr = error ? error : &errLocal;
	if (!t->connectTo(host, port, errPtr)) {
		log(QString("[connect failed] %1").arg(*errPtr));
		if (onConnectionChanged) {
			onConnectionChanged(false);
		}
		return false;
	}
	transport_ = std::move(t);
	installTransportConnections();

	// Wake up GRBL.
	writeBytes("\r\n");
	flushIo();
	log(QString("[connected] %1:%2 (TCP)").arg(host.trimmed()).arg(port));
	
	// Store connection info for auto-reconnect
	lastConnectedTcpHost_ = host.trimmed();
	lastConnectedTcpPort_ = port;
	lastConnectionWasTcp_ = true;
	autoReconnectAttempts_ = 0; // Reset attempts on successful connection
	isCheckMode_ = false; // Reset check mode state
	
	// Request status report to detect if GRBL is in check mode
	QTimer::singleShot(200, this, [this] {
		if (isConnected()) {
			requestStatusReport();
		}
	});
	
	if (onConnectionChanged) {
		onConnectionChanged(true);
	}

	// H2 fix: start TCP heartbeat timer to detect silent disconnects
	if (!tcpHeartbeatTimer_) {
		tcpHeartbeatTimer_ = new ::QTimer(this);
		tcpHeartbeatTimer_->setInterval(5000);
		QObject::connect(tcpHeartbeatTimer_, &::QTimer::timeout, this, [this] {
			if (isConnected() && transport_ && transport_->isTcp()) {
				requestStatusReport();
			}
		});
	}
	tcpHeartbeatTimer_->start();

	return true;
}

void GrblController::disconnect() {
	cancelSend();
	// H2 fix: stop TCP heartbeat timer
	if (tcpHeartbeatTimer_ && tcpHeartbeatTimer_->isActive()) {
		tcpHeartbeatTimer_->stop();
	}
	if (transport_) {
		transport_->disconnect();
		transport_.reset();
		log("[disconnected]");
	}
	rxBuffer_.clear();
	isCheckMode_ = false;
	if (onConnectionChanged) {
		onConnectionChanged(false);
	}
}

bool GrblController::isSending() const {
	return !pendingLines_.isEmpty() || awaitingOk_;
}

void GrblController::sendStopOutputsSequence(const QString &reason, bool hardReset) {
	if (!isConnected()) {
		return;
	}
	if (!reason.trimmed().isEmpty()) {
		log(QString("[stop] %1").arg(reason.trimmed()));
	}
	// Best-effort emergency stop:
	// - For GRBL-like: Ctrl+X (soft reset) stops motion and typically disables spindle/coolant outputs.
	// - For Marlin: M112 is emergency stop.
	// - Follow up with explicit M5/M9/S0 in case the firmware accepts them.
	if (hardReset) {
		if (firmwareProfile_ == FirmwareProfile::Marlin) {
			writeBytes("M112\r\n");
			log("> M112");
		} else {
			if (sendRealtimeChar('\x18')) {
				log("[rt] soft reset (Ctrl+X)");
			}
		}
		// C1 fix: wait for controller to reinitialize after reset before
		// sending safety commands. Without this delay, M5/M9/S0 can be
		// discarded by the resetting firmware.
		QThread::msleep(kResetSettlingMs);
	}
	writeBytes("M5\r\n");
	writeBytes("M9\r\n");
	writeBytes("S0\r\n");
	flushIo();
	log("> M5");
	log("> M9");
	log("> S0");
	// C1 fix: schedule a status check to verify the controller reached Idle
	QTimer::singleShot(1000, this, [this] {
		if (isConnected()) {
			requestStatusReport();
		}
	});
}

void GrblController::clearSendState() {
	pendingLines_.clear();
	totalLines_ = 0;
	startLineIndex_ = 0;
	ackedLines_ = 0;
	awaitingOk_ = false;
	paused_ = false;
	awaitingOkLine_.clear();
	if (awaitingOkTimer_ && awaitingOkTimer_->isActive()) {
		awaitingOkTimer_->stop();
	}

	// Clear retry state
	awaitingOkRetries_ = 0;
	lastSentLine_.clear();
	if (resendTimer_ && resendTimer_->isActive()) {
		resendTimer_->stop();
	}
}

void GrblController::startAwaitingOkTimeout(const QString &lastSentLine) {
	if (!awaitingOkTimer_) {
		awaitingOkTimer_ = new ::QTimer(this);
		awaitingOkTimer_->setSingleShot(true);
		QObject::connect(awaitingOkTimer_, &::QTimer::timeout, this, [this] {
			if (!awaitingOk_) {
				return;
			}
			log(QString("[send] timeout waiting for ok after: %1").arg(awaitingOkLine_.isEmpty() ? QStringLiteral("<unknown>") : awaitingOkLine_));
			sendStopOutputsSequence("timeout waiting for ok; stopping outputs", true);
			clearSendState();
			if (onSendProgress) {
				onSendProgress(0, 0);
			}
		});
	}

	awaitingOkLine_ = lastSentLine;
	// GRBL normally replies 'ok' quickly after parsing each line, not after motion completes.
	// Homing ($H) is the big exception and can take a long time.
	int timeoutMs = kOkTimeoutSerialMs;
	if (transport_ && transport_->isTcp()) {
		// Wi-Fi/TCP (e.g., FluidNC): be slightly more tolerant of latency/jitter.
		timeoutMs = kOkTimeoutTcpMs;
	}
	if (lastSentLine.startsWith(QStringLiteral("$H"))) {
		timeoutMs = kHomingTimeoutMs;
	} else if (firmwareProfile_ == FirmwareProfile::Marlin && lastSentLine.startsWith(QStringLiteral("G28"), Qt::CaseInsensitive)) {
		// Marlin homing can also take a long time.
		timeoutMs = kHomingTimeoutMs;
	} else if (lastSentLine.startsWith('$')) {
		timeoutMs = kSettingsTimeoutMs;
	}
	awaitingOkTimer_->start(timeoutMs);
}

void GrblController::startSendProgram(const QString &programText) {
	startSendProgramFromLine(programText, 0);
}

void GrblController::startSendProgramFromLine(const QString &programText, int startLineIndex) {
	if (!isConnected()) {
		log("[send] not connected");
		return;
	}
	cancelSend();

	QStringList lines = programText.split('\n');
	QStringList cleaned;
	cleaned.reserve(lines.size());
	for (QString line : lines) {
		line = line.trimmed();
		if (line.isEmpty()) {
			continue;
		}
		if (line.startsWith(';')) {
			continue;
		}
		// Strip inline comments after ';'
		const int sc = line.indexOf(';');
		if (sc >= 0) {
			line = line.left(sc).trimmed();
		}
		if (line.isEmpty()) {
			continue;
		}
		cleaned.push_back(line);
	}

	totalLines_ = cleaned.size();
	startLineIndex_ = std::clamp(startLineIndex, 0, totalLines_);
	ackedLines_ = 0;
	awaitingOk_ = false;
	paused_ = false;
	if (startLineIndex_ >= totalLines_) {
		log("[send] start line is past end; nothing to send.");
		if (onSendProgress) {
			onSendProgress(totalLines_, totalLines_);
		}
		return;
	}
	pendingLines_ = cleaned.mid(startLineIndex_);
	log(QString("[send] %1 lines (resume @%2)").arg(totalLines_).arg(startLineIndex_));
	if (onSendProgress) {
		onSendProgress(startLineIndex_ + ackedLines_, totalLines_);
	}
	sendNextIfPossible();
	if (onJobStarted) {
		onJobStarted();
	}
}

void GrblController::cancelSend() {
	clearSendState();
	if (onSendProgress) {
		onSendProgress(0, 0);
	}
}

void GrblController::cancelSendAndStop() {
	sendStopOutputsSequence("user cancel; stopping outputs", true);
	const bool wasRunning = (totalLines_ > 0);
	cancelSend();
	if (wasRunning && onJobCompleted) {
		onJobCompleted(false);
	}
}

bool GrblController::isPaused() const {
	return paused_;
}

bool GrblController::sendRealtimeChar(char c) {
	if (!isConnected()) {
		log("[rt] not connected");
		return false;
	}
	writeBytes(QByteArray(1, c));
	flushIo();
	return true;
}

bool GrblController::pause() {
	if (!isConnected()) {
		log("[pause] not connected");
		return false;
	}
	if (!isSending()) {
		log("[pause] not sending");
		return false;
	}
	if (paused_) {
		return true;
	}
	// H3 fix: only set paused_ after confirming the feed hold was sent
	if (sendRealtimeChar('!')) {
		paused_ = true;
		log("[pause] feed hold (!)");
		if (onJobPaused) {
			onJobPaused();
		}
		return true;
	}
	return false;
}

bool GrblController::resume() {
	if (!isConnected()) {
		log("[resume] not connected");
		return false;
	}
	if (!isSending()) {
		log("[resume] not sending");
		return false;
	}
	if (!paused_) {
		return true;
	}
	paused_ = false;
	if (sendRealtimeChar('~')) {
		log("[resume] cycle start (~)");
		if (onJobResumed) {
			onJobResumed();
		}
		sendNextIfPossible();
		return true;
	}
	return false;
}

bool GrblController::sendImmediateLine(const QString &line) {
	if (!isConnected()) {
		log("[cmd] not connected");
		return false;
	}
	if (isSending()) {
		log("[cmd] busy (sending program)");
		return false;
	}
	const QString cleaned = line.trimmed();
	if (cleaned.isEmpty()) {
		return false;
	}
	writeBytes(cleaned.toUtf8());
	writeBytes("\r\n");
	flushIo();
	log("> " + cleaned);
	return true;
}

bool GrblController::sendImmediateLines(const QStringList &lines) {
	if (!isConnected()) {
		log("[cmd] not connected");
		return false;
	}
	if (isSending()) {
		log("[cmd] busy (sending program)");
		return false;
	}
	bool any = false;
	for (const QString &raw : lines) {
		const QString cleaned = raw.trimmed();
		if (cleaned.isEmpty()) {
			continue;
		}
		writeBytes(cleaned.toUtf8());
		writeBytes("\r\n");
		log("> " + cleaned);
		any = true;
	}
	if (any) {
		flushIo();
	}
	return any;
}

void GrblController::log(const QString &line) {
	if (!logFilePath_.isEmpty()) {
		QFile f(logFilePath_);
		if (f.open(QIODevice::Append | QIODevice::Text)) {
			QTextStream ts(&f);
			ts << line << "\n";
			f.close();
		}
	}
	if (onLogLine) {
		onLogLine(line);
	}
}

void GrblController::setLogFilePath(const QString &path) {
	logFilePath_ = path;
}

void GrblController::writeBytes(const QByteArray &bytes) {
	QIODevice *d = ioDevice();
	if (!d) {
		return;
	}
	d->write(bytes);
}

void GrblController::flushIo() {
	if (transport_) {
		transport_->flush();
	}
}

bool GrblController::isCheckMode() const {
	return isCheckMode_;
}

QString GrblController::lastStatusState() const {
	return lastStatusState_;
}

int GrblController::lastAlarmCode() const {
	return lastAlarmCode_;
}

bool GrblController::homingRequired() const {
	// GRBL uses ALARM:9 to indicate homing required.
	if (lastAlarmCode_ == 9) return true;
	return lastStatusState_ == QStringLiteral("ALARM");
}

void GrblController::attemptAlarmRecovery() {
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	if (now - lastAlarmRecoveryMs_ < 3000) {
		return;
	}
	lastAlarmRecoveryMs_ = now;
	// Best-effort: unlock and soft reset to clear alarm without homing.
	// Soft reset is CTRL+X (0x18) for GRBL-like controllers.
	sendImmediateLine(QStringLiteral("$X"));
	sendRealtimeChar(char(0x18));
	QTimer::singleShot(250, this, [this] {
		requestStatusReport();
	});
}

void GrblController::requestStatusReport() {
	if (!isConnected()) {
		return;
	}
	// GRBL responds to '?' with a status report like <Idle|MPos:...> or <Check|MPos:...>
	if (firmwareProfile_ == FirmwareProfile::GrblLike) {
		writeBytes("?");
		flushIo();
	}
}

// ---------------------------------------------------------------------------
// Human-readable descriptions for GRBL error and alarm codes.
// Source: https://github.com/gnea/grbl/blob/master/doc/csv/error_codes_en_US.csv
//         and https://github.com/gnea/grbl/blob/master/doc/csv/alarm_codes_en_US.csv
// ---------------------------------------------------------------------------
static const char *grblAlarmDesc(int code) noexcept
{
	switch (code) {
		case  1: return "Hard limit triggered — machine position likely lost";
		case  2: return "G-code motion target exceeds machine travel — reset or re-home";
		case  3: return "Reset while in motion — re-home to re-establish position";
		case  4: return "Probe fail — probe not in expected initial state";
		case  5: return "Probe fail — probe did not contact workpiece within travel";
		case  6: return "Homing fail — reset during active homing cycle";
		case  7: return "Homing fail — safety door opened during homing";
		case  8: return "Homing fail — pull-off travel failed to clear limit switch";
		case  9: return "Homing fail — limit switch not found in search travel";
		case 10: return "Homing fail — second phase limit switch not found";
		case 11: return "Probe hit workpiece during tool change";
		case 12: return "Homing fail — limit switch ignored — check wiring";
		case 13: return "Homing fail — limit switch still engaged after pull-off";
		case 14: return "Spindle control init failed";
		case 15: return "Control pin issue on startup";
		case 16: return "Homing fail — A-axis limit not found";
		default: return nullptr;
	}
}

static const char *grblErrorDesc(int code) noexcept
{
	switch (code) {
		case  1: return "G-code letter not found";
		case  2: return "Bad number format";
		case  3: return "Unknown $ command";
		case  4: return "$ command not allowed in current state";
		case  5: return "Homing not enabled in settings ($22=1)";
		case  6: return "Step pulse time must be > 3 µs";
		case  7: return "EEPROM read fail — defaults used";
		case  8: return "$I only allowed in IDLE or ALARM";
		case  9: return "G-code locked out in alarm/jog state";
		case 10: return "Soft limits require homing enabled";
		case 11: return "Line too long — not processed";
		case 12: return "Setting exceeds max step rate";
		case 13: return "Safety door open";
		case 14: return "Startup/build info line too long";
		case 15: return "Jog target exceeds machine travel";
		case 16: return "Invalid jog command";
		case 17: return "Laser mode requires PWM output";
		case 20: return "Unsupported G-code command";
		case 21: return "Duplicate G-code modal group in block";
		case 22: return "Feed rate not set";
		case 23: return "G-code command requires integer value";
		case 24: return "Two axis-word commands in same block";
		case 25: return "Arc offset invalid";
		case 26: return "Arc has no radius value";
		case 27: return "G2/G3 arc requires at least one axis word";
		case 28: return "G2/G3 arc endpoint deviation too large";
		case 29: return "G43.1 no active tool offset assigned";
		case 30: return "Tool number exceeds max supported";
		case 33: return "Wrist/rotary axis not supported";
		case 34: return "Negative arc radius";
		case 35: return "G2/G3 requires XY plane (G17)";
		case 36: return "Unused value word in block";
		case 37: return "G43.1 requires axis word";
		case 38: return "Tool change blocked or disabled";
		default: return nullptr;
	}
}

void GrblController::handleReadyReadFrom(QIODevice *d) {
	if (!d) {
		return;
	}
	rxBuffer_.append(d->readAll());
	// C2 fix: cap buffer at 64KB to prevent OOM from malfunctioning devices
	if (rxBuffer_.size() > kMaxRxBufferSize) {
		log(QStringLiteral("[error] rxBuffer overflow (>64KB), clearing"));
		rxBuffer_.clear();
		return;
	}
	while (true) {
		const int nIdx = rxBuffer_.indexOf('\n');
		const int rIdx = rxBuffer_.indexOf('\r');
		int splitIdx = -1;
		if (nIdx >= 0 && rIdx >= 0) {
			splitIdx = qMin(nIdx, rIdx);
		} else if (nIdx >= 0) {
			splitIdx = nIdx;
		} else if (rIdx >= 0) {
			splitIdx = rIdx;
		}
		if (splitIdx < 0) {
			break;
		}
		QByteArray line = rxBuffer_.left(splitIdx);
		// Consume delimiter(s): \r, \n, or \r\n.
		int consume = 1;
		if (splitIdx + 1 < rxBuffer_.size()) {
			const char d0 = rxBuffer_[splitIdx];
			const char d1 = rxBuffer_[splitIdx + 1];
			if ((d0 == '\r' && d1 == '\n') || (d0 == '\n' && d1 == '\r')) {
				consume = 2;
			}
		}
		rxBuffer_.remove(0, splitIdx + consume);
		line = line.trimmed();
		if (line.isEmpty()) {
			continue;
		}
		const QString s = QString::fromUtf8(line);
		log("< " + s);
		auto normalizedUpper = [&](const QString &in) -> QString {
			// Some serial adapters/baud settings occasionally corrupt a line with junk bytes.
			// Be tolerant: classify using a normalized uppercase view.
			return in.trimmed().toUpper();
		};
		auto hasToken = [&](const QString &u, const QString &token) -> bool {
			int pos = 0;
			while (true) {
				pos = u.indexOf(token, pos);
				if (pos < 0) return false;
				const QChar before = (pos > 0) ? u[pos - 1] : QChar(' ');
				const QChar after = (pos + token.size() < u.size()) ? u[pos + token.size()] : QChar(' ');
				const bool beforeOk = !before.isLetterOrNumber() && before != '.' && before != '_';
				const bool afterOk = !after.isLetterOrNumber() && after != '.' && after != '_';
				if (beforeOk && afterOk) return true;
				pos += token.size();
			}
		};
		const QString su = normalizedUpper(s);
		// Detect GRBL welcome banner mid-job: the controller has reset unexpectedly.
		// The banner ("Grbl x.y…" or "GrblHAL x.y…") only appears on startup/reset,
		// so seeing it while streaming a job is unambiguous evidence of a hardware reset.
		if (totalLines_ > 0
				&& (s.startsWith(QStringLiteral("Grbl "))
					|| s.startsWith(QStringLiteral("GrblHAL ")))) {
			const int lineAtReset = startLineIndex_ + ackedLines_;
			log(QStringLiteral("[reset] Controller reset detected mid-job at line %1/%2")
				.arg(lineAtReset).arg(totalLines_));
			// Send M5/M9/S0 to ensure laser is off (controller is fresh and ready).
			sendStopOutputsSequence(QStringLiteral("hardware reset mid-job; stopping outputs"), false);
			clearSendState();
			if (onJobCompleted) onJobCompleted(false);
			if (onControllerReset) onControllerReset(lineAtReset);
			continue;
		}
		if (su.startsWith("ALARM:")) {
			bool ok = false;
			const int code = su.mid(QStringLiteral("ALARM:").size()).trimmed().toInt(&ok);
			if (ok) {
				lastAlarmCode_ = code;
				const char *desc = grblAlarmDesc(code);
				if (desc) {
					log(QStringLiteral("[alarm] ALARM:%1 — %2").arg(code).arg(QString::fromLatin1(desc)));
				}
			}
			lastStatusState_ = QStringLiteral("ALARM");
		}
		// [PRB:x,y,z:contact] — probe cycle result (G38.x response)
		if (su.startsWith(QStringLiteral("[PRB:"))) {
			// Format: [PRB:x.xxx,y.yyy,z.zzz:c] where c=1 means contact made
			const int bracketEnd = su.indexOf(']');
			const int lastColon = su.lastIndexOf(':', bracketEnd);
			if (lastColon > 5 && bracketEnd > lastColon) {
				const QString coords = su.mid(5, lastColon - 5);
				const QString contactStr = su.mid(lastColon + 1, bracketEnd - lastColon - 1);
				const QStringList parts = coords.split(',');
				if (parts.size() >= 3) {
					bool okX = false, okY = false, okZ = false;
					const double px = parts[0].toDouble(&okX);
					const double py = parts[1].toDouble(&okY);
					const double pz = parts[2].toDouble(&okZ);
					const bool contact = (contactStr.trimmed() == QStringLiteral("1"));
					log(QString("[probe] PRB: X=%1 Y=%2 Z=%3 contact=%4")
						.arg(px, 0, 'f', 4).arg(py, 0, 'f', 4)
						.arg(pz, 0, 'f', 4).arg(contact ? 1 : 0));
					if (okX && okY && okZ && onProbeTriggered) {
						onProbeTriggered(px, py, pz, contact);
					}
				}
			}
		}
		// Detect GRBL status report and check mode state.
		// Status reports look like: <Idle|MPos:0.000,0.000,0.000|...> or <Check|MPos:...>
		if (su.startsWith('<') && su.contains('|')) {
			// Extract state before the first '|'
			const int pipeIdx = su.indexOf('|');
			const QString state = su.mid(1, pipeIdx - 1).trimmed();
			lastStatusState_ = state;
			if (state != QStringLiteral("ALARM")) {
				lastAlarmCode_ = 0;
			}
			const bool wasCheckMode = isCheckMode_;
			isCheckMode_ = (state == QStringLiteral("CHECK"));
			if (isCheckMode_ != wasCheckMode) {
				log(isCheckMode_ ? QStringLiteral("[check] Check mode detected (GRBL is parsing but NOT executing motion)")
				                 : QStringLiteral("[check] Check mode disabled"));
				if (onCheckModeChanged) {
					onCheckModeChanged(isCheckMode_);
				}
			}
			
			// Parse position from MPos: or WPos: fields
			const QString remaining = su.mid(pipeIdx + 1);
			const int mposIdx = remaining.indexOf(QStringLiteral("MPos:"));
			const int wposIdx = remaining.indexOf(QStringLiteral("WPos:"));
			int posIdx = -1;
			if (mposIdx >= 0) {
				posIdx = mposIdx + 5; // "MPos:" is 5 chars
			} else if (wposIdx >= 0) {
				posIdx = wposIdx + 5; // "WPos:" is 5 chars
			}
			if (posIdx >= 0) {
				const QString posStr = remaining.mid(posIdx);
				const int endIdx = posStr.indexOf('|');
				const QString coords = (endIdx >= 0) ? posStr.left(endIdx) : posStr;
				const QStringList parts = coords.split(',');
				if (parts.size() >= 3) {
					bool okX = false, okY = false, okZ = false;
					const double newX = parts[0].toDouble(&okX);
					const double newY = parts[1].toDouble(&okY);
					const double newZ = parts[2].toDouble(&okZ);
					if (okX && okY && okZ) {
						const bool positionChanged = (newX != currentX_ || newY != currentY_ || newZ != currentZ_);
						currentX_ = newX;
						currentY_ = newY;
						currentZ_ = newZ;
						if (positionChanged && onPositionUpdate) {
							onPositionUpdate(currentX_, currentY_, currentZ_);
						}
					}
				}
			}
		}
		// Detect error/alarm states. Note: "limit trigged" messages during homing are NORMAL
		// and should not be treated as errors. Only ALARM:x responses indicate actual errors.
		if (su.startsWith("ALARM") || su.startsWith("DOOR") || su.startsWith("HOLD")
			|| hasToken(su, "ALARM") || hasToken(su, "DOOR") || hasToken(su, "HOLD")) {
			const bool wasRunning = (totalLines_ > 0);
			awaitingOk_ = false;
			if (awaitingOkTimer_ && awaitingOkTimer_->isActive()) {
				awaitingOkTimer_->stop();
			}
			log(QString("[send] controller stopped: %1").arg(s));
			sendStopOutputsSequence(QString("controller stopped (%1); stopping outputs").arg(s), true);
			clearSendState();
			if (onSendProgress) {
				onSendProgress(0, 0);
			}
			if (wasRunning && onJobCompleted) {
				onJobCompleted(false);
			}
			continue;
		}
		if (su.startsWith("OK") || hasToken(su, "OK")) {
			awaitingOk_ = false;
			if (awaitingOkTimer_ && awaitingOkTimer_->isActive()) {
				awaitingOkTimer_->stop();
			}
			// Acknowledge the last sent line, then pop it from the queue.
			ackedLines_ = std::min(totalLines_, ackedLines_ + 1);
			if (!pendingLines_.isEmpty()) {
				pendingLines_.pop_front();
			}
			awaitingOkRetries_ = 0;
			lastSentLine_.clear();
			if (onSendProgress) {
				onSendProgress(startLineIndex_ + ackedLines_, totalLines_);
			}
			sendNextIfPossible();
		}
		if (su.startsWith("ERROR") || hasToken(su, "ERROR")) {
			awaitingOk_ = false;
			if (awaitingOkTimer_ && awaitingOkTimer_->isActive()) {
				awaitingOkTimer_->stop();
			}
			// Decode numeric error code (e.g. "error:5") and log a human-readable description.
			{
				const int colonIdx = s.indexOf(':');
				if (colonIdx >= 0) {
					bool ok = false;
					const int code = s.mid(colonIdx + 1).trimmed().toInt(&ok);
					if (ok) {
						const char *desc = grblErrorDesc(code);
						if (desc) {
							log(QStringLiteral("[error] ERROR:%1 — %2").arg(code).arg(QString::fromLatin1(desc)));
						}
					}
				}
			}
			// Do not advance ackedLines_ on an error: GRBL rejected the last line.
			if (onSendProgress) {
				onSendProgress(startLineIndex_ + ackedLines_, totalLines_);
			}
			// Attempt a limited number of retries for transient errors by resending
			// the last sent line. If we exhaust retries, treat as a fatal error.
			if (!lastSentLine_.isEmpty() && awaitingOkRetries_ < maxAwaitingOkRetries_) {
				awaitingOkRetries_++;
				log(QString("[send] controller error; retrying line (attempt %1/%2)")
					.arg(awaitingOkRetries_).arg(maxAwaitingOkRetries_));
				// Schedule a short resend to give the controller time to recover.
				QTimer::singleShot(500, this, [this] {
					if (!isConnected() || lastSentLine_.isEmpty()) return;
					writeBytes(lastSentLine_.toUtf8());
					writeBytes("\r\n");
					flushIo();
					startAwaitingOkTimeout(lastSentLine_);
				});
			} else {
				log("[send] controller error; aborting stream");
				sendStopOutputsSequence(QString("controller error (%1); stopping outputs").arg(s), true);
				// Clear state so UI is not left stuck in a non-idle progress state.
				clearSendState();
				if (onSendProgress) {
					onSendProgress(0, 0);
				}
				if (onJobCompleted) {
					onJobCompleted(false);
				}
			}
		}
	}
}

void GrblController::sendNextIfPossible() {
	if (!isConnected() || awaitingOk_ || paused_) {
		return;
	}
	if (pendingLines_.isEmpty()) {
		log("[send] done");
		if (onSendProgress) {
			onSendProgress(totalLines_, totalLines_);
		}
		if (onJobCompleted) {
			onJobCompleted(true);
		}
		return;
	}
	// Peek the next line and keep it as lastSentLine_ until we receive OK.
	lastSentLine_ = pendingLines_.front();
	awaitingOk_ = true;
	writeBytes(lastSentLine_.toUtf8());
	writeBytes("\r\n");
	flushIo();
	log("> " + lastSentLine_);
	startAwaitingOkTimeout(lastSentLine_);
}

void GrblController::setAutoReconnect(bool enabled) {
	autoReconnect_ = enabled;
	if (!enabled && autoReconnectTimer_) {
		autoReconnectTimer_->stop();
	}
}

bool GrblController::autoReconnect() const {
	return autoReconnect_;
}

void GrblController::setAutoReconnectMaxAttempts(int attempts) {
	autoReconnectMaxAttempts_ = std::max(0, attempts);
}

int GrblController::autoReconnectMaxAttempts() const {
	return autoReconnectMaxAttempts_;
}

void GrblController::scheduleAutoReconnect() {
	if (!autoReconnect_ || autoReconnectMaxAttempts_ <= 0) {
		return;
	}
	
	// Don't reconnect if we have no previous connection info
	if (lastConnectedPort_.isEmpty() && lastConnectedTcpHost_.isEmpty()) {
		return;
	}
	
	// Check if we've exceeded max attempts
	if (autoReconnectAttempts_ >= autoReconnectMaxAttempts_) {
		log(QString("[reconnect] max attempts (%1) reached, giving up").arg(autoReconnectMaxAttempts_));
		autoReconnectAttempts_ = 0;
		return;
	}
	
	// Create timer if needed
	if (!autoReconnectTimer_) {
		autoReconnectTimer_ = new QTimer(this);
		autoReconnectTimer_->setSingleShot(true);
		connect(autoReconnectTimer_, &QTimer::timeout, this, &GrblController::attemptReconnect);
	}
	
	// Exponential backoff: 1s, 2s, 4s...
	const int delayMs = 1000 * (1 << autoReconnectAttempts_);
	log(QString("[reconnect] scheduling attempt %1/%2 in %3ms")
		.arg(autoReconnectAttempts_ + 1)
		.arg(autoReconnectMaxAttempts_)
		.arg(delayMs));
	autoReconnectTimer_->start(delayMs);
}

void GrblController::attemptReconnect() {
	autoReconnectAttempts_++;
	
	QString error;
	bool success = false;
	
	if (lastConnectionWasTcp_) {
		log(QString("[reconnect] attempting TCP reconnection to %1:%2")
			.arg(lastConnectedTcpHost_).arg(lastConnectedTcpPort_));
		success = connectToTcp(lastConnectedTcpHost_, lastConnectedTcpPort_, &error);
	} else {
		log(QString("[reconnect] attempting serial reconnection to %1 @ %2")
			.arg(lastConnectedPort_).arg(lastConnectedBaudRate_));
		success = connectTo(lastConnectedPort_, lastConnectedBaudRate_, &error);
	}
	
	if (success) {
		log("[reconnect] successfully reconnected");
		autoReconnectAttempts_ = 0;
	} else {
		log(QString("[reconnect] failed: %1").arg(error));
		scheduleAutoReconnect(); // Try again with exponential backoff
	}
}

void GrblController::setMaxSendRetries(int maxRetries) {
	maxAwaitingOkRetries_ = std::max(0, maxRetries);
}

} // namespace laserapp

// Register GRBL with the ControllerRegistry for display in the UI.
// Note: GrblController doesn't inherit from LaserController (yet), so factory returns nullptr.
// The existing GrblController code path is used directly for GRBL connections.
#include "controller_registry.h"
namespace {
struct GrblRegistrar {
	GrblRegistrar() {
		using namespace laserapp;
		ControllerRegistry::instance().registerController({
			QStringLiteral("grbl"),
			QStringLiteral("GRBL (G-code streaming)"),
			ControllerFamily::GcodeStreaming,
			ControllerCap::SerialTransport | ControllerCap::TcpTransport | ControllerCap::GcodeStreaming
				| ControllerCap::Homing | ControllerCap::Jogging | ControllerCap::PauseResume
				| ControllerCap::StatusPolling | ControllerCap::PositionFeedback | ControllerCap::AutoDetect
				| ControllerCap::AirAssist | ControllerCap::Framing,
			nullptr // GrblController is used directly, not via LaserController base
		});
	}
};
static GrblRegistrar grblRegistrar_;
}
