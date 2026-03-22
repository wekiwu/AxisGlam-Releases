// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_profile_dialog.h"

#include "profiles_manager.h"
#include "machine_helpers.h"
#include "gcode_export.h"

#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QGroupBox>
#include <QFrame>
#include <QScreen>
#include <QGuiApplication>
#include <QIcon>
#include <QFont>
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPortInfo>
#endif

#if defined(LASERAPP_USE_ANDROID_SERIAL) && LASERAPP_USE_ANDROID_SERIAL
#include "android_usb_bridge.h"
#endif

bool editMachineProfileDialog(QWidget *parent, ProfilesManager::MachineProfile &mp) {
	QDialog dlg(parent);
	dlg.setWindowTitle(QStringLiteral("Machine Configuration"));
	dlg.setWindowIcon(QIcon());

	// Calculate dialog size based on available screen space with RDP safeguards
	int dialogWidth = 1100;   // Safe default
	int dialogHeight = 800;   // Safe default
	
	QScreen *screen = QGuiApplication::primaryScreen();
	if (screen) {
		QRect availableGeometry = screen->availableGeometry();
		// Validate geometry (RDP/virtualization can report invalid/extreme values)
		if (availableGeometry.width() > 1024 && availableGeometry.height() > 768) {
			dialogWidth = std::min(1200, static_cast<int>(availableGeometry.width() * 0.80));
			dialogHeight = std::min(880, static_cast<int>(availableGeometry.height() * 0.80));
		}
	}
	
	dlg.setMinimumWidth(1050);
	dlg.setMinimumHeight(750);
	dlg.resize(dialogWidth, dialogHeight);
	
	// Ensure dialog stays on screen
	QRect frameRect = dlg.frameGeometry();
	if (frameRect.right() > QGuiApplication::primaryScreen()->availableGeometry().right()) {
		frameRect.moveRight(QGuiApplication::primaryScreen()->availableGeometry().right());
	}
	if (frameRect.bottom() > QGuiApplication::primaryScreen()->availableGeometry().bottom()) {
		frameRect.moveBottom(QGuiApplication::primaryScreen()->availableGeometry().bottom());
	}
	dlg.move(frameRect.topLeft());
	
	dlg.setStyleSheet(
		"QDialog {"
		"  background-color: #1a1a1a;"
		"}"
	);

	auto *mainLayout = new QVBoxLayout(&dlg);
	mainLayout->setContentsMargins(22, 22, 22, 22);
	mainLayout->setSpacing(16);

	// Professional header with better styling
	auto *headerLabel = new QLabel(QStringLiteral("Machine Configuration"), &dlg);
	QFont headerFont = headerLabel->font();
	headerFont.setPointSize(headerFont.pointSize() + 4);
	headerFont.setBold(true);
	headerFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
	headerLabel->setFont(headerFont);
	headerLabel->setStyleSheet("color: #E0E0E0; margin-bottom: 6px;");
	mainLayout->addWidget(headerLabel);

	// Enhanced header separator
	auto *headerSep = new QFrame(&dlg);
	headerSep->setFrameShape(QFrame::HLine);
	headerSep->setFrameShadow(QFrame::Plain);
	headerSep->setStyleSheet("background-color: #2196F3; height: 2px;");
	headerSep->setLineWidth(2);
	mainLayout->addWidget(headerSep);
	mainLayout->addSpacing(8);

	mainLayout->addSpacing(8);

	// Scroll area for 2-column layout
	auto *scrollArea = new QScrollArea(&dlg);
	scrollArea->setWidgetResizable(true);
	scrollArea->setStyleSheet(
		"QScrollArea {"
		"  background-color: transparent;"
		"  border: none;"
		"}"
		"QScrollBar:vertical {"
		"  width: 12px;"
		"  background-color: #1a1a1a;"
		"  border: none;"
		"  margin: 0px 0px 0px 0px;"
		"}"
		"QScrollBar::handle:vertical {"
		"  background-color: #4A4A4A;"
		"  border-radius: 6px;"
		"  min-height: 30px;"
		"}"
		"QScrollBar::handle:vertical:hover {"
		"  background-color: #5A5A5A;"
		"}"
		"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
		"  border: none;"
		"  background: none;"
		"}"
	);
	
	auto *scrollWidget = new QWidget();
	auto *columnsLayout = new QHBoxLayout(scrollWidget);
	columnsLayout->setContentsMargins(0, 0, 0, 0);
	columnsLayout->setSpacing(22);

	// ==================== LEFT COLUMN ====================
	auto *leftColumnLayout = new QVBoxLayout();
	leftColumnLayout->setSpacing(16);
	leftColumnLayout->setContentsMargins(0, 0, 0, 0);

	// ========== IDENTITY SECTION (LEFT) ==========
	auto *identityGroup = new QGroupBox("Profile Identity", &dlg);
	QFont groupFont = identityGroup->font();
	groupFont.setBold(true);
	groupFont.setPointSize(groupFont.pointSize() + 1);
	identityGroup->setFont(groupFont);
	identityGroup->setStyleSheet(
		"QGroupBox {"
		"  color: #64B5F6;"
		"  border: 2px solid #1976D2;"
		"  border-radius: 8px;"
		"  margin-top: 12px;"
		"  padding-top: 12px;"
		"  padding-bottom: 8px;"
		"  background-color: #1e1e1e;"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 12px;"
		"  padding: 0 6px 0 6px;"
		"}"
	);
	auto *identityForm = new QFormLayout(identityGroup);
	identityForm->setSpacing(10);
	identityForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
	identityForm->setContentsMargins(12, 8, 12, 12);

	auto *nameEdit = new QLineEdit(&dlg);
	nameEdit->setText(mp.name);
	nameEdit->setToolTip("Unique name for this machine profile");
	nameEdit->setPlaceholderText("e.g., My CO2 Pro");
	nameEdit->setStyleSheet(
		"QLineEdit {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 4px;"
		"  padding: 8px 6px;"
		"  font-size: 10pt;"
		"}"
		"QLineEdit:focus {"
		"  border: 2px solid #2196F3;"
		"  background-color: #2a2a2a;"
		"}"
	);
	identityForm->addRow(QStringLiteral("Profile Name"), nameEdit);

	auto *typeCombo = new QComboBox(&dlg);
	typeCombo->setStyleSheet(
		"QComboBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 4px;"
		"  padding: 6px 8px;"
		"  font-size: 10pt;"
		"}"
		"QComboBox:focus {"
		"  border: 2px solid #2196F3;"
		"}"
		"QComboBox::drop-down {"
		"  border: none;"
		"  padding-right: 6px;"
		"}"
		"QComboBox::down-arrow {"
		"  image: none;"
		"  width: 0px;"
		"}"
		"QComboBox QAbstractItemView {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  selection-background-color: #1976D2;"
		"  selection-color: white;"
		"  border: 1px solid #404040;"
		"}"
	);
	// Add all machine types
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblLaser), QStringLiteral("grbl_laser"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblSpindle), QStringLiteral("grbl_spindle"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblBlade), QStringLiteral("grbl_blade"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::RuidaDsp), QStringLiteral("ruida_dsp"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::Moshiboard), QStringLiteral("moshiboard"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::NewlyDraw), QStringLiteral("newly_draw"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::K40), QStringLiteral("k40"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::GalvoEzcad), QStringLiteral("galvo_ezcad"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::GweikeFiber), QStringLiteral("gweike_fiber"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::Smoothie), QStringLiteral("smoothie"));
	typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::Industrial), QStringLiteral("industrial"));
	typeCombo->addItem(QStringLiteral("Centroid CNC"), QStringLiteral("centroid"));
	typeCombo->addItem(QStringLiteral("Rottler CNC"), QStringLiteral("rottler"));
	typeCombo->addItem(QStringLiteral("CNC Mill (5-Axis)"), QStringLiteral("cnc_mill_5axis"));
	typeCombo->addItem(QStringLiteral("CNC Mill (6-Axis)"), QStringLiteral("cnc_mill_6axis"));
	{
		const QString mt = mp.extras.value(QStringLiteral("machineType")).toString().trimmed().toLower();
		const int idx = mt.isEmpty() ? typeCombo->findData(QStringLiteral("grbl_laser")) : typeCombo->findData(mt);
		if (idx >= 0) typeCombo->setCurrentIndex(idx);
	}
	typeCombo->setToolTip("Laser controller type (determines communication protocol)");
	identityForm->addRow(QStringLiteral("Machine Type"), typeCombo);

	leftColumnLayout->addWidget(identityGroup);

	// ========== WORKSPACE SECTION (LEFT) ==========
	auto *workspaceGroup = new QGroupBox("Cutting Bed", &dlg);
	workspaceGroup->setFont(groupFont);
	workspaceGroup->setStyleSheet(
		"QGroupBox {"
		"  color: #81C784;"
		"  border: 2px solid #2E7D32;"
		"  border-radius: 8px;"
		"  margin-top: 12px;"
		"  padding-top: 12px;"
		"  padding-bottom: 8px;"
		"  background-color: #1e1e1e;"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 12px;"
		"  padding: 0 6px 0 6px;"
		"}"
	);
	auto *workspaceForm = new QFormLayout(workspaceGroup);
	workspaceForm->setSpacing(10);
	workspaceForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
	workspaceForm->setContentsMargins(12, 8, 12, 12);

	auto *wSpin = new QDoubleSpinBox(&dlg);
	wSpin->setRange(10.0, 100000.0);
	wSpin->setDecimals(1);
	wSpin->setSuffix(QStringLiteral(" mm"));
	wSpin->setValue(mp.workspaceWidthMm);
	wSpin->setToolTip("Maximum cutting width (X axis)");
	wSpin->setStyleSheet(
		"QDoubleSpinBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 4px;"
		"  padding: 6px;"
		"  font-size: 10pt;"
		"}"
		"QDoubleSpinBox:focus {"
		"  border: 2px solid #2196F3;"
		"}"
		"QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {"
		"  background-color: #2a2a2a;"
		"  border: none;"
		"  width: 20px;"
		"}"
		"QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover {"
		"  background-color: #3a3a3a;"
		"}"
	);

	auto *hSpin = new QDoubleSpinBox(&dlg);
	hSpin->setRange(10.0, 100000.0);
	hSpin->setDecimals(1);
	hSpin->setSuffix(QStringLiteral(" mm"));
	hSpin->setValue(mp.workspaceHeightMm);
	hSpin->setToolTip("Maximum cutting height (Y axis)");
	hSpin->setStyleSheet(wSpin->styleSheet());

	auto *wLabel = new QLabel(QStringLiteral("Width"), &dlg);
	wLabel->setStyleSheet("color: #BDBDBD;");
	auto *hLabel = new QLabel(QStringLiteral("Height"), &dlg);
	hLabel->setStyleSheet("color: #BDBDBD;");
	
	auto *sizeLayout = new QHBoxLayout();
	sizeLayout->setContentsMargins(0, 0, 0, 0);
	sizeLayout->setSpacing(8);
	sizeLayout->addWidget(wLabel, 0);
	sizeLayout->addWidget(wSpin, 1);
	sizeLayout->addWidget(hLabel, 0);
	sizeLayout->addWidget(hSpin, 1);
	workspaceForm->addRow(QStringLiteral("Bed Dimensions"), sizeLayout);

	leftColumnLayout->addWidget(workspaceGroup);

	// ========== CONNECTION SECTION (LEFT) ==========
	auto *connGroup = new QGroupBox("Connection", &dlg);
	connGroup->setFont(groupFont);
	connGroup->setStyleSheet(
		"QGroupBox {"
		"  color: #CE93D8;"
		"  border: 2px solid #7B1FA2;"
		"  border-radius: 8px;"
		"  margin-top: 12px;"
		"  padding-top: 12px;"
		"  padding-bottom: 8px;"
		"  background-color: #1e1e1e;"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 12px;"
		"  padding: 0 6px 0 6px;"
		"}"
	);
	auto *connForm = new QFormLayout(connGroup);
	connForm->setSpacing(10);
	connForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
	connForm->setContentsMargins(12, 8, 12, 12);

	// Connection type selector
	auto *connTypeCombo = new QComboBox(&dlg);
	connTypeCombo->addItem(QStringLiteral("Serial Port"), QStringLiteral("serial"));
	connTypeCombo->addItem(QStringLiteral("Network (IP/Port)"), QStringLiteral("network"));
	connTypeCombo->setToolTip("Choose connection method");
	connTypeCombo->setStyleSheet(typeCombo->styleSheet());

	// Serial connection widgets
	auto *serialPortCombo = new QComboBox(&dlg);
	serialPortCombo->addItem(QStringLiteral("(Auto-detect)"), QString());
	#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT && !defined(__ANDROID__)
	for (const auto &port : QSerialPortInfo::availablePorts()) {
		serialPortCombo->addItem(port.portName(), port.portName());
	}
	#elif defined(LASERAPP_USE_ANDROID_SERIAL) && LASERAPP_USE_ANDROID_SERIAL
	for (const auto &deviceId : laserapp::AndroidUsbSerialBridge::listDeviceIds()) {
		serialPortCombo->addItem(deviceId, deviceId);
	}
	#endif
	if (!mp.serialPort.isEmpty() && mp.serialPort.length() <= 10) {
		const int idx = serialPortCombo->findData(mp.serialPort);
		if (idx >= 0) serialPortCombo->setCurrentIndex(idx);
	}
	serialPortCombo->setToolTip("Physical serial port (COM3, ttyUSB0, etc.)");
	serialPortCombo->setStyleSheet(typeCombo->styleSheet());

	auto *baudCombo = new QComboBox(&dlg);
	baudCombo->addItem(QStringLiteral("9600"), 9600);
	baudCombo->addItem(QStringLiteral("19200"), 19200);
	baudCombo->addItem(QStringLiteral("38400"), 38400);
	baudCombo->addItem(QStringLiteral("57600"), 57600);
	baudCombo->addItem(QStringLiteral("115200"), 115200);
	baudCombo->setCurrentIndex(4); // Default to 115200
	baudCombo->setToolTip("Baud rate (GRBL default is 115200)");
	baudCombo->setStyleSheet(typeCombo->styleSheet());

	auto *portLabel = new QLabel(QStringLiteral("Port:"), &dlg);
	portLabel->setStyleSheet("color: #BDBDBD;");
	auto *baudLabel = new QLabel(QStringLiteral("Baud:"), &dlg);
	baudLabel->setStyleSheet("color: #BDBDBD;");

	auto *serialLayout = new QHBoxLayout();
	serialLayout->setContentsMargins(0, 0, 0, 0);
	serialLayout->setSpacing(6);
	serialLayout->addWidget(portLabel, 0);
	serialLayout->addWidget(serialPortCombo, 1);
	serialLayout->addWidget(baudLabel, 0);
	serialLayout->addWidget(baudCombo, 0);

	// Network connection widgets
	auto *ipEdit = new QLineEdit(&dlg);
	ipEdit->setPlaceholderText(QStringLiteral("192.168.1.50"));
	ipEdit->setToolTip("Machine device IP address");
	ipEdit->setMaximumWidth(200);
	ipEdit->setStyleSheet(nameEdit->styleSheet());
	if (!mp.serialPort.isEmpty() && mp.serialPort.contains(QStringLiteral("."))) {
		const int colonIdx = mp.serialPort.indexOf(":");
		ipEdit->setText(colonIdx >= 0 ? mp.serialPort.left(colonIdx) : mp.serialPort);
	}

	auto *portSpinEdit = new QSpinBox(&dlg);
	portSpinEdit->setRange(1, 65535);
	portSpinEdit->setValue(5000); // Default Ruida port
	portSpinEdit->setToolTip("Network port (use 5000 for Ruida)");
	portSpinEdit->setMaximumWidth(120);
	portSpinEdit->setStyleSheet(
		"QSpinBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 4px;"
		"  padding: 6px;"
		"  font-size: 10pt;"
		"}"
		"QSpinBox:focus {"
		"  border: 2px solid #2196F3;"
		"}"
		"QSpinBox::up-button, QSpinBox::down-button {"
		"  background-color: #2a2a2a;"
		"  border: none;"
		"  width: 20px;"
		"}"
	);
	if (!mp.serialPort.isEmpty() && mp.serialPort.contains(QStringLiteral(":"))) {
		const int colonIdx = mp.serialPort.indexOf(":");
		if (colonIdx >= 0) {
			portSpinEdit->setValue(mp.serialPort.mid(colonIdx + 1).toInt());
		}
	}

	auto *ipLabel = new QLabel(QStringLiteral("IP:"), &dlg);
	ipLabel->setStyleSheet("color: #BDBDBD;");
	auto *portLabel2 = new QLabel(QStringLiteral("Port:"), &dlg);
	portLabel2->setStyleSheet("color: #BDBDBD;");

	auto *networkLayout = new QHBoxLayout();
	networkLayout->setContentsMargins(0, 0, 0, 0);
	networkLayout->setSpacing(6);
	networkLayout->addWidget(ipLabel, 0);
	networkLayout->addWidget(ipEdit, 1);
	networkLayout->addWidget(portLabel2, 0);
	networkLayout->addWidget(portSpinEdit, 0);

	// Determine initial connection type from serialPort field
	const bool isNetworkConn = !mp.serialPort.isEmpty() && mp.serialPort.contains(QStringLiteral("."));
	connTypeCombo->setCurrentIndex(isNetworkConn ? 1 : 0);

	connForm->addRow(QStringLiteral("Type"), connTypeCombo);
	connForm->addRow(QString(), serialLayout);
	connForm->addRow(QString(), networkLayout);

	// Toggle visibility based on connection type
	auto updateConnUI = [serialLayout, networkLayout, connTypeCombo]() {
		const bool isSerial = connTypeCombo->currentData().toString() == QStringLiteral("serial");
		for (int i = 0; i < serialLayout->count(); ++i) {
			if (auto *w = serialLayout->itemAt(i)->widget()) w->setVisible(isSerial);
		}
		for (int i = 0; i < networkLayout->count(); ++i) {
			if (auto *w = networkLayout->itemAt(i)->widget()) w->setVisible(!isSerial);
		}
	};
	updateConnUI();
	QObject::connect(connTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [updateConnUI](int) { updateConnUI(); });

	leftColumnLayout->addWidget(connGroup);
	leftColumnLayout->addStretch();

	columnsLayout->addLayout(leftColumnLayout, 1);

	// ==================== RIGHT COLUMN ====================
	auto *rightColumnLayout = new QVBoxLayout();
	rightColumnLayout->setSpacing(14);

	// ========== LASER/OPTICAL SECTION (RIGHT) ==========
	auto *opticalGroup = new QGroupBox("Laser & Optics", &dlg);
	opticalGroup->setFont(groupFont);
	opticalGroup->setStyleSheet(
		"QGroupBox {"
		"  color: #FFB74D;"
		"  border: 2px solid #F57C00;"
		"  border-radius: 8px;"
		"  margin-top: 12px;"
		"  padding-top: 12px;"
		"  padding-bottom: 8px;"
		"  background-color: #1e1e1e;"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 12px;"
		"  padding: 0 6px 0 6px;"
		"}"
	);
	auto *opticalForm = new QFormLayout(opticalGroup);
	opticalForm->setSpacing(10);
	opticalForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
	opticalForm->setContentsMargins(12, 8, 12, 12);

	auto *laserWatts = new QSpinBox(&dlg);
	laserWatts->setRange(0, 500);
	laserWatts->setSuffix(QStringLiteral(" W"));
	laserWatts->setValue(std::max(0, mp.extras.value(QStringLiteral("laserWatts")).toInt(0)));
	laserWatts->setToolTip("Laser power output (0 = unknown/not specified)");
	laserWatts->setStyleSheet(
		"QSpinBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 4px;"
		"  padding: 6px;"
		"  font-size: 10pt;"
		"}"
		"QSpinBox:focus {"
		"  border: 2px solid #2196F3;"
		"}"
		"QSpinBox::up-button, QSpinBox::down-button {"
		"  background-color: #2a2a2a;"
		"  border: none;"
		"  width: 20px;"
		"}"
	);

	auto *lensEdit = new QLineEdit(&dlg);
	lensEdit->setPlaceholderText(QStringLiteral("e.g., 2in, 4in, diode"));
	lensEdit->setText(mp.extras.value(QStringLiteral("lens")).toString());
	lensEdit->setToolTip("Focal length or type of lens (for reference)");
	lensEdit->setStyleSheet(nameEdit->styleSheet());

	auto *beamW = new QDoubleSpinBox(&dlg);
	beamW->setRange(0.0, 50.0);
	beamW->setDecimals(3);
	beamW->setSuffix(QStringLiteral(" mm"));
	beamW->setValue(std::max(0.0, mp.extras.value(QStringLiteral("beamWidthMm")).toDouble(0.0)));
	beamW->setToolTip("Spot size diameter at focus");
	beamW->setStyleSheet(wSpin->styleSheet());

	opticalForm->addRow(QStringLiteral("Laser Power"), laserWatts);
	opticalForm->addRow(QStringLiteral("Lens Type"), lensEdit);
	opticalForm->addRow(QStringLiteral("Beam Width"), beamW);

	rightColumnLayout->addWidget(opticalGroup);

	// ========== OPERATIONS SECTION (RIGHT) ==========
	auto *opsGroup = new QGroupBox("Cutting Parameters", &dlg);
	opsGroup->setFont(groupFont);
	opsGroup->setStyleSheet(
		"QGroupBox {"
		"  color: #BA68C8;"
		"  border: 2px solid #8E24AA;"
		"  border-radius: 8px;"
		"  margin-top: 12px;"
		"  padding-top: 12px;"
		"  padding-bottom: 8px;"
		"  background-color: #1e1e1e;"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 12px;"
		"  padding: 0 6px 0 6px;"
		"}"
	);
	auto *opsForm = new QFormLayout(opsGroup);
	opsForm->setSpacing(10);
	opsForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
	opsForm->setContentsMargins(12, 8, 12, 12);

	auto *defaultPower = new QSpinBox(&dlg);
	defaultPower->setRange(0, 100000);
	defaultPower->setValue(std::max(0, mp.extras.value(QStringLiteral("defaultPowerS")).toInt(1000)));
	defaultPower->setToolTip("Default S value (0-255 or 0-1000 depending on controller)");
	defaultPower->setStyleSheet(laserWatts->styleSheet());

	auto *defaultFeed = new QDoubleSpinBox(&dlg);
	defaultFeed->setRange(1.0, 50000.0);
	defaultFeed->setDecimals(1);
	defaultFeed->setSuffix(QStringLiteral(" mm/min"));
	defaultFeed->setValue(std::max(1.0, mp.extras.value(QStringLiteral("defaultFeedMmPerMin")).toDouble(800.0)));
	defaultFeed->setToolTip("Default cutting speed");
	defaultFeed->setStyleSheet(wSpin->styleSheet());

	auto *rapid = new QDoubleSpinBox(&dlg);
	rapid->setRange(1.0, 50000.0);
	rapid->setDecimals(1);
	rapid->setSuffix(QStringLiteral(" mm/min"));
	rapid->setValue(std::max(1.0, mp.extras.value(QStringLiteral("rapidMmPerMin")).toDouble(3000.0)));
	rapid->setToolTip("Non-cutting movement speed (rapids)");
	rapid->setStyleSheet(wSpin->styleSheet());

	opsForm->addRow(QStringLiteral("Default Power (S)"), defaultPower);
	opsForm->addRow(QStringLiteral("Feed Rate"), defaultFeed);
	opsForm->addRow(QStringLiteral("Rapid Rate"), rapid);

	auto *invertY = new QCheckBox(QStringLiteral("Invert Y axis (flip vertically)"), &dlg);
	invertY->setChecked(mp.extras.contains(QStringLiteral("invertY")) ? mp.extras.value(QStringLiteral("invertY")).toBool() : true);
	invertY->setToolTip("Enable if SVG Y-down needs to be flipped to machine coordinates");
	invertY->setStyleSheet(
		"QCheckBox {"
		"  color: #E0E0E0;"
		"  font-size: 10pt;"
		"}"
		"QCheckBox::indicator {"
		"  width: 18px;"
		"  height: 18px;"
		"  border: 1px solid #404040;"
		"  border-radius: 3px;"
		"  background-color: #242424;"
		"}"
		"QCheckBox::indicator:hover {"
		"  border: 1px solid #2196F3;"
		"}"
		"QCheckBox::indicator:checked {"
		"  background-color: #2196F3;"
		"  image: url(checked);"
		"}"
	);
	opsForm->addRow(QString(), invertY);

	auto *useAbs = new QCheckBox(QStringLiteral("Use absolute coordinates (G90)"), &dlg);
	useAbs->setChecked(mp.extras.contains(QStringLiteral("useAbsolute")) ? mp.extras.value(QStringLiteral("useAbsolute")).toBool() : true);
	useAbs->setToolTip("Use absolute positioning instead of incremental (G91)");
	useAbs->setStyleSheet(invertY->styleSheet());
	opsForm->addRow(QString(), useAbs);

	rightColumnLayout->addWidget(opsGroup);
	rightColumnLayout->addStretch();

	columnsLayout->addLayout(rightColumnLayout, 1);

	scrollArea->setWidget(scrollWidget);
	mainLayout->addWidget(scrollArea, 1);

	// Separator before buttons
	auto *buttonSep = new QFrame(&dlg);
	buttonSep->setFrameShape(QFrame::HLine);
	buttonSep->setFrameShadow(QFrame::Plain);
	buttonSep->setStyleSheet("background-color: #333333;");
	buttonSep->setLineWidth(1);
	mainLayout->addWidget(buttonSep, 0);
	mainLayout->addSpacing(12);

	// ========== BUTTONS ==========
	auto *buttonLayout = new QHBoxLayout();
	buttonLayout->setContentsMargins(0, 0, 0, 0);
	buttonLayout->setSpacing(10);
	buttonLayout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	buttons->setStyleSheet(
		"QDialogButtonBox {"
		"  background-color: transparent;"
		"  padding: 0px;"
		"  spacing: 10px;"
		"}"
		"QPushButton {"
		"  background-color: #2E7D32;"
		"  color: white;"
		"  border: none;"
		"  border-radius: 6px;"
		"  font-weight: bold;"
		"  padding: 12px 32px;"
		"  font-size: 11pt;"
		"  min-width: 100px;"
		"  min-height: 40px;"
		"}"
		"QPushButton:hover {"
		"  background-color: #1B5E20;"
		"}"
		"QPushButton:pressed {"
		"  background-color: #0D3818;"
		"}"
	);
	buttonLayout->addWidget(buttons);
	mainLayout->addLayout(buttonLayout, 0);

	// Update enabled/visible based on machine type
	auto updateUIForType = [&]() {
		const QString mt = typeCombo->currentData().toString();
		const bool isLaser = (mt == QStringLiteral("grbl_laser") || mt == QStringLiteral("ruida_dsp") || 
			mt == QStringLiteral("moshiboard") || mt == QStringLiteral("newly_draw") || 
			mt == QStringLiteral("k40") || mt == QStringLiteral("galvo_ezcad"));
		laserWatts->setEnabled(isLaser);
	};

	QObject::connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { updateUIForType(); });
	updateUIForType();

	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return false;
	}



// ========== SAVE VALUES ==========
	mp.name = nameEdit->text().trimmed();
	mp.workspaceWidthMm = std::max(10.0, wSpin->value());

	mp.workspaceHeightMm = std::max(10.0, hSpin->value());

	// Save connection settings
	if (connTypeCombo->currentData().toString() == QStringLiteral("serial")) {
		mp.serialPort = serialPortCombo->currentData().toString().trimmed();
	} else {
		const QString ip = ipEdit->text().trimmed();
		const int port = portSpinEdit->value();
		mp.serialPort = ip.isEmpty() ? QString() : (ip + QStringLiteral(":") + QString::number(port));
	}

	mp.extras.insert(QStringLiteral("machineType"), typeCombo->currentData().toString());

	{

		const QString lens = lensEdit->text().trimmed();

		if (lens.isEmpty()) mp.extras.remove(QStringLiteral("lens"));

		else mp.extras.insert(QStringLiteral("lens"), lens);

	}

	{

		const double bw = beamW->value();

		if (bw <= 0.0) mp.extras.remove(QStringLiteral("beamWidthMm"));

		else mp.extras.insert(QStringLiteral("beamWidthMm"), bw);

	}

	mp.extras.insert(QStringLiteral("invertY"), invertY->isChecked());

	mp.extras.insert(QStringLiteral("defaultPowerS"), std::max(0, defaultPower->value()));

	mp.extras.insert(QStringLiteral("defaultFeedMmPerMin"), std::max(1.0, defaultFeed->value()));

	mp.extras.insert(QStringLiteral("rapidMmPerMin"), std::max(1.0, rapid->value()));

	mp.extras.insert(QStringLiteral("useAbsolute"), useAbs->isChecked());

	if (typeCombo->currentData().toString() == QStringLiteral("grbl_laser")) {

		if (laserWatts->value() > 0) mp.extras.insert(QStringLiteral("laserWatts"), laserWatts->value());

		else mp.extras.remove(QStringLiteral("laserWatts"));

	} else {

		mp.extras.remove(QStringLiteral("laserWatts"));

	}

	return !mp.name.isEmpty();

}
