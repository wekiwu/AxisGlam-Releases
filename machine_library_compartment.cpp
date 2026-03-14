// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "machine_library_compartment.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>

MachineLIbraryCompartment::MachineLIbraryCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	setCompartmentStyle("YOUR MACHINES", QColor(57, 211, 83), 420, 400);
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
		"border: 1px solid rgba(57,211,83,0.18); border-radius: 6px; padding: 8px; font-size: 8pt; }"
	);
	detailsLabel_->setText("<i style='color: rgba(140,150,160,0.7);'>Select a machine to view details</i>");
	mainLayout->addWidget(detailsLabel_);
}

void MachineLIbraryCompartment::setupYourMachinesSection() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	// Header with count
	yourMachinesHeader_ = new QLabel(QStringLiteral("\xe2\x9a\x99 Your Machines (0)"));
	yourMachinesHeader_->setStyleSheet(
		"color: rgba(57,211,83,0.95); font-weight: 700; font-size: 10pt; "
		"padding: 4px 0px; letter-spacing: 0.3px;"
	);
	mainLayout->addWidget(yourMachinesHeader_);

	// List widget
	machineList_ = new QListWidget();
	machineList_->setMinimumHeight(120);
	machineList_->setStyleSheet(
		"QListWidget { background-color: rgba(0,0,0,0.25); color: rgba(200,200,210,0.9); "
		"border: 1px solid rgba(57,211,83,0.18); border-radius: 6px; padding: 4px; "
		"selection-background-color: rgba(57,211,83,0.25); selection-color: rgba(255,255,255,0.95); }"
		"QListWidget::item { padding: 8px; border-radius: 4px; margin: 1px 0; font-size: 11px; }"
		"QListWidget::item:hover { background-color: rgba(57,211,83,0.12); }"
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

	newBtn_ = new QPushButton(QStringLiteral("\xe2\x9e\x95 New Machine"));
	newBtn_->setMinimumHeight(32);
	newBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(57,211,83,0.15); color: #39D353; "
		"border: 1px solid rgba(57,211,83,0.3); border-radius: 6px; font-size: 9pt; "
		"font-weight: 600; padding: 6px 12px; }"
		"QPushButton:hover { background-color: rgba(57,211,83,0.25); border-color: #39D353; }"
		"QPushButton:pressed { background-color: rgba(57,211,83,0.35); }"
	);
	connect(newBtn_, &QPushButton::clicked, this, &MachineLIbraryCompartment::onNewMachine);

	editBtn_ = new QPushButton(QStringLiteral("\xe2\x9c\x8e Edit"));
	editBtn_->setEnabled(false);
	editBtn_->setMinimumHeight(32);
	editBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(79,170,255,0.15); color: #4FAAFF; "
		"border: 1px solid rgba(79,170,255,0.3); border-radius: 6px; font-size: 9pt; "
		"font-weight: 600; padding: 6px 12px; }"
		"QPushButton:hover:enabled { background-color: rgba(79,170,255,0.25); border-color: #4FAAFF; }"
		"QPushButton:pressed { background-color: rgba(79,170,255,0.35); }"
		"QPushButton:disabled { background-color: rgba(60,60,70,0.2); color: rgba(120,120,130,0.5); "
		"border-color: rgba(80,80,90,0.3); }"
	);
	connect(editBtn_, &QPushButton::clicked, this, &MachineLIbraryCompartment::onEditMachine);

	deleteBtn_ = new QPushButton(QStringLiteral("\xf0\x9f\x97\x91 Delete"));
	deleteBtn_->setEnabled(false);
	deleteBtn_->setMinimumHeight(32);
	deleteBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(239,83,80,0.15); color: #EF5350; "
		"border: 1px solid rgba(239,83,80,0.3); border-radius: 6px; font-size: 9pt; "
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

		QString activeMarker = isActive ? QStringLiteral(" \xe2\x9c\x93") : QString();
		QString displayText = name + activeMarker;

		item->setText(displayText);
		machineList_->addItem(item);
	}

	yourMachinesHeader_->setText(QStringLiteral("\xe2\x9a\x99 Your Machines (%1)").arg(allMachines.size()));
}

void MachineLIbraryCompartment::onMachineSelected(QListWidgetItem *item) {
	if (!item) {
		detailsLabel_->setText("<i style='color: rgba(140,150,160,0.7);'>Select a machine to view details</i>");
		editBtn_->setEnabled(false);
		deleteBtn_->setEnabled(false);
		selectedMachineName_.clear();
		return;
	}

	selectedMachineName_ = item->data(Qt::UserRole).toString();
	editBtn_->setEnabled(true);
	deleteBtn_->setEnabled(true);

	// Show machine details
	const auto mp = ProfilesManager::instance().machineByName(selectedMachineName_);
	if (!mp.name.trimmed().isEmpty()) {
		const bool isActive = (mp.name == ProfilesManager::instance().activeMachineName());
		const QString typeStr = mp.extras.value(QStringLiteral("machineType")).toString(QStringLiteral("grbl_laser"));
		QString typeDisplay = QStringLiteral("GRBL Laser");
		if (typeStr == QStringLiteral("ruida_dsp")) typeDisplay = QStringLiteral("Ruida DSP");
		else if (typeStr == QStringLiteral("k40")) typeDisplay = QStringLiteral("K40");

		QString portInfo;
		if (!mp.serialPort.isEmpty()) {
			portInfo = QStringLiteral(" | Port: <b>%1</b>").arg(mp.serialPort);
		} else {
			const QString wifiHost = mp.extras.value(QStringLiteral("wifiHost")).toString().trimmed();
			const QString ipAddr = mp.extras.value(QStringLiteral("ipAddress")).toString().trimmed();
			const QString addr = wifiHost.isEmpty() ? ipAddr : wifiHost;
			if (!addr.isEmpty()) {
				portInfo = QStringLiteral(" | IP: <b>%1</b>").arg(addr);
			}
		}

		QString details = QStringLiteral("<b>%1</b>%2<br>"
			"<span style='font-size: 7pt; color: rgba(150,160,170,0.8);'>"
			"Type: <b>%3</b> | Workspace: <b>%4\u00D7%5mm</b>%6</span>")
			.arg(selectedMachineName_,
				 isActive ? QStringLiteral("<span style='color: #39D353;'> \xe2\x9c\x93 Active</span>") : QString(),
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

	if (selectedMachineName_ == QStringLiteral("Generic GRBL Diode")
		|| selectedMachineName_ == QStringLiteral("xTool D1 / D1 Pro (430\u00D7400)")) {
		QMessageBox::information(this, QStringLiteral("Delete Machine"),
								 QStringLiteral("Built-in machines cannot be deleted."));
		return;
	}

	const auto res = QMessageBox::question(this, QStringLiteral("Delete Machine"),
		QStringLiteral("Delete '%1'?").arg(selectedMachineName_));
	if (res != QMessageBox::Yes) return;

	ProfilesManager::instance().removeMachine(selectedMachineName_);
	refreshMachineList();
}
