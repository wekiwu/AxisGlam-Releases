// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "machine_discovery_dialog.h"
#include "machine_helpers.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QListWidget>
#include <QListWidgetItem>
#include <QTimer>
#if !defined(__ANDROID__) && defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPortInfo>
#endif
#include <QMessageBox>
#include <QColor>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <cmath>
#include <QNetworkInterface>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QProcess>

MachineDiscoveryDialog::MachineDiscoveryDialog(QWidget *parent)
	: QDialog(parent) {
	setWindowTitle("Discover Machines");
	setWindowModality(Qt::ApplicationModal);
	setMinimumWidth(600);
	setMinimumHeight(400);
	setupUi();
}

MachineDiscoveryDialog::~MachineDiscoveryDialog() {
	if (timeoutTimer_) {
		timeoutTimer_->stop();
		delete timeoutTimer_;
	}
}

void MachineDiscoveryDialog::setupUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(12, 12, 12, 12);
	mainLayout->setSpacing(10);

	// Header
	auto *headerLabel = new QLabel("Discover Laser & CNC Machines", this);
	QFont headerFont = headerLabel->font();
	headerFont.setPointSize(headerFont.pointSize() + 2);
	headerFont.setBold(true);
	headerLabel->setFont(headerFont);
	mainLayout->addWidget(headerLabel);

	statusLabel_ = new QLabel("Scanning for machines on serial ports and network...", this);
	statusLabel_->setStyleSheet("color: #666;");
	mainLayout->addWidget(statusLabel_);

	progressBar_ = new QProgressBar(this);
	progressBar_->setTextVisible(true);
	mainLayout->addWidget(progressBar_);

	// Discovered machines list
	machineList_ = new QListWidget(this);
	machineList_->setMinimumHeight(150);
	connect(machineList_, &QListWidget::itemSelectionChanged, this, &MachineDiscoveryDialog::onMachineSelected);
	mainLayout->addWidget(machineList_, 1);

	// Details panel
	detailsLabel_ = new QLabel("No machine selected", this);
	detailsLabel_->setWordWrap(true);
	detailsLabel_->setStyleSheet("color: #888; background: #1a1a1a; padding: 8px; border-radius: 4px;");
	detailsLabel_->setMinimumHeight(60);
	mainLayout->addWidget(detailsLabel_);

	// Action buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(6);

	addBtn_ = new QPushButton("Add Machine", this);
	addBtn_->setEnabled(false);
	addBtn_->setToolTip("Create a profile for this machine");
	connect(addBtn_, &QPushButton::clicked, this, &MachineDiscoveryDialog::onAddMachine);
	btnLayout->addWidget(addBtn_);

	configureBtn_ = new QPushButton("Configure…", this);
	configureBtn_->setEnabled(false);
	configureBtn_->setToolTip("Manually configure before adding");
	connect(configureBtn_, &QPushButton::clicked, this, &MachineDiscoveryDialog::onConfigure);
	btnLayout->addWidget(configureBtn_);

	ignoreBtn_ = new QPushButton("Ignore", this);
	ignoreBtn_->setEnabled(false);
	ignoreBtn_->setToolTip("Don't show this machine again");
	connect(ignoreBtn_, &QPushButton::clicked, this, &MachineDiscoveryDialog::onIgnoreMachine);
	btnLayout->addWidget(ignoreBtn_);

	btnLayout->addStretch();

	closeBtn_ = new QPushButton("Done", this);
	connect(closeBtn_, &QPushButton::clicked, this, [this]() {
		if (discovered_.isEmpty() && newMachineNames_.isEmpty()) {
			QMessageBox::information(this, "No Machines Found",
				"No machines were discovered. Make sure:\n"
				"• Machines are powered on and connected\n"
				"• Serial cables are properly connected\n"
				"• WiFi machines are on the same network\n\n"
				"You can also manually create machine profiles.");
		} else if (!newMachineNames_.isEmpty()) {
			QMessageBox::information(this, "Success",
				QString("Added %1 machine profile(s):\n%2")
					.arg(newMachineNames_.size())
					.arg(newMachineNames_.join("\n")));
		}
		accept();
	});
	btnLayout->addWidget(closeBtn_);

	mainLayout->addLayout(btnLayout);
}

void MachineDiscoveryDialog::startScan() {
	discovered_.clear();
	ignored_.clear();
	machineList_->clear();
	scanning_ = true;
	portsScanned_ = 0;
	portsTotal_ = 0;

	progressBar_->setValue(0);
	addBtn_->setEnabled(false);
	configureBtn_->setEnabled(false);
	ignoreBtn_->setEnabled(false);

	statusLabel_->setText("Scanning serial ports and network...");

	// Simulate scanning (in real implementation, this would probe COM ports and network)
	scanSerialPorts();
	
	// For now, use a timer to simulate completion
	if (!timeoutTimer_) {
		timeoutTimer_ = new QTimer(this);
		connect(timeoutTimer_, &QTimer::timeout, this, &MachineDiscoveryDialog::onScanComplete);
	}
	timeoutTimer_->start(3000);  // 3 second scan
}

void MachineDiscoveryDialog::scanSerialPorts() {
#if !defined(__ANDROID__) && defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
	// Get list of available serial ports
	const auto serialPorts = QSerialPortInfo::availablePorts();
	portsTotal_ = serialPorts.size();
	portsScanned_ = 0;

	// In a real implementation, probe each port for GRBL, K40, etc.
	// For now, we'll just show that we're checking them
	if (portsTotal_ > 0) {
		statusLabel_->setText(QString("Checking %1 serial port(s)...").arg(portsTotal_));
	}

	// TODO: Actually probe the ports
	// For now, simulate finding a GRBL on COM3 if available
	if (portsTotal_ > 0) {
		DiscoveredMachine grbl;
		grbl.id = "grbl_com3";
		grbl.displayName = "GRBL Laser on COM3";
		grbl.machineType = "grbl_laser";
		grbl.connectionStr = "COM3";
		grbl.details = "GRBL v1.1 detected\nBaud: 115200\n(Simulated - enable port probing in settings)";
		grbl.confidence = 95;
		addDiscoveredMachine(grbl);
	}
#else
	portsTotal_ = 0;
	portsScanned_ = 0;
#endif
}

void MachineDiscoveryDialog::scanNetwork() {
	if (!networkNam_) {
		networkNam_ = new QNetworkAccessManager(this);
	}
	networkPending_ = 0;
	networkProbed_.clear();

	statusLabel_->setText("Scanning network for WiFi machines\u2026");

	// Collect candidate host IPs: saved xTool host + ARP cache + common suffixes
	QStringList candidates;

	QSettings s("AxisGlam", "AxisGlam");
	const QString savedHost = s.value("machine/xtoolWifiHost", "192.168.0.80").toString();
	if (!savedHost.isEmpty()) {
		candidates.prepend(savedHost);
	}

	// Parse ARP cache for known LAN hosts
	QSet<QString> arpHosts;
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
			QRegularExpression ipRe("(\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}\\.\\d{1,3})");
			auto it = ipRe.globalMatch(out);
			while (it.hasNext()) {
				arpHosts.insert(it.next().captured(0));
			}
		}
	}
#endif
	for (const QString &h : std::as_const(arpHosts)) {
		if (!candidates.contains(h)) candidates.append(h);
	}

	// Add common default controller IPs (.1 / .100 / .200 / .254 per subnet)
	const auto interfaces = QNetworkInterface::allInterfaces();
	for (const auto &iface : interfaces) {
		if (!(iface.flags() & QNetworkInterface::IsUp)) continue;
		if (iface.flags() & QNetworkInterface::IsLoopBack) continue;
		for (const auto &entry : iface.addressEntries()) {
			if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
			const QString ip = entry.ip().toString();
			if (ip.startsWith("169.254.")) continue;
			const int lastDot = ip.lastIndexOf('.');
			if (lastDot < 0) continue;
			const QString base = ip.left(lastDot + 1);
			for (int suffix : {1, 100, 200, 254}) {
				const QString h = base + QString::number(suffix);
				if (!candidates.contains(h)) candidates.append(h);
			}
		}
	}

	// Probe each candidate on common laser-controller HTTP ports
	for (const QString &host : std::as_const(candidates)) {
		probeNetworkHost(host);
	}

	if (networkPending_ == 0) {
		// Nothing to probe - finish gracefully
		statusLabel_->setText("No local network detected.");
	}
}

void MachineDiscoveryDialog::probeNetworkHost(const QString &host) {
	if (networkProbed_.contains(host)) return;
	networkProbed_.insert(host);

	// Try common xTool / GRBL WiFi / LaserBox HTTP endpoints
	const QList<QPair<int, QString>> probes = {
		{80,   "/status"},
		{1234, "/status"},
		{8080, "/api/status"},
		{80,   "/"},
	};

	for (const auto &[port, path] : probes) {
		++networkPending_;
		const QUrl url(QString("http://%1:%2%3").arg(host).arg(port).arg(path));
		QNetworkRequest req(url);
		req.setHeader(QNetworkRequest::UserAgentHeader, "AxisGlam/1.0");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
		req.setTransferTimeout(800);
#endif
		QNetworkReply *reply = networkNam_->get(req);

		// Abort timer for older Qt versions
		QTimer *abortTimer = new QTimer(reply);
		abortTimer->setSingleShot(true);
		abortTimer->start(900);
		connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);

		const QString capturedHost = host;
		connect(reply, &QNetworkReply::finished, this, [this, reply, capturedHost]() {
			reply->deleteLater();
			if (reply->error() == QNetworkReply::NoError) {
				const QByteArray body = reply->readAll();
				QJsonParseError pe;
				const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);

				DiscoveredMachine dm;
				dm.id = "net_" + capturedHost;
				dm.connectionStr = capturedHost;
				dm.confidence = 70;

				if (pe.error == QJsonParseError::NoError && doc.isObject()) {
					const QJsonObject obj = doc.object();
					// xTool format: {"model":"D1","state":"idle"}
					const QString model = obj.value("model").toString();
					const QString state = obj.value("state").toString();
					if (!model.isEmpty()) {
						dm.displayName = QString("%1 (%2)").arg(model, capturedHost);
						dm.machineType = "xtool_wifi";
						dm.details = QString("Model: %1\nState: %2").arg(model, state);
						dm.confidence = 95;
					} else {
						dm.displayName = QString("WiFi Machine (%1)").arg(capturedHost);
						dm.machineType = "grbl_laser";
						dm.details = body.left(200);
					}
				} else {
					// Non-JSON response — still a live HTTP server
					dm.displayName = QString("Network Device (%1)").arg(capturedHost);
					dm.machineType = "grbl_laser";
					dm.details = "HTTP server found; may be a laser controller.";
					dm.confidence = 50;
				}

				// Only add if not already discovered via serial
				const bool alreadyFound = std::any_of(discovered_.begin(), discovered_.end(),
					[&dm](const DiscoveredMachine &m) { return m.id == dm.id; });
				if (!alreadyFound) {
					addDiscoveredMachine(dm);
				}
			}

			finishNetworkProbe();
		});
	}
}

void MachineDiscoveryDialog::finishNetworkProbe() {
	if (--networkPending_ <= 0) {
		networkPending_ = 0;
		onScanComplete();
	}
}


void MachineDiscoveryDialog::onScanComplete() {
	if (timeoutTimer_) {
		timeoutTimer_->stop();
	}

	scanning_ = false;
	progressBar_->setValue(100);

	if (discovered_.isEmpty()) {
		statusLabel_->setText("No machines found. Check connections and try again.");
		closeBtn_->setText("Close");
	} else {
		statusLabel_->setText(QString("Found %1 machine(s)").arg(discovered_.size()));
		if (machineList_->count() > 0) {
			machineList_->setCurrentRow(0);
		}
	}
}

void MachineDiscoveryDialog::addDiscoveredMachine(const DiscoveredMachine &machine) {
	discovered_.append(machine);

	QString display = machine.displayName;
	if (machine.confidence < 70) {
		display += " (uncertain)";
	}

	auto *item = new QListWidgetItem(display, machineList_);
	item->setData(Qt::UserRole, machine.id);

	// Color by confidence
	if (machine.confidence >= 90) {
		item->setForeground(QColor("#4CAF50"));  // green
	} else if (machine.confidence >= 70) {
		item->setForeground(QColor("#2196F3"));  // blue
	} else {
		item->setForeground(QColor("#FF9800"));  // orange - uncertain
	}

	progressBar_->setValue(progressBar_->value() + 1);
}

void MachineDiscoveryDialog::onMachineSelected() {
	auto *item = machineList_->currentItem();
	if (!item) {
		detailsLabel_->setText("No machine selected");
		addBtn_->setEnabled(false);
		configureBtn_->setEnabled(false);
		ignoreBtn_->setEnabled(false);
		return;
	}

	const QString id = item->data(Qt::UserRole).toString();
	const auto it = std::find_if(discovered_.begin(), discovered_.end(),
		[&id](const DiscoveredMachine &m) { return m.id == id; });

	if (it == discovered_.end()) {
		return;
	}

	const auto &machine = *it;
	QString details = QString("Type: %1\nConnection: %2\nConfidence: %3%\n\n%4")
		.arg(machineTypeDisplayName(machineTypeFromString(machine.machineType)))
		.arg(machine.connectionStr)
		.arg(machine.confidence)
		.arg(machine.details);

	detailsLabel_->setText(details);
	addBtn_->setEnabled(true);
	configureBtn_->setEnabled(true);
	ignoreBtn_->setEnabled(true);
}

void MachineDiscoveryDialog::onAddMachine() {
	auto *item = machineList_->currentItem();
	if (!item) return;

	const QString id = item->data(Qt::UserRole).toString();
	const auto it = std::find_if(discovered_.begin(), discovered_.end(),
		[&id](const DiscoveredMachine &m) { return m.id == id; });

	if (it == discovered_.end()) return;

	const auto machine = *it;

	// Show model selection dialog to pick from hosted database
	const QString dbId = showModelSelectionDialog(machine);
	// dbId is empty if user chose "Use default settings" or cancelled

	auto profile = discoveredToProfile(machine, dbId);

	// Check if profile name already exists
	if (!ProfilesManager::instance().machineByName(profile.name).name.isEmpty()) {
		const auto res = QMessageBox::question(this, "Machine Already Exists",
			QString("Machine '%1' already exists. Overwrite it?").arg(profile.name),
			QMessageBox::Yes | QMessageBox::No);
		if (res != QMessageBox::Yes) return;
		ProfilesManager::instance().updateMachine(profile.name, profile);
	} else {
		ProfilesManager::instance().addMachine(profile);
	}

	// Import material presets from the selected DB entry
	if (!dbId.isEmpty()) {
		ProfilesManager::instance().importMaterialPresetsForMachine(dbId);
	}

	newMachineNames_.append(profile.name);
	ignored_.insert(id);

	machineList_->takeItem(machineList_->row(item));
	QMessageBox::information(this, "Machine Added",
		QString("Machine profile '%1' has been created and is ready to use.").arg(profile.name));
}

void MachineDiscoveryDialog::onIgnoreMachine() {
	auto *item = machineList_->currentItem();
	if (!item) return;

	const QString id = item->data(Qt::UserRole).toString();
	ignored_.insert(id);

	machineList_->takeItem(machineList_->row(item));
}

void MachineDiscoveryDialog::onConfigure() {
	auto *item = machineList_->currentItem();
	if (!item) return;

	const QString id = item->data(Qt::UserRole).toString();
	const auto it = std::find_if(discovered_.begin(), discovered_.end(),
		[&id](const DiscoveredMachine &m) { return m.id == id; });

	if (it == discovered_.end()) return;

	auto machine = *it;
	auto profile = discoveredToProfile(machine);

	// TODO: Show configuration dialog to edit workspace, settings, etc.
	QMessageBox::information(this, "Configure",
		"Configuration dialog not yet implemented.\n\n"
		"The machine will be added with default settings.\n"
		"You can edit it later in the Machine Library.");

	onAddMachine();
}

QString MachineDiscoveryDialog::showModelSelectionDialog(const DiscoveredMachine &m) {
	const auto &db = MachineDatabase::instance();
	if (!db.isLoaded()) {
		return QString();
	}

	// Find matching machines from the hosted database
	const auto matches = db.findMatches(m.machineType, m.details);
	if (matches.isEmpty()) {
		return QString();
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Select Machine Model");
	dlg.setMinimumWidth(450);
	dlg.setMinimumHeight(350);

	auto *layout = new QVBoxLayout(&dlg);
	layout->setSpacing(8);

	auto *infoLabel = new QLabel(
		QString("Select the closest match for \"%1\":").arg(m.displayName), &dlg);
	infoLabel->setWordWrap(true);
	layout->addWidget(infoLabel);

	// Search field
	auto *searchEdit = new QLineEdit(&dlg);
	searchEdit->setPlaceholderText("Search models...");
	searchEdit->setClearButtonEnabled(true);
	layout->addWidget(searchEdit);

	// Machine list
	auto *list = new QListWidget(&dlg);
	list->setMinimumHeight(200);
	layout->addWidget(list, 1);

	// Populate list
	auto populateList = [&](const QString &filter) {
		list->clear();
		const QString f = filter.trimmed().toLower();
		for (const auto &entry : matches) {
			const QString display = QString("%1 (%2W, %3x%4 mm)")
				.arg(entry.displayName)
				.arg(entry.laserWatts > 0 ? QString::number(int(entry.laserWatts)) : "-")
				.arg(int(entry.workspaceWidthMm))
				.arg(int(entry.workspaceHeightMm));
			if (!f.isEmpty() && !display.toLower().contains(f)) {
				continue;
			}
			auto *item = new QListWidgetItem(display, list);
			item->setData(Qt::UserRole, entry.id);
		}
		// Always add "Use default settings" at the bottom
		auto *defaultItem = new QListWidgetItem("Use default settings", list);
		defaultItem->setData(Qt::UserRole, QString());
		defaultItem->setForeground(QColor("#888"));
	};

	populateList(QString());

	QObject::connect(searchEdit, &QLineEdit::textChanged, [&](const QString &text) {
		populateList(text);
	});

	// Select first item
	if (list->count() > 0) {
		list->setCurrentRow(0);
	}

	auto *buttons = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	layout->addWidget(buttons);

	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	QObject::connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);

	if (dlg.exec() != QDialog::Accepted) {
		return QString();
	}

	auto *selected = list->currentItem();
	if (!selected) {
		return QString();
	}

	return selected->data(Qt::UserRole).toString();
}

ProfilesManager::MachineProfile MachineDiscoveryDialog::discoveredToProfile(
	const DiscoveredMachine &m,
	const QString &selectedDbId,
	const laserapp::GrblParsedSettings &hw) {

	ProfilesManager::MachineProfile profile;
	profile.serialPort = m.machineType.startsWith("grbl") || m.machineType == "k40" ? m.connectionStr : "";

	// Layer 1: Hardcoded defaults based on machine type
	if (m.machineType == "grbl_laser") {
		profile.workspaceWidthMm = 400.0;
		profile.workspaceHeightMm = 400.0;
		profile.extras.insert("beamWidthMm", 0.10);
		profile.extras.insert("invertY", true);
		profile.extras.insert("defaultPowerS", 1000);
		profile.extras.insert("defaultFeedMmPerMin", 800.0);
		profile.extras.insert("rapidMmPerMin", 3000.0);
		profile.extras.insert("laserWatts", 10);
	} else if (m.machineType == "grbl_spindle") {
		profile.workspaceWidthMm = 400.0;
		profile.workspaceHeightMm = 400.0;
		profile.extras.insert("invertY", false);
		profile.extras.insert("defaultPowerS", 12000);
		profile.extras.insert("defaultFeedMmPerMin", 1000.0);
		profile.extras.insert("rapidMmPerMin", 3000.0);
	} else if (m.machineType == "ruida_dsp") {
		profile.workspaceWidthMm = 900.0;
		profile.workspaceHeightMm = 600.0;
		profile.extras.insert("laserWatts", 50);
		profile.extras.insert("beamWidthMm", 0.20);
		profile.extras.insert("invertY", false);
		profile.extras.insert("defaultPowerS", 80);
		profile.extras.insert("defaultFeedMmPerMin", 100.0);
		profile.extras.insert("rapidMmPerMin", 500.0);
	}

	// Layer 2: Override with hosted database values (if a model was selected)
	if (!selectedDbId.isEmpty()) {
		const auto dbEntry = MachineDatabase::instance().machineById(selectedDbId);
		if (!dbEntry.id.isEmpty()) {
			profile.name = dbEntry.displayName;
			if (dbEntry.workspaceWidthMm > 0)
				profile.workspaceWidthMm = dbEntry.workspaceWidthMm;
			if (dbEntry.workspaceHeightMm > 0)
				profile.workspaceHeightMm = dbEntry.workspaceHeightMm;
			if (dbEntry.beamWidthMm > 0)
				profile.extras.insert("beamWidthMm", dbEntry.beamWidthMm);
			profile.extras.insert("invertY", dbEntry.invertY);
			if (dbEntry.maxSpindleS > 0)
				profile.extras.insert("defaultPowerS", dbEntry.maxSpindleS);
			if (dbEntry.defaultFeedMmPerMin > 0)
				profile.extras.insert("defaultFeedMmPerMin", dbEntry.defaultFeedMmPerMin);
			if (dbEntry.rapidMmPerMin > 0)
				profile.extras.insert("rapidMmPerMin", dbEntry.rapidMmPerMin);
			if (dbEntry.laserWatts > 0)
				profile.extras.insert("laserWatts", dbEntry.laserWatts);
			if (!dbEntry.laserType.isEmpty())
				profile.extras.insert("laserType", dbEntry.laserType);
			if (!dbEntry.firmwareFamily.isEmpty())
				profile.extras.insert("firmwareFamily", dbEntry.firmwareFamily);
			// Merge any extras from the DB entry
			for (auto it = dbEntry.extras.begin(); it != dbEntry.extras.end(); ++it) {
				profile.extras.insert(it.key(), it.value());
			}
			profile.extras.insert("machineDbId", selectedDbId);
		}
	}

	// If no DB entry selected, use discovered display name
	if (profile.name.isEmpty()) {
		profile.name = m.displayName;
	}

	// Layer 3: Override with firmware-reported $$ values (highest priority)
	if (!hw.isEmpty()) {
		if (hw.hasWorkArea()) {
			profile.workspaceWidthMm = hw.maxTravelX();
			profile.workspaceHeightMm = hw.maxTravelY();
		}
		if (hw.maxSpindleS() > 0) {
			profile.extras.insert("defaultPowerS", hw.maxSpindleS());
		}
		const double maxRate = std::max(hw.maxRateX(), hw.maxRateY());
		if (maxRate > 0) {
			profile.extras.insert("rapidMmPerMin", maxRate);
		}
	}

	profile.extras.insert("machineType", m.machineType);
	return profile;
}
