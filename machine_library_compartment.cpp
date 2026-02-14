#include "machine_library_compartment.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>

MachineLIbraryCompartment::MachineLIbraryCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	setCompartmentStyle("YOUR MACHINES", QColor(66, 165, 245), 420, 400);
	createContent();
	refreshMachineList();
}

MachineLIbraryCompartment::~MachineLIbraryCompartment() {
}

void MachineLIbraryCompartment::createContent() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	setupYourMachinesSection();

	// Machine details info panel
	detailsLabel_ = new QLabel();
	detailsLabel_->setWordWrap(true);
	detailsLabel_->setMinimumHeight(70);
	detailsLabel_->setMaximumHeight(110);
	detailsLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	detailsLabel_->setStyleSheet(
		"QLabel { background-color: rgba(0,0,0,0.3); color: rgba(200,200,210,0.9); "
		"border: 1px solid rgba(66,165,245,0.15); border-radius: 4px; padding: 8px; font-size: 8pt; }"
	);
	detailsLabel_->setText("<i style='color: rgba(140,150,160,0.7);'>Select a machine to view details</i>");
	mainLayout->addWidget(detailsLabel_);
}

void MachineLIbraryCompartment::setupYourMachinesSection() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	// Header with count
	yourMachinesHeader_ = new QLabel("⚙ Your Machines (0)");
	yourMachinesHeader_->setStyleSheet(
		"color: rgba(66,165,245,0.95); font-weight: 700; font-size: 10pt; "
		"padding: 4px 0px; letter-spacing: 0.3px;"
	);
	mainLayout->addWidget(yourMachinesHeader_);

	// List widget
	machineList_ = new QListWidget();
	machineList_->setMinimumHeight(120);
	machineList_->setStyleSheet(
		"QListWidget { background-color: rgba(0,0,0,0.25); color: rgba(200,200,210,0.9); "
		"border: 1px solid rgba(66,165,245,0.15); border-radius: 4px; padding: 4px; "
		"selection-background-color: rgba(66,165,245,0.3); selection-color: rgba(255,255,255,0.95); }"
		"QListWidget::item { padding: 8px; border-radius: 3px; margin: 1px 0; }"
		"QListWidget::item:hover { background-color: rgba(66,165,245,0.15); }"
	);
	connect(machineList_, &QListWidget::itemSelectionChanged, this, [this]() {
		auto items = machineList_->selectedItems();
		onMachineSelected(items.isEmpty() ? nullptr : items.first());
	});
	mainLayout->addWidget(machineList_);

	mainLayout->addSpacing(8);

	// Action buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(6);

	newBtn_ = new QPushButton("➕ New Machine");
	newBtn_->setMinimumHeight(32);
	newBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(102,187,106,0.15); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.3); border-radius: 4px; font-size: 9pt; "
		"font-weight: 600; padding: 6px 12px; }"
		"QPushButton:hover { background-color: rgba(102,187,106,0.25); border-color: #66BB6A; }"
		"QPushButton:pressed { background-color: rgba(102,187,106,0.35); }"
	);
	connect(newBtn_, &QPushButton::clicked, this, &MachineLIbraryCompartment::onNewMachine);

	editBtn_ = new QPushButton("✎ Edit");
	editBtn_->setEnabled(false);
	editBtn_->setMinimumHeight(32);
	editBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(66,165,245,0.15); color: #42A5F5; "
		"border: 1px solid rgba(66,165,245,0.3); border-radius: 4px; font-size: 9pt; "
		"font-weight: 600; padding: 6px 12px; }"
		"QPushButton:hover:enabled { background-color: rgba(66,165,245,0.25); border-color: #42A5F5; }"
		"QPushButton:pressed { background-color: rgba(66,165,245,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(editBtn_, &QPushButton::clicked, this, &MachineLIbraryCompartment::onEditMachine);

	deleteBtn_ = new QPushButton("🗑 Delete");
	deleteBtn_->setEnabled(false);
	deleteBtn_->setMinimumHeight(32);
	deleteBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(239,83,80,0.15); color: #EF5350; "
		"border: 1px solid rgba(239,83,80,0.3); border-radius: 4px; font-size: 9pt; "
		"font-weight: 600; padding: 6px 12px; }"
		"QPushButton:hover:enabled { background-color: rgba(239,83,80,0.25); border-color: #EF5350; }"
		"QPushButton:pressed { background-color: rgba(239,83,80,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(deleteBtn_, &QPushButton::clicked, this, &MachineLIbraryCompartment::onDeleteMachine);

	btnLayout->addWidget(newBtn_);
	btnLayout->addWidget(editBtn_);
	btnLayout->addWidget(deleteBtn_);
	btnLayout->addStretch();
	mainLayout->addLayout(btnLayout);
}

void MachineLIbraryCompartment::refreshMachineList() {
	machineList_->clear();
	const auto allMachines = ProfilesManager::instance().machines();
	
	for (const auto &mp : allMachines) {
		const QString &name = mp.name;
		auto *item = new QListWidgetItem(machineList_);
		item->setData(Qt::UserRole, name);
		
		const QString activeName = ProfilesManager::instance().activeMachineName();
		const bool isActive = (name == activeName);
		
		QString activeMarker = isActive ? " ✓" : "";
		QString displayText = name + activeMarker;
		
		item->setText(displayText);
		machineList_->addItem(item);
	}
	
	yourMachinesHeader_->setText(QString("⚙ Your Machines (%1)").arg(allMachines.size()));
}

void MachineLIbraryCompartment::onMachineSelected(QListWidgetItem *item) {
	if (!item) {
		detailsLabel_->setText("<i style='color: rgba(140,150,160,0.7);'>Select a machine to view details</i>");
		editBtn_->setEnabled(false);
		deleteBtn_->setEnabled(false);
		selectedMachineName_ = "";
		return;
	}

	selectedMachineName_ = item->data(Qt::UserRole).toString();
	editBtn_->setEnabled(true);
	deleteBtn_->setEnabled(true);
	
	// Show machine details
	const auto mp = ProfilesManager::instance().machineByName(selectedMachineName_);
	if (!mp.name.trimmed().isEmpty()) {
		const bool isActive = (mp.name == ProfilesManager::instance().activeMachineName());
		const QString typeStr = mp.extras.value("machineType").toString("grbl_laser");
		QString typeDisplay = "GRBL Laser";
		if (typeStr == "ruida_dsp") typeDisplay = "Ruida DSP";
		else if (typeStr == "k40") typeDisplay = "K40";
		
		QString portInfo = "";
		if (!mp.serialPort.isEmpty()) {
			portInfo = QString(" | Port: <b>%1</b>").arg(mp.serialPort);
		} else if (!mp.extras.value("ipAddress").toString().isEmpty()) {
			portInfo = QString(" | IP: <b>%1</b>").arg(mp.extras.value("ipAddress").toString());
		}
		
		QString details = QString("<b>%1</b>%2<br>"
			"<span style='font-size: 7pt; color: rgba(150,160,170,0.8);'>"
			"Type: <b>%3</b> | Workspace: <b>%4×%5mm</b>%6</span>")
			.arg(selectedMachineName_,
				 isActive ? "<span style='color: #66BB6A;'> ✓ Active</span>" : "",
				 typeDisplay,
				 QString::number(mp.workspaceWidthMm, 'f', 0),
				 QString::number(mp.workspaceHeightMm, 'f', 0),
				 portInfo);
		
		if (detailsLabel_) detailsLabel_->setText(details);
	}
}

void MachineLIbraryCompartment::onNewMachine() {
	emit newMachineRequested();
}

void MachineLIbraryCompartment::onEditMachine() {
	if (selectedMachineName_.isEmpty()) return;
	emit editMachineRequested(selectedMachineName_);
}

void MachineLIbraryCompartment::onDeleteMachine() {
	if (selectedMachineName_.isEmpty()) return;

	if (selectedMachineName_ == "Generic GRBL Diode" || selectedMachineName_ == "xTool D1 / D1 Pro (430×400)") {
		QMessageBox::information(this, "Delete Machine", "Built-in machines cannot be deleted.");
		return;
	}

	const auto res = QMessageBox::question(this, "Delete Machine",
		QString("Delete '%1'?").arg(selectedMachineName_));
	if (res != QMessageBox::Yes) return;

	ProfilesManager::instance().removeMachine(selectedMachineName_);
	refreshMachineList();
}
