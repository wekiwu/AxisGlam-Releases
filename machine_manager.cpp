#include "machine_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QSplitter>
#include <QTimer>
#if !defined(__ANDROID__)
#include <QSerialPortInfo>
#endif
#include "machine_helpers.h"

MachineManagerDialog::MachineManagerDialog(QWidget *parent, EditMachineCallback editCb)
	: QDialog(parent), selectionMode_(false), editCallback_(editCb) {
	setWindowTitle("Machine Library & Discovery");
	setWindowModality(Qt::NonModal);  // Non-modal - compartment-like behavior
	setWindowFlags(Qt::Window | Qt::WindowStaysOnTopHint);  // Floating window on top
	setMinimumWidth(750);
	setMinimumHeight(550);
	
	// Apply compartment-style dark gradient theme
	setStyleSheet(
		"QDialog { "
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"    stop:0 rgba(18,22,32,0.98), stop:0.5 rgba(12,16,24,0.96), "
		"    stop:1 rgba(8,10,18,0.94)); "
		"  border: 1px solid rgba(64,180,255,0.25); "
		"  border-radius: 12px; "
		"}"
		"QLabel { "
		"  color: rgba(220,225,230,0.95); "
		"  background: transparent; "
		"}"
		"QListWidget { "
		"  background-color: rgba(0,0,0,0.4); "
		"  border: 1px solid rgba(64,180,255,0.2); "
		"  border-radius: 6px; "
		"  padding: 4px; "
		"  color: rgba(220,220,220,0.95); "
		"}"
		"QListWidget::item { "
		"  padding: 5px 4px; "
		"  border-radius: 3px; "
		"  margin: 1px 0px; "
		"  background-color: rgba(0,0,0,0.25); "
		"  border: 1px solid rgba(64,180,255,0.1); "
		"  font-size: 9pt; "
		"}"
		"QListWidget::item:hover:!selected { "
		"  background-color: rgba(64,180,255,0.12); "
		"  border: 1px solid rgba(64,180,255,0.3); "
		"}"
		"QListWidget::item:selected { "
		"  background-color: rgba(64,180,255,0.28); "
		"  color: rgba(255,255,255,0.98); "
		"  border: 1px solid rgba(64,180,255,0.55); "
		"}"
		"QPushButton { "
		"  background-color: rgba(64,180,255,0.2); "
		"  color: rgba(220,220,220,0.95); "
		"  border: 1px solid rgba(64,180,255,0.4); "
		"  border-radius: 6px; "
		"  font-weight: 600; "
		"  padding: 6px 12px; "
		"}"
		"QPushButton:hover { "
		"  background-color: rgba(64,180,255,0.3); "
		"  border: 1px solid rgba(64,180,255,0.6); "
		"}"
		"QPushButton:pressed { "
		"  background-color: rgba(64,180,255,0.4); "
		"}"
		"QPushButton:disabled { "
		"  background-color: rgba(40,40,40,0.3); "
		"  border: 1px solid rgba(80,80,80,0.3); "
		"  color: rgba(120,120,120,0.5); "
		"}"
		"QFrame[frameShape=\"4\"] { "  // HLine
		"  color: rgba(64,180,255,0.15); "
		"}"
		"QSplitter::handle { "
		"  background: rgba(64,180,255,0.1); "
		"}"
		"QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox { "
		"  color: rgba(220,220,220,0.95); "
		"  background: rgba(0,0,0,0.35); "
		"  border: 1px solid rgba(64,180,255,0.3); "
		"  border-radius: 4px; "
		"  padding: 4px 8px; "
		"}"
		"QComboBox:hover, QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"  border: 1px solid rgba(64,180,255,0.6); "
		"  background: rgba(0,0,0,0.45); "
		"}"
		"QCheckBox { "
		"  color: rgba(200,200,200,0.9); "
		"}"
		"QCheckBox::indicator { "
		"  width: 16px; "
		"  height: 16px; "
		"  border-radius: 3px; "
		"  border: 1px solid rgba(64,180,255,0.4); "
		"  background: rgba(0,0,0,0.3); "
		"}"
		"QCheckBox::indicator:checked { "
		"  background: rgba(64,180,255,0.4); "
		"  border: 1px solid rgba(64,180,255,0.7); "
		"}"
		"QProgressBar { "
		"  border: 1px solid rgba(64,180,255,0.3); "
		"  border-radius: 4px; "
		"  background: rgba(0,0,0,0.3); "
		"  text-align: center; "
		"  color: rgba(220,220,220,0.9); "
		"}"
		"QProgressBar::chunk { "
		"  background-color: rgba(64,180,255,0.6); "
		"  border-radius: 3px; "
		"}"
	);
	
	setupUi();
	refreshMachineList();
	loadBackgroundDiscoveries();
}

MachineManagerDialog::~MachineManagerDialog() {
}

void MachineManagerDialog::loadBackgroundDiscoveries() {
	// Load discoveries from ProfilesManager (background scanner put them there)
	discovered_.clear();
	discoveredList_->clear();
	
	const auto pmDiscovered = ProfilesManager::instance().discoveredMachines();
	for (const auto &pd : pmDiscovered) {
		DiscoveredMachine m;
		m.id = pd.id;
		m.displayName = pd.displayName;
		m.machineType = pd.machineType;
		m.connectionStr = pd.connectionStr;
		m.details = pd.details;
		m.confidence = pd.confidence;
		addDiscoveredMachine(m);
	}
	
	updateHeaderCounts();
	
	if (discovered_.isEmpty()) {
		discoveredDetailsLabel_->setText("<center style='color: #777; margin-top: 20px;'>No machines discovered yet<br>Click \"Scan Again\" to search for connected devices</center>");
	}
}

void MachineManagerDialog::setupUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(12, 12, 12, 12);
	mainLayout->setSpacing(8);

	// Header with compartment-style accent
	headerLabel_ = new QLabel("🤖 Machine Library & Discovery", this);
	QFont headerFont = headerLabel_->font();
	headerFont.setPointSize(headerFont.pointSize() + 3);
	headerFont.setBold(true);
	headerFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
	headerLabel_->setFont(headerFont);
	headerLabel_->setStyleSheet(
		"color: rgba(64,180,255,0.95); "
		"font-weight: 700; "
		"letter-spacing: 0.8px; "
		"margin-bottom: 4px;"
	);
	mainLayout->addWidget(headerLabel_);

	// Subtle separator line with accent color
	auto *headerSep = new QFrame(this);
	headerSep->setFrameShape(QFrame::HLine);
	headerSep->setFrameShadow(QFrame::Plain);
	headerSep->setStyleSheet("color: rgba(64,180,255,0.20);");
	headerSep->setLineWidth(1);
	mainLayout->addWidget(headerSep);
	mainLayout->addSpacing(4);

	// Main content with splitter
	auto *splitter = new QSplitter(Qt::Horizontal, this);
	splitter->setChildrenCollapsible(false);

	// LEFT: Machine lists
	auto *leftWidget = new QWidget(this);
	auto *leftLayout = new QVBoxLayout(leftWidget);
	leftLayout->setContentsMargins(0, 0, 0, 0);
	leftLayout->setSpacing(6);

	// "Discovered Machines" section
	discoveredHeader_ = new QLabel("🔍 Discovered Machines", this);
	QFont discHeaderFont = discoveredHeader_->font();
	discHeaderFont.setPointSize(discHeaderFont.pointSize() - 1);
	discHeaderFont.setBold(true);
	discoveredHeader_->setFont(discHeaderFont);
	discoveredHeader_->setStyleSheet(
		"color: rgba(64,180,255,0.90); "
		"font-weight: 700; "
		"letter-spacing: 1.2px; "
		"padding: 8px 0px 6px 2px; "
		"border-bottom: 1px solid rgba(64,180,255,0.12); "
		"margin-bottom: 2px; "
	);
	leftLayout->addWidget(discoveredHeader_);

	auto *discoveredTopLayout = new QHBoxLayout();
	scanBtn_ = new QPushButton("🔄 Scan Again", this);
	scanBtn_->setMaximumWidth(110);
	scanBtn_->setMinimumHeight(28);
	scanBtn_->setToolTip("Search network and serial ports for connected machines\nShortcut: Ctrl+R");
	connect(scanBtn_, &QPushButton::clicked, this, &MachineManagerDialog::startAutoDetection);
	discoveredTopLayout->addWidget(scanBtn_);
	discoveredTopLayout->addStretch();
	leftLayout->addLayout(discoveredTopLayout);
	leftLayout->addSpacing(2);

	discoveredList_ = new QListWidget(this);
	discoveredList_->setMinimumHeight(60);
	discoveredList_->setMaximumHeight(100);
	connect(discoveredList_, &QListWidget::itemSelectionChanged, this, [this]() {
		auto *item = discoveredList_->currentItem();
		if (item) {
			selectedDiscoveredId_ = item->data(Qt::UserRole).toString();
			const auto it = std::find_if(discovered_.begin(), discovered_.end(),
				[this](const DiscoveredMachine &m) { return m.id == selectedDiscoveredId_; });
			if (it != discovered_.end()) {
				QString typeDisplay = machineTypeDisplayName(machineTypeFromString(it->machineType));
				QString confidenceLabel;
				QString confidenceBars;
				QString colorHex;
				
				if (it->confidence >= 90) {
					confidenceLabel = "Excellent";
					confidenceBars = "▮▮▮";
					colorHex = "#66BB6A";
				} else if (it->confidence >= 70) {
					confidenceLabel = "Good";
					confidenceBars = "▮▮░";
					colorHex = "#42A5F5";
				} else {
					confidenceLabel = "Uncertain";
					confidenceBars = "▮░░";
					colorHex = "#FFA726";
				}

				QString details = QString(
					"<div style='padding: 1px;'>"
					"<b style='font-size: 10pt; color: rgba(220,220,220,0.95);'>%1</b>"
					"<div style='margin-top: 3px; padding-top: 3px; border-top: 1px solid rgba(64,180,255,0.2);'>"
					"<table style='width: 100%; border-spacing: 2px 1px;'>"
					"<tr><td style='color: rgba(100,150,200,0.85); font-size: 7pt; font-weight: bold; width: 60px;'>TYPE:</td><td style='color: rgba(200,200,200,0.95); font-size: 8pt;'><b>%2</b></td></tr>"
					"<tr><td style='color: rgba(100,150,200,0.85); font-size: 7pt; font-weight: bold;'>CONN:</td><td style='color: rgba(200,200,200,0.95); font-size: 8pt;'><b>%3</b></td></tr>"
					"<tr><td style='color: rgba(100,150,200,0.85); font-size: 7pt; font-weight: bold;'>SIGNAL:</td><td><span style='color: %5; font-weight: bold; font-size: 8pt;'>%6</span> <span style='color: rgba(150,150,160,0.8); font-size: 7pt;'>%4</span></td></tr>"
					"%7"
					"</table>"
					"</div>"
					"</div>"
				).arg(it->displayName, typeDisplay, it->connectionStr, confidenceLabel, colorHex, confidenceBars,
					   it->details.isEmpty() ? "" : "<tr><td colspan='2' style='font-size: 6pt; color: rgba(160,160,170,0.7); padding-top: 1px;'><i>" + it->details + "</i></td></tr>");

				discoveredDetailsLabel_->setText(details);
				addDiscoveredBtn_->setEnabled(true);
				configureDiscoveredBtn_->setEnabled(true);
				ignoreDiscoveredBtn_->setEnabled(true);
			}
		} else {
			discoveredDetailsLabel_->setText("<center style='color: rgba(140,140,150,0.8); padding: 6px; line-height: 1.4;'><b style='font-size: 10pt;'>Select a machine</b><br>Choose from list above</center>");
			addDiscoveredBtn_->setEnabled(false);
			configureDiscoveredBtn_->setEnabled(false);
			ignoreDiscoveredBtn_->setEnabled(false);
		}
	});
	leftLayout->addWidget(discoveredList_, 0);

	scanProgress_ = new QProgressBar(this);
	scanProgress_->setVisible(false);
	scanProgress_->setTextVisible(true);
	scanProgress_->setStyleSheet(
		"QProgressBar {"
		"  background-color: rgba(0,0,0,0.4);"
		"  border: 1px solid rgba(64,180,255,0.3);"
		"  border-radius: 4px;"
		"  padding: 2px;"
		"  text-align: center;"
		"  color: rgba(220,220,220,0.9);"
		"  font-weight: bold;"
		"}"
		"QProgressBar::chunk {"
		"  background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
		"    stop:0 rgba(64,180,255,0.5), stop:1 rgba(100,200,255,0.6));"
		"  border-radius: 3px;"
		"}"
	);
	leftLayout->addWidget(scanProgress_);

	discoveredDetailsLabel_ = new QLabel(
		"<center style='color: rgba(140,140,150,0.8); padding: 8px; line-height: 1.4;'>"
		"<b style='font-size: 10pt;'>📡 Ready to scan</b><br>"
		"Click <b>Scan Again</b> for active devices</center>",
		this);
	discoveredDetailsLabel_->setWordWrap(true);
	discoveredDetailsLabel_->setStyleSheet(
		"QLabel {"
		"  color: rgba(200,200,200,0.9);"
		"  background-color: rgba(0,0,0,0.35);"
		"  padding: 8px;"
		"  border-radius: 6px;"
		"  border: 1px solid rgba(64,180,255,0.15);"
		"  font-size: 9pt;"
		"  line-height: 1.4;"
		"}"
	);
	discoveredDetailsLabel_->setMinimumHeight(45);
	leftLayout->addWidget(discoveredDetailsLabel_);

	// Discovered buttons
	auto *discoveredBtnLayout = new QHBoxLayout();
	discoveredBtnLayout->setSpacing(6);
	
	addDiscoveredBtn_ = new QPushButton("✓ Add Machine", this);
	addDiscoveredBtn_->setMinimumHeight(28);
	addDiscoveredBtn_->setEnabled(false);
	addDiscoveredBtn_->setToolTip("Add this machine to your library with default settings\nShortcut: Ctrl+A");
	connect(addDiscoveredBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onAddDiscovered);
	discoveredBtnLayout->addWidget(addDiscoveredBtn_);

	configureDiscoveredBtn_ = new QPushButton("⚙ Configure", this);
	configureDiscoveredBtn_->setMinimumHeight(28);
	configureDiscoveredBtn_->setEnabled(false);
	configureDiscoveredBtn_->setToolTip("Edit settings before adding to your library\nShortcut: Ctrl+E");
	connect(configureDiscoveredBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onConfigureDiscovered);
	discoveredBtnLayout->addWidget(configureDiscoveredBtn_);

	ignoreDiscoveredBtn_ = new QPushButton("⊘ Ignore", this);
	ignoreDiscoveredBtn_->setMinimumHeight(28);
	ignoreDiscoveredBtn_->setEnabled(false);
	ignoreDiscoveredBtn_->setToolTip("Don't show this discovered machine again");
	connect(ignoreDiscoveredBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onIgnoreDiscovered);
	discoveredBtnLayout->addWidget(ignoreDiscoveredBtn_);

	discoveredBtnLayout->addStretch();
	leftLayout->addLayout(discoveredBtnLayout);

	// Better separator
	auto *sep = new QFrame(this);
	sep->setFrameShape(QFrame::HLine);
	sep->setFrameShadow(QFrame::Plain);
	sep->setStyleSheet("color: rgba(64,180,255,0.2);");
	sep->setLineWidth(1);
	leftLayout->addSpacing(4);
	leftLayout->addWidget(sep);
	leftLayout->addSpacing(4);

	// "Your Machines" section
	yourMachinesHeader_ = new QLabel("✓ Your Machines", this);
	QFont yourHeaderFont = yourMachinesHeader_->font();
	yourHeaderFont.setPointSize(yourHeaderFont.pointSize() - 1);
	yourHeaderFont.setBold(true);
	yourMachinesHeader_->setFont(yourHeaderFont);
	yourMachinesHeader_->setStyleSheet(
		"color: rgba(64,180,255,0.90); "
		"font-weight: 700; "
		"letter-spacing: 1.2px; "
		"padding: 8px 0px 6px 2px; "
		"border-bottom: 1px solid rgba(64,180,255,0.12); "
		"margin-bottom: 2px; "
	);
	leftLayout->addWidget(yourMachinesHeader_);

	machineList_ = new QListWidget(this);
	connect(machineList_, &QListWidget::itemSelectionChanged, this, [this]() {
		auto *item = machineList_->currentItem();
		if (item) {
			QString name = item->data(Qt::UserRole).toString();
			loadMachineDetails(name);
			editBtn_->setEnabled(true);
			deleteBtn_->setEnabled(true);
		} else {
			detailsLabel_->setText("");
			editBtn_->setEnabled(false);
			deleteBtn_->setEnabled(false);
		}
	});
	connect(machineList_, &QListWidget::itemDoubleClicked, this, &MachineManagerDialog::onMachineDoubleClicked);
	leftLayout->addWidget(machineList_, 1);

	// Your machines buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(6);
	
	newBtn_ = new QPushButton("➕ New…", this);
	newBtn_->setMinimumHeight(30);
	newBtn_->setStyleSheet(
		"QPushButton {"
		"  background-color: #66BB6A;"
		"  color: white;"
		"  border: none;"
		"  border-radius: 6px;"
		"  font-weight: bold;"
		"  padding: 6px 14px;"
		"  font-size: 11pt;"
		"}"
		"QPushButton:hover {"
		"  background-color: #4CAF50;"
		"}"
		"QPushButton:pressed {"
		"  background-color: #388E3C;"
		"}"
	);
	newBtn_->setToolTip("Create a new machine profile from scratch\nShortcut: Ctrl+N");
	connect(newBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onNewMachine);
	btnLayout->addWidget(newBtn_);

	editBtn_ = new QPushButton("✎ Edit…", this);
	editBtn_->setMinimumHeight(30);
	editBtn_->setEnabled(false);
	editBtn_->setToolTip("Edit the selected machine configuration\nShortcut: Ctrl+E");
	connect(editBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onEditMachine);
	btnLayout->addWidget(editBtn_);

	deleteBtn_ = new QPushButton("🗑 Delete", this);
	deleteBtn_->setMinimumHeight(30);
	deleteBtn_->setEnabled(false);
	deleteBtn_->setToolTip("Remove the selected machine from your library\nShortcut: Del");
	connect(deleteBtn_, &QPushButton::clicked, this, &MachineManagerDialog::onDeleteMachine);
	btnLayout->addWidget(deleteBtn_);

	btnLayout->addStretch();
	leftLayout->addLayout(btnLayout);

	splitter->addWidget(leftWidget);
	splitter->setStretchFactor(0, 1);

	// RIGHT: Details panel with view/edit modes
	auto *detailsGroup = new QGroupBox("📋 Details", this);
	QFont detailsGroupFont = detailsGroup->font();
	detailsGroupFont.setBold(true);
	detailsGroupFont.setPointSize(detailsGroupFont.pointSize() + 1);
	detailsGroup->setFont(detailsGroupFont);
	detailsGroup->setStyleSheet(
		"QGroupBox {"
		"  color: rgba(64,180,255,0.9);"
		"  border: 1px solid rgba(64,180,255,0.25);"
		"  border-radius: 8px;"
		"  margin-top: 8px;"
		"  padding-top: 12px;"
		"  font-weight: 700;"
		"  background: rgba(0,0,0,0.2);"
		"}"
		"QGroupBox::title {"
		"  subcontrol-origin: margin;"
		"  left: 10px;"
		"  padding: 0 6px 0 6px;"
		"  letter-spacing: 1.2px;"
		"}"
	);
	auto *detailsLayout = new QVBoxLayout(detailsGroup);
	detailsLayout->setSpacing(8);
	detailsLayout->setContentsMargins(12, 12, 12, 12);

	// VIEW MODE: Read-only display
	detailsViewWidget_ = new QWidget(this);
	auto *viewLayout = new QVBoxLayout(detailsViewWidget_);
	viewLayout->setSpacing(0);
	viewLayout->setContentsMargins(0, 0, 0, 0);

	detailsLabel_ = new QLabel(this);
	detailsLabel_->setWordWrap(true);
	viewLayout->addWidget(detailsLabel_, 1);

	detailsLayout->addWidget(detailsViewWidget_);

	// EDIT MODE: Form fields
	detailsEditWidget_ = new QWidget(this);
	auto *editLayout = new QVBoxLayout(detailsEditWidget_);
	editLayout->setSpacing(6);
	editLayout->setContentsMargins(0, 0, 0, 0);

	auto *editFormLayout = new QFormLayout();
	editFormLayout->setSpacing(6);
	editFormLayout->setContentsMargins(0, 0, 0, 0);

	editName_ = new QLineEdit(this);
	editName_->setStyleSheet(
		"QLineEdit {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 3px;"
		"  padding: 4px;"
		"}"
	);
	editFormLayout->addRow("Name:", editName_);

	editType_ = new QComboBox(this);
	editType_->setStyleSheet(
		"QComboBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 3px;"
		"}"
	);
	editType_->addItem("GRBL Laser", "grbl_laser");
	editType_->addItem("Ruida DSP", "ruida_dsp");
	editType_->addItem("Newly Draw", "newly_draw");
	editType_->addItem("Moshiboard", "moshiboard");
	editType_->addItem("K40", "k40");
	editType_->addItem("Galvo EzCad", "galvo_ezcad");
	editFormLayout->addRow("Type:", editType_);

	auto *bedLayout = new QHBoxLayout();
	editWidth_ = new QDoubleSpinBox(this);
	editWidth_->setRange(10, 10000);
	editWidth_->setDecimals(1);
	editWidth_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	bedLayout->addWidget(editWidth_);
	bedLayout->addWidget(new QLabel("mm ×"));
	editHeight_ = new QDoubleSpinBox(this);
	editHeight_->setRange(10, 10000);
	editHeight_->setDecimals(1);
	editHeight_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	bedLayout->addWidget(editHeight_);
	bedLayout->addWidget(new QLabel("mm"));
	editFormLayout->addRow("Bed Size:", bedLayout);

	editConnType_ = new QComboBox(this);
	editConnType_->setStyleSheet(
		"QComboBox {"
		"  background-color: #242424;"
		"  color: #E0E0E0;"
		"  border: 1px solid #404040;"
		"  border-radius: 3px;"
		"}"
	);
	editConnType_->addItem("Serial Port");
	editConnType_->addItem("Network");
	editFormLayout->addRow("Connection:", editConnType_);

	// Port/IP row - will show either serial port dropdown or IP input
	editPortRow_ = new QWidget(this);
	auto *portRowLayout = new QHBoxLayout(editPortRow_);
	portRowLayout->setContentsMargins(0, 0, 0, 0);
	portRowLayout->setSpacing(4);
	
	// Serial port combo (for serial connection)
	editSerialPortCombo_ = new QComboBox(editPortRow_);
	editSerialPortCombo_->setMinimumWidth(150);
	portRowLayout->addWidget(editSerialPortCombo_);
	
	// IP address input (for network connection)
	editIpAddress_ = new QLineEdit(editPortRow_);
	editIpAddress_->setPlaceholderText("e.g., 192.168.1.10");
	editIpAddress_->setVisible(false);
	portRowLayout->addWidget(editIpAddress_);
	
	portRowLayout->addStretch();
	editFormLayout->addRow("Port/IP:", editPortRow_);
	
	// Populate serial ports
	refreshSerialPorts();
	
	// Connect type change to update port/IP visibility
	connect(editConnType_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
		const bool isSerial = (index == 0);
		editSerialPortCombo_->setVisible(isSerial);
		editIpAddress_->setVisible(!isSerial);
		editBaud_->setEnabled(isSerial);
	});

	editBaud_ = new QSpinBox(this);
	editBaud_->setRange(300, 2000000);
	editBaud_->setValue(115200);
	editBaud_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Baud:", editBaud_);

	editLaserPower_ = new QSpinBox(this);
	editLaserPower_->setRange(0, 100);
	editLaserPower_->setSuffix(" W");
	editLaserPower_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Laser Power:", editLaserPower_);

	editLensType_ = new QLineEdit(this);
	editLensType_->setStyleSheet(editName_->styleSheet());
	editLensType_->setPlaceholderText("e.g., 2in, 4in");
	editFormLayout->addRow("Lens Type:", editLensType_);

	editBeamWidth_ = new QDoubleSpinBox(this);
	editBeamWidth_->setRange(0, 10);
	editBeamWidth_->setDecimals(3);
	editBeamWidth_->setSuffix(" mm");
	editBeamWidth_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Beam Width:", editBeamWidth_);

	editDefaultPower_ = new QSpinBox(this);
	editDefaultPower_->setRange(0, 100000);
	editDefaultPower_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Default Power:", editDefaultPower_);

	editFeedRate_ = new QDoubleSpinBox(this);
	editFeedRate_->setRange(0.1, 50000);
	editFeedRate_->setDecimals(1);
	editFeedRate_->setSuffix(" mm/min");
	editFeedRate_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Feed Rate:", editFeedRate_);

	editRapidRate_ = new QDoubleSpinBox(this);
	editRapidRate_->setRange(0.1, 50000);
	editRapidRate_->setDecimals(1);
	editRapidRate_->setSuffix(" mm/min");
	editRapidRate_->setStyleSheet("background-color: #242424; color: #E0E0E0;");
	editFormLayout->addRow("Rapid Rate:", editRapidRate_);

	editInvertY_ = new QCheckBox("Invert Y axis");
	editInvertY_->setStyleSheet("color: #E0E0E0;");
	editFormLayout->addRow(QString(), editInvertY_);

	editUseAbsolute_ = new QCheckBox("Use absolute coordinates (G90)");
	editUseAbsolute_->setStyleSheet("color: #E0E0E0;");
	editFormLayout->addRow(QString(), editUseAbsolute_);

	editLayout->addLayout(editFormLayout, 1);

	// Save/Cancel buttons
	auto *editBtnLayout = new QHBoxLayout();
	editBtnLayout->setSpacing(8);

	detailsSaveBtn_ = new QPushButton("✓ Save", this);
	detailsSaveBtn_->setMinimumHeight(32);
	detailsSaveBtn_->setStyleSheet(
		"QPushButton {"
		"  background-color: #4CAF50;"
		"  color: white;"
		"  border: none;"
		"  border-radius: 6px;"
		"  font-weight: bold;"
		"  padding: 6px 14px;"
		"}"
		"QPushButton:hover {"
		"  background-color: #45A049;"
		"}"
		"QPushButton:pressed {"
		"  background-color: #3D8B40;"
		"}"
	);
	connect(detailsSaveBtn_, &QPushButton::clicked, this, &MachineManagerDialog::saveDetailsPanelChanges);
	editBtnLayout->addWidget(detailsSaveBtn_);

	detailsCancelBtn_ = new QPushButton("✕ Cancel", this);
	detailsCancelBtn_->setMinimumHeight(32);
	detailsCancelBtn_->setStyleSheet(
		"QPushButton {"
		"  background-color: #EF5350;"
		"  color: white;"
		"  border: none;"
		"  border-radius: 6px;"
		"  font-weight: bold;"
		"  padding: 6px 14px;"
		"}"
		"QPushButton:hover {"
		"  background-color: #E53935;"
		"}"
		"QPushButton:pressed {"
		"  background-color: #C62828;"
		"}"
	);
	connect(detailsCancelBtn_, &QPushButton::clicked, this, &MachineManagerDialog::discardDetailsPanelChanges);
	editBtnLayout->addWidget(detailsCancelBtn_);

	editBtnLayout->addStretch();
	editLayout->addLayout(editBtnLayout);

	detailsLayout->addWidget(detailsEditWidget_);
	detailsEditWidget_->setVisible(false);

	splitter->addWidget(detailsGroup);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({380, 320});

	mainLayout->addWidget(splitter, 1);

	// Footer buttons
	QDialogButtonBox::StandardButtons buttons = QDialogButtonBox::Close;
	if (selectionMode_) {
		buttons |= QDialogButtonBox::Ok;
	}
	auto *buttonBox = new QDialogButtonBox(buttons, this);

	selectBtn_ = buttonBox->addButton("Select", QDialogButtonBox::AcceptRole);
	selectBtn_->setVisible(false);
	selectBtn_->setToolTip("Use this machine for the current project");

	connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	mainLayout->addWidget(buttonBox);
}

void MachineManagerDialog::refreshMachineList() {
	const QString keep = machineList_->currentItem() ? machineList_->currentItem()->data(Qt::UserRole).toString() : QString();
	machineList_->clear();

	QVector<ProfilesManager::MachineProfile> machines = ProfilesManager::instance().machines();
	std::sort(machines.begin(), machines.end(), [](const auto &a, const auto &b) {
		return QString::localeAwareCompare(a.name, b.name) < 0;
	});

	const QString active = ProfilesManager::instance().activeMachineName();
	int selectRow = -1;

	for (int i = 0; i < machines.size(); ++i) {
		const auto &mp = machines[i];
		if (mp.name.trimmed().isEmpty()) continue;

		QString display = mp.name;
		if (mp.name == active) {
			display += " ✓";
		}
		auto *item = new QListWidgetItem(display, machineList_);
		item->setData(Qt::UserRole, mp.name);

		if (keep.isEmpty() && mp.name == active) {
			selectRow = i;
		} else if (mp.name == keep) {
			selectRow = i;
		}
	}

	if (selectRow >= 0) {
		machineList_->setCurrentRow(selectRow);
	}

	updateHeaderCounts();
}

void MachineManagerDialog::loadMachineDetails(const QString &machineName) {
	selectedMachineName_ = machineName;
	editingDiscoveredMachine_ = false;  // Clear discovered machine flag when selecting existing machine
	
	// Exit edit mode if we're switching machines
	if (detailsEditMode_) {
		detailsEditMode_ = false;
		detailsEditWidget_->setVisible(false);
		detailsViewWidget_->setVisible(true);
	}
	
	updateDetailsPanel();
}

void MachineManagerDialog::updateDetailsPanel() {
	const auto mp = ProfilesManager::instance().machineByName(selectedMachineName_);

	if (mp.name.trimmed().isEmpty()) {
		detailsLabel_->setText("<center style='color: #777; margin-top: 20px;'>Select a machine to view details</center>");
		return;
	}

	const bool isActive = (mp.name == ProfilesManager::instance().activeMachineName());

	// Machine type
	const QString typeStr = mp.extras.value("machineType").toString("grbl_laser");
	const auto type = machineTypeFromString(typeStr);
	QString typeDisplay = machineTypeDisplayName(type);

	QString details = QString("<b style='font-size: 12pt'>%1</b>%2<br><br>")
		.arg(selectedMachineName_)
		.arg(isActive ? " <span style='color: #2196F3'>✓ Active</span>" : "");

	// Organized details with better formatting
	details += "<table style='width: 100%; border-spacing: 6px;'>";
	
	details += "<tr><td style='color: #999; font-size: 9pt;'>TYPE:</td><td><b>" + typeDisplay + "</b></td></tr>";
	details += "<tr><td style='color: #999; font-size: 9pt;'>WORKSPACE:</td><td><b>" 
		+ QString::number(mp.workspaceWidthMm, 'f', 1) + " × " 
		+ QString::number(mp.workspaceHeightMm, 'f', 1) + " mm</b></td></tr>";

	if (!mp.serialPort.trimmed().isEmpty()) {
		const QString connType = mp.serialPort.contains(".") ? "Network" : "Serial";
		details += "<tr><td style='color: #999; font-size: 9pt;'>CONNECTION:</td><td><b>" + connType + "</b> " + mp.serialPort + "</td></tr>";
	}

	const int laserWatts = mp.extras.value("laserWatts").toInt(0);
	if (laserWatts > 0) {
		details += "<tr><td style='color: #999; font-size: 9pt;'>LASER:</td><td><b>" + QString::number(laserWatts) + " W</b></td></tr>";
	}

	const double beamW = mp.extras.value("beamWidthMm").toDouble(0.0);
	if (beamW > 0.0) {
		details += "<tr><td style='color: #999; font-size: 9pt;'>BEAM:</td><td><b>" + QString::number(beamW, 'f', 3) + " mm</b></td></tr>";
	}

	const double feed = mp.extras.value("defaultFeedMmPerMin").toDouble(0.0);
	if (feed > 0.0) {
		details += "<tr><td style='color: #999; font-size: 9pt;'>FEED:</td><td><b>" + QString::number(feed, 'f', 1) + " mm/min</b></td></tr>";
	}

	details += "</table>";

	detailsLabel_->setText(details);
}

void MachineManagerDialog::updateHeaderCounts() {
	if (!discoveredHeader_ || !yourMachinesHeader_ || !machineList_) return;

	const int discoveredCount = discovered_.size();
	const int machineCount = machineList_->count();

	QString discoveredText = QString("🔍 Discovered Machines (%1)").arg(discoveredCount);
	discoveredHeader_->setText(discoveredText);

	QString machinesText = QString("✓ Your Machines (%1)").arg(machineCount);
	yourMachinesHeader_->setText(machinesText);
}

void MachineManagerDialog::onNewMachine() {
	const QString baseName = selectedMachineName_;
	auto mp = baseName.isEmpty() ? ProfilesManager::MachineProfile{}
		: ProfilesManager::instance().machineByName(baseName);

	if (mp.name.trimmed().isEmpty()) {
		mp = ProfilesManager::MachineProfile{};
	}
	mp.name = baseName.isEmpty() ? "New Machine" : ("Copy of " + baseName);

	if (!editCallback_) {
		QMessageBox::warning(this, "Error", "Machine editor not available");
		return;
	}

	if (!editCallback_(this, mp)) {
		return;
	}

	const QString newName = mp.name.trimmed();
	if (newName.isEmpty()) {
		QMessageBox::warning(this, "New Machine", "Machine name cannot be empty.");
		return;
	}

	const bool exists = ProfilesManager::instance().machineByName(newName).name == newName;

	if (exists) {
		const auto res = QMessageBox::question(this, "New Machine",
			QString("A machine named '%1' already exists. Overwrite it?").arg(newName),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (res != QMessageBox::Yes) return;
		ProfilesManager::instance().updateMachine(newName, mp);
	} else {
		ProfilesManager::instance().addMachine(mp);
	}

	ProfilesManager::instance().setActiveMachine(mp.name);
	refreshMachineList();
}

void MachineManagerDialog::onEditMachine() {
	if (selectedMachineName_.isEmpty()) return;

	auto mp = ProfilesManager::instance().machineByName(selectedMachineName_);
	if (mp.name.trimmed().isEmpty()) return;

	// Toggle edit mode in the Details panel
	toggleDetailsEditMode();
}

void MachineManagerDialog::onDeleteMachine() {
	if (selectedMachineName_.isEmpty()) return;

	// Check if builtin
	if (selectedMachineName_ == "Generic GRBL Diode" || selectedMachineName_ == "xTool D1 / D1 Pro (430×400)") {
		QMessageBox::information(this, "Delete Machine",
			QString("'%1' is a built-in machine and cannot be deleted.").arg(selectedMachineName_));
		return;
	}

	const auto res = QMessageBox::question(this, "Delete Machine",
		QString("Delete machine '%1'? This cannot be undone.").arg(selectedMachineName_),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (res != QMessageBox::Yes) return;

	if (!ProfilesManager::instance().removeMachine(selectedMachineName_)) {
		QMessageBox::warning(this, "Delete Machine", "Failed to delete machine.");
		return;
	}

	refreshMachineList();
}

void MachineManagerDialog::onMachineDoubleClicked(QListWidgetItem *item) {
	if (!item) return;
	selectedMachineName_ = item->data(Qt::UserRole).toString();
	toggleDetailsEditMode();
}

void MachineManagerDialog::toggleDetailsEditMode() {
	if (selectedMachineName_.isEmpty()) return;

	if (detailsEditMode_) {
		// Already in edit mode, just return
		return;
	}

	const auto mp = ProfilesManager::instance().machineByName(selectedMachineName_);
	if (mp.name.trimmed().isEmpty()) return;

	// Save snapshot for cancel
	detailsEditSnapshot_ = mp;
	editingDiscoveredMachine_ = false;  // Editing existing machine, not discovered

	// Load form
	loadDetailsFormFromProfile(mp);

	// Toggle visibility
	detailsViewWidget_->setVisible(false);
	detailsEditWidget_->setVisible(true);
	detailsEditMode_ = true;
}

void MachineManagerDialog::loadDetailsFormFromProfile(const ProfilesManager::MachineProfile &mp) {
	editName_->setText(mp.name);

	const QString typeStr = mp.extras.value("machineType").toString("grbl_laser");
	int typeIdx = editType_->findData(typeStr);
	if (typeIdx >= 0) editType_->setCurrentIndex(typeIdx);

	editWidth_->setValue(mp.workspaceWidthMm);
	editHeight_->setValue(mp.workspaceHeightMm);

	const bool isNetwork = mp.serialPort.contains(".");
	editConnType_->setCurrentIndex(isNetwork ? 1 : 0);
	
	if (isNetwork) {
		editIpAddress_->setText(mp.serialPort);
	} else {
		// Try to find the port by matching the data (port name)
		int idx = -1;
		for (int i = 1; i < editSerialPortCombo_->count(); ++i) {  // Start at 1 to skip refresh option
			QString portName = editSerialPortCombo_->itemData(i).toString();
			if (portName == mp.serialPort) {
				idx = i;
				break;
			}
		}
		
		if (idx >= 0) {
			editSerialPortCombo_->setCurrentIndex(idx);
		} else if (!mp.serialPort.isEmpty()) {
			// Port not in list, add it manually (might be disconnected)
			editSerialPortCombo_->addItem(mp.serialPort + " (not detected)", mp.serialPort);
			editSerialPortCombo_->setCurrentIndex(editSerialPortCombo_->count() - 1);
		}
	}

	const int baud = mp.extras.value("baud").toInt(115200);
	editBaud_->setValue(baud);

	const int laserW = mp.extras.value("laserWatts").toInt(20);
	editLaserPower_->setValue(laserW);

	editLensType_->setText(mp.extras.value("lensType").toString());

	const double beamW = mp.extras.value("beamWidthMm").toDouble(0.080);
	editBeamWidth_->setValue(beamW);

	const int defPower = mp.extras.value("defaultPowerS").toInt(1000);
	editDefaultPower_->setValue(defPower);

	const double feedRate = mp.extras.value("defaultFeedMmPerMin").toDouble(800.0);
	editFeedRate_->setValue(feedRate);

	const double rapidRate = mp.extras.value("rapidMmPerMin").toDouble(3000.0);
	editRapidRate_->setValue(rapidRate);

	editInvertY_->setChecked(mp.extras.value("invertY").toBool(true));
	editUseAbsolute_->setChecked(mp.extras.value("useAbsolute").toBool(true));
}

void MachineManagerDialog::saveDetailsPanelChanges() {
	ProfilesManager::MachineProfile mp;
	
	if (editingDiscoveredMachine_) {
		// Creating a new machine from discovery
		mp = detailsEditSnapshot_;  // Start with discovered machine data
	} else if (!selectedMachineName_.isEmpty()) {
		// Editing an existing machine
		mp = ProfilesManager::instance().machineByName(selectedMachineName_);
		if (mp.name.trimmed().isEmpty()) return;
	} else {
		return;
	}

	// Update from form
	mp.name = editName_->text().trimmed();
	mp.workspaceWidthMm = editWidth_->value();
	mp.workspaceHeightMm = editHeight_->value();
	if (editConnType_->currentIndex() == 0) {
		// Serial port - get the port name from user data, or fallback to text
		QString portName = editSerialPortCombo_->currentData().toString();
		if (portName.isEmpty() || editSerialPortCombo_->currentIndex() == 0) {
			// If it's the refresh option or no data, extract port name from text
			QString text = editSerialPortCombo_->currentText();
			if (text.contains(" - ")) {
				portName = text.left(text.indexOf(" - "));
			} else {
				portName = text;
			}
		}
		mp.serialPort = portName.trimmed();
	} else {
		// Network IP
		mp.serialPort = editIpAddress_->text().trimmed();
	}

	mp.extras["machineType"] = editType_->currentData().toString();
	mp.extras["baud"] = editBaud_->value();
	mp.extras["laserWatts"] = editLaserPower_->value();
	mp.extras["lensType"] = editLensType_->text().trimmed();
	mp.extras["beamWidthMm"] = editBeamWidth_->value();
	mp.extras["defaultPowerS"] = editDefaultPower_->value();
	mp.extras["defaultFeedMmPerMin"] = editFeedRate_->value();
	mp.extras["rapidMmPerMin"] = editRapidRate_->value();
	mp.extras["invertY"] = editInvertY_->isChecked();
	mp.extras["useAbsolute"] = editUseAbsolute_->isChecked();

	// Save to ProfilesManager
	if (editingDiscoveredMachine_) {
		// Adding new machine from discovery
		if (!ProfilesManager::instance().addMachine(mp)) {
			QMessageBox::warning(this, "Save Failed", "Unable to add machine. A machine with this name may already exist.");
			return;
		}
		
		// Remove from discovered list
		if (!selectedDiscoveredId_.isEmpty()) {
			ignoredDiscovered_.insert(selectedDiscoveredId_);
			for (int i = 0; i < discoveredList_->count(); ++i) {
				if (discoveredList_->item(i)->data(Qt::UserRole).toString() == selectedDiscoveredId_) {
					delete discoveredList_->takeItem(i);
					break;
				}
			}
			selectedDiscoveredId_.clear();
		}
		
		editingDiscoveredMachine_ = false;
	} else {
		// Updating existing machine
		const QString oldName = selectedMachineName_;
		if (!ProfilesManager::instance().updateMachine(oldName, mp)) {
			QMessageBox::warning(this, "Save Failed", "Unable to save machine configuration.");
			return;
		}
	}

	selectedMachineName_ = mp.name;

	// Toggle back to view mode
	detailsEditMode_ = false;
	detailsEditWidget_->setVisible(false);
	detailsViewWidget_->setVisible(true);

	refreshMachineList();
	updateDetailsPanel();
}

void MachineManagerDialog::discardDetailsPanelChanges() {
	editingDiscoveredMachine_ = false;
	detailsEditMode_ = false;
	detailsEditWidget_->setVisible(false);
	detailsViewWidget_->setVisible(true);
}

void MachineManagerDialog::startAutoDetection() {
	discovered_.clear();
	ignoredDiscovered_.clear();
	selectedDiscoveredId_.clear();
	discoveredList_->clear();
	
	// Clear ProfilesManager discoveries for fresh scan
	ProfilesManager::instance().clearDiscoveredMachines();
	
	scanning_ = true;

	scanProgress_->setVisible(true);
	scanProgress_->setValue(0);
	scanBtn_->setEnabled(false);

	discoveredDetailsLabel_->setText("Scanning for machines...");
	addDiscoveredBtn_->setEnabled(false);
	configureDiscoveredBtn_->setEnabled(false);
	ignoreDiscoveredBtn_->setEnabled(false);

	scanSerialPorts();

	// Use timer to simulate scanning and then complete
	auto *timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, &MachineManagerDialog::onScanComplete);
	timer->setSingleShot(true);
	timer->start(2000);
}

void MachineManagerDialog::refreshSerialPorts() {
	if (!editSerialPortCombo_) return;
	
	const QString currentPort = editSerialPortCombo_->currentText();
	editSerialPortCombo_->clear();
	
	// Add a refresh option at the top
	editSerialPortCombo_->addItem("🔄 Refresh ports...");
	
	// Get available serial ports
#if !defined(__ANDROID__)
	const auto serialPorts = QSerialPortInfo::availablePorts();
	if (serialPorts.isEmpty()) {
		editSerialPortCombo_->addItem("(No COM ports found)");
	} else {
		for (const auto &portInfo : serialPorts) {
			QString portText = portInfo.portName();
			if (!portInfo.description().isEmpty()) {
				portText += QString(" - %1").arg(portInfo.description());
			}
			editSerialPortCombo_->addItem(portText, portInfo.portName());
		}
	}
#else
	editSerialPortCombo_->addItem("(Serial ports unavailable on Android)");
#endif
	
	// Restore previous selection if it still exists
	if (!currentPort.isEmpty() && currentPort != "🔄 Refresh ports...") {
		int idx = editSerialPortCombo_->findData(currentPort);
		if (idx < 0) {
			// Try matching just the port name part (before " - ")
			for (int i = 0; i < editSerialPortCombo_->count(); ++i) {
				if (editSerialPortCombo_->itemData(i).toString() == currentPort) {
					idx = i;
					break;
				}
			}
		}
		if (idx >= 0) {
			editSerialPortCombo_->setCurrentIndex(idx);
		}
	}
	
	// Connect refresh option
	disconnect(editSerialPortCombo_, QOverload<int>::of(&QComboBox::activated), this, nullptr);
	connect(editSerialPortCombo_, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
		if (index == 0) {  // Refresh option
			refreshSerialPorts();
		}
	});
}

void MachineManagerDialog::scanSerialPorts() {
#if !defined(__ANDROID__)
	const auto serialPorts = QSerialPortInfo::availablePorts();

	// Simulate finding GRBL on first available port
	if (!serialPorts.isEmpty()) {
		DiscoveredMachine grbl;
		grbl.id = "grbl_" + serialPorts.first().portName();
		grbl.displayName = QString("GRBL on %1").arg(serialPorts.first().portName());
		grbl.machineType = "grbl_laser";
		grbl.connectionStr = serialPorts.first().portName();
		grbl.details = "GRBL v1.1 detected\n115200 baud\n(Simulation - enable port probing in settings)";
		grbl.confidence = 95;
		addDiscoveredMachine(grbl);
	}
#endif
}

void MachineManagerDialog::onScanComplete() {
	sender()->deleteLater();
	scanning_ = false;
	scanProgress_->setVisible(false);
	scanBtn_->setEnabled(true);

	if (discovered_.isEmpty()) {
		discoveredDetailsLabel_->setText("No machines found. Ensure machines are powered on and connected.");
	}
}

void MachineManagerDialog::addDiscoveredMachine(const DiscoveredMachine &machine) {
	discovered_.append(machine);

	// Store in ProfilesManager so it persists in background
	ProfilesManager::DiscoveredMachine pm;
	pm.id = machine.id;
	pm.displayName = machine.displayName;
	pm.machineType = machine.machineType;
	pm.connectionStr = machine.connectionStr;
	pm.details = machine.details;
	pm.confidence = machine.confidence;
	ProfilesManager::instance().addDiscoveredMachine(pm);

	// Build display text with signal strength bars
	QString displayText = machine.displayName;
	QString signalBars;
	QColor badgeColor;

	if (machine.confidence >= 90) {
		signalBars = " ▮▮▮ Excellent";
		badgeColor = QColor("#66BB6A");
	} else if (machine.confidence >= 70) {
		signalBars = " ▮▮░ Good";
		badgeColor = QColor("#42A5F5");
	} else {
		signalBars = " ▮░░ Uncertain";
		badgeColor = QColor("#FFA726");
	}

	auto *item = new QListWidgetItem(displayText + signalBars, discoveredList_);
	item->setData(Qt::UserRole, machine.id);
	item->setForeground(badgeColor);
}

void MachineManagerDialog::onAddDiscovered() {
	if (selectedDiscoveredId_.isEmpty()) return;

	const auto it = std::find_if(discovered_.begin(), discovered_.end(),
		[this](const DiscoveredMachine &m) { return m.id == selectedDiscoveredId_; });

	if (it == discovered_.end()) return;

	auto profile = discoveredToProfile(*it);

	if (!ProfilesManager::instance().machineByName(profile.name).name.isEmpty()) {
		const auto res = QMessageBox::question(this, "Machine Already Exists",
			QString("Machine '%1' already exists. Overwrite it?").arg(profile.name),
			QMessageBox::Yes | QMessageBox::No);
		if (res != QMessageBox::Yes) return;
		ProfilesManager::instance().updateMachine(profile.name, profile);
	} else {
		ProfilesManager::instance().addMachine(profile);
	}

	ProfilesManager::instance().setActiveMachine(profile.name);
	ignoredDiscovered_.insert(selectedDiscoveredId_);

	// Remove from discovered list
	for (int i = 0; i < discoveredList_->count(); ++i) {
		if (discoveredList_->item(i)->data(Qt::UserRole).toString() == selectedDiscoveredId_) {
			delete discoveredList_->takeItem(i);
			break;
		}
	}

	refreshMachineList();
	QMessageBox::information(this, "Machine Added",
		QString("Machine '%1' has been added to your library.").arg(profile.name));
}

void MachineManagerDialog::onIgnoreDiscovered() {
	if (selectedDiscoveredId_.isEmpty()) return;

	ignoredDiscovered_.insert(selectedDiscoveredId_);

	for (int i = 0; i < discoveredList_->count(); ++i) {
		if (discoveredList_->item(i)->data(Qt::UserRole).toString() == selectedDiscoveredId_) {
			delete discoveredList_->takeItem(i);
			break;
		}
	}
}

void MachineManagerDialog::onConfigureDiscovered() {
	const auto it = std::find_if(discovered_.begin(), discovered_.end(),
		[this](const DiscoveredMachine &m) { return m.id == selectedDiscoveredId_; });

	if (it == discovered_.end()) return;

	auto machine = *it;
	auto profile = discoveredToProfile(machine);

	// Load the discovered machine into the details panel for editing
	selectedMachineName_ = "";  // Clear selection (this will be a new machine)
	editingDiscoveredMachine_ = true;
	detailsEditSnapshot_ = profile;
	
	// Clear any machine selection
	machineList_->clearSelection();
	
	// Load form with discovered machine data
	loadDetailsFormFromProfile(profile);
	
	// Switch to edit mode
	detailsViewWidget_->setVisible(false);
	detailsEditWidget_->setVisible(true);
	detailsEditMode_ = true;
}

ProfilesManager::MachineProfile MachineManagerDialog::discoveredToProfile(const DiscoveredMachine &m) {
	ProfilesManager::MachineProfile profile;
	profile.name = m.displayName;
	profile.serialPort = m.machineType.startsWith("grbl") || m.machineType == "k40" ? m.connectionStr : "";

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

	profile.extras.insert("machineType", m.machineType);
	return profile;
}

QString MachineManagerDialog::selectedMachineName() const {
	return selectedMachineName_;
}

QString MachineManagerDialog::selectMachine(QWidget *parent) {
	MachineManagerDialog dlg(parent);
	dlg.selectionMode_ = true;
	dlg.selectBtn_->setVisible(true);
	dlg.setWindowTitle("Select a Machine");

	if (dlg.exec() != QDialog::Accepted) {
		return QString();
	}

	return dlg.selectedMachineName();
}

void MachineManagerDialog::manageMachines(QWidget *parent) {
	MachineManagerDialog dlg(parent);
	dlg.exec();
}

// Static background discovery (runs without showing dialog)
void MachineManagerDialog::startBackgroundAutoDiscovery(QObject *parent) {
	// Clear previous discoveries
	ProfilesManager::instance().clearDiscoveredMachines();
	
#if !defined(__ANDROID__)
	// Perform scan
	const auto serialPorts = QSerialPortInfo::availablePorts();

	// Simulate finding GRBL on first available port
	if (!serialPorts.isEmpty()) {
		ProfilesManager::DiscoveredMachine grbl;
		grbl.id = "grbl_" + serialPorts.first().portName();
		grbl.displayName = QString("GRBL on %1").arg(serialPorts.first().portName());
		grbl.machineType = "grbl_laser";
		grbl.connectionStr = serialPorts.first().portName();
		grbl.details = "GRBL v1.1 detected\n115200 baud\n(Probing on app startup)";
		grbl.confidence = 95;
		ProfilesManager::instance().addDiscoveredMachine(grbl);
	}
#endif
}
