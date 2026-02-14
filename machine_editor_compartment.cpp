#include "machine_editor_compartment.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#if !defined(__ANDROID__)
#include <QSerialPortInfo>
#endif

MachineEditorCompartment::MachineEditorCompartment(QWidget *parent)
	: CanvasCompartment(parent), isNewMachine_(false) {
	setCompartmentStyle("MACHINE EDITOR", QColor(102, 187, 106), 420, 520);
	createContent();
}

MachineEditorCompartment::~MachineEditorCompartment() {
}

void MachineEditorCompartment::createContent() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	auto *formLayout = new QFormLayout();
	formLayout->setSpacing(8);
	formLayout->setContentsMargins(0, 0, 0, 0);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

	const QString inputStyle = 
		"QLineEdit, QComboBox, QDoubleSpinBox { "
		"background-color: rgba(0,0,0,0.4); color: rgba(200,200,210,0.95); "
		"border: 1px solid rgba(102,187,106,0.2); border-radius: 4px; "
		"padding: 6px; font-size: 9pt; min-height: 24px; }"
		"QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus { "
		"border-color: rgba(102,187,106,0.5); background-color: rgba(0,0,0,0.5); }"
		"QComboBox::drop-down { border: none; width: 20px; }"
		"QComboBox::down-arrow { image: url(:/icons/arrow-down.svg); width: 10px; }";

	const QString labelStyle = 
		"QLabel { color: rgba(180,190,200,0.9); font-size: 9pt; font-weight: 500; }";

	// Machine Name
	auto *nameLabel = new QLabel("Machine Name:");
	nameLabel->setStyleSheet(labelStyle);
	editName_ = new QLineEdit();
	editName_->setStyleSheet(inputStyle);
	editName_->setPlaceholderText("e.g., My Laser Cutter");
	formLayout->addRow(nameLabel, editName_);

	// Machine Type
	auto *typeLabel = new QLabel("Machine Type:");
	typeLabel->setStyleSheet(labelStyle);
	editType_ = new QComboBox();
	editType_->setStyleSheet(inputStyle);
	editType_->addItem("GRBL Laser", "grbl_laser");
	editType_->addItem("Ruida DSP", "ruida_dsp");
	editType_->addItem("K40", "k40");
	formLayout->addRow(typeLabel, editType_);

	// Workspace dimensions
	auto *workspaceLabel = new QLabel("Workspace:");
	workspaceLabel->setStyleSheet(labelStyle);
	auto *bedLayout = new QHBoxLayout();
	bedLayout->setSpacing(6);
	
	editWidth_ = new QDoubleSpinBox();
	editWidth_->setStyleSheet(inputStyle);
	editWidth_->setRange(50, 10000);
	editWidth_->setDecimals(1);
	editWidth_->setSuffix(" mm");
	editWidth_->setValue(400);
	
	auto *xLabel = new QLabel("×");
	xLabel->setStyleSheet("color: rgba(150,160,170,0.7); font-size: 10pt;");
	
	editHeight_ = new QDoubleSpinBox();
	editHeight_->setStyleSheet(inputStyle);
	editHeight_->setRange(50, 10000);
	editHeight_->setDecimals(1);
	editHeight_->setSuffix(" mm");
	editHeight_->setValue(400);
	
	bedLayout->addWidget(editWidth_);
	bedLayout->addWidget(xLabel);
	bedLayout->addWidget(editHeight_);
	formLayout->addRow(workspaceLabel, bedLayout);

	// Connection Type
	auto *connLabel = new QLabel("Connection:");
	connLabel->setStyleSheet(labelStyle);
	editConnType_ = new QComboBox();
	editConnType_->setStyleSheet(inputStyle);
	editConnType_->addItem("Serial", "serial");
	editConnType_->addItem("Network", "network");
	connect(editConnType_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &MachineEditorCompartment::onConnectionTypeChanged);
	formLayout->addRow(connLabel, editConnType_);

	// Serial Port (visible when Serial selected)
	auto *portLabel = new QLabel("Serial Port:");
	portLabel->setStyleSheet(labelStyle);
	portLabel->setObjectName("serialPortLabel");
	editSerialPortCombo_ = new QComboBox();
	editSerialPortCombo_->setStyleSheet(inputStyle);
	editSerialPortCombo_->setObjectName("serialPortCombo");
	
	// Populate serial ports
#if !defined(__ANDROID__)
	auto ports = QSerialPortInfo::availablePorts();
	for (const auto &port : ports) {
		editSerialPortCombo_->addItem(QString("%1 (%2)").arg(port.portName(), port.description()), port.portName());
	}
	if (editSerialPortCombo_->count() == 0) {
		editSerialPortCombo_->addItem("No ports detected", "");
	}
#else
	editSerialPortCombo_->addItem("Serial ports unavailable on Android", "");
#endif
	formLayout->addRow(portLabel, editSerialPortCombo_);

	// IP Address (visible when Network selected)
	auto *ipLabel = new QLabel("IP Address:");
	ipLabel->setStyleSheet(labelStyle);
	ipLabel->setObjectName("ipAddressLabel");
	ipLabel->setVisible(false);
	editIpAddress_ = new QLineEdit();
	editIpAddress_->setStyleSheet(inputStyle);
	editIpAddress_->setPlaceholderText("e.g., 192.168.1.100");
	editIpAddress_->setObjectName("ipAddressInput");
	editIpAddress_->setVisible(false);
	formLayout->addRow(ipLabel, editIpAddress_);

	// Baud Rate
	auto *baudLabel = new QLabel("Baud Rate:");
	baudLabel->setStyleSheet(labelStyle);
	editBaud_ = new QComboBox();
	editBaud_->setStyleSheet(inputStyle);
	editBaud_->addItems({"9600", "19200", "38400", "57600", "115200", "230400", "250000"});
	editBaud_->setCurrentText("115200");
	formLayout->addRow(baudLabel, editBaud_);

	// Laser Power
	auto *powerLabel = new QLabel("Laser Power:");
	powerLabel->setStyleSheet(labelStyle);
	editLaserPower_ = new QDoubleSpinBox();
	editLaserPower_->setStyleSheet(inputStyle);
	editLaserPower_->setRange(0.1, 1000);
	editLaserPower_->setDecimals(1);
	editLaserPower_->setSuffix(" W");
	editLaserPower_->setValue(10.0);
	formLayout->addRow(powerLabel, editLaserPower_);

	// Beam Width
	auto *beamLabel = new QLabel("Beam Width:");
	beamLabel->setStyleSheet(labelStyle);
	editBeamWidth_ = new QDoubleSpinBox();
	editBeamWidth_->setStyleSheet(inputStyle);
	editBeamWidth_->setRange(0.01, 10);
	editBeamWidth_->setDecimals(3);
	editBeamWidth_->setSuffix(" mm");
	editBeamWidth_->setValue(0.100);
	formLayout->addRow(beamLabel, editBeamWidth_);

	// Feed Rate
	auto *feedLabel = new QLabel("Feed Rate:");
	feedLabel->setStyleSheet(labelStyle);
	editFeedRate_ = new QDoubleSpinBox();
	editFeedRate_->setStyleSheet(inputStyle);
	editFeedRate_->setRange(1, 100000);
	editFeedRate_->setDecimals(0);
	editFeedRate_->setSuffix(" mm/min");
	editFeedRate_->setValue(800);
	formLayout->addRow(feedLabel, editFeedRate_);

	mainLayout->addLayout(formLayout);
	mainLayout->addStretch();

	// Action buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(8);

	saveBtn_ = new QPushButton("✓ Save Changes");
	saveBtn_->setMinimumHeight(36);
	saveBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(102,187,106,0.2); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.4); border-radius: 4px; "
		"font-weight: 700; font-size: 9pt; padding: 8px 16px; }"
		"QPushButton:hover { background-color: rgba(102,187,106,0.3); border-color: #66BB6A; }"
		"QPushButton:pressed { background-color: rgba(102,187,106,0.4); }"
	);
	connect(saveBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onSaveChanges);

	cancelBtn_ = new QPushButton("✖ Cancel");
	cancelBtn_->setMinimumHeight(36);
	cancelBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(239,83,80,0.15); color: #EF5350; "
		"border: 1px solid rgba(239,83,80,0.3); border-radius: 4px; "
		"font-weight: 600; font-size: 9pt; padding: 8px 16px; }"
		"QPushButton:hover { background-color: rgba(239,83,80,0.25); border-color: #EF5350; }"
		"QPushButton:pressed { background-color: rgba(239,83,80,0.35); }"
	);
	connect(cancelBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onCancelChanges);

	btnLayout->addWidget(saveBtn_);
	btnLayout->addWidget(cancelBtn_);
	mainLayout->addLayout(btnLayout);
}

void MachineEditorCompartment::onConnectionTypeChanged(int index) {
	updateConnectionFields();
}

void MachineEditorCompartment::updateConnectionFields() {
	QString connType = editConnType_->currentData().toString();
	bool isSerial = (connType == "serial");
	
	// Find labels by object name
	QLabel *serialPortLabel = this->findChild<QLabel*>("serialPortLabel");
	QLabel *ipAddressLabel = this->findChild<QLabel*>("ipAddressLabel");
	
	// Show/hide based on connection type
	if (serialPortLabel) serialPortLabel->setVisible(isSerial);
	if (editSerialPortCombo_) editSerialPortCombo_->setVisible(isSerial);
	
	if (ipAddressLabel) ipAddressLabel->setVisible(!isSerial);
	if (editIpAddress_) editIpAddress_->setVisible(!isSerial);
}

void MachineEditorCompartment::loadMachine(const QString &machineName) {
	isNewMachine_ = false;
	editingMachineName_ = machineName;
	auto profile = ProfilesManager::instance().machineByName(machineName);
	editSnapshot_ = profile;
	loadFormFromProfile(profile);
	// Title is set in header during compartment style initialization
}

void MachineEditorCompartment::newMachine() {
	isNewMachine_ = true;
	editingMachineName_ = "";
	editSnapshot_ = ProfilesManager::MachineProfile();
	editSnapshot_.workspaceWidthMm = 400;
	editSnapshot_.workspaceHeightMm = 400;
	loadFormFromProfile(editSnapshot_);
	editName_->setText("");
	editName_->setPlaceholderText("Enter machine name");
	// Title is set in header during compartment style initialization
}

void MachineEditorCompartment::setPrefilledData(const QString &name, const QString &type, const QString &port) {
	isNewMachine_ = true;
	editingMachineName_ = "";
	editSnapshot_ = ProfilesManager::MachineProfile();
	editSnapshot_.workspaceWidthMm = 400;
	editSnapshot_.workspaceHeightMm = 400;
	
	editName_->setText(name);
	
	for (int i = 0; i < editType_->count(); ++i) {
		if (editType_->itemData(i).toString() == type) {
			editType_->setCurrentIndex(i);
			break;
		}
	}
	
	if (!port.isEmpty()) {
		const bool isNetwork = port.contains(".") || port.contains(":");
		if (isNetwork) {
			editConnType_->setCurrentIndex(1); // Network
			QString host = port;
			const int colonIdx = port.indexOf(":");
			if (colonIdx > 0) {
				host = port.left(colonIdx);
			}
			editIpAddress_->setText(host);
		} else {
			editConnType_->setCurrentIndex(0); // Serial
			for (int i = 0; i < editSerialPortCombo_->count(); ++i) {
				if (editSerialPortCombo_->itemData(i).toString() == port) {
					editSerialPortCombo_->setCurrentIndex(i);
					break;
				}
			}
		}
	}
	
	updateConnectionFields();
	// Title is set in header during compartment style initialization
}

void MachineEditorCompartment::loadFormFromProfile(const ProfilesManager::MachineProfile &profile) {
	editName_->setText(profile.name);
	
	QString machineType = profile.extras.value("machineType").toString("grbl_laser");
	for (int i = 0; i < editType_->count(); ++i) {
		if (editType_->itemData(i).toString() == machineType) {
			editType_->setCurrentIndex(i);
			break;
		}
	}
	
	editWidth_->setValue(profile.workspaceWidthMm);
	editHeight_->setValue(profile.workspaceHeightMm);
	
	// Connection type
	if (!profile.serialPort.isEmpty()) {
		editConnType_->setCurrentIndex(0); // Serial
		for (int i = 0; i < editSerialPortCombo_->count(); ++i) {
			if (editSerialPortCombo_->itemData(i).toString().contains(profile.serialPort)) {
				editSerialPortCombo_->setCurrentIndex(i);
				break;
			}
		}
	} else if (!profile.extras.value("ipAddress").toString().isEmpty()) {
		editConnType_->setCurrentIndex(1); // Network
		editIpAddress_->setText(profile.extras.value("ipAddress").toString());
	}
	
	QString baudStr = QString::number(profile.extras.value("baudRate").toInt(115200));
	editBaud_->setCurrentText(baudStr);
	editLaserPower_->setValue(profile.extras.value("laserPowerW").toDouble());
	editBeamWidth_->setValue(profile.extras.value("beamWidthMm").toDouble());
	editFeedRate_->setValue(profile.extras.value("defaultFeedRate").toDouble());
	
	updateConnectionFields();
}

void MachineEditorCompartment::onSaveChanges() {
	QString name = editName_->text().trimmed();
	if (name.isEmpty()) {
		QMessageBox::warning(this, "Invalid Name", "Machine name cannot be empty.");
		return;
	}
	
	ProfilesManager::MachineProfile profile;
	profile.name = name;
	profile.workspaceWidthMm = editWidth_->value();
	profile.workspaceHeightMm = editHeight_->value();
	profile.extras["baudRate"] = editBaud_->currentText().toInt();
	
	QString connType = editConnType_->currentData().toString();
	if (connType == "serial") {
		profile.serialPort = editSerialPortCombo_->currentData().toString();
	} else {
		profile.extras["ipAddress"] = editIpAddress_->text().trimmed();
	}
	
	profile.extras["machineType"] = editType_->currentData().toString();
	profile.extras["laserPowerW"] = editLaserPower_->value();
	profile.extras["beamWidthMm"] = editBeamWidth_->value();
	profile.extras["defaultFeedRate"] = editFeedRate_->value();
	
	// Save to ProfilesManager
	if (isNewMachine_) {
		ProfilesManager::instance().addMachine(profile);
	} else {
		if (!editingMachineName_.isEmpty() && editingMachineName_ != name) {
			ProfilesManager::instance().removeMachine(editingMachineName_);
		}
		ProfilesManager::instance().addMachine(profile);
	}
	
	emit machinesSaved(name);
	hide();
}

void MachineEditorCompartment::onCancelChanges() {
	emit editCancelled();
	hide();
}
