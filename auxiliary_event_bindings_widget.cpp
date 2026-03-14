// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_event_bindings_widget.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

// ─── Dark theme styles ──────────────────────────────────────────────────────

static const char *kTableStyle =
	"QTableWidget { "
	"  color: rgba(200, 220, 200, 0.85); "
	"  background: rgba(0, 0, 0, 0.2); "
	"  border: 1px solid rgba(100, 200, 140, 0.15); "
	"  border-radius: 4px; "
	"  gridline-color: rgba(100, 200, 140, 0.1); "
	"  font-size: 10px; "
	"  selection-background-color: rgba(100, 200, 140, 0.2); "
	"  selection-color: #fff; "
	"} "
	"QHeaderView::section { "
	"  color: rgba(100, 200, 140, 0.6); "
	"  background: rgba(100, 200, 140, 0.08); "
	"  border: none; "
	"  border-bottom: 1px solid rgba(100, 200, 140, 0.15); "
	"  border-right: 1px solid rgba(100, 200, 140, 0.08); "
	"  padding: 3px 6px; "
	"  font-size: 9px; "
	"  font-weight: 700; "
	"  letter-spacing: 0.5px; "
	"} "
	"QTableWidget::item { "
	"  padding: 2px 4px; "
	"} "
	"QTableWidget::item:selected { "
	"  background: rgba(100, 200, 140, 0.2); "
	"}";

static const char *kBtnStyle =
	"QPushButton { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(100, 200, 140, 0.12); "
	"  border: 1px solid rgba(100, 200, 140, 0.25); "
	"  border-radius: 4px; "
	"  padding: 4px 8px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(100, 200, 140, 0.22); "
	"  border: 1px solid rgba(100, 200, 140, 0.4); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(100, 200, 140, 0.3); "
	"}";

// ─── Construction ───────────────────────────────────────────────────────────

AuxiliaryEventBindingsWidget::AuxiliaryEventBindingsWidget(laserapp::AuxiliaryManager *manager, QWidget *parent)
	: QWidget(parent)
	, manager_(manager)
{
	buildUi();
	connect(manager_, &laserapp::AuxiliaryManager::bindingsChanged,
			this, &AuxiliaryEventBindingsWidget::refreshTable);
	connect(manager_, &laserapp::AuxiliaryManager::devicesChanged,
			this, &AuxiliaryEventBindingsWidget::refreshTable);
}

void AuxiliaryEventBindingsWidget::buildUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(4, 4, 4, 4);
	mainLayout->setSpacing(4);

	// Table
	table_ = new QTableWidget(0, 4, this);
	table_->setStyleSheet(QLatin1String(kTableStyle));
	table_->setHorizontalHeaderLabels({
		QStringLiteral("Event"),
		QStringLiteral("Device"),
		QStringLiteral("Command"),
		QStringLiteral("On")
	});
	table_->horizontalHeader()->setStretchLastSection(false);
	table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
	table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
	table_->setSelectionBehavior(QAbstractItemView::SelectRows);
	table_->setSelectionMode(QAbstractItemView::SingleSelection);
	table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table_->verticalHeader()->setVisible(false);
	table_->setMinimumHeight(80);
	mainLayout->addWidget(table_, 1);

	// Buttons — 2x2 grid to fit within compartment width
	auto *btnGrid = new QGridLayout;
	btnGrid->setSpacing(3);
	addBtn_ = new QPushButton(QStringLiteral("Add"), this);
	addBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	addBtn_->setCursor(Qt::PointingHandCursor);
	editBtn_ = new QPushButton(QStringLiteral("Edit"), this);
	editBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	editBtn_->setCursor(Qt::PointingHandCursor);
	removeBtn_ = new QPushButton(QStringLiteral("Remove"), this);
	removeBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	removeBtn_->setCursor(Qt::PointingHandCursor);
	testBtn_ = new QPushButton(QStringLiteral("Test"), this);
	testBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	testBtn_->setCursor(Qt::PointingHandCursor);
	btnGrid->addWidget(addBtn_, 0, 0);
	btnGrid->addWidget(editBtn_, 0, 1);
	btnGrid->addWidget(removeBtn_, 1, 0);
	btnGrid->addWidget(testBtn_, 1, 1);
	mainLayout->addLayout(btnGrid);

	connect(addBtn_, &QPushButton::clicked, this, &AuxiliaryEventBindingsWidget::onAdd);
	connect(editBtn_, &QPushButton::clicked, this, &AuxiliaryEventBindingsWidget::onEdit);
	connect(removeBtn_, &QPushButton::clicked, this, &AuxiliaryEventBindingsWidget::onRemove);
	connect(testBtn_, &QPushButton::clicked, this, &AuxiliaryEventBindingsWidget::onTest);

	refreshTable();
}

void AuxiliaryEventBindingsWidget::refreshTable() {
	table_->setRowCount(0);
	const auto &bindings = manager_->bindings();
	table_->setRowCount(bindings.size());
	for (int i = 0; i < bindings.size(); ++i) {
		const auto &b = bindings[i];

		auto *eventItem = new QTableWidgetItem(laserapp::auxEventLabel(b.event));
		table_->setItem(i, 0, eventItem);

		QString devName = QStringLiteral("(none)");
		if (b.deviceIndex >= 0 && b.deviceIndex < manager_->deviceCount()) {
			devName = manager_->deviceAt(b.deviceIndex)->deviceName();
		}
		auto *devItem = new QTableWidgetItem(devName);
		table_->setItem(i, 1, devItem);

		auto *cmdItem = new QTableWidgetItem(b.command);
		table_->setItem(i, 2, cmdItem);

		auto *enabledItem = new QTableWidgetItem(b.enabled ? QStringLiteral("Yes") : QStringLiteral("No"));
		table_->setItem(i, 3, enabledItem);
	}
}

/// Shows a dialog for adding or editing an event binding.
/// Returns true if the user accepted the dialog.
static bool showBindingDialog(QWidget *parent, laserapp::AuxiliaryManager *manager,
							   laserapp::EventBinding &binding, bool isEdit) {
	QDialog dlg(parent);
	dlg.setWindowTitle(isEdit ? QStringLiteral("Edit Event Binding") : QStringLiteral("Add Event Binding"));
	dlg.setMinimumWidth(350);

	auto *layout = new QFormLayout(&dlg);

	// Event combo
	auto *eventCombo = new QComboBox(&dlg);
	for (int i = 0; i < static_cast<int>(laserapp::AuxEvent::Count); ++i) {
		eventCombo->addItem(laserapp::auxEventLabel(static_cast<laserapp::AuxEvent>(i)), i);
	}
	eventCombo->setCurrentIndex(static_cast<int>(binding.event));
	layout->addRow(QStringLiteral("Event:"), eventCombo);

	// Device combo
	auto *deviceCombo = new QComboBox(&dlg);
	for (int i = 0; i < manager->deviceCount(); ++i) {
		deviceCombo->addItem(manager->deviceAt(i)->deviceName(), i);
	}
	if (binding.deviceIndex >= 0 && binding.deviceIndex < manager->deviceCount()) {
		deviceCombo->setCurrentIndex(binding.deviceIndex);
	}
	layout->addRow(QStringLiteral("Device:"), deviceCombo);

	// Command text
	auto *cmdEdit = new QLineEdit(binding.command, &dlg);
	cmdEdit->setPlaceholderText(QStringLiteral("e.g., CONVEYOR START"));
	layout->addRow(QStringLiteral("Command:"), cmdEdit);

	// Enabled checkbox (via combo for consistency)
	auto *enabledCombo = new QComboBox(&dlg);
	enabledCombo->addItems({QStringLiteral("Yes"), QStringLiteral("No")});
	enabledCombo->setCurrentIndex(binding.enabled ? 0 : 1);
	layout->addRow(QStringLiteral("Enabled:"), enabledCombo);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	layout->addRow(buttons);

	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) return false;

	binding.event = static_cast<laserapp::AuxEvent>(eventCombo->currentData().toInt());
	binding.deviceIndex = deviceCombo->currentData().toInt();
	binding.command = cmdEdit->text().trimmed();
	binding.enabled = (enabledCombo->currentIndex() == 0);
	return true;
}

void AuxiliaryEventBindingsWidget::onAdd() {
	if (manager_->deviceCount() == 0) {
		QMessageBox::information(this, QStringLiteral("No Devices"),
			QStringLiteral("Add and connect a device before creating event bindings."));
		return;
	}
	laserapp::EventBinding b;
	if (showBindingDialog(this, manager_, b, false)) {
		manager_->addBinding(b);
	}
}

void AuxiliaryEventBindingsWidget::onEdit() {
	const int row = table_->currentRow();
	if (row < 0 || row >= manager_->bindingCount()) return;
	laserapp::EventBinding b = manager_->bindingAt(row);
	if (showBindingDialog(this, manager_, b, true)) {
		manager_->updateBinding(row, b);
	}
}

void AuxiliaryEventBindingsWidget::onRemove() {
	const int row = table_->currentRow();
	if (row < 0 || row >= manager_->bindingCount()) return;
	manager_->removeBinding(row);
}

void AuxiliaryEventBindingsWidget::onTest() {
	const int row = table_->currentRow();
	if (row < 0 || row >= manager_->bindingCount()) return;
	manager_->fireBinding(row);
}
