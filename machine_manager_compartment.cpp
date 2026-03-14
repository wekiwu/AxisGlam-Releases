// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "machine_manager_compartment.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>

MachineManagerCompartment::MachineManagerCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle("MACHINE", QColor(34, 197, 94), 240, 180);  // Green accent for "ready" feel
}

void MachineManagerCompartment::createContent() {
	auto *layout = contentLayout();
	
	// === Row 1: Connection Status ===
	statusLabel_ = new QLabel("Status: Not Connected", getContentWidget());
	statusLabel_->setStyleSheet(
		"QLabel { "
		"  color: rgba(239, 68, 68, 0.9); "
		"  font-size: 10px; "
		"  font-weight: 600; "
		"  background: transparent; "
		"  border: none; "
		"  padding: 2px; "
		"}");
	statusLabel_->setAlignment(Qt::AlignLeft);
	layout->addWidget(statusLabel_);
	
	layout->addSpacing(4);
	
	// === Row 2: Machine Selector ===
	auto *machineRow = new QHBoxLayout();
	machineRow->setContentsMargins(0, 0, 0, 0);
	machineRow->setSpacing(4);
	
	auto *machineLabel = new QLabel("Active:", getContentWidget());
	machineLabel->setFixedWidth(50);
	machineLabel->setStyleSheet(
		"QLabel { "
		"  color: rgba(200, 200, 200, 0.8); "
		"  font-size: 9px; "
		"  background: transparent; "
		"  border: none; "
		"}");
	machineRow->addWidget(machineLabel);
	
	machineCombo_ = new QComboBox(getContentWidget());
	machineCombo_->setPlaceholderText("Select machine...");
	machineCombo_->setStyleSheet(
		"QComboBox { "
		"  color: rgba(220, 220, 220, 0.95); "
		"  background: rgba(0, 0, 0, 0.4); "
		"  border: 1px solid rgba(34, 197, 94, 0.35); "
		"  border-radius: 4px; "
		"  padding: 4px 8px; "
		"  font-size: 10px; "
		"  font-weight: 600; "
		"} "
		"QComboBox:hover { "
		"  border: 1px solid rgba(34, 197, 94, 0.6); "
		"  background: rgba(0, 0, 0, 0.5); "
		"} "
		"QComboBox::drop-down { "
		"  border: none; "
		"  width: 20px; "
		"} "
		"QComboBox::down-arrow { "
		"  image: none; "
		"  border-left: 3px solid transparent; "
		"  border-right: 3px solid transparent; "
		"  border-top: 4px solid rgba(34, 197, 94, 0.8); "
		"  width: 0; "
		"  height: 0; "
		"  margin-right: 6px; "
		"}");
	machineCombo_->setMaximumHeight(28);
	machineCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	machineRow->addWidget(machineCombo_);
	
	layout->addLayout(machineRow);
	
	layout->addSpacing(6);
	
	// === Row 3: Manage Button ===
	manageButton_ = new QPushButton("Manage Machines…", getContentWidget());
	manageButton_->setStyleSheet(
		"QPushButton { "
		"  color: rgba(220, 220, 220, 0.9); "
		"  background: rgba(34, 197, 94, 0.15); "
		"  border: 1px solid rgba(34, 197, 94, 0.4); "
		"  border-radius: 5px; "
		"  padding: 6px 12px; "
		"  font-size: 10px; "
		"  font-weight: 600; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(34, 197, 94, 0.25); "
		"  border: 1px solid rgba(34, 197, 94, 0.6); "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(34, 197, 94, 0.35); "
		"}");
	manageButton_->setMaximumHeight(30);
	manageButton_->setCursor(Qt::PointingHandCursor);
	layout->addWidget(manageButton_);
	
	layout->addStretch();
	
	// === Connections ===
	connect(machineCombo_, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
		if (!updatingCombo_ && machineCombo_->currentIndex() >= 0) {
			emit machineSelectionChanged(machineCombo_->currentText());
		}
	});
	
	connect(manageButton_, &QPushButton::clicked, this, [this]() {
		emit manageButtonClicked();
	});
}

void MachineManagerCompartment::refreshMachineList(const QStringList &machines, const QString &activeMachine) {
	if (!machineCombo_) return;
	
	updatingCombo_ = true;
	machineCombo_->clear();
	
	if (machines.isEmpty()) {
		machineCombo_->addItem("(No machines configured)");
		machineCombo_->setEnabled(false);
	} else {
		machineCombo_->setEnabled(true);
		for (const QString &machine : machines) {
			machineCombo_->addItem(machine);
		}
		
		// Set active machine as selected
		const int activeIdx = machineCombo_->findText(activeMachine);
		if (activeIdx >= 0) {
			machineCombo_->setCurrentIndex(activeIdx);
		}
	}
	
	updatingCombo_ = false;
}

void MachineManagerCompartment::setConnectionStatus(const QString &status, bool connected) {
	if (!statusLabel_) return;
	
	statusLabel_->setText(QString("Status: %1").arg(status));
	
	// Update color based on connection state
	const QString color = connected 
		? "rgba(34, 197, 94, 0.95)"   // Green when connected
		: "rgba(239, 68, 68, 0.9)";    // Red when disconnected
	
	statusLabel_->setStyleSheet(
		QString("QLabel { "
		"  color: %1; "
		"  font-size: 10px; "
		"  font-weight: 600; "
		"  background: transparent; "
		"  border: none; "
		"  padding: 2px; "
		"}").arg(color));
}

QString MachineManagerCompartment::selectedMachine() const {
	if (!machineCombo_ || machineCombo_->currentIndex() < 0) return QString();
	return machineCombo_->currentText();
}

void MachineManagerCompartment::setManageButtonVisible(bool visible) {
	if (manageButton_) {
		manageButton_->setVisible(visible);
	}
}
