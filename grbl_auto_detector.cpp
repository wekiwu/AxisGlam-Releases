// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "grbl_auto_detector.h"
#include "grbl_controller.h"
#include "thread_safe_delete.h"

#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QTcpSocket>
#include <QTimer>
#if defined(LASERAPP_USE_QT_SERIALPORT)
#include <QSerialPort>
#include <QSerialPortInfo>
#endif
#include <QSettings>
#if !defined(LASERAPP_WASM_BUILD)
#include <QNetworkInterface>
#endif
#include <QHostInfo>
#include <algorithm>

namespace {

static QString grblDetectFirmwareKeyFromResponse(const QByteArray &rx) {
	const QString s = QString::fromUtf8(rx).toLower();
	// Avoid false positives from HTTP/web UI ports.
	if (s.startsWith("http/") || s.contains("<html") || s.contains("<!doctype")) {
		return QString();
	}
	if (s.contains("fluidnc")) {
		return QStringLiteral("fluidnc");
	}
	if (s.contains("grblhal")) {
		return QStringLiteral("grblhal");
	}
	if (s.contains("marlin") || s.contains("m115") || s.contains("f irmware_name") || s.contains("firmware_name")) {
		return QStringLiteral("marlin");
	}
	if (s.contains("grbl")) {
		return QStringLiteral("grbl");
	}
	return QString();
}

static QString grblDetectPrettyNameFromKey(const QString &key) {
	const QString k = key.trimmed().toLower();
	if (k == QStringLiteral("fluidnc")) return QStringLiteral("FluidNC");
	if (k == QStringLiteral("grblhal")) return QStringLiteral("grblHAL");
	if (k == QStringLiteral("marlin")) return QStringLiteral("Marlin");
	if (k == QStringLiteral("grbl")) return QStringLiteral("GRBL");
	return QStringLiteral("Unknown");
}

static QString grblDetectLocalSubnetPrefix24() {
#ifdef LASERAPP_WASM_BUILD
	return QString();
#else
	// Best-effort: choose the first non-loopback IPv4 and assume /24.
	for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
		if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning)) {
			continue;
		}
		for (const QNetworkAddressEntry &e : iface.addressEntries()) {
			const QHostAddress ip = e.ip();
			if (ip.protocol() != QAbstractSocket::IPv4Protocol) {
				continue;
			}
			if (ip.isLoopback()) {
				continue;
			}
			const quint32 v = ip.toIPv4Address();
			// Skip link-local 169.254.x.x
			if ((v & 0xFFFF0000u) == 0xA9FE0000u) {
				continue;
			}
			const QStringList parts = ip.toString().split('.');
			if (parts.size() == 4) {
				return QString("%1.%2.%3.").arg(parts[0]).arg(parts[1]).arg(parts[2]);
			}
		}
	}
	return QString();
#endif // !LASERAPP_WASM_BUILD
}

static QStringList grblParseCsvStrings(const QString &csv) {
	QStringList out;
	for (const QString &part : csv.split(',', Qt::SkipEmptyParts)) {
		const QString t = part.trimmed();
		if (!t.isEmpty()) {
			out << t;
		}
	}
	return out;
}

static QList<int> grblParseCsvPorts(const QString &csv) {
	QList<int> out;
	for (const QString &part : csv.split(',', Qt::SkipEmptyParts)) {
		bool ok = false;
		const int p = part.trimmed().toInt(&ok);
		if (ok && p > 0 && p <= 65535) {
			if (!out.contains(p)) {
				out << p;
			}
		}
	}
	return out;
}

static bool grblDetectLanHostsFromInterfaces(QStringList *hostsOut, QString *descOut, int maxHosts = 1024) {
	if (!hostsOut) return false;
	hostsOut->clear();
	if (descOut) descOut->clear();

	struct Candidate {
		QString ifaceName;
		QHostAddress ip;
		quint32 mask = 0;
		int prefixLen = 24;
		int score = 0;
	};

	auto prefixLenFromMask = [](quint32 mask) -> int {
		if (mask == 0) return 0;
		int len = 0;
		bool sawZero = false;
		for (int bit = 31; bit >= 0; --bit) {
			const bool one = (mask & (1u << bit)) != 0;
			if (one) {
				if (sawZero) {
					// Non-contiguous mask; treat as unknown.
					return 0;
				}
				len++;
			} else {
				sawZero = true;
			}
		}
		return len;
	};

	QVector<Candidate> candidates;
#if !defined(LASERAPP_WASM_BUILD)
	for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
		if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning)) {
			continue;
		}
		for (const QNetworkAddressEntry &e : iface.addressEntries()) {
			const QHostAddress ip = e.ip();
			if (ip.protocol() != QAbstractSocket::IPv4Protocol) continue;
			if (ip.isLoopback()) continue;
			const quint32 v = ip.toIPv4Address();
			// Skip link-local 169.254.x.x
			if ((v & 0xFFFF0000u) == 0xA9FE0000u) continue;

			const quint32 m = e.netmask().toIPv4Address();
			int prefixLen = prefixLenFromMask(m);
			if (prefixLen <= 0 || prefixLen > 30) {
				// Default to /24 when mask is missing or odd.
				prefixLen = 24;
			}

			int score = 0;
			// Prefer RFC1918 ranges.
			if ((v & 0xFF000000u) == 0x0A000000u) score += 30;               // 10.0.0.0/8
			if ((v & 0xFFF00000u) == 0xAC100000u) score += 30;               // 172.16.0.0/12
			if ((v & 0xFFFF0000u) == 0xC0A80000u) score += 40;               // 192.168.0.0/16
			// Prefer smaller subnets (larger prefix).
			score += std::clamp(prefixLen, 0, 32);

			Candidate c;
			c.ifaceName = iface.humanReadableName();
			c.ip = ip;
			c.mask = m;
			c.prefixLen = prefixLen;
			c.score = score;
			candidates.push_back(std::move(c));
		}
	}
#endif // !LASERAPP_WASM_BUILD

	if (candidates.isEmpty()) {
		return false;
	}

	std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
		if (a.score != b.score) return a.score > b.score;
		return a.prefixLen > b.prefixLen;
	});
	const Candidate best = candidates.front();

	const quint32 ip = best.ip.toIPv4Address();
	const quint32 mask = (best.mask != 0) ? best.mask : 0xFFFFFF00u;
	const quint32 network = ip & mask;
	const quint32 broadcast = network | (~mask);
	if (broadcast <= network + 1) {
		return false;
	}

	if (descOut) {
		*descOut = QStringLiteral("%1 %2/%3")
			.arg(best.ifaceName.isEmpty() ? QStringLiteral("iface") : best.ifaceName)
			.arg(best.ip.toString())
			.arg(best.prefixLen);
	}

	int emitted = 0;
	for (quint32 addr = network + 1; addr < broadcast && emitted < maxHosts; ++addr) {
		if (addr == ip) continue;
		hostsOut->push_back(QHostAddress(addr).toString());
		emitted++;
	}
	return !hostsOut->isEmpty();
}

} // anonymous namespace

GrblAutoDetector::GrblAutoDetector(laserapp::GrblController *controller, Ui ui, ApplyFirmwareToControllerFn applyFirmwareToController, QObject *parent)
	: QObject(parent), grbl_(controller), ui_(ui), applyFirmwareToController_(std::move(applyFirmwareToController)) {}

bool GrblAutoDetector::isRunning() const { return running_; }

void GrblAutoDetector::start() {
	stopRequested_ = false;
	found_ = false;
	running_ = true;
	rx_.clear();
	settingsPhase_ = false;
	settingsRx_.clear();
	settingsLanAttempt_ = nullptr;
	parsedSettings_ = laserapp::GrblParsedSettings();
	cleanupAttempt();
	setUiEnabled();

	serialPorts_.clear();
	if (grbl_) {
		serialPorts_ = grbl_->availablePorts();
	} else if (ui_.portCombo) {
		for (int i = 0; i < ui_.portCombo->count(); ++i) {
			const QString t = ui_.portCombo->itemText(i).trimmed();
			if (!t.isEmpty() && !serialPorts_.contains(t)) {
				serialPorts_ << t;
			}
		}
	}
#if defined(LASERAPP_USE_QT_SERIALPORT)
	if (serialPorts_.isEmpty()) {
		const auto ports = QSerialPortInfo::availablePorts();
		for (const auto &p : ports) {
			const QString portName = p.portName().trimmed();
			if (!portName.isEmpty() && !serialPorts_.contains(portName)) {
				serialPorts_ << portName;
			}
		}
	}
#endif
	serialPortIndex_ = 0;

	serialBauds_.clear();
	if (ui_.baudCombo) {
		bool ok = false;
		const int cur = ui_.baudCombo->currentText().trimmed().toInt(&ok);
		if (ok && cur > 0) {
			serialBauds_.push_back(cur);
		}
	}
	const QList<int> defaults = {115200, 250000, 230400, 57600, 38400, 9600};
	for (int b : defaults) {
		if (!serialBauds_.contains(b)) {
			serialBauds_.push_back(b);
		}
	}
	serialBaudIndex_ = 0;

	QSettings s("AxisGlam", "AxisGlam");
	const QString portsCsv = s.value("grbl/detectPorts", QStringLiteral("23,80,8080,12345,5000,5555,8888")).toString().trimmed();
	const QList<int> parsedPorts = grblParseCsvPorts(portsCsv);
	const QList<int> defaultLanPorts = {23, 80, 8080, 12345, 5000, 5555, 8888};
	if (!parsedPorts.isEmpty()) {
		lanPorts_ = parsedPorts;
	} else {
		lanPorts_ = defaultLanPorts;
	}
	for (int p : defaultLanPorts) {
		if (!lanPorts_.contains(p)) {
			lanPorts_ << p;
		}
	}
	const int xtoolPort = std::clamp(s.value("machine/xtoolWifiPort", 8080).toInt(), 1, 65535);
	if (!lanPorts_.contains(xtoolPort)) {
		lanPorts_.push_front(xtoolPort);
	}

	setStatus(QStringLiteral("Detecting..."));
	startNextSerialAttempt();
}

void GrblAutoDetector::stop() {
	stopRequested_ = true;
	running_ = false;
	cleanupAttempt();
	setUiEnabled();
	setStatus(QStringLiteral("Stopped"));
}

void GrblAutoDetector::setStatus(const QString &s) {
	if (ui_.statusLabel) {
		ui_.statusLabel->setText(s);
	}
}

template <typename T>
void GrblAutoDetector::ensureComboHasValue(QComboBox *combo, const QString &text) {
	if (!combo) return;
	const int idx = combo->findText(text);
	if (idx >= 0) {
		combo->setCurrentIndex(idx);
		return;
	}
	combo->addItem(text);
	combo->setCurrentText(text);
}

void GrblAutoDetector::setUiEnabled() {
	if (ui_.autoButton) ui_.autoButton->setEnabled(!running_);
	if (ui_.stopButton) ui_.stopButton->setEnabled(running_);
}

void GrblAutoDetector::cleanupAttempt() {
	if (attemptTimer_) {
		attemptTimer_->stop();
		threadSafeDeleteLater(attemptTimer_);
		attemptTimer_ = nullptr;
	}
	if (attemptDevice_) {
		threadSafeDeleteLater(attemptDevice_);
		attemptDevice_ = nullptr;
	}
	for (auto *a : activeLan_) {
		if (!a) continue;
		if (a->timer) {
			a->timer->stop();
			threadSafeDeleteLater(a->timer);
		}
		if (a->sock) {
			a->sock->abort();
			threadSafeDeleteLater(a->sock);
		}
		delete a;
	}
	activeLan_.clear();
	rx_.clear();
}

void GrblAutoDetector::finishSuccess(const QString &portText, const QString &fwKey, int baudOrZero) {
	found_ = true;
	running_ = false;
	cleanupAttempt();
	ui_.portCombo->setCurrentText(portText);
	if (baudOrZero > 0) {
		ensureComboHasValue<QString>(ui_.baudCombo, QString::number(baudOrZero));
	}
	if (!fwKey.isEmpty()) {
		const int fwIdx = ui_.firmwareCombo->findData(fwKey);
		if (fwIdx >= 0) {
			ui_.firmwareCombo->setCurrentIndex(fwIdx);
		}
	}
	if (applyFirmwareToController_) {
		applyFirmwareToController_();
	}
	setUiEnabled();
	setStatus(QStringLiteral("Detected %1 on %2").arg(grblDetectPrettyNameFromKey(fwKey)).arg(portText));
}

void GrblAutoDetector::finishNotFound() {
	running_ = false;
	cleanupAttempt();
	setUiEnabled();
	setStatus(QStringLiteral("No device detected"));
}

void GrblAutoDetector::updateLanProgressStatus() {
	if (!ui_.statusLabel) {
		return;
	}
	if (lanPairs_.isEmpty()) {
		return;
	}
	const int total = lanPairs_.size();
	const int done = std::clamp(lanPairIndex_ - int(activeLan_.size()), 0, total);
	ui_.statusLabel->setText(QStringLiteral("LAN: scanning %1/%2 (active %3)")
		.arg(done)
		.arg(total)
		.arg(activeLan_.size()));
}

void GrblAutoDetector::buildLanPairs() {
	lanPairs_.clear();
	lanPairIndex_ = 0;
	if (lanHosts_.isEmpty() || lanPorts_.isEmpty()) {
		return;
	}
	const qint64 hostCount = lanHosts_.size();
	const qint64 portCount = lanPorts_.size();
	const qint64 want = std::min<qint64>(lanMaxPairs_, hostCount * portCount);
	lanPairs_.reserve(int(std::clamp<qint64>(want, 0, 200000)));
	for (const QString &h : lanHosts_) {
		const QString host = h.trimmed();
		if (host.isEmpty()) {
			continue;
		}
		for (int p : lanPorts_) {
			if (p <= 0 || p > 65535) {
				continue;
			}
			lanPairs_.push_back(qMakePair(host, p));
			if (lanPairs_.size() >= lanMaxPairs_) {
				return;
			}
		}
	}
}

void GrblAutoDetector::startLanParallelScan() {
	buildLanPairs();
	if (lanPairs_.isEmpty()) {
		finishNotFound();
		return;
	}
	updateLanProgressStatus();
	fillLanConcurrency();
}

void GrblAutoDetector::dropActiveAttempt(ActiveLanAttempt *a) {
	if (!a) return;
	for (int i = 0; i < activeLan_.size(); ++i) {
		if (activeLan_[i] == a) {
			activeLan_.remove(i);
			break;
		}
	}
	if (a->timer) {
		a->timer->stop();
		threadSafeDeleteLater(a->timer);
	}
	if (a->sock) {
		a->sock->abort();
		threadSafeDeleteLater(a->sock);
	}
	delete a;
}

void GrblAutoDetector::fillLanConcurrency() {
	if (stopRequested_ || !running_ || found_) {
		return;
	}
	while (activeLan_.size() < lanConcurrency_ && lanPairIndex_ < lanPairs_.size()) {
		const auto pair = lanPairs_[lanPairIndex_++];
		const QString host = pair.first;
		const int port = pair.second;

		auto *a = new ActiveLanAttempt();
		a->host = host;
		a->port = port;
		a->sock = new QTcpSocket(this);
		a->timer = new QTimer(this);
		a->timer->setSingleShot(true);
		activeLan_.push_back(a);

		QObject::connect(a->timer, &QTimer::timeout, this, [this, a] {
			if (stopRequested_ || !running_ || found_) {
				return;
			}
			if (settingsPhase_ && a == settingsLanAttempt_) {
				// Stage 2 timeout: parse $$ data and finish
				parsedSettings_ = laserapp::parseGrblSettings(QString::fromUtf8(settingsRx_));
				settingsLanAttempt_ = nullptr;
				finishSuccess(pendingPortText_, pendingFwKey_, pendingBaud_);
				return;
			}
			dropActiveAttempt(a);
			if (activeLan_.isEmpty() && lanPairIndex_ >= lanPairs_.size()) {
				finishNotFound();
				return;
			}
			updateLanProgressStatus();
			fillLanConcurrency();
		});

		QObject::connect(a->sock, &QTcpSocket::connected, this, [this, a] {
			if (stopRequested_ || !running_ || found_) {
				return;
			}
			if (!a || !a->sock) {
				return;
			}
			// Probe quickly after connect.
			a->sock->write("\n$I\n?\nM115\n");
			a->sock->flush();
			if (a->timer) {
				a->timer->start(lanPostConnectProbeTimeoutMs_);
			}
		});

		QObject::connect(a->sock, &QTcpSocket::readyRead, this, [this, a] {
			if (stopRequested_ || !running_ || found_) {
				return;
			}
			if (!a || !a->sock) {
				return;
			}
			if (a == settingsLanAttempt_) {
				// Stage 2: accumulate $$ response
				settingsRx_.append(a->sock->readAll());
				return;
			}
			a->rx.append(a->sock->readAll());
			const QString fw = grblDetectFirmwareKeyFromResponse(a->rx);
			if (!fw.isEmpty()) {
				// Firmware identified — enter stage 2: probe $$ settings
				settingsPhase_ = true;
				settingsRx_.clear();
				settingsLanAttempt_ = a;
				pendingFwKey_ = fw;
				pendingPortText_ = QStringLiteral("%1:%2").arg(a->host).arg(a->port);
				pendingBaud_ = 0;
				a->sock->write("$$\n");
				a->sock->flush();
				if (a->timer) {
					a->timer->stop();
					a->timer->start(500);
				}
			}
		});

		QObject::connect(a->sock, &QTcpSocket::errorOccurred, this, [this, a](QAbstractSocket::SocketError) {
			if (stopRequested_ || !running_ || found_) {
				return;
			}
			dropActiveAttempt(a);
			if (activeLan_.isEmpty() && lanPairIndex_ >= lanPairs_.size()) {
				finishNotFound();
				return;
			}
			updateLanProgressStatus();
			fillLanConcurrency();
		});

		a->sock->connectToHost(host, static_cast<quint16>(port));
		// Start connect timeout.
		a->timer->start(lanConnectTimeoutMs_);
	}
	updateLanProgressStatus();
	if (activeLan_.isEmpty() && lanPairIndex_ >= lanPairs_.size()) {
		finishNotFound();
	}
}

void GrblAutoDetector::startNextSerialAttempt() {
	if (stopRequested_) {
		stop();
		return;
	}
	cleanupAttempt();

#if !defined(LASERAPP_USE_QT_SERIALPORT)
	setStatus(QStringLiteral("Serial scan unavailable (Qt SerialPort disabled). Scanning LAN..."));
	startLanScan();
	return;
#else
	if (serialPorts_.isEmpty()) {
		setStatus(QStringLiteral("No serial ports detected. Scanning LAN..."));
		startLanScan();
		return;
	}
	while (serialPortIndex_ < serialPorts_.size()) {
		const QString portName = serialPorts_[serialPortIndex_].trimmed();
		if (portName.isEmpty()) {
			serialPortIndex_++;
			serialBaudIndex_ = 0;
			continue;
		}
		if (serialBaudIndex_ >= serialBauds_.size()) {
			serialPortIndex_++;
			serialBaudIndex_ = 0;
			continue;
		}
		const int baud = serialBauds_[serialBaudIndex_++];
		setStatus(QStringLiteral("Serial: %1 @ %2...").arg(portName).arg(baud));

		auto *sp = new QSerialPort(this);
		attemptDevice_ = sp;
		sp->setPortName(portName);
		sp->setBaudRate(baud);
		sp->setDataBits(QSerialPort::Data8);
		sp->setParity(QSerialPort::NoParity);
		sp->setStopBits(QSerialPort::OneStop);
		sp->setFlowControl(QSerialPort::NoFlowControl);
		if (ui_.assertDtrCheck) {
			sp->setDataTerminalReady(ui_.assertDtrCheck->isChecked());
			sp->setRequestToSend(ui_.assertDtrCheck->isChecked());
		}
		if (!sp->open(QIODevice::ReadWrite)) {
			cleanupAttempt();
			continue;
		}
		QObject::connect(sp, &QIODevice::readyRead, this, [this, sp, portName, baud] {
			if (attemptDevice_ != sp) {
				return;
			}
			if (settingsPhase_) {
				// Stage 2: accumulate $$ response
				settingsRx_.append(sp->readAll());
				return;
			}
			rx_.append(sp->readAll());
			const QString fw = grblDetectFirmwareKeyFromResponse(rx_);
			if (!fw.isEmpty()) {
				// Firmware identified — enter stage 2: probe $$ settings
				settingsPhase_ = true;
				settingsRx_.clear();
				pendingFwKey_ = fw;
				pendingPortText_ = portName;
				pendingBaud_ = baud;
				sp->write("$$\n");
				sp->flush();
				if (attemptTimer_) {
					attemptTimer_->stop();
					attemptTimer_->start(500);
				}
			}
		});
		// Kick the controller to print identification (GRBL + Marlin).
		sp->write("\r\n$I\n?\nM115\n");
		sp->flush();

		attemptTimer_ = new QTimer(this);
		attemptTimer_->setSingleShot(true);
		QObject::connect(attemptTimer_, &QTimer::timeout, this, [this] {
			if (settingsPhase_) {
				// Stage 2 timeout: parse whatever $$ data we got and finish
				parsedSettings_ = laserapp::parseGrblSettings(QString::fromUtf8(settingsRx_));
				finishSuccess(pendingPortText_, pendingFwKey_, pendingBaud_);
				return;
			}
			// Stage 1 timeout: no firmware detected, move to next baud/port.
			startNextSerialAttempt();
		});
		attemptTimer_->start(450);
		return;
	}
	// Serial scan exhausted.
	setStatus(QStringLiteral("Serial scan done. Scanning LAN..."));
	startLanScan();
#endif
}

void GrblAutoDetector::startLanScan() {
	if (stopRequested_) {
		stop();
		return;
	}
	cleanupAttempt();
	lanStage_ = LanStage::Resolving;
	lanHosts_.clear();
	lanHostIndex_ = 0;
	lanPortIndex_ = 0;
	lanResolveNames_ = {
		QStringLiteral("fluidnc.local"),
		QStringLiteral("grbl.local"),
		QStringLiteral("esp32.local"),
		QStringLiteral("cnc.local"),
		QStringLiteral("laser.local"),
		QStringLiteral("esp3d.local"),
		QStringLiteral("mks.local"),
		QStringLiteral("wifilaser.local"),
	};
	// Allow advanced override without adding UI.
	QSettings s("AxisGlam", "AxisGlam");
	const QString savedHost = s.value("machine/xtoolWifiHost", QString()).toString().trimmed();
	if (!savedHost.isEmpty() && !lanHosts_.contains(savedHost)) {
		lanHosts_ << savedHost;
	}
	const QString namesCsv = s.value("grbl/detectHostnames", QString()).toString().trimmed();
	if (!namesCsv.isEmpty()) {
		const QStringList parsed = grblParseCsvStrings(namesCsv);
		if (!parsed.isEmpty()) {
			lanResolveNames_ = parsed;
		}
	}
	lanResolveIndex_ = 0;
	resolveNextLanName();
}

void GrblAutoDetector::resolveNextLanName() {
	if (stopRequested_ || !running_) {
		return;
	}
	if (lanStage_ != LanStage::Resolving) {
		return;
	}
	if (lanResolveIndex_ >= lanResolveNames_.size()) {
		beginLanSubnetScan();
		return;
	}
	const QString name = lanResolveNames_[lanResolveIndex_++];
	setStatus(QStringLiteral("LAN: resolving %1...").arg(name));
	QHostInfo::lookupHost(name, this, [this](const QHostInfo &info) {
		if (stopRequested_ || !running_) {
			return;
		}
		if (lanStage_ != LanStage::Resolving) {
			return;
		}
		if (info.error() == QHostInfo::NoError) {
			for (const QHostAddress &addr : info.addresses()) {
				if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
					const QString ip = addr.toString();
					if (!lanHosts_.contains(ip)) {
						lanHosts_ << ip;
					}
					break;
				}
			}
		}
		resolveNextLanName();
	});
}

void GrblAutoDetector::beginLanSubnetScan() {
	if (stopRequested_ || !running_) {
		return;
	}
	lanStage_ = LanStage::Scanning;
	QStringList ifaceHosts;
	QString ifaceDesc;
	if (grblDetectLanHostsFromInterfaces(&ifaceHosts, &ifaceDesc, 1024)) {
		if (!ifaceDesc.isEmpty()) {
			setStatus(QStringLiteral("LAN: building scan list (%1)...").arg(ifaceDesc));
		}
		for (const QString &ip : ifaceHosts) {
			if (!lanHosts_.contains(ip)) {
				lanHosts_ << ip;
			}
		}
	}
	if (lanHosts_.isEmpty()) {
		finishNotFound();
		return;
	}
	startLanParallelScan();
}

void GrblAutoDetector::startNextLanAttempt() {}
