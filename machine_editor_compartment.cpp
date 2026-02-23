#include "pch.h"
#include "machine_editor_compartment.h"
#include "machine_profile_editor.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QPushButton>
#include <QMessageBox>

MachineEditorCompartment::MachineEditorCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	setCompartmentStyle("MACHINE EDITOR", QColor(102, 187, 106), 420, 580);
	createContent();
}

MachineEditorCompartment::~MachineEditorCompartment() {
}

void MachineEditorCompartment::createContent() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	profileEditor_ = new MachineProfileEditor(this);
	profileEditor_->setAccentColor(QColor(102, 187, 106));

	auto *scrollArea = new QScrollArea(this);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setStyleSheet(QStringLiteral(
		"QScrollArea { background: transparent; border: none; }"
		"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
		"QScrollBar::handle:vertical { background: rgba(102,187,106,0.4); border-radius: 4px; }"));
	scrollArea->setWidget(profileEditor_);
	scrollArea->setMinimumHeight(350);
	mainLayout->addWidget(scrollArea, 1);

	// Action buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(8);

	saveBtn_ = new QPushButton(QStringLiteral("\xe2\x9c\x93 Save Changes"));
	saveBtn_->setMinimumHeight(36);
	saveBtn_->setStyleSheet(
		"QPushButton { background-color: rgba(102,187,106,0.2); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.4); border-radius: 4px; "
		"font-weight: 700; font-size: 9pt; padding: 8px 16px; }"
		"QPushButton:hover { background-color: rgba(102,187,106,0.3); border-color: #66BB6A; }"
		"QPushButton:pressed { background-color: rgba(102,187,106,0.4); }"
	);
	connect(saveBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onSaveChanges);

	cancelBtn_ = new QPushButton(QStringLiteral("\xe2\x9c\x96 Cancel"));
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

void MachineEditorCompartment::loadMachine(const QString &machineName) {
	isNewMachine_ = false;
	editingMachineName_ = machineName;
	auto profile = ProfilesManager::instance().machineByName(machineName);
	profileEditor_->loadProfile(profile);
}

void MachineEditorCompartment::newMachine() {
	isNewMachine_ = true;
	editingMachineName_.clear();
	ProfilesManager::MachineProfile blank;
	blank.workspaceWidthMm = 400;
	blank.workspaceHeightMm = 400;
	profileEditor_->loadProfile(blank);
}

void MachineEditorCompartment::setPrefilledData(const QString &name, const QString &type, const QString &port) {
	isNewMachine_ = true;
	editingMachineName_.clear();

	ProfilesManager::MachineProfile prefilled;
	prefilled.name = name;
	prefilled.workspaceWidthMm = 400;
	prefilled.workspaceHeightMm = 400;

	QJsonObject ex;
	ex.insert(QStringLiteral("machineType"), type);

	if (!port.isEmpty()) {
		const bool isNetwork = port.contains('.') || port.contains(':');
		if (isNetwork) {
			ex.insert(QStringLiteral("connectionType"), QStringLiteral("wifi"));
			QString host = port;
			int portNum = 8080;
			const int colonIdx = port.lastIndexOf(':');
			if (colonIdx > 0) {
				host = port.left(colonIdx).trimmed();
				portNum = port.mid(colonIdx + 1).toInt();
				if (portNum <= 0) portNum = 8080;
			}
			ex.insert(QStringLiteral("wifiHost"), host);
			ex.insert(QStringLiteral("wifiPort"), portNum);
		} else {
			ex.insert(QStringLiteral("connectionType"), QStringLiteral("usb"));
			prefilled.serialPort = port;
		}
	}

	prefilled.extras = ex;
	profileEditor_->loadProfile(prefilled);
}

void MachineEditorCompartment::onSaveChanges() {
	auto profile = profileEditor_->collectProfile();

	if (profile.name.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Invalid Name"),
							 QStringLiteral("Machine name cannot be empty."));
		return;
	}

	if (isNewMachine_) {
		ProfilesManager::instance().addMachine(profile);
	} else {
		if (!editingMachineName_.isEmpty() && editingMachineName_ != profile.name) {
			ProfilesManager::instance().removeMachine(editingMachineName_);
		}
		ProfilesManager::instance().addMachine(profile);
	}

	emit machinesSaved(profile.name);
	hide();
}

void MachineEditorCompartment::onCancelChanges() {
	emit editCancelled();
	hide();
}
