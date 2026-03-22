// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_profile_editor.h"
#include "gcode_export.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QScrollArea>

MachineProfileEditor::MachineProfileEditor(QWidget *parent)
	: QWidget(parent) {
	buildUi();
}

// ---------------------------------------------------------------------------
// Style helpers
// ---------------------------------------------------------------------------

QString MachineProfileEditor::groupBoxStyleSheet() const {
	return QStringLiteral(
		"QGroupBox { color: rgba(%1,%2,%3,0.85); font-size: 11px; font-weight: 700; "
		"border: 1px solid rgba(%1,%2,%3,0.18); border-radius: 8px; "
		"margin-top: 8px; padding-top: 10px; background: transparent; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }")
		.arg(accentColor_.red()).arg(accentColor_.green()).arg(accentColor_.blue());
}

QString MachineProfileEditor::fieldStyleSheet() const {
	return QStringLiteral(
		"background: rgba(0,0,0,0.38); border: 1px solid rgba(%1,%2,%3,0.24); "
		"border-radius: 6px; color: #e6f0ff; padding: 5px 8px; font-size: 11px;")
		.arg(accentColor_.red()).arg(accentColor_.green()).arg(accentColor_.blue());
}

QString MachineProfileEditor::labelStyleSheet() const {
	return QStringLiteral(
		"QLabel { color: rgba(%1,%2,%3,0.75); font-size: 11px; font-weight: 600; "
		"background: transparent; border: none; }")
		.arg(accentColor_.red()).arg(accentColor_.green()).arg(accentColor_.blue());
}

QString MachineProfileEditor::checkboxStyleSheet() const {
	return QStringLiteral(
		"QCheckBox { color: #cfe3ff; font-size: 11px; background: transparent; border: none; }");
}

QWidget *MachineProfileEditor::makeEditorRow(const QString &labelText, QWidget *field) {
	auto *row = new QWidget(this);
	auto *rowLayout = new QVBoxLayout(row);
	rowLayout->setContentsMargins(0, 0, 0, 0);
	rowLayout->setSpacing(4);
	auto *label = new QLabel(labelText, row);
	label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	label->setStyleSheet(labelStyleSheet());
	rowLayout->addWidget(label);
	field->setParent(row);
	field->setMinimumWidth(0);
	field->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	field->setMinimumHeight(30);
	field->setStyleSheet(fieldStyleSheet());
	rowLayout->addWidget(field);
	row->setMinimumHeight(58);
	return row;
}

// ---------------------------------------------------------------------------
// UI construction
// ---------------------------------------------------------------------------

void MachineProfileEditor::buildUi() {
	auto *outerLayout = new QVBoxLayout(this);
	outerLayout->setContentsMargins(0, 0, 0, 0);
	outerLayout->setSpacing(10);

	buildWorkspaceGroup();
	buildConnectionGroup();
	buildLaserGroup();
	buildMotionSafetyGroup();

	outerLayout->addWidget(workspaceGroup_);
	outerLayout->addWidget(connectionGroup_);
	outerLayout->addWidget(laserGroup_);
	outerLayout->addWidget(motionGroup_);
	outerLayout->addStretch(1);
}

void MachineProfileEditor::buildWorkspaceGroup() {
	workspaceGroup_ = new QGroupBox(QStringLiteral("Workspace"), this);
	workspaceGroup_->setStyleSheet(groupBoxStyleSheet());
	auto *layout = new QVBoxLayout(workspaceGroup_);
	layout->setContentsMargins(10, 12, 10, 10);
	layout->setSpacing(8);

	nameEdit_ = new QLineEdit(this);
	nameEdit_->setPlaceholderText(QStringLiteral("e.g., My Laser Cutter"));
	connect(nameEdit_, &QLineEdit::textChanged, this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Name"), nameEdit_));

	machineTypeCombo_ = new QComboBox(this);
	machineTypeCombo_->addItem(QStringLiteral("GRBL Laser"), QStringLiteral("grbl_laser"));
	machineTypeCombo_->addItem(QStringLiteral("Ruida DSP"), QStringLiteral("ruida_dsp"));
	machineTypeCombo_->addItem(QStringLiteral("K40"), QStringLiteral("k40"));
	machineTypeCombo_->addItem(QStringLiteral("Gweike Fiber Laser"), QStringLiteral("gweike_fiber"));
	connect(machineTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Machine Type"), machineTypeCombo_));

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 100000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setValue(400.0);
	connect(widthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Bed Width"), widthSpin_));

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 100000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setValue(400.0);
	connect(heightSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Bed Height"), heightSpin_));
}

void MachineProfileEditor::buildConnectionGroup() {
	connectionGroup_ = new QGroupBox(QStringLiteral("Connection"), this);
	connectionGroup_->setStyleSheet(groupBoxStyleSheet());
	auto *layout = new QVBoxLayout(connectionGroup_);
	layout->setContentsMargins(10, 12, 10, 10);
	layout->setSpacing(8);

	connTypeCombo_ = new QComboBox(this);
	connTypeCombo_->addItem(QStringLiteral("Serial (USB)"), QStringLiteral("usb"));
	connTypeCombo_->addItem(QStringLiteral("Network (IP:Port)"), QStringLiteral("wifi"));
	connect(connTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, [this](int) {
		updateEndpointPlaceholder();
		emit profileModified();
	});
	layout->addWidget(makeEditorRow(QStringLiteral("Type"), connTypeCombo_));

	endpointEdit_ = new QLineEdit(this);
	updateEndpointPlaceholder();
	connect(endpointEdit_, &QLineEdit::textChanged, this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Endpoint"), endpointEdit_));

	baudCombo_ = new QComboBox(this);
	baudCombo_->addItems({QStringLiteral("9600"), QStringLiteral("19200"),
						  QStringLiteral("38400"), QStringLiteral("57600"),
						  QStringLiteral("115200"), QStringLiteral("230400"),
						  QStringLiteral("250000")});
	baudCombo_->setCurrentText(QStringLiteral("115200"));
	connect(baudCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Serial Baud"), baudCombo_));
}

void MachineProfileEditor::buildLaserGroup() {
	laserGroup_ = new QGroupBox(QStringLiteral("Laser"), this);
	laserGroup_->setStyleSheet(groupBoxStyleSheet());
	auto *layout = new QVBoxLayout(laserGroup_);
	layout->setContentsMargins(10, 12, 10, 10);
	layout->setSpacing(8);

	laserPowerSpin_ = new QDoubleSpinBox(this);
	laserPowerSpin_->setRange(0.1, 1000.0);
	laserPowerSpin_->setDecimals(1);
	laserPowerSpin_->setSuffix(QStringLiteral(" W"));
	laserPowerSpin_->setValue(10.0);
	connect(laserPowerSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Laser Power"), laserPowerSpin_));

	beamWidthSpin_ = new QDoubleSpinBox(this);
	beamWidthSpin_->setRange(0.01, 10.0);
	beamWidthSpin_->setDecimals(3);
	beamWidthSpin_->setSuffix(QStringLiteral(" mm"));
	beamWidthSpin_->setValue(0.100);
	connect(beamWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Beam Width"), beamWidthSpin_));

	feedRateSpin_ = new QDoubleSpinBox(this);
	feedRateSpin_->setRange(1.0, 100000.0);
	feedRateSpin_->setDecimals(0);
	feedRateSpin_->setSuffix(QStringLiteral(" mm/min"));
	feedRateSpin_->setValue(800.0);
	connect(feedRateSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Feed Rate"), feedRateSpin_));
}

void MachineProfileEditor::buildMotionSafetyGroup() {
	motionGroup_ = new QGroupBox(QStringLiteral("Motion / Safety"), this);
	motionGroup_->setStyleSheet(groupBoxStyleSheet());
	auto *layout = new QVBoxLayout(motionGroup_);
	layout->setContentsMargins(10, 12, 10, 10);
	layout->setSpacing(8);

	originCombo_ = new QComboBox(this);
	originCombo_->addItem(QStringLiteral("Absolute Coords"),
						  int(laserapp::StartFrom::AbsoluteCoords));
	originCombo_->addItem(QStringLiteral("Current Position"),
						  int(laserapp::StartFrom::CurrentPosition));
	originCombo_->addItem(QStringLiteral("User Origin"),
						  int(laserapp::StartFrom::UserOrigin));
	connect(originCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &MachineProfileEditor::profileModified);
	layout->addWidget(makeEditorRow(QStringLiteral("Start From"), originCombo_));

	invertYCheck_ = new QCheckBox(QStringLiteral("Invert Y axis"), this);
	invertYCheck_->setStyleSheet(checkboxStyleSheet());
	connect(invertYCheck_, &QCheckBox::toggled, this, &MachineProfileEditor::profileModified);
	layout->addWidget(invertYCheck_);

	autoHomeCheck_ = new QCheckBox(QStringLiteral("Auto-home before absolute jobs"), this);
	autoHomeCheck_->setStyleSheet(checkboxStyleSheet());
	connect(autoHomeCheck_, &QCheckBox::toggled, this, &MachineProfileEditor::profileModified);
	layout->addWidget(autoHomeCheck_);

	autoUnlockCheck_ = new QCheckBox(QStringLiteral("Auto-unlock after homing"), this);
	autoUnlockCheck_->setStyleSheet(checkboxStyleSheet());
	connect(autoUnlockCheck_, &QCheckBox::toggled, this, &MachineProfileEditor::profileModified);
	layout->addWidget(autoUnlockCheck_);
}

// ---------------------------------------------------------------------------
// Endpoint placeholder
// ---------------------------------------------------------------------------

void MachineProfileEditor::updateEndpointPlaceholder() {
	if (!endpointEdit_ || !connTypeCombo_) return;
	const QString mode = connTypeCombo_->currentData().toString();
	if (mode == QStringLiteral("wifi")) {
		endpointEdit_->setPlaceholderText(QStringLiteral("192.168.0.80:8080"));
	} else {
		endpointEdit_->setPlaceholderText(QStringLiteral("COM3 or /dev/ttyUSB0"));
	}
}

// ---------------------------------------------------------------------------
// Accent colour
// ---------------------------------------------------------------------------

void MachineProfileEditor::setAccentColor(const QColor &color) {
	accentColor_ = color;
	// Regenerate stylesheets
	if (workspaceGroup_) workspaceGroup_->setStyleSheet(groupBoxStyleSheet());
	if (connectionGroup_) connectionGroup_->setStyleSheet(groupBoxStyleSheet());
	if (laserGroup_) laserGroup_->setStyleSheet(groupBoxStyleSheet());
	if (motionGroup_) motionGroup_->setStyleSheet(groupBoxStyleSheet());
}

// ---------------------------------------------------------------------------
// Load / Collect
// ---------------------------------------------------------------------------

void MachineProfileEditor::loadProfile(const ProfilesManager::MachineProfile &profile) {
	const QJsonObject ex = profile.extras;

	// Block signals while loading to avoid spurious profileModified emissions
	const QSignalBlocker blocker(this);

	// Workspace
	nameEdit_->setText(profile.name);

	const QString machineType = ex.value(QStringLiteral("machineType")).toString(QStringLiteral("grbl_laser"));
	for (int i = 0; i < machineTypeCombo_->count(); ++i) {
		if (machineTypeCombo_->itemData(i).toString() == machineType) {
			machineTypeCombo_->setCurrentIndex(i);
			break;
		}
	}

	widthSpin_->setValue(profile.workspaceWidthMm);
	heightSpin_->setValue(profile.workspaceHeightMm);

	// Connection - normalise key names
	QString connType = ex.value(QStringLiteral("connectionType")).toString().trimmed().toLower();
	if (connType.isEmpty()) {
		// Infer from available data
		const bool hasWifi = !ex.value(QStringLiteral("wifiHost")).toString().trimmed().isEmpty()
						  || !ex.value(QStringLiteral("ipAddress")).toString().trimmed().isEmpty();
		connType = hasWifi ? QStringLiteral("wifi") : QStringLiteral("usb");
	}
	// Normalise "serial"/"network"/"auto" to "usb"/"wifi"
	if (connType == QStringLiteral("serial")) connType = QStringLiteral("usb");
	if (connType == QStringLiteral("network")) connType = QStringLiteral("wifi");
	if (connType == QStringLiteral("auto")) {
		const bool hasWifi = !ex.value(QStringLiteral("wifiHost")).toString().trimmed().isEmpty();
		connType = hasWifi ? QStringLiteral("wifi") : QStringLiteral("usb");
	}

	int connIdx = connTypeCombo_->findData(connType);
	if (connIdx < 0) connIdx = 0;
	connTypeCombo_->setCurrentIndex(connIdx);

	// Endpoint
	if (connType == QStringLiteral("wifi")) {
		const QString host = ex.value(QStringLiteral("wifiHost")).toString().trimmed();
		const int port = ex.value(QStringLiteral("wifiPort")).toInt(8080);
		if (!host.isEmpty()) {
			endpointEdit_->setText(QStringLiteral("%1:%2").arg(host).arg(port));
		} else {
			// Legacy fallback
			const QString ip = ex.value(QStringLiteral("ipAddress")).toString().trimmed();
			endpointEdit_->setText(ip.isEmpty() ? profile.serialPort : ip);
		}
	} else {
		endpointEdit_->setText(profile.serialPort);
	}
	updateEndpointPlaceholder();

	// Baud - try canonical then legacy
	const int baud = ex.value(QStringLiteral("serialBaud")).toInt(
		ex.value(QStringLiteral("baudRate")).toInt(115200));
	const QString baudStr = QString::number(baud > 0 ? baud : 115200);
	if (baudCombo_->findText(baudStr) < 0) baudCombo_->addItem(baudStr);
	baudCombo_->setCurrentText(baudStr);

	// Laser
	laserPowerSpin_->setValue(ex.value(QStringLiteral("laserPowerW")).toDouble(10.0));
	beamWidthSpin_->setValue(ex.value(QStringLiteral("beamWidthMm")).toDouble(0.1));
	feedRateSpin_->setValue(ex.value(QStringLiteral("defaultFeedRate")).toDouble(800.0));

	// Motion / Safety
	const int startFromVal = ex.value(QStringLiteral("startFrom")).toInt(
		int(laserapp::StartFrom::AbsoluteCoords));
	int originIdx = originCombo_->findData(startFromVal);
	if (originIdx < 0) originIdx = 0;
	originCombo_->setCurrentIndex(originIdx);

	invertYCheck_->setChecked(ex.value(QStringLiteral("invertY")).toBool(false));
	autoHomeCheck_->setChecked(ex.value(QStringLiteral("autoHomeAbsolute")).toBool(false));
	autoUnlockCheck_->setChecked(ex.value(QStringLiteral("autoUnlockAfterHome")).toBool(false));
}

ProfilesManager::MachineProfile MachineProfileEditor::collectProfile() const {
	ProfilesManager::MachineProfile profile;
	profile.name = nameEdit_->text().trimmed();
	profile.workspaceWidthMm = widthSpin_->value();
	profile.workspaceHeightMm = heightSpin_->value();

	QJsonObject ex;

	// Machine type
	ex.insert(QStringLiteral("machineType"), machineTypeCombo_->currentData().toString());

	// Connection
	const QString connType = connTypeCombo_->currentData().toString();
	ex.insert(QStringLiteral("connectionType"), connType);

	const QString endpoint = endpointEdit_->text().trimmed();
	if (connType == QStringLiteral("wifi")) {
		QString host = endpoint;
		int port = 8080;
		const int colon = endpoint.lastIndexOf(':');
		if (colon > 0) {
			host = endpoint.left(colon).trimmed();
			port = endpoint.mid(colon + 1).toInt();
			if (port <= 0) port = 8080;
		}
		ex.insert(QStringLiteral("wifiHost"), host);
		ex.insert(QStringLiteral("wifiPort"), port);
		ex.insert(QStringLiteral("ipAddress"), host); // legacy
		profile.serialPort = QStringLiteral("%1:%2").arg(host).arg(port);
	} else {
		profile.serialPort = endpoint;
		ex.insert(QStringLiteral("wifiHost"), QString());
		ex.insert(QStringLiteral("wifiPort"), 8080);
		ex.insert(QStringLiteral("ipAddress"), QString()); // legacy
	}

	// Baud (both canonical and legacy keys)
	const int baud = baudCombo_->currentText().toInt();
	ex.insert(QStringLiteral("serialBaud"), baud);
	ex.insert(QStringLiteral("baudRate"), baud); // legacy

	// Laser
	ex.insert(QStringLiteral("laserPowerW"), laserPowerSpin_->value());
	ex.insert(QStringLiteral("beamWidthMm"), beamWidthSpin_->value());
	ex.insert(QStringLiteral("defaultFeedRate"), feedRateSpin_->value());

	// Motion / Safety
	const int startFromVal = originCombo_->currentData().toInt();
	ex.insert(QStringLiteral("startFrom"), startFromVal);
	ex.insert(QStringLiteral("useAbsolute"),
			  startFromVal == int(laserapp::StartFrom::AbsoluteCoords));
	ex.insert(QStringLiteral("invertY"), invertYCheck_->isChecked());
	ex.insert(QStringLiteral("autoHomeAbsolute"), autoHomeCheck_->isChecked());
	ex.insert(QStringLiteral("autoUnlockAfterHome"), autoUnlockCheck_->isChecked());

	profile.extras = ex;
	return profile;
}

QString MachineProfileEditor::profileName() const {
	return nameEdit_->text().trimmed();
}
