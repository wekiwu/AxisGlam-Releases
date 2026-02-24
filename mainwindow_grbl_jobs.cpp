#include "mainwindow.h"
#include "grbl_controller.h"
#include "grbl_auto_detector.h"
#include "machine_manager_compartment.h"
#include <QSerialPort>
#include <QSerialPortInfo>
#include "laser_controller.h"
#include "machine_helpers.h"
#include "machine_profile_editor.h"
#include "ruida_controller.h"
#include "smoothie_controller.h"
#include "controller_registry.h"
#include "gcode_parser.h"
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QGraphicsDropShadowEffect>
#include "galvo_controller.h"
#include <QScrollBar>
#include <QActionGroup>
#include "network_helpers.h"
#include <QFormLayout>
#include "industrial_controller.h"
#include "fleet_manager.h"
#include "machine_session.h"
#include <QString>
#include <QTimer>
#include <QFile>
#include <QSaveFile>
#include "load_image_from_href.h"
#include "raster_toolchain.h"
#include "data_uri_utils.h"


struct EstimateResult {
	GcodeEstimate estimate;
	QVector<GcodePreviewSegment> segs;
	QRectF bounds;
	bool hasBounds = false;
};
	static bool editMachineProfileDialog(QWidget *parent, ProfilesManager::MachineProfile &mp) {
		QDialog dlg(parent);
		dlg.setWindowTitle(QStringLiteral("⚙️ Machine Configuration"));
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
		auto *headerLabel = new QLabel(QStringLiteral("⚙️ Machine Configuration"), &dlg);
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
		auto *identityGroup = new QGroupBox("👤 Profile Identity", &dlg);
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
		typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::Smoothie), QStringLiteral("smoothie"));
		typeCombo->addItem(machineTypeDisplayName(laserapp::MachineType::Industrial), QStringLiteral("industrial"));
		{
			const QString mt = mp.extras.value(QStringLiteral("machineType")).toString().trimmed().toLower();
			const int idx = mt.isEmpty() ? typeCombo->findData(QStringLiteral("grbl_laser")) : typeCombo->findData(mt);
			if (idx >= 0) typeCombo->setCurrentIndex(idx);
		}
		typeCombo->setToolTip("Laser controller type (determines communication protocol)");
		identityForm->addRow(QStringLiteral("Machine Type"), typeCombo);

		leftColumnLayout->addWidget(identityGroup);

		// ========== WORKSPACE SECTION (LEFT) ==========
		auto *workspaceGroup = new QGroupBox("📐 Cutting Bed", &dlg);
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
		auto *connGroup = new QGroupBox("🔌 Connection", &dlg);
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
		#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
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
		auto *opticalGroup = new QGroupBox("🔴 Laser & Optics", &dlg);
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
		auto *opsGroup = new QGroupBox("⚡ Cutting Parameters", &dlg);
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
#include <QDir>
#include <QStandardPaths>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QSettings>
#include <QTextStream>
#include <QRegularExpression>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QGroupBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QDateTime>
#include <QFormLayout>
#include <QRadioButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QApplication>
#include <QClipboard>


// GRBL Job Queue Management and Status Update Functions


void MainWindow::updateGrblQueueUi() {

	const bool connected = grbl_.isConnected();

	const bool sending = grbl_.isSending();

	const bool paused = grbl_.isPaused();

	const bool hasDoc = structuredDoc_.has_value();

	const bool hasSelection = (preview_ && preview_->isStructuredMode()) ? !preview_->selectedShapeIndices().isEmpty() : false;

	const QString controllerLabel = grblSessionDisplayName(activeGrblSession());

	if (grblQueueControllerLabel_) {

		grblQueueControllerLabel_->setText(QString("Controller: %1").arg(controllerLabel));

	}

	if (grblQueueGroup_) {

		grblQueueGroup_->setTitle(QStringLiteral("Queue"));

	}

	if (grblSendDocButton_) grblSendDocButton_->setEnabled(structuredDoc_.has_value() && connected && !sending);

	if (grblQueueCurrentButton_) grblQueueCurrentButton_->setEnabled(structuredDoc_.has_value() && connected && !sending);

	// Check if active controller is sending (for multi-controller support)
	auto *activeCtrl = getActiveController();
	const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
	const bool ctrlSending = activeCtrl && activeCtrl->isSending();
	const bool ctrlPaused = activeCtrl && activeCtrl->isPaused();
	const bool anySending = sending || ctrlSending;
	const bool anyPaused = paused || ctrlPaused;

	// Check for xTool Wi-Fi connection
	const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();

	if (grblStartQueueButton_) grblStartQueueButton_->setEnabled(connected && !anySending && !grblQueue_.isEmpty());
	if (grblPauseButton_) grblPauseButton_->setEnabled((connected && sending && !paused) || (ctrlConnected && ctrlSending && !ctrlPaused));
	if (grblResumeButton_) grblResumeButton_->setEnabled((connected && sending && paused) || (ctrlConnected && ctrlSending && ctrlPaused));
	if (grblCancelSendButton_) grblCancelSendButton_->setEnabled((connected && (sending || !grblQueue_.isEmpty())) || (ctrlConnected && ctrlSending));

	if (grblFrameSelectionButton_) grblFrameSelectionButton_->setEnabled((connected && !anySending && hasDoc && hasSelection) || (ctrlConnected && !ctrlSending && hasDoc && hasSelection) || (wifiConnected && hasDoc && hasSelection));

	if (grblFrameRectButton_) grblFrameRectButton_->setEnabled((connected && !anySending && hasDoc) || (ctrlConnected && !ctrlSending && hasDoc) || (wifiConnected && hasDoc));

	if (grblQueueList_) {

		QSignalBlocker b(grblQueueList_);

		grblQueueList_->clear();

		for (int i = 0; i < grblQueue_.size(); ++i) {

			const auto &j = grblQueue_[i];

			QString text = j.name;

			if (j.totalLines > 0) {

				text += QString("  (%1/%2)").arg(std::clamp(j.resumeLine, 0, j.totalLines)).arg(j.totalLines);

			}

			if (i == grblActiveJobIndex_) {

				text = QString("▶ ") + text;

			}

			grblQueueList_->addItem(text);

		}

	}

}



void MainWindow::enqueueCurrentDocumentAsGrblJob(bool startNow) {

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Load a simple SVG (structured mode) first.", 2500);

		return;

	}

	if (!grbl_.isConnected()) {

		statusBar()->showMessage("Connect to GRBL first.", 2500);

		return;

	}

	if (grbl_.isSending()) {

		statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);

		return;

	}

	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}

	QString warnings;

	const QString gcode = generateGcodeOrWarn(&warnings);

	if (gcode.isEmpty()) {

		statusBar()->showMessage("No G-code generated.", 2500);

		return;

	}

	if (!warnings.isEmpty()) {

		grbl_.onLogLine(QString("[warning] %1").arg(warnings));

	}

	const QString name = QString("Job %1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));

	enqueueGrblGcodeJob(name, gcode, startNow);

}



bool MainWindow::enqueueGrblGcodeJob(const QString &name, const QString &gcode, bool startNow) {

	if (!grbl_.isConnected()) {

		statusBar()->showMessage("Connect to GRBL first.", 2500);

		return false;

	}

	if (grbl_.isSending()) {

		statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);

		return false;

	}

	if (gcode.trimmed().isEmpty()) {

		statusBar()->showMessage("No G-code generated.", 2500);

		return false;

	}



	QDir dir(grblJobsDirPath());

	if (!dir.exists()) {

		dir.mkpath(".");

	}



	QString gcodeToQueue = gcode;

	if (machineType_ == laserapp::MachineType::GrblLaser && grblAirAssistM8_) {

		// Include M8/M9 in the queued program so GRBL ok-handshaking stays in sync.

		QString wrapped;

		wrapped.reserve(gcodeToQueue.size() + 16);

		wrapped += QStringLiteral("M8\n");

		wrapped += gcodeToQueue;

		if (!wrapped.endsWith('\n')) {

			wrapped += QChar('\n');

		}

		wrapped += QStringLiteral("M9\n");

		gcodeToQueue = wrapped;

	}



	GrblJob job;

	job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	job.name = name.trimmed().isEmpty() ? QString("Job") : name.trimmed();

	job.gcodePath = dir.filePath(job.id + ".gcode");

	job.totalLines = cleanGcodeLinesForQueue(gcodeToQueue).size();

	job.resumeLine = 0;

	QSaveFile f(job.gcodePath);

	if (!f.open(QIODevice::WriteOnly)) {

		statusBar()->showMessage("Failed to write queued G-code.", 2500);

		return false;

	}

	const QByteArray bytes = gcodeToQueue.toUtf8();

	if (f.write(bytes) != bytes.size() || !f.commit()) {

		statusBar()->showMessage("Failed while writing queued G-code.", 2500);

		return false;

	}



	if (startNow) {

		// "Send Current" should send *this* job immediately, not an older queued one.

		// Keep the rest of the queue intact but do not auto-run it after this job completes.

		grblQueue_.insert(0, job);

	} else {

		grblQueue_.push_back(job);

	}

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

	statusBar()->showMessage(QString("Job queued for %1.").arg(grblSessionDisplayName(activeGrblSession())), 1500);

	if (startNow) {

		grblIsQueueRunning_ = false;

		sleepGuard_.acquire(); // Prevent system sleep during laser job

		startNextGrblJobIfAny();

		updateGrblQueueUi();

		flushGrblQueueCheckpoint();

	} else if (grblIsQueueRunning_ && !grbl_.isSending()) {

		startNextGrblJobIfAny();

		updateGrblQueueUi();

		flushGrblQueueCheckpoint();

	}

	return true;

}



void MainWindow::startNextGrblJobIfAny() {

	if (!grbl_.isConnected()) return;

	if (grbl_.isSending()) return;

	if (grblQueue_.isEmpty()) {

		grblIsQueueRunning_ = false;

		grblActiveJobIndex_ = -1;

		return;

	}

	// Auto-disable Check Mode if detected. GRBL in Check Mode parses but does not execute motion.

	if (grbl_.isCheckMode()) {

		if (grbl_.onLogLine) {

			grbl_.onLogLine(QStringLiteral("[auto] Check mode detected - sending $C to disable before job"));

		}

		// Send $C to toggle check mode off, then retry starting the job after a delay.

		grbl_.sendImmediateLine(QStringLiteral("$C"));

		// Wait for GRBL to process and send a new status, then retry.

		QTimer::singleShot(500, this, [this] {

			grbl_.requestStatusReport();

			// Wait a bit more for the status response, then check again
			QTimer::singleShot(300, this, [this] {

				if (grbl_.isCheckMode()) {

					// Still in check mode - warn user
					if (grbl_.onLogLine) {

						grbl_.onLogLine(QStringLiteral("[warning] Failed to disable Check mode. Job may not execute motion."));

					}

				}

				startNextGrblJobIfAny();

			});

		});

		return;

	}

	grblActiveJobIndex_ = 0;

	GrblJob &job = grblQueue_[0];

	if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[queue] job: %1  id=%2").arg(job.name).arg(job.id));

		grbl_.onLogLine(QStringLiteral("[queue] file: %1").arg(job.gcodePath));

	}

	QFile f(job.gcodePath);

	if (!f.open(QIODevice::ReadOnly)) {

		grbl_.onLogLine(QString("[queue] failed to open job file: %1").arg(job.gcodePath));

		grblQueue_.removeAt(0);

		grblActiveJobIndex_ = -1;

		saveGrblQueueCheckpoint();

		updateGrblQueueUi();

		startNextGrblJobIfAny();

		return;

	}

	const QString gcode = QString::fromUtf8(f.readAll());

	auto detectAbsoluteModeFromGcode = [&](const QString &program, bool fallbackAbsolute) -> bool {

		// Scan the beginning of the program for an explicit coordinate mode command.

		// Prefer what the job actually requests (G90/G91) over whatever the last UI setting was.

		bool mode = fallbackAbsolute;

		int linesScanned = 0;

		int pos = 0;

		while (pos <= program.size() && linesScanned < 250) {

			const int nl = program.indexOf('\n', pos);

			QString line;

			if (nl < 0) {

				line = program.mid(pos);

				pos = program.size() + 1;

			} else {

				line = program.mid(pos, nl - pos);

				pos = nl + 1;

			}

			++linesScanned;

			const int semi = line.indexOf(';');

			if (semi >= 0) line.truncate(semi);

			// Strip simple parenthetical comments.

			while (true) {

				const int open = line.indexOf('(');

				if (open < 0) break;

				const int close = line.indexOf(')', open + 1);

				if (close < 0) {

					line.truncate(open);

					break;

				}

				line.remove(open, (close - open) + 1);

			}

			const QString u = line.toUpper();

			auto hasToken = [&](const QString &token) -> bool {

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

			if (hasToken("G90")) mode = true;

			if (hasToken("G91")) mode = false;

		}

		return mode;

	};

	if (job.totalLines <= 0) {

		job.totalLines = cleanGcodeLinesForQueue(gcode).size();

	}

	const int resumeLine = std::clamp(job.resumeLine, 0, std::max(0, job.totalLines));

	// In Absolute mode (G90), the job's coordinates only make sense once the machine's coordinate
	// system is known. Many controllers require homing ($H) after power-up to establish that.
	// If auto-home is enabled and we're starting from the beginning, prepend unlock + home.
	// EXCEPTION: If the job uses G92 (set work origin at current position), do NOT home -
	// the user wants to start from where the head is right now.

	const bool jobIsAbsolute = detectAbsoluteModeFromGcode(gcode, lastGcodeSettings_.useAbsolute);

	// Detect if job uses G92 X/Y (Current Position mode) - if so, don't auto-home
	// Look for "G92 X" or "G92 Y" which sets work origin, not just G92.1 which clears it

	static const QRegularExpression reG92WorkOrigin(QStringLiteral("G92\\s*[XY]"), QRegularExpression::CaseInsensitiveOption);
	const bool usesG92WorkOrigin = gcode.contains(reG92WorkOrigin);

	const QString grblState = grbl_.lastStatusState();

	const bool grblStateKnown = !grblState.isEmpty();

	const bool alreadyHomed = grblStateKnown && !grbl_.homingRequired() && grblState != QStringLiteral("ALARM");

	const bool shouldAutoHome = grblAutoHomeInAbsolute_ && jobIsAbsolute && (resumeLine == 0) && !usesG92WorkOrigin && !alreadyHomed;

	const bool shouldAutoUnlockRelative = (!jobIsAbsolute) && grblAutoUnlockInRelative_ && (resumeLine == 0);

	QString program = gcode;

	int startIndex = resumeLine;

	QString preamble;

	// Always unlock before streaming. This also helps when resuming mid-file.

	preamble += QStringLiteral("$X\n");

	if (resumeLine == 0) {

		if (shouldAutoHome) {

			preamble += QStringLiteral("$H\n");

			if (grblAutoUnlockAfterHome_) {

				preamble += QStringLiteral("$X\n");

			}

			if (grbl_.onLogLine) {

				grbl_.onLogLine(grblAutoUnlockAfterHome_

					? QStringLiteral("[auto] sending $X then $H then $X before job (Absolute mode)")

					: QStringLiteral("[auto] sending $X then $H before job (Absolute mode)"));

			}

		} else if (alreadyHomed) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] skipping $H (already homed)"));

			}

		} else if (usesG92WorkOrigin) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] sending $X before job (Current Position mode - no homing)"));

			}

		} else if (shouldAutoUnlockRelative) {

			if (grbl_.onLogLine) {

				grbl_.onLogLine(QStringLiteral("[auto] sending $X before job (Relative mode)"));

			}

		} else if (grbl_.onLogLine) {

			grbl_.onLogLine(QStringLiteral("[auto] sending $X before job"));

		}

	} else if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[auto] resume: sending $X before job"));

	}

	// For laser jobs, ensure the controller is in laser/spindle mode so S updates take effect.

	if (machineType_ == laserapp::MachineType::GrblLaser) {

		const bool useM4 = lastGcodeSettings_.useM4DynamicPower;

		preamble += useM4 ? QStringLiteral("M4 S0\n") : QStringLiteral("M3 S0\n");

	}

	// If we prepend a preamble, adjust the start index so resumes still begin at the right line.

	if (!preamble.trimmed().isEmpty()) {

		const int preCount = cleanGcodeLinesForQueue(preamble).size();

		program = preamble + program;

		// For fresh jobs (resumeLine=0), start from line 0 to include preamble.
		// For resumes, skip to the resume point in the original program (offset by preamble).

		startIndex = (resumeLine > 0) ? (preCount + resumeLine) : 0;

	}

	if (grbl_.onLogLine) {

		grbl_.onLogLine(QStringLiteral("[queue] starting job at line %1 (resume %2)").arg(startIndex).arg(resumeLine));

	}

	if (grbl_.onLogLine) {

		const QStringList cleanedAll = cleanGcodeLinesForQueue(program);

		const int total = cleanedAll.size();

		const int si = std::clamp(startIndex, 0, std::max(0, total));

		grbl_.onLogLine(QStringLiteral("[gcode] total cleaned lines: %1").arg(total));

		// Preview first few lines to verify preamble (e.g., $X/M8) and coordinate mode.

		const int previewCount = std::min(12, std::max(0, total - si));

		for (int i = 0; i < previewCount; ++i) {

			grbl_.onLogLine(QStringLiteral("[gcode] %1: %2").arg(si + i).arg(cleanedAll[si + i]));

		}



		auto hasTokenIn = [&](const QString &u, const QString &token) -> bool {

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



		bool hasM3orM4 = false;

		bool hasSPositive = false;

		QString firstSPositiveLine;

		// Scan a bounded window for laser power usage to avoid heavy work on huge files.

		const int scanLimit = std::min(total, si + 20000);

		QRegularExpression reS(QStringLiteral("\\bS\\s*([-+]?[0-9]*\\.?[0-9]+)"));

		for (int i = si; i < scanLimit; ++i) {

			const QString u = cleanedAll[i].toUpper();

			if (!hasM3orM4 && (hasTokenIn(u, QStringLiteral("M3")) || hasTokenIn(u, QStringLiteral("M4")))) {

				hasM3orM4 = true;

			}

			if (!hasSPositive) {

				auto m = reS.match(u);

				if (m.hasMatch()) {

					bool okNum = false;

					const double sVal = m.captured(1).toDouble(&okNum);

					if (okNum && sVal > 0.0) {

						hasSPositive = true;

						firstSPositiveLine = cleanedAll[i];

					}

				}

			}

			if (hasM3orM4 && hasSPositive) {

				break;

			}

		}

		if (!hasM3orM4) {

			grbl_.onLogLine(QStringLiteral("[warning] gcode scan: no M3/M4 found in first %1 lines after start; laser may never enable").arg(scanLimit - si));

		}

		if (!hasSPositive) {

			grbl_.onLogLine(QStringLiteral("[warning] gcode scan: no S>0 found in first %1 lines after start; laser power may never be commanded").arg(scanLimit - si));

		} else {

			grbl_.onLogLine(QStringLiteral("[gcode] first S>0: %1").arg(firstSPositiveLine));

		}

	}

	grbl_.startSendProgramFromLine(program, startIndex);

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

}



void MainWindow::cancelActiveGrblJob() {

	grbl_.cancelSendAndStop();

	if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {

		const auto job = grblQueue_[grblActiveJobIndex_];

		if (!job.gcodePath.trimmed().isEmpty()) {

			QFile::remove(job.gcodePath);

		}

		grblQueue_.removeAt(grblActiveJobIndex_);

	}

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

	flushGrblQueueCheckpoint();

	updateGrblQueueUi();

}



void MainWindow::flushGrblQueueCheckpoint() {

	if (grblCheckpointTimer_ && grblCheckpointTimer_->isActive()) {

		grblCheckpointTimer_->stop();

	}

	saveGrblQueueCheckpointNow();

}



void MainWindow::saveGrblQueueCheckpoint() {

	if (!grblCheckpointTimer_) {

		grblCheckpointTimer_ = new QTimer(this);

		grblCheckpointTimer_->setSingleShot(true);

		connect(grblCheckpointTimer_, &QTimer::timeout, this, [this] {

			saveGrblQueueCheckpointNow();

		});

	}

	// Restart the timer so bursts of progress only write once.

	grblCheckpointTimer_->start(250);

}



void MainWindow::saveGrblQueueCheckpointNow() {

	QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));

	if (!dir.exists()) {

		dir.mkpath(".");

	}

	QJsonObject root;

	root["running"] = grblIsQueueRunning_;

	root["activeIndex"] = grblActiveJobIndex_;

	QJsonArray jobs;

	for (const auto &j : grblQueue_) {

		QJsonObject o;

		o["id"] = j.id;

		o["name"] = j.name;

		o["path"] = j.gcodePath;

		o["total"] = j.totalLines;

		o["resume"] = j.resumeLine;

		jobs.push_back(o);

	}

	root["jobs"] = jobs;

	const int sessionId = activeGrblSession().id;

	QSaveFile f(grblQueueCheckpointPath(sessionId));

	if (!f.open(QIODevice::WriteOnly)) {

		return;

	}

	const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);

	f.write(bytes);

	f.commit();

}



void MainWindow::loadGrblQueueCheckpoint() {

	const int sessionId = activeGrblSession().id;

	QFile f(grblQueueCheckpointPath(sessionId));

	if (!f.exists()) {

		return;

	}

	if (!f.open(QIODevice::ReadOnly)) {

		return;

	}

	QJsonParseError err;

	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);

	if (err.error != QJsonParseError::NoError || !doc.isObject()) {

		return;

	}

	const QJsonObject root = doc.object();

	grblQueue_.clear();

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

	const QJsonArray jobs = root.value("jobs").toArray();

	for (const auto &v : jobs) {

		if (!v.isObject()) continue;

		const QJsonObject o = v.toObject();

		GrblJob j;

		j.id = o.value("id").toString();

		j.name = o.value("name").toString();

		j.gcodePath = o.value("path").toString();

		j.totalLines = o.value("total").toInt();

		j.resumeLine = o.value("resume").toInt();

		if (j.gcodePath.trimmed().isEmpty()) continue;

		if (!QFile::exists(j.gcodePath)) {

			continue;

		}

		grblQueue_.push_back(j);

	}

	// Never auto-run on startup; user connects and presses Start Queue.

	(void)root;

	grblActiveJobIndex_ = -1;

	grblIsQueueRunning_ = false;

}



// G-code Export Functions


void MainWindow::exportGcode() {

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Export requires structured edit (simple SVG).", 2500);

		return;

	}

	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}

	QString warnings;

	laserapp::PathOptimizationStats stats;

	const QString gcode = generateGcodeOrWarn(&warnings, &stats);

	if (gcode.isEmpty()) {

		QMessageBox::information(this, "Export G-code", "No G-code was generated (no shapes?).");

		return;

	}

	const QString path = QFileDialog::getSaveFileName(

		this,

		"Export G-code",

		QFileInfo(currentPath_).absolutePath(),

		"G-code (*.gcode *.nc);;All Files (*.*)");

	if (path.isEmpty()) {

		return;

	}

	QSaveFile file(path);

	if (!file.open(QIODevice::WriteOnly)) {

		QMessageBox::critical(this, "Export Failed", QString("Failed to write file:\n%1").arg(path));

		return;

	}

	const QByteArray bytes = gcode.toUtf8();

	if (file.write(bytes) != bytes.size() || !file.commit()) {

		QMessageBox::critical(this, "Export Failed", "Failed while writing the file.");

		return;

	}



	// Build status message with optimization statistics

	QString statusMsg = "G-code exported";

	if (stats.wasOptimized && stats.shapeCount > 0) {

		const double distSavedMm = stats.travelDistanceBeforeMm - stats.travelDistanceAfterMm;

		const double percentSaved = (stats.travelDistanceBeforeMm > 0.0)

			? (distSavedMm / stats.travelDistanceBeforeMm) * 100.0

			: 0.0;



		statusMsg += QString(" • %1 shapes • %2")

			.arg(stats.shapeCount)

			.arg(stats.method);



		if (distSavedMm > 0.0) {

			statusMsg += QString(" • Travel: %1 → %2 mm (%3% saved)")

				.arg(stats.travelDistanceBeforeMm, 0, 'f', 1)

				.arg(stats.travelDistanceAfterMm, 0, 'f', 1)

				.arg(percentSaved, 0, 'f', 1);



			if (stats.timeSavedSeconds > 1.0) {

				if (stats.timeSavedSeconds < 60.0) {

					statusMsg += QString(" • ~%1s saved").arg(int(stats.timeSavedSeconds));

				} else {

					const int minutes = int(stats.timeSavedSeconds / 60.0);

					const int seconds = int(stats.timeSavedSeconds) % 60;

					statusMsg += QString(" • ~%1:%2 saved").arg(minutes).arg(seconds, 2, 10, QChar('0'));

				}

			}

		}

	}



	if (!warnings.isEmpty()) {

		QMessageBox::information(this, "Export G-code", "Exported with warnings:\n\n" + warnings);

	}

	statusBar()->showMessage(statusMsg, 8000);

}



void MainWindow::showEstimateLayerDetails() {

	if (!runJobLastHasEstimate_ || runJobLastEstimate_.layers.isEmpty()) {

		return;

	}



	const auto &est = runJobLastEstimate_;



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Job Time Estimate - Layer Details"));

	dlg.setMinimumSize(600, 350);

	auto *layout = new QVBoxLayout(&dlg);



	// Summary

	QString summary = QString("<b>Total estimated runtime: %1</b>").arg(formatDurationHms(est.totalTimeSec));

	if (machineType_ == laserapp::MachineType::GrblLaser) {

		summary += QString("<br>Laser-on time: %1 | Travel distance: %2 mm")

			.arg(formatDurationHms(est.totalLaserOnTimeSec))

			.arg(est.totalTravelMm, 0, 'f', 0);

		if (est.totalEnergyJ > 0.0) {

			summary += QString(" | Energy: %1 kJ").arg(est.totalEnergyJ / 1000.0, 0, 'f', 1);

		}

	}

	auto *summaryLabel = new QLabel(summary, &dlg);

	summaryLabel->setWordWrap(true);

	layout->addWidget(summaryLabel);



	// Per-layer table

	auto *table = new QTableWidget(&dlg);

	table->setColumnCount(6);

	table->setHorizontalHeaderLabels({

		QStringLiteral("Layer"),

		QStringLiteral("Time"),

		QStringLiteral("Laser-on"),

		QStringLiteral("Travel (mm)"),

		QStringLiteral("Laser (mm)"),

		QStringLiteral("Energy (kJ)")

	});

	table->verticalHeader()->setVisible(false);

	table->setEditTriggers(QAbstractItemView::NoEditTriggers);

	table->setSelectionMode(QAbstractItemView::SingleSelection);

	table->setSelectionBehavior(QAbstractItemView::SelectRows);

	table->setShowGrid(false);

	table->setAlternatingRowColors(true);

	table->horizontalHeader()->setStretchLastSection(true);

	table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);

	for (int c = 1; c < table->columnCount(); ++c) {

		table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

	}



	table->setRowCount(est.layers.size());

	for (int r = 0; r < est.layers.size(); ++r) {

		const auto &ls = est.layers[r];

		table->setItem(r, 0, new QTableWidgetItem(ls.name));

		table->setItem(r, 1, new QTableWidgetItem(formatDurationHms(ls.timeSec)));

		table->setItem(r, 2, new QTableWidgetItem(formatDurationHms(ls.laserOnTimeSec)));

		table->setItem(r, 3, new QTableWidgetItem(QString::number(ls.travelMm, 'f', 0)));

		table->setItem(r, 4, new QTableWidgetItem(QString::number(ls.laserOnMm, 'f', 0)));

		table->setItem(r, 5, new QTableWidgetItem(QString::number(ls.energyJ / 1000.0, 'f', 2)));

	}

	layout->addWidget(table, 1);



	// Close button

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	auto *btnLayout = new QHBoxLayout();

	btnLayout->addStretch();

	btnLayout->addWidget(closeBtn);

	layout->addLayout(btnLayout);



	dlg.exec();

}



void MainWindow::exportBatchGcodeCsv() {

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Export requires structured edit (simple SVG).", 2500);

		return;

	}

	if (structuredDoc_->shapes.isEmpty()) {

		QMessageBox::information(this, "Export Batch G-code (CSV)", "No shapes to export.");

		return;

	}

	bool anyVarText = false;

	for (const auto &sh : structuredDoc_->shapes) {

		if (sh.type == laserapp::SvgShapeType::Text && sh.varTextEnabled) {

			anyVarText = true;

			break;

		}

	}

	if (!anyVarText) {

		QMessageBox::information(this, "Export Batch G-code (CSV)", "No Variable Text found. Enable Variable Text on at least one text object first.");

		return;

	}



	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}



	QSettings s;

	const QString lastCsvPath = s.value(QStringLiteral("VariableText/lastCsvPath"), QString()).toString();

	const QString csvPath = QFileDialog::getOpenFileName(this, QStringLiteral("Open CSV"), lastCsvPath, QStringLiteral("CSV Files (*.csv);;All Files (*.*)"));

	if (csvPath.trimmed().isEmpty()) return;

	s.setValue(QStringLiteral("VariableText/lastCsvPath"), csvPath);

	QFile f(csvPath);

	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("Could not open CSV file."));

		return;

	}

	QTextStream ts(&f);

	QStringList lines;

	while (!ts.atEnd()) {

		const QString ln = ts.readLine();

		if (!ln.trimmed().isEmpty()) lines.push_back(ln);

	}

	if (lines.size() < 2) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("CSV must contain a header row and at least one data row."));

		return;

	}

	const QStringList headersRaw = parseCsvLine(lines[0]);

	QStringList headers;

	headers.reserve(headersRaw.size());

	for (int i = 0; i < headersRaw.size(); ++i) {

		QString h = headersRaw[i].trimmed();

		if (h.isEmpty()) h = QStringLiteral("col%1").arg(i + 1);

		headers.push_back(h);

	}



	auto sanitizeFileStem = [](QString s) {

		s = s.trimmed();

		QString out;

		out.reserve(s.size());

		for (int i = 0; i < s.size(); ++i) {

			const QChar ch = s[i];

			const ushort u = ch.unicode();

			const bool bad = (u < 32) || ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*';

			out.append(bad ? QChar('_') : ch);

		}

		out = out.simplified();

		out.replace(' ', '_');

		while (out.startsWith('.')) out.remove(0, 1);

		if (out.isEmpty()) out = QStringLiteral("row");

		if (out.size() > 80) out = out.left(80);

		return out;

	};



	struct Row { QHash<QString, QString> m; };

	QVector<Row> rows;

	for (int li = 1; li < lines.size(); ++li) {

		const QStringList cols = parseCsvLine(lines[li]);

		Row r;

		for (int ci = 0; ci < headers.size(); ++ci) {

			r.m.insert(headers[ci], (ci < cols.size()) ? cols[ci] : QString());

		}

		rows.push_back(std::move(r));

	}

	if (rows.isEmpty()) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("No data rows found."));

		return;

	}



	// Choose file naming mode.

	QStringList nameChoices;

	nameChoices.reserve(headers.size() + 2);

	nameChoices.push_back(QStringLiteral("(Use row number)"));

	nameChoices.push_back(QStringLiteral("(Custom format… )"));

	for (const auto &h : headers) nameChoices.push_back(h);

	bool okNameCol = false;

	const QString nameChoice = QInputDialog::getItem(

		this,

		QStringLiteral("Export Batch G-code (CSV)"),

		QStringLiteral("File naming:"),

		nameChoices,

		0,

		false,

		&okNameCol);

	if (!okNameCol) return;

	const bool useRowNumberOnly = (nameChoice == QStringLiteral("(Use row number)"));

	const bool useCustomFormat = (nameChoice == QStringLiteral("(Custom format… )"));

	QString customFormat;

	if (useCustomFormat) {

		const QString lastFmt = s.value(QStringLiteral("VariableText/batchNameFormat"), QStringLiteral("{Name}_{row}")).toString();

		bool okFmt = false;

		customFormat = QInputDialog::getText(

			this,

			QStringLiteral("Export Batch G-code (CSV)"),

			QStringLiteral("Name format (use CSV headers like {Name}, {OrderId}, and {row}):"),

			QLineEdit::Normal,

			lastFmt,

			&okFmt);

		if (!okFmt) return;

		customFormat = customFormat.trimmed();

		s.setValue(QStringLiteral("VariableText/batchNameFormat"), customFormat);

	}



	// Confirm summary.

	QString namingDesc;

	if (useRowNumberOnly) namingDesc = QStringLiteral("row number");

	else if (useCustomFormat) namingDesc = QStringLiteral("format: %1").arg(customFormat);

	else namingDesc = nameChoice;

	const QString summary = QStringLiteral(

		"Rows: %1\nColumns: %2\nNaming: %3\n\nContinue?")

			.arg(rows.size())

			.arg(headers.size())

			.arg(namingDesc);

	if (QMessageBox::question(this, QStringLiteral("Export Batch G-code (CSV)"), summary, QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {

		return;

	}



	QString suggested;

	if (currentPath_.trimmed().isEmpty()) {

		suggested = QDir::home().filePath(QStringLiteral("batch.gcode"));

	} else {

		const QFileInfo fi(currentPath_);

		const QString dir = fi.absolutePath();

		const QString base = fi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("batch") : fi.completeBaseName();

		suggested = QDir(dir).filePath(QStringLiteral("%1_batch.gcode").arg(base));

	}

	const QString basePath = QFileDialog::getSaveFileName(this, QStringLiteral("Export Batch G-code (CSV)"), suggested, QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

	if (basePath.trimmed().isEmpty()) return;

	const QFileInfo baseFi(basePath);

	const QString outDir = baseFi.absolutePath();

	const QString baseName = baseFi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("batch") : baseFi.completeBaseName();

	const QString ext = baseFi.suffix().trimmed().isEmpty() ? QStringLiteral("gcode") : baseFi.suffix();



	const int rowsDigitsRaw = int(QString::number(rows.size()).size());

	const int rowsDigits = std::clamp(rowsDigitsRaw, 2, 6);

	int serialNext = std::max(0, varTextGlobalSerialNext_);

	int serialUsedTotal = 0;

	int exported = 0;

	QStringList warningsAll;

	QSet<QString> usedStems;



	auto buildDocForRow = [&](int rowIndex, const QHash<QString, QString> &rowMap, int *serialUsedOut) -> laserapp::SvgDocument {

		laserapp::SvgDocument doc = *structuredDoc_;

		int used = 0;

		for (int i = 0; i < doc.shapes.size(); ++i) {

			auto &sh = doc.shapes[i];

			if (sh.type != laserapp::SvgShapeType::Text) continue;

			if (!sh.varTextEnabled) continue;



			QString templ = sh.varTextTemplate.trimmed().isEmpty() ? sh.text : sh.varTextTemplate;

			templ.replace(QStringLiteral("{row}"), QString::number(rowIndex + 1));

			templ = applyCommonPlaceholders(templ, sh, doc, &rowMap);



			const bool wantsSerial = sh.varTextSerialEnabled && (templ.contains(QStringLiteral("{serial}")) || templ.contains(QStringLiteral("{n}")));

			if (wantsSerial) {

				const int digits = std::clamp(sh.varTextSerialDigits, 1, 12);

				const QString ns = padSerialValue(serialNext, digits);

				templ.replace(QStringLiteral("{serial}"), ns);

				templ.replace(QStringLiteral("{n}"), ns);

				serialNext += std::max(1, sh.varTextSerialStep);

				++used;

			}

			sh.text = templ;

		}

		if (serialUsedOut) *serialUsedOut = used;

		return doc;

	};



	for (int ri = 0; ri < rows.size(); ++ri) {

		int used = 0;

		laserapp::SvgDocument exportDoc = buildDocForRow(ri, rows[ri].m, &used);

		serialUsedTotal += used;

		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, lastGcodeSettings_);

		if (!res.warnings.trimmed().isEmpty()) {

			warningsAll.push_back(QStringLiteral("Row %1: %2").arg(ri + 1).arg(res.warnings.trimmed()));

		}

		QString stem;

		if (useRowNumberOnly) {

			stem = QStringLiteral("%1_%2").arg(baseName, padSerialValue(ri + 1, rowsDigits));

		} else {

			QString raw;

			if (useCustomFormat) {

				raw = customFormat;

				raw.replace(QStringLiteral("{row}"), QString::number(ri + 1));

				for (auto it = rows[ri].m.begin(); it != rows[ri].m.end(); ++it) {

					raw.replace(QStringLiteral("{") + it.key() + QStringLiteral("}"), it.value());

				}

			} else {

				raw = rows[ri].m.value(nameChoice);

			}

			QString safe = sanitizeFileStem(raw);

			stem = QStringLiteral("%1_%2").arg(baseName, safe);

			if (usedStems.contains(stem)) {

				stem = QStringLiteral("%1_%2_%3").arg(baseName, safe, padSerialValue(ri + 1, rowsDigits));

			}

		}

		usedStems.insert(stem);

		const QString outPath = QDir(outDir).filePath(QStringLiteral("%1.%2").arg(stem, ext));

		QSaveFile outFile(outPath);

		if (!outFile.open(QIODevice::WriteOnly)) {

			QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed to write file:\n%1").arg(outPath));

			return;

		}

		const QByteArray bytes = res.gcode.toUtf8();

		if (outFile.write(bytes) != bytes.size() || !outFile.commit()) {

			QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed while writing the file:\n%1").arg(outPath));

			return;

		}

		++exported;

	}



	if (serialUsedTotal > 0) {

		varTextGlobalSerialNext_ = serialNext;

		QSettings qs;

		qs.setValue(QStringLiteral("VariableText/serialNext"), varTextGlobalSerialNext_);

	}

	if (!warningsAll.isEmpty()) {

		QMessageBox::information(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("Exported %1 file(s) with warnings:\n\n%2").arg(exported).arg(warningsAll.join("\n\n")));

	} else {

		statusBar()->showMessage(QStringLiteral("Exported %1 batch file(s).").arg(exported), 2500);

	}

}



void MainWindow::attemptGrblReconnect(int sessionIndex) {

	if (sessionIndex < 0 || sessionIndex >= grblSessions_.size()) {

		return;

	}

	GrblSession &session = *grblSessions_[sessionIndex];

	auto *ctrl = session.controller.data();

	if (!ctrl || session.lastPortName.isEmpty() || ctrl->isConnected()) {

		return;

	}



	++session.autoReconnectAttempts;

	if (sessionIndex == grblActiveIndex_ && grblLog_) {

		grblLog_->append(QString("<i>Attempting reconnect to %1...</i>").arg(session.lastPortName));

	}



	QString err;

	bool success = false;



	if (session.lastBaudRate > 0) {

		// Serial connection
		if (grblAssertDtrCheck_) {

			ctrl->setAssertDtrRts(grblAssertDtrCheck_->isChecked());

		}

		success = ctrl->connectTo(session.lastPortName, session.lastBaudRate, &err);

	} else {

		// TCP connection - parse host:port
		QString host = session.lastPortName;

		quint16 port = 23;

		int colonIdx = session.lastPortName.lastIndexOf(':');

		if (colonIdx > 0) {

			bool ok = false;

			int p = session.lastPortName.mid(colonIdx + 1).toInt(&ok);

			if (ok && p > 0 && p <= 65535) {

				host = session.lastPortName.left(colonIdx);

				port = static_cast<quint16>(p);

			}

		}

		success = ctrl->connectToTcp(host, port, &err);

	}



	if (success) {

		if (sessionIndex == grblActiveIndex_ && grblLog_) {

			grblLog_->append("<i>Reconnected successfully!</i>");

		}

		if (sessionIndex == grblActiveIndex_) {

			statusBar()->showMessage("GRBL reconnected.", 2500);

		}

	} else {

		if (sessionIndex == grblActiveIndex_ && grblLog_) {

			grblLog_->append(QString("<i>Reconnect failed: %1</i>").arg(err));

		}

		// The onConnectionChanged handler will schedule the next attempt if needed.

	}

}
void MainWindow::showRotarySetupWizard() {

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Rotary Setup Wizard"));

	dlg.setMinimumWidth(480);

	auto *outer = new QVBoxLayout(&dlg);



	// Header with illustration

	auto *headerLabel = new QLabel(QStringLiteral(

		"<h2>Rotary Attachment Setup</h2>"

		"<p>Configure your rotary attachment for engraving cylindrical objects like cups, tumblers, and pens.</p>"));

	headerLabel->setWordWrap(true);

	outer->addWidget(headerLabel);



	auto *form = new QFormLayout();

	outer->addLayout(form);



	// Step 1: Rotary Type

	auto *typeGroup = new QGroupBox(QStringLiteral("Step 1: Rotary Type"), &dlg);

	auto *typeLayout = new QVBoxLayout(typeGroup);

	auto *rollerRadio = new QRadioButton(QStringLiteral("Roller Rotary - object rests on driven rollers"), &dlg);

	auto *chuckRadio = new QRadioButton(QStringLiteral("Chuck Rotary - object clamped to spindle (like a lathe)"), &dlg);

	rollerRadio->setChecked(!rotaryIsChuck_);

	chuckRadio->setChecked(rotaryIsChuck_);

	typeLayout->addWidget(rollerRadio);

	typeLayout->addWidget(chuckRadio);

	auto *presetCombo = new QComboBox(&dlg);

	presetCombo->addItem(QStringLiteral("Preset: Custom"), QStringLiteral("custom"));

	presetCombo->addItem(QStringLiteral("xTool RA2 (roller 17mm)"), QStringLiteral("ra2_17"));

	presetCombo->addItem(QStringLiteral("xTool RA2 Pro (roller 38mm)"), QStringLiteral("ra2pro_38"));

	presetCombo->addItem(QStringLiteral("xTool RA2 Pro (chuck)"), QStringLiteral("ra2pro_chuck"));

	presetCombo->setToolTip(QStringLiteral("Apply common rotary presets (you can still fine-tune measurements below)."));

	typeLayout->addWidget(presetCombo);

	auto *typeHint = new QLabel(QStringLiteral(

		"<i>Most xTool RA2 and similar accessories are roller-type.</i>"));

	typeHint->setWordWrap(true);

	typeLayout->addWidget(typeHint);

	outer->addWidget(typeGroup);



	// Step 2: Measurements

	auto *measureGroup = new QGroupBox(QStringLiteral("Step 2: Measurements"), &dlg);

	auto *measureForm = new QFormLayout(measureGroup);



	auto *rollerDiaSpin = new QDoubleSpinBox(&dlg);

	rollerDiaSpin->setRange(1.0, 500.0);

	rollerDiaSpin->setDecimals(2);

	rollerDiaSpin->setSuffix(" mm");

	rollerDiaSpin->setValue(rotaryRollerDiameterMm_);

	rollerDiaSpin->setToolTip(QStringLiteral("Diameter of the drive rollers. Common values: 17mm (RA2), 38mm (larger units)."));

	measureForm->addRow(QStringLiteral("Roller diameter:"), rollerDiaSpin);



	auto *objectDiaSpin = new QDoubleSpinBox(&dlg);

	objectDiaSpin->setRange(1.0, 1000.0);

	objectDiaSpin->setDecimals(2);

	objectDiaSpin->setSuffix(" mm");

	objectDiaSpin->setValue(rotaryObjectDiameterMm_);

	objectDiaSpin->setToolTip(QStringLiteral("Diameter of the object you want to engrave. Measure with calipers for best results."));

	measureForm->addRow(QStringLiteral("Object diameter:"), objectDiaSpin);



	auto *commonSizesCombo = new QComboBox(&dlg);

	commonSizesCombo->addItem("Select common object...", 0.0);

	commonSizesCombo->addItem("Standard tumbler (85mm)", 85.0);

	commonSizesCombo->addItem("Wine glass stem (25mm)", 25.0);

	commonSizesCombo->addItem("Coffee mug (80mm)", 80.0);

	commonSizesCombo->addItem("Pen/Pencil (10mm)", 10.0);

	commonSizesCombo->addItem("Yeti 20oz (73mm)", 73.0);

	commonSizesCombo->addItem("Yeti 30oz (85mm)", 85.0);

	commonSizesCombo->addItem("Stanley 40oz (100mm)", 100.0);

	measureForm->addRow(QStringLiteral("Quick select:"), commonSizesCombo);



	connect(commonSizesCombo, &QComboBox::currentIndexChanged, &dlg, [&](int idx) {

		double val = commonSizesCombo->currentData().toDouble();

		if (val > 0.0) {

			objectDiaSpin->setValue(val);

		}

	});



	outer->addWidget(measureGroup);



	// Step 3: Advanced Settings

	auto *advGroup = new QGroupBox(QStringLiteral("Step 3: Advanced Settings (optional)"), &dlg);

	advGroup->setCheckable(true);

	advGroup->setChecked(false);

	auto *advForm = new QFormLayout(advGroup);



	auto *axisCombo = new QComboBox(&dlg);

	axisCombo->addItem("Y-axis (most common)", 1);

	axisCombo->addItem("A-axis", 0);

	axisCombo->addItem("B-axis", 2);

	axisCombo->setCurrentIndex(rotaryAxis_ == 0 ? 1 : (rotaryAxis_ == 2 ? 2 : 0));

	advForm->addRow(QStringLiteral("Rotary axis:"), axisCombo);



	auto *stepsSpin = new QDoubleSpinBox(&dlg);

	stepsSpin->setRange(1.0, 100000.0);

	stepsSpin->setDecimals(2);

	stepsSpin->setValue(rotaryStepsPerRev_);

	advForm->addRow(QStringLiteral("Steps per revolution:"), stepsSpin);



	auto *mirrorCheck = new QCheckBox(QStringLiteral("Mirror output (if image appears reversed)"), &dlg);

	mirrorCheck->setChecked(rotaryMirrorOutput_);

	advForm->addRow(QString(), mirrorCheck);

	// Cylinder correction (geometric pre-warp for curved surfaces)
	auto *cylCorrGroup = new QGroupBox(QStringLiteral("Cylinder Correction"), &dlg);
	cylCorrGroup->setToolTip(QStringLiteral("Pre-warp coordinates so that engraving appears undistorted on cylindrical surfaces"));
	auto *cylForm = new QFormLayout(cylCorrGroup);
	auto *cylCorrCheck = new QCheckBox(QStringLiteral("Enable geometric cylinder correction"), &dlg);
	cylCorrCheck->setToolTip(QStringLiteral("Apply x' = r·sin(x/r) correction to compensate for surface curvature"));
	cylForm->addRow(QString(), cylCorrCheck);
	auto *cylDiaSpin = new QDoubleSpinBox(&dlg);
	cylDiaSpin->setRange(1.0, 1000.0);
	cylDiaSpin->setDecimals(2);
	cylDiaSpin->setSuffix(" mm");
	cylDiaSpin->setValue(objectDiaSpin->value());
	cylForm->addRow(QStringLiteral("Correction diameter:"), cylDiaSpin);
	auto *cylAxisCombo = new QComboBox(&dlg);
	cylAxisCombo->addItem("X-axis (horizontal cylinder)", 1);
	cylAxisCombo->addItem("Y-axis (vertical cylinder)", 0);
	cylForm->addRow(QStringLiteral("Correction axis:"), cylAxisCombo);
	connect(objectDiaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [cylDiaSpin](double v) {
		cylDiaSpin->setValue(v);
	});
	advForm->addRow(cylCorrGroup);

	outer->addWidget(advGroup);



	// Enable/Disable based on type

	auto updateTypeUi = [&]() {

		const bool isRoller = rollerRadio->isChecked();

		rollerDiaSpin->setEnabled(isRoller);

	};

	connect(rollerRadio, &QRadioButton::toggled, &dlg, [&](bool) { updateTypeUi(); });

	updateTypeUi();



	connect(presetCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {

		const QString preset = presetCombo->currentData().toString();

		if (preset == QStringLiteral("ra2_17")) {

			rollerRadio->setChecked(true);

			rollerDiaSpin->setValue(17.0);

			stepsSpin->setValue(360.0);

		} else if (preset == QStringLiteral("ra2pro_38")) {

			rollerRadio->setChecked(true);

			rollerDiaSpin->setValue(38.0);

			stepsSpin->setValue(360.0);

		} else if (preset == QStringLiteral("ra2pro_chuck")) {

			chuckRadio->setChecked(true);

			stepsSpin->setValue(360.0);

		}

		updateTypeUi();

	});



	// Circumference calculator

	auto *circumLabel = new QLabel(&dlg);

	auto updateCircum = [&]() {

		const double d = objectDiaSpin->value();

		const double c = M_PI * d;

		circumLabel->setText(QString("Object circumference: %1 mm = design max Y").arg(c, 0, 'f', 1));

	};

	connect(objectDiaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateCircum(); });

	updateCircum();

	outer->addWidget(circumLabel);



	// Test button

	auto *testGroup = new QGroupBox(QStringLiteral("Step 4: Test (optional)"), &dlg);

	auto *testLayout = new QHBoxLayout(testGroup);

	auto *testBtn = new QPushButton(QStringLiteral("Run Rotary Test Pattern"), &dlg);

	testBtn->setToolTip(QStringLiteral("Draws a small test rectangle to verify rotary settings are correct."));

	testLayout->addWidget(testBtn);

	connect(testBtn, &QPushButton::clicked, &dlg, [this, objectDiaSpin]() {

		statusBar()->showMessage(QStringLiteral("Rotary test pattern would be sent to connected machine..."), 3000);

	});

	outer->addWidget(testGroup);



	// Buttons

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	auto *applyBtn = buttons->button(QDialogButtonBox::Ok);

	applyBtn->setText(QStringLiteral("Apply && Enable Rotary"));

	outer->addWidget(buttons);

	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



	if (dlg.exec() != QDialog::Accepted) return;



	// Apply settings

	rotaryIsChuck_ = chuckRadio->isChecked();

	rotaryRollerDiameterMm_ = rollerDiaSpin->value();

	rotaryObjectDiameterMm_ = objectDiaSpin->value();

	rotaryAxis_ = axisCombo->currentData().toInt();

	rotaryStepsPerRev_ = stepsSpin->value();

	rotaryMirrorOutput_ = mirrorCheck->isChecked();

	// Apply cylinder correction settings
	cylinderCorrectionEnabled_ = cylCorrCheck->isChecked();
	cylinderCorrectionDiameterMm_ = cylDiaSpin->value();
	cylinderCorrectionXAxis_ = (cylAxisCombo->currentData().toInt() == 1);

	machineSurfaceMode_ = MachineSurfaceMode::Rotary;



	saveMachineType();

	statusBar()->showMessage(QString("Rotary mode enabled. Object diameter: %1mm").arg(rotaryObjectDiameterMm_), 3000);

}
void MainWindow::showGrblSettingsViewer() {

	if (!grbl_.isConnected()) {

		QMessageBox::warning(this, QStringLiteral("GRBL Settings"),

			QStringLiteral("Please connect to a GRBL controller first using the GRBL panel."));

		return;

	}



	// Create dialog

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("GRBL Settings ($$ Viewer)"));

	dlg.setMinimumSize(500, 400);

	auto *outer = new QVBoxLayout(&dlg);



	auto *infoLabel = new QLabel(QStringLiteral(

		"<p>This shows the current GRBL configuration from your controller.</p>"

		"<p><b>Requesting settings...</b></p>"));

	infoLabel->setWordWrap(true);

	outer->addWidget(infoLabel);



	auto *table = new QTableWidget(&dlg);

	table->setColumnCount(3);

	table->setHorizontalHeaderLabels({QStringLiteral("Setting"), QStringLiteral("Value"), QStringLiteral("Description")});

	table->horizontalHeader()->setStretchLastSection(true);

	table->setEditTriggers(QAbstractItemView::NoEditTriggers);

	table->setSelectionBehavior(QAbstractItemView::SelectRows);

	outer->addWidget(table, 1);



	// GRBL setting descriptions

	static const QHash<int, QString> grblDescriptions = {

		{0, "Step pulse (µs)"},

		{1, "Step idle delay (ms)"},

		{2, "Step port invert mask"},

		{3, "Direction port invert mask"},

		{4, "Step enable invert"},

		{5, "Limit pins invert"},

		{6, "Probe pin invert"},

		{10, "Status report mask"},

		{11, "Junction deviation (mm)"},

		{12, "Arc tolerance (mm)"},

		{13, "Report inches"},

		{20, "Soft limits enable"},

		{21, "Hard limits enable"},

		{22, "Homing cycle enable"},

		{23, "Homing direction invert mask"},

		{24, "Homing feed (mm/min)"},

		{25, "Homing seek (mm/min)"},

		{26, "Homing debounce (ms)"},

		{27, "Homing pull-off (mm)"},

		{30, "Max spindle speed (RPM)"},

		{31, "Min spindle speed (RPM)"},

		{32, "Laser mode"},

		{100, "X steps/mm"},

		{101, "Y steps/mm"},

		{102, "Z steps/mm"},

		{110, "X max rate (mm/min)"},

		{111, "Y max rate (mm/min)"},

		{112, "Z max rate (mm/min)"},

		{120, "X acceleration (mm/s²)"},

		{121, "Y acceleration (mm/s²)"},

		{122, "Z acceleration (mm/s²)"},

		{130, "X max travel (mm)"},

		{131, "Y max travel (mm)"},

		{132, "Z max travel (mm)"},

	};



	// Capture settings from log

	QVector<QPair<QString, QString>> capturedSettings;

	auto originalLogHandler = grbl_.onLogLine;

	grbl_.onLogLine = [&capturedSettings, originalLogHandler](const QString &line) {

		if (line.startsWith('$') && line.contains('=')) {

			int eq = line.indexOf('=');

			if (eq > 0) {

				QString key = line.left(eq).trimmed();

				QString val = line.mid(eq + 1).trimmed();

				capturedSettings.append({key, val});

			}

		}

		if (originalLogHandler) originalLogHandler(line);

	};



	// Send $$ command

	grbl_.sendImmediateLine(QStringLiteral("$$"));



	// Wait briefly and update table

	QTimer::singleShot(1000, &dlg, [&]() {

		grbl_.onLogLine = originalLogHandler;

		

		if (capturedSettings.isEmpty()) {

			infoLabel->setText(QStringLiteral("<p>No settings received. Make sure the controller supports $$ command.</p>"));

			return;

		}



		infoLabel->setText(QString("<p>Received %1 settings from controller.</p>").arg(capturedSettings.size()));

		table->setRowCount(capturedSettings.size());



		for (int i = 0; i < capturedSettings.size(); ++i) {

			const auto &[key, val] = capturedSettings[i];

			table->setItem(i, 0, new QTableWidgetItem(key));

			table->setItem(i, 1, new QTableWidgetItem(val));

			

			// Extract number from key like "$32"

			QString desc;

			if (key.startsWith('$')) {

				bool ok;

				int num = key.mid(1).toInt(&ok);

				if (ok && grblDescriptions.contains(num)) {

					desc = grblDescriptions[num];

				}

			}

			table->setItem(i, 2, new QTableWidgetItem(desc));

		}

		table->resizeColumnsToContents();

	});



	auto readSettingValue = [&capturedSettings](int key, double fallback) {

		const QString k = QStringLiteral("$") + QString::number(key);

		for (const auto &p : capturedSettings) {

			if (p.first == k) {

				bool ok = false;

				double v = p.second.toDouble(&ok);

				return ok ? v : fallback;

			}

		}

		return fallback;

	};



	auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), &dlg);

	connect(refreshBtn, &QPushButton::clicked, &dlg, [&]() {

		capturedSettings.clear();

		grbl_.onLogLine = [&capturedSettings, originalLogHandler](const QString &line) {

			if (line.startsWith('$') && line.contains('=')) {

				int eq = line.indexOf('=');

				if (eq > 0) {

					QString key = line.left(eq).trimmed();

					QString val = line.mid(eq + 1).trimmed();

					capturedSettings.append({key, val});

				}

			}

			if (originalLogHandler) originalLogHandler(line);

		};

		grbl_.sendImmediateLine(QStringLiteral("$$"));

		QTimer::singleShot(1000, &dlg, [&]() {

			grbl_.onLogLine = originalLogHandler;

			table->setRowCount(capturedSettings.size());

			for (int i = 0; i < capturedSettings.size(); ++i) {

				const auto &[key, val] = capturedSettings[i];

				table->setItem(i, 0, new QTableWidgetItem(key));

				table->setItem(i, 1, new QTableWidgetItem(val));

				QString desc;

				if (key.startsWith('$')) {

					bool ok;

					int num = key.mid(1).toInt(&ok);

					if (ok && grblDescriptions.contains(num)) {

						desc = grblDescriptions[num];

					}

				}

				table->setItem(i, 2, new QTableWidgetItem(desc));

			}

			table->resizeColumnsToContents();

		});

	});



	auto *editMotionBtn = new QPushButton(QStringLiteral("Motion Settings…"), &dlg);

	connect(editMotionBtn, &QPushButton::clicked, &dlg, [this, readSettingValue]() {

		if (!grbl_.isConnected()) {

			QMessageBox::warning(this, QStringLiteral("GRBL Settings"), QStringLiteral("Please connect to a GRBL controller first."));

			return;

		}

		QDialog mdlg(this);

		mdlg.setWindowTitle(QStringLiteral("Motion Settings ($11, $120–$122)"));

		auto *ml = new QVBoxLayout(&mdlg);

		auto *form = new QFormLayout();

		auto *xAcc = new QDoubleSpinBox(&mdlg);

		xAcc->setRange(1.0, 50000.0);

		xAcc->setDecimals(1);

		xAcc->setValue(readSettingValue(120, 300.0));

		xAcc->setSuffix(" mm/s²");

		form->addRow("X acceleration ($120)", xAcc);

		auto *yAcc = new QDoubleSpinBox(&mdlg);

		yAcc->setRange(1.0, 50000.0);

		yAcc->setDecimals(1);

		yAcc->setValue(readSettingValue(121, 300.0));

		yAcc->setSuffix(" mm/s²");

		form->addRow("Y acceleration ($121)", yAcc);

		auto *zAcc = new QDoubleSpinBox(&mdlg);

		zAcc->setRange(1.0, 50000.0);

		zAcc->setDecimals(1);

		zAcc->setValue(readSettingValue(122, 100.0));

		zAcc->setSuffix(" mm/s²");

		form->addRow("Z acceleration ($122)", zAcc);

		auto *junction = new QDoubleSpinBox(&mdlg);

		junction->setRange(0.001, 5.0);

		junction->setDecimals(4);

		junction->setSingleStep(0.001);

		junction->setValue(readSettingValue(11, 0.010));

		junction->setSuffix(" mm");

		form->addRow("Junction deviation ($11)", junction);

		ml->addLayout(form);

		auto *mb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &mdlg);

		connect(mb, &QDialogButtonBox::accepted, &mdlg, &QDialog::accept);

		connect(mb, &QDialogButtonBox::rejected, &mdlg, &QDialog::reject);

		ml->addWidget(mb);

		if (mdlg.exec() != QDialog::Accepted) return;

		QStringList lines;

		lines << QStringLiteral("$11=%1").arg(junction->value(), 0, 'f', 4);

		lines << QStringLiteral("$120=%1").arg(xAcc->value(), 0, 'f', 1);

		lines << QStringLiteral("$121=%1").arg(yAcc->value(), 0, 'f', 1);

		lines << QStringLiteral("$122=%1").arg(zAcc->value(), 0, 'f', 1);

		if (!grbl_.sendImmediateLines(lines)) {

			QMessageBox::warning(this, QStringLiteral("GRBL Settings"), QStringLiteral("Failed to send settings (controller busy?)."));

			return;

		}

		statusBar()->showMessage(QStringLiteral("Motion settings sent to controller."), 2500);

	});



	auto *btnLayout = new QHBoxLayout();

	btnLayout->addWidget(refreshBtn);

	btnLayout->addWidget(editMotionBtn);

	btnLayout->addStretch();

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	btnLayout->addWidget(closeBtn);

	outer->addLayout(btnLayout);



	dlg.exec();

}
void MainWindow::showFirmwareUpdateDialog() {

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Firmware Update"));

	dlg.setMinimumWidth(560);

	auto *outer = new QVBoxLayout(&dlg);



	auto *info = new QLabel(QStringLiteral(

		"<p><b>Firmware update helper</b></p>"

		"<p>Firmware flashing is device-specific. This helper prepares common commands and links for external tools.</p>"));

	info->setWordWrap(true);

	outer->addWidget(info);



	QString connectionInfo = QStringLiteral("Not connected");

	if (grbl_.isConnected()) {

		connectionInfo = QStringLiteral("Connected: %1").arg(grbl_.portName());

	}

	auto *statusLabel = new QLabel(connectionInfo, &dlg);

	statusLabel->setWordWrap(true);

	outer->addWidget(statusLabel);



	auto *form = new QFormLayout();

	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



	auto *fwCombo = new QComboBox(&dlg);

	fwCombo->addItem(QStringLiteral("GRBL / FluidNC"), QStringLiteral("grbl"));

	fwCombo->addItem(QStringLiteral("Marlin (Laser/CNC)"), QStringLiteral("marlin"));

	fwCombo->addItem(QStringLiteral("DSP (Ruida/Trocen)"), QStringLiteral("dsp"));

	fwCombo->addItem(QStringLiteral("Other"), QStringLiteral("other"));

	if (grblFirmwareCombo_) {

		const QString fw = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

		const int idx = fwCombo->findData(fw);

		if (idx >= 0) fwCombo->setCurrentIndex(idx);

	}

	form->addRow(QStringLiteral("Controller type"), fwCombo);



	auto *fileEdit = new QLineEdit(&dlg);

	fileEdit->setPlaceholderText(QStringLiteral("Select firmware file (.hex/.bin)"));

	auto *browseBtn = new QPushButton(QStringLiteral("Browse…"), &dlg);

	connect(browseBtn, &QPushButton::clicked, &dlg, [fileEdit, &dlg]() {

		const QString path = QFileDialog::getOpenFileName(&dlg, QStringLiteral("Select Firmware"), QString(), QStringLiteral("Firmware (*.hex *.bin *.uf2 *.dfu);;All files (*.*)"));

		if (!path.isEmpty()) fileEdit->setText(path);

	});

	auto *fileRow = new QWidget(&dlg);

	auto *fileRowLayout = new QHBoxLayout(fileRow);

	fileRowLayout->setContentsMargins(0, 0, 0, 0);

	fileRowLayout->addWidget(fileEdit, 1);

	fileRowLayout->addWidget(browseBtn);

	form->addRow(QStringLiteral("Firmware file"), fileRow);



	outer->addLayout(form);



	auto *cmdLabel = new QLabel(QStringLiteral("Suggested command / notes"), &dlg);

	outer->addWidget(cmdLabel);

	auto *cmdBox = new QPlainTextEdit(&dlg);

	cmdBox->setReadOnly(true);

	cmdBox->setMinimumHeight(140);

	outer->addWidget(cmdBox, 1);



	auto buildCommand = [&]() -> QString {

		const QString fw = fwCombo->currentData().toString();

		const QString filePath = fileEdit->text().trimmed().isEmpty() ? QStringLiteral("firmware.hex") : fileEdit->text().trimmed();

		const QString port = grbl_.isConnected() ? grbl_.portName() : QStringLiteral("COM3");

		const QString baud = grblBaudCombo_ ? grblBaudCombo_->currentText().trimmed() : QStringLiteral("115200");

		if (fw == QStringLiteral("grbl")) {

			return QStringLiteral(

				"GRBL / FluidNC (example using avrdude)\n"

				"- Ensure the controller is in bootloader mode.\n"

				"- Install avrdude or use your vendor flasher.\n\n"

				"avrdude -p atmega328p -c arduino -P %1 -b %2 -D -U flash:w:\"%3\":i\n\n"

				"If your controller is not ATmega328p, change the MCU and programmer accordingly.")

				.arg(port, baud, filePath);

		}

		if (fw == QStringLiteral("marlin")) {

			return QStringLiteral(

				"Marlin (example using avrdude)\n"

				"- Use the correct MCU/programmer for your board.\n\n"

				"avrdude -p atmega2560 -c wiring -P %1 -b %2 -D -U flash:w:\"%3\":i\n")

				.arg(port, baud, filePath);

		}

		if (fw == QStringLiteral("dsp")) {

			return QStringLiteral(

				"DSP controllers (Ruida/Trocen) use proprietary upload tools.\n"

				"Recommended workflow:\n"

				"- Export your job to SVG/DXF and import into RDWorks/LightBurn.\n"

				"- Use the vendor firmware utility for updates.");

		}

		return QStringLiteral(

			"Select a controller type to see recommended flashing instructions.\n"

			"Use the vendor-provided updater when available.");

	};



	auto updateCmd = [&]() {

		cmdBox->setPlainText(buildCommand());

	};

	QObject::connect(fwCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateCmd(); });

	QObject::connect(fileEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { updateCmd(); });

	updateCmd();



	auto *btnRow = new QHBoxLayout();

	auto *copyBtn = new QPushButton(QStringLiteral("Copy Command"), &dlg);

	connect(copyBtn, &QPushButton::clicked, &dlg, [&]() {

		QApplication::clipboard()->setText(cmdBox->toPlainText());

		statusBar()->showMessage(QStringLiteral("Firmware command copied to clipboard."), 2000);

	});

	btnRow->addWidget(copyBtn);

	btnRow->addStretch();

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	btnRow->addWidget(closeBtn);

	outer->addLayout(btnRow);



	dlg.exec();

}


// Helper Functions - GRBL Session Management

MainWindow::GrblSession &MainWindow::activeGrblSession() {

	if (grblActiveIndex_ < 0 || grblActiveIndex_ >= grblSessions_.size()) {

		activeGrbl();

	}

	return *grblSessions_[grblActiveIndex_];

}


laserapp::LaserController* MainWindow::getActiveController() const {
	// Try FleetManager first — if it has an active session with a controller, use that
	if (fleetManager_) {
		auto *ctrl = fleetManager_->activeController();
		if (ctrl)
			return ctrl;
	}

	const SendMethod method = activeMachinePreferredSendMethod();
	switch (method) {
		case SendMethod::Ruida:
			return ruidaController_;
		case SendMethod::GcodeController:
			// Explicit streaming controller (Smoothie, etc.) — return it even if not connected
			// so callers can check connectionState() themselves
			if (smoothieController_)
				return smoothieController_;
			break;
		case SendMethod::GrblSerial:
		case SendMethod::XtoolWifi:
			// GRBL handles both serial and xTool Wi-Fi (Wi-Fi uses GRBL for commands)
			return nullptr; // Use legacy grbl_ for now
		case SendMethod::Unsupported:
		default: {
			// Check if any other controller is connected
			if (smoothieController_ && smoothieController_->connectionState() == laserapp::ConnectionState::Connected)
				return smoothieController_;
			if (galvoController_ && galvoController_->connectionState() == laserapp::ConnectionState::Connected)
				return galvoController_;
			if (industrialController_ && industrialController_->connectionState() == laserapp::ConnectionState::Connected)
				return industrialController_;
			return nullptr;
		}
	}
	return nullptr;
}




QString MainWindow::grblJobsDirPath() const {

	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

	return QDir(base).filePath("grbl_jobs");

}


void MainWindow::saveMachineType() {

	QSettings s("AxisGlam", "AxisGlam");

	s.setValue("machine/type", machineTypeToString(machineType_));

	s.setValue("machine/controllerType", controllerType_);

	s.setValue("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm);

	s.setValue("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm);

	s.setValue("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm);

	s.setValue("machine/invertY", lastGcodeSettings_.invertY);

	s.setValue("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm);

	s.setValue("machine/kerfMode", int(lastGcodeSettings_.kerfMode));

	s.setValue("machine/mmPerSvgUnit", lastGcodeSettings_.mmPerSvgUnit);

	s.setValue("machine/defaultFeedRateMmPerMin", lastGcodeSettings_.feedRateMmPerMin);

	s.setValue("machine/rapidRateMmPerMin", lastGcodeSettings_.rapidRateMmPerMin);

	s.setValue("machine/defaultPowerS", lastGcodeSettings_.powerS);

	s.setValue("machine/useAbsoluteCoords", lastGcodeSettings_.useAbsolute);

	s.setValue("machine/startFrom", int(lastGcodeSettings_.startFrom));

	s.setValue("machine/jobOrigin", int(lastGcodeSettings_.jobOrigin));

	s.setValue("machine/pathOptimizeMode", int(lastGcodeSettings_.pathOptimizeMode));

	s.setValue("machine/pathOptimizeLookahead", lastGcodeSettings_.pathOptimizeLookahead);

	s.setValue("machine/rasterScanStrategy", int(lastGcodeSettings_.rasterScanStrategy));

	s.setValue("machine/rasterFastBlankTravel", lastGcodeSettings_.rasterFastBlankTravel);

	s.setValue("machine/userOriginX", lastGcodeSettings_.userOriginX);

	s.setValue("machine/userOriginY", lastGcodeSettings_.userOriginY);

	s.setValue("machine/laserWatts", machineLaserWatts_);

	s.setValue("machine/surfaceMode", machineSurfaceModeToInt(machineSurfaceMode_));

	// Rotary settings.

	s.setValue("machine/rotaryRollerDiameterMm", rotaryRollerDiameterMm_);

	s.setValue("machine/rotaryObjectDiameterMm", rotaryObjectDiameterMm_);

	s.setValue("machine/rotaryStepsPerRev", rotaryStepsPerRev_);

	s.setValue("machine/rotaryIsChuck", rotaryIsChuck_);

	s.setValue("machine/rotaryMirrorOutput", rotaryMirrorOutput_);

	s.setValue("machine/rotaryAxis", rotaryAxis_);

	s.setValue("machine/frameLaserOn", frameLaserOn_);

	s.setValue("machine/frameLaserPercent", frameLaserPercent_);

	s.setValue("machine/grblFrameSpeedMmPerMin", grblFrameSpeedMmPerMin_);

	s.setValue("machine/grblFramePowerS", grblFramePowerS_);

	s.setValue("machine/grblAutoHomeInAbsolute", grblAutoHomeInAbsolute_);

	s.setValue("machine/grblAutoUnlockAfterHome", grblAutoUnlockAfterHome_);

	s.setValue("machine/grblAutoUnlockInRelative", grblAutoUnlockInRelative_);

	s.setValue("machine/grblAirAssistM8", grblAirAssistM8_);

	s.setValue("machine/xtoolWifiHost", xtoolWifiHost_);

	s.setValue("machine/xtoolWifiPort", xtoolWifiPort_);

	s.setValue("machine/xtoolWifiAutoHomeInAbsolute", xtoolWifiAutoHomeInAbsolute_);

	s.setValue("machine/xtoolWifiG92RemapAfterHome", xtoolWifiG92RemapAfterHome_);

	s.setValue("machine/xtoolWifiStartMode", xtoolWifiStartMode_);

}


QString MainWindow::generateGcodeOrWarn(QString *warningsOut, laserapp::PathOptimizationStats *statsOut) {

	if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

		if (warningsOut) {

			*warningsOut = "No structured shapes to export.";

		}

		return {};

	}

	int serialUsed = 0;

	laserapp::SvgDocument exportDoc = buildExportDocWithVariableText(&serialUsed);

	// Sync rotary settings before G-code generation.

	lastGcodeSettings_.rotaryEnabled = (machineSurfaceMode_ == MachineSurfaceMode::Rotary);

	lastGcodeSettings_.rotaryObjectDiameterMm = rotaryObjectDiameterMm_;

	lastGcodeSettings_.rotaryRollerDiameterMm = rotaryRollerDiameterMm_;

	lastGcodeSettings_.rotaryIsChuck = rotaryIsChuck_;

	lastGcodeSettings_.rotaryMirrorOutput = rotaryMirrorOutput_;

	lastGcodeSettings_.rotaryAxis = rotaryAxis_;

	// Sync cylinder correction settings
	lastGcodeSettings_.cylinderCorrectionEnabled = cylinderCorrectionEnabled_;
	lastGcodeSettings_.cylinderDiameterMm = cylinderCorrectionDiameterMm_;
	lastGcodeSettings_.cylinderCorrectionXAxis = cylinderCorrectionXAxis_;

	laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, lastGcodeSettings_);

	if (warningsOut) {

		*warningsOut = res.warnings;

	}

	if (statsOut) {

		*statsOut = res.optimizationStats;

	}

	return res.gcode;

}

QString MainWindow::grblSessionDisplayName(const GrblSession &s) const {

	const QString base = s.label.isEmpty() ? QStringLiteral("Controller") : s.label;

	if (s.controller && s.controller->isConnected()) {

		return base + QStringLiteral(" (Connected)");

	}

	return base;

}


QString MainWindow::grblQueueCheckpointPath(int sessionId) {

	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

	return QDir(base).filePath(QStringLiteral("grbl_queue_checkpoint_%1.json").arg(sessionId));

}


QStringList MainWindow::cleanGcodeLinesForQueue(const QString &programText) {

	QStringList lines = programText.split('\n');

	QStringList cleaned;

	cleaned.reserve(lines.size());

	for (QString line : lines) {

		line = line.trimmed();

		if (line.isEmpty()) continue;

		if (line.startsWith(';')) continue;

		const int sc = line.indexOf(';');

		if (sc >= 0) line = line.left(sc).trimmed();

		if (line.isEmpty()) continue;

		cleaned.push_back(line);

	}

	return cleaned;

}



MainWindow::GrblSession &MainWindow::createGrblSession(const QString &label) {

	auto s = QSharedPointer<GrblSession>::create();

	s->id = grblNextId_++;

	s->label = label.isEmpty() ? QStringLiteral("Controller %1").arg(s->id) : label;

	s->controller = QSharedPointer<laserapp::GrblController>::create(this);

	if (grblPortCombo_) s->portName = grblPortCombo_->currentText().trimmed();

	if (grblBaudCombo_) s->baudRate = grblBaudCombo_->currentText().toInt();

	if (grblFirmwareCombo_) s->firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

	if (grblFileLogCheck_) s->logEnabled = grblFileLogCheck_->isChecked();

	if (grblFileLogPathEdit_) s->logPath = grblFileLogPathEdit_->text().trimmed();

	grblSessions_.push_back(s);

	rebuildGrblControllerCombo();

	return *grblSessions_.last();

}



laserapp::GrblController *MainWindow::activeGrbl() {

	if (grblActiveIndex_ < 0 || grblActiveIndex_ >= grblSessions_.size()) {

		if (grblSessions_.isEmpty()) {

			auto s = QSharedPointer<GrblSession>::create();

			s->id = grblNextId_++;

			s->label = QStringLiteral("Controller %1").arg(s->id);

			s->controller = QSharedPointer<laserapp::GrblController>::create(this);

			grblSessions_.push_back(s);

		}

		grblActiveIndex_ = 0;

	}

	return grblSessions_[grblActiveIndex_]->controller.data();

}



void MainWindow::openGcodeAndProcess() {

	const QString path = QFileDialog::getOpenFileName(

		this,

		QStringLiteral("Open G-code"),

		QFileInfo(currentPath_).absolutePath(),

		QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

	if (path.isEmpty()) {

		return;

	}

	QFile file(path);

	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {

		QMessageBox::critical(this, QStringLiteral("Open G-code"), QStringLiteral("Failed to open file:\n%1").arg(path));

		return;

	}

	const QString gcode = QString::fromUtf8(file.readAll());

	if (gcode.trimmed().isEmpty()) {

		QMessageBox::information(this, QStringLiteral("Open G-code"), QStringLiteral("The selected file is empty."));

		return;

	}

	externalProcessGcode_ = gcode;

	externalProcessWarnings_.clear();

	lastGcodeSettings_.machineType = machineType_;

	processJob();

}



void MainWindow::frameActiveMachine() {
	const SendMethod method = activeMachinePreferredSendMethod();
	if (method == SendMethod::XtoolWifi) {
		frameXtoolWifi();
		return;
	}

	// Try active controller with document bounds
	if (auto *ctrl = getActiveController()) {
		if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
			if (!structuredDoc_.has_value()) {
				statusBar()->showMessage("No document available.", 2500);
				return;
			}
			const QRectF docBounds = documentBoundsInScene(*structuredDoc_);
			if (docBounds.isEmpty()) {
				statusBar()->showMessage("No shapes to frame.", 2500);
				return;
			}
			if (ctrl->frame(docBounds, 1000.0)) {
				statusBar()->showMessage(QString("%1: Framing...").arg(ctrl->displayName()), 2500);
			} else {
				statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 2500);
			}
			return;
		}
	}

	// Fallback to GRBL job bounds method
	enqueueFrameJobBounds();
}



QString MainWindow::makeDryRunGcodeLaserOff(const QString &gcode, QString *notesOut) const {

	// Force all GRBL laser power words to S0. This keeps the same motion/path but prevents firing.

	QRegularExpression re(QStringLiteral("\\bS\\s*-?\\d+(?:\\.\\d+)?\\b"), QRegularExpression::CaseInsensitiveOption);

	QStringList lines = gcode.split(QChar('\n'));

	int changed = 0;

	for (QString &line : lines) {

		const QString trimmed = line.trimmed();

		if (trimmed.startsWith(QChar(';')) || trimmed.startsWith(QChar('('))) {

			continue;

		}

		// Avoid rewriting inline ';' comments.

		const int semi = line.indexOf(QChar(';'));

		QString codePart = (semi >= 0) ? line.left(semi) : line;

		QString commentPart = (semi >= 0) ? line.mid(semi) : QString();

		QRegularExpressionMatchIterator it = re.globalMatch(codePart);

		int lineMatches = 0;

		while (it.hasNext()) {

			it.next();

			lineMatches++;

		}

		if (lineMatches > 0) {

			changed += lineMatches;

			codePart.replace(re, QStringLiteral("S0"));

			line = codePart + commentPart;

		}

	}

	if (notesOut) {

		if (changed <= 0) {

			*notesOut = QStringLiteral("Dry run: no S power words found; queuing as-is.");

		} else {

			*notesOut = QStringLiteral("Dry run: forced %1 power words to S0.").arg(changed);

		}

	}

	QString out = lines.join(QChar('\n'));

	if (!out.endsWith(QChar('\n'))) out += QChar('\n');



	// Belt-and-suspenders: explicitly command laser/spindle off at the start.

	bool hasLeadingM5 = false;

	{

		QStringList checkLines = out.split(QChar('\n'));

		for (const QString &ln : checkLines) {

			const QString t = ln.trimmed();

			if (t.isEmpty()) continue;

			if (t.startsWith(QChar(';')) || t.startsWith(QChar('('))) continue;

			hasLeadingM5 = t.startsWith(QStringLiteral("M5"), Qt::CaseInsensitive);

			break;

		}

	}

	if (!hasLeadingM5) {

		out.prepend(QStringLiteral("M5\n"));

		if (notesOut && !notesOut->trimmed().isEmpty()) {

			*notesOut = notesOut->trimmed() + QStringLiteral("  (Prepended M5.)");

		} else if (notesOut) {

			*notesOut = QStringLiteral("Prepended M5.");

		}

	}

	return out;

}



bool MainWindow::centerJobInWorkspace(QString *outReason) {

	if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

		if (outReason) *outReason = QStringLiteral("No document loaded.");

		return false;

	}

	const double mmPerUnit = lastGcodeSettings_.mmPerSvgUnit;

	if (!std::isfinite(mmPerUnit) || mmPerUnit <= 1e-12) {

		if (outReason) *outReason = QStringLiteral("Invalid units (mmPerSvgUnit). Check G-code settings.");

		return false;

	}



	// Ensure bounds are current.

	refreshRunJobDock(true);

	if (!runJobLastHasBounds_) {

		if (outReason) *outReason = QStringLiteral("No job bounds available.");

		return false;

	}

	const QRectF canvasMm(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

	if (!canvasMm.isValid() || canvasMm.isEmpty()) {

		if (outReason) *outReason = QStringLiteral("Invalid work area size.");

		return false;

	}



	const QRectF bMm = runJobLastBounds_;

	double dxMm = canvasMm.center().x() - bMm.center().x();

	double dyMm = canvasMm.center().y() - bMm.center().y();



	// If the job fits in an axis, clamp so it lands fully inside the canvas.

	if (bMm.width() <= canvasMm.width() + 1e-6) {

		const double minDx = 0.0 - bMm.left();

		const double maxDx = canvasMm.width() - bMm.right();

		dxMm = std::clamp(dxMm, minDx, maxDx);

	}

	if (bMm.height() <= canvasMm.height() + 1e-6) {

		const double minDy = 0.0 - bMm.top();

		const double maxDy = canvasMm.height() - bMm.bottom();

		dyMm = std::clamp(dyMm, minDy, maxDy);

	}



	const QPointF deltaSvg = QPointF(dxMm / mmPerUnit, dyMm / mmPerUnit);

	if (QLineF(QPointF(0, 0), deltaSvg).length() < 1e-6) {

		if (outReason) *outReason = QStringLiteral("Already centered.");

		return false;

	}



	const auto before = *structuredDoc_;

	auto after = before;

	for (auto &sh : after.shapes) {

		sh.translate += deltaSvg;

	}

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Center Job"), before, after));

	refreshRunJobDock(true);

	return true;

}
void MainWindow::enqueueFrameSelectionJob() {
		// For selection framing, we need to compute bounds from the scene
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 2500);
			return;
		}

		// Get selection bounds from preview
		const QVector<int> selected = (preview_ && preview_->isStructuredMode()) ? preview_->selectedShapeIndices() : QVector<int>();
		QRectF bounds;
		if (selected.isEmpty() || !selectionBounds(selected, bounds)) {
			statusBar()->showMessage("No selection to frame.", 2500);
			return;
		}

		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			frameXtoolWifiBounds(bounds);
			return;
		}

		// Try active controller next with direct frame command if available
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (ctrl->frame(bounds, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing selection...").arg(ctrl->displayName()), 2500);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 2500);
				}
				return;
			}
		}

		// Fallback to GRBL G-code method
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 2500);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);
			return;
		}
		QString warnings;

		const QString gcode = buildFrameGcodeForSelection(false, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 2500);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Selection", gcode, true);

	}



void MainWindow::enqueueFrameRectJob() {
		// For rectangular framing, check if there's a bounding rect we can use
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 2500);
			return;
		}

		// Compute full document bounds from scene paths
		const QRectF docBounds = documentBoundsInScene(*structuredDoc_);
		if (docBounds.isEmpty()) {
			statusBar()->showMessage("No shapes to frame.", 2500);
			return;
		}

		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			frameXtoolWifiBounds(docBounds);
			return;
		}

		// Try active controller next with direct frame command if available
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (ctrl->frame(docBounds, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing rectangle...").arg(ctrl->displayName()), 2500);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 2500);
				}
				return;
			}
		}

		// Fallback to GRBL G-code method
		if (!grbl_.isConnected()) {

			statusBar()->showMessage("Connect to GRBL first.", 2500);

			return;

		}

		if (grbl_.isSending()) {

			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);

			return;

		}

		QString warnings;

		const QString gcode = buildFrameGcodeForSelection(true, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 2500);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Rect", gcode, true);

	}



void MainWindow::showFrameSettingsDialog() {

		QDialog dlg(this);

		dlg.setWindowTitle("Frame Settings");

		dlg.setMinimumWidth(280);

		

		auto *layout = new QVBoxLayout(&dlg);

		auto *form = new QFormLayout();

		

		auto *speedSpin = new QDoubleSpinBox(&dlg);

		speedSpin->setRange(100, 30000);

		speedSpin->setSuffix(" mm/min");

		speedSpin->setDecimals(0);

		speedSpin->setValue(grblFrameSpeedMmPerMin_);

		speedSpin->setToolTip("Speed for frame travel moves");

		form->addRow("Frame Speed:", speedSpin);

		

		auto *powerSpin = new QSpinBox(&dlg);

		powerSpin->setRange(0, 1000);

		powerSpin->setValue(grblFramePowerS_);

		powerSpin->setToolTip("Laser power (S value) during framing.\n0 = laser off, low values for visible spot.");

		form->addRow("Laser Power (S):", powerSpin);

		

		auto *infoLabel = new QLabel("Power 0 = laser off during frame\nUse low power (10-50) for visible dot", &dlg);

		infoLabel->setStyleSheet("color: #888; font-size: 10px;");

		form->addRow(infoLabel);

		

		layout->addLayout(form);

		

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		layout->addWidget(buttons);

		

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		

		if (dlg.exec() == QDialog::Accepted) {

			grblFrameSpeedMmPerMin_ = speedSpin->value();

			grblFramePowerS_ = powerSpin->value();

			saveMachineType();

			statusBar()->showMessage(QString("Frame settings: %1 mm/min, S%2")

				.arg(grblFrameSpeedMmPerMin_, 0, 'f', 0)

				.arg(grblFramePowerS_), 2500);

		}

	}



	static QStringList cleanGcodeLinesForQueue(const QString &programText) {

		QStringList lines = programText.split('\n');

		QStringList cleaned;

		cleaned.reserve(lines.size());

		for (QString line : lines) {

			line = line.trimmed();

			if (line.isEmpty()) continue;

			if (line.startsWith(';')) continue;

			const int sc = line.indexOf(';');

			if (sc >= 0) line = line.left(sc).trimmed();

			if (line.isEmpty()) continue;

			cleaned.push_back(line);

		}

		return cleaned;

	}



	laserapp::GcodeSettings MainWindow::makeFrameSettings() const {

		laserapp::GcodeSettings s = lastGcodeSettings_;

		s.machineType = laserapp::MachineType::GrblLaser;

		s.kerfWidthMm = 0.0;

		s.maxContinuousLaserOnSec = 0.0;

		s.useM4DynamicPower = false;

		s.pathOptimizeMode = laserapp::PathOptimizeMode::Off;

		// Use user-configurable frame speed and power

		s.feedRateMmPerMin = grblFrameSpeedMmPerMin_;

		s.rapidRateMmPerMin = grblFrameSpeedMmPerMin_;

		s.powerS = grblFramePowerS_;

		return s;

	}



	laserapp::SvgLayer MainWindow::makeFrameLayer(const laserapp::GcodeSettings &s) const {

		laserapp::SvgLayer layer;

		layer.name = "Frame";

		layer.color = Qt::black;

		layer.opType = laserapp::LayerOperationType::Cut;

		layer.engraveMode = laserapp::EngraveMode::Line;

		layer.feedRateMmPerMin = s.feedRateMmPerMin;

		layer.powerS = s.powerS;

		layer.passes = 1;

		return layer;

	}



	static bool convertImageToOutlinePath(laserapp::SvgShape &shape, const laserapp::GcodeSettings &settings);

	QString MainWindow::buildFrameGcodeForSelection(bool boundingRect, QString *warningsOut) {

		if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

			if (warningsOut) *warningsOut = "No shapes.";

			return {};

		}

		const QVector<int> selected = (preview_ && preview_->isStructuredMode()) ? preview_->selectedShapeIndices() : QVector<int>();

		if (!boundingRect && selected.isEmpty()) {

			if (warningsOut) *warningsOut = "Select one or more shapes first.";

			return {};

		}



		laserapp::SvgDocument doc = *structuredDoc_;

		const laserapp::GcodeSettings frameSettings = makeFrameSettings();

		doc.layers.clear();

		doc.layers.push_back(makeFrameLayer(frameSettings));

		doc.shapes.clear();



		if (boundingRect) {

			QRectF b;

			bool ok = false;

			if (!selected.isEmpty()) {

				ok = selectionBounds(selected, b);

			}

			if (!ok) {

				b = documentBoundsInScene(*structuredDoc_);

				ok = b.isValid() && b.width() > 1e-9 && b.height() > 1e-9;

			}

			if (!ok) {

				if (warningsOut) *warningsOut = "No measurable bounds.";

				return {};

			}

			// Clamp frame bounds to the workspace to prevent machine soft-limit errors.
			{
				const double unit = std::max(1e-9, frameSettings.mmPerSvgUnit);
				const double maxSvgX = frameSettings.canvasWidthMm / unit;
				const double maxSvgY = frameSettings.canvasHeightMm / unit;
				const QRectF workspace(0, 0, maxSvgX, maxSvgY);
				b = b.intersected(workspace);
				if (b.width() <= 1e-9 || b.height() <= 1e-9) {
					if (warningsOut) *warningsOut = "Frame bounds entirely outside workspace.";
					return {};
				}
			}

			laserapp::SvgShape r;

			r.type = laserapp::SvgShapeType::Rect;

			r.layerIndex = 0;

			r.outputEnabled = true;

			r.groupId = 0;

			r.translate = QPointF(0, 0);

			r.transform = QTransform();

			r.rect = QRectF(b.x(), b.y(), b.width(), b.height());

			r.style.fillNone = true;

			r.style.fill = Qt::transparent;

			r.style.stroke = Qt::black;

			r.style.strokeWidth = 1.0;

			doc.shapes.push_back(std::move(r));

		} else {

			doc.shapes.reserve(selected.size());

			for (int idx : selected) {

				if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

				laserapp::SvgShape s = structuredDoc_->shapes[idx];

				s.layerIndex = 0;

				s.outputEnabled = true;

				s.groupId = 0;

				s.style.fillNone = true;

				s.style.fill = Qt::transparent;

				s.style.stroke = Qt::black;

				s.style.strokeWidth = 1.0;

				if (s.type == laserapp::SvgShapeType::Image) {

					// Try to trace actual burn area outline for alignment accuracy
					if (!convertImageToOutlinePath(s, frameSettings)) {
						// Tracing failed - convert to bounding path
						QPainterPath imgPath = shapeToScenePath(s);
						if (imgPath.isEmpty()) {
							imgPath.addRect(s.rect);
							const QTransform m = QTransform::fromTranslate(s.translate.x(), s.translate.y()) * s.transform;
							imgPath = m.map(imgPath);
						}
						s.type = laserapp::SvgShapeType::Path;
						s.path = imgPath;
						s.href.clear();
						s.rasterOverridesEnabled = false;
						s.translate = QPointF(0, 0);
						s.transform = QTransform();
					}

				}

				// For text, convert to path outlines
				if (s.type == laserapp::SvgShapeType::Text) {
					QPainterPath textPath = shapeToScenePath(s);
					if (!textPath.isEmpty()) {
						s.type = laserapp::SvgShapeType::Path;
						s.path = textPath;
						s.translate = QPointF(0, 0);
						s.transform = QTransform();
					}
				}

				doc.shapes.push_back(std::move(s));

			}

			if (doc.shapes.isEmpty()) {

				if (warningsOut) *warningsOut = "Selection produced no frame-able shapes.";

				return {};

			}

		}



		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);

		if (warningsOut) {

			*warningsOut = res.warnings;

		}

		return res.gcode;

	}



	// Helper function to trace image outline for frame operation
	static bool convertImageToOutlinePath(laserapp::SvgShape &shape, const laserapp::GcodeSettings &settings) {
		if (shape.type != laserapp::SvgShapeType::Image || shape.href.isEmpty()) {
			return false;
		}

		// Load image
		QImage img = loadImageFromHref(shape.href);
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			return false;
		}

		// Convert to ARGB32
		img = img.convertToFormat(QImage::Format_ARGB32);
		if (img.isNull()) {
			return false;
		}

		// The target rectangle starts as shape.rect but will be adjusted for crop
		QRectF targetRect = shape.rect.normalized();
		if (targetRect.width() <= 0.0 || targetRect.height() <= 0.0) {
			return false;
		}

		// Apply crop if enabled and adjust target rect accordingly
		if (shape.cropEnabled) {
			const QRectF crop01 = shape.cropRect01.normalized();
			const double x0 = std::clamp(crop01.x(), 0.0, 1.0);
			const double y0 = std::clamp(crop01.y(), 0.0, 1.0);
			const double x1 = std::clamp(crop01.x() + crop01.width(), 0.0, 1.0);
			const double y1 = std::clamp(crop01.y() + crop01.height(), 0.0, 1.0);

			if (x1 > x0 + 1e-12 && y1 > y0 + 1e-12) {
				const int w = img.width();
				const int h = img.height();
				const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
				const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
				const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
				const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
				const QRect cropPx(ix0, iy0, ix1 - ix0, iy1 - iy0);

				if (cropPx.isValid() && cropPx.width() > 0 && cropPx.height() > 0) {
					// Crop the image
					img = img.copy(cropPx);

					// Adjust target rect to match the cropped region
					// The crop is in normalized 0-1 space relative to the original image
					targetRect = QRectF(
						targetRect.left() + x0 * targetRect.width(),
						targetRect.top() + y0 * targetRect.height(),
						(x1 - x0) * targetRect.width(),
						(y1 - y0) * targetRect.height()
					);
				}
			}
		}

		const QRectF r = targetRect;

		// Apply hue band filter if enabled
		if (shape.hueBandEnabled) {
			const int start = std::clamp(shape.hueStartDeg, 0, 359);
			const int end = std::clamp(shape.hueEndDeg, 0, 359);
			const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
			const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;

			auto hueInRangeDeg = [](int h, int start, int end) -> bool {
				start = (start % 360 + 360) % 360;
				end = (end % 360 + 360) % 360;
				h = (h % 360 + 360) % 360;
				if (start <= end) return h >= start && h <= end;
				return h >= start || h <= end;
			};
			auto circularDistanceDeg = [](int a, int b) -> int {
				a = (a % 360 + 360) % 360;
				b = (b % 360 + 360) % 360;
				const int d = std::abs(a - b);
				return std::min(d, 360 - d);
			};
			auto hueBandWeight01 = [&](const QRgb px, int startDeg, int endDeg, int overlapDeg, double neutralW) -> double {
				const int a = qAlpha(px);
				if (a <= 0) return 0.0;
				QColor c = QColor::fromRgba(px);
				int hh = -1, ss = 0, vv = 0, aa = 0;
				c.getHsv(&hh, &ss, &vv, &aa);
				if (hh < 0 || ss < 16) return std::clamp(neutralW, 0.0, 1.0);
				if (hueInRangeDeg(hh, startDeg, endDeg)) return 1.0;
				if (overlapDeg > 0) {
					const int d = std::min(circularDistanceDeg(hh, startDeg), circularDistanceDeg(hh, endDeg));
					if (d <= overlapDeg) {
						return std::clamp(1.0 - (double(d) / double(overlapDeg)), 0.0, 1.0);
					}
				}
				return 0.0;
			};

			for (int y = 0; y < img.height(); ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					const QRgb px = row[x];
					const int a = qAlpha(px);
					if (a == 0) continue;
					const double wgt = hueBandWeight01(px, start, end, overlap, neutralW);
					const int na = int(std::round(double(a) * wgt));
					row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
				}
			}
		}

		// Apply clip path if enabled
		if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
			img = laserapp::applyClipPathMask(std::move(img), shape.clipPath, r);
		}

		// Apply preprocessing (brightness, contrast, sharpen, despeckle, tone)
		laserapp::RasterToneSettings tone;
		tone.enabled = settings.rasterToneEnabled;
		tone.black = settings.rasterToneBlack;
		tone.white = settings.rasterToneWhite;
		tone.gamma100 = settings.rasterToneGamma100;
		img = laserapp::applyRasterPreprocess(std::move(img), settings.rasterAutoLevel,
			settings.rasterBrightness, settings.rasterContrast,
			settings.rasterSharpen, settings.rasterDespeckle, tone);

		// Apply threshold if enabled
		if (settings.rasterThresholdEnabled) {
			laserapp::RasterThresholdSettings ts;
			ts.enabled = true;
			ts.autoThreshold = settings.rasterThresholdAuto;
			ts.threshold = settings.rasterThresholdValue;
			img = laserapp::applyBinaryThreshold(std::move(img), ts, settings.rasterInvert, nullptr);
		}

		// Trace the binary mask to a path
		QPainterPath outlinePath = laserapp::traceBinaryMaskToPath(img, r);
		if (outlinePath.isEmpty()) {
			return false;
		}

		// Convert shape to path type with the traced outline
		// The path is already in absolute SVG coordinates (targetRect), so clear transforms
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = outlinePath;
		shape.href.clear();
		shape.rasterOverridesEnabled = false;
		shape.translate = QPointF(0, 0);
		shape.transform = QTransform();

		return true;
	}

	QString MainWindow::buildFrameOutlineGcode(QString *warningsOut) {
		// Build G-code that traces actual shape outlines (silhouettes) instead of bounding box.
		if (!structuredDoc_.has_value()) {
			if (warningsOut) *warningsOut = QStringLiteral("No document available.");
			return {};
		}

		laserapp::SvgDocument doc = *structuredDoc_;
		laserapp::GcodeSettings frameSettings = makeFrameSettings();

		// Use frame layer for all shapes
		doc.layers.clear();
		doc.layers.push_back(makeFrameLayer(frameSettings));

		// Remove disabled shapes and convert enabled ones to outline-only rendering
		QVector<laserapp::SvgShape> outlineShapes;
		outlineShapes.reserve(doc.shapes.size());

		for (auto &shape : doc.shapes) {
			if (!shape.outputEnabled) continue;

			shape.layerIndex = 0;
			shape.style.fillNone = true;
			shape.style.fill = Qt::transparent;
			shape.style.stroke = Qt::black;
			shape.style.strokeWidth = 1.0;

			// For images, trace actual burn area outline
			if (shape.type == laserapp::SvgShapeType::Image) {
				if (!convertImageToOutlinePath(shape, frameSettings)) {
					// Tracing failed - convert to a Path using the image's bounding geometry
					// (preserves translate/transform so the rect appears at the right position)
					QPainterPath imgPath = shapeToScenePath(shape);
					if (imgPath.isEmpty()) {
						imgPath.addRect(shape.rect);
						const QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
						imgPath = m.map(imgPath);
					}
					shape.type = laserapp::SvgShapeType::Path;
					shape.path = imgPath;
					shape.href.clear();
					shape.rasterOverridesEnabled = false;
					shape.translate = QPointF(0, 0);
					shape.transform = QTransform();
				}
			}

			// For text, convert to path outlines
			if (shape.type == laserapp::SvgShapeType::Text) {
				QPainterPath textPath = shapeToScenePath(shape);
				if (!textPath.isEmpty()) {
					shape.type = laserapp::SvgShapeType::Path;
					shape.path = textPath;
					shape.translate = QPointF(0, 0);
					shape.transform = QTransform();
				}
			}

			outlineShapes.push_back(std::move(shape));
		}

		if (outlineShapes.isEmpty()) {
			if (warningsOut) *warningsOut = QStringLiteral("No output-enabled shapes to frame.");
			return {};
		}

		// Clamp outline shapes to workspace bounds to prevent machine soft-limit errors.
		{
			const double unit = std::max(1e-9, frameSettings.mmPerSvgUnit);
			const double maxSvgX = frameSettings.canvasWidthMm / unit;
			const double maxSvgY = frameSettings.canvasHeightMm / unit;
			const QRectF workspace(0, 0, maxSvgX, maxSvgY);

			QVector<laserapp::SvgShape> clampedShapes;
			clampedShapes.reserve(outlineShapes.size());

			for (auto &shape : outlineShapes) {
				// Compute the shape's scene-space bounding rect
				QRectF shapeBounds;
				if (shape.type == laserapp::SvgShapeType::Path && !shape.path.isEmpty()) {
					QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
					shapeBounds = m.mapRect(shape.path.boundingRect());
				} else {
					QTransform m = QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) * shape.transform;
					shapeBounds = m.mapRect(shape.rect);
				}

				// Skip shapes entirely outside workspace
				if (!shapeBounds.intersects(workspace)) continue;

				// If shape is entirely inside workspace, keep as-is
				if (workspace.contains(shapeBounds)) {
					clampedShapes.push_back(std::move(shape));
					continue;
				}

				// Shape partially outside: clip to workspace using QPainterPath intersection
				QPainterPath scenePath = shapeToScenePath(shape);
				if (scenePath.isEmpty()) {
					scenePath.addRect(shapeBounds);
				}
				QPainterPath workspacePath;
				workspacePath.addRect(workspace);
				QPainterPath clipped = scenePath.intersected(workspacePath);
				if (clipped.isEmpty()) continue;

				shape.type = laserapp::SvgShapeType::Path;
				shape.path = clipped;
				shape.translate = QPointF(0, 0);
				shape.transform = QTransform();
				clampedShapes.push_back(std::move(shape));
			}

			if (clampedShapes.isEmpty()) {
				if (warningsOut) *warningsOut = QStringLiteral("Frame outlines entirely outside workspace.");
				return {};
			}

			outlineShapes = std::move(clampedShapes);
		}

		doc.shapes = std::move(outlineShapes);
		qDebug() << "[Frame Outline] Generating G-code for" << doc.shapes.size() << "shape outlines";

		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);
		if (warningsOut) *warningsOut = res.warnings;
		return res.gcode;
	}

	QString MainWindow::buildFrameGcodeForBoundsMm(const QRectF &boundsMm, QString *warningsOut) {

		if (!boundsMm.isValid() || boundsMm.width() <= 1e-9 || boundsMm.height() <= 1e-9) {

			if (warningsOut) *warningsOut = QStringLiteral("No measurable job bounds.");

			return {};

		}

		// Clamp to workspace to prevent machine soft-limit errors.
		const QRectF workspaceMm(0, 0,
			std::max(1.0, lastGcodeSettings_.canvasWidthMm),
			std::max(1.0, lastGcodeSettings_.canvasHeightMm));
		QRectF clampedMm = boundsMm.intersected(workspaceMm);
		if (clampedMm.width() <= 1e-9 || clampedMm.height() <= 1e-9) {
			if (warningsOut) *warningsOut = QStringLiteral("Frame bounds entirely outside workspace.");
			return {};
		}

		laserapp::SvgDocument doc;

		laserapp::GcodeSettings frameSettings = makeFrameSettings();

		// The bounds we have are in mm (from parsed G-code), so treat doc units as mm.

		frameSettings.mmPerSvgUnit = 1.0;

		doc.layers.clear();

		doc.layers.push_back(makeFrameLayer(frameSettings));

		doc.shapes.clear();



		laserapp::SvgShape r;

		r.type = laserapp::SvgShapeType::Rect;

		r.layerIndex = 0;

		r.outputEnabled = true;

		r.groupId = 0;

		r.translate = QPointF(0, 0);

		r.transform = QTransform();

		r.rect = QRectF(clampedMm.x(), clampedMm.y(), clampedMm.width(), clampedMm.height());

		r.style.fillNone = true;

		r.style.fill = Qt::transparent;

		r.style.stroke = Qt::black;

		r.style.strokeWidth = 1.0;

		doc.shapes.push_back(std::move(r));



		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(doc, frameSettings);

		if (warningsOut) *warningsOut = res.warnings;

		return res.gcode;

	}




// ============================================================================
// GRBL Controller Session Management (Extracted from main.cpp inline class)
// ============================================================================

void MainWindow::rebuildGrblControllerCombo() {

	if (!grblControllerCombo_) {

		return;

	}

	QSignalBlocker b(grblControllerCombo_);

	grblControllerCombo_->clear();

	for (int i = 0; i < grblSessions_.size(); ++i) {

		const GrblSession &s = *grblSessions_[i];

		grblControllerCombo_->addItem(grblSessionDisplayName(s), i);

	}

	if (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblControllerCombo_->count()) {

		grblControllerCombo_->setCurrentIndex(grblActiveIndex_);

	}

}


void MainWindow::handleGrblConnectionChanged(int sessionIndex, bool connected, bool updateUi) {

	if (sessionIndex < 0 || sessionIndex >= grblSessions_.size()) {

		return;

	}

	GrblSession &session = *grblSessions_[sessionIndex];

	auto *ctrl = session.controller.data();

	if (updateUi) {

		if (grblConnectButton_) {

			grblConnectButton_->setEnabled(!connected);

		}

		if (grblAutoDetectButton_) {

			const bool allowDetect = !connected && (!grblAutoDetector_ || !grblAutoDetector_->isRunning());

			grblAutoDetectButton_->setEnabled(allowDetect);

		}

		if (grblStopDetectButton_) {

			grblStopDetectButton_->setEnabled(grblAutoDetector_ && grblAutoDetector_->isRunning());

		}

		if (grblDisconnectButton_) {

			grblDisconnectButton_->setEnabled(connected);

		}

		if (grblUnlockButton_) {

			// Enable if GRBL connected OR active controller connected
			auto *activeCtrl = getActiveController();
			const bool ctrlReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
			grblUnlockButton_->setEnabled((connected && !grbl_.isSending()) || ctrlReady);

		}

		if (grblHomeButton_) {

			// Enable if GRBL connected OR active controller connected
			auto *activeCtrl = getActiveController();
			const bool ctrlReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
			grblHomeButton_->setEnabled((connected && !grbl_.isSending()) || ctrlReady);

		}

		if (grblInfoButton_) {

			grblInfoButton_->setEnabled(connected && !grbl_.isSending());

		}

		if (grblSettingsButton_) {

			grblSettingsButton_->setEnabled(connected && !grbl_.isSending());

		}

		if (runJobDock_ && runJobDock_->isVisible()) {

			refreshRunJobDock(false);

		}

		// Enable jog controls if GRBL connected OR active controller connected
		auto *activeCtrl = getActiveController();
		const bool ctrlJogReady = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected && !activeCtrl->isSending();
		const bool jogEnabled = (connected && !grbl_.isSending()) || ctrlJogReady;

		if (grblJogStepCombo_) {

			grblJogStepCombo_->setEnabled(jogEnabled);

		}

		if (grblJogFeedSpin_) {

			grblJogFeedSpin_->setEnabled(jogEnabled);

		}

		for (auto *b : {grblJogXNegButton_, grblJogXPosButton_, grblJogYNegButton_, grblJogYPosButton_, grblJogZNegButton_, grblJogZPosButton_}) {

			if (b) {

				b->setEnabled(jogEnabled);

			}

		}

		updateGrblQueueUi();

	}



	// Auto-reconnect logic (per controller).

	if (!connected && session.autoReconnectEnabled && !session.lastPortName.isEmpty()) {

		if (session.autoReconnectAttempts < kGrblMaxReconnectAttempts) {

			if (!session.autoReconnectTimer) {

				session.autoReconnectTimer = new QTimer(this);

				session.autoReconnectTimer->setSingleShot(true);

				connect(session.autoReconnectTimer, &QTimer::timeout, this, [this, sessionIndex]() {

					attemptGrblReconnect(sessionIndex);

				});

			}

			const int delayMs = 2000 * (1 << session.autoReconnectAttempts);

			if (updateUi && grblLog_) {

				grblLog_->append(QString("<i>Connection lost. Auto-reconnect attempt %1/%2 in %3s...</i>")

					.arg(session.autoReconnectAttempts + 1)

					.arg(kGrblMaxReconnectAttempts)

					.arg(delayMs / 1000));

			}

			session.autoReconnectTimer->start(delayMs);

		} else {

			if (updateUi && grblLog_) {

				grblLog_->append("<i>Auto-reconnect attempts exhausted. Please reconnect manually.</i>");

			}

		}

	} else if (connected) {

		session.autoReconnectAttempts = 0;

		if (session.autoReconnectTimer) {

			session.autoReconnectTimer->stop();

		}

	}



	rebuildGrblControllerCombo();

	Q_UNUSED(ctrl);

}

void MainWindow::setActiveGrblIndex(int idx) {

		if (idx == grblActiveIndex_) {

			return;

		}

		if (grbl_.isSending()) {

			if (statusBar()) {

				statusBar()->showMessage("Stop or pause the active controller before switching.", 2500);

			}

			rebuildGrblControllerCombo();

			return;

		}

		if (grblActiveIndex_ >= 0 && grblActiveIndex_ < grblSessions_.size()) {

			auto *prev = grblSessions_[grblActiveIndex_]->controller.data();

			if (prev) {

				const int prevIdx = grblActiveIndex_;

				prev->onConnectionChanged = [this, prevIdx](bool connected) {

					handleGrblConnectionChanged(prevIdx, connected, false);

				};

				prev->onSendProgress = nullptr;

				prev->onLogLine = nullptr;

				prev->onPositionUpdate = nullptr;

				prev->onCheckModeChanged = nullptr;

				prev->onJobStarted = nullptr;
				prev->onJobPaused = nullptr;
				prev->onJobResumed = nullptr;
				prev->onJobCompleted = nullptr;

			}

		}

		if (idx < 0 || idx >= grblSessions_.size()) {

			return;

		}

		grblActiveIndex_ = idx;

		rebuildGrblControllerCombo();

		if (bindActiveGrblCallbacks_) {

			bindActiveGrblCallbacks_();

		}

		// Sync UI settings from active session.

		GrblSession &session = activeGrblSession();

		if (grblPortCombo_ && !session.portName.isEmpty()) {

			QSignalBlocker b(grblPortCombo_);

			if (grblPortCombo_->findText(session.portName) < 0) {

				grblPortCombo_->addItem(session.portName);

			}

			grblPortCombo_->setCurrentText(session.portName);

		}

		if (grblBaudCombo_ && session.baudRate > 0) {

			QSignalBlocker b(grblBaudCombo_);

			const QString baudStr = QString::number(session.baudRate);

			if (grblBaudCombo_->findText(baudStr) < 0) {

				grblBaudCombo_->addItem(baudStr);

			}

			grblBaudCombo_->setCurrentText(baudStr);

		}

		if (grblFirmwareCombo_) {

			QSignalBlocker b(grblFirmwareCombo_);

			int idxFw = grblFirmwareCombo_->findData(session.firmwareKey);

			if (idxFw < 0) idxFw = grblFirmwareCombo_->findData(QStringLiteral("grbl"));

			if (idxFw >= 0) grblFirmwareCombo_->setCurrentIndex(idxFw);

		}

		if (grblFileLogCheck_) {

			QSignalBlocker b(grblFileLogCheck_);

			grblFileLogCheck_->setChecked(session.logEnabled);

		}

		if (grblFileLogPathEdit_) {

			QSignalBlocker b(grblFileLogPathEdit_);

			grblFileLogPathEdit_->setText(session.logPath);

		}

		if (session.logEnabled) {

			QString p = session.logPath.trimmed();

			if (p.isEmpty()) {

				const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

				QDir().mkpath(defaultDir);

				const QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");

				p = QDir(defaultDir).filePath(QStringLiteral("grbl_%1.log").arg(ts));

				session.logPath = p;

				if (grblFileLogPathEdit_) grblFileLogPathEdit_->setText(p);

			}

			grbl_.setLogFilePath(p);

		} else {

			grbl_.setLogFilePath(QString());

		}

		loadGrblQueueCheckpoint();

		updateGrblQueueUi();

		if (grblAutoDetector_) {

			grblAutoDetector_->deleteLater();

			grblAutoDetector_ = nullptr;

		}

		if (grblFirmwareCombo_ && grblPortCombo_ && grblBaudCombo_ && grblAssertDtrCheck_ && grblAutoDetectButton_ && grblStopDetectButton_ && grblDetectStatusLabel_) {

			GrblAutoDetector::Ui ui;

			ui.portCombo = grblPortCombo_;

			ui.baudCombo = grblBaudCombo_;

			ui.firmwareCombo = grblFirmwareCombo_;

			ui.assertDtrCheck = grblAssertDtrCheck_;

			ui.autoButton = grblAutoDetectButton_;

			ui.stopButton = grblStopDetectButton_;

			ui.statusLabel = grblDetectStatusLabel_;

			auto applyFirmwareToController = [this]() {

				const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");

				grbl_.setFirmwareProfile(fw == QStringLiteral("marlin") ? laserapp::GrblController::FirmwareProfile::Marlin

					: laserapp::GrblController::FirmwareProfile::GrblLike);

			};

			grblAutoDetector_ = new GrblAutoDetector(&grbl_, ui, applyFirmwareToController, this);

		}

		if (grbl_.onConnectionChanged) {

			grbl_.onConnectionChanged(grbl_.isConnected());

		}

	}
void MainWindow::updateMachineManagerConnectionStatus() {
		if (!machineManagerCompartment_) return;
		
		// Check if GRBL controller is connected (serial)
		bool connected = false;
		QString statusText = "Not Connected";
		
		if (auto *grbl = activeGrbl()) {
			connected = grbl->isConnected();
			if (connected) {
				statusText = "Connected";
			} else {
				statusText = "Disconnected";
			}
		}
		
		// Also check xTool WiFi connection (HTTP-based, stateless)
		if (!connected && xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty()) {
			connected = true;
			statusText = QStringLiteral("WiFi Connected");
		}
		
		machineManagerCompartment_->setConnectionStatus(statusText, connected);
	}
void MainWindow::updateMachineUi() {

		setWindowTitle(QString("AxisGlam - SVG Editor (%1)").arg(machineTypeDisplayName(machineType_)));

		if (grblSendDocButton_) {

			grblSendDocButton_->setText(QString("Send Current (%1)").arg(machineTypeDisplayName(machineType_)));

		}

		// Update Send button tooltip with current machine type
		if (runJobSendGrblAction_) {
			runJobSendGrblAction_->setToolTip(QString("Send\nSend job to %1\nKeyboard: Click dropdown for options").arg(machineTypeDisplayName(machineType_)));
		}

		if (preview_) {

			preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));

			preview_->fitToView();

		}

		// Baud defaults are commonly 115200 for GRBL, but keep list as-is.
		if (runJobStartFromCombo_) {
			const int idx = runJobStartFromCombo_->findData(int(lastGcodeSettings_.startFrom));
			if (idx >= 0) runJobStartFromCombo_->setCurrentIndex(idx);
		}
		if (runJobJobOriginCombo_) {
			const int idx = runJobJobOriginCombo_->findData(int(lastGcodeSettings_.jobOrigin));
			if (idx >= 0) runJobJobOriginCombo_->setCurrentIndex(idx);
			runJobJobOriginCombo_->setVisible(lastGcodeSettings_.startFrom != laserapp::StartFrom::AbsoluteCoords);
		}
		if (runJobDock_ && runJobDock_->isVisible()) {
			refreshRunJobDock(false);
		}
	}
void MainWindow::loadMachineType() {

		QSettings s("AxisGlam", "AxisGlam");

		machineLaserWatts_ = s.value("machine/laserWatts", machineLaserWatts_).toInt();

		controllerType_ = s.value("machine/controllerType", controllerType_).toString();

		machineSurfaceMode_ = machineSurfaceModeFromInt(s.value("machine/surfaceMode", machineSurfaceModeToInt(machineSurfaceMode_)).toInt());

		// Rotary settings.

		rotaryRollerDiameterMm_ = s.value("machine/rotaryRollerDiameterMm", rotaryRollerDiameterMm_).toDouble();

		rotaryObjectDiameterMm_ = s.value("machine/rotaryObjectDiameterMm", rotaryObjectDiameterMm_).toDouble();

		rotaryStepsPerRev_ = s.value("machine/rotaryStepsPerRev", rotaryStepsPerRev_).toDouble();

		rotaryIsChuck_ = s.value("machine/rotaryIsChuck", rotaryIsChuck_).toBool();

		rotaryMirrorOutput_ = s.value("machine/rotaryMirrorOutput", rotaryMirrorOutput_).toBool();

		rotaryAxis_ = std::clamp(s.value("machine/rotaryAxis", rotaryAxis_).toInt(), 0, 2);

		frameLaserOn_ = s.value("machine/frameLaserOn", frameLaserOn_).toBool();

		frameLaserPercent_ = s.value("machine/frameLaserPercent", frameLaserPercent_).toInt();

		frameLaserPercent_ = std::clamp(frameLaserPercent_, 0, 100);

		grblFrameSpeedMmPerMin_ = s.value("machine/grblFrameSpeedMmPerMin", grblFrameSpeedMmPerMin_).toDouble();

		grblFrameSpeedMmPerMin_ = std::clamp(grblFrameSpeedMmPerMin_, 100.0, 30000.0);

		grblFramePowerS_ = s.value("machine/grblFramePowerS", grblFramePowerS_).toInt();

		grblFramePowerS_ = std::clamp(grblFramePowerS_, 0, 1000);

		grblAutoHomeInAbsolute_ = s.value("machine/grblAutoHomeInAbsolute", grblAutoHomeInAbsolute_).toBool();

		grblAutoUnlockAfterHome_ = s.value("machine/grblAutoUnlockAfterHome", grblAutoUnlockAfterHome_).toBool();

		grblAutoUnlockInRelative_ = s.value("machine/grblAutoUnlockInRelative", grblAutoUnlockInRelative_).toBool();

		grblAirAssistM8_ = s.value("machine/grblAirAssistM8", grblAirAssistM8_).toBool();

		xtoolWifiHost_ = s.value("machine/xtoolWifiHost", xtoolWifiHost_).toString().trimmed();
		xtoolWifiHostConfigured_ = s.contains("machine/xtoolWifiHost") && !xtoolWifiHost_.isEmpty();

		xtoolWifiPort_ = s.value("machine/xtoolWifiPort", xtoolWifiPort_).toInt();

		xtoolWifiPort_ = std::clamp(xtoolWifiPort_, 1, 65535);

		qDebug() << "Loaded xTool Wi-Fi settings: host=" << xtoolWifiHost_ << "port=" << xtoolWifiPort_;

		xtoolWifiAutoHomeInAbsolute_ = s.value("machine/xtoolWifiAutoHomeInAbsolute", xtoolWifiAutoHomeInAbsolute_).toBool();

		xtoolWifiG92RemapAfterHome_ = s.value("machine/xtoolWifiG92RemapAfterHome", xtoolWifiG92RemapAfterHome_).toBool();

		xtoolWifiStartMode_ = s.value("machine/xtoolWifiStartMode", xtoolWifiStartMode_).toInt();

		// Migrate legacy single-string setting (xtoolwifi/host like "192.168.0.80:8080") if present.

		if (!s.contains("machine/xtoolWifiHost") && s.contains("xtoolwifi/host")) {

			const QString legacy = s.value("xtoolwifi/host").toString().trimmed();

			QString h = legacy;

			int p = xtoolWifiPort_;

			const int colonIdx = legacy.lastIndexOf(':');

			if (colonIdx > 0 && colonIdx + 1 < legacy.size()) {

				bool portOk = false;

				const int parsed = legacy.mid(colonIdx + 1).toInt(&portOk);

				if (portOk && parsed > 0 && parsed <= 65535) {

					h = legacy.left(colonIdx).trimmed();

					p = parsed;

				}

			}

			if (!h.isEmpty()) {

				xtoolWifiHost_ = h;

				xtoolWifiPort_ = p;
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

				s.setValue("machine/xtoolWifiHost", xtoolWifiHost_);

				s.setValue("machine/xtoolWifiPort", xtoolWifiPort_);

			}

		}

		if (!s.contains("machine/type")) {

			machineTypeWasLoaded_ = false;

			applyMachinePreset(laserapp::MachineType::GrblLaser);

			return;

		}

		machineTypeWasLoaded_ = true;

		applyMachinePreset(machineTypeFromString(s.value("machine/type").toString()));

		// Machine details are optional (older settings files won't have them).

		lastGcodeSettings_.canvasWidthMm = s.value("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm).toDouble();

		lastGcodeSettings_.canvasHeightMm = s.value("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm).toDouble();

		lastGcodeSettings_.beamWidthMm = s.value("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm).toDouble();

		lastGcodeSettings_.invertY = s.value("machine/invertY", lastGcodeSettings_.invertY).toBool();

		lastGcodeSettings_.kerfWidthMm = s.value("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm).toDouble();

		lastGcodeSettings_.kerfMode = laserapp::KerfMode(s.value("machine/kerfMode", int(lastGcodeSettings_.kerfMode)).toInt());

		lastGcodeSettings_.mmPerSvgUnit = s.value("machine/mmPerSvgUnit", lastGcodeSettings_.mmPerSvgUnit).toDouble();

		lastGcodeSettings_.feedRateMmPerMin = s.value("machine/defaultFeedRateMmPerMin", lastGcodeSettings_.feedRateMmPerMin).toDouble();

		lastGcodeSettings_.rapidRateMmPerMin = s.value("machine/rapidRateMmPerMin", lastGcodeSettings_.rapidRateMmPerMin).toDouble();

		lastGcodeSettings_.powerS = s.value("machine/defaultPowerS", lastGcodeSettings_.powerS).toInt();

		lastGcodeSettings_.useAbsolute = s.value("machine/useAbsoluteCoords", lastGcodeSettings_.useAbsolute).toBool();

		lastGcodeSettings_.startFrom = laserapp::StartFrom(s.value("machine/startFrom", int(lastGcodeSettings_.startFrom)).toInt());

		lastGcodeSettings_.jobOrigin = laserapp::JobOrigin(s.value("machine/jobOrigin", int(lastGcodeSettings_.jobOrigin)).toInt());

		lastGcodeSettings_.pathOptimizeMode = laserapp::PathOptimizeMode(s.value("machine/pathOptimizeMode", int(lastGcodeSettings_.pathOptimizeMode)).toInt());

		lastGcodeSettings_.pathOptimizeLookahead = s.value("machine/pathOptimizeLookahead", lastGcodeSettings_.pathOptimizeLookahead).toInt();

		lastGcodeSettings_.rasterScanStrategy = laserapp::RasterScanStrategy(s.value("machine/rasterScanStrategy", int(lastGcodeSettings_.rasterScanStrategy)).toInt());

		lastGcodeSettings_.rasterFastBlankTravel = s.value("machine/rasterFastBlankTravel", lastGcodeSettings_.rasterFastBlankTravel).toBool();

		lastGcodeSettings_.userOriginX = s.value("machine/userOriginX", lastGcodeSettings_.userOriginX).toDouble();

		lastGcodeSettings_.userOriginY = s.value("machine/userOriginY", lastGcodeSettings_.userOriginY).toDouble();

		// The G-code generator always uses G90 absolute mode. For CurrentPosition
		// it uses G90 + G92 X0 Y0 (absolute with shifted origin). So useAbsolute
		// must stay true for all startFrom modes, otherwise framing code switches
		// to G91 relative and loses the origin offset.
		if (s.contains("machine/startFrom")) {
			lastGcodeSettings_.useAbsolute = true;
		}

		// One-time migration: older versions defaulted to invertY=true, jobOrigin=Center/BottomLeft
		// which produced negative coordinates for laser machines. Reset to correct defaults.
		if (!s.contains("machine/coordDefaultsMigrated")) {
			if (machineType_ == laserapp::MachineType::GrblLaser || machineType_ == laserapp::MachineType::GrblBlade) {
				lastGcodeSettings_.invertY = false;
				lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;
				lastGcodeSettings_.startFrom = laserapp::StartFrom::CurrentPosition;
				lastGcodeSettings_.useAbsolute = true;
			}
			s.setValue("machine/coordDefaultsMigrated", true);
		}

		updateMachineUi();
	}

// ===== END OF FUNCTION =====
void MainWindow::connectRuidaController() {
		// If already connected, disconnect first
		if (ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected) {
			ruidaController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Ruida disconnected."), 3000);
			return;
		}

		// --- Build Ruida connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Ruida DSP Controller"));
		dlg.setMinimumWidth(380);
		auto *layout = new QVBoxLayout(&dlg);

		// Connection type
		auto *typeRow = new QHBoxLayout();
		typeRow->addWidget(new QLabel(QStringLiteral("Connection:"), &dlg));
		auto *typeCombo = new QComboBox(&dlg);
		typeCombo->addItem(QStringLiteral("Network (UDP)"), QStringLiteral("udp"));
		typeCombo->addItem(QStringLiteral("USB Serial (FTDI)"), QStringLiteral("serial"));
		typeRow->addWidget(typeCombo, 1);
		layout->addLayout(typeRow);

		// UDP settings (stacked page 0)
		auto *stack = new QStackedWidget(&dlg);

		auto *udpPage = new QWidget(&dlg);
		auto *udpLayout = new QFormLayout(udpPage);
		auto *ipEdit = new QLineEdit(udpPage);
		ipEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		ipEdit->setText(s.value(QStringLiteral("ruida/ip"), QStringLiteral("")).toString());
		auto *portSpin = new QSpinBox(udpPage);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("ruida/port"), 50200).toInt());
		udpLayout->addRow(QStringLiteral("IP Address:"), ipEdit);
		udpLayout->addRow(QStringLiteral("UDP Port:"), portSpin);
		stack->addWidget(udpPage);

		// Serial settings (stacked page 1)
		auto *serialPage = new QWidget(&dlg);
		auto *serialLayout = new QFormLayout(serialPage);
		auto *serialCombo = new QComboBox(serialPage);
		serialCombo->setEditable(true);
		// Create a temporary Ruida controller to enumerate ports
		{
			laserapp::RuidaController tmpCtrl;
			const QStringList ports = tmpCtrl.availablePorts();
			for (const auto &p : ports)
				serialCombo->addItem(p);
		}
		// Also add all serial ports as fallback
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
		for (const auto &info : QSerialPortInfo::availablePorts()) {
			if (serialCombo->findText(info.portName()) < 0)
				serialCombo->addItem(info.portName());
		}
#endif
		auto *baudCombo = new QComboBox(serialPage);
		baudCombo->addItems({QStringLiteral("9600"), QStringLiteral("115200")});
		serialLayout->addRow(QStringLiteral("Port:"), serialCombo);
		serialLayout->addRow(QStringLiteral("Baud:"), baudCombo);
		stack->addWidget(serialPage);

		layout->addWidget(stack);

		// Magic key option (advanced)
		auto *magicRow = new QHBoxLayout();
		auto *magicCheck = new QCheckBox(QStringLiteral("Custom magic key (for RDC634XG boards):"), &dlg);
		auto *magicSpin = new QSpinBox(&dlg);
		magicSpin->setRange(0, 255);
		magicSpin->setDisplayIntegerBase(16);
		magicSpin->setPrefix(QStringLiteral("0x"));
		magicSpin->setValue(0x88);
		magicSpin->setEnabled(false);
		connect(magicCheck, &QCheckBox::toggled, magicSpin, &QSpinBox::setEnabled);
		magicRow->addWidget(magicCheck);
		magicRow->addWidget(magicSpin);
		layout->addLayout(magicRow);

		// Switch stack pages
		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), stack, &QStackedWidget::setCurrentIndex);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Ruida controller ---
		if (!ruidaController_) {
			ruidaController_ = new laserapp::RuidaController(this);
			// Wire up status signals
			connect(ruidaController_, &laserapp::LaserController::statusUpdated, this, [this](const laserapp::ControllerStatus &st) {
				Q_UNUSED(st);
				// Status is stored in the controller, can be queried as needed
			});
			connect(ruidaController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				Q_UNUSED(z);
				statusBar()->showMessage(
					QStringLiteral("Ruida | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(ruidaController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
			connect(ruidaController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Ruida)"));
					statusBar()->showMessage(QStringLiteral("Ruida DSP connected."), 3000);
					// Read device info
					auto info = ruidaController_->readDeviceInfo();
					if (!info.model.isEmpty()) {
						statusBar()->showMessage(
							QStringLiteral("Ruida connected: %1 | Bed: %2×%3 mm")
								.arg(info.model)
								.arg(info.workAreaX_mm, 0, 'f', 0)
								.arg(info.workAreaY_mm, 0, 'f', 0), 5000);
					}
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Ruida disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Ruida: communication error / timeout."), 5000);
				}
			});
		}

		// Set magic key if custom
		if (magicCheck->isChecked()) {
			ruidaController_->setMagicKey(static_cast<uint8_t>(magicSpin->value()));
		}

		// Attempt connection
		QString err;
		bool ok = false;
		const QString connType = typeCombo->currentData().toString();
		if (connType == QStringLiteral("udp")) {
			const QString ip = ipEdit->text().trimmed();
			const quint16 port = static_cast<quint16>(portSpin->value());
			if (ip.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Ruida Connect"), QStringLiteral("Enter the IP address of your Ruida controller."));
				return;
			}
			ok = ruidaController_->connectTcp(ip, port, &err);
			if (ok) {
				s.setValue(QStringLiteral("ruida/ip"), ip);
				s.setValue(QStringLiteral("ruida/port"), port);
			}
		} else {
			const QString port = serialCombo->currentText().trimmed();
			const int baud = baudCombo->currentText().toInt();
			if (port.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Ruida Connect"), QStringLiteral("Select a serial port."));
				return;
			}
			ok = ruidaController_->connectSerial(port, baud, &err);
		}

		if (!ok) {
			QMessageBox::critical(this, QStringLiteral("Ruida Connect Failed"), err);
		}

	}


// ===== END OF FUNCTION =====
void MainWindow::selectMachineType(bool forceDialog) {

		QDialog dlg(this);

		dlg.setWindowTitle("Select Machine Type");

		auto *outer = new QVBoxLayout(&dlg);

		outer->setContentsMargins(10, 10, 10, 10);

		outer->setSpacing(10);



		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		auto *content = new QWidget(scroll);

		scroll->setWidget(content);

		outer->addWidget(scroll, 1);

		auto *layout = new QVBoxLayout(content);

		layout->setContentsMargins(0, 0, 0, 0);

		layout->setSpacing(10);



		auto *combo = new QComboBox(content);

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblLaser), machineTypeToString(laserapp::MachineType::GrblLaser));

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblSpindle), machineTypeToString(laserapp::MachineType::GrblSpindle));

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblBlade), machineTypeToString(laserapp::MachineType::GrblBlade));

		{

			const int idx = combo->findData(machineTypeToString(machineType_));

			if (idx >= 0) combo->setCurrentIndex(idx);

		}

		layout->addWidget(new QLabel("Machine type:", content));

		layout->addWidget(combo);



		// Controller type selector (communication backend from ControllerRegistry).

		auto *controllerCombo = new QComboBox(content);

		{

			const auto controllers = laserapp::ControllerRegistry::instance().availableControllers();

			for (const auto &info : controllers) {

				// All backends with real controller implementations

				const bool isImplemented = (info.id == QStringLiteral("grbl") || info.id == QStringLiteral("ruida") || info.id == QStringLiteral("smoothie") || info.id == QStringLiteral("galvo") || info.id == QStringLiteral("industrial") || info.id == QStringLiteral("k40") || info.id == QStringLiteral("moshi") || info.id == QStringLiteral("newly"));

				const QString label = isImplemented ? info.displayName

					: QString("%1 (coming soon)").arg(info.displayName);

				controllerCombo->addItem(label, info.id);

			}

			const int idx = controllerCombo->findData(controllerType_);

			if (idx >= 0) controllerCombo->setCurrentIndex(idx);

			else if (controllerCombo->count() > 0) controllerCombo->setCurrentIndex(0);

		}

		controllerCombo->setToolTip(

			QStringLiteral("Select the communication backend for your laser controller.\n"

				"GRBL: G-code streaming for GRBL/Marlin/Smoothie machines.\n"

				"Ruida DSP: For Ruida CO2 laser controllers.\n"

				"K40: For Lihuiyu M2/M3-Nano (K40) via USB HID.\n"

				"Moshiboard: For Moshiboard MS10105 CO2 controllers.\n"

				"NewlyDraw: For NewlyDraw / RayLaser CO2 controllers.\n"

				"Galvo/EZCAD: For fiber laser galvo systems.\n"

				"Smoothie: For Smoothieware/RepRapFirmware.\n"

				"Industrial: For Modbus TCP industrial controllers."));

		layout->addWidget(new QLabel("Controller type:", content));

		layout->addWidget(controllerCombo);

		layout->addWidget(new QLabel("Machine profile:", content));

		auto *profileRow = new QWidget(content);

		auto *profileRowLayout = new QHBoxLayout(profileRow);

		profileRowLayout->setContentsMargins(0, 0, 0, 0);

		profileRowLayout->setSpacing(6);

		auto *profileCombo = new QComboBox(profileRow);

		profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

		profileRowLayout->addWidget(profileCombo, 1);

		auto *newProfileBtn = new QPushButton(QStringLiteral("New…"), profileRow);

		newProfileBtn->setToolTip(QStringLiteral("Create a new machine profile (optionally based on the selected profile)"));

		profileRowLayout->addWidget(newProfileBtn);

		auto *editProfileBtn = new QPushButton(QStringLiteral("Edit…"), profileRow);

		editProfileBtn->setToolTip(QStringLiteral("Edit the selected machine profile"));

		profileRowLayout->addWidget(editProfileBtn);

		auto *deleteProfileBtn = new QPushButton(QStringLiteral("Delete"), profileRow);

		deleteProfileBtn->setToolTip(QStringLiteral("Delete the selected machine profile"));

		profileRowLayout->addWidget(deleteProfileBtn);

		layout->addWidget(profileRow);



		auto *detailsGroup = new QGroupBox("Machine Details", content);

		auto *form = new QFormLayout(detailsGroup);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *canvasW = new QDoubleSpinBox(content);

		canvasW->setDecimals(1);

		canvasW->setRange(10.0, 100000.0);

		canvasW->setSuffix(" mm");

		canvasW->setValue(lastGcodeSettings_.canvasWidthMm);

		form->addRow("Canvas width", canvasW);



		auto *canvasH = new QDoubleSpinBox(content);

		canvasH->setDecimals(1);

		canvasH->setRange(10.0, 100000.0);

		canvasH->setSuffix(" mm");

		canvasH->setValue(lastGcodeSettings_.canvasHeightMm);

		form->addRow("Canvas height", canvasH);



		auto *beamW = new QDoubleSpinBox(content);

		beamW->setDecimals(3);

		beamW->setRange(0.001, 50.0);

		beamW->setSuffix(" mm");

		beamW->setValue(lastGcodeSettings_.beamWidthMm);

		form->addRow("Beam width", beamW);



		auto *kerfW = new QDoubleSpinBox(content);

		kerfW->setDecimals(3);

		kerfW->setRange(0.0, 50.0);

		kerfW->setSuffix(" mm");

		kerfW->setValue(lastGcodeSettings_.kerfWidthMm);

		form->addRow("Kerf width", kerfW);



		auto *kerfMode = new QComboBox(content);

		kerfMode->addItems({"On path", "Inside", "Outside"});

		kerfMode->setCurrentIndex(int(lastGcodeSettings_.kerfMode));

		form->addRow("Kerf mode", kerfMode);



		auto *mmPerUnit = new QDoubleSpinBox(content);

		mmPerUnit->setDecimals(6);

		mmPerUnit->setRange(0.000001, 10000.0);

		mmPerUnit->setValue(lastGcodeSettings_.mmPerSvgUnit);

		form->addRow("mm per SVG unit", mmPerUnit);



		auto *invertY = new QCheckBox("Invert Y (SVG down → machine up)", content);

		invertY->setChecked(lastGcodeSettings_.invertY);

		form->addRow(QString(), invertY);



		auto *defaultFeed = new QDoubleSpinBox(content);

		defaultFeed->setDecimals(1);

		defaultFeed->setRange(1.0, 50000.0);

		defaultFeed->setValue(lastGcodeSettings_.feedRateMmPerMin);

		form->addRow("Default layer feed (mm/min)", defaultFeed);



		auto *rapid = new QDoubleSpinBox(content);

		rapid->setDecimals(1);

		rapid->setRange(1.0, 50000.0);

		rapid->setValue(lastGcodeSettings_.rapidRateMmPerMin);

		form->addRow("Rapid (mm/min)", rapid);



		auto *defaultPower = new QSpinBox(content);

		defaultPower->setRange(0, 100000);

		defaultPower->setValue(lastGcodeSettings_.powerS);

		const QString powerLabel = (machineType_ == laserapp::MachineType::GrblLaser)

			? QStringLiteral("Default layer power S")

			: (machineType_ == laserapp::MachineType::GrblSpindle

				? QStringLiteral("Default layer spindle speed S")

				: QStringLiteral("Default layer blade pressure S (optional)"));

		defaultPower->setEnabled(machineType_ != laserapp::MachineType::GrblBlade);

		form->addRow(powerLabel, defaultPower);



		// Job Origin / Start From settings (replaces old Coordinate mode)

		form->addRow(new QLabel("<b>Job Origin / Start Position</b>", content), new QWidget(content));



		auto *startFrom = new QComboBox(content);

		startFrom->addItem("Absolute Coords", int(laserapp::StartFrom::AbsoluteCoords));

		startFrom->addItem("Current Position", int(laserapp::StartFrom::CurrentPosition));

		startFrom->addItem("User Origin", int(laserapp::StartFrom::UserOrigin));

		startFrom->setCurrentIndex(startFrom->findData(int(lastGcodeSettings_.startFrom)));

		if (startFrom->currentIndex() < 0) startFrom->setCurrentIndex(0);

		startFrom->setToolTip("Absolute: use machine coordinates.\nCurrent Position: laser head position is job origin (uses G92).\nUser Origin: custom origin point.");

		form->addRow("Start From", startFrom);



		auto *jobOrigin = new QComboBox(content);

		jobOrigin->addItem("Top-Left", int(laserapp::JobOrigin::TopLeft));

		jobOrigin->addItem("Top-Center", int(laserapp::JobOrigin::Top));

		jobOrigin->addItem("Top-Right", int(laserapp::JobOrigin::TopRight));

		jobOrigin->addItem("Center-Left", int(laserapp::JobOrigin::Left));

		jobOrigin->addItem("Center", int(laserapp::JobOrigin::Center));

		jobOrigin->addItem("Center-Right", int(laserapp::JobOrigin::Right));

		jobOrigin->addItem("Bottom-Left", int(laserapp::JobOrigin::BottomLeft));

		jobOrigin->addItem("Bottom-Center", int(laserapp::JobOrigin::Bottom));

		jobOrigin->addItem("Bottom-Right", int(laserapp::JobOrigin::BottomRight));

		jobOrigin->setCurrentIndex(jobOrigin->findData(int(lastGcodeSettings_.jobOrigin)));

		if (jobOrigin->currentIndex() < 0) jobOrigin->setCurrentIndex(4); // Center default

		jobOrigin->setToolTip("Which corner/center of the job bounds aligns to the start position.");

		form->addRow("Job Origin", jobOrigin);



		auto *userOriginX = new QDoubleSpinBox(content);

		userOriginX->setDecimals(3);

		userOriginX->setRange(-10000.0, 10000.0);

		userOriginX->setValue(lastGcodeSettings_.userOriginX);

		userOriginX->setSuffix(" mm");

		auto *userOriginY = new QDoubleSpinBox(content);

		userOriginY->setDecimals(3);

		userOriginY->setRange(-10000.0, 10000.0);

		userOriginY->setValue(lastGcodeSettings_.userOriginY);

		userOriginY->setSuffix(" mm");

		auto *userOriginLayout = new QHBoxLayout();

		userOriginLayout->addWidget(new QLabel("X:", content));

		userOriginLayout->addWidget(userOriginX);

		userOriginLayout->addWidget(new QLabel("Y:", content));

		userOriginLayout->addWidget(userOriginY);

		userOriginLayout->addStretch(1);

		auto *userOriginLabel = new QLabel("User Origin", content);

		form->addRow(userOriginLabel, userOriginLayout);



		auto updateJobOriginVisibility = [&]() {

			bool showUserOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) == laserapp::StartFrom::UserOrigin);

			userOriginLabel->setVisible(showUserOrigin);

			userOriginX->setVisible(showUserOrigin);

			userOriginY->setVisible(showUserOrigin);

			bool showJobOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) != laserapp::StartFrom::AbsoluteCoords);

			jobOrigin->setEnabled(showJobOrigin);

		};

		QObject::connect(startFrom, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateJobOriginVisibility(); });

		updateJobOriginVisibility();



		auto *grblAutoHomeAbs = new QCheckBox("Auto home ($H) before sending Absolute Coords jobs", content);

		grblAutoHomeAbs->setChecked(grblAutoHomeInAbsolute_);

		grblAutoHomeAbs->setToolTip(

			"When enabled and Start From is 'Absolute Coords', AxisGlam will send $H before starting a job over a serial GRBL connection.\n"

			"Note: this requires homing to be enabled/configured on the controller.");

		form->addRow(QString(), grblAutoHomeAbs);



		auto *grblAutoUnlockAfterHome = new QCheckBox("After auto-home, send unlock ($X)", content);

		grblAutoUnlockAfterHome->setChecked(grblAutoUnlockAfterHome_);

		grblAutoUnlockAfterHome->setToolTip(

			"When enabled, AxisGlam will send $X immediately after $H when starting a serial job.\n"

			"Useful if your controller sometimes remains in an alarm/locked state after homing.");

		form->addRow(QString(), grblAutoUnlockAfterHome);



		auto *grblAutoUnlockRel = new QCheckBox("Before Current Position jobs, send unlock ($X)", content);

		grblAutoUnlockRel->setChecked(grblAutoUnlockInRelative_);

		grblAutoUnlockRel->setToolTip(

			"When enabled and Start From is 'Current Position', AxisGlam will send $X before starting the job (serial GRBL).\n"

			"This can clear an ALARM/locked state without homing.");

		form->addRow(QString(), grblAutoUnlockRel);



		auto *grblAirAssist = new QCheckBox("Air assist (M8/M9) during serial jobs", content);

		grblAirAssist->setChecked(grblAirAssistM8_);

		grblAirAssist->setToolTip(

			"When enabled, AxisGlam will emit M8 at the start of queued serial GRBL jobs and M9 at the end.\n"

			"Use this for air-assist / fan / coolant outputs wired to GRBL's coolant pins.");

		form->addRow(QString(), grblAirAssist);



		auto updateGrblAutoOptionsEnabled = [&]() {

			const bool on = grblAutoHomeAbs->isChecked();

			grblAutoUnlockAfterHome->setEnabled(on);

		};

		QObject::connect(grblAutoHomeAbs, &QCheckBox::toggled, &dlg, [&](bool) { updateGrblAutoOptionsEnabled(); });

		updateGrblAutoOptionsEnabled();



		auto *laserWatts = new QSpinBox(content);

		laserWatts->setRange(1, 200);

		laserWatts->setSuffix(" W");

		laserWatts->setValue(machineLaserWatts_);

		form->addRow("Laser power", laserWatts);



		auto applyProfileToWidgets = [&](const ProfilesManager::MachineProfile &mp) {

			if (mp.workspaceWidthMm > 0.0) canvasW->setValue(mp.workspaceWidthMm);

			if (mp.workspaceHeightMm > 0.0) canvasH->setValue(mp.workspaceHeightMm);

			const auto ex = mp.extras;

			if (ex.contains(QStringLiteral("beamWidthMm"))) {

				const double bw = ex.value(QStringLiteral("beamWidthMm")).toDouble(0.0);

				if (bw > 0.0) beamW->setValue(bw);

			}

			if (ex.contains(QStringLiteral("invertY"))) {

				invertY->setChecked(ex.value(QStringLiteral("invertY")).toBool(invertY->isChecked()));

			}

			if (ex.contains(QStringLiteral("defaultPowerS"))) {

				const int s = ex.value(QStringLiteral("defaultPowerS")).toInt(defaultPower->value());

				defaultPower->setValue(std::max(0, s));

			}

			if (ex.contains(QStringLiteral("defaultFeedMmPerMin"))) {

				const double v = ex.value(QStringLiteral("defaultFeedMmPerMin")).toDouble(defaultFeed->value());

				defaultFeed->setValue(std::max(1.0, v));

			}

			if (ex.contains(QStringLiteral("rapidMmPerMin"))) {

				const double v = ex.value(QStringLiteral("rapidMmPerMin")).toDouble(rapid->value());

				rapid->setValue(std::max(1.0, v));

			}

			if (ex.contains(QStringLiteral("laserWatts"))) {

				const int w = ex.value(QStringLiteral("laserWatts")).toInt(laserWatts->value());

				laserWatts->setValue(std::clamp(w, 1, 200));

			}

			if (ex.contains(QStringLiteral("useAbsolute"))) {

				const bool abs = ex.value(QStringLiteral("useAbsolute")).toBool(true);

				// Map old useAbsolute to new startFrom setting

				const auto newStartFrom = abs ? laserapp::StartFrom::AbsoluteCoords : laserapp::StartFrom::CurrentPosition;

				const int idx = startFrom->findData(int(newStartFrom));

				if (idx >= 0) startFrom->setCurrentIndex(idx);

			}

		};



		auto rebuildProfileCombo = [&]() {

			const QString keep = profileCombo->currentData().toString();

			QSignalBlocker b(profileCombo);

			profileCombo->clear();

			QVector<ProfilesManager::MachineProfile> profiles = ProfilesManager::instance().machines();

			std::sort(profiles.begin(), profiles.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			for (const auto &p : profiles) {

				if (p.name.trimmed().isEmpty()) continue;

				profileCombo->addItem(p.name, p.name);

			}

			int idx = keep.isEmpty() ? -1 : profileCombo->findData(keep);

			if (idx < 0) {

				const QString active = ProfilesManager::instance().activeMachineName();

				idx = active.isEmpty() ? -1 : profileCombo->findData(active);

			}

			if (idx < 0 && profileCombo->count() > 0) idx = 0;

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

		};



		auto isBuiltinMachineName = [&](const QString &name) {

			const QString n = name.trimmed();

			return n == QStringLiteral("Generic GRBL Diode")

				|| n == QStringLiteral("xTool D1 / D1 Pro (430×400)");

		};



		QObject::connect(newProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString baseName = profileCombo->currentData().toString().trimmed();

			auto mp = ProfilesManager::instance().machineByName(baseName);

			if (mp.name.trimmed().isEmpty()) {

				mp = ProfilesManager::MachineProfile{};

			}

			mp.name = baseName.isEmpty() ? QStringLiteral("New Machine") : (QStringLiteral("Copy of ") + baseName);

			if (!editMachineProfileDialog(&dlg, mp)) {

				return;

			}

			const QString newName = mp.name.trimmed();

			if (newName.isEmpty()) {

				QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Machine profile name cannot be empty."));

				return;

			}



			const bool exists = (profileCombo->findData(newName) >= 0);

			if (exists) {

				const auto res = QMessageBox::question(

					&dlg,

					QStringLiteral("New Machine"),

					QStringLiteral("A machine profile named '%1' already exists. Overwrite it?").arg(newName),

					QMessageBox::Yes | QMessageBox::No,

					QMessageBox::No);

				if (res != QMessageBox::Yes) {

					return;

				}

				if (!ProfilesManager::instance().updateMachine(newName, mp)) {

					QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Failed to overwrite machine profile."));

					return;

				}

			} else {

				if (!ProfilesManager::instance().addMachine(mp)) {

					QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Failed to create machine profile (name may be invalid)."));

					return;

				}

			}



			ProfilesManager::instance().setActiveMachine(newName);

			rebuildProfileCombo();

			const int idx = profileCombo->findData(newName);

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

			applyProfileToWidgets(mp);

		});



		QObject::connect(editProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString oldName = profileCombo->currentData().toString().trimmed();

			if (oldName.isEmpty()) return;

			auto mp = ProfilesManager::instance().machineByName(oldName);

			if (mp.name.trimmed().isEmpty()) return;

			if (!editMachineProfileDialog(&dlg, mp)) {

				return;

			}

			if (!ProfilesManager::instance().updateMachine(oldName, mp)) {

				QMessageBox::warning(&dlg, QStringLiteral("Edit Machine"), QStringLiteral("Failed to update machine profile (name may already exist or be invalid)."));

				return;

			}

			ProfilesManager::instance().setActiveMachine(mp.name);

			rebuildProfileCombo();

			const int idx = profileCombo->findData(mp.name);

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

			applyProfileToWidgets(mp);

		});



		QObject::connect(deleteProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString name = profileCombo->currentData().toString().trimmed();

			if (name.isEmpty()) return;

			if (isBuiltinMachineName(name)) {

				QMessageBox::information(

					&dlg,

					QStringLiteral("Delete Machine"),

					QStringLiteral("'%1' is a built-in machine profile and cannot be deleted.").arg(name));

				return;

			}

			const auto res = QMessageBox::question(

				&dlg,

				QStringLiteral("Delete Machine"),

				QStringLiteral("Delete machine profile '%1'? This cannot be undone.").arg(name),

				QMessageBox::Yes | QMessageBox::No,

				QMessageBox::No);

			if (res != QMessageBox::Yes) {

				return;

			}

			if (!ProfilesManager::instance().removeMachine(name)) {

				QMessageBox::warning(&dlg, QStringLiteral("Delete Machine"), QStringLiteral("Failed to delete machine profile."));

				return;

			}

			rebuildProfileCombo();

			const QString active = ProfilesManager::instance().activeMachineName();

			const auto mp = ProfilesManager::instance().machineByName(active);

			if (!mp.name.trimmed().isEmpty()) {

				applyProfileToWidgets(mp);

			}

		});



		QObject::connect(profileCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {

			const QString name = profileCombo->currentData().toString();

			const auto mp = ProfilesManager::instance().machineByName(name);

			if (!mp.name.trimmed().isEmpty()) {

				applyProfileToWidgets(mp);

			}

		});



		auto *surfaceMode = new QComboBox(content);

		surfaceMode->addItem("Flat surface", machineSurfaceModeToInt(MachineSurfaceMode::Flat));

		surfaceMode->addItem("With extension", machineSurfaceModeToInt(MachineSurfaceMode::Extension));

		surfaceMode->addItem("Rotary", machineSurfaceModeToInt(MachineSurfaceMode::Rotary));

		{

			const int idx2 = surfaceMode->findData(machineSurfaceModeToInt(machineSurfaceMode_));

			if (idx2 >= 0) surfaceMode->setCurrentIndex(idx2);

		}

		form->addRow("Surface mode", surfaceMode);



		// Rotary configuration group (visible when surface mode is Rotary).

		auto *rotaryGroup = new QGroupBox("Rotary Axis Settings", content);

		auto *rotaryForm = new QFormLayout(rotaryGroup);

		rotaryForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *rotaryType = new QComboBox(content);

		rotaryType->addItem("Roller (object rests on rollers)", 0);

		rotaryType->addItem("Chuck (object clamped to spindle)", 1);

		rotaryType->setCurrentIndex(rotaryIsChuck_ ? 1 : 0);

		rotaryType->setToolTip(

			"Roller: The rotary uses driven rollers that spin the object by friction.\n"

			"Chuck: The object is clamped directly to a rotating chuck/spindle.");

		rotaryForm->addRow("Rotary type", rotaryType);



		auto *rotaryAxis = new QComboBox(content);

		rotaryAxis->addItem("A-axis", 0);

		rotaryAxis->addItem("Y-axis (most common)", 1);

		rotaryAxis->addItem("B-axis", 2);

		rotaryAxis->setCurrentIndex(std::clamp(rotaryAxis_, 0, 2));

		rotaryAxis->setToolTip(

			"The axis that the rotary attachment replaces.\n"

			"Most rotary attachments replace the Y-axis.");

		rotaryForm->addRow("Rotary axis", rotaryAxis);



		auto *rotaryRollerDia = new QDoubleSpinBox(content);

		rotaryRollerDia->setRange(1.0, 500.0);

		rotaryRollerDia->setDecimals(2);

		rotaryRollerDia->setSuffix(" mm");

		rotaryRollerDia->setValue(rotaryRollerDiameterMm_);

		rotaryRollerDia->setToolTip(

			"The diameter of the drive roller(s) in your rotary attachment.\n"

			"This is typically printed on the rotary or in its specifications.");

		rotaryForm->addRow("Roller diameter", rotaryRollerDia);



		auto *rotaryObjDia = new QDoubleSpinBox(content);

		rotaryObjDia->setRange(1.0, 1000.0);

		rotaryObjDia->setDecimals(2);

		rotaryObjDia->setSuffix(" mm");

		rotaryObjDia->setValue(rotaryObjectDiameterMm_);

		rotaryObjDia->setToolTip(

			"The diameter of the cylindrical object you're engraving.\n"

			"This is used to calculate the correct Y-axis scaling for the rotary.");

		rotaryForm->addRow("Object diameter", rotaryObjDia);



		auto *rotarySteps = new QDoubleSpinBox(content);

		rotarySteps->setRange(1.0, 100000.0);

		rotarySteps->setDecimals(2);

		rotarySteps->setValue(rotaryStepsPerRev_);

		rotarySteps->setToolTip(

			"Steps per full revolution of the rotary axis.\n"

			"This depends on your motor and driver settings (e.g., 200 steps × 16 microsteps = 3200).");

		rotaryForm->addRow("Steps per revolution", rotarySteps);



		auto *rotaryMirror = new QCheckBox("Mirror Y output", content);

		rotaryMirror->setChecked(rotaryMirrorOutput_);

		rotaryMirror->setToolTip(

			"Mirror the rotary axis output if the image appears reversed.\n"

			"Try toggling this if your engraving is backwards.");

		rotaryForm->addRow(QString(), rotaryMirror);



		auto updateRotaryEnabled = [&]() {

			const bool isRotary = machineSurfaceModeFromInt(surfaceMode->currentData().toInt()) == MachineSurfaceMode::Rotary;

			rotaryGroup->setEnabled(isRotary);

			rotaryGroup->setVisible(isRotary);

			// Roller diameter is only relevant for roller-type rotary.

			const bool isRoller = rotaryType->currentData().toInt() == 0;

			rotaryRollerDia->setEnabled(isRoller);

		};

		QObject::connect(surfaceMode, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateRotaryEnabled(); });

		QObject::connect(rotaryType, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateRotaryEnabled(); });

		updateRotaryEnabled();



		auto *frameGroup = new QGroupBox("Framing", content);

		auto *frameForm = new QFormLayout(frameGroup);

		frameForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *frameLaserOn = new QCheckBox("Turn laser on while framing", content);

		frameLaserOn->setChecked(frameLaserOn_);

		frameLaserOn->setToolTip(

			"When enabled, the xTool Wi‑Fi Frame action will trace the rectangle with the laser ON at a low power.\n"

			"Use with caution and only with proper eye protection.");

		frameForm->addRow(QString(), frameLaserOn);



		auto *frameLaserPct = new QSpinBox(content);

		frameLaserPct->setRange(0, 100);

		frameLaserPct->setSuffix(" %");

		frameLaserPct->setValue(std::clamp(frameLaserPercent_, 0, 100));

		frameLaserPct->setToolTip(

			"Laser power percentage for framing.\n"

			"This is scaled against the machine's Default power S.");

		frameForm->addRow("Frame laser power", frameLaserPct);



		auto updateFrameEnabled = [&]() {

			frameLaserPct->setEnabled(frameLaserOn->isChecked());

		};

		QObject::connect(frameLaserOn, &QCheckBox::toggled, &dlg, [&](bool) { updateFrameEnabled(); });

		updateFrameEnabled();



		auto *wifiGroup = new QGroupBox("xTool Wi‑Fi", content);

		auto *wifiForm = new QFormLayout(wifiGroup);

		wifiForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *wifiHost = new QLineEdit(content);

		wifiHost->setText(xtoolWifiHost_);

		wifiHost->setPlaceholderText(QStringLiteral("192.168.0.80"));

		wifiForm->addRow("Host", wifiHost);



		auto *wifiPort = new QSpinBox(content);

		wifiPort->setRange(1, 65535);

		wifiPort->setValue(std::clamp(xtoolWifiPort_, 1, 65535));

		wifiForm->addRow("Port", wifiPort);



		auto *wifiAutoHomeAbs = new QCheckBox("Auto home ($H) before Frame/Start in Absolute mode (G90)", content);

		wifiAutoHomeAbs->setChecked(xtoolWifiAutoHomeInAbsolute_);

		wifiAutoHomeAbs->setToolTip(

			"When enabled and Coordinate mode is Absolute (G90), LaserApp will send $H before xTool Wi‑Fi framing and before starting a Wi‑Fi job.\n"

			"This requires homing to be enabled/configured on the machine.");

		wifiForm->addRow(QString(), wifiAutoHomeAbs);



		auto *wifiG92Remap = new QCheckBox("After auto-home, remap work coords for max-corner homing (G92 X=W Y=H)", content);

		wifiG92Remap->setChecked(xtoolWifiG92RemapAfterHome_);

		wifiG92Remap->setToolTip(

			"Some machines home at the maximum X/Y corner (top-right), which makes the reachable work area negative X/Y from machine zero.\n"

			"Enable this to remap the current (homed) position to (canvasW, canvasH) so program coords (0..W, 0..H) land within the reachable area.\n"

			"If enabling this causes an immediate stop after homing, turn it off (your machine likely homes at the minimum corner).");

		wifiForm->addRow(QString(), wifiG92Remap);



		auto *wifiStartMode = new QComboBox(content);

		wifiStartMode->addItem(QStringLiteral("Stream over Wi-Fi (auto-start)"), 0);

		wifiStartMode->addItem(QStringLiteral("Upload only (press Start on machine)"), 1);

		wifiStartMode->setCurrentIndex(wifiStartMode->findData(xtoolWifiStartMode_));

		wifiStartMode->setToolTip(

			"Stream: sends G-code over /cmd and starts immediately.\n"

			"Upload only: transfers /tmp.gcode and waits for you to press Start on the machine.");

		wifiForm->addRow(QStringLiteral("Wi-Fi start mode"), wifiStartMode);



		auto updateLaserFieldsEnabled = [&]() {

			const laserapp::MachineType t = machineTypeFromString(combo->currentData().toString());

			laserWatts->setEnabled(t == laserapp::MachineType::GrblLaser);

			surfaceMode->setEnabled(t == laserapp::MachineType::GrblLaser);

			updateRotaryEnabled();

		};

		QObject::connect(combo, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateLaserFieldsEnabled(); });

		updateLaserFieldsEnabled();



		layout->addWidget(detailsGroup);

		layout->addWidget(rotaryGroup);

		layout->addWidget(frameGroup);

		layout->addWidget(wifiGroup);

		applyCompactValueInputs(content);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		if (!forceDialog) {

			if (dlg.exec() != QDialog::Accepted) {

				return;

			}

		} else {

			if (dlg.exec() != QDialog::Accepted) {

				return;

			}

		}



		// Persist selected machine profile and use it as a source of defaults.

		{

			const QString name = profileCombo->currentData().toString();

			if (!name.trimmed().isEmpty()) {

				ProfilesManager::instance().setActiveMachine(name);

			}

		}

		const laserapp::MachineType selected = machineTypeFromString(combo->currentData().toString());

		applyMachinePreset(selected);

		// Save selected controller type.

		controllerType_ = controllerCombo->currentData().toString();

		if (selected == laserapp::MachineType::GrblLaser) {

			machineLaserWatts_ = laserWatts->value();

			machineSurfaceMode_ = machineSurfaceModeFromInt(surfaceMode->currentData().toInt());

			// Rotary settings.

			rotaryIsChuck_ = rotaryType->currentData().toInt() == 1;

			rotaryAxis_ = std::clamp(rotaryAxis->currentData().toInt(), 0, 2);

			rotaryRollerDiameterMm_ = std::max(1.0, rotaryRollerDia->value());

			rotaryObjectDiameterMm_ = std::max(1.0, rotaryObjDia->value());

			rotaryStepsPerRev_ = std::max(1.0, rotarySteps->value());

			rotaryMirrorOutput_ = rotaryMirror->isChecked();

		}

		lastGcodeSettings_.canvasWidthMm = std::max(10.0, canvasW->value());

		lastGcodeSettings_.canvasHeightMm = std::max(10.0, canvasH->value());

		lastGcodeSettings_.beamWidthMm = std::max(0.001, beamW->value());

		lastGcodeSettings_.kerfWidthMm = std::max(0.0, kerfW->value());

		lastGcodeSettings_.kerfMode = laserapp::KerfMode(kerfMode->currentIndex());

		if (preview_) {

			preview_->setKerfSettings(lastGcodeSettings_.kerfWidthMm, int(lastGcodeSettings_.kerfMode));

		}

		lastGcodeSettings_.mmPerSvgUnit = std::max(0.000001, mmPerUnit->value());

		lastGcodeSettings_.invertY = invertY->isChecked();

		lastGcodeSettings_.feedRateMmPerMin = std::max(1.0, defaultFeed->value());

		lastGcodeSettings_.rapidRateMmPerMin = std::max(1.0, rapid->value());

		lastGcodeSettings_.powerS = std::max(0, defaultPower->value());

		lastGcodeSettings_.startFrom = laserapp::StartFrom(startFrom->currentData().toInt());

		lastGcodeSettings_.jobOrigin = laserapp::JobOrigin(jobOrigin->currentData().toInt());

		lastGcodeSettings_.userOriginX = userOriginX->value();

		lastGcodeSettings_.userOriginY = userOriginY->value();

		// G-code generator always uses G90 absolute; CurrentPosition uses G90+G92.
		lastGcodeSettings_.useAbsolute = true;

		frameLaserOn_ = frameLaserOn->isChecked();

		frameLaserPercent_ = std::clamp(frameLaserPct->value(), 0, 100);

		grblAutoHomeInAbsolute_ = grblAutoHomeAbs->isChecked();

		grblAutoUnlockAfterHome_ = grblAutoUnlockAfterHome->isChecked();

		grblAutoUnlockInRelative_ = grblAutoUnlockRel->isChecked();

		grblAirAssistM8_ = grblAirAssist->isChecked();

		xtoolWifiHost_ = wifiHost->text().trimmed();
		xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

		xtoolWifiPort_ = std::clamp(wifiPort->value(), 1, 65535);

		xtoolWifiAutoHomeInAbsolute_ = wifiAutoHomeAbs->isChecked();

		xtoolWifiG92RemapAfterHome_ = wifiG92Remap->isChecked();

		xtoolWifiStartMode_ = wifiStartMode->currentData().toInt();

		saveMachineType();

		syncMaterialsUiFromProfiles();

		const auto ctrlInfo = laserapp::ControllerRegistry::instance().infoFor(controllerType_);

		const QString ctrlName = ctrlInfo.displayName.isEmpty() ? controllerType_ : ctrlInfo.displayName;

		statusBar()->showMessage(QString("Machine: %1, Controller: %2").arg(machineTypeDisplayName(machineType_), ctrlName), 3000);

	}


// ===== END OF FUNCTION =====
void MainWindow::processJob(bool pauseAtEnd) {

		lastGcodeSettings_.machineType = machineType_;

		const bool usingExternalGcode = !externalProcessGcode_.isEmpty();

		QString warnings;

		QString gcode;

		laserapp::SvgDocument exportDoc;

		bool hasExportDoc = false;

		laserapp::GcodeSettings exportSettings = lastGcodeSettings_;

		if (usingExternalGcode) {

			gcode = externalProcessGcode_;

			warnings = externalProcessWarnings_;

			externalProcessGcode_.clear();

			externalProcessWarnings_.clear();

		} else {

			if (!structuredDoc_.has_value()) {

				statusBar()->showMessage("Process requires structured edit (simple SVG).", 2500);

				return;

			}

			// Skip G-code settings prompt and go directly to Process Job dialog

			// if (!promptGcodeSettings(lastGcodeSettings_)) {

			// 	return;

			// }

			// Sync rotary settings before G-code generation.

			lastGcodeSettings_.rotaryEnabled = (machineSurfaceMode_ == MachineSurfaceMode::Rotary);

			lastGcodeSettings_.rotaryObjectDiameterMm = rotaryObjectDiameterMm_;

			lastGcodeSettings_.rotaryRollerDiameterMm = rotaryRollerDiameterMm_;

			lastGcodeSettings_.rotaryIsChuck = rotaryIsChuck_;

			lastGcodeSettings_.rotaryMirrorOutput = rotaryMirrorOutput_;

			lastGcodeSettings_.rotaryAxis = rotaryAxis_;

			// Sync cylinder correction settings
			lastGcodeSettings_.cylinderCorrectionEnabled = cylinderCorrectionEnabled_;
			lastGcodeSettings_.cylinderDiameterMm = cylinderCorrectionDiameterMm_;
			lastGcodeSettings_.cylinderCorrectionXAxis = cylinderCorrectionXAxis_;

			exportSettings = lastGcodeSettings_;

			int serialUsed = 0;

			exportDoc = buildExportDocWithVariableText(&serialUsed);

			hasExportDoc = true;

			qDebug() << "[processJob] startFrom=" << int(exportSettings.startFrom)
				<< "useAbsolute=" << exportSettings.useAbsolute
				<< "jobOrigin=" << int(exportSettings.jobOrigin);

			laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, exportSettings);

			gcode = res.gcode;

			warnings = res.warnings;

			if (gcode.isEmpty()) {

				QMessageBox::information(this, "Process", "No G-code was generated (no shapes?).");

				return;

			}

		}



		const int wattsForEstimate = (machineType_ == laserapp::MachineType::GrblLaser) ? machineLaserWatts_ : 0;

		QString gcodeActive = gcode;

		QString warningsActive = warnings;

		QString gcodeBase = gcode;

		QString warningsBase = warnings;

		double previewCanvasWidthMm = lastGcodeSettings_.canvasWidthMm;

		double previewCanvasHeightMm = lastGcodeSettings_.canvasHeightMm;

		bool previewInvertY = lastGcodeSettings_.invertY;

		auto isHugeGcode = [](const QString &code) {

			const int charCount = code.size();

			const int lineCount = code.count('\n') + 1;

			return (charCount > 2000000) || (lineCount > 200000);

		};

		bool hugeGcode = isHugeGcode(gcodeActive);



		// Save machine control dock visibility state and embed in dialog

		const QByteArray dockStateBefore = saveState();

		struct DockEmbedState {

			QDockWidget *dock = nullptr;

			QDockWidget::DockWidgetFeatures features = QDockWidget::NoDockWidgetFeatures;

			bool wasVisible = false;

			bool wasFloating = false;

		};

		struct RunJobCompactState {

			bool valid = false;

			bool setupVisible = false;

			bool estimateVisible = false;

			bool boundsVisible = false;

			bool detailsVisible = false;

			bool issuesVisible = false;

			bool advancedVisible = false;

			bool advancedToggleChecked = false;

			bool updateVisible = false;

			bool processVisible = false;

			bool sendVisible = false;

			bool summaryWordWrap = true;

			int summaryMaxHeight = -1;

			QMargins margins;

			int spacing = -1;

		};

		auto embedDock = [&](QDockWidget *dock, QWidget *newParent) -> DockEmbedState {

			DockEmbedState state;

			if (!dock) return state;

			state.dock = dock;

			state.features = dock->features();

			state.wasVisible = dock->isVisible();

			state.wasFloating = dock->isFloating();

			removeDockWidget(dock);

			dock->setParent(newParent);

			dock->setFloating(false);

			dock->setFeatures(QDockWidget::NoDockWidgetFeatures);

			dock->setVisible(true);

			return state;

		};

		QVector<DockEmbedState> embeddedDocks;

		RunJobCompactState runJobCompactState;

		const bool grblConnectionWasVisible = grblConnectionDock_ ? grblConnectionDock_->isVisible() : false;

		if (grblConnectionDock_) grblConnectionDock_->setVisible(false);



		QDialog dlg(this);

		dlg.setWindowTitle("Process Job");

		dlg.setObjectName(QStringLiteral("processJobDialog"));

		dlg.setWindowFlags(dlg.windowFlags() | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint);

		dlg.setWindowState(dlg.windowState() | Qt::WindowMaximized);

		{

			QScreen *screen = QGuiApplication::primaryScreen();

			QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);

#ifdef Q_OS_ANDROID
		// Android: use full screen
		dlg.resize(avail.width(), avail.height());
		dlg.setMinimumSize(0, 0);
#else
		const int targetW = std::min(1280, int(avail.width() * 0.98));

		const int targetH = std::min(740, int(avail.height() * 0.92));

		dlg.resize(std::max(900, targetW), std::max(620, targetH));

		dlg.setMinimumHeight(std::max(600, int(avail.height() * 0.70)));
#endif

	}

	auto *layout = new QVBoxLayout(&dlg);

#ifdef Q_OS_ANDROID
	layout->setContentsMargins(2, 2, 2, 2);
	layout->setSpacing(2);
#else
	layout->setContentsMargins(8, 8, 8, 4);

	layout->setSpacing(8);
#endif



		// Main body with embedded machine panels

		auto *processBody = new QWidget(&dlg);

		auto *grid = new QGridLayout(processBody);

		grid->setContentsMargins(0, 0, 0, 0);
#ifdef Q_OS_ANDROID
		grid->setSpacing(2);
#else
		grid->setSpacing(12);
#endif



		auto applyCardShadow = [](QWidget *w) {

			if (!w) return;

			auto *shadow = new QGraphicsDropShadowEffect(w);

			shadow->setBlurRadius(22);

			shadow->setOffset(0, 6);

			shadow->setColor(QColor(0, 0, 0, 110));

			w->setGraphicsEffect(shadow);

		};



	std::function<void()> positionFloatingOverlays; // Forward declare so updateWarningsUi can use it
	std::function<void()> updateWarningsUi;

	QToolButton *warningsBtn = nullptr;

	QLabel *warningsSummary = nullptr;

	auto *warnRow = new QWidget(&dlg);

	warnRow->setObjectName(QStringLiteral("processJobWarnings"));

	auto *wl = new QHBoxLayout(warnRow);

	wl->setContentsMargins(0, 0, 0, 0);

	wl->setSpacing(6);

	warningsBtn = new QToolButton(warnRow);


		updateWarningsUi = [warningsBtn, warningsSummary, warnRow, &warningsActive, &positionFloatingOverlays]() {

			const QString trimmed = warningsActive.trimmed();

			const bool hasWarn = !trimmed.isEmpty();

			warnRow->setVisible(hasWarn);

			if (warningsBtn) {

				const int warnCount = trimmed.split('\n', Qt::SkipEmptyParts).size();

				warningsBtn->setText(QStringLiteral("Warnings (%1)").arg(warnCount));

			}

			if (warningsSummary) {

				const QStringList lines = trimmed.split('\n', Qt::SkipEmptyParts);

				const int maxLines = std::min(3, int(lines.size()));

				QStringList summaryLines;

				for (int i = 0; i < maxLines; ++i) summaryLines << lines[i].trimmed();

				warningsSummary->setText(summaryLines.join(QStringLiteral(" • ")));

			}

			// Reposition after visibility change
			if (positionFloatingOverlays) {
				QTimer::singleShot(0, [&positionFloatingOverlays]() {
					positionFloatingOverlays();
				});
			}

		};

		updateWarningsUi();

		QObject::connect(warningsBtn, &QToolButton::clicked, &dlg, [this, &warningsActive]() {

			const QString trimmed = warningsActive.trimmed();

			if (trimmed.isEmpty()) return;

			QDialog wdlg(this);

			wdlg.setWindowTitle(QStringLiteral("Warnings"));

			wdlg.resize(700, 400);

			auto *wlay = new QVBoxLayout(&wdlg);

			auto *box = new QTextBrowser(&wdlg);

			box->setPlainText(trimmed);

			wlay->addWidget(box, 1);

			auto *wbuttons = new QDialogButtonBox(QDialogButtonBox::Close, &wdlg);

			QObject::connect(wbuttons, &QDialogButtonBox::rejected, &wdlg, &QDialog::reject);

			wlay->addWidget(wbuttons);

			wdlg.exec();

		});



		const bool tilingAvailable = (!usingExternalGcode && hasExportDoc);

		QGroupBox *tilingBox = new QGroupBox(QStringLiteral("Tiling (Oversized Jobs)"), &dlg);

		tilingBox->setCheckable(true);

		tilingBox->setChecked(false);

		tilingBox->setVisible(false);

		tilingBox->setToolTip(QStringLiteral("Split the job into tiles sized to your work area so you can reposition material between passes."));

		applyCardShadow(tilingBox);

		auto *tileLayout = new QHBoxLayout(tilingBox);

		tileLayout->setContentsMargins(12, 8, 12, 8);

		tileLayout->setSpacing(16);



		// Spin boxes for tile configuration

		QDoubleSpinBox *tileWidthSpin = new QDoubleSpinBox(tilingBox);

		tileWidthSpin->setRange(10.0, 100000.0);

		tileWidthSpin->setDecimals(1);

		tileWidthSpin->setSuffix(QStringLiteral(" mm"));

		tileWidthSpin->setValue(lastGcodeSettings_.canvasWidthMm);

		tileWidthSpin->setFixedWidth(90);

		QDoubleSpinBox *tileHeightSpin = new QDoubleSpinBox(tilingBox);

		tileHeightSpin->setRange(10.0, 100000.0);

		tileHeightSpin->setDecimals(1);

		tileHeightSpin->setSuffix(QStringLiteral(" mm"));

		tileHeightSpin->setValue(lastGcodeSettings_.canvasHeightMm);

		tileHeightSpin->setFixedWidth(90);

		QDoubleSpinBox *tileOverlapSpin = new QDoubleSpinBox(tilingBox);

		tileOverlapSpin->setRange(0.0, 5000.0);

		tileOverlapSpin->setDecimals(1);

		tileOverlapSpin->setSuffix(QStringLiteral(" mm"));

		tileOverlapSpin->setValue(0.0);

		tileOverlapSpin->setFixedWidth(80);

		QCheckBox *tileMarksCheck = new QCheckBox(QStringLiteral("Marks"), tilingBox);

		tileMarksCheck->setToolTip(QStringLiteral("Add registration marks for alignment"));

		QDoubleSpinBox *tileMarkSizeSpin = new QDoubleSpinBox(tilingBox);

		tileMarkSizeSpin->setRange(1.0, 200.0);

		tileMarkSizeSpin->setDecimals(1);

		tileMarkSizeSpin->setSuffix(QStringLiteral(" mm"));

		tileMarkSizeSpin->setValue(6.0);

		tileMarkSizeSpin->setVisible(false); // Hidden, use default

		QDoubleSpinBox *tileMarkOffsetSpin = new QDoubleSpinBox(tilingBox);

		tileMarkOffsetSpin->setRange(0.0, 200.0);

		tileMarkOffsetSpin->setDecimals(1);

		tileMarkOffsetSpin->setSuffix(QStringLiteral(" mm"));

		tileMarkOffsetSpin->setValue(5.0);

		tileMarkOffsetSpin->setVisible(false); // Hidden, use default

		QSpinBox *tileColSpin = new QSpinBox(tilingBox);

		tileColSpin->setRange(1, 1);

		tileColSpin->setFixedWidth(50);

		QSpinBox *tileRowSpin = new QSpinBox(tilingBox);

		tileRowSpin->setRange(1, 1);

		tileRowSpin->setFixedWidth(50);

		auto *tilePrevBtn = new QToolButton(tilingBox);

		tilePrevBtn->setText(QStringLiteral("◀"));

		tilePrevBtn->setToolTip(QStringLiteral("Previous tile"));

		tilePrevBtn->setFixedSize(28, 28);

		auto *tileNextBtn = new QToolButton(tilingBox);

		tileNextBtn->setText(QStringLiteral("▶"));

		tileNextBtn->setToolTip(QStringLiteral("Next tile"));

		tileNextBtn->setFixedSize(28, 28);

		auto *tileExportAllBtn = new QPushButton(QStringLiteral("Export All…"), tilingBox);

		tileExportAllBtn->setFixedWidth(90);



		// Labels for info display

		QLabel *tileGridLabel = new QLabel(tilingBox);

		tileGridLabel->setStyleSheet(QStringLiteral("color: #9db3d8;"));

		QLabel *tileOffsetLabel = new QLabel(tilingBox);

		tileOffsetLabel->setStyleSheet(QStringLiteral("color: #9db3d8;"));

		tileOffsetLabel->setVisible(false); // Too verbose for compact layout



		// Build compact horizontal layout: Size | Overlap | Marks | Tile Nav | Grid Info | Export

		tileLayout->addWidget(new QLabel(QStringLiteral("Size:"), tilingBox));

		tileLayout->addWidget(tileWidthSpin);

		tileLayout->addWidget(new QLabel(QStringLiteral("×"), tilingBox));

		tileLayout->addWidget(tileHeightSpin);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(new QLabel(QStringLiteral("Overlap:"), tilingBox));

		tileLayout->addWidget(tileOverlapSpin);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(tileMarksCheck);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(new QLabel(QStringLiteral("Tile:"), tilingBox));

		tileLayout->addWidget(tileColSpin);

		tileLayout->addWidget(new QLabel(QStringLiteral(","), tilingBox));

		tileLayout->addWidget(tileRowSpin);

		tileLayout->addWidget(tilePrevBtn);

		tileLayout->addWidget(tileNextBtn);

		tileLayout->addSpacing(8);

		tileLayout->addWidget(tileGridLabel);

		tileLayout->addStretch(1);

		tileLayout->addWidget(tileExportAllBtn);



		// Tiling box is now added to grid layout instead (see grid layout section below)



		auto computeTileRectScene = [&](int colIndex, int rowIndex, double tileWidthMm, double tileHeightMm, double overlapMm) {

			if (!tilingAvailable) return QRectF();

			const QRectF bounds = documentBoundsInScene(exportDoc);

			if (!bounds.isValid() || bounds.isEmpty()) return QRectF();

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			const double tileWScene = tileWidthMm / unit;

			const double tileHScene = tileHeightMm / unit;

			const double overlapScene = overlapMm / unit;

			const double stepX = std::max(1e-6, tileWScene - overlapScene);

			const double stepY = std::max(1e-6, tileHScene - overlapScene);

			const double x = bounds.left() + stepX * colIndex;

			const double y = bounds.top() + stepY * rowIndex;

			return QRectF(x, y, tileWScene, tileHScene);

		};



		auto buildTiledExportDoc = [&](const QRectF &tileRectScene, bool addMarks, double markSizeMm, double markOffsetMm) {

			laserapp::SvgDocument tiled = exportDoc;

			tiled.shapes.clear();

			QPainterPath tileClip;

			tileClip.addRect(tileRectScene);

			const QTransform toTile = QTransform::fromTranslate(-tileRectScene.left(), -tileRectScene.top());

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			for (const auto &shape : exportDoc.shapes) {

				if (!shape.outputEnabled) continue;

				if (shape.type == laserapp::SvgShapeType::Image) {

					QRectF rectScene = shape.rect.translated(shape.translate);

					if (!shape.transform.isIdentity()) {

						rectScene = shape.transform.mapRect(rectScene);

					}

					const QRectF clipRect = rectScene.intersected(tileRectScene);

					if (!clipRect.isValid() || clipRect.isEmpty()) continue;

					laserapp::SvgShape s = shape;

					s.translate = QPointF(0, 0);

					s.transform = QTransform();

					if (rectScene.width() > 1e-9 && rectScene.height() > 1e-9) {

						QRectF tileCrop01(

							(clipRect.left() - rectScene.left()) / rectScene.width(),

							(clipRect.top() - rectScene.top()) / rectScene.height(),

							clipRect.width() / rectScene.width(),

							clipRect.height() / rectScene.height());

						if (s.cropEnabled) {

							s.cropRect01 = s.cropRect01.intersected(tileCrop01);

						} else {

							s.cropRect01 = tileCrop01;

						}

						s.cropEnabled = true;

						s.cropPreset = 99;

					}

					s.rect = toTile.mapRect(clipRect);

					tiled.shapes.push_back(s);

					continue;

				}

				QPainterPath scenePath = shapeToScenePath(shape);

				if (scenePath.isEmpty()) continue;

				QPainterPath clipped = scenePath.intersected(tileClip);

				if (clipped.isEmpty()) continue;

				clipped = toTile.map(clipped);

				laserapp::SvgShape s;

				s.type = laserapp::SvgShapeType::Path;

				s.id = shape.id;

				s.style = shape.style;

				s.layerIndex = shape.layerIndex;

				s.groupId = shape.groupId;

				s.outputEnabled = shape.outputEnabled;

				s.translate = QPointF(0, 0);

				s.transform = QTransform();

				s.path = clipped;

				s.path.setFillRule(shape.style.fillRule);

				tiled.shapes.push_back(std::move(s));

			}



			if (addMarks) {

				int regLayerIndex = -1;

				for (int i = 0; i < tiled.layers.size(); ++i) {

					if (tiled.layers[i].name == QStringLiteral("Registration Marks")) {

						regLayerIndex = i;

						break;

					}

				}

				if (regLayerIndex < 0) {

					laserapp::SvgLayer regLayer;

					regLayer.name = QStringLiteral("Registration Marks");

					regLayer.opType = laserapp::LayerOperationType::Engrave;

					regLayer.engraveMode = laserapp::EngraveMode::Line;

					regLayer.feedRateMmPerMin = 800.0;

					regLayer.powerS = 200;

					regLayer.color = QColor(0, 200, 220);

					regLayerIndex = tiled.layers.size();

					tiled.layers.push_back(regLayer);

				}

				const double sizeScene = markSizeMm / unit;

				const double offsetScene = markOffsetMm / unit;

				const double half = sizeScene * 0.5;

				const double maxX = std::max(0.0, tileRectScene.width());

				const double maxY = std::max(0.0, tileRectScene.height());

				auto clampPoint = [&](double x, double y) {

					const double cx = std::clamp(x, half, std::max(half, maxX - half));

					const double cy = std::clamp(y, half, std::max(half, maxY - half));

					return QPointF(cx, cy);

				};

				QVector<QPointF> centers;

				centers.push_back(clampPoint(offsetScene, offsetScene));

				centers.push_back(clampPoint(maxX - offsetScene, maxY - offsetScene));

				for (const auto &c : centers) {

					laserapp::SvgShape mark;

					mark.type = laserapp::SvgShapeType::Path;

					mark.layerIndex = regLayerIndex;

					mark.outputEnabled = true;

					mark.style.stroke = QColor(0, 200, 220);

					mark.style.strokeWidth = 0.3;

					mark.style.fillNone = true;

					mark.style.fill = Qt::transparent;

					QPainterPath cross;

					cross.moveTo(c.x() - half, c.y());

					cross.lineTo(c.x() + half, c.y());

					cross.moveTo(c.x(), c.y() - half);

					cross.lineTo(c.x(), c.y() + half);

					mark.path = cross;

					mark.path.setFillRule(Qt::WindingFill);

					tiled.shapes.push_back(mark);

				}

			}

			return tiled;

		};



		auto updateTilingUi = [&]() {

			if (!tilingAvailable) {

				tilingBox->setChecked(false);

				tilingBox->setEnabled(false);

				return;

			}

			const QRectF bounds = documentBoundsInScene(exportDoc);

			const double unit = std::max(1e-9, exportSettings.mmPerSvgUnit);

			const double tileWScene = tileWidthSpin->value() / unit;

			const double tileHScene = tileHeightSpin->value() / unit;

			const double overlapScene = tileOverlapSpin->value() / unit;

			const double stepX = std::max(1e-6, tileWScene - overlapScene);

			const double stepY = std::max(1e-6, tileHScene - overlapScene);

			int cols = 1;

			int rows = 1;

			if (bounds.isValid() && !bounds.isEmpty()) {

				cols = std::max(1, int(std::ceil(bounds.width() / stepX)));

				rows = std::max(1, int(std::ceil(bounds.height() / stepY)));

			}

			tileColSpin->setMaximum(cols);

			tileRowSpin->setMaximum(rows);

			tileGridLabel->setText(QStringLiteral("Grid: %1 × %2").arg(cols).arg(rows));

			const int col = tileColSpin->value() - 1;

			const int row = tileRowSpin->value() - 1;

			const double offsetXmm = col * stepX * unit;

			const double offsetYmm = row * stepY * unit;

			tileOffsetLabel->setText(QStringLiteral("Tile offset from first: X %1 mm, Y %2 mm").arg(offsetXmm, 0, 'f', 1).arg(offsetYmm, 0, 'f', 1));

			const bool enabled = tilingBox->isChecked();

			QWidget *tileWidgets[] = {tileWidthSpin, tileHeightSpin, tileOverlapSpin, tileMarksCheck, tileMarkSizeSpin, tileMarkOffsetSpin, tileColSpin, tileRowSpin, tilePrevBtn, tileNextBtn, tileExportAllBtn};

			for (QWidget *w : tileWidgets) {

				if (w) w->setEnabled(enabled);

			}

		};

		updateTilingUi();

		std::function<void()> refreshTiledGcode;

		std::function<void()> regenerateBaseGcode;

		bool preserveViewOnRefresh = true;  // reset to false for major mode changes



		QLabel *summaryTimeLabel = nullptr;

		QLabel *summaryLaserLabel = nullptr;

		QLabel *summaryTravelLabel = nullptr;



		// Estimates panel - hidden since Run Job panel shows this info

		{

			auto *box = new QGroupBox("Estimates", &dlg);

			auto *bl = new QVBoxLayout(box);

			bl->setContentsMargins(8, 8, 8, 8);

			bl->setSpacing(6);



			auto *summaryLabel = new QLabel(QStringLiteral("Estimated runtime: computing…"), box);

			summaryLabel->setWordWrap(true);

			bl->addWidget(summaryLabel);



			auto *table = new QTableWidget(box);

		table->setColumnCount(6);

			table->setHorizontalHeaderLabels({"Layer", "Time", "Laser-on", "Travel (mm)", "Laser (mm)", "Energy (kJ)"});

			table->verticalHeader()->setVisible(false);

			table->setEditTriggers(QAbstractItemView::NoEditTriggers);

			table->setSelectionMode(QAbstractItemView::NoSelection);

			table->setFocusPolicy(Qt::NoFocus);

			table->setShowGrid(false);

			table->setAlternatingRowColors(true);

			table->horizontalHeader()->setStretchLastSection(true);

			table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);

			for (int c = 1; c < table->columnCount(); ++c) {

				table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

			}

			table->setRowCount(0);

			bl->addWidget(table);

			box->setVisible(false);

			// Don't add to layout - hidden

			// layout->addWidget(box);



			// Compute estimates in a worker to keep the dialog snappy.

			QPointer<QDialog> dlgGuard(&dlg);

			QFuture<GcodeEstimate> fut = QtConcurrent::run([gcodeActive, settings = lastGcodeSettings_, wattsForEstimate]() {

				return estimateGcode(gcodeActive, settings, wattsForEstimate);

			});

			auto *fw = new QFutureWatcher<GcodeEstimate>(&dlg);

			const auto machineType = machineType_;

			connect(fw, &QFutureWatcher<GcodeEstimate>::finished, &dlg, [this, dlgGuard, fw, summaryLabel, table, wattsForEstimate, machineType, summaryTimeLabel, summaryLaserLabel, summaryTravelLabel]() {

				if (!dlgGuard) {

					fw->deleteLater();

					return;

				}

				const GcodeEstimate estimate = fw->future().result();

				QString summary = QStringLiteral("Estimated runtime: %1").arg(formatDurationHms(estimate.totalTimeSec));

				if (machineType == laserapp::MachineType::GrblLaser) {

					summary += QStringLiteral("    Laser-on: %1").arg(formatDurationHms(estimate.totalLaserOnTimeSec));

				}

				summary += QStringLiteral("    Travel: %1 mm").arg(estimate.totalTravelMm, 0, 'f', 0);

				if (machineType == laserapp::MachineType::GrblLaser) {

					summary += QStringLiteral("    Laser distance: %1 mm").arg(estimate.totalLaserOnMm, 0, 'f', 0);

					if (wattsForEstimate > 0) {

						summary += QStringLiteral("    Energy: %1 kJ").arg(estimate.totalEnergyJ / 1000.0, 0, 'f', 1);

					}

				}

				summaryLabel->setText(summary);

				if (summaryTimeLabel) {

					summaryTimeLabel->setText(QStringLiteral("Est. time: %1").arg(formatDurationHms(estimate.totalTimeSec)));

				}

				if (summaryLaserLabel && machineType == laserapp::MachineType::GrblLaser) {

					summaryLaserLabel->setText(QStringLiteral("Laser-on: %1").arg(formatDurationHms(estimate.totalLaserOnTimeSec)));

				}

				if (summaryTravelLabel) {

					summaryTravelLabel->setText(QStringLiteral("Travel: %1 mm").arg(estimate.totalTravelMm, 0, 'f', 0));

				}

				table->setRowCount(estimate.layers.size());

				for (int r = 0; r < estimate.layers.size(); ++r) {

					const auto &ls = estimate.layers[r];

					table->setItem(r, 0, new QTableWidgetItem(ls.name));

					table->setItem(r, 1, new QTableWidgetItem(formatDurationHms(ls.timeSec)));

					table->setItem(r, 2, new QTableWidgetItem(formatDurationHms(ls.laserOnTimeSec)));

					table->setItem(r, 3, new QTableWidgetItem(QString::number(ls.travelMm, 'f', 0)));

					table->setItem(r, 4, new QTableWidgetItem(QString::number(ls.laserOnMm, 'f', 0)));

					table->setItem(r, 5, new QTableWidgetItem(QString::number(ls.energyJ / 1000.0, 'f', 1)));

				}

				fw->deleteLater();

			});

			fw->setFuture(fut);

		}



		std::function<void()> updateGcodeUi;

		QPushButton *fitChip = nullptr;  // Forward declaration for overlay Fit button

		// Preview panel (top, large)

		auto *previewContainer = new QWidget(processBody);

		previewContainer->setObjectName(QStringLiteral("processJobPreview"));
		// No shadow here to avoid overlapping footer frame
#ifdef Q_OS_ANDROID
		previewContainer->setMinimumWidth(0);
		previewContainer->setMinimumHeight(0);
#else
		previewContainer->setMinimumWidth(600);
		previewContainer->setMinimumHeight(250);
#endif
		previewContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

		auto *previewLayout = new QVBoxLayout(previewContainer);

		previewLayout->setContentsMargins(0, 0, 0, 0);

		previewLayout->setSpacing(0);

		// Mode toggle state: 0=Laser only, 1=Toolpath

		int previewModeIndex = 0;

		QPushButton *modePillBtn = nullptr;

		auto *previewInfo = new QLabel(previewContainer);

		previewInfo->setWordWrap(true);

		previewInfo->setVisible(false);

		previewLayout->addWidget(previewInfo);

		auto *jobSummaryRow = new QWidget(previewContainer);

		auto *jobSummaryLayout = new QHBoxLayout(jobSummaryRow);

		jobSummaryLayout->setContentsMargins(0, 0, 0, 0);

		jobSummaryLayout->setSpacing(14);

		summaryTimeLabel = new QLabel(QStringLiteral("Est. time: -"), jobSummaryRow);

		summaryLaserLabel = new QLabel(QStringLiteral("Laser-on: -"), jobSummaryRow);

		summaryTravelLabel = new QLabel(QStringLiteral("Travel: -"), jobSummaryRow);

		summaryTimeLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		summaryLaserLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		summaryTravelLabel->setStyleSheet(QStringLiteral("color: #cfe3ff;"));

		jobSummaryLayout->addWidget(summaryTimeLabel);

		jobSummaryLayout->addWidget(summaryLaserLabel);

		jobSummaryLayout->addWidget(summaryTravelLabel);

		jobSummaryLayout->addStretch(1);

		jobSummaryRow->setVisible(false);

		previewLayout->addWidget(jobSummaryRow);

		// Legend row removed - legend info available via tooltips on preview

		// Start From / Job Origin row (above the preview canvas)
		auto *originRow = new QWidget(previewContainer);
		auto *originRowLayout = new QHBoxLayout(originRow);
		originRowLayout->setContentsMargins(4, 2, 4, 2);
		originRowLayout->setSpacing(8);

		auto *startFromLabel = new QLabel(QStringLiteral("Start from:"), originRow);
		startFromLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(startFromLabel);

		auto *startFromCombo = new QComboBox(originRow);
		startFromCombo->addItem(QStringLiteral("Absolute Coords"), int(laserapp::StartFrom::AbsoluteCoords));
		startFromCombo->addItem(QStringLiteral("Current Position"), int(laserapp::StartFrom::CurrentPosition));
		startFromCombo->addItem(QStringLiteral("User Origin"), int(laserapp::StartFrom::UserOrigin));
		startFromCombo->setCurrentIndex(startFromCombo->findData(int(exportSettings.startFrom)));
		startFromCombo->setToolTip(QStringLiteral("Absolute: use machine coordinates.\nCurrent Position: laser head position is job origin (uses G92).\nUser Origin: custom origin point."));
		originRowLayout->addWidget(startFromCombo);

		auto *jobOriginLabel = new QLabel(QStringLiteral("Job origin:"), originRow);
		jobOriginLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(jobOriginLabel);

		auto *jobOriginCombo = new QComboBox(originRow);
		jobOriginCombo->addItem(QStringLiteral("Top-Left"), int(laserapp::JobOrigin::TopLeft));
		jobOriginCombo->addItem(QStringLiteral("Top"), int(laserapp::JobOrigin::Top));
		jobOriginCombo->addItem(QStringLiteral("Top-Right"), int(laserapp::JobOrigin::TopRight));
		jobOriginCombo->addItem(QStringLiteral("Left"), int(laserapp::JobOrigin::Left));
		jobOriginCombo->addItem(QStringLiteral("Center"), int(laserapp::JobOrigin::Center));
		jobOriginCombo->addItem(QStringLiteral("Right"), int(laserapp::JobOrigin::Right));
		jobOriginCombo->addItem(QStringLiteral("Bottom-Left"), int(laserapp::JobOrigin::BottomLeft));
		jobOriginCombo->addItem(QStringLiteral("Bottom"), int(laserapp::JobOrigin::Bottom));
		jobOriginCombo->addItem(QStringLiteral("Bottom-Right"), int(laserapp::JobOrigin::BottomRight));
		jobOriginCombo->setCurrentIndex(jobOriginCombo->findData(int(exportSettings.jobOrigin)));
		jobOriginCombo->setToolTip(QStringLiteral("Job origin: which point of the job bounds is the reference"));
		originRowLayout->addWidget(jobOriginCombo);

		const bool showOriginInit = (exportSettings.startFrom != laserapp::StartFrom::AbsoluteCoords);
		jobOriginLabel->setVisible(showOriginInit);
		jobOriginCombo->setVisible(showOriginInit);

		originRowLayout->addSpacing(16);

		auto *pathOptLabel = new QLabel(QStringLiteral("Path opt:"), originRow);
		pathOptLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(pathOptLabel);

		auto *pathOptCombo = new QComboBox(originRow);
		pathOptCombo->addItem(QStringLiteral("Off"), int(laserapp::PathOptimizeMode::Off));
		pathOptCombo->addItem(QStringLiteral("Greedy"), int(laserapp::PathOptimizeMode::Greedy));
		pathOptCombo->addItem(QStringLiteral("Greedy + 2-opt"), int(laserapp::PathOptimizeMode::GreedyTwoOpt));
		pathOptCombo->addItem(QStringLiteral("Multi-start + 2-opt"), int(laserapp::PathOptimizeMode::MultiStartTwoOpt));
		pathOptCombo->addItem(QStringLiteral("Exact TSP"), int(laserapp::PathOptimizeMode::ExactTsp));
		pathOptCombo->addItem(QStringLiteral("Greedy look-ahead"), int(laserapp::PathOptimizeMode::GreedyLookahead));
		pathOptCombo->setCurrentIndex(pathOptCombo->findData(int(exportSettings.pathOptimizeMode)));
		pathOptCombo->setToolTip(QStringLiteral("Path optimization for vector cut ordering.\n"
			"Off: shapes in original order.\n"
			"Greedy: nearest-neighbor (fast).\n"
			"Greedy + 2-opt: better optimization with Or-opt.\n"
			"Multi-start + 2-opt: best optimization with Or-opt.\n"
			"Exact TSP: optimal for small jobs.\n"
			"Greedy look-ahead: evaluates next k moves (slower)."));
		originRowLayout->addWidget(pathOptCombo);

		auto *scanStratLabel = new QLabel(QStringLiteral("Scan strategy:"), originRow);
		scanStratLabel->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(scanStratLabel);

		auto *scanStratCombo = new QComboBox(originRow);
		scanStratCombo->addItem(QStringLiteral("Standard"), int(laserapp::RasterScanStrategy::Standard));
		scanStratCombo->addItem(QStringLiteral("Skip Blanks"), int(laserapp::RasterScanStrategy::SkipBlanks));
		scanStratCombo->addItem(QStringLiteral("Islands"), int(laserapp::RasterScanStrategy::Islands));
		scanStratCombo->setCurrentIndex(scanStratCombo->findData(int(exportSettings.rasterScanStrategy)));
		scanStratCombo->setToolTip(QStringLiteral("Controls how the laser traverses blank regions during raster engraving.\n"
			"Standard: G1 S0 across blank gaps.\n"
			"Skip Blanks: G0 rapid over blank gaps.\n"
			"Islands: per-island scanning with gap skipping."));
		originRowLayout->addWidget(scanStratCombo);

		auto *fastBlankCheck = new QCheckBox(QStringLiteral("Fast blank travel"), originRow);
		fastBlankCheck->setChecked(exportSettings.rasterFastBlankTravel);
		fastBlankCheck->setToolTip(QStringLiteral("Use G0 rapid for blank pixel runs within scanlines.\n"
			"Faster engraving but may cause vibration on some machines.\n"
			"Disable if you see banding artifacts at blank-to-engrave transitions."));
		fastBlankCheck->setStyleSheet(QStringLiteral("color: #9ac8ff; font-size: 12px;"));
		originRowLayout->addWidget(fastBlankCheck);

		originRowLayout->addStretch(1);
		previewLayout->addWidget(originRow);

		auto *previewView = new GcodePreviewView(previewContainer);

#ifdef Q_OS_ANDROID
		previewView->setToolTip("Pinch to zoom. Drag to pan.");
#else
		previewView->setToolTip("Mouse wheel to zoom. Drag to pan.");
#endif

		previewView->setShowMaterialBounds(false);

		previewView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

		previewView->setStyleSheet(QStringLiteral(

			"QGraphicsView { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(8,13,20,0.98), stop:1 rgba(4,8,12,0.98)); "

			"border: 1px solid rgba(120,200,255,0.25); border-radius: 14px; }"));

		auto *previewScene = new QGraphicsScene(previewView);

		previewView->setScene(previewScene);



		// Overlay controls as view children so they stay fixed while panning

		auto *overlayParent = previewView;



		auto applyChipProps = [](QPushButton *btn, bool active) {

			if (!btn) return;

			btn->setProperty("chip", true);

			btn->setProperty("chipActive", active);

			btn->style()->unpolish(btn);

			btn->style()->polish(btn);

			btn->update();

		};



		modePillBtn = new QPushButton("Laser Only", overlayParent);

		modePillBtn->setFixedHeight(24);

		modePillBtn->setMinimumWidth(90);

		modePillBtn->setCursor(Qt::PointingHandCursor);

		modePillBtn->setFocusPolicy(Qt::NoFocus);

		modePillBtn->setCheckable(true);

		modePillBtn->setChecked(false);

		modePillBtn->setToolTip("Click to toggle Toolpath vs Laser Only");

		modePillBtn->setAttribute(Qt::WA_NoMousePropagation, true);

		applyChipProps(modePillBtn, false);



		auto *machineChip = new QPushButton(machineTypeDisplayName(machineType_), overlayParent);

		machineChip->setToolTip("Machine type");

		machineChip->setFixedHeight(24);

		machineChip->setCursor(Qt::ArrowCursor);

		machineChip->setFocusPolicy(Qt::NoFocus);

		machineChip->setAttribute(Qt::WA_TransparentForMouseEvents, true);

		applyChipProps(machineChip, false);



		auto *areaChip = new QPushButton(

			QStringLiteral("%1 × %2 mm").arg(lastGcodeSettings_.canvasWidthMm, 0, 'f', 0).arg(lastGcodeSettings_.canvasHeightMm, 0, 'f', 0),

			overlayParent);

		areaChip->setToolTip("Work area");

		areaChip->setFixedHeight(24);

		areaChip->setCursor(Qt::ArrowCursor);

		areaChip->setFocusPolicy(Qt::NoFocus);

		areaChip->setAttribute(Qt::WA_TransparentForMouseEvents, true);

		applyChipProps(areaChip, false);



		fitChip = new QPushButton("Fit", overlayParent);

		fitChip->setFixedHeight(24);

		fitChip->setCursor(Qt::PointingHandCursor);

		fitChip->setFocusPolicy(Qt::NoFocus);

		fitChip->setToolTip("Fit preview to view");

		applyChipProps(fitChip, false);



		auto repositionOverlay = [previewView, modePillBtn, machineChip, areaChip, fitChip]() {

			if (!previewView) return;

			const QRect viewRect = previewView->viewport()->rect();

			const QPoint viewPos = previewView->viewport()->pos();

			const int margin = 8;

			const int spacing = 6;

			const int baseX = viewPos.x();

			const int baseY = viewPos.y();

			modePillBtn->move(baseX + margin, baseY + margin);

			int x = baseX + viewRect.width() - margin;

			fitChip->adjustSize();

			x -= fitChip->width();

			fitChip->move(x, baseY + margin);



			x -= spacing;

			areaChip->adjustSize();

			x -= areaChip->width();

			areaChip->move(x, baseY + margin);



			x -= spacing;

			machineChip->adjustSize();

			x -= machineChip->width();

			machineChip->move(x, baseY + margin);

		};



		QTimer::singleShot(0, &dlg, [repositionOverlay]() { repositionOverlay(); });

		auto *overlayTimer = new QTimer(&dlg);

		overlayTimer->setInterval(200);

		connect(overlayTimer, &QTimer::timeout, &dlg, repositionOverlay);

		overlayTimer->start();



		previewLayout->addWidget(previewView, 1);



		// Store reference for position tracking

		currentGcodePreviewView_ = previewView;



		// Don't set an initial position - wait for GRBL updates or the user will see a stray dot

		// previewView->setCurrentPosition(previewCanvasWidthMm * 0.5, -previewCanvasHeightMm * 0.5);

		grbl_.onPositionUpdate = [this, &previewInvertY, &previewCanvasHeightMm](double x, double y, double z) {

			if (!currentGcodePreviewView_) return;

			// Transform GRBL position to preview coordinates

			QPointF grblPos(x, y);

			QPointF previewPos = grblPos;

			if (previewInvertY) {

				previewPos.setY(-grblPos.y());

			} else {

				previewPos.setY(grblPos.y() - previewCanvasHeightMm);

			}

			currentGcodePreviewView_->setCurrentPosition(previewPos.x(), previewPos.y());

		};



		// Detect whether the G-code file explicitly sets absolute mode (G90).

		static const QRegularExpression reG90(QStringLiteral("(?:^|\\s)G90(?:\\s|$)"), QRegularExpression::CaseInsensitiveOption);
		const bool fileIsAbsolute = reG90.match(gcodeActive).hasMatch();

		QVector<GcodePreviewSegment> segs;

		bool previewTruncated = false;

		bool previewBuilt = false;

		int maxS = 1;

		const int kPreviewMaxSegments = 2000000;

		const int kPreviewMaxLines = 2000000;

		auto buildPreviewData = [&]() {

			if (previewBuilt) return;

			previewBuilt = true;

			segs = parseGcodeForPreview(gcodeActive, kPreviewMaxSegments, kPreviewMaxLines, &previewTruncated);

			// Clean up preview segments: drop extremely short segments and

			// stitch contiguous collinear segments with identical flags.

			{

				const double minLen = 0.05; // mm

				const double eps = 1e-6;

				QVector<GcodePreviewSegment> tmp;

				tmp.reserve(segs.size());

				auto vec = [](const QPointF &p0, const QPointF &p1) { return QPointF(p1.x() - p0.x(), p1.y() - p0.y()); };

				auto len = [&](const QPointF &v) { return std::hypot(v.x(), v.y()); };

				auto cross = [&](const QPointF &a, const QPointF &b) { return a.x() * b.y() - a.y() * b.x(); };

				for (const auto &s : segs) {

					const QPointF a = s.a;

					const QPointF b = s.b;

					const double L = QLineF(a, b).length();

					if (!(L > minLen)) continue; // drop tiny noise segments

					if (!tmp.isEmpty()) {

						GcodePreviewSegment &last = tmp.back();

						if (last.rapid == s.rapid && last.laserOn == s.laserOn && last.powerS == s.powerS) {

							// check contiguous

							if (QLineF(last.b, a).length() < 1e-6) {

								// check collinearity: (last.b-last.a) x (b-a) ~= 0

								const QPointF v1 = vec(last.a, last.b);

								const QPointF v2 = vec(a, b);

								const double L1 = len(v1);

								const double L2 = len(v2);

								if (L1 > eps && L2 > eps) {

									const double cr = std::abs(cross(v1, v2)) / (L1 * L2);

									if (cr < 1e-3) {

										// stitch by extending last.b

										last.b = b;

										continue;

									}

								}

							}

						}

					}

					tmp.push_back(s);

				}

				segs.swap(tmp);

			}

			// Anchor handling: if the first segment is a rapid move starting at

			// machine origin (0,0), collapse it so the preview does not draw

			// a travel line from home into the job - independent of absolute

			// vs relative flag (covers cases where settings may not reflect

			// the G-code file content exactly).

			if (!segs.isEmpty()) {

				const double eps = 1e-6;

				auto &first = segs[0];

				// Consider several plausible machine-home locations:

				// - (0,0)

				// - (0, canvasHeightMm) (top-left in some coordinate conventions)

				// - (0, -canvasHeightMm) (other mapping variants)

				const double ch = std::abs(previewCanvasHeightMm);

				const bool atOrigin = (std::abs(first.a.x()) < eps && std::abs(first.a.y()) < eps);

				const bool atTopLeft = (std::abs(first.a.x()) < eps && std::abs(first.a.y() - ch) < 1e-3);

				const bool atNegTopLeft = (std::abs(first.a.x()) < eps && std::abs(first.a.y() + ch) < 1e-3);

				// Only collapse the initial rapid->job travel when the G-code is

				// not in absolute mode. In absolute mode users expect to see the

				// toolpath from machine origin (0,0) to the first coordinate.

				if (first.rapid && (atOrigin || atTopLeft || atNegTopLeft) && !fileIsAbsolute) {

					first.a = first.b; // collapse initial rapid so it won't render

				}

			}

			maxS = 0;

			for (const auto &s : segs) {

				if (!s.rapid && s.laserOn && s.powerS > 0) {

					maxS = std::max(maxS, s.powerS);

				}

			}

			maxS = std::max(1, maxS);

		};



		auto mapPt = [&](const QPointF &p) -> QPointF {

			// Display in a machine-like view where +Y is up and the canvas spans y=[-H..0].

			// If the generated G-code is already in +Y-up coordinates (invertY=true), map (x,y)->(x,-y).

			// If invertY=false, the G-code is in +Y-down coordinates with y=0 at the top edge; map it

			// into the same view by shifting: yDisp = y - H.

			if (previewInvertY) {

				return QPointF(p.x(), -p.y());

			}

			return QPointF(p.x(), p.y() - previewCanvasHeightMm);

		};



		const QRectF canvasRect(0, -previewCanvasHeightMm, previewCanvasWidthMm, previewCanvasHeightMm);



			auto updatePreviewInfo = [&]() {

				if (!previewInfo) return;

				if (!previewBuilt) {

					previewInfo->setVisible(false);

					return;

				}

				if (previewTruncated) {

					previewInfo->setText("Preview truncated for performance. Zoomed view is approximate.");

					previewInfo->setVisible(true);

					return;

				}

				previewInfo->setVisible(false);

			};



			auto renderPreview = [&](bool laserOnly, bool preserveView) {

				buildPreviewData();

				updatePreviewInfo();

			QTransform oldTransform;

			QPointF oldCenter;

			if (preserveView) {

				oldTransform = previewView->transform();

				oldCenter = previewView->mapToScene(previewView->viewport()->rect().center());

			}



			previewScene->clear();



			// Canvas border removed from preview to avoid drawing a large

			// rectangular path that confuses users (was previously added

			// as a dashed background rectangle).



			QVector<QLineF> rapidLines;

			static constexpr int kBuckets = 16;

			QVector<QPainterPath> cutBuckets(kBuckets);



				QRectF boundsAll;

				bool anyAll = false;

				QRectF boundsLaser;

				bool anyLaser = false;

			// Threshold to ignore extremely long segments (likely invalid travel/cut).

			const double maxLenThresh = std::hypot(previewCanvasWidthMm, previewCanvasHeightMm) * 1.5;

			for (const auto &s : segs) {

				const QPointF a = mapPt(s.a);

				const QPointF b = mapPt(s.b);

				const QRectF segB = QRectF(a, b).normalized();

					boundsAll = anyAll ? (boundsAll | segB) : segB;

					anyAll = true;

				// Skip segments that are ridiculously long compared to the canvas.

				if (QLineF(a, b).length() > maxLenThresh) {

					continue;

				}

					// Job bounds: prefer segments that are actually drawn (laser-on with S>0).

					// This avoids invisible S0 moves (common in raster) blowing up the bounds.

					if (!s.rapid && s.laserOn && s.powerS > 0) {

						boundsLaser = anyLaser ? (boundsLaser | segB) : segB;

						anyLaser = true;

					}



				// Preview rule:

				// - Rapid moves or laser-off moves => dashed travel (unless Laser-only)

				// - Laser-on with S>0 => colored cut buckets

				// - Laser-on with S==0 (common in raster) => don't draw (otherwise it overwhelms the preview)

				auto maybeAddTravel = [&](const QPointF &p0, const QPointF &p1) {

					if (laserOnly) return;

					if (QLineF(p0, p1).length() <= 1e-9) return;

					rapidLines.push_back(QLineF(p0, p1));

				};

				if (s.rapid || !s.laserOn) {

					maybeAddTravel(a, b);

					continue;

				}

				if (s.powerS <= 0) {

					// In Toolpath mode, show S0 moves as travel lines.

					maybeAddTravel(a, b);

					continue;

				}



				const double t = std::clamp(double(s.powerS) / double(maxS), 0.0, 1.0);

				const int bucket = std::clamp(int(std::floor(t * (kBuckets - 1) + 1e-9)), 0, kBuckets - 1);

				QPainterPath &p = cutBuckets[bucket];

				// IMPORTANT: Each preview segment is independent. Do not connect them within a power bucket,

				// otherwise the preview draws fake diagonal "cuts" between unrelated segments.

				p.moveTo(a);

				p.lineTo(b);

			}



			if (!laserOnly) {

				// Render rapid moves as cyan dashed lines

				QPen rapidPen(QColor(0, 191, 255));  // Cyan

				rapidPen.setWidthF(0.0);

				rapidPen.setStyle(Qt::DashLine);

				for (const QLineF &ln : rapidLines) {

					previewScene->addLine(ln, rapidPen);

				}

			}

			{

				// Render paths with layer operation-based color coding

				// Cut = Red (as in legend)

				// Engrave = Green (as in legend)

				// Fallback for unknown: use power to determine

				QPainterPath cutPath;     // Red

				QPainterPath engravePath; // Green

				

				for (const auto &s : segs) {

					if (s.rapid || !s.laserOn || s.powerS <= 0) continue;

					const QPointF a = mapPt(s.a);

					const QPointF b = mapPt(s.b);

					if (QLineF(a, b).length() > maxLenThresh) continue;

					

					// Use getSegmentColor() logic: layer op takes priority over power heuristic
					bool isCut = false;
					if (s.layerOp == GcodeLayerOp::Cut) {
						isCut = true;
					} else if (s.layerOp == GcodeLayerOp::Engrave) {
						isCut = false;
					} else if (s.layerOp == GcodeLayerOp::Tool) {
						isCut = false;
					} else {
						// Fallback for unknown op: guess from power level
						isCut = (s.powerS >= 900) || (s.powerS > 200);
					}

					

					if (isCut) {

						cutPath.moveTo(a);

						cutPath.lineTo(b);

					} else {

						engravePath.moveTo(a);

						engravePath.lineTo(b);

					}

				}

				

				// Render cut paths (Red as per legend)

				if (!cutPath.isEmpty()) {

					QPen cutPen(QColor(255, 60, 60));  // Red

					cutPen.setWidthF(0.0);

					cutPen.setStyle(Qt::SolidLine);

					previewScene->addPath(cutPath, cutPen);

				}

				

				// Render engrave paths (Green as per legend)

				if (!engravePath.isEmpty()) {

					QPen engravePen(QColor(0, 255, 120));  // Green

					engravePen.setWidthF(0.0);

					engravePen.setStyle(Qt::SolidLine);

					previewScene->addPath(engravePath, engravePen);

				}

			}



			// If nothing was drawn, at least show the canvas bounds so it's visible
			if (previewScene->items().isEmpty()) {
				QPen canvasPen(QColor(100, 150, 180, 200));
				canvasPen.setWidthF(0.0);
				previewScene->addRect(canvasRect, canvasPen);
			}

			// Default zoom: fit to the generated toolpath bounds.

			// (Do NOT force-fit the full canvas, otherwise small jobs look tiny.)

			QRectF viewRect = canvasRect;

			if (anyLaser && boundsLaser.isValid()) {

				viewRect = boundsLaser;

			} else if (anyAll && boundsAll.isValid()) {

				viewRect = boundsAll;

			}

			if (!viewRect.isValid()) viewRect = canvasRect;

			const double cw = std::max(1.0, canvasRect.width());

			const double ch = std::max(1.0, canvasRect.height());

			if ((viewRect.width() < cw * 0.25) && (viewRect.height() < ch * 0.25)) {

				viewRect = canvasRect;

			}



			// Safety: if a stray outlier coordinate blows up the bounds, clamp to the machine canvas.

			// This prevents extreme zoom-out that makes the preview look tiny.

			const QRectF canvasPad = canvasRect.adjusted(-5, -5, 5, 5);

			if ((viewRect.width() > cw * 1.05) || (viewRect.height() > ch * 1.05) || !canvasPad.contains(viewRect)) {

				const QRectF inter = viewRect.intersected(canvasPad);

				if (inter.isValid() && !inter.isEmpty()) {

					viewRect = inter;

				}

			}



			const double pad = std::max(5.0, std::min(cw, ch) * 0.04);

			viewRect = viewRect.adjusted(-pad, -pad, pad, pad);

			// Prefer fitting to what is actually drawn in the scene.
			// This avoids off-screen initial views when parsed segment bounds are
			// distorted by outlier travel coordinates or mode-detection edge cases.
			const QRectF drawnBounds = previewScene->itemsBoundingRect();
			if (drawnBounds.isValid() && !drawnBounds.isEmpty()) {
				QRectF drawnView = drawnBounds.adjusted(-pad, -pad, pad, pad);
				// Use the actual drawn content bounds, not the canvas bounds,
				// to ensure content is visible even if outside the canvas coordinate range
				viewRect = drawnView;
			}

			if (preserveView) {

			// Expand scene rect to allow free panning
			const QPointF center = canvasRect.center();
			const double expandFactor = 10.0;
			const double expandedW = canvasRect.width() * expandFactor;
			const double expandedH = canvasRect.height() * expandFactor;
			const QRectF expandedSceneRect(center.x() - expandedW / 2, center.y() - expandedH / 2, expandedW, expandedH);
			previewScene->setSceneRect(expandedSceneRect);

			previewView->setTransform(oldTransform);

			previewView->centerOn(oldCenter);

		} else {

			// Set scene rect to encompass both canvas and actual content
			// Expand it significantly to allow free panning
			QRectF sceneRect = canvasRect;
			if (viewRect.isValid() && !viewRect.isEmpty()) {
				sceneRect = canvasRect.united(viewRect);
			}
			// Expand scene rect to allow free panning around the entire screen
			const QPointF center = sceneRect.center();
			const double expandFactor = 10.0;
			const double expandedW = sceneRect.width() * expandFactor;
			const double expandedH = sceneRect.height() * expandFactor;
			const QRectF expandedSceneRect(center.x() - expandedW / 2, center.y() - expandedH / 2, expandedW, expandedH);
			previewScene->setSceneRect(expandedSceneRect);
				// This is more reliable and predictable
				previewView->resetTransform();
				
				// Calculate scale to fit the actual content (viewRect) into viewport with some margin
				const QSizeF vpSize = previewView->viewport()->size();
				if (vpSize.width() > 10 && vpSize.height() > 10) {
					const QSizeF sceneSize = viewRect.size();
					if (sceneSize.width() > 1e-6 && sceneSize.height() > 1e-6) {
						// Calculate zoom to fit viewRect (actual content bounds)
						double scaleX = vpSize.width() / sceneSize.width();
						double scaleY = vpSize.height() / sceneSize.height();
						double scale = std::min(scaleX, scaleY) * 0.95; // 95% to leave margin
						
						// Apply scale
						previewView->scale(scale, scale);
						
						// Center on the actual content bounds, not the full canvas
						previewView->centerOn(viewRect.center());
					}
				}

			}

		};



		// IMPORTANT: Defer the initial fit until the dialog is shown and layouts have

		// produced a real viewport size. Calling fitInView too early can lock in an

		// overly zoomed-out transform, making the preview appear tiny.

		// Default mode: Laser Only

		previewModeIndex = 0;  // 0=Laser, 1=Toolpath

		

		// Helper to update pill button style based on mode - match status chips

		auto updateModePillBtnStyle = [&modePillBtn, &applyChipProps](bool toolpathMode) {

			if (!modePillBtn) return;

			if (toolpathMode) {

				modePillBtn->setText("Toolpath");

				modePillBtn->setToolTip("Toolpath view (laser + travel)");

				applyChipProps(modePillBtn, true);

			} else {

				modePillBtn->setText("Laser Only");

				modePillBtn->setToolTip("Laser-only view (no travel)");

				applyChipProps(modePillBtn, false);

			}

			modePillBtn->setChecked(toolpathMode);

		};

		updateModePillBtnStyle(previewModeIndex == 1);

		

		// Trigger initial render - with the fallback drawing, it should work even with a short delay
		QTimer::singleShot(50, &dlg, [&renderPreview, &previewModeIndex]() {
			renderPreview(previewModeIndex == 0, false);
		});

		// Connect pill button to toggle modes

		if (modePillBtn) {

			QObject::connect(modePillBtn, &QPushButton::clicked, &dlg, [&, updateModePillBtnStyle]() {

				previewModeIndex = (previewModeIndex == 0) ? 1 : 0;

				const bool toolpathMode = (previewModeIndex == 1);

				modePillBtn->setChecked(toolpathMode);

				updateModePillBtnStyle(toolpathMode);

				renderPreview(!toolpathMode, true);

			});

		}

		// Connect overlay Fit button to reset view

		if (fitChip) {

			QObject::connect(fitChip, &QPushButton::clicked, &dlg, [&]() {

				renderPreview(previewModeIndex == 0, false);

			});

		}



		// G-code panel (middle) - hidden, used by updateGcodeUi

		auto *gcodeContainerHidden = new QWidget(processBody);

		auto *gcodeLayout = new QVBoxLayout(gcodeContainerHidden);

		gcodeLayout->setContentsMargins(0, 0, 0, 0);

		gcodeLayout->setSpacing(6);

		auto *gcodeHeader = new QWidget(gcodeContainerHidden);

		auto *gcodeHeaderLayout = new QHBoxLayout(gcodeHeader);

		gcodeHeaderLayout->setContentsMargins(0, 0, 0, 0);

		gcodeHeaderLayout->setSpacing(6);

		gcodeHeaderLayout->addWidget(new QLabel("Generated G-code:", gcodeHeader));

		gcodeHeaderLayout->addStretch(1);

		auto *loadFullGcodeBtn = new QToolButton(gcodeHeader);

		loadFullGcodeBtn->setText("Load full G-code");

		loadFullGcodeBtn->setToolTip("Load the full G-code into the editor (may be slow for large files).");

		loadFullGcodeBtn->setVisible(false);

		gcodeHeaderLayout->addWidget(loadFullGcodeBtn);

		gcodeLayout->addWidget(gcodeHeader);

		auto *gcodeEdit = new QTextEdit(gcodeContainerHidden);

		gcodeEdit->setReadOnly(true);

		gcodeEdit->setLineWrapMode(QTextEdit::NoWrap);

		gcodeEdit->setPlainText("Loading G-code…");

		gcodeLayout->addWidget(gcodeEdit, 1);

		gcodeContainerHidden->setVisible(false);

		QObject::connect(loadFullGcodeBtn, &QToolButton::clicked, &dlg, [gcodeEdit, loadFullGcodeBtn, &gcodeActive]() {

			gcodeEdit->setPlainText(gcodeActive);

			loadFullGcodeBtn->setVisible(false);

		});

		updateGcodeUi = [gcodeEdit, loadFullGcodeBtn, &gcodeActive, &hugeGcode]() {

			if (hugeGcode) {

				gcodeEdit->setPlainText("G-code is large and was not loaded into the viewer. Click 'Load full G-code' to display it.");

				loadFullGcodeBtn->setVisible(true);

				return;

			}

			gcodeEdit->setPlainText(gcodeActive);

			loadFullGcodeBtn->setVisible(false);

		};

		QTimer::singleShot(0, &dlg, [updateGcodeUi]() {

			updateGcodeUi();

		});



		refreshTiledGcode = [&, updateGcodeUi]() {

			if (!tilingAvailable || !tilingBox->isChecked()) {

				gcodeActive = gcodeBase;

				warningsActive = warningsBase;

				previewCanvasWidthMm = lastGcodeSettings_.canvasWidthMm;

				previewCanvasHeightMm = lastGcodeSettings_.canvasHeightMm;

				previewInvertY = lastGcodeSettings_.invertY;

				hugeGcode = isHugeGcode(gcodeActive);

				if (updateWarningsUi) updateWarningsUi();

				if (updateGcodeUi) updateGcodeUi();

				previewBuilt = false;

				previewTruncated = false;

				segs.clear();

				const bool laserOnly = (previewModeIndex == 0);

				renderPreview(laserOnly, preserveViewOnRefresh);
				preserveViewOnRefresh = true;  // reset to default

				return;

			}

			const int col = std::max(0, tileColSpin->value() - 1);

			const int row = std::max(0, tileRowSpin->value() - 1);

			const QRectF tileRectScene = computeTileRectScene(col, row, tileWidthSpin->value(), tileHeightSpin->value(), tileOverlapSpin->value());

			laserapp::SvgDocument tileDoc = buildTiledExportDoc(tileRectScene, tileMarksCheck->isChecked(), tileMarkSizeSpin->value(), tileMarkOffsetSpin->value());

			laserapp::GcodeSettings tileSettings = exportSettings;

			tileSettings.canvasWidthMm = tileWidthSpin->value();

			tileSettings.canvasHeightMm = tileHeightSpin->value();

			laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(tileDoc, tileSettings);

			gcodeActive = res.gcode;

			warningsActive = res.warnings;

			previewCanvasWidthMm = tileSettings.canvasWidthMm;

			previewCanvasHeightMm = tileSettings.canvasHeightMm;

			previewInvertY = tileSettings.invertY;

			hugeGcode = isHugeGcode(gcodeActive);

			if (updateWarningsUi) updateWarningsUi();

			if (updateGcodeUi) updateGcodeUi();

			previewBuilt = false;

			previewTruncated = false;

			segs.clear();

			const bool laserOnly = (previewModeIndex == 0);

			renderPreview(laserOnly, false);

		};

		// Regenerate base G-code when Start From / Job Origin changes
		regenerateBaseGcode = [&]() {
			if (!hasExportDoc) return;
			qDebug() << "[regenerateBaseGcode] startFrom=" << int(exportSettings.startFrom)
				<< "useAbsolute=" << exportSettings.useAbsolute
				<< "jobOrigin=" << int(exportSettings.jobOrigin);

			// Show progress for optimization
			if (previewInfo && exportSettings.pathOptimizeMode != laserapp::PathOptimizeMode::Off) {
				previewInfo->setText("Optimizing G-code...");
				QCoreApplication::processEvents();  // Update UI immediately
			}

			laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, exportSettings);
			gcodeBase = res.gcode;
			warningsBase = res.warnings;
			lastGcodeSettings_.startFrom = exportSettings.startFrom;
			lastGcodeSettings_.jobOrigin = exportSettings.jobOrigin;
			lastGcodeSettings_.useAbsolute = true;
			lastGcodeSettings_.pathOptimizeMode = exportSettings.pathOptimizeMode;
			lastGcodeSettings_.rasterScanStrategy = exportSettings.rasterScanStrategy;
			lastGcodeSettings_.rasterFastBlankTravel = exportSettings.rasterFastBlankTravel;
			saveMachineType();
			preserveViewOnRefresh = false;  // fit view to new content after mode change

			// Clear progress message
			if (previewInfo) {
				previewInfo->setText("");
			}

			refreshTiledGcode();
		};

		// Connect Start From / Job Origin combo signals for live regeneration
		QObject::connect(startFromCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.startFrom = laserapp::StartFrom(startFromCombo->currentData().toInt());
			exportSettings.useAbsolute = true;
			const bool showOrigin = (exportSettings.startFrom != laserapp::StartFrom::AbsoluteCoords);
			jobOriginLabel->setVisible(showOrigin);
			jobOriginCombo->setVisible(showOrigin);
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(jobOriginCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.jobOrigin = laserapp::JobOrigin(jobOriginCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(pathOptCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.pathOptimizeMode = laserapp::PathOptimizeMode(pathOptCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(scanStratCombo, QOverload<int>::of(&QComboBox::activated), &dlg, [&](int) {
			exportSettings.rasterScanStrategy = laserapp::RasterScanStrategy(scanStratCombo->currentData().toInt());
			if (regenerateBaseGcode) regenerateBaseGcode();
		});

		QObject::connect(fastBlankCheck, &QCheckBox::toggled, &dlg, [&](bool checked) {
			exportSettings.rasterFastBlankTravel = checked;
			if (regenerateBaseGcode) regenerateBaseGcode();
		});



		if (tilingAvailable) {

			QObject::connect(tilingBox, &QGroupBox::toggled, &dlg, [&, updateTilingUi]() {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileOverlapSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarksCheck, &QCheckBox::toggled, &dlg, [&, updateTilingUi](bool) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarkSizeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileMarkOffsetSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&, updateTilingUi](double) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&, updateTilingUi](int) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&, updateTilingUi](int) {

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tilePrevBtn, &QToolButton::clicked, &dlg, [&, updateTilingUi]() {

				int col = tileColSpin->value();

				int row = tileRowSpin->value();

				if (col > 1) {

					col -= 1;

				} else if (row > 1) {

					row -= 1;

					col = tileColSpin->maximum();

				}

				tileColSpin->setValue(col);

				tileRowSpin->setValue(row);

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileNextBtn, &QToolButton::clicked, &dlg, [&, updateTilingUi]() {

				int col = tileColSpin->value();

				int row = tileRowSpin->value();

				if (col < tileColSpin->maximum()) {

					col += 1;

				} else if (row < tileRowSpin->maximum()) {

					row += 1;

					col = 1;

				}

				tileColSpin->setValue(col);

				tileRowSpin->setValue(row);

				updateTilingUi();

				if (refreshTiledGcode) refreshTiledGcode();

			});

			QObject::connect(tileExportAllBtn, &QPushButton::clicked, &dlg, [&, updateTilingUi]() {

				updateTilingUi();

				const QString basePath = QFileDialog::getSaveFileName(

					this,

					QStringLiteral("Export Tiled G-code"),

					QFileInfo(currentPath_).absolutePath(),

					QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

				if (basePath.isEmpty()) return;

				QFileInfo baseFi(basePath);

				const QString dirPath = baseFi.absolutePath();

				const QString baseName = baseFi.completeBaseName();

				const QString ext = baseFi.suffix().trimmed().isEmpty() ? QStringLiteral("gcode") : baseFi.suffix();

				const int cols = tileColSpin->maximum();

				const int rows = tileRowSpin->maximum();

				int exported = 0;

				for (int r = 0; r < rows; ++r) {

					for (int c = 0; c < cols; ++c) {

						const QRectF tileRectScene = computeTileRectScene(c, r, tileWidthSpin->value(), tileHeightSpin->value(), tileOverlapSpin->value());

						laserapp::SvgDocument tileDoc = buildTiledExportDoc(tileRectScene, tileMarksCheck->isChecked(), tileMarkSizeSpin->value(), tileMarkOffsetSpin->value());

						laserapp::GcodeSettings tileSettings = exportSettings;

						tileSettings.canvasWidthMm = tileWidthSpin->value();

						tileSettings.canvasHeightMm = tileHeightSpin->value();

						const laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(tileDoc, tileSettings);

						const QString outPath = QDir(dirPath).filePath(QStringLiteral("%1_r%2_c%3.%4").arg(baseName).arg(r + 1).arg(c + 1).arg(ext));

						QSaveFile file(outPath);

						if (!file.open(QIODevice::WriteOnly)) {

							QMessageBox::critical(this, QStringLiteral("Export Tiled G-code"), QStringLiteral("Failed to write file:\n%1").arg(outPath));

							return;

						}

						const QByteArray bytes = res.gcode.toUtf8();

						if (file.write(bytes) != bytes.size() || !file.commit()) {

							QMessageBox::critical(this, QStringLiteral("Export Tiled G-code"), QStringLiteral("Failed while writing file:\n%1").arg(outPath));

							return;

						}

						++exported;

					}

				}

				statusBar()->showMessage(QStringLiteral("Exported %1 tile(s).").arg(exported), 3000);

			});

		}



		// Helper functions for icons and button styling

		const QColor kIconIdle(0xCF, 0xD6, 0xE6);

		const QColor kIconGreen(0x39, 0xD3, 0x53);

		const QColor kIconRed(0xFF, 0x5C, 0x5C);

		const QColor kIconBlue(0x3D, 0xA5, 0xFF);



		auto makeIcon = [](const QString &path, const QColor &color) {

			QSvgRenderer renderer(path);

			const int target = 22; // biggest that fits comfortably in 28x28 buttons

			QSize src = renderer.defaultSize();

			if (!src.isValid()) src = QSize(20, 20);

			const double sx = double(target) / std::max(1, src.width());

			const double sy = double(target) / std::max(1, src.height());

			const double s = std::min(sx, sy);

			const int w = std::max(1, int(std::round(src.width() * s)));

			const int h = std::max(1, int(std::round(src.height() * s)));

			QPixmap pm(target, target);

			pm.fill(Qt::transparent);

			QPainter p(&pm);

			const QRectF bounds((target - w) * 0.5, (target - h) * 0.5, w, h);

			renderer.render(&p, bounds);

			p.setCompositionMode(QPainter::CompositionMode_SourceIn);

			p.fillRect(pm.rect(), color);

			p.end();

			return QIcon(pm);

		};

		auto setIconButtonStyle = [](QPushButton *btn, bool active) {

			btn->setFlat(true);

			btn->setCursor(Qt::PointingHandCursor);

			btn->setStyleSheet(active

				? "QPushButton { background: rgba(79,170,255,0.22); border: 1px solid rgba(79,170,255,0.55); border-radius: 6px; padding: 2px; }"

				: "QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.12); border-radius: 6px; padding: 2px; }");

		};



		// ========== TABBED CONTROL PANEL ==========

		// Contains tabs (Queue/Console/Jogging/G-code/Connection/Tiling)

		auto *controlPanel = new QWidget(processBody);

		controlPanel->setObjectName(QStringLiteral("processJobControlPanel"));

		controlPanel->setStyleSheet(QStringLiteral(

			"#processJobControlPanel { background: transparent; }"));

		controlPanel->setAutoFillBackground(false);
#ifdef Q_OS_ANDROID
		QScreen *screen = QGuiApplication::primaryScreen();
		QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
		panelHeight = qBound(260, int(avail.height() * 0.42), 420);
		controlPanel->setFixedHeight(panelHeight);
	}
#endif

	auto *controlPanelLayout = new QVBoxLayout(controlPanel);

#ifdef Q_OS_ANDROID
	controlPanelLayout->setContentsMargins(0, 4, 0, 10);
#else
	controlPanelLayout->setContentsMargins(0, 4, 0, 0);
#endif

	// Declare compartment widgets at broader scope
	QScrollArea *panelsScroll = nullptr;
	QWidget *panelsArea = nullptr;
	QBoxLayout *panelsAreaLayout = nullptr;

#ifdef Q_OS_ANDROID
		panelsScroll = new QScrollArea(controlPanel);
		panelsScroll->setWidgetResizable(true);
		panelsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		panelsScroll->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		if (panelHeight > 0) {
			panelsScroll->setMinimumHeight(qMax(160, panelHeight - 70));
		}
		panelsArea = new QWidget(panelsScroll);
		panelsArea->setStyleSheet("background: transparent;");
		panelsArea->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsArea->setAutoFillBackground(false);
		panelsAreaLayout = new QVBoxLayout(panelsArea);  // vertical on Android
		panelsAreaLayout->setContentsMargins(4, 0, 4, 4);
		panelsAreaLayout->setSpacing(0);
		panelsAreaLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		panelsScroll->setWidget(panelsArea);
#else
		// Desktop: Use vertical layout like Android for consistent compartment stacking
		panelsScroll = new QScrollArea(controlPanel);
		panelsScroll->setWidgetResizable(true);
		panelsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		panelsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
		panelsScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		panelsScroll->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		
		panelsArea = new QWidget(panelsScroll);
		panelsArea->setStyleSheet("background: transparent;");
		panelsArea->setAttribute(Qt::WA_TranslucentBackground, true);
		panelsArea->setAutoFillBackground(false);
		
		panelsAreaLayout = new QVBoxLayout(panelsArea);  // vertical on desktop too
		panelsAreaLayout->setContentsMargins(8, 0, 8, 8);
		panelsAreaLayout->setSpacing(8);
		panelsAreaLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		
		panelsScroll->setWidget(panelsArea);
#endif



		// Container style helper

		auto containerStyle = QStringLiteral(

			"background: rgba(0,0,0,0.6); border: 1px solid rgba(79,170,255,0.25); border-radius: 10px;");



		// --- Queue Container ---

		auto *queueContainer = new QWidget(panelsArea);

		queueContainer->setStyleSheet(containerStyle);

		auto *queueContainerLayout = new QHBoxLayout(queueContainer);
#ifdef Q_OS_ANDROID
		queueContainerLayout->setContentsMargins(8, 6, 8, 6);
#else
		queueContainerLayout->setContentsMargins(12, 8, 12, 8);
#endif

		queueContainerLayout->setSpacing(10);



		auto *queueList = new QListWidget(queueContainer);

		queueList->setStyleSheet(QStringLiteral(

			"QListWidget { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); border-radius: 6px; color: #cfe3ff; }"

			"QListWidget::item { padding: 4px 8px; border-radius: 4px; font-size: 11px; }"

			"QListWidget::item:selected { background: rgba(79,170,255,0.25); }"

			"QListWidget::item:hover:!selected { background: rgba(255,255,255,0.05); }"));

		queueList->setMaximumHeight(55);
#ifdef Q_OS_ANDROID
		queueList->setMinimumWidth(0);
#else
		queueList->setMinimumWidth(200);
#endif



		auto *queueStatusLabel = new QLabel(queueContainer);

		queueStatusLabel->setStyleSheet(QStringLiteral("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }"));

		queueStatusLabel->setText("Queue empty");

		queueContainerLayout->addWidget(queueList, 1);

		queueContainerLayout->addWidget(queueStatusLabel);

		queueContainer->hide();



		// --- Console Container ---

		auto *consoleContainer = new QWidget(panelsArea);

		consoleContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *consoleContainerLayout = new QVBoxLayout(consoleContainer);
		consoleContainerLayout->setContentsMargins(8, 6, 8, 6);
		consoleContainerLayout->setSpacing(4);
#else
		auto *consoleContainerLayout = new QHBoxLayout(consoleContainer);

		consoleContainerLayout->setContentsMargins(12, 8, 12, 8);

		consoleContainerLayout->setSpacing(8);
#endif



		auto *consoleOutput = new QPlainTextEdit(consoleContainer);

		consoleOutput->setReadOnly(true);
#ifdef Q_OS_ANDROID
		consoleOutput->setMinimumHeight(130);
		consoleOutput->setMaximumHeight(220);
		consoleOutput->setMinimumWidth(0);
#else
		consoleOutput->setMaximumHeight(55);

		consoleOutput->setMinimumWidth(250);
#endif

		consoleOutput->setStyleSheet(QStringLiteral(

			"QPlainTextEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 11px; padding: 4px; }"));



			auto updateConsole = [this, consoleOutput]() {

			if (grblConsoleLogMini_) {

				QString text = grblConsoleLogMini_->toPlainText();

				QStringList lines = text.split('\n');

				if (lines.size() > 120) lines = lines.mid(lines.size() - 120);

				consoleOutput->setPlainText(lines.join('\n'));

				consoleOutput->verticalScrollBar()->setValue(consoleOutput->verticalScrollBar()->maximum());

			}

		};

		auto *consoleUpdateTimer = new QTimer(&dlg);

		consoleUpdateTimer->setInterval(500);

		connect(consoleUpdateTimer, &QTimer::timeout, &dlg, updateConsole);

		consoleUpdateTimer->start();



		auto *consoleInputCol = new QVBoxLayout();

		consoleInputCol->setSpacing(4);

		auto *consoleInput = new QLineEdit(consoleContainer);

		consoleInput->setPlaceholderText("GRBL command...");

		consoleInput->setFixedHeight(28);
#ifdef Q_OS_ANDROID
		consoleInput->setMinimumWidth(0);
#else
		consoleInput->setMinimumWidth(150);
#endif

		consoleInput->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 11px; }"

			"QLineEdit:focus { border-color: rgba(79,170,255,0.5); }"));

		auto *sendCmdBtn = new QPushButton("Send", consoleContainer);

		sendCmdBtn->setFixedHeight(28);

		sendCmdBtn->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(sendCmdBtn, &QPushButton::clicked, this, [this, consoleInput]() {

			QString cmd = consoleInput->text().trimmed();

			if (!cmd.isEmpty()) { grbl_.sendImmediateLine(cmd); consoleInput->clear(); }

		});

		connect(consoleInput, &QLineEdit::returnPressed, sendCmdBtn, &QPushButton::click);

		consoleInputCol->addWidget(consoleInput);

		consoleInputCol->addWidget(sendCmdBtn);

		consoleContainerLayout->addWidget(consoleOutput, 1);

		consoleContainerLayout->addLayout(consoleInputCol);

		consoleContainer->hide();



		QLineEdit *wifiHostTab = nullptr;

		QSpinBox *wifiPortTab = nullptr;



		const bool useJogOverlay = true;

		// --- Jogging Container ---

		auto *jogContainer = new QWidget(panelsArea);

		jogContainer->setStyleSheet(containerStyle);
	jogContainer->setMinimumHeight(220);
	jogContainer->setStyleSheet(containerStyle);
	jogContainer->setMinimumHeight(220);
	auto *jogOuterLayout = new QVBoxLayout(jogContainer);
	jogOuterLayout->setContentsMargins(10, 8, 10, 8);
	jogOuterLayout->setSpacing(8);
	auto *jogContainerLayout = new QHBoxLayout();  // for settings row
	jogContainerLayout->setContentsMargins(0, 0, 0, 0);

	auto *jogSettingsRow = new QHBoxLayout();

	jogSettingsRow->setSpacing(6);

	auto *stepLabel = new QLabel("Step:", jogContainer);

		stepLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		jogSettingsRow->addWidget(stepLabel);

		auto *jogStepCombo = new QComboBox(jogContainer);

		jogStepCombo->setFixedHeight(26);

		jogStepCombo->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));

		jogStepCombo->addItem("0.1 mm", 0.1);

		jogStepCombo->addItem("1 mm", 1.0);

		jogStepCombo->addItem("10 mm", 10.0);

		jogStepCombo->addItem("50 mm", 50.0);

		jogStepCombo->setCurrentIndex(2);

		jogSettingsRow->addWidget(jogStepCombo);

		jogSettingsRow->addSpacing(10);

		auto *speedLabel = new QLabel("Speed:", jogContainer);

		speedLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		jogSettingsRow->addWidget(speedLabel);

		auto *jogSpeedSpin = new QSpinBox(jogContainer);

		jogSpeedSpin->setRange(100, 10000);

		jogSpeedSpin->setValue(2000);

		jogSpeedSpin->setSuffix(" mm/min");

		jogSpeedSpin->setFixedHeight(26);

		jogSpeedSpin->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));

		jogSettingsRow->addWidget(jogSpeedSpin);

		// No manual checkbox - jogging automatically uses the active controller's protocol

		jogContainerLayout->addLayout(jogSettingsRow);

	// D-pad layout: settings row on top, arrow grid below, Z buttons to the right
	auto *jogSettingsWidget = new QWidget(jogContainer);
	jogSettingsWidget->setLayout(jogContainerLayout); // settings row inside
	jogOuterLayout->addWidget(jogSettingsWidget);


	auto makeJogBtn = [&](const QString &arrow, const QString &tooltip) {
		auto *btn = new QPushButton(arrow, jogContainer);
		btn->setFixedSize(48, 48);

			btn->setToolTip(tooltip);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

				"border-radius: 8px; color: #7dd3fc; font-size: 18px; font-weight: bold; }"

				"QPushButton:hover { background: rgba(79,170,255,0.35); border-color: rgba(79,170,255,0.6); }"

				"QPushButton:pressed { background: rgba(79,170,255,0.5); }"));

			return btn;

		};



		auto *jogXMinus = makeJogBtn("◀", "X−");

		auto *jogXPlus = makeJogBtn("▶", "X+");

		auto *jogYMinus = makeJogBtn("▼", "Y−");

		auto *jogYPlus = makeJogBtn("▲", "Y+");

		auto *jogZMinus = makeJogBtn("−", "Z−");

		auto *jogZPlus = makeJogBtn("+", "Z+");

		auto *jogHome = new QPushButton("⌂", jogContainer);
		jogHome->setFixedSize(48, 48);

		jogHome->setToolTip("Go to origin (0,0)");

		jogHome->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(57,211,83,0.25); border: 1px solid rgba(57,211,83,0.5); "

			"border-radius: 8px; color: #79f0b0; font-size: 18px; font-weight: bold; }"

			"QPushButton:hover { background: rgba(57,211,83,0.4); }"

			"QPushButton:pressed { background: rgba(57,211,83,0.55); }"));



		// D-pad cross layout:   [▲]
		//                  [◀] [⌂] [▶]     Z: [−] [+]
		//                       [▼]
		auto *jogBtnArea = new QHBoxLayout();
		jogBtnArea->setSpacing(12);
		jogBtnArea->setAlignment(Qt::AlignHCenter);

		auto *dpadGrid = new QGridLayout();
		dpadGrid->setSpacing(4);
		dpadGrid->addWidget(jogYPlus, 0, 1, Qt::AlignCenter);   // ▲ top
		dpadGrid->addWidget(jogXMinus, 1, 0, Qt::AlignCenter);  // ◀ left
		dpadGrid->addWidget(jogHome, 1, 1, Qt::AlignCenter);    // ⌂ center
		dpadGrid->addWidget(jogXPlus, 1, 2, Qt::AlignCenter);   // ▶ right
		dpadGrid->addWidget(jogYMinus, 2, 1, Qt::AlignCenter);  // ▼ bottom
		jogBtnArea->addLayout(dpadGrid);

		auto *zCol = new QVBoxLayout();
		zCol->setSpacing(4);
		auto *zLabel = new QLabel("Z:", jogContainer);
		zLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 12px; background: transparent; }");
		zLabel->setAlignment(Qt::AlignCenter);
		zCol->addWidget(zLabel);
		zCol->addWidget(jogZPlus);
		zCol->addWidget(jogZMinus);
		jogBtnArea->addLayout(zCol);
		jogBtnArea->addStretch(1);
		jogOuterLayout->addLayout(jogBtnArea);


		if (grblJogStepCombo_) {

			connect(jogStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, jogStepCombo]() {

				if (grblJogStepCombo_) {

					int idx = jogStepCombo->currentIndex();

					if (idx >= 0 && idx < grblJogStepCombo_->count()) grblJogStepCombo_->setCurrentIndex(idx);

				}

			});

		}

		if (grblJogFeedSpin_) {

			connect(jogSpeedSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

				if (grblJogFeedSpin_) grblJogFeedSpin_->setValue(val);

			});

		}



		// Helper for xTool Wi-Fi commands (only used when active machine prefers Wi-Fi)
		auto sendXtoolWifiCmd = [this, &wifiHostTab, &wifiPortTab](const QString &cmd, int timeoutMs, QString *errOut) -> bool {
			const QString host = wifiHostTab ? wifiHostTab->text().trimmed() : xtoolWifiHost_.trimmed();
			const int port = std::clamp(wifiPortTab ? wifiPortTab->value() : xtoolWifiPort_, 1, 65535);

			if (host.isEmpty()) {
				if (errOut) *errOut = "Missing xTool Wi-Fi host";
				return false;
			}

			const QUrl base(QStringLiteral("http://%1:%2").arg(host).arg(port));
			const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
			const QByteArray r = network_helpers::httpPostPlain(base.resolved(QUrl(QStringLiteral("/cmd"))), payload, timeoutMs, errOut);
			return !r.isEmpty() || (errOut && errOut->isEmpty());
		};



		auto doJog = [this, jogStepCombo, jogSpeedSpin, sendXtoolWifiCmd](const QString &axis, int dir) {
			const double step = jogStepCombo->currentData().toDouble();
			const int feed = jogSpeedSpin->value();
			auto fmt = [](double v) { return QString::number(v, 'f', 3); };

			// Automatically route to the active controller based on machine profile
			const SendMethod method = activeMachinePreferredSendMethod();
			
			if (method == SendMethod::XtoolWifi) {
				// Use xTool Wi-Fi HTTP API for jogging
				QString err;
				const QString delta = fmt(step * dir);
				const QString moveCmd = QStringLiteral("G0 %1%2").arg(axis).arg(delta);

				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				err.clear();

				if (!sendXtoolWifiCmd(QStringLiteral("G91"), 3000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 2500);
					return;
				}

				err.clear();
				if (!sendXtoolWifiCmd(QStringLiteral("G21"), 3000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 2500);
					return;
				}

				err.clear();
				if (!sendXtoolWifiCmd(moveCmd, 4000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi jog failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 2500);
					return;
				}

				err.clear();
				(void)sendXtoolWifiCmd(QStringLiteral("G90"), 3000, &err);
				return;
			}

			// Try active controller's jog method
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->hasCapability(laserapp::ControllerCap::Jogging)) {
						// Convert axis string to delta values
						double dx = 0, dy = 0, dz = 0;
						const double delta = step * dir;
						if (axis == "X") dx = delta;
						else if (axis == "Y") dy = delta;
						else if (axis == "Z") dz = delta;
						
						if (ctrl->jog(dx, dy, dz, static_cast<double>(feed))) {
							// Success
							return;
						}
					}
				}
			}

			// Fallback to GRBL serial for jogging
			const QString cmd = QStringLiteral("$J=G91 G21 %1%2 F%3").arg(axis).arg(fmt(step * dir)).arg(feed);
			grbl_.sendImmediateLine(cmd);
		};

		connect(jogXPlus, &QPushButton::clicked, this, [doJog]() { doJog("X", 1); });

		connect(jogXMinus, &QPushButton::clicked, this, [doJog]() { doJog("X", -1); });

		connect(jogYPlus, &QPushButton::clicked, this, [doJog]() { doJog("Y", 1); });

		connect(jogYMinus, &QPushButton::clicked, this, [doJog]() { doJog("Y", -1); });

		connect(jogZPlus, &QPushButton::clicked, this, [doJog]() { doJog("Z", 1); });

		connect(jogZMinus, &QPushButton::clicked, this, [doJog]() { doJog("Z", -1); });

		connect(jogHome, &QPushButton::clicked, this, [this, sendXtoolWifiCmd]() {
			// Automatically route to the active controller based on machine profile
			const SendMethod method = activeMachinePreferredSendMethod();
			
			if (method == SendMethod::XtoolWifi) {
				// Use xTool Wi-Fi HTTP API for homing
				QString err;
				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				err.clear();

				if (!sendXtoolWifiCmd(QStringLiteral("$H"), 60000, &err)) {
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi home failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 2500);
					return;
				}

				err.clear();
				(void)sendXtoolWifiCmd(QStringLiteral("$X"), 3000, &err);
				return;
			}

			// Try active controller's home method
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->home()) {
						statusBar()->showMessage(QString("%1: Homing...").arg(ctrl->displayName()), 2500);
						return;
					}
				}
			}

			// Fallback to GRBL serial
			grbl_.sendImmediateLine(QStringLiteral("$H"));
		});

		jogContainer->hide();



		// --- G-code Container ---

		auto *gcodeContainer = new QWidget(panelsArea);

		gcodeContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *gcodeContainerLayout = new QVBoxLayout(gcodeContainer);
		gcodeContainerLayout->setContentsMargins(8, 6, 8, 6);
		gcodeContainerLayout->setSpacing(4);
#else
		auto *gcodeContainerLayout = new QHBoxLayout(gcodeContainer);

		gcodeContainerLayout->setContentsMargins(12, 8, 12, 8);

		gcodeContainerLayout->setSpacing(10);
#endif



		auto *gcodeInfoLabel = new QLabel(gcodeContainer);

		gcodeInfoLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		gcodeInfoLabel->setText("G-code preview");

		auto *gcodeTabEdit = new QPlainTextEdit(gcodeContainer);

		gcodeTabEdit->setReadOnly(true);
#ifdef Q_OS_ANDROID
		gcodeTabEdit->setMinimumHeight(140);
		gcodeTabEdit->setMaximumHeight(220);
		gcodeTabEdit->setMinimumWidth(0);
#else
		gcodeTabEdit->setMaximumHeight(55);

		gcodeTabEdit->setMinimumWidth(300);
#endif

		gcodeTabEdit->setStyleSheet(QStringLiteral(

			"QPlainTextEdit { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 11px; padding: 4px; }"));

		auto updateGcodeTabEdit = [gcodeTabEdit, gcodeInfoLabel, &gcodeActive]() {

			if (!gcodeActive.isEmpty()) {

				QStringList lines = gcodeActive.split('\n');

				int lineCount = lines.size();

				if (lineCount > 60) {

					lines = lines.mid(0, 24) + QStringList{"...", QString("(%1 lines total)").arg(lineCount), "..."} + lines.mid(lineCount - 18);

				}

				gcodeTabEdit->setPlainText(lines.join('\n'));

				gcodeInfoLabel->setText(QString("%1 lines").arg(lineCount));

			} else {

				gcodeTabEdit->setPlainText("G-code will appear here...");

				gcodeInfoLabel->setText("Waiting for G-code");

			}

		};

		auto *gcodeUpdateTimer = new QTimer(&dlg);

		gcodeUpdateTimer->setInterval(1000);

		connect(gcodeUpdateTimer, &QTimer::timeout, &dlg, updateGcodeTabEdit);

		gcodeUpdateTimer->start();

		updateGcodeTabEdit();

		gcodeContainerLayout->addWidget(gcodeInfoLabel);

		gcodeContainerLayout->addWidget(gcodeTabEdit, 1);

		gcodeContainer->hide();



		// --- Connection Container ---
#ifdef Q_OS_ANDROID
		// On Android: vertical layout — serial row on top, WiFi row below
		auto *connContainer = new QWidget(panelsArea);
		connContainer->setStyleSheet(containerStyle);
		auto *connOuterLayout = new QVBoxLayout(connContainer);
		connOuterLayout->setContentsMargins(10, 6, 10, 6);
		connOuterLayout->setSpacing(6);
		auto *connSerialRow = new QWidget(connContainer);
		auto *connContainerLayout = new QHBoxLayout(connSerialRow);
		connContainerLayout->setContentsMargins(0, 0, 0, 0);
		connContainerLayout->setSpacing(6);
		auto *connPanel = connContainer;  // outer widget for show/hide/toggle
#else
		auto *connContainer = new QWidget(panelsArea);

		connContainer->setStyleSheet(containerStyle);

		auto *connContainerLayout = new QHBoxLayout(connContainer);

		connContainerLayout->setContentsMargins(12, 8, 12, 8);

		connContainerLayout->setSpacing(10);
		auto *connPanel = connContainer;  // outer widget for show/hide/toggle
#endif



		auto *connLabel = new QLabel("Port:", connContainer);

		connLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		connContainerLayout->addWidget(connLabel);



		auto *portComboTab = new QComboBox(connContainer);

		portComboTab->setFixedHeight(28);

		portComboTab->setMinimumWidth(120);

		portComboTab->setEditable(true);

		portComboTab->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; color: #e6f0ff; }"));

		if (grblPortCombo_) {

			for (int i = 0; i < grblPortCombo_->count(); ++i) portComboTab->addItem(grblPortCombo_->itemText(i));

			portComboTab->setCurrentText(grblPortCombo_->currentText());

			connect(portComboTab, &QComboBox::currentTextChanged, grblPortCombo_, &QComboBox::setCurrentText);

			connect(grblPortCombo_, &QComboBox::currentTextChanged, portComboTab, &QComboBox::setCurrentText);

		}

		connContainerLayout->addWidget(portComboTab);



		auto *baudLabel = new QLabel("Baud:", connContainer);

		baudLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		connContainerLayout->addWidget(baudLabel);



		auto *baudComboTab = new QComboBox(connContainer);

		baudComboTab->setFixedHeight(28);

		baudComboTab->setMinimumWidth(90);

		baudComboTab->setStyleSheet(portComboTab->styleSheet());

		baudComboTab->addItems({"9600", "19200", "38400", "57600", "115200", "230400", "250000"});

		baudComboTab->setCurrentText("115200");

		if (grblBaudCombo_) {

			baudComboTab->setCurrentText(grblBaudCombo_->currentText());

			connect(baudComboTab, &QComboBox::currentTextChanged, grblBaudCombo_, &QComboBox::setCurrentText);

			connect(grblBaudCombo_, &QComboBox::currentTextChanged, baudComboTab, &QComboBox::setCurrentText);

		}

		connContainerLayout->addWidget(baudComboTab);



		auto *connectBtnTab = new QPushButton("Connect", connContainer);

		connectBtnTab->setFixedHeight(28);

		connectBtnTab->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 16px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(connectBtnTab, &QPushButton::clicked, this, [this]() { if (grblConnectButton_) grblConnectButton_->click(); });



		auto *disconnectBtnTab = new QPushButton("Disconnect", connContainer);

		disconnectBtnTab->setFixedHeight(28);

		disconnectBtnTab->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(255,100,100,0.15); border: 1px solid rgba(255,100,100,0.3); "

			"border-radius: 5px; padding: 4px 16px; color: #ff9a9a; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(255,100,100,0.25); color: #ffb8b8; }"));

		connect(disconnectBtnTab, &QPushButton::clicked, this, [this]() { if (grblDisconnectButton_) grblDisconnectButton_->click(); });



		auto *connStatusDisplay = new QLabel(connContainer);

		connStatusDisplay->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto updateConnStatusDisplay = [this, connStatusDisplay, connectBtnTab, disconnectBtnTab]() {

			bool conn = grbl_.isConnected();

			connStatusDisplay->setText(conn ? "● Connected" : "○ Disconnected");

			connStatusDisplay->setStyleSheet(conn

				? "QLabel { color: #81c784; font-size: 11px; background: transparent; }"

				: "QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			connectBtnTab->setVisible(!conn);

			disconnectBtnTab->setVisible(conn);

		};

		updateConnStatusDisplay();

		auto *connStatusDisplayTimer = new QTimer(&dlg);

		connStatusDisplayTimer->setInterval(500);

		connect(connStatusDisplayTimer, &QTimer::timeout, &dlg, updateConnStatusDisplay);

		connStatusDisplayTimer->start();



		connContainerLayout->addWidget(connectBtnTab);

		connContainerLayout->addWidget(disconnectBtnTab);

		connContainerLayout->addWidget(connStatusDisplay);

#ifdef Q_OS_ANDROID
		// On Android: serial row done, start WiFi row below
		connOuterLayout->addWidget(connSerialRow);
		auto *connWifiRow = new QWidget(connContainer);
		auto *connWifiLayout = new QHBoxLayout(connWifiRow);
		connWifiLayout->setContentsMargins(0, 0, 0, 0);
		connWifiLayout->setSpacing(6);
#else
		auto *connSep = new QFrame(connContainer);

		connSep->setFrameShape(QFrame::VLine);

		connSep->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

		connSep->setFixedWidth(1);

		connContainerLayout->addWidget(connSep);
#endif

		auto *wifiLabel = new QLabel(QStringLiteral("xTool Wi‑Fi:"), connContainer);

		wifiLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiLabel);
#else
		connContainerLayout->addWidget(wifiLabel);
#endif



		wifiHostTab = new QLineEdit(connContainer);

		wifiHostTab->setFixedHeight(28);

		wifiHostTab->setMinimumWidth(120);

		wifiHostTab->setPlaceholderText(QStringLiteral("192.168.0.80"));

		wifiHostTab->setText(xtoolWifiHost_);

		wifiHostTab->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"));
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiHostTab);
#else
		connContainerLayout->addWidget(wifiHostTab);
#endif



		wifiPortTab = new QSpinBox(connContainer);

		wifiPortTab->setFixedHeight(28);

		wifiPortTab->setRange(1, 65535);

		wifiPortTab->setValue(std::clamp(xtoolWifiPort_, 1, 65535));

		wifiPortTab->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 8px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiPortTab);
#else
		connContainerLayout->addWidget(wifiPortTab);
#endif



		auto updateWifiSettings = [this, wifiHostTab, wifiPortTab]() {

			xtoolWifiHost_ = wifiHostTab->text().trimmed();
			xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

			xtoolWifiPort_ = std::clamp(wifiPortTab->value(), 1, 65535);

			saveMachineType();

			pollXtoolWifiProgress();

		};

		connect(wifiHostTab, &QLineEdit::editingFinished, &dlg, updateWifiSettings);

		connect(wifiPortTab, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [updateWifiSettings](int) {

			updateWifiSettings();

		});



		auto *wifiTestBtn = new QPushButton(QStringLiteral("Test"), connContainer);

		wifiTestBtn->setFixedHeight(28);

		wifiTestBtn->setStyleSheet(QStringLiteral(

			"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

			"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		connect(wifiTestBtn, &QPushButton::clicked, &dlg, [this, wifiHostTab, wifiPortTab, updateWifiSettings]() {

			updateWifiSettings();

			const QString host = wifiHostTab->text().trimmed();

			const int port = std::clamp(wifiPortTab->value(), 1, 65535);

			if (host.isEmpty()) {

				QMessageBox::information(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Missing host. Enter the device IP first."));

				return;

			}

			QString err;

			const QUrl url(QStringLiteral("http://%1:%2/progress").arg(host).arg(port));

			const QByteArray r = network_helpers::httpGet(url, 2000, &err);

			if (r.isEmpty()) {

				QMessageBox::warning(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Test failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err));

				return;

			}

			QMessageBox::information(this, QStringLiteral("xTool Wi‑Fi"), QStringLiteral("Connection OK."));

		});
#ifdef Q_OS_ANDROID
		connWifiLayout->addWidget(wifiTestBtn);
		connOuterLayout->addWidget(connWifiRow);
#else
		connContainerLayout->addWidget(wifiTestBtn);
#endif
		connPanel->hide();

		// --- Machine Container ---

		auto *machineContainer = new QWidget(panelsArea);

		machineContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		auto *machineContainerLayout = new QVBoxLayout(machineContainer);
		machineContainerLayout->setContentsMargins(8, 6, 8, 6);
		machineContainerLayout->setSpacing(6);
#else
		auto *machineContainerLayout = new QHBoxLayout(machineContainer);

		machineContainerLayout->setContentsMargins(12, 8, 12, 8);

		machineContainerLayout->setSpacing(10);
#endif

		auto *machineList = new QListWidget(machineContainer);

		machineList->setSelectionMode(QAbstractItemView::SingleSelection);
#ifdef Q_OS_ANDROID
		machineList->setMinimumWidth(0);
		machineList->setMaximumHeight(70);
#else
		machineList->setMinimumWidth(220);

		machineList->setMaximumHeight(110);
#endif

		machineList->setStyleSheet(QStringLiteral(

			"QListWidget { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "

			"border-radius: 6px; color: #cfe3ff; }"

			"QListWidget::item { padding: 4px 8px; border-radius: 4px; font-size: 11px; }"

			"QListWidget::item:selected { background: rgba(79,170,255,0.25); }"));

		machineContainerLayout->addWidget(machineList);



		auto *machineDetails = new QWidget(machineContainer);

		auto *machineDetailsLayout = new QVBoxLayout(machineDetails);

		machineDetailsLayout->setContentsMargins(0, 0, 0, 0);

		machineDetailsLayout->setSpacing(6);



		auto *machineActiveRow = new QHBoxLayout();

		auto *machineActiveLabel = new QLabel(QStringLiteral("Active:"), machineDetails);

		machineActiveLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineActiveValue = new QLabel(machineDetails);

		machineActiveValue->setStyleSheet("QLabel { color: #e6f0ff; font-size: 11px; background: transparent; }");

		machineActiveRow->addWidget(machineActiveLabel);

		machineActiveRow->addWidget(machineActiveValue, 1);

		machineDetailsLayout->addLayout(machineActiveRow);



		auto *machineGrid = new QGridLayout();

		machineGrid->setContentsMargins(0, 0, 0, 0);

		machineGrid->setSpacing(6);



		auto *machineConnLabel = new QLabel(QStringLiteral("Connection"), machineDetails);

		machineConnLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineConnType = new QComboBox(machineDetails);

		machineConnType->setFixedHeight(26);

		machineConnType->addItem(QStringLiteral("Auto"), QStringLiteral("auto"));

		machineConnType->addItem(QStringLiteral("USB (GRBL)"), QStringLiteral("usb"));

		machineConnType->addItem(QStringLiteral("xTool Wi‑Fi"), QStringLiteral("wifi"));

		machineConnType->setStyleSheet(QStringLiteral(

			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));

		machineGrid->addWidget(machineConnLabel, 0, 0);

		machineGrid->addWidget(machineConnType, 0, 1);



		auto *machineSerialLabel = new QLabel(QStringLiteral("Serial"), machineDetails);

		machineSerialLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineSerialCombo = new QComboBox(machineDetails);

		machineSerialCombo->setEditable(true);

		machineSerialCombo->setFixedHeight(26);

#ifdef Q_OS_ANDROID
		machineSerialCombo->setMinimumWidth(0);
		machineSerialCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
#else
		machineSerialCombo->setMinimumWidth(140);
#endif

		machineSerialCombo->setStyleSheet(machineConnType->styleSheet());

		// Populate from system serial ports directly
		for (const auto &port : QSerialPortInfo::availablePorts()) {
			machineSerialCombo->addItem(port.portName());
		}
		// Also include any custom entries from the main port combo
		if (grblPortCombo_) {
			for (int i = 0; i < grblPortCombo_->count(); ++i) {
				const QString item = grblPortCombo_->itemText(i);
				if (machineSerialCombo->findText(item) < 0) {
					machineSerialCombo->addItem(item);
				}
			}
		}

		machineGrid->addWidget(machineSerialLabel, 1, 0);

		machineGrid->addWidget(machineSerialCombo, 1, 1);



		auto *machineWifiHostLabel = new QLabel(QStringLiteral("Wi‑Fi host"), machineDetails);

		machineWifiHostLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineWifiHost = new QLineEdit(machineDetails);

		machineWifiHost->setPlaceholderText(QStringLiteral("192.168.0.80"));

		machineWifiHost->setFixedHeight(26);

		machineWifiHost->setStyleSheet(QStringLiteral(

			"QLineEdit { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"));

		machineGrid->addWidget(machineWifiHostLabel, 2, 0);

		machineGrid->addWidget(machineWifiHost, 2, 1);



		auto *machineWifiPortLabel = new QLabel(QStringLiteral("Wi‑Fi port"), machineDetails);

		machineWifiPortLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

		auto *machineWifiPort = new QSpinBox(machineDetails);

		machineWifiPort->setRange(1, 65535);

		machineWifiPort->setFixedHeight(26);

		machineWifiPort->setValue(8080);

		machineWifiPort->setStyleSheet(QStringLiteral(

			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "

			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 11px; }"

			"QSpinBox::up-button, QSpinBox::down-button { width: 14px; }"));

		machineGrid->addWidget(machineWifiPortLabel, 3, 0);

		machineGrid->addWidget(machineWifiPort, 3, 1);



		machineDetailsLayout->addLayout(machineGrid);



		auto *machineBtnRow = new QHBoxLayout();

		auto *machineSaveBtn = new QPushButton(QStringLiteral("Save"), machineDetails);

		auto *machineConnectBtn = new QPushButton(QStringLiteral("Connect"), machineDetails);

		auto *machineDisconnectBtn = new QPushButton(QStringLiteral("Disconnect"), machineDetails);

		auto *machineNewBtn = new QPushButton(QStringLiteral("New…"), machineDetails);

		auto *machineEditBtn = new QPushButton(QStringLiteral("Edit Profiles…"), machineDetails);

		for (auto *btn : {machineSaveBtn, machineConnectBtn, machineDisconnectBtn, machineNewBtn, machineEditBtn}) {

			btn->setFixedHeight(28);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "

				"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 11px; }"

				"QPushButton:hover { background: rgba(79,170,255,0.35); color: #e6f0ff; }"));

		}

		machineBtnRow->addWidget(machineSaveBtn);

		machineBtnRow->addWidget(machineConnectBtn);

		machineBtnRow->addWidget(machineDisconnectBtn);

		machineBtnRow->addWidget(machineNewBtn);

		machineBtnRow->addWidget(machineEditBtn);

		machineBtnRow->addStretch(1);

		machineDetailsLayout->addLayout(machineBtnRow);



		machineContainerLayout->addWidget(machineDetails, 1);



		auto updateMachineActiveLabel = [this, machineActiveValue]() {

			const QString profile = ProfilesManager::instance().activeMachineName();

			const QString type = machineTypeDisplayName(machineType_);

			machineActiveValue->setText(profile.trimmed().isEmpty() ? type : QStringLiteral("%1 (%2)").arg(profile, type));

		};



		auto loadMachineDetails = [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, updateMachineActiveLabel]() {

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			const auto mp = ProfilesManager::instance().machineByName(name);

			const bool hasMachine = !mp.name.trimmed().isEmpty();

			machineConnType->setEnabled(hasMachine);

			machineSerialCombo->setEnabled(hasMachine);

			machineWifiHost->setEnabled(hasMachine);

			machineWifiPort->setEnabled(hasMachine);

			if (!hasMachine) {

				updateMachineActiveLabel();

				return;

			}

			const QJsonObject ex = mp.extras;

			const QString connType = ex.value(QStringLiteral("connectionType")).toString(QStringLiteral("auto")).trimmed().toLower();

			const int connIdx = machineConnType->findData(connType);

			machineConnType->setCurrentIndex(connIdx >= 0 ? connIdx : 0);

			machineSerialCombo->setCurrentText(mp.serialPort);

			machineWifiHost->setText(ex.value(QStringLiteral("wifiHost")).toString().trimmed());

			machineWifiPort->setValue(std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535));

			updateMachineActiveLabel();

		};



		auto refreshMachineList = [this, machineList, loadMachineDetails, updateMachineActiveLabel]() {

			const QString keep = machineList->currentItem() ? machineList->currentItem()->data(Qt::UserRole).toString() : QString();

			machineList->clear();

			QVector<ProfilesManager::MachineProfile> machines = ProfilesManager::instance().machines();

			std::sort(machines.begin(), machines.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			const QString active = ProfilesManager::instance().activeMachineName();

			int selectRow = -1;

			for (int i = 0; i < machines.size(); ++i) {

				const auto &mp = machines[i];

				if (mp.name.trimmed().isEmpty()) continue;

				auto *item = new QListWidgetItem(mp.name, machineList);

				item->setData(Qt::UserRole, mp.name);

				if (mp.name == active) {

					const bool grblOk = grbl_.isConnected();

					const bool wifiOk = xtoolWifiStatusLabel_ && xtoolWifiStatusLabel_->isVisible()

						&& !xtoolWifiStatusLabel_->text().contains(QStringLiteral("offline"), Qt::CaseInsensitive);

					if (grblOk || wifiOk) {

						item->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

					} else {

						item->setIcon(neonIcon(QStyle::SP_MessageBoxWarning));

					}

				}

				if (!keep.isEmpty() && mp.name == keep) selectRow = machineList->count() - 1;

				if (keep.isEmpty() && selectRow < 0 && mp.name == active) selectRow = machineList->count() - 1;

			}

			if (machineList->count() > 0) {

				if (selectRow < 0) selectRow = 0;

				machineList->setCurrentRow(selectRow);

			}

			updateMachineActiveLabel();

			loadMachineDetails();

		};



		auto saveMachineEdits = [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, refreshMachineList]() -> bool {

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			if (name.trimmed().isEmpty()) return false;

			auto mp = ProfilesManager::instance().machineByName(name);

			if (mp.name.trimmed().isEmpty()) return false;

			mp.serialPort = machineSerialCombo->currentText().trimmed();

			QJsonObject ex = mp.extras;

			ex.insert(QStringLiteral("connectionType"), machineConnType->currentData().toString());

			ex.insert(QStringLiteral("wifiHost"), machineWifiHost->text().trimmed());

			ex.insert(QStringLiteral("wifiPort"), machineWifiPort->value());

			mp.extras = ex;

			if (!ProfilesManager::instance().updateMachine(name, mp)) {

				QMessageBox::warning(this, QStringLiteral("Machine Profiles"), QStringLiteral("Failed to update machine profile."));

				return false;

			}

			refreshMachineList();

			return true;

		};



		connect(machineList, &QListWidget::currentRowChanged, &dlg, [loadMachineDetails](int) {

			loadMachineDetails();

		});

		connect(machineSaveBtn, &QPushButton::clicked, &dlg, [saveMachineEdits]() {

			saveMachineEdits();

		});

		connect(machineEditBtn, &QPushButton::clicked, this, [this]() {
			if (compartmentManager_ && machineManagerCompartment_) {
				compartmentManager_->setCompartmentVisible("MachineManager", true);
				machineManagerCompartment_->raise();
				return;
			}
			if (selectMachineAction_) selectMachineAction_->trigger();
		});

		connect(machineNewBtn, &QPushButton::clicked, this, [this]() {
			if (compartmentManager_ && machineManagerCompartment_) {
				compartmentManager_->setCompartmentVisible("MachineManager", true);
				machineManagerCompartment_->raise();
				return;
			}
			if (selectMachineAction_) selectMachineAction_->trigger();
		});

		connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, &dlg, [refreshMachineList]() {

			refreshMachineList();

		});



		connect(machineConnectBtn, &QPushButton::clicked, &dlg, [this, machineList, machineConnType, machineSerialCombo, machineWifiHost, machineWifiPort, saveMachineEdits, refreshMachineList, &wifiHostTab, &wifiPortTab]() {

			if (!saveMachineEdits()) return;

			auto *item = machineList->currentItem();

			const QString name = item ? item->data(Qt::UserRole).toString() : QString();

			if (name.trimmed().isEmpty()) return;

			applyMachineProfileToCurrentSettings(name);

			refreshMachineList();

			const QString connType = machineConnType->currentData().toString();

			const QString serial = machineSerialCombo->currentText().trimmed();

			const QString wifiHost = machineWifiHost->text().trimmed();

			const int wifiPort = std::clamp(machineWifiPort->value(), 1, 65535);

			const bool wantUsb = (connType == QStringLiteral("usb")) || (connType == QStringLiteral("auto") && !serial.isEmpty());

			const bool wantWifi = (connType == QStringLiteral("wifi")) || (connType == QStringLiteral("auto") && !wifiHost.isEmpty());

			if (wantUsb && grblPortCombo_) {

				grblPortCombo_->setCurrentText(serial);

				if (grblConnectButton_) grblConnectButton_->click();

			}

			if (wantWifi) {

				xtoolWifiHost_ = wifiHost;
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

				xtoolWifiPort_ = wifiPort;

				saveMachineType();

				if (wifiHostTab) wifiHostTab->setText(xtoolWifiHost_);

				if (wifiPortTab) wifiPortTab->setValue(xtoolWifiPort_);

				QString err;

				const QUrl url(QStringLiteral("http://%1:%2/progress").arg(xtoolWifiHost_).arg(xtoolWifiPort_));

				const QByteArray r = network_helpers::httpGet(url, 2000, &err);

				if (r.isEmpty()) {

					xtoolWifiConnected_ = false;
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi connect failed: %1").arg(err.isEmpty() ? QStringLiteral("No response") : err), 3000);

				} else {

					xtoolWifiConnected_ = true;
					statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi connected."), 2000);

				}

				updateMachineManagerConnectionStatus();
				updateMachineStatus();
				probeXtoolWifiConnection();

			}

		});

		connect(machineDisconnectBtn, &QPushButton::clicked, &dlg, [this, machineConnType]() {

			const QString connType = machineConnType->currentData().toString();

			if (connType == QStringLiteral("usb") || connType == QStringLiteral("auto")) {

				if (grblDisconnectButton_) grblDisconnectButton_->click();

			}

			if (connType == QStringLiteral("wifi") || connType == QStringLiteral("auto")) {

				statusBar()->showMessage(QStringLiteral("xTool Wi‑Fi disconnected (stateless)."), 2000);

				pollXtoolWifiProgress();

			}

		});



		refreshMachineList();

		updateMachineActiveLabel();

		auto *machineLabelTimer = new QTimer(&dlg);

		machineLabelTimer->setInterval(1000);

		connect(machineLabelTimer, &QTimer::timeout, &dlg, updateMachineActiveLabel);

		machineLabelTimer->start();



		machineContainer->hide();



		// --- Send Container ---

		auto *sendContainer = new QWidget(panelsArea);

		sendContainer->setStyleSheet(containerStyle);
#ifdef Q_OS_ANDROID
		sendContainer->setMinimumHeight(140);
		auto *sendContainerLayout = new QVBoxLayout(sendContainer);
		sendContainerLayout->setContentsMargins(6, 4, 6, 4);
		sendContainerLayout->setSpacing(6);
#else
		auto *sendContainerLayout = new QHBoxLayout(sendContainer);
		sendContainerLayout->setContentsMargins(12, 8, 12, 8);
		sendContainerLayout->setSpacing(10);
#endif



		auto *frameBtnTab = new QToolButton(sendContainer);

		frameBtnTab->setText(QStringLiteral("Frame"));

		frameBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		frameBtnTab->setToolTip(QStringLiteral("Frame the job boundary on the active machine"));

		frameBtnTab->setFixedHeight(32);

		frameBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.15); "

			"border-radius: 6px; padding: 4px 14px; color: #cfe3ff; font-size: 12px; }"

			"QToolButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.4); }"));

		connect(frameBtnTab, &QToolButton::clicked, this, [this]() {

			frameActiveMachine();

		});

		auto *frameOutlineBtnTab = new QToolButton(sendContainer);

		frameOutlineBtnTab->setText(QStringLiteral("Frame Outline"));

		frameOutlineBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		frameOutlineBtnTab->setToolTip(QStringLiteral("Frame the actual shape outlines/silhouettes"));

		frameOutlineBtnTab->setFixedHeight(32);

		frameOutlineBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.15); "

			"border-radius: 6px; padding: 4px 14px; color: #cfe3ff; font-size: 12px; }"

			"QToolButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.4); }"));

		connect(frameOutlineBtnTab, &QToolButton::clicked, this, [this]() {

			enqueueFrameOutline();

		});



		auto *sendMenuBtnTab = new QToolButton(sendContainer);

		sendMenuBtnTab->setText("Send ▾");

		sendMenuBtnTab->setToolButtonStyle(Qt::ToolButtonTextOnly);

		sendMenuBtnTab->setPopupMode(QToolButton::MenuButtonPopup);

		sendMenuBtnTab->setFixedHeight(32);

		sendMenuBtnTab->setStyleSheet(QStringLiteral(

			"QToolButton { background: rgba(56,189,248,0.25); border: 1px solid rgba(56,189,248,0.5); "

			"border-radius: 6px; padding: 4px 18px; color: #7dd3fc; font-weight: 600; font-size: 12px; }"

			"QToolButton:hover { background: rgba(56,189,248,0.4); color: #e6f0ff; }"

			"QToolButton::menu-button { border: none; width: 20px; }"

			"QToolButton::menu-arrow { image: none; }"));



		auto *sendMenuTab = new QMenu(sendMenuBtnTab);

		sendMenuTab->setStyleSheet(

			"QMenu { background: #1a1f2a; border: 1px solid rgba(255,255,255,0.15); border-radius: 8px; padding: 4px; }"

			"QMenu::item { padding: 8px 16px; color: #e6f0ff; border-radius: 4px; }"

			"QMenu::item:selected { background: rgba(79,170,255,0.45); color: white; }");

		QAction *sendNowTab = sendMenuTab->addAction("Send");

		QAction *queueActionTab = sendMenuTab->addAction("Queue to GRBL");

		sendMenuTab->addSeparator();

		QAction *sendXtoolTab = sendMenuTab->addAction("Send to xTool Wi-Fi...");

		sendMenuTab->addSeparator();

		auto *wifiStartGroup = new QActionGroup(sendMenuTab);

		wifiStartGroup->setExclusive(true);

		QAction *wifiStartStream = sendMenuTab->addAction(QStringLiteral("Wi-Fi start: Stream (auto-start)"));

		wifiStartStream->setCheckable(true);

		QAction *wifiStartUploadOnly = sendMenuTab->addAction(QStringLiteral("Wi-Fi start: Upload only (press Start)"));

		wifiStartUploadOnly->setCheckable(true);

		wifiStartGroup->addAction(wifiStartStream);

		wifiStartGroup->addAction(wifiStartUploadOnly);

		(xtoolWifiStartMode_ == 1 ? wifiStartUploadOnly : wifiStartStream)->setChecked(true);

		QAction *saveGcodeTab = sendMenuTab->addAction("Save G-code...");

		sendMenuBtnTab->setMenu(sendMenuTab);

		sendMenuBtnTab->setDefaultAction(sendNowTab);

#ifdef Q_OS_ANDROID
		for (auto *btn : {frameBtnTab, frameOutlineBtnTab, sendMenuBtnTab}) {
			btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		}
		auto *sendTopRow = new QHBoxLayout();
		sendTopRow->setSpacing(4);
		sendTopRow->addWidget(frameBtnTab);
		sendTopRow->addWidget(frameOutlineBtnTab);
		sendTopRow->addWidget(sendMenuBtnTab);
		sendContainerLayout->addLayout(sendTopRow);
#else
		sendContainerLayout->addWidget(frameBtnTab);

		sendContainerLayout->addWidget(frameOutlineBtnTab);

		sendContainerLayout->addWidget(sendMenuBtnTab);



		// Separator

		auto *sendSep = new QFrame(sendContainer);

		sendSep->setFrameShape(QFrame::VLine);

		sendSep->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

		sendSep->setFixedWidth(1);

		sendContainerLayout->addWidget(sendSep);
#endif



		// Machine control buttons

		auto makeSendCtrlBtn = [&](const QString &text, const QColor &accent, const QString &tooltip) {

			auto *btn = new QPushButton(sendContainer);

			btn->setText(text);

			btn->setToolTip(tooltip);

			btn->setFixedHeight(32);

			btn->setStyleSheet(QStringLiteral(

				"QPushButton { background: rgba(%1,%2,%3,0.15); border: 1px solid rgba(%1,%2,%3,0.35); "

				"border-radius: 6px; padding: 4px 12px; color: rgba(%1,%2,%3,0.9); font-size: 11px; }"

				"QPushButton:hover { background: rgba(%1,%2,%3,0.25); border-color: rgba(%1,%2,%3,0.5); }")

				.arg(accent.red()).arg(accent.green()).arg(accent.blue()));

			return btn;

		};



		auto *sendUnlockBtn = makeSendCtrlBtn("Unlock", QColor(0x39, 0xD3, 0x53), "Unlock machine ($X)");

		auto *sendHomeBtn = makeSendCtrlBtn("Home", QColor(0x3D, 0xA5, 0xFF), "Home machine ($H)");

		auto *sendPauseBtn = makeSendCtrlBtn("Pause", QColor(0xFF, 0xC4, 0x00), "Pause sending");

		auto *sendCancelBtn = makeSendCtrlBtn("Cancel", QColor(0xFF, 0x5C, 0x5C), "Cancel current job");

	for (auto *btn : {sendUnlockBtn, sendHomeBtn, sendPauseBtn, sendCancelBtn}) {
		btn->show();
	}
		connect(sendPauseBtn, &QPushButton::clicked, this, [this]() { if (grblPauseButton_) grblPauseButton_->click(); });

		connect(sendCancelBtn, &QPushButton::clicked, this, [this]() { if (grblCancelSendButton_) grblCancelSendButton_->click(); });

#ifdef Q_OS_ANDROID
		for (auto *btn : {sendUnlockBtn, sendHomeBtn, sendPauseBtn, sendCancelBtn}) {
			btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		}
		auto *sendCtrlGrid = new QGridLayout();
		sendCtrlGrid->setHorizontalSpacing(4);
		sendCtrlGrid->setVerticalSpacing(4);
		sendCtrlGrid->addWidget(sendUnlockBtn, 0, 0);
		sendCtrlGrid->addWidget(sendHomeBtn, 0, 1);
		sendCtrlGrid->addWidget(sendPauseBtn, 1, 0);
		sendCtrlGrid->addWidget(sendCancelBtn, 1, 1);
		sendContainerLayout->addLayout(sendCtrlGrid);
#else
		sendContainerLayout->addWidget(sendUnlockBtn);

		sendContainerLayout->addWidget(sendHomeBtn);

		sendContainerLayout->addWidget(sendPauseBtn);

		sendContainerLayout->addWidget(sendCancelBtn);
#endif



		sendContainer->show(); // Send is shown by default



		// --- Tiling Container ---

		auto *tilingContainer = new QWidget(panelsArea);

		tilingContainer->setStyleSheet(containerStyle);

		auto *tilingContainerLayout = new QHBoxLayout(tilingContainer);
#ifdef Q_OS_ANDROID
		tilingContainerLayout->setContentsMargins(6, 4, 6, 4);
		tilingContainerLayout->setSpacing(4);
#else
		tilingContainerLayout->setContentsMargins(12, 8, 12, 8);

		tilingContainerLayout->setSpacing(10);
#endif



		if (tilingAvailable) {

			auto *tilingIntro = new QLabel("Tiling:", tilingContainer);

			tilingIntro->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; font-weight: 500; background: transparent; }");

			tilingContainerLayout->addWidget(tilingIntro);



			auto *sizeLabel = new QLabel("Size:", tilingContainer);

			sizeLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(sizeLabel);



			auto *tileWidthTabSpin = new QDoubleSpinBox(tilingContainer);

			tileWidthTabSpin->setRange(10.0, 100000.0);

			tileWidthTabSpin->setDecimals(1);

			tileWidthTabSpin->setSuffix(" mm");

			tileWidthTabSpin->setValue(tileWidthSpin->value());

			tileWidthTabSpin->setFixedWidth(90);

			tileWidthTabSpin->setFixedHeight(26);

			connect(tileWidthTabSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthSpin, &QDoubleSpinBox::setValue);

			connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthTabSpin, &QDoubleSpinBox::setValue);

			tilingContainerLayout->addWidget(tileWidthTabSpin);



			auto *xLbl = new QLabel("×", tilingContainer);

			xLbl->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");

			tilingContainerLayout->addWidget(xLbl);



			auto *tileHeightTabSpin = new QDoubleSpinBox(tilingContainer);

			tileHeightTabSpin->setRange(10.0, 100000.0);

			tileHeightTabSpin->setDecimals(1);

			tileHeightTabSpin->setSuffix(" mm");

			tileHeightTabSpin->setValue(tileHeightSpin->value());

			tileHeightTabSpin->setFixedWidth(90);

			tileHeightTabSpin->setFixedHeight(26);

			connect(tileHeightTabSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightSpin, &QDoubleSpinBox::setValue);

			connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightTabSpin, &QDoubleSpinBox::setValue);

			tilingContainerLayout->addWidget(tileHeightTabSpin);



			auto *tileSep1 = new QFrame(tilingContainer);

			tileSep1->setFrameShape(QFrame::VLine);

			tileSep1->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");

			tileSep1->setFixedWidth(1);

			tilingContainerLayout->addWidget(tileSep1);



			auto *curLabel = new QLabel("Tile:", tilingContainer);

			curLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(curLabel);



			auto *tileColTabSpin = new QSpinBox(tilingContainer);

			tileColTabSpin->setRange(1, tileColSpin->maximum());

			tileColTabSpin->setValue(tileColSpin->value());

			tileColTabSpin->setFixedWidth(50);

			tileColTabSpin->setFixedHeight(26);

			connect(tileColTabSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColSpin, &QSpinBox::setValue);

			connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColTabSpin, &QSpinBox::setValue);

			tilingContainerLayout->addWidget(tileColTabSpin);



			auto *commaLbl = new QLabel(",", tilingContainer);

			commaLbl->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");

			tilingContainerLayout->addWidget(commaLbl);



			auto *tileRowTabSpin = new QSpinBox(tilingContainer);

			tileRowTabSpin->setRange(1, tileRowSpin->maximum());

			tileRowTabSpin->setValue(tileRowSpin->value());

			tileRowTabSpin->setFixedWidth(50);

			tileRowTabSpin->setFixedHeight(26);

			connect(tileRowTabSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowSpin, &QSpinBox::setValue);

			connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowTabSpin, &QSpinBox::setValue);

			tilingContainerLayout->addWidget(tileRowTabSpin);



			auto compactBtnStyle = QStringLiteral(

				"QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.12); "

				"border-radius: 6px; padding: 4px 10px; color: #cfe3ff; min-height: 28px; font-size: 11px; }"

				"QPushButton:hover { background: rgba(79,170,255,0.18); border-color: rgba(79,170,255,0.40); }");



			auto *tilePrevTabBtn = new QPushButton("◀", tilingContainer);

			auto *tileNextTabBtn = new QPushButton("▶", tilingContainer);

			tilePrevTabBtn->setStyleSheet(compactBtnStyle);

			tileNextTabBtn->setStyleSheet(compactBtnStyle);

			tilePrevTabBtn->setFixedSize(32, 28);

			tileNextTabBtn->setFixedSize(32, 28);

			connect(tilePrevTabBtn, &QPushButton::clicked, tilePrevBtn, &QToolButton::click);

			connect(tileNextTabBtn, &QPushButton::clicked, tileNextBtn, &QToolButton::click);

			tilingContainerLayout->addWidget(tilePrevTabBtn);

			tilingContainerLayout->addWidget(tileNextTabBtn);



			auto *tileGridTabLabel = new QLabel(tilingContainer);

			tileGridTabLabel->setStyleSheet("QLabel { background: rgba(0,0,0,0.2); border: 1px solid rgba(79,170,255,0.15); "

				"border-radius: 5px; padding: 4px 8px; color: #9ac8ff; font-size: 10px; }");

			auto updateTileGridTabLabel = [tileGridLabel, tileGridTabLabel]() { tileGridTabLabel->setText(tileGridLabel->text()); };

			updateTileGridTabLabel();

			auto *tileGridSyncTimer = new QTimer(&dlg);

			tileGridSyncTimer->setInterval(250);

			connect(tileGridSyncTimer, &QTimer::timeout, &dlg, updateTileGridTabLabel);

			tileGridSyncTimer->start();

			tilingContainerLayout->addWidget(tileGridTabLabel);



			auto *tilingEnableTimer = new QTimer(&dlg);

			tilingEnableTimer->setInterval(200);

			connect(tilingEnableTimer, &QTimer::timeout, &dlg, [tilePrevBtn, tileNextBtn, tilePrevTabBtn, tileNextTabBtn]() {

				tilePrevTabBtn->setEnabled(tilePrevBtn ? tilePrevBtn->isEnabled() : false);

				tileNextTabBtn->setEnabled(tileNextBtn ? tileNextBtn->isEnabled() : false);

			});

			tilingEnableTimer->start();

		} else {

			auto *noTilingLabel = new QLabel("Tiling not available", tilingContainer);

			noTilingLabel->setStyleSheet("QLabel { color: #7a8ba8; font-size: 11px; background: transparent; }");

			tilingContainerLayout->addWidget(noTilingLabel);

		}

		tilingContainer->hide();



		// Combine connection + machine into a single tab
		auto *machineConnContainer = new QWidget(panelsArea);
		machineConnContainer->setStyleSheet("background: transparent;");
		auto *machineConnLayout = new QVBoxLayout(machineConnContainer);
#ifdef Q_OS_ANDROID
		machineConnLayout->setContentsMargins(4, 0, 4, 4);
		machineConnLayout->setSpacing(6);
#else
		machineConnLayout->setContentsMargins(0, 0, 0, 0);
		machineConnLayout->setSpacing(8);
#endif
		connPanel->setParent(machineConnContainer);
		machineContainer->setParent(machineConnContainer);
		machineConnLayout->addWidget(connPanel);
		machineConnLayout->addWidget(machineContainer);
		machineConnContainer->hide();

		// Add all containers to the panels area

		panelsAreaLayout->addWidget(queueContainer);

		panelsAreaLayout->addWidget(consoleContainer);

		panelsAreaLayout->addWidget(jogContainer);

		panelsAreaLayout->addWidget(gcodeContainer);

		panelsAreaLayout->addWidget(machineConnContainer);

		panelsAreaLayout->addWidget(sendContainer);

		panelsAreaLayout->addWidget(tilingContainer);

		panelsAreaLayout->addStretch(1);



		// ========== BUTTON BAR ==========
		// Declare button bar widgets at broader scope
		QScrollArea *buttonBarScroll = nullptr;
		QWidget *buttonBar = nullptr;
		QHBoxLayout *buttonBarLayout = nullptr;

#ifdef Q_OS_ANDROID
		// On Android: wrap button bar in a horizontal scroll area so all buttons are accessible
		buttonBarScroll = new QScrollArea(controlPanel);
		buttonBarScroll->setWidgetResizable(true);
		buttonBarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		buttonBarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		buttonBarScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
		buttonBarScroll->setFixedHeight(48);
		buttonBar = new QWidget(buttonBarScroll);
		buttonBar->setStyleSheet("background: transparent;");
		buttonBarLayout = new QHBoxLayout(buttonBar);
		buttonBarLayout->setContentsMargins(4, 2, 4, 4);
		buttonBarLayout->setSpacing(4);
		buttonBarScroll->setWidget(buttonBar);
#else
		buttonBar = new QWidget(controlPanel);

		buttonBar->setStyleSheet("background: transparent;");

		buttonBarLayout = new QHBoxLayout(buttonBar);

		buttonBarLayout->setContentsMargins(8, 4, 8, 8);
#endif

		buttonBarLayout->setSpacing(6);



#ifdef Q_OS_ANDROID
		auto toggleBtnStyle = QStringLiteral(
			"QPushButton { background: rgba(0,0,0,0.5); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 999px; padding: 6px 8px; color: #8cb8e0; font-weight: 600; font-size: 10px; }"
			"QPushButton:checked { background: rgba(79,170,255,0.25); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"
			"QPushButton:hover:!checked { background: rgba(79,170,255,0.15); color: #b7dcff; }");
#else
		auto toggleBtnStyle = QStringLiteral(

			"QPushButton { background: rgba(0,0,0,0.5); border: 1px solid rgba(79,170,255,0.25); "

			"border-radius: 999px; padding: 7px 16px; color: #8cb8e0; font-weight: 600; }"

			"QPushButton:checked { background: rgba(79,170,255,0.25); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"

			"QPushButton:hover:!checked { background: rgba(79,170,255,0.15); color: #b7dcff; }");
#endif



		auto *btnQueue = new QPushButton(buttonBar);

		btnQueue->setIcon(makeIcon(":/icons/queue.svg", kIconIdle));

		btnQueue->setText("Queue");

		btnQueue->setCheckable(true);

		btnQueue->setStyleSheet(toggleBtnStyle);



		auto *btnConsole = new QPushButton(buttonBar);

		btnConsole->setIcon(makeIcon(":/icons/console.svg", kIconIdle));

		btnConsole->setText("Console");

		btnConsole->setCheckable(true);

		btnConsole->setStyleSheet(toggleBtnStyle);



		auto *btnJogging = new QPushButton(buttonBar);

		btnJogging->setIcon(makeIcon(":/icons/jogging.svg", kIconIdle));

		btnJogging->setText("Jogging");

		btnJogging->setCheckable(true);

		btnJogging->setStyleSheet(toggleBtnStyle);



		auto *btnGcode = new QPushButton(buttonBar);

		btnGcode->setIcon(makeIcon(":/icons/gcode.svg", kIconIdle));

		btnGcode->setText("G-code");

		btnGcode->setCheckable(true);

		btnGcode->setStyleSheet(toggleBtnStyle);



		auto *btnMachine = new QPushButton(buttonBar);

		btnMachine->setIcon(neonIcon(QStyle::SP_ComputerIcon));

		btnMachine->setText("Machine");

		btnMachine->setCheckable(true);

		btnMachine->setStyleSheet(toggleBtnStyle);



		auto *btnSend = new QPushButton(buttonBar);

		btnSend->setIcon(neonIcon(QStyle::SP_MediaPlay));

		btnSend->setText("Send");

		btnSend->setCheckable(true);

		btnSend->setStyleSheet(toggleBtnStyle);



		auto *btnTiling = new QPushButton(buttonBar);

		btnTiling->setIcon(makeIcon(":/icons/tiling.svg", kIconIdle));

		btnTiling->setText("Tiling");

		btnTiling->setCheckable(true);

		btnTiling->setStyleSheet(toggleBtnStyle);



		auto *btnSettings = new QPushButton(buttonBar);

		btnSettings->setIcon(makeIcon(":/icons/gear.svg", kIconIdle));

		btnSettings->setText("Settings");

		btnSettings->setCheckable(false);

		btnSettings->setStyleSheet(toggleBtnStyle);



		buttonBarLayout->addWidget(btnQueue);

		buttonBarLayout->addWidget(btnConsole);

		buttonBarLayout->addWidget(btnJogging);

		buttonBarLayout->addWidget(btnGcode);

		buttonBarLayout->addWidget(btnMachine);

		buttonBarLayout->addWidget(btnSend);

		buttonBarLayout->addWidget(btnTiling);

		buttonBarLayout->addWidget(btnSettings);

		buttonBarLayout->addStretch(1);

		// Save G-code, Print Preview, and Close buttons in the button bar (right side, after stretch)
		auto *printPreviewBtn = new QPushButton(buttonBar);
		printPreviewBtn->setText(QStringLiteral("Print Preview"));
		printPreviewBtn->setCheckable(false);
		printPreviewBtn->setStyleSheet(toggleBtnStyle);
		printPreviewBtn->setToolTip(QStringLiteral("Print the toolpath preview to a printer"));
		buttonBarLayout->addWidget(printPreviewBtn);

		auto *printGcodeBtn = new QPushButton(buttonBar);
		printGcodeBtn->setText(QStringLiteral("Print G-code"));
		printGcodeBtn->setCheckable(false);
		printGcodeBtn->setStyleSheet(toggleBtnStyle);
		printGcodeBtn->setToolTip(QStringLiteral("Print the raw G-code text to a printer"));
		buttonBarLayout->addWidget(printGcodeBtn);

		auto *saveBtn = new QPushButton(buttonBar);
		saveBtn->setText(QStringLiteral("Save G-code"));
		saveBtn->setCheckable(false);
		saveBtn->setStyleSheet(toggleBtnStyle);
		buttonBarLayout->addWidget(saveBtn);

		auto *closeBtn = new QPushButton(buttonBar);
		closeBtn->setText(QStringLiteral("Close"));
		closeBtn->setCheckable(false);
		closeBtn->setStyleSheet(toggleBtnStyle);
		buttonBarLayout->addWidget(closeBtn);

#ifdef Q_OS_ANDROID
		// On Android: icon-only buttons with tooltips instead of text labels
		for (auto *btn : {btnQueue, btnConsole, btnJogging, btnGcode, btnMachine, btnSend, btnTiling, btnSettings}) {
			btn->setToolTip(btn->text());
			btn->setText(QString());
			btn->setIconSize(QSize(20, 20));
			btn->setFixedSize(36, 36);
		}
#endif

		// Toggle logic: click to show/hide a container; only one visible at a time.
		QWidget *floatingJogWidget = nullptr;
		QWidget *floatingQueueWidget = nullptr;
		QWidget *floatingConsoleWidget = nullptr;
		QWidget *floatingGcodeWidget = nullptr;
		QWidget *floatingSendWidget = nullptr;
		QWidget *floatingTilingWidget = nullptr;
		QWidget *floatingMachineWidget = nullptr;
		QWidget *viewerWithDrawer = nullptr;
		
		auto positionFloatingJog = [&]() {
			if (!floatingJogWidget || !viewerWithDrawer) {
				return;
			}
			const int margin = 16;
			const int panelHeight = controlPanel ? controlPanel->height() : 0;
			int x = viewerWithDrawer->width() - floatingJogWidget->width() - margin;
			int y = viewerWithDrawer->height() - floatingJogWidget->height() - margin - panelHeight;
			x = std::max(margin, x);
			y = std::max(margin, y);
			floatingJogWidget->move(x, y);
		};
		positionFloatingOverlays = [&]() {
			if (!viewerWithDrawer) return;
			const int margin = 16;
			const int panelHeight = controlPanel ? controlPanel->height() : 0;
			const int spacing = 12;
			const int availableW = std::max(320, viewerWithDrawer->width() - (2 * margin));
			const int availableH = std::max(280, viewerWithDrawer->height() - panelHeight - (2 * margin));
			int yOffset = margin;

			auto positionWidget = [&](QWidget *widget) {
				if (!widget || !widget->isVisible()) return;
				if (widget == floatingMachineWidget) {
					const int targetW = widget->property("targetWidth").toInt();
					const int targetH = widget->property("targetHeight").toInt();
					const int desiredW = targetW > 0 ? targetW : widget->width();
					const int desiredH = targetH > 0 ? targetH : widget->height();
					const int w = std::max(320, std::min(desiredW, availableW));
					const int h = std::max(280, std::min(desiredH, availableH));
					widget->resize(w, h);
				}
				int y = yOffset;
				const int maxY = std::max(margin, viewerWithDrawer->height() - panelHeight - widget->height() - margin);
				y = std::min(y, maxY);
				widget->move(margin, y);
				yOffset += widget->height() + spacing;
			};

			positionWidget(floatingQueueWidget);
			positionWidget(floatingConsoleWidget);
			positionWidget(floatingGcodeWidget);
			positionWidget(floatingSendWidget);
			positionWidget(floatingTilingWidget);
			positionWidget(floatingMachineWidget);

			// Position warnings widget at top center (separate from left-side stack)
			if (warnRow && warnRow->isVisible()) {
				const int warnMargin = 12;
				warnRow->setMaximumWidth(availableW);
				warnRow->adjustSize();
				const int x = (viewerWithDrawer->width() - warnRow->width()) / 2;
				const int y = warnMargin;
				warnRow->move(x, y);
			}
		};

		auto hideAllPanels = [&]() {
			qDebug() << "hideAllPanels: hiding all containers";
			queueContainer->setVisible(false);
			consoleContainer->setVisible(false);
			jogContainer->setVisible(false);
			gcodeContainer->setVisible(false);
			machineConnContainer->setVisible(false);
			sendContainer->setVisible(false);
			tilingContainer->setVisible(false);
			btnQueue->setChecked(false);
			btnConsole->setChecked(false);
			btnJogging->setChecked(false);
			btnGcode->setChecked(false);
			btnMachine->setChecked(false);
			btnSend->setChecked(false);
			btnTiling->setChecked(false);
			if (useJogOverlay && floatingJogWidget) {
				floatingJogWidget->setVisible(false);
			}
			if (floatingQueueWidget) {
				floatingQueueWidget->setVisible(false);
			}
			if (floatingConsoleWidget) {
				floatingConsoleWidget->setVisible(false);
			}
			if (floatingGcodeWidget) {
				floatingGcodeWidget->setVisible(false);
			}
			if (floatingSendWidget) {
				floatingSendWidget->setVisible(false);
			}
			if (floatingTilingWidget) {
				floatingTilingWidget->setVisible(false);
			}
			if (floatingMachineWidget) {
				floatingMachineWidget->setVisible(false);
			}
			qDebug() << "machineConnContainer visible after hide=" << machineConnContainer->isVisible();
		};

		auto togglePanel = [&](QWidget *panel, QPushButton *btn) {

			const bool isVisible = panel && panel->isVisible();

			hideAllPanels();

			if (!isVisible && panel && btn) {

				panel->setVisible(true);

				btn->setChecked(true);

			}

		};



		connect(btnQueue, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingQueueWidget && floatingQueueWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingQueueWidget) {
				floatingQueueWidget->setVisible(true);
				positionFloatingOverlays();
				floatingQueueWidget->raise();
				btnQueue->setChecked(true);
			}
		});

		connect(btnConsole, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingConsoleWidget && floatingConsoleWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingConsoleWidget) {
				floatingConsoleWidget->setVisible(true);
				positionFloatingOverlays();
				floatingConsoleWidget->raise();
				btnConsole->setChecked(true);
			}
		});

		connect(btnJogging, &QPushButton::clicked, this, [&]() {
			if (useJogOverlay) {
				const bool wasVisible = floatingJogWidget && floatingJogWidget->isVisible();
				hideAllPanels();
				if (!wasVisible && floatingJogWidget) {
					floatingJogWidget->setVisible(true);
					positionFloatingJog();
					floatingJogWidget->raise();
					btnJogging->setChecked(true);
					// Auto-unlock when jogging overlay opens - allows jogging without needing home first
					if (grblUnlockButton_) {
						QTimer::singleShot(100, grblUnlockButton_, &QPushButton::click);
						// Disable homing requirement so jogging works even if not homed (GRBL ALARM:9)
						QTimer::singleShot(200, this, [this]() {
							qDebug() << "Sending $22=0 to disable homing requirement";
							grbl_.sendImmediateLine("$22=0");
						});
						// Also send it again after a delay to ensure it takes effect
						QTimer::singleShot(500, this, [this]() {
							qDebug() << "Sending $22=0 again to ensure it takes effect";
							grbl_.sendImmediateLine("$22=0");
						});
					}
				}
			} else {
				togglePanel(jogContainer, btnJogging);
				if (floatingJogWidget) {
					floatingJogWidget->setVisible(btnJogging->isChecked());  // Show/hide floating dpad with jogging tab
				}
				// Auto-unlock when jogging tab opens - allows jogging without needing home first
				if (btnJogging->isChecked() && grblUnlockButton_) {
					QTimer::singleShot(100, grblUnlockButton_, &QPushButton::click);
					// Disable homing requirement so jogging works even if not homed (GRBL ALARM:9)
					QTimer::singleShot(200, this, [this]() {
						qDebug() << "Sending $22=0 to disable homing requirement (tab)";
						grbl_.sendImmediateLine("$22=0");
					});
					// Also send it again after a delay to ensure it takes effect
					QTimer::singleShot(500, this, [this]() {
						qDebug() << "Sending $22=0 again to ensure it takes effect (tab)";
						grbl_.sendImmediateLine("$22=0");
					});
				}
			}
		});

		connect(btnGcode, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingGcodeWidget && floatingGcodeWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingGcodeWidget) {
				floatingGcodeWidget->setVisible(true);
				positionFloatingOverlays();
				floatingGcodeWidget->raise();
				btnGcode->setChecked(true);
			}
		});

		connect(btnMachine, &QPushButton::clicked, this, [&]() { 
			qDebug() << "=== Machine button clicked ===";
			qDebug() << "floatingMachineWidget=" << floatingMachineWidget;
			qDebug() << "floatingMachineWidget->isVisible()=" << (floatingMachineWidget ? floatingMachineWidget->isVisible() : false);
			const bool wasVisible = floatingMachineWidget &&  floatingMachineWidget->isVisible();
			qDebug() << "wasVisible=" << wasVisible;
			hideAllPanels();
			qDebug() << "hideAllPanels called";
			if (!wasVisible && floatingMachineWidget) {
				qDebug() << "Trying to show floatingMachineWidget";
				floatingMachineWidget->setVisible(true);
				qDebug() << "setVisible(true) called. Now visible=" << floatingMachineWidget->isVisible();
				positionFloatingOverlays();
				qDebug() << "positionFloatingOverlays called. Position=" << floatingMachineWidget->pos();
				floatingMachineWidget->raise();
				btnMachine->setChecked(true);
				qDebug() << "Machine button handler complete";
			} else {
				qDebug() << "Skipping show - wasVisible=" << wasVisible << "widget exists=" << (floatingMachineWidget != nullptr);
			}
		});

		connect(btnSend, &QPushButton::clicked, this, [&]() { 
			const bool wasVisible = floatingSendWidget && floatingSendWidget->isVisible();
			hideAllPanels();
			if (!wasVisible && floatingSendWidget) {
				floatingSendWidget->setVisible(true);
				positionFloatingOverlays();
				floatingSendWidget->raise();
				btnSend->setChecked(true);
			}
		});

		connect(btnTiling, &QPushButton::clicked, this, [&]() {
			if (floatingTilingWidget) {
				const bool wasVisible = floatingTilingWidget->isVisible();
				hideAllPanels();
				if (!wasVisible) {
					floatingTilingWidget->setVisible(true);
					positionFloatingOverlays();
					floatingTilingWidget->raise();
					btnTiling->setChecked(true);
					if (tilingBox && !tilingBox->isChecked()) {
						tilingBox->setChecked(true);
						tilingBox->setVisible(false);
					}
				}
			} else {
				const bool wasVisible = tilingContainer->isVisible();
				togglePanel(tilingContainer, btnTiling);
				if (!wasVisible && tilingBox && !tilingBox->isChecked()) {
					tilingBox->setChecked(true);
					tilingBox->setVisible(false);
				}
			}
		});

		connect(btnSettings, &QPushButton::clicked, this, [this]() {

			if (runJobSettingsMenuBtn_ && runJobSettingsMenuBtn_->menu()) {

				runJobSettingsMenuBtn_->menu()->exec(QCursor::pos());

				return;

			}

			if (runJobEditSettingsBtn_) runJobEditSettingsBtn_->click();

		});



		// Default: Send panel shown

		btnSend->setChecked(true);
		if (floatingSendWidget) {
			floatingSendWidget->setVisible(true);
			QTimer::singleShot(0, viewerWithDrawer, [positionFloatingOverlays]() {
				positionFloatingOverlays();
			});
		} else {
			togglePanel(sendContainer, btnSend);
		}



		// Smart initial selection: Machine library + connection if not connected

		if (!grbl_.isConnected()) {

			btnMachine->setChecked(true);

			togglePanel(machineConnContainer, btnMachine);

		}



		// Add panels and button bar to control panel
#ifdef Q_OS_ANDROID
		controlPanelLayout->addWidget(panelsScroll, 1);  // stretch=1 so panels get vertical space
#else
		controlPanelLayout->addWidget(panelsScroll, 1);  // Desktop: use scroll area like Android
#endif
#ifdef Q_OS_ANDROID
		controlPanelLayout->addWidget(buttonBarScroll, 0);
#else
		controlPanelLayout->addWidget(buttonBar, 0);
#endif



		// Wire up queue list updater

		auto updateQueueList = [this, queueList, queueStatusLabel]() {

			queueList->clear();

			int count = 0;

			if (grblQueueList_) {

				for (int i = 0; i < grblQueueList_->count(); ++i) {

					if (auto *item = grblQueueList_->item(i)) {

						auto *newItem = new QListWidgetItem(item->text());

						newItem->setIcon(QIcon(":/icons/gcode.svg"));

						queueList->addItem(newItem);

						++count;

					}

				}

			}

			if (count == 0) {

				auto *emptyItem = new QListWidgetItem("No jobs in queue");

				emptyItem->setForeground(QColor("#5a6a8a"));

				queueList->addItem(emptyItem);

				queueStatusLabel->setText("Queue empty");

			} else {

				queueStatusLabel->setText(QString("%1 job%2 queued").arg(count).arg(count > 1 ? "s" : ""));

			}

		};

		updateQueueList();

		auto *queueUpdateTimer = new QTimer(&dlg);

		queueUpdateTimer->setInterval(1000);

		connect(queueUpdateTimer, &QTimer::timeout, &dlg, updateQueueList);

		queueUpdateTimer->start();



		// Drawer header - unused but kept for compatibility

		auto *drawerHeader = new QWidget(controlPanel);

		drawerHeader->setVisible(false);



		// Main viewer: preview canvas fills the screen

		auto *mainViewer = previewContainer;



		// Reorganized layout: main viewer with an overlaid bottom control panel

		controlPanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

		controlPanel->setAttribute(Qt::WA_TranslucentBackground, true);



		viewerWithDrawer = new QWidget(processBody);

		auto *viewerOverlayGrid = new QGridLayout(viewerWithDrawer);

		viewerOverlayGrid->setContentsMargins(0, 0, 0, 0);

		viewerOverlayGrid->setSpacing(0);
#ifdef Q_OS_ANDROID
		// On Android: keep compartments as an overlay (not a separate panel)
		viewerOverlayGrid->addWidget(mainViewer, 0, 0);
		viewerOverlayGrid->addWidget(controlPanel, 0, 0, Qt::AlignBottom);
		viewerOverlayGrid->setRowStretch(0, 1);
#else
		viewerOverlayGrid->addWidget(mainViewer, 0, 0);

		viewerOverlayGrid->addWidget(controlPanel, 0, 0, Qt::AlignBottom);

		viewerOverlayGrid->setRowStretch(0, 1);
#endif

		viewerOverlayGrid->setColumnStretch(0, 1);



		// ========== FLOATING JOGGING DPAD OVERLAY ==========
		// Create a floating dpad widget that overlays the canvas for quick jogging access
		floatingJogWidget = new QWidget(viewerWithDrawer);
		floatingJogWidget->setFocusPolicy(Qt::NoFocus);
		floatingJogWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingJogWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingJogWidget->setStyleSheet("background: transparent; border: none;");
		
		auto *floatingJogLayout = new QVBoxLayout(floatingJogWidget);
		floatingJogLayout->setContentsMargins(8, 8, 8, 8);
		floatingJogLayout->setSpacing(6);

		auto *floatSettingsRow = new QHBoxLayout();
		floatSettingsRow->setSpacing(6);
		auto *floatStepLabel = new QLabel("Step:", floatingJogWidget);
		floatStepLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatSettingsRow->addWidget(floatStepLabel);
		auto *floatStepCombo = new QComboBox(floatingJogWidget);
		floatStepCombo->setFixedHeight(24);
		floatStepCombo->setStyleSheet(QStringLiteral(
			"QComboBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "
			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 10px; }"
			"QComboBox::drop-down { border: none; } QComboBox QAbstractItemView { background: #1a1f2a; }"));
		floatStepCombo->addItem("0.1", 0.1);
		floatStepCombo->addItem("1", 1.0);
		floatStepCombo->addItem("10", 10.0);
		floatStepCombo->addItem("50", 50.0);
		floatSettingsRow->addWidget(floatStepCombo);
		auto *floatSpeedLabel = new QLabel("Speed:", floatingJogWidget);
		floatSpeedLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatSettingsRow->addWidget(floatSpeedLabel);
		auto *floatSpeedSpin = new QSpinBox(floatingJogWidget);
		floatSpeedSpin->setRange(100, 10000);
		floatSpeedSpin->setValue(2000);
		floatSpeedSpin->setSuffix(" mm/min");
		floatSpeedSpin->setFixedHeight(24);
		floatSpeedSpin->setStyleSheet(QStringLiteral(
			"QSpinBox { background: rgba(255,255,255,0.08); border: 1px solid rgba(79,170,255,0.3); "
			"border-radius: 5px; padding: 2px 6px; color: #e6f0ff; font-size: 10px; }"
			"QSpinBox::up-button, QSpinBox::down-button { width: 12px; }"));
		floatSettingsRow->addWidget(floatSpeedSpin);
		floatSettingsRow->addStretch(1);
		floatingJogLayout->addLayout(floatSettingsRow);

		// Create minimal dpad for floating overlay
		auto createFloatingJogBtn = [&](const QString &arrow, const QString &tooltip) {
			auto *btn = new QPushButton(arrow, floatingJogWidget);
#ifdef Q_OS_ANDROID
			btn->setFixedSize(44, 44);
#else
			btn->setFixedSize(40, 40);
#endif
			btn->setToolTip(tooltip);
			btn->setStyleSheet(QStringLiteral(
				"QPushButton { background: rgba(79,170,255,0.25); border: 1px solid rgba(79,170,255,0.5); "
				"border-radius: 8px; color: #7dd3fc; font-size: 16px; font-weight: bold; }"
				"QPushButton:hover { background: rgba(79,170,255,0.4); border-color: rgba(79,170,255,0.7); }"
				"QPushButton:pressed { background: rgba(79,170,255,0.55); }"));
			return btn;
		};

		auto *floatJogXMinus = createFloatingJogBtn("◀", "X−");
		auto *floatJogXPlus = createFloatingJogBtn("▶", "X+");
		auto *floatJogYMinus = createFloatingJogBtn("▼", "Y−");
		auto *floatJogYPlus = createFloatingJogBtn("▲", "Y+");
		auto *floatJogZMinus = createFloatingJogBtn("−", "Z−");
		auto *floatJogZPlus = createFloatingJogBtn("+", "Z+");
		auto *floatJogHome = new QPushButton("⌂", floatingJogWidget);
#ifdef Q_OS_ANDROID
		floatJogHome->setFixedSize(44, 44);
#else
		floatJogHome->setFixedSize(40, 40);
#endif
		floatJogHome->setToolTip("Go to origin (0,0)");
		floatJogHome->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(57,211,83,0.25); border: 1px solid rgba(57,211,83,0.5); "
			"border-radius: 8px; color: #79f0b0; font-size: 16px; font-weight: bold; }"
			"QPushButton:hover { background: rgba(57,211,83,0.4); }"
			"QPushButton:pressed { background: rgba(57,211,83,0.55); }"));

		// D-pad grid layout
		auto *floatDpadGrid = new QGridLayout();
		floatDpadGrid->setSpacing(2);
		floatDpadGrid->addWidget(floatJogYPlus, 0, 1, Qt::AlignCenter);   // ▲ top
		floatDpadGrid->addWidget(floatJogXMinus, 1, 0, Qt::AlignCenter);  // ◀ left
		floatDpadGrid->addWidget(floatJogHome, 1, 1, Qt::AlignCenter);    // ⌂ center
		floatDpadGrid->addWidget(floatJogXPlus, 1, 2, Qt::AlignCenter);   // ▶ right
		floatDpadGrid->addWidget(floatJogYMinus, 2, 1, Qt::AlignCenter);  // ▼ bottom
		auto *floatDpadRow = new QHBoxLayout();
		floatDpadRow->setSpacing(8);
		floatDpadRow->addLayout(floatDpadGrid);
		auto *floatZCol = new QVBoxLayout();
		floatZCol->setSpacing(4);
		auto *floatZLabel = new QLabel("Z", floatingJogWidget);
		floatZLabel->setAlignment(Qt::AlignCenter);
		floatZLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatZCol->addWidget(floatZLabel);
		floatZCol->addWidget(floatJogZPlus);
		floatZCol->addWidget(floatJogZMinus);
		floatDpadRow->addLayout(floatZCol);
		floatingJogLayout->addLayout(floatDpadRow);
		floatingJogLayout->addStretch(1);

		// Position the floating widget at bottom-right of canvas
		floatingJogWidget->setFixedSize(240, 200);
		positionFloatingJog();
		QTimer::singleShot(0, viewerWithDrawer, [positionFloatingJog]() {
			positionFloatingJog();
		});
		floatingJogWidget->raise();

		// Connect floating dpad buttons to same jog commands as main controls
		// (these will be connected via the sender() pattern or we create helper lambdas)
		auto connectFloatingJogBtn = [doJog](QPushButton *btn, const QString &axis, int direction) {
			connect(btn, &QPushButton::pressed, btn, [doJog, axis, direction]() {
				doJog(axis, direction);
			});
		};

		connectFloatingJogBtn(floatJogXMinus, "X", -1);
		connectFloatingJogBtn(floatJogXPlus, "X", 1);
		connectFloatingJogBtn(floatJogYMinus, "Y", -1);
		connectFloatingJogBtn(floatJogYPlus, "Y", 1);
		connectFloatingJogBtn(floatJogZMinus, "Z", -1);
		connectFloatingJogBtn(floatJogZPlus, "Z", 1);

		if (jogStepCombo) {
			floatStepCombo->setCurrentIndex(jogStepCombo->currentIndex());
			connect(floatStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [jogStepCombo](int idx) {
				if (idx >= 0 && idx < jogStepCombo->count()) {
					jogStepCombo->setCurrentIndex(idx);
				}
			});
		}

		if (jogSpeedSpin) {
			floatSpeedSpin->setValue(jogSpeedSpin->value());
			connect(floatSpeedSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [jogSpeedSpin](int val) {
				jogSpeedSpin->setValue(val);
			});
		}

		connect(floatJogHome, &QPushButton::pressed, this, [jogHome]() {
			if (jogHome) {
				jogHome->click();
			}
		});

		// Hide floating dpad by default (can be toggled later)
		floatingJogWidget->setVisible(false);



		// ========== FLOATING OVERLAYS FOR OTHER COMPARTMENTS ==========
		
		// --- Floating Queue Overlay ---
		floatingQueueWidget = new QWidget(viewerWithDrawer);
		floatingQueueWidget->setFocusPolicy(Qt::NoFocus);
		floatingQueueWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingQueueWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingQueueWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingQueueLayout = new QVBoxLayout(floatingQueueWidget);
		floatingQueueLayout->setContentsMargins(12, 12, 12, 12);
		floatingQueueLayout->setSpacing(6);
		auto *queueTitleLabel = new QLabel("Queue", floatingQueueWidget);
		queueTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingQueueLayout->addWidget(queueTitleLabel);
		auto *floatingQueueList = new QListWidget(floatingQueueWidget);
		floatingQueueList->setStyleSheet(QStringLiteral(
			"QListWidget { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); border-radius: 6px; color: #cfe3ff; }"
			"QListWidget::item { padding: 6px 10px; border-radius: 4px; font-size: 11px; }"
			"QListWidget::item:selected { background: rgba(79,170,255,0.35); }"
			"QListWidget::item:hover:!selected { background: rgba(255,255,255,0.08); }"));
		floatingQueueLayout->addWidget(floatingQueueList, 1);
		auto *queueFloatStatusLabel = new QLabel("Queue empty", floatingQueueWidget);
		queueFloatStatusLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		floatingQueueLayout->addWidget(queueFloatStatusLabel);
		floatingQueueWidget->setFixedSize(280, 200);
		floatingQueueWidget->setVisible(false);

		// --- Floating Console Overlay ---
		floatingConsoleWidget = new QWidget(viewerWithDrawer);
		floatingConsoleWidget->setFocusPolicy(Qt::NoFocus);
		floatingConsoleWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingConsoleWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingConsoleWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingConsoleLayout = new QVBoxLayout(floatingConsoleWidget);
		floatingConsoleLayout->setContentsMargins(12, 12, 12, 12);
		floatingConsoleLayout->setSpacing(6);
		auto *consoleTitleLabel = new QLabel("Console", floatingConsoleWidget);
		consoleTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingConsoleLayout->addWidget(consoleTitleLabel);
		auto *floatingConsoleOutput = new QPlainTextEdit(floatingConsoleWidget);
		floatingConsoleOutput->setReadOnly(true);
		floatingConsoleOutput->setStyleSheet(QStringLiteral(
			"QPlainTextEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 10px; padding: 6px; }"));
		floatingConsoleLayout->addWidget(floatingConsoleOutput, 1);
		auto *consoleInputRow = new QHBoxLayout();
		consoleInputRow->setSpacing(6);
		auto *floatingConsoleInput = new QLineEdit(floatingConsoleWidget);
		floatingConsoleInput->setPlaceholderText("GRBL command...");
		floatingConsoleInput->setFixedHeight(28);
		floatingConsoleInput->setStyleSheet(QStringLiteral(
			"QLineEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"
			"QLineEdit:focus { border-color: rgba(79,170,255,0.5); }"));
		auto *floatingConsoleSendBtn = new QPushButton("Send", floatingConsoleWidget);
		floatingConsoleSendBtn->setFixedHeight(28);
		floatingConsoleSendBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(79,170,255,0.25); border: 1px solid rgba(79,170,255,0.5); "
			"border-radius: 5px; padding: 4px 12px; color: #b7dcff; font-weight: 500; font-size: 10px; }"
			"QPushButton:hover { background: rgba(79,170,255,0.4); color: #e6f0ff; }"));
		consoleInputRow->addWidget(floatingConsoleInput, 1);
		consoleInputRow->addWidget(floatingConsoleSendBtn);
		floatingConsoleLayout->addLayout(consoleInputRow);
		floatingConsoleWidget->setFixedSize(350, 280);
		floatingConsoleWidget->setVisible(false);

		// --- Floating G-code Overlay ---
		floatingGcodeWidget = new QWidget(viewerWithDrawer);
		floatingGcodeWidget->setFocusPolicy(Qt::NoFocus);
		floatingGcodeWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingGcodeWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingGcodeWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingGcodeLayout = new QVBoxLayout(floatingGcodeWidget);
		floatingGcodeLayout->setContentsMargins(12, 12, 12, 12);
		floatingGcodeLayout->setSpacing(6);
		auto *gcodeTitleRow = new QHBoxLayout();
		gcodeTitleRow->setSpacing(8);
		auto *gcodeTitleLabel = new QLabel("G-code", floatingGcodeWidget);
		gcodeTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		gcodeTitleRow->addWidget(gcodeTitleLabel);
		auto *gcodeFloatInfoLabel = new QLabel("Waiting for G-code", floatingGcodeWidget);
		gcodeFloatInfoLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; background: transparent; }");
		gcodeTitleRow->addWidget(gcodeFloatInfoLabel);
		gcodeTitleRow->addStretch(1);
		floatingGcodeLayout->addLayout(gcodeTitleRow);
		auto *floatingGcodeEdit = new QPlainTextEdit(floatingGcodeWidget);
		floatingGcodeEdit->setReadOnly(true);
		floatingGcodeEdit->setStyleSheet(QStringLiteral(
			"QPlainTextEdit { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
			"border-radius: 6px; color: #7dd3fc; font-family: 'Consolas', 'Monaco', monospace; font-size: 10px; padding: 6px; }"));
		floatingGcodeLayout->addWidget(floatingGcodeEdit, 1);
		floatingGcodeWidget->setFixedSize(400, 280);
		floatingGcodeWidget->setVisible(false);

		// --- Floating Send Overlay ---
		floatingSendWidget = new QWidget(viewerWithDrawer);
		floatingSendWidget->setFocusPolicy(Qt::NoFocus);
		floatingSendWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingSendWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingSendWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
		auto *floatingSendLayout = new QVBoxLayout(floatingSendWidget);
		floatingSendLayout->setContentsMargins(12, 12, 12, 12);
		floatingSendLayout->setSpacing(8);
		auto *sendTitleLabel = new QLabel("Send", floatingSendWidget);
		sendTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
		floatingSendLayout->addWidget(sendTitleLabel);
		
		// Show selected machines for batch sending
		auto *sendMachinesLabel = new QLabel("Machines: (none)", floatingSendWidget);
		sendMachinesLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 9px; background: transparent; }");
		sendMachinesLabel->setWordWrap(true);
		floatingSendLayout->addWidget(sendMachinesLabel);
		
		// Declare machineCheckboxes early so lambdas can capture it
		QMap<QString, QCheckBox*> machineCheckboxes;
		
		// Update selected machines display periodically
		auto updateSendMachineLabel = [&machineCheckboxes, sendMachinesLabel]() {
			QStringList selected;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selected << it.key();
				}
			}
			if (selected.isEmpty()) {
				sendMachinesLabel->setText("Machines: (none)");
				sendMachinesLabel->setStyleSheet("QLabel { color: #ff5c5c; font-size: 9px; background: transparent; }");
			} else if (selected.size() == 1) {
				sendMachinesLabel->setText(QString("Machine: %1").arg(selected.first()));
				sendMachinesLabel->setStyleSheet("QLabel { color: #39d353; font-size: 9px; background: transparent; }");
			} else {
				sendMachinesLabel->setText(QString("Send to %1: %2").arg(selected.size()).arg(selected.join(", ")));
				sendMachinesLabel->setStyleSheet("QLabel { color: #38bbf8; font-size: 9px; background: transparent; }");
			}
		};
		
		auto *sendMachineUpdateTimer = new QTimer(&dlg);
		sendMachineUpdateTimer->setInterval(500);
		connect(sendMachineUpdateTimer, &QTimer::timeout, &dlg, updateSendMachineLabel);
		sendMachineUpdateTimer->start();
		updateSendMachineLabel();
		
		auto makeSendFloatBtn = [&](const QString &text, const QColor &accent, const QString &tooltip) {
			auto *btn = new QPushButton(floatingSendWidget);
			btn->setText(text);
			btn->setToolTip(tooltip);
			btn->setFixedHeight(34);
			btn->setStyleSheet(QStringLiteral(
				"QPushButton { background: rgba(%1,%2,%3,0.2); border: 1px solid rgba(%1,%2,%3,0.45); "
				"border-radius: 6px; padding: 6px 14px; color: rgba(%1,%2,%3,0.95); font-size: 11px; font-weight: 500; }"
				"QPushButton:hover { background: rgba(%1,%2,%3,0.35); border-color: rgba(%1,%2,%3,0.6); }")
				.arg(accent.red()).arg(accent.green()).arg(accent.blue()));
			return btn;
		};

		auto *floatFrameBtn = makeSendFloatBtn("Frame", QColor(0x3D, 0xA5, 0xFF), "Frame the job boundary");
		auto *floatFrameOutlineBtn = makeSendFloatBtn("Frame Outline", QColor(0x3D, 0xA5, 0xFF), "Frame actual shape outlines");
		auto *floatSendBtn = makeSendFloatBtn("Send Job", QColor(0x38, 0xBD, 0xF8), "Send to machine");
		auto *floatUnlockBtn = makeSendFloatBtn("Unlock", QColor(0x39, 0xD3, 0x53), "Unlock machine ($X)");
		auto *floatHomeBtn = makeSendFloatBtn("Home", QColor(0x3D, 0xA5, 0xFF), "Home machine ($H)");
		auto *floatPauseBtn = makeSendFloatBtn("Pause", QColor(0xFF, 0xC4, 0x00), "Pause job");
		auto *floatCancelBtn = makeSendFloatBtn("Cancel", QColor(0xFF, 0x5C, 0x5C), "Cancel job");

		floatingSendLayout->addWidget(floatFrameBtn);
		floatingSendLayout->addWidget(floatFrameOutlineBtn);
		floatingSendLayout->addWidget(floatSendBtn);
		auto *sendSeparator = new QFrame(floatingSendWidget);
		sendSeparator->setFrameShape(QFrame::HLine);
		sendSeparator->setStyleSheet("QFrame { color: rgba(79,170,255,0.2); background: transparent; }");
		floatingSendLayout->addWidget(sendSeparator);
		floatingSendLayout->addWidget(floatUnlockBtn);
		floatingSendLayout->addWidget(floatHomeBtn);
		floatingSendLayout->addWidget(floatPauseBtn);
		floatingSendLayout->addWidget(floatCancelBtn);
		floatingSendLayout->addStretch(1);
		floatingSendWidget->setFixedSize(220, 380);
		floatingSendWidget->setVisible(false);

		// --- Floating Machine Overlay ---
		// --- Floating Machine Overlay (Multi-Select for batch sends) ---
		floatingMachineWidget = new QWidget(viewerWithDrawer);
		floatingMachineWidget->setObjectName(QStringLiteral("floatingMachineOverlay"));
		floatingMachineWidget->setFocusPolicy(Qt::NoFocus);
		floatingMachineWidget->setAttribute(Qt::WA_TranslucentBackground, true);
		floatingMachineWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		floatingMachineWidget->setStyleSheet(QStringLiteral(
			"QWidget#floatingMachineOverlay { background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px; }"));
		auto *floatingMachineLayout = new QVBoxLayout(floatingMachineWidget);
		floatingMachineLayout->setContentsMargins(12, 12, 12, 12);
		floatingMachineLayout->setSpacing(10);
		
		auto *machineTitleLabel = new QLabel("MACHINES", floatingMachineWidget);
		machineTitleLabel->setStyleSheet("QLabel { color: #39d353; font-size: 18px; font-weight: 700; background: transparent; border: none; letter-spacing: 0.5px; }");
		floatingMachineLayout->addWidget(machineTitleLabel);

		auto *machineStatusLabel = new QLabel("Status: Not Connected", floatingMachineWidget);
		machineStatusLabel->setStyleSheet("QLabel { color: #ff5c5c; font-size: 12px; font-weight: 600; background: transparent; border: none; }");
		floatingMachineLayout->addWidget(machineStatusLabel);

		auto *machineBodyRow = new QHBoxLayout();
		machineBodyRow->setSpacing(10);

		auto *machineLibraryPane = new QWidget(floatingMachineWidget);
		machineLibraryPane->setObjectName(QStringLiteral("machineLibraryPane"));
		machineLibraryPane->setMinimumWidth(260);
		machineLibraryPane->setMaximumWidth(290);
		machineLibraryPane->setStyleSheet(QStringLiteral(
			"QWidget#machineLibraryPane { background: rgba(8,12,20,0.45); border: 1px solid rgba(79,170,255,0.18); border-radius: 8px; }"));
		auto *machineLibraryLayout = new QVBoxLayout(machineLibraryPane);
		machineLibraryLayout->setContentsMargins(10, 10, 10, 10);
		machineLibraryLayout->setSpacing(8);
		auto *machineSelectionSummary = new QLabel("0 selected", machineLibraryPane);
		machineSelectionSummary->setStyleSheet("QLabel { color: #9ac8ff; font-size: 10px; font-weight: 600; background: transparent; border: none; }");
		machineLibraryLayout->addWidget(machineSelectionSummary);
		auto *machineQuickRow = new QWidget(machineLibraryPane);
		auto *machineQuickLayout = new QHBoxLayout(machineQuickRow);
		machineQuickLayout->setContentsMargins(0, 0, 0, 0);
		machineQuickLayout->setSpacing(6);
		auto *machineSelectAllBtn = new QPushButton("Select All", machineQuickRow);
		auto *machineClearBtn = new QPushButton("Clear", machineQuickRow);
		auto quickBtnStyle = QStringLiteral(
			"QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.18); border-radius: 6px; color: #cfe3ff; font-size: 10px; font-weight: 600; padding: 4px 10px; }"
			"QPushButton:hover { background: rgba(255,255,255,0.12); }");
		machineSelectAllBtn->setStyleSheet(quickBtnStyle);
		machineClearBtn->setStyleSheet(quickBtnStyle);
		machineQuickLayout->addWidget(machineSelectAllBtn);
		machineQuickLayout->addWidget(machineClearBtn);
		machineQuickLayout->addStretch(1);
		machineLibraryLayout->addWidget(machineQuickRow);

		// Machine selection list (scrollable, checkboxes for multi-select)
		auto *machineListScroll = new QScrollArea(machineLibraryPane);
		machineListScroll->setWidgetResizable(true);
		machineListScroll->setFrameShape(QFrame::NoFrame);
		machineListScroll->setStyleSheet(QStringLiteral(
			"QScrollArea { background: rgba(0,0,0,0.32); border: 1px solid rgba(79,170,255,0.22); border-radius: 6px; }"
			"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
			"QScrollBar::handle:vertical { background: rgba(79,170,255,0.4); border-radius: 4px; }"));
		auto *machineListContainer = new QWidget();
		auto *machineListLayout = new QVBoxLayout(machineListContainer);
		machineListLayout->setContentsMargins(6, 6, 6, 6);
		machineListLayout->setSpacing(4);
		machineListContainer->setLayout(machineListLayout);
		machineListScroll->setWidget(machineListContainer);
		machineLibraryLayout->addWidget(machineListScroll, 1);

		auto *floatingMachineManageBtn = new QPushButton("Manage Selected Profiles", machineLibraryPane);
		floatingMachineManageBtn->setFixedHeight(34);
		floatingMachineManageBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(79,170,255,0.22); border: 1px solid rgba(79,170,255,0.42); "
			"border-radius: 8px; padding: 6px 12px; color: #d3e9ff; font-size: 11px; font-weight: 600; }"
			"QPushButton:hover { background: rgba(79,170,255,0.34); }"
			"QPushButton:pressed { background: rgba(79,170,255,0.42); }"));
		machineLibraryLayout->addWidget(floatingMachineManageBtn);

		auto *machineEditorPane = new QWidget(floatingMachineWidget);
		machineEditorPane->setObjectName(QStringLiteral("machineEditorPane"));
		machineEditorPane->setMinimumWidth(320);
		machineEditorPane->setVisible(false);
		machineEditorPane->setStyleSheet(QStringLiteral(
			"QWidget#machineEditorPane { background: rgba(8,12,20,0.55); border: 1px solid rgba(79,170,255,0.2); border-radius: 8px; }"));
		auto *machineEditorLayout = new QVBoxLayout(machineEditorPane);
		machineEditorLayout->setContentsMargins(12, 12, 12, 12);
		machineEditorLayout->setSpacing(8);

		auto *machineEditorHeader = new QWidget(machineEditorPane);
		auto *machineEditorHeaderLayout = new QHBoxLayout(machineEditorHeader);
		machineEditorHeaderLayout->setContentsMargins(0, 0, 0, 0);
		machineEditorHeaderLayout->setSpacing(8);
		auto *machineEditorTitle = new QLabel("Selected Profiles", machineEditorHeader);
		machineEditorTitle->setStyleSheet("QLabel { color: #7dd3fc; font-size: 13px; font-weight: 700; background: transparent; border: none; }");
		auto *machineEditorActiveBadge = new QLabel("No profile", machineEditorHeader);
		machineEditorActiveBadge->setStyleSheet("QLabel { color: #cfe3ff; font-size: 10px; font-weight: 600; background: rgba(79,170,255,0.18); border: 1px solid rgba(79,170,255,0.35); border-radius: 6px; padding: 3px 8px; }");
		machineEditorHeaderLayout->addWidget(machineEditorTitle);
		machineEditorHeaderLayout->addStretch(1);
		machineEditorHeaderLayout->addWidget(machineEditorActiveBadge);
		machineEditorLayout->addWidget(machineEditorHeader);

		auto *machineEditorTabs = new QTabWidget(machineEditorPane);
		machineEditorTabs->setDocumentMode(true);
		machineEditorTabs->setMinimumHeight(0);
		machineEditorTabs->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		machineEditorTabs->setStyleSheet(QStringLiteral(
			"QTabWidget::pane { border: 1px solid rgba(79,170,255,0.18); background: rgba(0,0,0,0.30); border-radius: 8px; }"
			"QTabBar::tab { background: rgba(255,255,255,0.04); color: #9ac8ff; padding: 7px 12px; border: 1px solid rgba(79,170,255,0.2); border-bottom: none; margin-right: 6px; border-top-left-radius: 6px; border-top-right-radius: 6px; font-size: 11px; font-weight: 600; }"
			"QTabBar::tab:selected { background: rgba(79,170,255,0.24); color: #e6f0ff; }"));
		machineEditorLayout->addWidget(machineEditorTabs, 1);

		auto *machineEditorActionRow = new QWidget(machineEditorPane);
		machineEditorActionRow->setFixedHeight(38);
		machineEditorActionRow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *machineEditorActionLayout = new QHBoxLayout(machineEditorActionRow);
		machineEditorActionLayout->setContentsMargins(0, 0, 0, 0);
		machineEditorActionLayout->setSpacing(8);
		auto *machineEditorSaveBtn = new QPushButton("Save", machineEditorActionRow);
		machineEditorSaveBtn->setFixedHeight(34);
		machineEditorSaveBtn->setMinimumWidth(0);
		machineEditorSaveBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		machineEditorSaveBtn->setEnabled(false);
		machineEditorSaveBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(57,211,83,0.22); border: 1px solid rgba(57,211,83,0.45); border-radius: 8px; color: #bdf5cf; font-size: 11px; font-weight: 700; padding: 0 18px; }"
			"QPushButton:hover { background: rgba(57,211,83,0.35); }"));
		auto *machineEditorCloseBtn = new QPushButton("Close", machineEditorActionRow);
		machineEditorCloseBtn->setFixedHeight(34);
		machineEditorCloseBtn->setMinimumWidth(0);
		machineEditorCloseBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		machineEditorCloseBtn->setStyleSheet(QStringLiteral(
			"QPushButton { background: rgba(255,255,255,0.08); border: 1px solid rgba(255,255,255,0.18); border-radius: 8px; color: #cfe3ff; font-size: 11px; font-weight: 600; padding: 0 14px; }"
			"QPushButton:hover { background: rgba(255,255,255,0.14); }"));
		machineEditorActionLayout->addWidget(machineEditorSaveBtn, 1);
		machineEditorActionLayout->addWidget(machineEditorCloseBtn, 1);
		machineEditorLayout->addWidget(machineEditorActionRow);

		machineBodyRow->addWidget(machineLibraryPane, 0);
		machineBodyRow->addWidget(machineEditorPane, 1);
		floatingMachineLayout->addLayout(machineBodyRow, 1);

		floatingMachineWidget->setMinimumSize(360, 320);
		floatingMachineWidget->setProperty("targetWidth", 360);
		floatingMachineWidget->setProperty("targetHeight", 320);
		floatingMachineWidget->resize(360, 320);
		floatingMachineWidget->setVisible(false);

		// Update machine list and status with multi-select checkboxes
		auto updateFloatingMachine = [this, machineStatusLabel, machineSelectionSummary, machineListContainer, machineListLayout, &machineCheckboxes]() {
			// Match connection detection used by Run Job actions
			auto *activeCtrl = getActiveController();
			const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
			const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();
			const bool connected = grbl_.isConnected() || ctrlConnected || wifiConnected;
			const QString activeMachineName = ProfilesManager::instance().activeMachineName().trimmed();
			QString statusText = activeMachineName.isEmpty()
				? QStringLiteral("Status: Not Connected")
				: QStringLiteral("Status: Not Connected (Active: %1)").arg(activeMachineName);
			QColor statusColor = QColor(0xFF, 0x5C, 0x5C); // red

			if (connected) {
				QString connectedName = ProfilesManager::instance().activeMachineName().trimmed();
				if (connectedName.isEmpty() && activeCtrl) {
					connectedName = activeCtrl->displayName();
				}
				if (connectedName.isEmpty() && wifiConnected) {
					connectedName = QStringLiteral("xTool Wi-Fi");
				}
				if (connectedName.isEmpty() && grbl_.isConnected()) {
					connectedName = QStringLiteral("GRBL");
				}
				statusText = QString("Status: Connected - %1").arg(connectedName);
				statusColor = QColor(0x39, 0xD3, 0x53); // green
			}
			machineStatusLabel->setText(statusText);
			machineStatusLabel->setStyleSheet(QString("QLabel { color: rgb(%1,%2,%3); font-size: 11px; background: transparent; }")
				.arg(statusColor.red()).arg(statusColor.green()).arg(statusColor.blue()));

			// Populate machine checkboxes if list has changed
			const auto machines = ProfilesManager::instance().machines();
			const QString activeMachine = ProfilesManager::instance().activeMachineName();
			
			bool needsRefresh = (machineCheckboxes.size() != machines.size());
			if (!needsRefresh) {
				for (const auto &mp : machines) {
					if (!machineCheckboxes.contains(mp.name)) {
						needsRefresh = true;
						break;
					}
				}
			}
			
			if (needsRefresh) {
				machineCheckboxes.clear();
				// Clear old checkboxes
				QLayoutItem *child;
				while ((child = machineListLayout->takeAt(0)) != nullptr) {
					delete child->widget();
					delete child;
				}
				
				// Add checkbox for each machine
				for (const auto &mp : machines) {
					auto *checkbox = new QCheckBox(mp.name, machineListContainer);
					checkbox->setStyleSheet(QStringLiteral(
						"QCheckBox { color: #cfe3ff; font-size: 12px; background: transparent; spacing: 8px; padding: 3px 2px; }"
						"QCheckBox::indicator { width: 16px; height: 16px; }"
						"QCheckBox::indicator:unchecked { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.25); border-radius: 3px; }"
						"QCheckBox::indicator:checked { background: rgba(79,170,255,0.4); border: 1px solid rgba(79,170,255,0.5); border-radius: 3px; }"));
					
					// Check the active machine by default
					if (mp.name == activeMachine) {
						checkbox->setChecked(true);
					}
					
					machineCheckboxes[mp.name] = checkbox;
					machineListLayout->addWidget(checkbox);
				}
				
				// Add stretch at end to keep items at top
				machineListLayout->addStretch(1);
			}

			int selectedCount = 0;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					++selectedCount;
				}
			}
			machineSelectionSummary->setText(QStringLiteral("%1 selected").arg(selectedCount));
		};

		auto *floatingMachineUpdateTimer = new QTimer(&dlg);
		floatingMachineUpdateTimer->setInterval(500);
		connect(floatingMachineUpdateTimer, &QTimer::timeout, &dlg, updateFloatingMachine);
		floatingMachineUpdateTimer->start();
		updateFloatingMachine();

		auto updateMachineEditorHeader = [machineEditorTabs, machineEditorActiveBadge, machineEditorSaveBtn]() {
			const int idx = machineEditorTabs->currentIndex();
			if (idx >= 0) {
				machineEditorActiveBadge->setText(QStringLiteral("Editing: %1").arg(machineEditorTabs->tabText(idx)));
				machineEditorSaveBtn->setEnabled(true);
			} else {
				machineEditorActiveBadge->setText(QStringLiteral("No profile"));
				machineEditorSaveBtn->setEnabled(false);
			}
		};

		connect(machineEditorTabs, &QTabWidget::currentChanged, &dlg, [updateMachineEditorHeader](int) {
			updateMachineEditorHeader();
		});

		connect(machineSelectAllBtn, &QPushButton::clicked, &dlg, [&machineCheckboxes, updateFloatingMachine]() {
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value()) it.value()->setChecked(true);
			}
			updateFloatingMachine();
		});

		connect(machineClearBtn, &QPushButton::clicked, &dlg, [&machineCheckboxes, updateFloatingMachine]() {
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value()) it.value()->setChecked(false);
			}
			updateFloatingMachine();
		});

		connect(machineEditorSaveBtn, &QPushButton::clicked, &dlg, [this, machineEditorTabs, machineEditorSaveBtn]() {
			auto *tab = machineEditorTabs->currentWidget();
			if (!tab) return;
			auto *editor = tab->findChild<MachineProfileEditor*>();
			if (!editor) return;
			const QString originalName = tab->property("profileOriginalName").toString();
			auto updated = editor->collectProfile();
			if (updated.name.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Save Profile"), QStringLiteral("Profile name cannot be empty."));
				return;
			}

			if (!ProfilesManager::instance().updateMachine(originalName, updated)) {
				QMessageBox::warning(this, QStringLiteral("Save Profile"),
					QStringLiteral("Failed to save profile. A machine with that name may already exist."));
				return;
			}

			// Apply runtime settings if this is the active machine
			if (ProfilesManager::instance().activeMachineName() == updated.name) {
				const QJsonObject ex = updated.extras;
				lastGcodeSettings_.invertY = ex.value(QStringLiteral("invertY")).toBool(lastGcodeSettings_.invertY);
				lastGcodeSettings_.startFrom = laserapp::StartFrom(ex.value(QStringLiteral("startFrom")).toInt(int(lastGcodeSettings_.startFrom)));
				lastGcodeSettings_.useAbsolute = true;
				grblAutoHomeInAbsolute_ = ex.value(QStringLiteral("autoHomeAbsolute")).toBool(grblAutoHomeInAbsolute_);
				xtoolWifiAutoHomeInAbsolute_ = grblAutoHomeInAbsolute_;
				grblAutoUnlockAfterHome_ = ex.value(QStringLiteral("autoUnlockAfterHome")).toBool(grblAutoUnlockAfterHome_);
				if (grblBaudCombo_) {
					const QString baud = QString::number(ex.value(QStringLiteral("serialBaud")).toInt(115200));
					if (grblBaudCombo_->findText(baud) < 0) grblBaudCombo_->addItem(baud);
					grblBaudCombo_->setCurrentText(baud);
				}
				saveMachineType();
			}
			if (updated.name != originalName) {
				tab->setProperty("profileOriginalName", updated.name);
				machineEditorTabs->setTabText(machineEditorTabs->indexOf(tab), updated.name);
				if (ProfilesManager::instance().activeMachineName() == originalName)
					ProfilesManager::instance().setActiveMachine(updated.name);
				applyMachineProfileToCurrentSettings(updated.name);
			}

			// Visual feedback
			statusBar()->showMessage(QStringLiteral("Machine profile \"%1\" saved.").arg(updated.name), 3000);
			machineEditorSaveBtn->setText(QStringLiteral("Saved!"));
			QTimer::singleShot(1500, machineEditorSaveBtn, [machineEditorSaveBtn]() {
				machineEditorSaveBtn->setText(QStringLiteral("Save"));
			});
		});

		// Connect manage button to open profile editor(s) in a right-side compartment
		connect(floatingMachineManageBtn, &QPushButton::clicked, this, [this, &machineCheckboxes, &dlg, machineEditorPane, machineEditorTabs, machineEditorSaveBtn, updateMachineEditorHeader, floatingMachineWidget, positionFloatingOverlays]() {
			// Get selected machine names
			QStringList selectedMachines;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selectedMachines << it.key();
				}
			}
			
			if (selectedMachines.isEmpty()) {
				QMessageBox::information(&dlg, "No Selection", "Please select at least one machine to edit.");
				return;
			}

			machineEditorTabs->clear();

			for (const QString &machineName : selectedMachines) {
				auto mp = ProfilesManager::instance().machineByName(machineName);
				if (mp.name.isEmpty()) continue;

				auto *tab = new QWidget(machineEditorTabs);
				auto *tabLayout = new QVBoxLayout(tab);
				tabLayout->setContentsMargins(0, 0, 0, 0);
				tabLayout->setSpacing(0);

				auto *tabScroll = new QScrollArea(tab);
				tabScroll->setWidgetResizable(true);
				tabScroll->setFrameShape(QFrame::NoFrame);
				tabScroll->setStyleSheet(QStringLiteral(
					"QScrollArea { background: transparent; border: none; }"
					"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
					"QScrollBar::handle:vertical { background: rgba(79,170,255,0.4); border-radius: 4px; }"));

				auto *editor = new MachineProfileEditor(tabScroll);
				editor->setAccentColor(QColor(79, 170, 255));
				editor->loadProfile(mp);
				tabScroll->setWidget(editor);
				tabLayout->addWidget(tabScroll, 1);

				tab->setProperty("profileOriginalName", machineName);
				machineEditorTabs->addTab(tab, machineName);
			}

			if (machineEditorTabs->count() == 0) {
				QMessageBox::information(&dlg, "Profiles", "No editable profiles found for the selected machines.");
				return;
			}

			machineEditorTabs->tabBar()->setVisible(machineEditorTabs->count() > 1);
			machineEditorTabs->setCurrentIndex(0);
			updateMachineEditorHeader();
			machineEditorSaveBtn->setEnabled(true);

			machineEditorPane->setVisible(true);
			floatingMachineWidget->setProperty("targetWidth", 620);
			floatingMachineWidget->setProperty("targetHeight", 560);
			floatingMachineWidget->resize(620, 560);
			positionFloatingOverlays();
		});

		connect(machineEditorCloseBtn, &QPushButton::clicked, this, [machineEditorPane, machineEditorTabs, machineEditorActiveBadge, machineEditorSaveBtn, floatingMachineWidget, positionFloatingOverlays]() {
			machineEditorTabs->clear();
			machineEditorActiveBadge->setText(QStringLiteral("No profile"));
			machineEditorSaveBtn->setEnabled(false);
			machineEditorPane->setVisible(false);
			floatingMachineWidget->setProperty("targetWidth", 360);
			floatingMachineWidget->setProperty("targetHeight", 320);
			floatingMachineWidget->resize(360, 320);
			positionFloatingOverlays();
		});

		// --- Floating Tiling Overlay ---
		if (tilingAvailable) {
			floatingTilingWidget = new QWidget(viewerWithDrawer);
			floatingTilingWidget->setFocusPolicy(Qt::NoFocus);
			floatingTilingWidget->setAttribute(Qt::WA_TranslucentBackground, true);
			floatingTilingWidget->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
			floatingTilingWidget->setStyleSheet("background: rgba(18,22,32,0.92); border: 1px solid rgba(79,170,255,0.3); border-radius: 12px;");
			auto *floatingTilingLayout = new QVBoxLayout(floatingTilingWidget);
			floatingTilingLayout->setContentsMargins(12, 12, 12, 12);
			floatingTilingLayout->setSpacing(8);
			auto *tilingTitleLabel = new QLabel("Tiling", floatingTilingWidget);
			tilingTitleLabel->setStyleSheet("QLabel { color: #7dd3fc; font-size: 12px; font-weight: 600; background: transparent; }");
			floatingTilingLayout->addWidget(tilingTitleLabel);

			auto *tileSizeRow = new QHBoxLayout();
			tileSizeRow->setSpacing(6);
			auto *tileSizeLabel = new QLabel("Size:", floatingTilingWidget);
			tileSizeLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
			tileSizeRow->addWidget(tileSizeLabel);
			auto *floatTileWidthSpin = new QDoubleSpinBox(floatingTilingWidget);
			floatTileWidthSpin->setRange(10.0, 100000.0);
			floatTileWidthSpin->setDecimals(1);
			floatTileWidthSpin->setSuffix(" mm");
			floatTileWidthSpin->setValue(tileWidthSpin->value());
			floatTileWidthSpin->setFixedWidth(100);
			floatTileWidthSpin->setFixedHeight(28);
			floatTileWidthSpin->setStyleSheet(QStringLiteral(
				"QDoubleSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileWidthSpin, &QDoubleSpinBox::setValue);
			connect(tileWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), floatTileWidthSpin, &QDoubleSpinBox::setValue);
			tileSizeRow->addWidget(floatTileWidthSpin);
			auto *tileCrossLabel = new QLabel("×", floatingTilingWidget);
			tileCrossLabel->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");
			tileSizeRow->addWidget(tileCrossLabel);
			auto *floatTileHeightSpin = new QDoubleSpinBox(floatingTilingWidget);
			floatTileHeightSpin->setRange(10.0, 100000.0);
			floatTileHeightSpin->setDecimals(1);
			floatTileHeightSpin->setSuffix(" mm");
			floatTileHeightSpin->setValue(tileHeightSpin->value());
			floatTileHeightSpin->setFixedWidth(100);
			floatTileHeightSpin->setFixedHeight(28);
			floatTileHeightSpin->setStyleSheet(QStringLiteral(
				"QDoubleSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), tileHeightSpin, &QDoubleSpinBox::setValue);
			connect(tileHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), floatTileHeightSpin, &QDoubleSpinBox::setValue);
			tileSizeRow->addWidget(floatTileHeightSpin);
			tileSizeRow->addStretch(1);
			floatingTilingLayout->addLayout(tileSizeRow);

			auto *tileCurrentRow = new QHBoxLayout();
			tileCurrentRow->setSpacing(6);
			auto *tileCurrentLabel = new QLabel("Current Tile:", floatingTilingWidget);
			tileCurrentLabel->setStyleSheet("QLabel { color: #9ac8ff; font-size: 11px; background: transparent; }");
			tileCurrentRow->addWidget(tileCurrentLabel);
			auto *floatTileColSpin = new QSpinBox(floatingTilingWidget);
			floatTileColSpin->setRange(1, tileColSpin->maximum());
			floatTileColSpin->setValue(tileColSpin->value());
			floatTileColSpin->setFixedWidth(60);
			floatTileColSpin->setFixedHeight(28);
			floatTileColSpin->setStyleSheet(QStringLiteral(
				"QSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileColSpin, &QSpinBox::setValue);
			connect(tileColSpin, QOverload<int>::of(&QSpinBox::valueChanged), floatTileColSpin, &QSpinBox::setValue);
			tileCurrentRow->addWidget(floatTileColSpin);
			auto *tileCommaLabel = new QLabel(",", floatingTilingWidget);
			tileCommaLabel->setStyleSheet("QLabel { color: #9ac8ff; background: transparent; }");
			tileCurrentRow->addWidget(tileCommaLabel);
			auto *floatTileRowSpin = new QSpinBox(floatingTilingWidget);
			floatTileRowSpin->setRange(1, tileRowSpin->maximum());
			floatTileRowSpin->setValue(tileRowSpin->value());
			floatTileRowSpin->setFixedWidth(60);
			floatTileRowSpin->setFixedHeight(28);
			floatTileRowSpin->setStyleSheet(QStringLiteral(
				"QSpinBox { background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.25); "
				"border-radius: 5px; padding: 4px 8px; color: #e6f0ff; font-size: 10px; }"));
			connect(floatTileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), tileRowSpin, &QSpinBox::setValue);
			connect(tileRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), floatTileRowSpin, &QSpinBox::setValue);
			tileCurrentRow->addWidget(floatTileRowSpin);
			tileCurrentRow->addStretch(1);
			floatingTilingLayout->addLayout(tileCurrentRow);

			auto *tileNavRow = new QHBoxLayout();
			tileNavRow->setSpacing(6);
			auto *floatTilePrevBtn = new QPushButton("◀ Previous", floatingTilingWidget);
			auto *floatTileNextBtn = new QPushButton("Next ▶", floatingTilingWidget);
			auto tileNavBtnStyle = QStringLiteral(
				"QPushButton { background: rgba(79,170,255,0.2); border: 1px solid rgba(79,170,255,0.4); "
				"border-radius: 6px; padding: 6px 12px; color: #b7dcff; font-size: 10px; font-weight: 500; }"
				"QPushButton:hover { background: rgba(79,170,255,0.35); }");
			floatTilePrevBtn->setStyleSheet(tileNavBtnStyle);
			floatTileNextBtn->setStyleSheet(tileNavBtnStyle);
			floatTilePrevBtn->setFixedHeight(30);
			floatTileNextBtn->setFixedHeight(30);
			connect(floatTilePrevBtn, &QPushButton::clicked, tilePrevBtn, &QToolButton::click);
			connect(floatTileNextBtn, &QPushButton::clicked, tileNextBtn, &QToolButton::click);
			tileNavRow->addWidget(floatTilePrevBtn);
			tileNavRow->addWidget(floatTileNextBtn);
			floatingTilingLayout->addLayout(tileNavRow);

			auto *floatTileGridLabel = new QLabel(floatingTilingWidget);
			floatTileGridLabel->setStyleSheet("QLabel { background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.2); "
				"border-radius: 5px; padding: 6px 10px; color: #9ac8ff; font-size: 10px; }");
			floatTileGridLabel->setText(tileGridLabel->text());
			auto updateFloatTileGridLabel = [tileGridLabel, floatTileGridLabel]() { 
				if (floatTileGridLabel) floatTileGridLabel->setText(tileGridLabel->text()); 
			};
			auto *floatTileGridSyncTimer = new QTimer(&dlg);
			floatTileGridSyncTimer->setInterval(250);
			connect(floatTileGridSyncTimer, &QTimer::timeout, &dlg, updateFloatTileGridLabel);
			floatTileGridSyncTimer->start();
			floatingTilingLayout->addWidget(floatTileGridLabel);

			auto *tilingFloatEnableTimer = new QTimer(&dlg);
			tilingFloatEnableTimer->setInterval(200);
			connect(tilingFloatEnableTimer, &QTimer::timeout, &dlg, [tilePrevBtn, tileNextBtn, floatTilePrevBtn, floatTileNextBtn]() {
				if (floatTilePrevBtn) floatTilePrevBtn->setEnabled(tilePrevBtn ? tilePrevBtn->isEnabled() : false);
				if (floatTileNextBtn) floatTileNextBtn->setEnabled(tileNextBtn ? tileNextBtn->isEnabled() : false);
			});
			tilingFloatEnableTimer->start();

			floatingTilingLayout->addStretch(1);
			floatingTilingWidget->setFixedSize(280, 260);
			floatingTilingWidget->setVisible(false);
		}

		// Connect floating overlay controls to main controls
		connect(floatingConsoleSendBtn, &QPushButton::clicked, this, [this, floatingConsoleInput]() {
			QString cmd = floatingConsoleInput->text().trimmed();
			if (!cmd.isEmpty()) { grbl_.sendImmediateLine(cmd); floatingConsoleInput->clear(); }
		});
		connect(floatingConsoleInput, &QLineEdit::returnPressed, floatingConsoleSendBtn, &QPushButton::click);

		connect(floatFrameBtn, &QPushButton::clicked, this, [this]() { frameActiveMachine(); });
		connect(floatFrameOutlineBtn, &QPushButton::clicked, this, [this]() { enqueueFrameOutline(); });
		connect(floatUnlockBtn, &QPushButton::clicked, this, [this]() { if (grblUnlockButton_) grblUnlockButton_->click(); });
		connect(floatHomeBtn, &QPushButton::clicked, this, [this, jogHome]() { if (jogHome) jogHome->click(); });
		connect(floatPauseBtn, &QPushButton::clicked, this, [this]() { if (grblPauseButton_) grblPauseButton_->click(); });
		connect(floatCancelBtn, &QPushButton::clicked, this, [this]() { if (grblCancelSendButton_) grblCancelSendButton_->click(); });
		connect(floatSendBtn, &QPushButton::clicked, this, [this, sendNowTab]() { if (sendNowTab) sendNowTab->trigger(); });

		// Sync console output
		auto updateFloatingConsole = [this, floatingConsoleOutput]() {
			if (grblConsoleLogMini_) {
				QString text = grblConsoleLogMini_->toPlainText();
				QStringList lines = text.split('\n');
				if (lines.size() > 80) lines = lines.mid(lines.size() - 80);
				floatingConsoleOutput->setPlainText(lines.join('\n'));
				floatingConsoleOutput->verticalScrollBar()->setValue(floatingConsoleOutput->verticalScrollBar()->maximum());
			}
		};
		auto *floatingConsoleUpdateTimer = new QTimer(&dlg);
		floatingConsoleUpdateTimer->setInterval(500);
		connect(floatingConsoleUpdateTimer, &QTimer::timeout, &dlg, updateFloatingConsole);
		floatingConsoleUpdateTimer->start();

		// Sync G-code output
		auto updateFloatingGcode = [floatingGcodeEdit, gcodeFloatInfoLabel, &gcodeActive]() {
			if (!gcodeActive.isEmpty()) {
				QStringList lines = gcodeActive.split('\n');
				int lineCount = lines.size();
				if (lineCount > 50) {
					lines = lines.mid(0, 20) + QStringList{"...", QString("(%1 lines total)").arg(lineCount), "..."} + lines.mid(lineCount - 15);
				}
				floatingGcodeEdit->setPlainText(lines.join('\n'));
				gcodeFloatInfoLabel->setText(QString("%1 lines").arg(lineCount));
			} else {
				floatingGcodeEdit->setPlainText("G-code will appear here...");
				gcodeFloatInfoLabel->setText("Waiting for G-code");
			}
		};
		auto *floatingGcodeUpdateTimer = new QTimer(&dlg);
		floatingGcodeUpdateTimer->setInterval(1000);
		connect(floatingGcodeUpdateTimer, &QTimer::timeout, &dlg, updateFloatingGcode);
		floatingGcodeUpdateTimer->start();

		// --- Floating Warnings Overlay ---
		// Reparent and configure warnRow as a floating widget at the top of the viewer
		warnRow->setParent(viewerWithDrawer);
		warnRow->setFocusPolicy(Qt::NoFocus);
		warnRow->setAttribute(Qt::WA_TranslucentBackground, false);
		warnRow->setWindowFlags(Qt::Widget | Qt::FramelessWindowHint);
		warnRow->setStyleSheet(
			"#processJobWarnings { background: rgba(255,196,0,0.10); border: 1px solid rgba(255,196,0,0.25); border-radius: 8px; padding: 6px; }");
		warnRow->raise(); // Ensure it's on top
		warnRow->setVisible(false); // Initially hidden, updateWarningsUi will show if needed



		grid->addWidget(viewerWithDrawer, 0, 0, 1, 3);

		if (tilingBox) {

			tilingBox->setVisible(false);

		}



		grid->setColumnStretch(0, 1);

		grid->setColumnStretch(1, 1);

		grid->setColumnStretch(2, 0);

		grid->setColumnStretch(3, 0);

		grid->setRowStretch(0, 1);



		layout->addWidget(processBody, 1);




			dlg.setStyleSheet(QStringLiteral(

			"#processJobDialog { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0d1118, stop:1 #0a0e14); }"

			"#processJobDivider { color: rgba(255,255,255,0.08); }"

			"#processJobHeader QLabel { color: #e6f0ff; }"

			"#processJobWarnings { background: rgba(255,196,0,0.10); border: 1px solid rgba(255,196,0,0.25); border-radius: 8px; padding: 6px; }"

			"#processJobPreview { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.08); border-radius: 12px; padding: 4px; }"

			"#processJobControlPanel { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.08); border-radius: 10px; }"

			"#processJobDialog QTabBar::tab { background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); border-radius: 999px; padding: 6px 14px; margin-right: 6px; color: #8cb8e0; font-weight: 600; }"

			"#processJobDialog QTabBar::tab:selected { background: rgba(79,170,255,0.20); border-color: rgba(79,170,255,0.5); color: #e6f0ff; }"

			"#processJobDialog QTabBar::tab:hover:!selected { background: rgba(79,170,255,0.12); color: #b7dcff; }"

			"#processJobDialog QGroupBox { background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.10); border-radius: 8px; margin-top: 6px; }"

			"#processJobDialog QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 6px; color: #cfe3ff; }"

			"#processJobAdvancedRow QPushButton { min-height: 22px; padding: 3px 8px; font-size: 12px; border-radius: 6px; background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); }"

			"#processJobAdvancedRow QPushButton:hover { background: rgba(255,255,255,0.10); }"

			// Input controls styling

			"#processJobControlPanel QSpinBox, #processJobControlPanel QDoubleSpinBox, #processJobControlPanel QComboBox {"

			" background: rgba(0,0,0,0.25); border: 1px solid rgba(79,170,255,0.2); border-radius: 6px; padding: 4px 8px; color: #e6f0ff; }"

			"#processJobControlPanel QSpinBox:focus, #processJobControlPanel QDoubleSpinBox:focus, #processJobControlPanel QComboBox:focus {"

			" border-color: rgba(79,170,255,0.5); }"

			"#processJobControlPanel QSpinBox::up-button, #processJobControlPanel QDoubleSpinBox::up-button,"

			"#processJobControlPanel QSpinBox::down-button, #processJobControlPanel QDoubleSpinBox::down-button {"

			" background: rgba(79,170,255,0.1); border: none; border-radius: 2px; }"

			"#processJobControlPanel QSpinBox::up-button:hover, #processJobControlPanel QDoubleSpinBox::up-button:hover,"

			"#processJobControlPanel QSpinBox::down-button:hover, #processJobControlPanel QDoubleSpinBox::down-button:hover {"

			" background: rgba(79,170,255,0.25); }"

			"#processJobControlPanel QCheckBox { color: #cfe3ff; spacing: 6px; }"

			"#processJobControlPanel QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; "

			" background: rgba(0,0,0,0.3); border: 1px solid rgba(79,170,255,0.3); }"

			"#processJobControlPanel QCheckBox::indicator:checked { background: rgba(79,170,255,0.4); border-color: rgba(79,170,255,0.6); }"

			"#processJobControlPanel QLabel { color: #9ac8ff; }"

			"QDialog QToolButton[subtle=\"true\"] { background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.12); color: #cfe3ff; padding: 2px 10px; }"

			"QDialog QToolButton[subtle=\"true\"]:hover { background: rgba(255,255,255,0.10); }"

			"#processJobDialog QPushButton, #processJobDialog QToolButton { padding: 6px 14px; min-height: 30px; border-radius: 999px; }"

			"QDialog QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

			"QDialog QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

			"QDialog QPushButton:hover, QDialog QToolButton:hover { background: rgba(255,255,255,0.12); border-color: rgba(255,255,255,0.28); }"

			"QDialog QPushButton[primary=\"true\"], QDialog QToolButton[primary=\"true\"] {"

			" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(64,180,255,0.95), stop:1 rgba(52,120,240,0.95));"

			" border: 1px solid rgba(120,200,255,0.9); color: white; font-weight: 600; }"

			"QDialog QPushButton[primary=\"true\"]:hover, QDialog QToolButton[primary=\"true\"]:hover {"

			" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(80,200,255,1.0), stop:1 rgba(64,140,255,1.0)); }"

			"QDialog QPushButton[secondary=\"true\"] {"

			" background: transparent; border: 1px solid rgba(255,255,255,0.18); color: #cfe3ff; }"

			"QDialog QPushButton[secondary=\"true\"]:hover {"

			" background: rgba(255,255,255,0.08); }"

			"QDialog QToolButton[warningBadge=\"true\"] {"

			" background: rgba(255, 196, 0, 0.18); border: 1px solid rgba(255,196,0,0.6); color: #ffd27a; font-weight: 600; }"

			"QDialog QToolButton[warningBadge=\"true\"]:hover {"

			" background: rgba(255, 196, 0, 0.28); }"

			// Overlay combo boxes (Start From / Job Origin - above preview canvas)
			"#processJobPreview QComboBox {"
			" background: rgba(0,0,0,0.25);"
			" border: 1px solid rgba(79,170,255,0.2);"
			" border-radius: 6px;"
			" padding: 4px 8px;"
			" color: #e6f0ff;"
			" min-height: 18px;"
			" font-size: 12px;"
			"}"
			"#processJobPreview QComboBox:hover {"
			" border-color: rgba(79,170,255,0.5);"
			"}"
			"#processJobPreview QComboBox::drop-down {"
			" border: none;"
			" width: 16px;"
			"}"
			"#processJobPreview QComboBox::down-arrow {"
			" image: none;"
			" border-left: 4px solid transparent;"
			" border-right: 4px solid transparent;"
			" border-top: 5px solid rgba(230,240,255,0.6);"
			" margin-right: 4px;"
			"}"
			"#processJobPreview QComboBox QAbstractItemView {"
			" background: rgba(20, 24, 32, 245);"
			" border: 1px solid rgba(79,170,255,0.3);"
			" color: #e6f0ff;"
			" selection-background-color: rgba(56,189,248,0.25);"
			"}"

			"#processJobDialog QPushButton[chip=true], #processJobDialog QToolButton[chip=true] {"

			" color: #e6edf3; background-color: rgba(20, 24, 32, 200);"

			" border: 1px solid rgba(148, 163, 184, 0.25); border-radius: 9px; padding: 2px 8px; min-height: 0px; }"

			"#processJobDialog QPushButton[chip=true]:hover, #processJobDialog QToolButton[chip=true]:hover {"

			" background-color: rgba(20, 24, 32, 200); border-color: rgba(148, 163, 184, 0.25); }"

			"#processJobDialog QPushButton[chipActive=true], #processJobDialog QToolButton[chipActive=true] {"

			" background-color: rgba(56,189,248,0.25); border: 1px solid rgba(56,189,248,0.6); }"

		));

		applyChipProps(modePillBtn, previewModeIndex == 1);

		applyChipProps(machineChip, false);

		applyChipProps(areaChip, false);

		applyChipProps(fitChip, false);



		auto saveGcode = [this, &gcodeActive] {

			const QString path = QFileDialog::getSaveFileName(

				this,

				"Save G-code",

				QFileInfo(currentPath_).absolutePath(),

				"G-code (*.gcode *.nc);;All Files (*.*)");

			if (path.isEmpty()) {

				return;

			}

			QSaveFile file(path);

			if (!file.open(QIODevice::WriteOnly)) {

				QMessageBox::critical(this, "Save Failed", QString("Failed to write file:\n%1").arg(path));

				return;

			}

			const QByteArray bytes = gcodeActive.toUtf8();

			if (file.write(bytes) != bytes.size() || !file.commit()) {

				QMessageBox::critical(this, "Save Failed", "Failed while writing the file.");

				return;

			}

			statusBar()->showMessage("G-code saved.", 2000);

		};

		connect(saveGcodeTab, &QAction::triggered, this, [saveGcode]() {

			saveGcode();

		});

		// Button bar Save/Close connections
		connect(printPreviewBtn, &QPushButton::clicked, this, &MainWindow::printPreviewToolpath);
		connect(printGcodeBtn, &QPushButton::clicked, this, [this, &gcodeActive]() {
			printGcodeText(gcodeActive);
		});
		connect(saveBtn, &QPushButton::clicked, this, [saveGcode]() { saveGcode(); });
		connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);

		connect(sendXtoolTab, &QAction::triggered, this, [this, &gcodeActive, &warningsActive] {

			sendGcodeToXtoolWifi(gcodeActive, warningsActive);

		});

		connect(wifiStartStream, &QAction::triggered, this, [this]() {

			xtoolWifiStartMode_ = 0;

			saveMachineType();

		});

		connect(wifiStartUploadOnly, &QAction::triggered, this, [this]() {

			xtoolWifiStartMode_ = 1;

			saveMachineType();

		});



		// Helper lambda to get all selected machine names (for multi-machine sending)
		auto getSelectedMachines = [&machineCheckboxes]() -> QStringList {
			QStringList selected;
			for (auto it = machineCheckboxes.begin(); it != machineCheckboxes.end(); ++it) {
				if (it.value() && it.value()->isChecked()) {
					selected << it.key();
				}
			}
			return selected;
		};

		auto queueProcessJob = [this, &gcodeActive, &warningsActive, getSelectedMachines](bool startNow) {

			// Route through active streaming controller if available (Smoothie, etc.)
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected
					&& ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					if (ctrl->isSending()) {
						QMessageBox::information(this, QStringLiteral("Send to Machine"),
							QString(QStringLiteral("%1 is already processing.")).arg(ctrl->displayName()));
						return;
					}
					ctrl->sendProgram(gcodeActive);
					statusBar()->showMessage(QString(QStringLiteral("%1: Sending job...")).arg(ctrl->displayName()), 2500);
					return;
				}
			}

			// Route through xTool WiFi if connected
			const SendMethod method = activeMachinePreferredSendMethod();
			if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
				sendGcodeToXtoolWifi(gcodeActive, warningsActive);
				return;
			}

			if (!grbl_.isConnected()) {

				QMessageBox::information(this, "Send to Machine", "Not connected to any machine.");

				return;

			}

			if (grbl_.isSending()) {

				QMessageBox::information(this, "Send to Machine", "Current machine is already processing.");

				return;

			}

			if (!warningsActive.trimmed().isEmpty()) {

				grbl_.onLogLine(QString("[warning] %1").arg(warningsActive.trimmed()));

			}

			// Get selected machines for batch sending
			QStringList selectedMachines = getSelectedMachines();
			
			if (selectedMachines.isEmpty()) {
				QMessageBox::warning(this, "Machine Selection", "Please select at least one machine to send to.");
				return;
			}

			// If multiple machines selected, send to each one sequentially
			if (selectedMachines.size() > 1) {
				grbl_.onLogLine(QString("[info] Sending job to %1 machines: %2").arg(selectedMachines.size()).arg(selectedMachines.join(", ")));
				
				// Queue the job with a note about multi-machine sending
				QString jobName = QString("Process Job → %1 machines").arg(selectedMachines.size());
				enqueueGrblGcodeJob(jobName, gcodeActive, startNow);
				
				statusBar()->showMessage(QString("Sending job to %1 machine%2…").arg(selectedMachines.size()).arg(selectedMachines.size() > 1 ? "s" : ""), 3000);
			} else {
				// Single machine: use standard send
				// Apply the selected machine profile first
				if (!selectedMachines.isEmpty()) {
					const QString selectedMachine = selectedMachines.first();
					const QString activeMachine = ProfilesManager::instance().activeMachineName();
					if (selectedMachine != activeMachine) {
						applyMachineProfileToCurrentSettings(selectedMachine);
					}
				}
				
				enqueueGrblGcodeJob("Process Job", gcodeActive, startNow);
				statusBar()->showMessage(startNow ? "Sending job to machine…" : "Queued job for machine…", 2000);
			}

		};

		connect(sendNowTab, &QAction::triggered, this, [queueProcessJob]() {

			queueProcessJob(true);

		});

		connect(queueActionTab, &QAction::triggered, this, [queueProcessJob]() {

			queueProcessJob(false);

		});



		// Restore machine control docks when dialog closes

		QObject::connect(&dlg, &QDialog::finished, this, [this, dockStateBefore, embeddedDocks, grblConnectionWasVisible, runJobCompactState]() {

			for (const auto &state : embeddedDocks) {

				if (!state.dock) continue;

				state.dock->setParent(this);

				state.dock->setFeatures(state.features);

				if (state.wasFloating) {

					state.dock->setFloating(true);

				}

				state.dock->setVisible(state.wasVisible);


			}

			if (runJobCompactState.valid) {

				if (runJobSummaryLabel_) {

					runJobSummaryLabel_->setWordWrap(runJobCompactState.summaryWordWrap);

					runJobSummaryLabel_->setMaximumHeight(runJobCompactState.summaryMaxHeight);

				}

				if (runJobSetupBox_) {

					runJobSetupBox_->setVisible(runJobCompactState.setupVisible);

				}

				if (runJobEstimateLabel_) {

					runJobEstimateLabel_->setVisible(runJobCompactState.estimateVisible);

				}

				if (runJobDetailsButton_) {

					runJobDetailsButton_->setVisible(runJobCompactState.detailsVisible);

				}

				if (runJobBoundsLabel_) {

					runJobBoundsLabel_->setVisible(runJobCompactState.boundsVisible);

				}

				if (runJobIssuesBox_) {

					runJobIssuesBox_->setVisible(runJobCompactState.issuesVisible);

				}

				if (runJobUpdateBtn_) {

					runJobUpdateBtn_->setVisible(runJobCompactState.updateVisible);

				}

				if (runJobProcessBtn_) {

					runJobProcessBtn_->setVisible(runJobCompactState.processVisible);

				}

				if (runJobQueueBtn_) {

					runJobQueueBtn_->setVisible(runJobCompactState.sendVisible);

				}

				if (runJobAdvancedPanel_) {

					runJobAdvancedPanel_->setVisible(runJobCompactState.advancedVisible);

				}

				if (runJobAdvancedToggle_) {

					runJobAdvancedToggle_->setChecked(runJobCompactState.advancedToggleChecked);

				}

				if (runJobDock_) {

					if (auto *runJobRoot = runJobDock_->widget()) {

						if (auto *runJobLayout = qobject_cast<QVBoxLayout *>(runJobRoot->layout())) {

							runJobLayout->setContentsMargins(runJobCompactState.margins);

							runJobLayout->setSpacing(runJobCompactState.spacing);

						}

					}

				}

			}

			restoreState(dockStateBefore);

			if (grblConnectionDock_) grblConnectionDock_->setVisible(grblConnectionWasVisible);

			syncDockToggleActionsFromVisibility();

			if (preview_) {

				preview_->clearJobBoundsRect();

			}

		});

	dlg.exec();
}



// ===== END OF FUNCTION =====
void MainWindow::enqueueFrameJobBounds() {
		// Check for xTool Wi-Fi first
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			if (!runJobLastHasBounds_) {
				refreshRunJobDock(true);
			}
			if (!runJobLastHasBounds_) {
				statusBar()->showMessage("No job bounds available. Click Update first.", 2500);
				return;
			}
			frameXtoolWifiBounds(runJobLastBounds_);
			return;
		}

		// Try active controller next
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				if (!runJobLastHasBounds_) {
					refreshRunJobDock(true);
				}
				if (!runJobLastHasBounds_) {
					statusBar()->showMessage("No job bounds available. Click Update first.", 2500);
					return;
				}
				if (ctrl->frame(runJobLastBounds_, 1000.0)) {
					statusBar()->showMessage(QString("%1: Framing job bounds...").arg(ctrl->displayName()), 2500);
				} else {
					statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 2500);
				}
				return;
			}
		}

		// Fallback to GRBL
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 2500);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);
			return;
		}
		if (!runJobLastHasBounds_) {
			refreshRunJobDock(true);
		}
		if (!runJobLastHasBounds_) {

			statusBar()->showMessage("No job bounds available. Click Update first.", 2500);

			return;

		}

		QString warnings;

		const QString gcode = buildFrameGcodeForBoundsMm(runJobLastBounds_, &warnings);

		if (gcode.isEmpty()) {

			statusBar()->showMessage(warnings.isEmpty() ? "No frame G-code." : warnings, 2500);

			return;

		}

		if (!warnings.isEmpty()) {

			grbl_.onLogLine(QString("[frame warning] %1").arg(warnings));

		}

		enqueueGrblGcodeJob("Frame: Job Bounds", gcode, true);

	}
void MainWindow::enqueueFrameOutline() {
		// Frame the actual shape outlines (silhouettes) instead of bounding box
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("No document available.", 2500);
			return;
		}

		// Check for xTool Wi-Fi first - fall back to bounds frame for outlines
		const SendMethod method = activeMachinePreferredSendMethod();
		if (method == SendMethod::XtoolWifi && xtoolWifiConnected_) {
			if (!runJobLastHasBounds_) {
				refreshRunJobDock(true);
			}
			if (!runJobLastHasBounds_) {
				statusBar()->showMessage("No job bounds available. Click Update first.", 2500);
				return;
			}
			frameXtoolWifiBounds(runJobLastBounds_);
			return;
		}

		// Try active controller next
		if (auto *ctrl = getActiveController()) {
			if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
				// Check if controller supports G-code streaming for outline framing
				if (ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					// Controllers like Smoothie can stream G-code for actual outline
					if (ctrl->isSending()) {
						statusBar()->showMessage(QString("%1: Already sending. Cancel or wait.").arg(ctrl->displayName()), 2500);
						return;
					}
					QString warnings;
					const QString gcode = buildFrameOutlineGcode(&warnings);
					if (gcode.isEmpty()) {
						statusBar()->showMessage(warnings.isEmpty() ? "No frame outline G-code." : warnings, 2500);
						return;
					}
					if (!warnings.isEmpty()) {
						qDebug() << QString("[%1 frame outline warning] %2").arg(ctrl->displayName(), warnings);
					}
					if (ctrl->sendProgram(gcode, 0)) {
						statusBar()->showMessage(QString("%1: Framing outline...").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Failed to start outline frame").arg(ctrl->displayName()), 2500);
					}
					return;
				} else {
					// For non-streaming controllers (Ruida, Galvo, etc.), fall back to bounds frame
					// (these controllers don't support arbitrary path streaming)
					if (!runJobLastHasBounds_) {
						refreshRunJobDock(true);
					}
					if (!runJobLastHasBounds_) {
						statusBar()->showMessage("No job bounds available. Click Update first.", 2500);
						return;
					}
					if (ctrl->frame(runJobLastBounds_, 1000.0)) {
						statusBar()->showMessage(QString("%1: Framing bounds (outline not supported)").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Frame failed").arg(ctrl->displayName()), 2500);
					}
					return;
				}
			}
		}

		// GRBL fallback: generate G-code for actual outline
		if (!grbl_.isConnected()) {
			statusBar()->showMessage("Connect to GRBL first.", 2500);
			return;
		}
		if (grbl_.isSending()) {
			statusBar()->showMessage("Already sending. Cancel or wait for completion.", 2500);
			return;
		}

		QString warnings;
		const QString gcode = buildFrameOutlineGcode(&warnings);
		if (gcode.isEmpty()) {
			statusBar()->showMessage(warnings.isEmpty() ? "No frame outline G-code." : warnings, 2500);
			return;
		}
		if (!warnings.isEmpty()) {
			grbl_.onLogLine(QString("[frame outline warning] %1").arg(warnings));
		}

		enqueueGrblGcodeJob("Frame: Outline", gcode, true);
	}
void MainWindow::refreshRunJobDock(bool recompute) {

		if (!runJobSummaryLabel_ || !runJobIssuesBox_ || !runJobEstimateLabel_ || !runJobBoundsLabel_ || !runJobSetupLabel_) {

			return;

		}



		QStringList issues;

		QString nextActionId;

		QString nextActionLabel;

		// Build status line based on active machine's preferred controller
		const SendMethod sendMethod = activeMachinePreferredSendMethod();
		QString connectionStatus;
		
		if (sendMethod == SendMethod::XtoolWifi) {
			// Extract Wi-Fi status from status label
			QString wifiStatus = QStringLiteral("-");
			if (xtoolWifiStatusLabel_ && xtoolWifiStatusLabel_->isVisible()) {
				const QString fullText = xtoolWifiStatusLabel_->text();
				const int colonPos = fullText.indexOf(':');
				if (colonPos >= 0 && colonPos + 1 < fullText.length()) {
					wifiStatus = fullText.mid(colonPos + 1).trimmed();
				}
			}
			connectionStatus = QStringLiteral("Wi‑Fi: %1").arg(wifiStatus);
		} else if (sendMethod == SendMethod::Ruida) {
			// Show Ruida controller status
			if (ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected) {
				connectionStatus = QStringLiteral("Ruida: Connected");
			} else {
				connectionStatus = QStringLiteral("Ruida: Not connected");
			}
		} else {
			// GRBL or other - show GRBL connection with transport type
			if (grbl_.isConnected()) {
				// Determine if Serial or TCP based on baud rate (0 = TCP mode)
				const auto session = activeGrblSession();
				const bool isTcp = (session.baudRate == 0);
				connectionStatus = isTcp ? QStringLiteral("GRBL: Connected (TCP)") 
				                         : QStringLiteral("GRBL: Connected (Serial)");
			} else {
				connectionStatus = QStringLiteral("GRBL: Not connected");
			}
		}
		
		runJobSummaryLabel_->setText(QStringLiteral("Machine: %1    %2")

						.arg(machineTypeDisplayName(machineType_))

						.arg(connectionStatus));

		const bool hasDoc = structuredDoc_.has_value();

		const bool hasShapes = hasDoc && !structuredDoc_->shapes.isEmpty();

		bool anyOutputEnabled = false;

		if (hasDoc) {

			for (const auto &sh : structuredDoc_->shapes) {

				if (sh.outputEnabled) {

					anyOutputEnabled = true;

					break;

				}

			}

		}



		// Machine/material selection status (used for guided next-steps).

		const QString activeMachineName = ProfilesManager::instance().activeMachineName().trimmed();

		const QString activeMaterialName = ProfilesManager::instance().activeMaterialName().trimmed();

		const bool hasMachineProfile = !activeMachineName.isEmpty();

		const bool hasMaterial = !activeMaterialName.isEmpty();



		// Job Setup summary (confidence surface).

		QString matLine = QStringLiteral("Material: --");

		if (hasMaterial) {

			const auto m = ProfilesManager::instance().materialByName(activeMaterialName);

			if (!m.name.trimmed().isEmpty()) {

				matLine = QStringLiteral("Material: -%1 (%2 mm)").arg(m.name.trimmed()).arg(m.thicknessMm, 0, 'f', 2);

			} else {

				matLine = QStringLiteral("Material: -%1").arg(activeMaterialName);

			}

		}

		const QString machineLine = hasMachineProfile

			? QStringLiteral("Machine profile: %1").arg(activeMachineName)

			: QStringLiteral("Machine profile: -");

		const QString workspaceLine = QStringLiteral("Work area: %1×%2 mm").arg(lastGcodeSettings_.canvasWidthMm, 0, 'f', 0).arg(lastGcodeSettings_.canvasHeightMm, 0, 'f', 0);

		const QString opticsLine = QStringLiteral("Beam: %1 mm    Kerf: %2 mm").arg(lastGcodeSettings_.beamWidthMm, 0, 'f', 3).arg(lastGcodeSettings_.kerfWidthMm, 0, 'f', 3);

		const QString unitsLine = QStringLiteral("Units: %1 mm per SVG unit").arg(lastGcodeSettings_.mmPerSvgUnit, 0, 'f', 4);

		runJobSetupLabel_->setText(QStringLiteral("%1\n%2\n%3\n%4")

							.arg(machineLine)

							.arg(matLine)

							.arg(workspaceLine)

							.arg(opticsLine + QStringLiteral("    •    ") + unitsLine));



		auto checklistLine = [](bool ok, const QString &label, const QString &linkHtml) {

			const QString mark = ok ? QStringLiteral("[OK]") : QStringLiteral("[ ]");

			if (linkHtml.isEmpty()) return QStringLiteral("<li>%1 %2</li>").arg(mark, label);

			return QStringLiteral("<li>%1 %2 - %3</li>").arg(mark, label, linkHtml);

		};



		// Check if auto-mapping is recommended (layer op doesn't match content).

		bool autoMapRecommended = false;

		int autoMapRecommendationCount = 0;

		if (hasShapes) {

			QVector<bool> layerHasImage(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasFill(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasText(structuredDoc_->layers.size(), false);

			QVector<bool> layerHasStrokeOnly(structuredDoc_->layers.size(), false);

			QVector<double> layerMaxStrokeWidth(structuredDoc_->layers.size(), 0.0);

			QSettings s;

			double scoreStrokeWidth = s.value(QStringLiteral("AutoMap/scoreStrokeWidthMm"), 0.35).toDouble();

			if (!std::isfinite(scoreStrokeWidth)) scoreStrokeWidth = 0.35;

			scoreStrokeWidth = std::clamp(scoreStrokeWidth, 0.01, 5.0);

			for (const auto &sh : structuredDoc_->shapes) {

				if (!sh.outputEnabled) continue;

				if (sh.layerIndex < 0 || sh.layerIndex >= structuredDoc_->layers.size()) continue;

				if (sh.type == laserapp::SvgShapeType::Image) layerHasImage[sh.layerIndex] = true;

				if (sh.type == laserapp::SvgShapeType::Text) layerHasText[sh.layerIndex] = true;

				if (!sh.style.fillNone) layerHasFill[sh.layerIndex] = true;

				const bool strokePresent = (sh.style.strokeStyle != Qt::NoPen) && (sh.style.strokeWidth > 0.0);

				if (strokePresent && sh.style.fillNone) layerHasStrokeOnly[sh.layerIndex] = true;

				if (strokePresent) layerMaxStrokeWidth[sh.layerIndex] = std::max(layerMaxStrokeWidth[sh.layerIndex], sh.style.strokeWidth);

			}

			for (int i = 0; i < structuredDoc_->layers.size(); ++i) {

				const auto &layer = structuredDoc_->layers[i];

				bool wantsEngraveFill = layerHasImage[i] || layerHasFill[i];

				bool wantsEngraveLine = layerHasText[i] || (layerHasStrokeOnly[i] && layerMaxStrokeWidth[i] > 0.0 && layerMaxStrokeWidth[i] <= scoreStrokeWidth);

				bool mismatch = false;

				if (wantsEngraveFill) {

					mismatch = !(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill);

				} else if (wantsEngraveLine) {

					mismatch = !(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Line);

				}

				if (mismatch) {

					autoMapRecommendationCount++;

				}

			}

			autoMapRecommended = (autoMapRecommendationCount > 0);

		}



		// Required gates.

		if (!hasDoc) {

			issues << QStringLiteral("No document loaded.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("open");

				nextActionLabel = QStringLiteral("Open…");

			}

		} else if (!hasShapes) {

			issues << QStringLiteral("Document has no shapes.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("import-svg");

				nextActionLabel = QStringLiteral("Import SVG…");

			}

		} else if (!anyOutputEnabled) {

			issues << QStringLiteral("All shapes are disabled for output.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("show-cuts");

				nextActionLabel = QStringLiteral("Show Cuts && Layers");

			}

		}



		// Strongly recommended (pro feel).

		if (hasShapes && !hasMachineProfile) {

			issues << QStringLiteral("No machine profile selected (bed size/power/speeds)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("select-machine");

				nextActionLabel = QStringLiteral("Select Machine…");

			}

		}

		if (hasShapes && !hasMaterial) {

			issues << QStringLiteral("No material selected (speeds/power defaults may be wrong)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("show-materials");

				nextActionLabel = QStringLiteral("Show Materials");

			}

		}

		if (hasShapes && autoMapRecommended) {

			issues << QStringLiteral("Layer operations may not match the content (auto-map recommended)." );

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("auto-map-apply");

				nextActionLabel = QStringLiteral("Auto Map + Apply");

			}

		}



		if (recompute) {

			runJobLastHasEstimate_ = false;

			runJobLastHasBounds_ = false;

			runJobLastGcode_.clear();

			runJobLastWarnings_.clear();



			// Compute G-code in a background thread to avoid blocking the UI.

			if (structuredDoc_.has_value() && !structuredDoc_->shapes.isEmpty()) {

				const auto docCopy = *structuredDoc_;

				const auto settingsCopy = lastGcodeSettings_;

				qDebug() << "[refreshRunJobDock] startFrom=" << int(settingsCopy.startFrom)
					<< "useAbsolute=" << settingsCopy.useAbsolute
					<< "jobOrigin=" << int(settingsCopy.jobOrigin);

				// Show immediate feedback.

				runJobEstimateLabel_->setText(QStringLiteral("Computing…"));

				QFuture<laserapp::GcodeResult> fut = QtConcurrent::run([docCopy, settingsCopy]() {

					return laserapp::generateGrblLaserGcode(docCopy, settingsCopy);

				});

				QFutureWatcher<laserapp::GcodeResult> *fw = new QFutureWatcher<laserapp::GcodeResult>(this);

				// Use QPointer to guard against MainWindow being destroyed during async operation

				QPointer<MainWindow> self = this;

				connect(fw, &QFutureWatcher<laserapp::GcodeResult>::finished, this, [self, fw, settingsCopy]() {

					if (!self) {

						// MainWindow was destroyed; just clean up

						fw->deleteLater();

						return;

					}

					const laserapp::GcodeResult res = fw->future().result();

					self->runJobLastWarnings_ = res.warnings;

					self->runJobLastGcode_ = res.gcode;

					// Estimate and preview parsing can be expensive; run them in a worker too.

					// Copy necessary values to avoid capturing 'this' in the worker

					const auto machineType = self->machineType_;

					const int laserWatts = self->machineLaserWatts_;

					QFuture<EstimateResult> fut2 = QtConcurrent::run([res, settingsCopy, machineType, laserWatts]() {

						EstimateResult er;

						const int wattsForEstimate = (machineType == laserapp::MachineType::GrblLaser) ? laserWatts : 0;

						er.estimate = estimateGcode(res.gcode, settingsCopy, wattsForEstimate);

						er.segs = parseGcodeForPreview(res.gcode, 120000, 200000, nullptr);

						// compute bounds

						QRectF bAll; bool anyAll = false; QRectF bLaser; bool anyLaser = false;

						for (const auto &s : er.segs) {

							const QRectF segB = QRectF(s.a, s.b).normalized();

							bAll = anyAll ? (bAll | segB) : segB; anyAll = true;

							if (!s.rapid && s.laserOn && s.powerS > 0) { bLaser = anyLaser ? (bLaser | segB) : segB; anyLaser = true; }

						}

						if (anyLaser && bLaser.isValid() && !bLaser.isEmpty()) { er.bounds = bLaser; er.hasBounds = true; }

						else if (anyAll && bAll.isValid() && !bAll.isEmpty()) { er.bounds = bAll; er.hasBounds = true; }

						return er;

					});

					QFutureWatcher<EstimateResult> *fw2 = new QFutureWatcher<EstimateResult>(self);

					// Capture fw via QPointer to safely handle the case where fw gets deleted

					// before fw2 finishes (e.g., if refreshRunJobDock is called again quickly).

					QPointer<QFutureWatcher<laserapp::GcodeResult>> fwGuard(fw);

					connect(fw2, &QFutureWatcher<EstimateResult>::finished, self, [self, fw2, fwGuard]() {

						if (!self) {

							// MainWindow destroyed; clean up

							if (fwGuard) fwGuard.data()->deleteLater();

							fw2->deleteLater();

							return;

						}

						const EstimateResult er = fw2->future().result();

						self->runJobLastEstimate_ = er.estimate;

						self->runJobLastHasEstimate_ = true;

						self->runJobLastHasBounds_ = er.hasBounds;

						self->runJobLastBounds_ = er.bounds;

						// Update preview bounds on GUI thread.

						if (self->preview_) {

							const bool showOverlay = (self->runJobDock_ && self->runJobDock_->isVisible() && !self->suppressJobBoundsOverlay_);

							if (showOverlay && er.hasBounds) self->preview_->setJobBoundsRect(er.bounds);

							else self->preview_->clearJobBoundsRect();

						}

						// Toolpath overlay on main canvas.
						if (self->showToolpathPreview_ && self->preview_ && !er.segs.isEmpty()) {
							QPainterPath rapidPath, cutPath, engravePath;
							const bool invertY = self->lastGcodeSettings_.invertY;
							const double canvasH = self->lastGcodeSettings_.canvasHeightMm;
							auto mapPt = [invertY, canvasH](const QPointF &p) -> QPointF {
								return invertY ? QPointF(p.x(), canvasH - p.y()) : p;
							};
							for (const auto &seg : er.segs) {
								const QPointF a = mapPt(seg.a);
								const QPointF b = mapPt(seg.b);
								if (seg.rapid) {
									rapidPath.moveTo(a);
									rapidPath.lineTo(b);
								} else if (seg.laserOn && seg.powerS > 0) {
									if (seg.layerOp == GcodeLayerOp::Cut) {
										cutPath.moveTo(a);
										cutPath.lineTo(b);
									} else {
										engravePath.moveTo(a);
										engravePath.lineTo(b);
									}
								}
							}
							QVector<QPainterPath> paths;
							QVector<QColor> colors;
							if (!rapidPath.isEmpty())  { paths << rapidPath;   colors << QColor(0, 200, 220, 120); }
							if (!engravePath.isEmpty()){ paths << engravePath;  colors << QColor(0, 180,  60, 160); }
							if (!cutPath.isEmpty())    { paths << cutPath;      colors << QColor(220, 40,  40, 160); }
							self->preview_->setExternalPreview(self, QStringLiteral("toolpath"), paths, colors, false);
						} else if (self->preview_) {
							self->preview_->clearExternalPreview(self, QStringLiteral("toolpath"));
						}

						// Safely schedule deletion of the watchers.

						if (fwGuard) {

							fwGuard.data()->deleteLater();

						}

						fw2->deleteLater();

						// Trigger UI refresh for labels below (will use new runJobLastEstimate_ etc.).

					});

					fw2->setFuture(fut2);

					// NOTE: Do NOT delete fw here - it will be deleted from within fw2's

					// finished handler after fw2 completes. Deleting fw prematurely causes

					// a use-after-free crash when fw2's lambda accesses the captured fw pointer.

				});

				fw->setFuture(fut);

			}

		}



		if (runJobLastHasEstimate_) {

			const auto &est = runJobLastEstimate_;

			QString line = QStringLiteral("Estimated runtime: %1").arg(formatDurationHms(est.totalTimeSec));

			if (machineType_ == laserapp::MachineType::GrblLaser) {

				line += QStringLiteral("    Laser-on: %1").arg(formatDurationHms(est.totalLaserOnTimeSec));

			}

			line += QStringLiteral("    Travel: %1 mm").arg(est.totalTravelMm, 0, 'f', 0);

			runJobEstimateLabel_->setText(line);

		} else {

			runJobEstimateLabel_->setText(QStringLiteral("Estimated runtime: -"));

		}



		if (runJobLastHasBounds_) {

			const QRectF b = runJobLastBounds_;

			runJobBoundsLabel_->setText(QStringLiteral("Job bounds: %1×%2 mm").arg(b.width(), 0, 'f', 1).arg(b.height(), 0, 'f', 1));

		} else {

			runJobBoundsLabel_->setText(QStringLiteral("Job bounds: -"));

		}



		// Bounds overlay in the main preview.

		if (preview_) {

			preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));

			const bool showOverlay = (runJobDock_ && runJobDock_->isVisible() && !suppressJobBoundsOverlay_);

			if (showOverlay && runJobLastHasBounds_) {

				auto mapGcodeToScene = [&](const QPointF &pMm) -> QPointF {

					// SvgView scene is +Y down with origin at top-left.

					if (lastGcodeSettings_.invertY) {

						// G-code is +Y up from bottom edge.

						return QPointF(pMm.x(), lastGcodeSettings_.canvasHeightMm - pMm.y());

					}

					// G-code is +Y down from top edge.

					return QPointF(pMm.x(), pMm.y());

				};

				const QRectF b = runJobLastBounds_;

				const QPointF p0 = mapGcodeToScene(QPointF(b.left(), b.top()));

				const QPointF p1 = mapGcodeToScene(QPointF(b.right(), b.bottom()));

				preview_->setJobBoundsRect(QRectF(p0, p1).normalized());

			} else {

				preview_->clearJobBoundsRect();

			}

		}



		if (!runJobLastWarnings_.trimmed().isEmpty()) {

			issues << QStringLiteral("Warnings:\n%1").arg(runJobLastWarnings_.trimmed());

		}

		if (!runJobLastHasEstimate_ && structuredDoc_.has_value() && !structuredDoc_->shapes.isEmpty()) {

			issues << QStringLiteral("Click 'Update' to compute an estimate.");

			if (nextActionId.isEmpty()) {

				nextActionId = QStringLiteral("update");

				nextActionLabel = QStringLiteral("Update");

			}

		}



		// Bounds vs canvas check (requires a computed estimate/bounds).

		if (runJobLastHasBounds_) {

			const QRectF canvas(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

			if (canvas.isValid() && !canvas.isEmpty()) {

				const QRectF b = runJobLastBounds_;

				if (!canvas.contains(b)) {

					const bool fitsSize = (b.width() <= canvas.width() + 1e-6) && (b.height() <= canvas.height() + 1e-6);

					issues << QStringLiteral("Job is outside the work area.");

					if (nextActionId.isEmpty()) {

						if (fitsSize) {

							nextActionId = QStringLiteral("center-job");

							nextActionLabel = QStringLiteral("Center Job");

						} else {

							nextActionId = QStringLiteral("gcode-settings");

							nextActionLabel = QStringLiteral("G-code Settings…");

						}

					}

				}

			}

		}



		// Confidence step: when ready, encourage framing the computed job bounds.

		if (nextActionId.isEmpty() && grbl_.isConnected() && !grbl_.isSending() && runJobLastHasBounds_) {

			nextActionId = QStringLiteral("frame-job");

			nextActionLabel = QStringLiteral("Frame Job Bounds");

		}



		// Render as a guided checklist with links.

		QString html;

		html += QStringLiteral("<div style='font-size: 10pt;'>");

		html += QStringLiteral("<b>Ready to Run</b>");

		html += QStringLiteral("<ul>");

		html += checklistLine(hasDoc, QStringLiteral("Load a project"), QStringLiteral("<a href='runjob:open'>Open…</a> or <a href='runjob:import-svg'>Import SVG…</a>"));

		html += checklistLine(hasShapes, QStringLiteral("Has shapes to output"), QString());

		html += checklistLine(anyOutputEnabled, QStringLiteral("Output enabled"), QStringLiteral("<a href='runjob:show-cuts'>Show Cuts && Layers</a>"));

		html += checklistLine(hasMachineProfile, QStringLiteral("Machine profile selected"), QStringLiteral("<a href='runjob:select-machine'>Select Machine…</a>"));

		html += checklistLine(hasMaterial, QStringLiteral("Material selected"), QStringLiteral("<a href='runjob:show-materials'>Show Materials</a>"));

		html += checklistLine(!autoMapRecommended, QStringLiteral("Layer ops match content"), QStringLiteral("<a href='runjob:auto-map-apply'>Auto Map + Apply</a>"));

		html += checklistLine(runJobLastHasEstimate_, QStringLiteral("Estimate computed"), QStringLiteral("<a href='runjob:update'>Update</a>"));

		{

			const QRectF canvas(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);

			// For CurrentPosition mode, bounds are relative to the laser head
			// position (G92 origin), not to the machine origin. The job will fit
			// as long as its dimensions don't exceed the canvas — the canvas check
			// against absolute position doesn't apply.
			bool inside = false;
			if (lastGcodeSettings_.startFrom == laserapp::StartFrom::CurrentPosition) {
				inside = runJobLastHasBounds_
					&& runJobLastBounds_.width() <= lastGcodeSettings_.canvasWidthMm + 0.1
					&& runJobLastBounds_.height() <= lastGcodeSettings_.canvasHeightMm + 0.1;
			} else {
				inside = runJobLastHasBounds_ && canvas.isValid() && !canvas.isEmpty() && canvas.contains(runJobLastBounds_);
			}

			const QString link = runJobLastHasBounds_ ? QStringLiteral("<a href='runjob:center-job'>Center Job</a>")

									  : QStringLiteral("<a href='runjob:update'>Update</a>");

			html += checklistLine(inside, QStringLiteral("Job inside work area"), link);

		}

		html += QStringLiteral("</ul>");

		if (!issues.isEmpty()) {

			html += QStringLiteral("<b>Notes</b><br/>");

			for (const auto &it : issues) {

				html += QStringLiteral("• %1<br/>").arg(it.toHtmlEscaped());

			}

		}

		if (runJobLastHasBounds_) {

			html += QStringLiteral("<div style='margin-top:6px;'>");

			if (grbl_.isConnected() && !grbl_.isSending()) {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · <a href='runjob:frame-job'>Frame Job Bounds</a>");

			} else if (!grbl_.isConnected()) {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · Frame Job Bounds (connect GRBL)");

			} else {

				html += QStringLiteral("Actions: <a href='runjob:center-job'>Center Job</a> · Frame Job Bounds (busy)");

			}

			html += QStringLiteral("</div>");

		}

		html += QStringLiteral("</div>");

		runJobIssuesBox_->setHtml(html);



		runJobNextActionId_ = nextActionId;

		if (runJobFixNextBtn_) {

			if (nextActionId.isEmpty()) {

				runJobFixNextBtn_->setText(QStringLiteral("Fix Next"));

				runJobFixNextBtn_->setEnabled(false);

			} else {

				runJobFixNextBtn_->setText(QStringLiteral("Fix Next: %1").arg(nextActionLabel));

				runJobFixNextBtn_->setEnabled(true);

			}

		}



		// Gentle auto-open (non-modal only) when shown, once per next-action change.

		if (runJobDock_ && runJobDock_->isVisible() && !nextActionId.isEmpty() && runJobLastAutoOpenedActionId_ != nextActionId) {

			if (nextActionId == QStringLiteral("show-materials")) {

				showMaterialsLibrary(true);

				runJobLastAutoOpenedActionId_ = nextActionId;

			} else if (nextActionId == QStringLiteral("show-cuts")) {

				if (toggleOperationsDockAction_) toggleOperationsDockAction_->setChecked(true);

				if (operationsDock_) operationsDock_->raise();

				runJobLastAutoOpenedActionId_ = nextActionId;

			}

		}

		// --- Enable/disable send actions based on connection state & machine type ---
		// Reuse sendMethod from earlier in this function
		const bool hasQueuedGcode = runJobLastHasEstimate_ && !runJobLastGcode_.trimmed().isEmpty();
		const bool grblReady = grbl_.isConnected() && !grbl_.isSending() && hasQueuedGcode;
		const bool wifiReady = xtoolWifiHostConfigured_ && !xtoolWifiHost_.isEmpty() && hasQueuedGcode;
		const bool ruidaReady = ruidaController_ && ruidaController_->connectionState() == laserapp::ConnectionState::Connected;
		
		// Enable actions based on what's available for this machine type
		if (runJobSendGrblAction_) runJobSendGrblAction_->setEnabled(grblReady && sendMethod == SendMethod::GrblSerial);
		if (runJobQueueGrblAction_) runJobQueueGrblAction_->setEnabled(grblReady && sendMethod == SendMethod::GrblSerial);
		if (runJobSendWifiAction_) runJobSendWifiAction_->setEnabled(wifiReady && sendMethod == SendMethod::XtoolWifi);

		if (runJobQueueBtn_) {
			auto *sendBtn = qobject_cast<QToolButton *>(runJobQueueBtn_);
			if (sendBtn) {
				// Auto-switch default action based on machine type
				if (sendMethod == SendMethod::XtoolWifi && wifiReady && runJobSendWifiAction_) {
					sendBtn->setDefaultAction(runJobSendWifiAction_);
					sendBtn->setEnabled(true);
					sendBtn->setToolTip(QStringLiteral("Send job to xTool via Wi-Fi"));
				} else if (sendMethod == SendMethod::GrblSerial && grblReady && runJobSendGrblAction_) {
					sendBtn->setDefaultAction(runJobSendGrblAction_);
					sendBtn->setEnabled(true);
					sendBtn->setToolTip(QStringLiteral("Send job to GRBL controller"));
				} else if (sendMethod == SendMethod::Ruida) {
					// For Ruida: explain that direct G-code send isn't available (needs .rd file)
					if (!ruidaReady) {
						sendBtn->setToolTip(QStringLiteral("Connect to Ruida controller first (Machine → Connect)"));
					} else {
						sendBtn->setToolTip(QStringLiteral("Ruida: Use Process Job to generate and send, or export .rd via RDWorks"));
					}
					sendBtn->setEnabled(false);
				} else if (sendMethod == SendMethod::GcodeController) {
					// Non-GRBL streaming controller (Smoothie, etc.)
					auto *ctrl = getActiveController();
					const bool ctrlReady = ctrl
						&& ctrl->connectionState() == laserapp::ConnectionState::Connected
						&& !ctrl->isSending() && hasQueuedGcode;
					if (ctrlReady) {
						if (runJobSendGrblAction_) sendBtn->setDefaultAction(runJobSendGrblAction_);
						sendBtn->setEnabled(true);
						sendBtn->setToolTip(QString(QStringLiteral("Send job to %1")).arg(ctrl->displayName()));
					} else {
						sendBtn->setEnabled(false);
						sendBtn->setToolTip(ctrl ? QString(QStringLiteral("Connect to %1 first")).arg(ctrl->displayName())
						                         : QStringLiteral("No controller available"));
					}
				} else if (sendMethod == SendMethod::Unsupported) {
					sendBtn->setToolTip(QStringLiteral("This controller type requires Process Job or manual export"));
					sendBtn->setEnabled(false);
				} else {
					// No controller ready
					sendBtn->setEnabled(false);
					sendBtn->setToolTip(QStringLiteral("Connect to machine controller first"));
				}
			} else {
				// Fallback if not a QToolButton
				runJobQueueBtn_->setEnabled(grblReady || wifiReady);
			}
		}

		if (runJobCenterBtn_) {

			const bool unitsOk = std::isfinite(lastGcodeSettings_.mmPerSvgUnit) && lastGcodeSettings_.mmPerSvgUnit > 1e-12;

			const bool canvasOk = std::isfinite(lastGcodeSettings_.canvasWidthMm) && std::isfinite(lastGcodeSettings_.canvasHeightMm)

							&& lastGcodeSettings_.canvasWidthMm > 0.0 && lastGcodeSettings_.canvasHeightMm > 0.0;

			runJobCenterBtn_->setEnabled(hasShapes && unitsOk && canvasOk);

		}

		if (runJobFrameBoundsBtn_) {
			// Check for any connected controller: GRBL, xTool WiFi, or other controllers
			auto *activeCtrl = getActiveController();
			const bool ctrlConnected = activeCtrl && activeCtrl->connectionState() == laserapp::ConnectionState::Connected;
			const bool wifiConnected = xtoolWifiConnected_ && !xtoolWifiHost_.trimmed().isEmpty();
			const bool anyConnected = grbl_.isConnected() || ctrlConnected || wifiConnected;
			const bool anySending = grbl_.isSending() || (activeCtrl && activeCtrl->isSending());
			runJobFrameBoundsBtn_->setEnabled(hasShapes && anyConnected && !anySending);
		}

		if (runJobDryRunBtn_) {
			auto *activeCtrl = getActiveController();
			const bool ctrlCanRun = activeCtrl
				&& activeCtrl->connectionState() == laserapp::ConnectionState::Connected
				&& activeCtrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)
				&& !activeCtrl->isSending();
			const bool grblReady = grbl_.isConnected() && !grbl_.isSending();
			runJobDryRunBtn_->setEnabled(hasShapes && (grblReady || ctrlCanRun));
		}

	}

void MainWindow::applyMachinePreset(laserapp::MachineType t) {

		machineType_ = t;

		lastGcodeSettings_.machineType = t;

		// Defaults tuned for typical GRBL setups; user can override in settings dialog.

		lastGcodeSettings_.mmPerSvgUnit = 1.0;

		lastGcodeSettings_.useAbsolute = true;

		lastGcodeSettings_.simplifyEpsilon = 0.0;

		lastGcodeSettings_.circleSegments = 72;

		if (t == laserapp::MachineType::GrblLaser) {

			lastGcodeSettings_.invertY = false;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::CurrentPosition;

			lastGcodeSettings_.feedRateMmPerMin = 800.0;

			lastGcodeSettings_.rapidRateMmPerMin = 3000.0;

			lastGcodeSettings_.powerS = 1000;

			lastGcodeSettings_.useM4DynamicPower = true;

		} else if (t == laserapp::MachineType::GrblSpindle) {

			lastGcodeSettings_.invertY = true;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::BottomLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::AbsoluteCoords;

			lastGcodeSettings_.feedRateMmPerMin = 600.0;

			lastGcodeSettings_.rapidRateMmPerMin = 1500.0;

			lastGcodeSettings_.powerS = 12000;

			lastGcodeSettings_.useM4DynamicPower = false;

		} else {

			lastGcodeSettings_.invertY = false;

			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin::TopLeft;

			lastGcodeSettings_.startFrom = laserapp::StartFrom::CurrentPosition;

			lastGcodeSettings_.feedRateMmPerMin = 1200.0;

			lastGcodeSettings_.rapidRateMmPerMin = 3000.0;

			lastGcodeSettings_.powerS = 0;

			lastGcodeSettings_.useM4DynamicPower = false;

		}

		updateMachineUi();

	}


void MainWindow::connectSmoothieController() {
		// If already connected, disconnect first
		if (smoothieController_ && smoothieController_->connectionState() == laserapp::ConnectionState::Connected) {
			smoothieController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Smoothie disconnected."), 3000);
			return;
		}

		// --- Build Smoothie connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Smoothieware Controller"));
		dlg.setMinimumWidth(400);
		auto *layout = new QVBoxLayout(&dlg);

		// Connection type
		auto *typeRow = new QHBoxLayout();
		typeRow->addWidget(new QLabel(QStringLiteral("Connection:"), &dlg));
		auto *typeCombo = new QComboBox(&dlg);
		typeCombo->addItem(QStringLiteral("USB Serial"), QStringLiteral("serial"));
		typeCombo->addItem(QStringLiteral("Network (Telnet)"), QStringLiteral("telnet"));
		typeRow->addWidget(typeCombo, 1);
		layout->addLayout(typeRow);

		// Stacked pages
		auto *stack = new QStackedWidget(&dlg);

		// Serial page (page 0)
		auto *serialPage = new QWidget(&dlg);
		auto *serialLayout = new QFormLayout(serialPage);
		auto *serialCombo = new QComboBox(serialPage);
		serialCombo->setEditable(true);
		{
			laserapp::SmoothieController tmpCtrl;
			const QStringList ports = tmpCtrl.availablePorts();
			for (const auto &p : ports)
				serialCombo->addItem(p);
		}
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
		for (const auto &info : QSerialPortInfo::availablePorts()) {
			if (serialCombo->findText(info.portName()) < 0)
				serialCombo->addItem(info.portName());
		}
#endif
		auto *baudCombo = new QComboBox(serialPage);
		baudCombo->addItems({QStringLiteral("115200"), QStringLiteral("9600"), QStringLiteral("250000")});
		serialLayout->addRow(QStringLiteral("Port:"), serialCombo);
		serialLayout->addRow(QStringLiteral("Baud Rate:"), baudCombo);
		stack->addWidget(serialPage);

		// Telnet page (page 1)
		auto *telnetPage = new QWidget(&dlg);
		auto *telnetLayout = new QFormLayout(telnetPage);
		auto *hostEdit = new QLineEdit(telnetPage);
		hostEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		hostEdit->setText(s.value(QStringLiteral("smoothie/host"), QStringLiteral("")).toString());
		auto *portSpin = new QSpinBox(telnetPage);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("smoothie/port"), 23).toInt());
		telnetLayout->addRow(QStringLiteral("Host / IP:"), hostEdit);
		telnetLayout->addRow(QStringLiteral("Port:"), portSpin);
		stack->addWidget(telnetPage);

		layout->addWidget(stack);

		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), stack, &QStackedWidget::setCurrentIndex);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Smoothie controller ---
		if (!smoothieController_) {
			smoothieController_ = new laserapp::SmoothieController(this);
			connect(smoothieController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				statusBar()->showMessage(
					QStringLiteral("Smoothie | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(smoothieController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Smoothie)"));
					statusBar()->showMessage(QStringLiteral("Smoothieware connected."), 3000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Smoothie disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Smoothie: communication error / timeout."), 5000);
				}
			});
			connect(smoothieController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Smoothie job completed.") : QStringLiteral("Smoothie job failed: %1").arg(msg), 5000);
			});
			connect(smoothieController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Attempt connection
		QString err;
		bool ok = false;
		const QString connType = typeCombo->currentData().toString();
		if (connType == QStringLiteral("serial")) {
			const QString port = serialCombo->currentText().trimmed();
			const int baud = baudCombo->currentText().toInt();
			if (port.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Smoothie Connect"), QStringLiteral("Select a serial port."));
				return;
			}
			ok = smoothieController_->connectSerial(port, baud, &err);
		} else {
			const QString host = hostEdit->text().trimmed();
			const quint16 port = static_cast<quint16>(portSpin->value());
			if (host.isEmpty()) {
				QMessageBox::warning(this, QStringLiteral("Smoothie Connect"), QStringLiteral("Enter the IP address or hostname of your Smoothieboard."));
				return;
			}
			ok = smoothieController_->connectTcp(host, port, &err);
			if (ok) {
				s.setValue(QStringLiteral("smoothie/host"), host);
				s.setValue(QStringLiteral("smoothie/port"), port);
			}
		}

		if (!ok) {
			QMessageBox::critical(this, QStringLiteral("Smoothie Connect Failed"), err);
		}
	}

void MainWindow::applyMachineProfileToCurrentSettings(const QString &profileName) {

		const auto mp = ProfilesManager::instance().machineByName(profileName);

		if (mp.name.trimmed().isEmpty()) {

			return;

		}

		if (mp.workspaceWidthMm > 0.0) lastGcodeSettings_.canvasWidthMm = mp.workspaceWidthMm;

		if (mp.workspaceHeightMm > 0.0) lastGcodeSettings_.canvasHeightMm = mp.workspaceHeightMm;

		const auto ex = mp.extras;

		if (ex.contains(QStringLiteral("machineType"))) {

			const QString mt = ex.value(QStringLiteral("machineType")).toString().trimmed().toLower();

			if (mt == QStringLiteral("grbl_spindle")) {

				applyMachinePreset(laserapp::MachineType::GrblSpindle);

			} else if (mt == QStringLiteral("grbl_laser")) {

				applyMachinePreset(laserapp::MachineType::GrblLaser);

			}

		}

		if (ex.contains(QStringLiteral("beamWidthMm"))) {

			const double bw = ex.value(QStringLiteral("beamWidthMm")).toDouble(0.0);

			if (bw > 0.0) lastGcodeSettings_.beamWidthMm = bw;

		}

		if (ex.contains(QStringLiteral("invertY"))) {

			lastGcodeSettings_.invertY = ex.value(QStringLiteral("invertY")).toBool(lastGcodeSettings_.invertY);

		}

		if (ex.contains(QStringLiteral("defaultPowerS"))) {

			lastGcodeSettings_.powerS = std::max(0, ex.value(QStringLiteral("defaultPowerS")).toInt(lastGcodeSettings_.powerS));

		}

		if (ex.contains(QStringLiteral("defaultFeedMmPerMin"))) {

			lastGcodeSettings_.feedRateMmPerMin = std::max(1.0, ex.value(QStringLiteral("defaultFeedMmPerMin")).toDouble(lastGcodeSettings_.feedRateMmPerMin));

		}

		if (ex.contains(QStringLiteral("rapidMmPerMin"))) {

			lastGcodeSettings_.rapidRateMmPerMin = std::max(1.0, ex.value(QStringLiteral("rapidMmPerMin")).toDouble(lastGcodeSettings_.rapidRateMmPerMin));

		}

		if (ex.contains(QStringLiteral("laserWatts"))) {

			const int w = ex.value(QStringLiteral("laserWatts")).toInt(machineLaserWatts_);

			machineLaserWatts_ = std::clamp(w, 1, 200);

		}

		if (ex.contains(QStringLiteral("useAbsolute"))) {

			lastGcodeSettings_.useAbsolute = ex.value(QStringLiteral("useAbsolute")).toBool(lastGcodeSettings_.useAbsolute);

		}

		if (ex.contains(QStringLiteral("startFrom"))) {

			lastGcodeSettings_.startFrom = laserapp::StartFrom(ex.value(QStringLiteral("startFrom")).toInt(int(lastGcodeSettings_.startFrom)));

			lastGcodeSettings_.useAbsolute = true;

		}

		if (ex.contains(QStringLiteral("serialBaud")) && grblBaudCombo_) {

			const int baud = ex.value(QStringLiteral("serialBaud")).toInt(0);

			if (baud > 0) {

				const QString baudText = QString::number(baud);

				if (grblBaudCombo_->findText(baudText) < 0) {

					grblBaudCombo_->addItem(baudText);

				}

				grblBaudCombo_->setCurrentText(baudText);

			}

		}

		if (!mp.serialPort.trimmed().isEmpty() && grblPortCombo_) {

			grblPortCombo_->setCurrentText(mp.serialPort.trimmed());

		}

		if (ex.contains(QStringLiteral("wifiHost"))) {

			xtoolWifiHost_ = ex.value(QStringLiteral("wifiHost")).toString().trimmed();
			xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

		}

		if (ex.contains(QStringLiteral("wifiPort"))) {

			xtoolWifiPort_ = std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(xtoolWifiPort_), 1, 65535);

		}

		ProfilesManager::instance().setActiveMachine(mp.name);

		saveMachineType();

		syncMaterialsUiFromProfiles();

		updateMachineUi();

	}

void MainWindow::connectGalvoController() {
		// If already connected, disconnect first
		if (galvoController_ && galvoController_->connectionState() == laserapp::ConnectionState::Connected) {
			galvoController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Galvo disconnected."), 3000);
			return;
		}

		// --- Build Galvo connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Galvo (JCZ/BJJCZ) Controller"));
		dlg.setMinimumWidth(420);
		auto *layout = new QVBoxLayout(&dlg);

		// Laser source type
		auto *sourceRow = new QHBoxLayout();
		sourceRow->addWidget(new QLabel(QStringLiteral("Laser Type:"), &dlg));
		auto *sourceCombo = new QComboBox(&dlg);
		sourceCombo->addItem(QStringLiteral("Fiber (Raycus, IPG, JPT, MAX)"), static_cast<int>(laserapp::galvo::LaserSource::Fiber));
		sourceCombo->addItem(QStringLiteral("CO2 (RF-excited)"), static_cast<int>(laserapp::galvo::LaserSource::CO2));
		sourceCombo->addItem(QStringLiteral("UV (355nm)"), static_cast<int>(laserapp::galvo::LaserSource::UV));
		sourceCombo->addItem(QStringLiteral("MOPA (variable pulse)"), static_cast<int>(laserapp::galvo::LaserSource::MOPA));
		sourceCombo->addItem(QStringLiteral("Green (532nm)"), static_cast<int>(laserapp::galvo::LaserSource::Green));
		sourceCombo->addItem(QStringLiteral("Diode"), static_cast<int>(laserapp::galvo::LaserSource::Diode));
		sourceRow->addWidget(sourceCombo, 1);
		layout->addLayout(sourceRow);

		// Field size
		auto *fieldRow = new QHBoxLayout();
		fieldRow->addWidget(new QLabel(QStringLiteral("Field Size (mm):"), &dlg));
		auto *fieldSpin = new QSpinBox(&dlg);
		fieldSpin->setRange(50, 600);
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		fieldSpin->setValue(s.value(QStringLiteral("galvo/fieldSize"), 110).toInt());
		fieldRow->addWidget(fieldSpin, 1);
		layout->addLayout(fieldRow);

		// Correction file
		auto *corRow = new QHBoxLayout();
		corRow->addWidget(new QLabel(QStringLiteral("Correction File:"), &dlg));
		auto *corEdit = new QLineEdit(&dlg);
		corEdit->setPlaceholderText(QStringLiteral("(optional) .cor distortion file"));
		corEdit->setText(s.value(QStringLiteral("galvo/correctionFile"), QStringLiteral("")).toString());
		auto *corBrowse = new QPushButton(QStringLiteral("..."), &dlg);
		corBrowse->setFixedWidth(30);
		connect(corBrowse, &QPushButton::clicked, &dlg, [&dlg, corEdit]() {
			QString file = QFileDialog::getOpenFileName(&dlg, QStringLiteral("Select Correction File"),
				QString(), QStringLiteral("Correction Files (*.cor);;All Files (*)"));
			if (!file.isEmpty()) corEdit->setText(file);
		});
		corRow->addWidget(corEdit, 1);
		corRow->addWidget(corBrowse);
		layout->addLayout(corRow);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Galvo controller ---
		if (!galvoController_) {
			galvoController_ = new laserapp::GalvoController(this);
			connect(galvoController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				Q_UNUSED(z);
				statusBar()->showMessage(
					QStringLiteral("Galvo | X: %1 mm  Y: %2 mm")
						.arg(x, 0, 'f', 3).arg(y, 0, 'f', 3), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(galvoController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Galvo)"));
					statusBar()->showMessage(
						QStringLiteral("Galvo connected — FW: %1  SN: %2")
							.arg(galvoController_->firmwareVersion())
							.arg(galvoController_->serialNumber()), 5000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Galvo disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Galvo: communication error."), 5000);
				}
			});
			connect(galvoController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Galvo marking completed.")
					: QStringLiteral("Galvo job failed: %1").arg(msg), 5000);
			});
			connect(galvoController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Apply settings
		galvoController_->setLaserSource(
			static_cast<laserapp::galvo::LaserSource>(sourceCombo->currentData().toInt()));

		laserapp::GalvoController::LensConfig lens;
		lens.fieldSizeMm = fieldSpin->value();
		lens.correctionFile = corEdit->text().trimmed();
		galvoController_->setLensConfig(lens);

		// Save settings for next time
		s.setValue(QStringLiteral("galvo/fieldSize"), fieldSpin->value());
		s.setValue(QStringLiteral("galvo/correctionFile"), corEdit->text().trimmed());
		s.setValue(QStringLiteral("galvo/laserSource"), sourceCombo->currentData().toInt());

		// Attempt USB connection
		QString err;
		if (!galvoController_->connectUsb(&err)) {
			QMessageBox::critical(this, QStringLiteral("Galvo Connect Failed"), err);
		}
	}

void MainWindow::connectIndustrialController() {
		// If already connected, disconnect first
		if (industrialController_ && industrialController_->connectionState() == laserapp::ConnectionState::Connected) {
			industrialController_->disconnect();
			if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
			statusBar()->showMessage(QStringLiteral("Industrial controller disconnected."), 3000);
			return;
		}

		// --- Build Industrial connection dialog ---
		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Connect to Industrial Controller (Modbus TCP)"));
		dlg.setMinimumWidth(440);
		auto *layout = new QVBoxLayout(&dlg);

		// Host / IP
		auto *hostRow = new QHBoxLayout();
		hostRow->addWidget(new QLabel(QStringLiteral("Host / IP:"), &dlg));
		auto *hostEdit = new QLineEdit(&dlg);
		hostEdit->setPlaceholderText(QStringLiteral("192.168.1.100"));
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		hostEdit->setText(s.value(QStringLiteral("industrial/host"), QStringLiteral("")).toString());
		hostRow->addWidget(hostEdit, 1);
		layout->addLayout(hostRow);

		// Port
		auto *portRow = new QHBoxLayout();
		portRow->addWidget(new QLabel(QStringLiteral("Port:"), &dlg));
		auto *portSpin = new QSpinBox(&dlg);
		portSpin->setRange(1, 65535);
		portSpin->setValue(s.value(QStringLiteral("industrial/port"), 502).toInt());
		portRow->addWidget(portSpin, 1);
		layout->addLayout(portRow);

		// Unit ID
		auto *unitRow = new QHBoxLayout();
		unitRow->addWidget(new QLabel(QStringLiteral("Unit ID:"), &dlg));
		auto *unitSpin = new QSpinBox(&dlg);
		unitSpin->setRange(1, 247);
		unitSpin->setValue(s.value(QStringLiteral("industrial/unitId"), 1).toInt());
		unitRow->addWidget(unitSpin, 1);
		layout->addLayout(unitRow);

		// Register preset
		auto *presetRow = new QHBoxLayout();
		presetRow->addWidget(new QLabel(QStringLiteral("Register Preset:"), &dlg));
		auto *presetCombo = new QComboBox(&dlg);
		presetCombo->addItem(QStringLiteral("Generic (default registers)"), 0);
		presetCombo->addItem(QStringLiteral("CypCut / Friendess"), 1);
		presetCombo->addItem(QStringLiteral("Weihong / NK Series"), 2);
		presetCombo->setCurrentIndex(s.value(QStringLiteral("industrial/preset"), 0).toInt());
		presetRow->addWidget(presetCombo, 1);
		layout->addLayout(presetRow);

		// Info label
		auto *infoLabel = new QLabel(
			QStringLiteral("Connects to industrial laser controllers via Modbus TCP.\n"
				"Standard port is 502. Configure register addresses using presets\n"
				"or customize them in the controller settings panel."), &dlg);
		infoLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
		layout->addWidget(infoLabel);

		// Buttons
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Connect"));
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted)
			return;

		// --- Create/reuse Industrial controller ---
		if (!industrialController_) {
			industrialController_ = new laserapp::IndustrialController(this);
			connect(industrialController_, &laserapp::LaserController::positionUpdated, this, [this](double x, double y, double z) {
				statusBar()->showMessage(
					QStringLiteral("Industrial | X: %1 mm  Y: %2 mm  Z: %3 mm")
						.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
				// Update G-code preview position if active
				if (currentGcodePreviewView_) {
					currentGcodePreviewView_->setCurrentPosition(x, y);
				}
			});
			connect(industrialController_, &laserapp::LaserController::connectionStateChanged, this, [this](laserapp::ConnectionState state) {
				if (state == laserapp::ConnectionState::Connected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Disconnect (Industrial)"));
					statusBar()->showMessage(QStringLiteral("Industrial controller connected."), 3000);
				} else if (state == laserapp::ConnectionState::Disconnected) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Industrial controller disconnected."), 3000);
				} else if (state == laserapp::ConnectionState::Error) {
					if (grblConnectButton_) grblConnectButton_->setText(QStringLiteral("Connect"));
					statusBar()->showMessage(QStringLiteral("Industrial: communication error."), 5000);
				}
			});
			connect(industrialController_, &laserapp::LaserController::jobFinished, this, [this](bool success, const QString &msg) {
				statusBar()->showMessage(success ? QStringLiteral("Industrial job completed.")
					: QStringLiteral("Industrial job failed: %1").arg(msg), 5000);
			});
			connect(industrialController_, &laserapp::LaserController::logMessage, this, [this](const QString &msg) {
				if (grblLog_) {
					grblLog_->append(msg.toHtmlEscaped());
					QTextCursor cursor = grblLog_->textCursor();
					cursor.movePosition(QTextCursor::End);
					grblLog_->setTextCursor(cursor);
				}
			});
		}

		// Apply preset
		int presetIdx = presetCombo->currentData().toInt();
		industrialController_->applyPreset(static_cast<laserapp::IndustrialController::Preset>(presetIdx));
		industrialController_->setUnitId(static_cast<quint8>(unitSpin->value()));

		// Save settings for next time
		const QString host = hostEdit->text().trimmed();
		const quint16 port = static_cast<quint16>(portSpin->value());
		s.setValue(QStringLiteral("industrial/host"), host);
		s.setValue(QStringLiteral("industrial/port"), port);
		s.setValue(QStringLiteral("industrial/unitId"), unitSpin->value());

		if (host.isEmpty()) {
			QMessageBox::warning(this, QStringLiteral("Industrial Connect"),
				QStringLiteral("Enter the IP address or hostname of your controller."));
			return;
		}

		// Attempt Modbus TCP connection
		QString err;
		if (!industrialController_->connectTcp(host, port, &err)) {
			QMessageBox::critical(this, QStringLiteral("Industrial Connect Failed"), err);
		}
	}
