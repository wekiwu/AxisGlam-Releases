// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "discovered_machines_compartment.h"
#include "profiles_manager.h"
#include "ruida_protocol.h"
#include "thread_safe_delete.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#if !defined(__ANDROID__) && defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPortInfo>
#endif
#if !defined(LASERAPP_WASM_BUILD)
#include <QNetworkInterface>
#endif
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QSettings>
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
#include <QProcess>
#endif
#include <QRegularExpression>
#include <QVector>
#include <QFile>
#include <algorithm>
#include <memory>

DiscoveredMachinesCompartment::DiscoveredMachinesCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	setCompartmentStyle(QString(), QColor(255, 152, 0),
#ifdef Q_OS_ANDROID
		220, 0  // Narrower on Android
#else
		290, 0
#endif
	);
	createContent();
}

DiscoveredMachinesCompartment::~DiscoveredMachinesCompartment() {
}

void DiscoveredMachinesCompartment::createContent() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;
#ifdef Q_OS_ANDROID
	mainLayout->setContentsMargins(4, 1, 4, 3);
	mainLayout->setSpacing(1);
#else
	mainLayout->setContentsMargins(6, 4, 6, 6);
	mainLayout->setSpacing(4);
#endif

	setupDiscoveredSection();
}

void DiscoveredMachinesCompartment::setupDiscoveredSection() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	// Header with count and explicit close control.
	{
		auto *headerRow = new QHBoxLayout();
		headerRow->setContentsMargins(0, 0, 0, 0);
#ifdef Q_OS_ANDROID
		headerRow->setSpacing(0);
#else
		headerRow->setSpacing(6);
#endif
	discoveredHeader_ = new QLabel("Discovered (0)");
	discoveredHeader_->setStyleSheet(
	#ifdef Q_OS_ANDROID
		"color: rgba(255,152,0,0.95); font-weight: 700; font-size: 8pt;"
	#else
		"color: rgba(255,152,0,0.95); font-weight: 700; font-size: 9pt;"
	#endif
	);
	discoveredHeader_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		headerRow->addWidget(discoveredHeader_, 1);

		auto *closeBtn = new QPushButton("X");
		closeBtn->setCursor(Qt::PointingHandCursor);
		closeBtn->setFocusPolicy(Qt::NoFocus);
		closeBtn->setToolTip(QStringLiteral("Close"));
#ifdef Q_OS_ANDROID
		closeBtn->setFixedSize(22, 22);
		closeBtn->setStyleSheet(
			"QPushButton { background: rgba(255,60,60,0.15); color: rgba(255,100,100,0.9);"
			" border: 1px solid rgba(255,60,60,0.3); border-radius: 11px; font-size: 12px; font-weight: bold; padding: 0; }"
			"QPushButton:pressed { background: rgba(255,60,60,0.35); }"
		);
#else
		closeBtn->setFixedSize(20, 20);
		closeBtn->setStyleSheet(
			"QPushButton { background: rgba(255,60,60,0.12); color: rgba(255,120,120,0.92);"
			" border: 1px solid rgba(255,60,60,0.22); border-radius: 10px; font-size: 10px; font-weight: 700; padding: 0; }"
			"QPushButton:hover { background: rgba(255,60,60,0.2); border-color: rgba(255,90,90,0.38); }"
			"QPushButton:pressed { background: rgba(255,60,60,0.3); }"
		);
#endif
		connect(closeBtn, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::closeRequested);
		headerRow->addWidget(closeBtn, 0, Qt::AlignVCenter);
		mainLayout->addLayout(headerRow);
	}

	// Scan button
	scanBtn_ = new QPushButton("Scan for Devices");
#ifdef Q_OS_ANDROID
	scanBtn_->setMinimumHeight(22);
#else
	scanBtn_->setMinimumHeight(26);
#endif
	scanBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(255,152,0,0.15); color: rgba(255,165,0,0.95); "
		"border: 1px solid rgba(255,152,0,0.3); border-radius: 4px; font-weight: 600; "
		"padding: 2px 6px; }"
		"QPushButton:hover { background-color: rgba(255,152,0,0.25); border-color: rgba(255,152,0,0.5); }"
		"QPushButton:pressed { background-color: rgba(255,152,0,0.35); }"
	);
	connect(scanBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onScanAgain);
	mainLayout->addWidget(scanBtn_);

	// Manual IP entry row
	{
		auto *ipRow = new QHBoxLayout();
		ipRow->setContentsMargins(0, 0, 0, 0);
		ipRow->setSpacing(2);
		manualIpEdit_ = new QLineEdit();
		manualIpEdit_->setPlaceholderText("IP address (e.g. 192.168.0.80)");
		// Pre-fill with saved xTool host
		{
			QSettings s("AxisGlam", "AxisGlam");
			const QString savedHost = s.value("machine/xtoolWifiHost", "").toString();
			const int savedPort = s.value("machine/xtoolWifiPort", 8080).toInt();
			if (!savedHost.isEmpty()) {
				if (savedPort != 8080)
					manualIpEdit_->setText(QString("%1:%2").arg(savedHost).arg(savedPort));
				else
					manualIpEdit_->setText(savedHost);
			}
		}
		manualIpEdit_->setMinimumHeight(24);
		manualIpEdit_->setStyleSheet(
			"QLineEdit { background-color: rgba(0,0,0,0.25); color: rgba(200,200,210,0.9); "
			"border: 1px solid rgba(255,152,0,0.2); border-radius: 3px; padding: 1px 4px; font-size: 8pt; }"
			"QLineEdit:focus { border-color: rgba(255,152,0,0.5); }"
		);
		ipRow->addWidget(manualIpEdit_, 1);

		manualIpBtn_ = new QPushButton("→");
		manualIpBtn_->setFixedSize(24, 24);
		manualIpBtn_->setStyleSheet(
			"QPushButton { background: rgba(255,152,0,0.2); color: rgba(255,165,0,0.95); "
			"border: 1px solid rgba(255,152,0,0.3); border-radius: 3px; font-weight: bold; font-size: 11px; padding: 0; }"
			"QPushButton:pressed { background: rgba(255,152,0,0.4); }"
		);
		connect(manualIpBtn_, &QPushButton::clicked, this, [this]() {
			QString ip = manualIpEdit_->text().trimmed();
			if (ip.isEmpty()) return;
			// Support "host:port" format
			int port = networkScanXtoolPort_;
			if (ip.contains(':')) {
				const int colonIdx = ip.lastIndexOf(':');
				bool ok = false;
				const int p = ip.mid(colonIdx + 1).toInt(&ok);
				if (ok && p > 0 && p < 65536) {
					port = p;
					ip = ip.left(colonIdx);
				}
			}
#ifdef QT_DEBUG
			qDebug() << "[AutoDiscovery] Manual probe:" << ip << "port" << port;
#endif
			networkScanXtoolPort_ = std::clamp(port, 1, 65535);
			// Save as default for next time
			QSettings s("AxisGlam", "AxisGlam");
			s.setValue("machine/xtoolWifiHost", ip);
			s.setValue("machine/xtoolWifiPort", port);
			probeNetworkHost(ip);
		});
		connect(manualIpEdit_, &QLineEdit::returnPressed, manualIpBtn_, &QPushButton::click);
		ipRow->addWidget(manualIpBtn_);
		mainLayout->addLayout(ipRow);
	}

	// List widget
	discoveredList_ = new QListWidget();
	discoveredList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	discoveredList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	discoveredList_->setStyleSheet(
		"QListWidget { background-color: rgba(0,0,0,0.25); color: rgba(200,200,210,0.9); "
		"border: 1px solid rgba(255,152,0,0.15); border-radius: 4px; padding: 1px; "
		"selection-background-color: rgba(255,152,0,0.3); selection-color: rgba(255,255,255,0.95); "
#ifdef Q_OS_ANDROID
		"font-size: 7pt; "
#else
		"font-size: 8pt; "
#endif
		"}"
		"QListWidget::item { padding: 2px 4px; border-radius: 3px; margin: 0px; }"
		"QListWidget::item:hover { background-color: rgba(255,152,0,0.15); }"
	);
	connect(discoveredList_, &QListWidget::itemSelectionChanged, this, [this]() {
		auto items = discoveredList_->selectedItems();
		onDiscoveredSelected(items.isEmpty() ? nullptr : items.first());
	});
	mainLayout->addWidget(discoveredList_);

	// Empty state helper
	emptyStateLabel_ = new QLabel("No machines found. Make sure your machine is on.");
	emptyStateLabel_->setStyleSheet(
		"QLabel { color: rgba(150,160,170,0.85); font-size: 8pt; padding: 1px 2px; }"
	);
	emptyStateLabel_->setWordWrap(true);
	emptyStateLabel_->setVisible(false);
	mainLayout->addWidget(emptyStateLabel_);

	updateListHeight();

	confirmOnBtn_ = new QPushButton("My machine is on");
	confirmOnBtn_->setMinimumHeight(22);
	confirmOnBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(66,165,245,0.12); color: #42A5F5; "
		"border: 1px solid rgba(66,165,245,0.25); border-radius: 4px; font-size: 8pt; "
		"font-weight: 600; padding: 2px 6px; }"
		"QPushButton:hover { background-color: rgba(66,165,245,0.22); border-color: #42A5F5; }"
	);
	confirmOnBtn_->setVisible(false);
	connect(confirmOnBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onConfirmMachineOn);
	mainLayout->addWidget(confirmOnBtn_);

	manualCreateBtn_ = new QPushButton("Create manually");
	manualCreateBtn_->setMinimumHeight(22);
	manualCreateBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(102,187,106,0.12); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.25); border-radius: 4px; font-size: 8pt; "
		"font-weight: 600; padding: 2px 6px; }"
		"QPushButton:hover { background-color: rgba(102,187,106,0.22); border-color: #66BB6A; }"
	);
	manualCreateBtn_->setVisible(false);
	connect(manualCreateBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onManualCreate);
	mainLayout->addWidget(manualCreateBtn_);

	// Progress bar
	scanProgress_ = new QProgressBar();
	scanProgress_->setMinimumHeight(4);
	scanProgress_->setMaximumHeight(4);
	scanProgress_->setTextVisible(false);
	scanProgress_->setStyleSheet(
		"QProgressBar { background-color: rgba(0,0,0,0.3); border: none; border-radius: 2px; }"
		"QProgressBar::chunk { background-color: rgba(255,152,0,0.7); border-radius: 2px; }"
	);
	scanProgress_->setValue(0);
	scanProgress_->setVisible(false);
	mainLayout->addWidget(scanProgress_);

	mainLayout->addSpacing(1);

	// Action buttons
	auto *actionLayout = new QHBoxLayout();
	actionLayout->setSpacing(2);

	addBtn_ = new QPushButton("Add to Library");
	addBtn_->setEnabled(false);
	addBtn_->setMinimumHeight(22);
	addBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(102,187,106,0.15); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.3); border-radius: 4px; font-size: 8pt; "
		"font-weight: 600; padding: 2px 6px; }"
		"QPushButton:hover:enabled { background-color: rgba(102,187,106,0.25); border-color: #66BB6A; }"
		"QPushButton:pressed { background-color: rgba(102,187,106,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(addBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onAddMachine);

	configBtn_ = new QPushButton("Edit Settings");
	configBtn_->setEnabled(false);
	configBtn_->setMinimumHeight(22);
	configBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(66,165,245,0.15); color: #42A5F5; "
		"border: 1px solid rgba(66,165,245,0.3); border-radius: 4px; font-size: 8pt; "
		"font-weight: 600; padding: 2px 6px; }"
		"QPushButton:hover:enabled { background-color: rgba(66,165,245,0.25); border-color: #42A5F5; }"
		"QPushButton:pressed { background-color: rgba(66,165,245,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(configBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onConfigureMachine);

	ignoreBtn_ = new QPushButton("X Ignore");
	ignoreBtn_->setEnabled(false);
	ignoreBtn_->setMinimumHeight(22);
	ignoreBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(255,179,0,0.15); color: #FFB300; "
		"border: 1px solid rgba(255,179,0,0.3); border-radius: 4px; font-size: 8pt; "
		"font-weight: 600; padding: 2px 6px; }"
		"QPushButton:hover:enabled { background-color: rgba(255,179,0,0.25); border-color: #FFB300; }"
		"QPushButton:pressed { background-color: rgba(255,179,0,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(ignoreBtn_, &QPushButton::clicked, this, &DiscoveredMachinesCompartment::onIgnoreMachine);

	actionLayout->addWidget(addBtn_);
	actionLayout->addWidget(configBtn_);
	actionLayout->addWidget(ignoreBtn_);
	actionLayout->addStretch();
	mainLayout->addLayout(actionLayout);

	updateEmptyState();
}

QString DiscoveredMachinesCompartment::getSignalBars(int confidence) {
	if (confidence >= 80) {
		return "▮▮▮ Excellent";
	} else if (confidence >= 50) {
		return "▮▮░ Good";
	} else {
		return "▮░░ Uncertain";
	}
}

void DiscoveredMachinesCompartment::updateEmptyState() {
	const bool hasItems = (discoveredList_ && discoveredList_->count() > 0);
	const bool scanning = (scanProgress_ && scanProgress_->isVisible());
	const bool showEmpty = !hasItems && !scanning;

	if (emptyStateLabel_) {
		if (showEmpty && !manualCreatePrompted_) {
			emptyStateLabel_->setText("No machines found. Make sure your machine is on.");
		} else if (showEmpty && manualCreatePrompted_) {
			emptyStateLabel_->setText("If it is on but not found, create it manually.");
		}
		emptyStateLabel_->setVisible(showEmpty);
	}
	if (confirmOnBtn_) {
		confirmOnBtn_->setVisible(showEmpty && !manualCreatePrompted_);
	}
	if (manualCreateBtn_) {
		manualCreateBtn_->setVisible(showEmpty && manualCreatePrompted_);
	}

	if (addBtn_) addBtn_->setVisible(hasItems);
	if (configBtn_) configBtn_->setVisible(hasItems);
	if (ignoreBtn_) ignoreBtn_->setVisible(hasItems);
}

void DiscoveredMachinesCompartment::updateListHeight() {
	if (!discoveredList_) return;
	
	int itemCount = discoveredList_->count();
	if (itemCount == 0) {
#ifdef Q_OS_ANDROID
		discoveredList_->setVisible(false); // Hide empty list on Android to save space
#else
		discoveredList_->setFixedHeight(60); // Minimum size for empty state
#endif
		return;
	}
	
#ifdef Q_OS_ANDROID
	discoveredList_->setVisible(true);
#endif
	// Calculate height for items (70px per item for two-line entries with comfortable spacing)
	const int itemHeight = 70;
	const int maxVisibleItems = 6;
	const int padding = 16; // Account for list padding and borders
	
	int visibleItems = qMin(itemCount, maxVisibleItems);
	int calculatedHeight = (visibleItems * itemHeight) + padding;
	
	discoveredList_->setFixedHeight(calculatedHeight);
	
	// Force layout update for the compartment
	updateGeometry();
	adjustSize();
}

void DiscoveredMachinesCompartment::addDiscoveredMachine(const DiscoveredMachine &machine) {
	if (ignoredDiscovered_.contains(machine.id)) return;

	// Check for duplicates
	for (const auto &existing : discovered_) {
		if (existing.id == machine.id) return;
	}

	discovered_.append(machine);
	
	auto *item = new QListWidgetItem(discoveredList_);
	item->setData(Qt::UserRole, machine.id);
	
	// Compact single-line on Android, two-line on desktop
#ifdef Q_OS_ANDROID
	QString displayText = QString("%1 \u2022 %2")
		.arg(machine.displayName, machine.details);
#else
	QString displayText = QString("%1\n%2")
		.arg(machine.displayName, machine.details);
#endif
	
	item->setText(displayText);
	discoveredList_->addItem(item);
	
	discoveredHeader_->setText(QString("Discovered (%1)").arg(discovered_.size()));
	updateListHeight();
	updateEmptyState();
}

void DiscoveredMachinesCompartment::onScanAgain() {
	discovered_.clear();
	discoveredList_->clear();
	ignoredDiscovered_.clear();
	discoveredHeader_->setText("Discovered (0)");
	manualCreatePrompted_ = false;
	
	updateListHeight();
	scanProgress_->setVisible(true);
	scanProgress_->setValue(10);
	updateEmptyState();
#ifdef Q_OS_ANDROID
	// Delay adjustSize so Qt layout processes visibility changes first
	QTimer::singleShot(50, this, [this]() {
		if (layout()) layout()->invalidate();
		adjustSize();
	});
#endif
	
	// Serial port discovery in background thread (desktop only)
#if !defined(__ANDROID__) && defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
	auto *portWatcher = new QFutureWatcher<QList<QSerialPortInfo>>(this);
	connect(portWatcher, &QFutureWatcher<QList<QSerialPortInfo>>::finished, this,
		[this, portWatcher]() {
		const auto ports = portWatcher->result();
		portWatcher->deleteLater();
		for (const auto &port : ports) {
			DiscoveredMachine dm;
			dm.id = port.portName();
			dm.displayName = QString("%1 on %2").arg(port.description(), port.portName());
			dm.machineType = "grbl_laser";
			dm.connectionStr = port.portName();
			dm.details = QString("Vendor: %1").arg(port.manufacturer());
			dm.confidence = port.hasVendorIdentifier() ? 75 : 40;
			addDiscoveredMachine(dm);
		}
		scanProgress_->setValue(30);
		startNetworkScan();
	});
	portWatcher->setFuture(QtConcurrent::run([]() {
		return QSerialPortInfo::availablePorts();
	}));
#else
	// Android: no serial enumeration, go straight to network scan.
	scanProgress_->setValue(30);
	startNetworkScan();
#endif
}

void DiscoveredMachinesCompartment::startNetworkScan() {
	if (!networkScanNam_) {
		networkScanNam_ = new QNetworkAccessManager(this);
	}

	// Set 10-second timeout for auto-discovery scan
	if (!networkScanTimeoutTimer_) {
		networkScanTimeoutTimer_ = new QTimer(this);
		connect(networkScanTimeoutTimer_, &QTimer::timeout, this, [this]() {
#ifdef QT_DEBUG
			qDebug() << "[AutoDiscovery] 10-second timeout reached, finishing scan";
#endif
			finishNetworkScan();
		});
	}
	networkScanTimeoutTimer_->start(
#ifdef Q_OS_ANDROID
		15000  // 15 seconds on Android (full subnet sweep possible)
#else
		10000  // 10 seconds
#endif
	);

	networkScanQueue_.clear();
	networkScanInFlight_ = 0;
	networkScanCompleted_ = 0;
	networkScanTotal_ = 0;
	++networkScanToken_;
	networkScanFallbackPending_ = false;

	QSettings s("AxisGlam", "AxisGlam");
	const int savedPort = s.value("machine/xtoolWifiPort", networkScanXtoolPort_).toInt();
	networkScanXtoolPort_ = std::clamp(savedPort, 1, 65535);
	networkScanProbesPerHost_ = 15;  // HTTP /status+/progress on 3 ports (6) + TCP(5) + Modbus + Ruida + margin

	// Immediately probe the saved/default xTool IP before the full scan
	const QString savedHost = s.value("machine/xtoolWifiHost", "192.168.0.80").toString();
	if (!savedHost.isEmpty()) {
#ifdef QT_DEBUG
		qDebug() << "[AutoDiscovery] Priority probe: saved xTool host" << savedHost << "port" << networkScanXtoolPort_;
#endif
		probeNetworkHost(savedHost);
	}

	QSet<QString> localIps;
	QSet<QString> seenHosts;
	// Mark saved host as already probed
	if (!savedHost.isEmpty()) {
		seenHosts.insert(savedHost);
	}
#if !defined(LASERAPP_WASM_BUILD)
	const auto interfaces = QNetworkInterface::allInterfaces();
	for (const auto &iface : interfaces) {
		if (!(iface.flags() & QNetworkInterface::IsUp)) continue;
		if (iface.flags() & QNetworkInterface::IsLoopBack) continue;
		const auto entries = iface.addressEntries();
		for (const auto &entry : entries) {
			if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
			const QString ipStr = entry.ip().toString();
			if (!ipStr.startsWith("169.254.")) {
				localIps.insert(ipStr);
			}
		}
	}
#endif

	auto enqueueHost = [this, &seenHosts, &localIps](const QString &hostStr) {
		if (hostStr.startsWith("169.254.")) return;
		if (localIps.contains(hostStr)) return;
		if (seenHosts.contains(hostStr)) return;
		seenHosts.insert(hostStr);
		networkScanQueue_.enqueue(hostStr);
	};

	// Fast path: use ARP cache only (known hosts on the network)
	{
		QSet<QString> arpHosts;

#ifdef Q_OS_ANDROID
		// Android: /proc/net/arp is more reliable than the arp binary
		QFile arpFile("/proc/net/arp");
		if (arpFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QRegularExpression ipRe("(\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}\\.\\d{1,3})");
			bool firstLine = true;
			while (!arpFile.atEnd()) {
				const QString line = QString::fromUtf8(arpFile.readLine()).trimmed();
				if (firstLine) { firstLine = false; continue; }
				auto m = ipRe.match(line);
				if (m.hasMatch()) {
					arpHosts.insert(m.captured(0));
				}
			}
			arpFile.close();
		}
		// Also try ip neigh as fallback
		if (arpHosts.isEmpty()) {
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
			QProcess proc;
			proc.start("/system/bin/ip", {"neigh"});
			if (proc.waitForFinished(500)) {
				const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());
				QRegularExpression ipRe("(\\d{1,3}\\.){3}\\d{1,3}");
				auto it = ipRe.globalMatch(out);
				while (it.hasNext()) {
					arpHosts.insert(it.next().captured(0));
				}
			}
#endif
		}
#else
		#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
		{
			QProcess proc;
#if defined(Q_OS_WIN)
			proc.start("arp", {"-a"});
#else
			proc.start("/bin/sh", {"-c", "arp -an 2>/dev/null || ip neigh 2>/dev/null"});
#endif
			if (proc.waitForFinished(400)) {
				const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());
				QRegularExpression ipRe("(\\d{1,3}\\.){3}\\d{1,3}");
				auto it = ipRe.globalMatch(out);
				while (it.hasNext()) {
					arpHosts.insert(it.next().captured(0));
				}
			}
		}
		#endif
#endif

#ifdef QT_DEBUG
		qDebug() << "[AutoDiscovery] ARP cache found" << arpHosts.size() << "hosts:" << arpHosts;
#endif
		for (const QString &h : arpHosts) {
			enqueueHost(h);
		}
	}

#ifdef QT_DEBUG
	qDebug() << "[AutoDiscovery] Hosts queued after ARP:" << networkScanQueue_.size();
#endif

	// SSDP / UPnP discovery: ask the network what devices are present
	// Send M-SEARCH multicast — all UPnP devices respond with their IPs
	{
		QUdpSocket *ssdpSock = new QUdpSocket(this);
		if (ssdpSock->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress)) {
			const QByteArray msearch =
				"M-SEARCH * HTTP/1.1\r\n"
				"HOST: 239.255.255.250:1900\r\n"
				"MAN: \"ssdp:discover\"\r\n"
				"MX: 2\r\n"
				"ST: ssdp:all\r\n"
				"\r\n";
			ssdpSock->writeDatagram(msearch, QHostAddress("239.255.255.250"), 1900);

			// Collect responses for 2 seconds, extract IPs, enqueue for probing
			const int ssdpToken = networkScanToken_;
			connect(ssdpSock, &QUdpSocket::readyRead, this, [this, ssdpSock, ssdpToken]() {
				if (ssdpToken != networkScanToken_) return;
				while (ssdpSock->hasPendingDatagrams()) {
					QNetworkDatagram dg = ssdpSock->receiveDatagram();
					const QString senderIp = dg.senderAddress().toString();
					if (senderIp.isEmpty() || senderIp.startsWith("169.254.")) continue;
					// Check if this host is already known
					bool alreadyQueued = false;
					for (const auto &dm : discovered_) {
						if (dm.connectionStr.startsWith(senderIp)) { alreadyQueued = true; break; }
					}
					if (!alreadyQueued) {
	#ifdef QT_DEBUG
					qDebug() << "[AutoDiscovery] SSDP found device at" << senderIp;
#endif
						// Probe this host directly
						probeNetworkHost(senderIp);
					}
				}
			});

			// Close SSDP socket after 2.5 seconds
			QTimer::singleShot(2500, ssdpSock, [ssdpSock]() {
				ssdpSock->close();
				ssdpSock->deleteLater();
			});
		} else {
			ssdpSock->deleteLater();
		}
	}

	// Also probe common default IPs for laser controllers
	for (const QString &localIp : localIps) {
		const int lastDot = localIp.lastIndexOf('.');
		if (lastDot < 0) continue;
		const QString base = localIp.left(lastDot + 1);
#ifdef Q_OS_ANDROID
		// On Android, ARP cache may be empty — scan a wider range
		if (networkScanQueue_.isEmpty()) {
			// Full /24 sweep when we have no ARP hosts at all
			for (int suffix = 1; suffix <= 254; ++suffix) {
				enqueueHost(base + QString::number(suffix));
			}
		} else {
			// ARP found some hosts, just add common laser controller IPs
			for (int suffix : {1, 2, 50, 100, 150, 200, 250, 254}) {
				enqueueHost(base + QString::number(suffix));
			}
		}
#else
		for (int suffix : {1, 100, 200, 254}) {
			enqueueHost(base + QString::number(suffix));
		}
#endif
	}

	networkScanTotal_ = networkScanQueue_.size() * networkScanProbesPerHost_;
#ifdef QT_DEBUG
	qDebug() << "[AutoDiscovery] Total hosts to probe:" << networkScanQueue_.size()
			 << "total probes:" << networkScanTotal_;
#endif
	if (networkScanTotal_ == 0) {
		qDebug() << "[AutoDiscovery] No hosts to probe, finishing immediately";
		finishNetworkScan();
		return;
	}

	pumpNetworkScan();
}

void DiscoveredMachinesCompartment::pumpNetworkScan() {
	while (!networkScanQueue_.isEmpty()) {
		if (networkScanInFlight_ + networkScanProbesPerHost_ > networkScanConcurrency_) {
			break;
		}
		const QString host = networkScanQueue_.dequeue();
		probeNetworkHost(host);
	}

	if (networkScanQueue_.isEmpty() && networkScanInFlight_ == 0) {
		finishNetworkScan();
	}
}

void DiscoveredMachinesCompartment::probeNetworkHost(const QString &host) {
	const int token = networkScanToken_;

	auto finishProbe = [this]() {
		--networkScanInFlight_;
		++networkScanCompleted_;
		if (networkScanTotal_ > 0) {
			const int pct = 30 + (networkScanCompleted_ * 60) / networkScanTotal_;
			scanProgress_->setValue(std::min(90, pct));
		}
		pumpNetworkScan();
	};

	// Generic HTTP probe helper — probes a specific path on host:port
	auto startHttpProbeImpl = [this, host, token, finishProbe](int port, const QString &path) {
		++networkScanInFlight_;
		const QUrl url(QStringLiteral("http://%1:%2%3").arg(host).arg(port).arg(path));
		QNetworkRequest req(url);
		req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
		QNetworkReply *reply = networkScanNam_->get(req);

		QTimer *abortTimer = new QTimer(reply);
		abortTimer->setSingleShot(true);
		connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
#ifdef Q_OS_ANDROID
		abortTimer->start(2000);
#else
		abortTimer->start(800);
#endif

		connect(reply, &QNetworkReply::finished, this, [this, reply, host, port, path, token, finishProbe]() {
			const auto done = [&]() {
				threadSafeDeleteLater(reply);
				finishProbe();
			};

			if (token != networkScanToken_) { done(); return; }
			if (reply->error() != QNetworkReply::NoError) { done(); return; }

			const QByteArray body = reply->readAll();
			QJsonParseError pe;
			const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
			if (pe.error != QJsonParseError::NoError || !doc.isObject()) { done(); return; }

			const QJsonObject obj = doc.object();
			QString displayName, detail;
			int confidence = 0;

			if (obj.contains("mode")) {
				// /status endpoint — confirmed xTool
				const QString mode = obj.value("mode").toString();
				confidence = 95;
				if (mode == "P_IDLE") detail = "Idle";
				else if (mode == "Work") detail = "Working";
				else if (mode == "P_SLEEP") detail = "Sleep";
				else if (mode == "P_WORK_DONE") detail = "Done";
				else detail = mode;
				displayName = QString("xTool @ %1:%2").arg(host).arg(port);
			} else if (obj.contains("progress")) {
				// /progress endpoint — confirmed xTool
				confidence = 95;
				detail = QString("Progress: %1%").arg(obj.value("progress").toDouble(), 0, 'f', 1);
				displayName = QString("xTool @ %1:%2").arg(host).arg(port);
			} else {
				// Random HTTP server returning JSON — not an xTool, skip
#ifdef QT_DEBUG
				qDebug() << "[AutoDiscovery] JSON from" << host << ":" << port << path
						 << "but no xTool fields — ignoring";
#endif
				done();
				return;
			}

			DiscoveredMachine dm;
			dm.id = QString("%1:%2:xtool").arg(host).arg(port);
			dm.displayName = displayName;
			dm.machineType = "xtool_wifi";
			dm.connectionStr = QString("%1:%2").arg(host).arg(port);
			dm.details = detail;
			dm.confidence = confidence;
			addDiscoveredMachine(dm);
			done();
		});
	};

	// Fast TCP connect probe — if port is open, follow up with HTTP /status to verify xTool
	auto startTcpConnectProbe = [this, host, token, finishProbe, startHttpProbeImpl](int port) {
		++networkScanInFlight_;
		QTcpSocket *sock = new QTcpSocket(this);
		auto finished = std::make_shared<bool>(false);

		auto complete = [this, sock, host, port, token, finishProbe, finished, startHttpProbeImpl](bool connected) {
			if (*finished) return;
			*finished = true;
			if (connected && token == networkScanToken_) {
#ifdef QT_DEBUG
				qDebug() << "[AutoDiscovery] TCP port" << port << "open on" << host << "— verifying with HTTP";
#endif
				// Verify with both /status and /progress endpoints
				startHttpProbeImpl(port, QStringLiteral("/status"));
				startHttpProbeImpl(port, QStringLiteral("/progress"));
			}
			threadSafeDeleteLater(sock);
			finishProbe();
		};

		QTimer *timeout = new QTimer(sock);
		timeout->setSingleShot(true);
		connect(timeout, &QTimer::timeout, sock, [sock, complete]() {
			sock->abort();
			complete(false);
		});
		timeout->start(1000);

		connect(sock, &QTcpSocket::connected, this, [complete]() { complete(true); });
		connect(sock, &QTcpSocket::errorOccurred, this, [complete](QAbstractSocket::SocketError) { complete(false); });

		sock->connectToHost(host, static_cast<quint16>(port));
	};

	auto startModbusProbe = [this, host, token, finishProbe](int port) {
		++networkScanInFlight_;
		QTcpSocket *sock = new QTcpSocket(this);
		auto finished = std::make_shared<bool>(false);
		sock->connectToHost(host, static_cast<quint16>(port));

		QTimer *timeout = new QTimer(sock);
		timeout->setSingleShot(true);
		connect(timeout, &QTimer::timeout, sock, &QTcpSocket::abort);
		timeout->start(500);

		connect(sock, &QTcpSocket::connected, this, [this, sock, host, port, token, finishProbe]() {
			QByteArray frame(12, '\0');
			const quint16 txId = 0x1234;
			const quint16 proto = 0x0000;
			const quint16 len = 0x0006;  // Unit(1) + PDU(5)
			const quint8 unit = 0x01;
			const quint8 fc = 0x03;      // Read Holding Registers
			const quint16 addr = 0x0000;
			const quint16 qty = 0x0001;

			frame[0] = static_cast<char>((txId >> 8) & 0xFF);
			frame[1] = static_cast<char>(txId & 0xFF);
			frame[2] = static_cast<char>((proto >> 8) & 0xFF);
			frame[3] = static_cast<char>(proto & 0xFF);
			frame[4] = static_cast<char>((len >> 8) & 0xFF);
			frame[5] = static_cast<char>(len & 0xFF);
			frame[6] = static_cast<char>(unit);
			frame[7] = static_cast<char>(fc);
			frame[8] = static_cast<char>((addr >> 8) & 0xFF);
			frame[9] = static_cast<char>(addr & 0xFF);
			frame[10] = static_cast<char>((qty >> 8) & 0xFF);
			frame[11] = static_cast<char>(qty & 0xFF);
			sock->write(frame);
		});

		auto complete = [sock, finishProbe, finished]() {
			if (*finished) return;
			*finished = true;
			threadSafeDeleteLater(sock);
			finishProbe();
		};

		connect(sock, &QTcpSocket::readyRead, this, [this, sock, host, port, token, complete]() {
			if (token != networkScanToken_) {
				complete();
				return;
			}
			const QByteArray resp = sock->readAll();
			if (resp.size() < 9) return;
			const quint16 proto = (static_cast<quint8>(resp[2]) << 8) | static_cast<quint8>(resp[3]);
			if (proto != 0x0000) return;
			const quint8 fc = static_cast<quint8>(resp[7]);
			if (fc != 0x03 && fc != 0x83 && fc != 0x04 && fc != 0x84) return;

			DiscoveredMachine dm;
			dm.id = QString("%1:%2:industrial").arg(host).arg(port);
			dm.displayName = QString("Industrial (Modbus TCP) (%1)").arg(host);
			dm.machineType = "industrial";
			dm.connectionStr = QString("%1:%2").arg(host).arg(port);
			dm.details = QString("Modbus TCP responded on %1:%2").arg(host).arg(port);
			dm.confidence = 80;
			addDiscoveredMachine(dm);
			complete();
		});

		connect(sock, &QTcpSocket::disconnected, this, [complete]() { complete(); });
		connect(sock, &QTcpSocket::errorOccurred, this, [complete](QAbstractSocket::SocketError) { complete(); });
	};

	auto startRuidaProbe = [this, host, token, finishProbe]() {
		++networkScanInFlight_;
		QUdpSocket *sock = new QUdpSocket(this);
		auto finished = std::make_shared<bool>(false);
		if (!sock->bind(QHostAddress::Any, 0)) {
			threadSafeDeleteLater(sock);
			finishProbe();
			return;
		}

		QVector<laserapp::ruida::SwizzleLUT> decoders;
		QVector<laserapp::ruida::SwizzleLUT> encoders;
		const QVector<uint8_t> magicKeys = { laserapp::ruida::DEFAULT_MAGIC, 0x11, 0x38 };
		for (uint8_t magic : magicKeys) {
			laserapp::ruida::SwizzleLUT enc;
			laserapp::ruida::SwizzleLUT dec;
			laserapp::ruida::buildSwizzleLUTs(magic, enc, dec);
			encoders.append(enc);
			decoders.append(dec);
		}
		QByteArray enq(1, static_cast<char>(laserapp::ruida::CMD_ENQ));
		for (const auto &enc : encoders) {
			QByteArray packet = laserapp::ruida::buildUdpPacket(enq, enc);
			sock->writeDatagram(packet, QHostAddress(host), laserapp::ruida::UDP_SEND_PORT);
		}

		QTimer *timeout = new QTimer(sock);
		timeout->setSingleShot(true);
		connect(timeout, &QTimer::timeout, sock, &QUdpSocket::close);
		timeout->start(600);

		auto complete = [sock, finishProbe, finished]() {
			if (*finished) return;
			*finished = true;
			threadSafeDeleteLater(sock);
			finishProbe();
		};

		connect(sock, &QUdpSocket::readyRead, this, [this, sock, host, token, complete, decoders]() {
			if (token != networkScanToken_) {
				complete();
				return;
			}
			while (sock->hasPendingDatagrams()) {
				QNetworkDatagram dg = sock->receiveDatagram();
				const QByteArray raw = dg.data();
				if (raw.size() < 3) continue;
				bool ackOk = false;
				for (const auto &dec : decoders) {
					QByteArray payload = laserapp::ruida::unswizzle(raw.mid(2), dec);
					if (payload.isEmpty()) continue;
					if (static_cast<uint8_t>(payload[0]) == laserapp::ruida::CMD_ACK) {
						ackOk = true;
						break;
					}
				}
				if (!ackOk) continue;

				DiscoveredMachine dm;
				dm.id = QString("%1:ruida").arg(host);
				dm.displayName = QString("Ruida DSP (%1)").arg(host);
				dm.machineType = "ruida_dsp";
				dm.connectionStr = QString("%1:%2").arg(host).arg(laserapp::ruida::UDP_SEND_PORT);
				dm.details = QString("Ruida ACK on UDP %1").arg(laserapp::ruida::UDP_SEND_PORT);
				dm.confidence = 85;
				addDiscoveredMachine(dm);
				complete();
				return;
			}
		});

		connect(sock, &QUdpSocket::stateChanged, this, [complete](QAbstractSocket::SocketState state) {
			if (state == QAbstractSocket::UnconnectedState) {
				complete();
			}
		});
	};

	// xTool has two HTTP endpoints:
	//   /status  — always responds when device is on (mode: P_IDLE, Work, P_SLEEP, P_WORK_DONE)
	//   /progress — responds during a job (progress, line, working fields)
	// Probe both on all candidate ports
	{
		QSet<int> probedPorts;
		for (int port : {networkScanXtoolPort_, 8080, 12345, 80}) {
			if (probedPorts.contains(port)) continue;
			probedPorts.insert(port);
			startHttpProbeImpl(port, QStringLiteral("/status"));
			startHttpProbeImpl(port, QStringLiteral("/progress"));
		}
	}
	// Fast TCP connect probes — detect open ports even if HTTP doesn't respond
	// xTool D1 Pro may use ports: 8080, 12345, 5555, 8888, 5000
	for (int port : {8080, 12345, 5555, 8888, 5000}) {
		startTcpConnectProbe(port);
	}
	startModbusProbe(502);
	startRuidaProbe();
}

void DiscoveredMachinesCompartment::finishNetworkScan() {
	if (networkScanTimeoutTimer_) {
		networkScanTimeoutTimer_->stop();
	}
	
	scanProgress_->setValue(100);
	QTimer::singleShot(300, this, [this]() {
		scanProgress_->setVisible(false);
		scanProgress_->setValue(0);
		updateEmptyState();
#ifdef Q_OS_ANDROID
		adjustSize();
#endif
	});
}

void DiscoveredMachinesCompartment::onDiscoveredSelected(QListWidgetItem *item) {
	if (!item) {
		addBtn_->setEnabled(false);
		configBtn_->setEnabled(false);
		ignoreBtn_->setEnabled(false);
		selectedDiscoveredId_ = "";
		return;
	}
	
	selectedDiscoveredId_ = item->data(Qt::UserRole).toString();
	addBtn_->setEnabled(true);
	configBtn_->setEnabled(true);
	ignoreBtn_->setEnabled(true);
}

void DiscoveredMachinesCompartment::onAddMachine() {
	if (selectedDiscoveredId_.isEmpty()) return;
	
	DiscoveredMachine *found = nullptr;
	for (auto &dm : discovered_) {
		if (dm.id == selectedDiscoveredId_) {
			found = &dm;
			break;
		}
	}
	
	if (!found) return;
	
	QString machineName = found->displayName.trimmed();
	if (machineName.isEmpty()) return;

	const auto existing = ProfilesManager::instance().machines();
	QString uniqueName = machineName;
	int suffix = 2;
	bool nameTaken = true;
	while (nameTaken) {
		nameTaken = false;
		for (const auto &m : existing) {
			if (m.name.compare(uniqueName, Qt::CaseInsensitive) == 0) {
				nameTaken = true;
				break;
			}
		}
		if (nameTaken) {
			uniqueName = QString("%1 (%2)").arg(machineName).arg(suffix++);
		}
	}

	ProfilesManager::MachineProfile profile;
	profile.name = uniqueName;
	profile.workspaceWidthMm = 400;
	profile.workspaceHeightMm = 400;
	QString machineType = found->machineType.trimmed();
	const bool isXtoolWifi = (machineType == "xtool_wifi");
	if (isXtoolWifi) {
		machineType = "grbl_laser";
	}
	if (!machineType.isEmpty()) {
		profile.extras["machineType"] = machineType;
	}

	QString conn = found->connectionStr.trimmed();
	if (conn.contains(".") || conn.contains(":")) {
		QString host = conn;
		int port = 8080;
		const int colonIdx = conn.indexOf(":");
		if (colonIdx > 0) {
			host = conn.left(colonIdx);
			bool ok = false;
			const int p = conn.mid(colonIdx + 1).toInt(&ok);
			if (ok && p > 0 && p <= 65535) port = p;
		}
		profile.extras["ipAddress"] = host;
		if (isXtoolWifi) {
			profile.extras["wifiHost"] = host;
			profile.extras["wifiPort"] = port;
		}
	} else {
		profile.serialPort = conn;
	}

	ProfilesManager::instance().addMachine(profile);
	emit machineAdded(profile.name);
}

void DiscoveredMachinesCompartment::onConfigureMachine() {
	if (selectedDiscoveredId_.isEmpty()) return;
	emit machineConfigured(selectedDiscoveredId_);
}

void DiscoveredMachinesCompartment::onIgnoreMachine() {
	if (selectedDiscoveredId_.isEmpty()) return;
	
	ignoredDiscovered_.insert(selectedDiscoveredId_);
	
	for (int i = 0; i < discoveredList_->count(); ++i) {
		auto *item = discoveredList_->item(i);
		if (item->data(Qt::UserRole).toString() == selectedDiscoveredId_) {
			delete discoveredList_->takeItem(i);
			break;
		}
	}
	
	for (int i = 0; i < discovered_.size(); ++i) {
		if (discovered_[i].id == selectedDiscoveredId_) {
			discovered_.removeAt(i);
			break;
		}
	}
	
	discoveredHeader_->setText(QString("Discovered (%1)").arg(discovered_.size()));
	selectedDiscoveredId_ = "";
	addBtn_->setEnabled(false);
	configBtn_->setEnabled(false);
	ignoreBtn_->setEnabled(false);
	updateListHeight();
	updateEmptyState();
}

void DiscoveredMachinesCompartment::onConfirmMachineOn() {
	manualCreatePrompted_ = true;
	updateEmptyState();
}

void DiscoveredMachinesCompartment::onManualCreate() {
	emit manualCreateRequested();
}
