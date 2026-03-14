// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tool_library_compartment.h"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QTextEdit>
#include <QDialog>
#include <QFileInfo>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

ToolLibraryCompartment::ToolLibraryCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("TOOL LIBRARY"), QColor(255, 165, 0), 440, 520);
	createContent();
	refreshToolTable();

	connect(&ToolLibrary::instance(), &ToolLibrary::libraryChanged,
	        this, &ToolLibraryCompartment::refreshToolTable);
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void ToolLibraryCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	headerLabel_ = new QLabel(QStringLiteral("Tools (0)"));
	headerLabel_->setStyleSheet(
		QStringLiteral("color: rgba(255,165,0,0.95); font-weight: 700; font-size: 11px;"));
	layout->addWidget(headerLabel_);

	searchEdit_ = new QLineEdit();
	searchEdit_->setPlaceholderText(QStringLiteral("Search tools..."));
	searchEdit_->setClearButtonEnabled(true);
	searchEdit_->setStyleSheet(
		QStringLiteral("QLineEdit { background-color: rgba(0,0,0,0.25); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,165,0,0.2); "
		               "border-radius: 4px; padding: 4px 8px; font-size: 10px; }"));
	searchEdit_->setToolTip(QStringLiteral("Filter tools by name or type"));
	connect(searchEdit_, &QLineEdit::textChanged,
	        this, &ToolLibraryCompartment::onSearchChanged);
	layout->addWidget(searchEdit_);

	setupToolTable();
	setupButtons();
}

void ToolLibraryCompartment::setupToolTable()
{
	toolTable_ = new QTableWidget(0, 5);
	toolTable_->setHorizontalHeaderLabels({
		QStringLiteral("T#"),
		QStringLiteral("Name"),
		QStringLiteral("Type"),
		QStringLiteral("Dia (mm)"),
		QStringLiteral("RPM"),
	});

	toolTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	toolTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	toolTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	toolTable_->verticalHeader()->setVisible(false);
	toolTable_->horizontalHeader()->setStretchLastSection(true);
	toolTable_->setColumnWidth(0, 35);
	toolTable_->setColumnWidth(1, 140);
	toolTable_->setColumnWidth(2, 80);
	toolTable_->setColumnWidth(3, 60);

	toolTable_->setStyleSheet(
		QStringLiteral("QTableWidget { background-color: rgba(0,0,0,0.25); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,165,0,0.18); "
		               "border-radius: 4px; font-size: 10px; } "
		               "QTableWidget::item:selected { background-color: rgba(255,165,0,0.3); } "
		               "QHeaderView::section { background-color: rgba(0,0,0,0.4); "
		               "color: rgba(255,165,0,0.7); font-size: 9px; font-weight: 600; "
		               "border: none; padding: 3px; }"));

	toolTable_->setMaximumHeight(280);
	connect(toolTable_, &QTableWidget::itemSelectionChanged,
	        this, &ToolLibraryCompartment::onTableSelectionChanged);
	connect(toolTable_, &QTableWidget::cellDoubleClicked,
	        this, [this](int, int) { onEditTool(); });

	contentLayout()->addWidget(toolTable_);
}

void ToolLibraryCompartment::setupButtons()
{
	const auto btnStyle = QStringLiteral(
		"QPushButton { background-color: rgba(255,165,0,0.15); "
		"color: rgba(200,200,210,0.9); border: 1px solid rgba(255,165,0,0.25); "
		"border-radius: 4px; padding: 4px 8px; font-size: 10px; } "
		"QPushButton:hover { background-color: rgba(255,165,0,0.3); } "
		"QPushButton:disabled { color: rgba(200,200,210,0.3); }");

	auto *row1 = new QHBoxLayout();
	addBtn_ = new QPushButton(QStringLiteral("Add"));
	editBtn_ = new QPushButton(QStringLiteral("Edit"));
	removeBtn_ = new QPushButton(QStringLiteral("Remove"));
	addBtn_->setStyleSheet(btnStyle);
	editBtn_->setStyleSheet(btnStyle);
	removeBtn_->setStyleSheet(btnStyle);
	addBtn_->setToolTip(QStringLiteral("Add a new tool to the library"));
	editBtn_->setToolTip(QStringLiteral("Edit selected tool parameters"));
	removeBtn_->setToolTip(QStringLiteral("Remove selected tool from library"));
	editBtn_->setEnabled(false);
	removeBtn_->setEnabled(false);

	connect(addBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onAddTool);
	connect(editBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onEditTool);
	connect(removeBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onRemoveTool);
	removeBtn_->setShortcut(QKeySequence::Delete);

	row1->addWidget(addBtn_);
	row1->addWidget(editBtn_);
	row1->addWidget(removeBtn_);
	contentLayout()->addLayout(row1);

	auto *row1b = new QHBoxLayout();
	duplicateBtn_ = new QPushButton(QStringLiteral("Duplicate"));
	duplicateBtn_->setStyleSheet(btnStyle);
	duplicateBtn_->setToolTip(QStringLiteral("Duplicate selected tool with new number"));
	duplicateBtn_->setEnabled(false);
	connect(duplicateBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onDuplicateTool);
	row1b->addWidget(duplicateBtn_);
	row1b->addStretch();
	contentLayout()->addLayout(row1b);

	auto *row2 = new QHBoxLayout();
	importBtn_ = new QPushButton(QStringLiteral("Import..."));
	exportBtn_ = new QPushButton(QStringLiteral("Export..."));
	importBtn_->setStyleSheet(btnStyle);
	exportBtn_->setStyleSheet(btnStyle);
	importBtn_->setToolTip(QStringLiteral("Import tool library from JSON file"));
	exportBtn_->setToolTip(QStringLiteral("Export tool library to JSON file"));

	connect(importBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onImportTools);
	connect(exportBtn_, &QPushButton::clicked, this, &ToolLibraryCompartment::onExportTools);

	row2->addWidget(importBtn_);
	row2->addWidget(exportBtn_);
	contentLayout()->addLayout(row2);

	chipLoadLabel_ = new QLabel(QStringLiteral("Chip Load: \u2014"));
	chipLoadLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,165,0,0.7); font-size: 9px; "
		               "padding: 2px 4px; background: rgba(0,0,0,0.15); "
		               "border: 1px solid rgba(255,165,0,0.1); border-radius: 3px; }"));
	contentLayout()->addWidget(chipLoadLabel_);
}

// ---------------------------------------------------------------------------
// Refresh table
// ---------------------------------------------------------------------------

void ToolLibraryCompartment::refreshToolTable()
{
	const auto &lib = ToolLibrary::instance();
	const auto tools = lib.allTools();

	headerLabel_->setText(QStringLiteral("Tools (%1)").arg(tools.size()));

	toolTable_->setSortingEnabled(false);

	QVector<ToolDefinition> filtered;
	for (const auto &t : tools) {
		if (searchFilter_.isEmpty() || t.name.contains(searchFilter_, Qt::CaseInsensitive)
		    || toolTypeDisplayName(t.type).contains(searchFilter_, Qt::CaseInsensitive))
			filtered.append(t);
	}

	toolTable_->setRowCount(filtered.size());
	for (int i = 0; i < filtered.size(); ++i) {
		const auto &t = filtered[i];
		toolTable_->setItem(i, 0, new QTableWidgetItem(QString::number(t.number)));
		toolTable_->setItem(i, 1, new QTableWidgetItem(t.name));
		toolTable_->setItem(i, 2, new QTableWidgetItem(toolTypeDisplayName(t.type)));
		toolTable_->setItem(i, 3, new QTableWidgetItem(QString::number(t.diameter, 'f', 2)));
		toolTable_->setItem(i, 4, new QTableWidgetItem(QString::number(t.spindleRpm, 'f', 0)));
		toolTable_->setRowHeight(i, 22);
	}

	toolTable_->setSortingEnabled(true);

	editBtn_->setEnabled(false);
	removeBtn_->setEnabled(false);
	selectedToolNumber_ = -1;
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void ToolLibraryCompartment::onTableSelectionChanged()
{
	const auto items = toolTable_->selectedItems();
	if (items.isEmpty()) {
		selectedToolNumber_ = -1;
		editBtn_->setEnabled(false);
		removeBtn_->setEnabled(false);
		if (duplicateBtn_) duplicateBtn_->setEnabled(false);
		return;
	}

	const int row = items.first()->row();
	selectedToolNumber_ = toolTable_->item(row, 0)->text().toInt();
	editBtn_->setEnabled(true);
	removeBtn_->setEnabled(true);
	emit toolSelected(selectedToolNumber_);
	if (duplicateBtn_) duplicateBtn_->setEnabled(true);
	updateChipLoad();
}

void ToolLibraryCompartment::onAddTool()
{
	showToolEditor(-1);
}

void ToolLibraryCompartment::onEditTool()
{
	if (selectedToolNumber_ < 0) return;
	showToolEditor(selectedToolNumber_);
}

void ToolLibraryCompartment::onRemoveTool()
{
	if (selectedToolNumber_ < 0) return;
	auto &lib = ToolLibrary::instance();
	const auto t = lib.tool(selectedToolNumber_);
	auto ans = QMessageBox::question(this,
		QStringLiteral("Remove Tool"),
		QStringLiteral("Remove T%1 \"%2\"?").arg(t.number).arg(t.name));
	if (ans == QMessageBox::Yes)
		lib.removeTool(selectedToolNumber_);
}

void ToolLibraryCompartment::onImportTools()
{
	const QString path = QFileDialog::getOpenFileName(this,
		QStringLiteral("Import Tool Library"),
		{}, QStringLiteral("JSON Files (*.json)"));
	if (path.isEmpty()) return;

	auto answer = QMessageBox::question(this, QStringLiteral("Import Tools"),
		QStringLiteral("This will replace all current tools. Continue?"),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;

	ToolLibrary::instance().load(path);
	refreshToolTable();
	if (chipLoadLabel_)
		chipLoadLabel_->setText(QStringLiteral("Imported %1 tools").arg(ToolLibrary::instance().allTools().size()));
}

void ToolLibraryCompartment::onExportTools()
{
	const QString path = QFileDialog::getSaveFileName(this,
		QStringLiteral("Export Tool Library"),
		QStringLiteral("tools.json"), QStringLiteral("JSON Files (*.json)"));
	if (path.isEmpty()) return;
	ToolLibrary::instance().save(path);
	if (chipLoadLabel_)
		chipLoadLabel_->setText(QStringLiteral("Exported to %1").arg(QFileInfo(path).fileName()));
}

// ---------------------------------------------------------------------------
// Tool editor dialog
// ---------------------------------------------------------------------------

void ToolLibraryCompartment::showToolEditor(int toolNumber)
{
	auto &lib = ToolLibrary::instance();
	ToolDefinition td;
	const bool isEdit = (toolNumber >= 0 && lib.hasTool(toolNumber));
	if (isEdit)
		td = lib.tool(toolNumber);
	else
		td.number = lib.nextAvailableNumber();

	QDialog dlg(this);
	dlg.setWindowTitle(isEdit ? QStringLiteral("Edit Tool") : QStringLiteral("Add Tool"));
	dlg.setMinimumWidth(360);
	dlg.setStyleSheet(QStringLiteral(
		"QDialog { background: #2b2b3d; color: #ddd; }"
		"QLabel { color: #ccc; }"
		"QLineEdit, QDoubleSpinBox, QSpinBox, QComboBox, QTextEdit { background: #363649; color: #ddd; "
		"border: 1px solid rgba(255,165,0,0.25); border-radius: 3px; padding: 3px; }"));

	auto *form = new QFormLayout(&dlg);

	auto *numSpin = new QSpinBox();
	numSpin->setRange(1, 999);
	numSpin->setValue(td.number);
	form->addRow(QStringLiteral("Tool Number:"), numSpin);

	auto *nameEdit = new QLineEdit(td.name);
	form->addRow(QStringLiteral("Name:"), nameEdit);

	auto *typeCombo = new QComboBox();
	const auto types = allToolTypes();
	for (const auto &pair : types)
		typeCombo->addItem(pair.second, static_cast<int>(pair.first));
	typeCombo->setCurrentIndex(static_cast<int>(td.type));
	form->addRow(QStringLiteral("Type:"), typeCombo);

	auto *diaSpin = new QDoubleSpinBox();
	diaSpin->setRange(0.01, 200.0);
	diaSpin->setDecimals(3);
	diaSpin->setSuffix(QStringLiteral(" mm"));
	diaSpin->setValue(td.diameter);
	form->addRow(QStringLiteral("Diameter:"), diaSpin);

	auto *lenSpin = new QDoubleSpinBox();
	lenSpin->setRange(0.1, 300.0);
	lenSpin->setDecimals(1);
	lenSpin->setSuffix(QStringLiteral(" mm"));
	lenSpin->setValue(td.length);
	form->addRow(QStringLiteral("Length:"), lenSpin);

	auto *flutesSpin = new QSpinBox();
	flutesSpin->setRange(0, 12);
	flutesSpin->setValue(td.flutes);
	form->addRow(QStringLiteral("Flutes:"), flutesSpin);

	auto *feedSpin = new QDoubleSpinBox();
	feedSpin->setRange(1, 100000);
	feedSpin->setDecimals(0);
	feedSpin->setSuffix(QStringLiteral(" mm/min"));
	feedSpin->setValue(td.feedRate);
	form->addRow(QStringLiteral("Feed Rate:"), feedSpin);

	auto *plungeSpin = new QDoubleSpinBox();
	plungeSpin->setRange(1, 50000);
	plungeSpin->setDecimals(0);
	plungeSpin->setSuffix(QStringLiteral(" mm/min"));
	plungeSpin->setValue(td.plungeRate);
	form->addRow(QStringLiteral("Plunge Rate:"), plungeSpin);

	auto *rpmSpin = new QDoubleSpinBox();
	rpmSpin->setRange(0, 100000);
	rpmSpin->setDecimals(0);
	rpmSpin->setSuffix(QStringLiteral(" RPM"));
	rpmSpin->setValue(td.spindleRpm);
	form->addRow(QStringLiteral("Spindle RPM:"), rpmSpin);

	auto *dppSpin = new QDoubleSpinBox();
	dppSpin->setRange(0.01, 50);
	dppSpin->setDecimals(2);
	dppSpin->setSuffix(QStringLiteral(" mm"));
	dppSpin->setValue(td.depthPerPass);
	form->addRow(QStringLiteral("Depth/Pass:"), dppSpin);

	auto *notesEdit = new QTextEdit();
	notesEdit->setPlainText(td.notes);
	notesEdit->setMaximumHeight(60);
	form->addRow(QStringLiteral("Notes:"), notesEdit);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(buttons);

	while (true) {
		if (dlg.exec() != QDialog::Accepted)
			return;
		if (nameEdit->text().trimmed().isEmpty()) {
			QMessageBox::warning(&dlg, QStringLiteral("Invalid Tool"),
				QStringLiteral("Tool name cannot be empty."));
			continue;
		}
		break;
	}

	td.number     = numSpin->value();
	td.name       = nameEdit->text();
	td.type       = static_cast<ToolType>(typeCombo->currentData().toInt());
	td.diameter   = diaSpin->value();
	td.length     = lenSpin->value();
	td.flutes     = flutesSpin->value();
	td.feedRate   = feedSpin->value();
	td.plungeRate = plungeSpin->value();
	td.spindleRpm = rpmSpin->value();
	td.depthPerPass = dppSpin->value();
	td.notes      = notesEdit->toPlainText();

	if (isEdit)
		lib.updateTool(td);
	else
		lib.addTool(td);
}

void ToolLibraryCompartment::onDuplicateTool()
{
	if (selectedToolNumber_ < 0) return;
	auto &lib = ToolLibrary::instance();
	if (!lib.hasTool(selectedToolNumber_)) return;

	auto td = lib.tool(selectedToolNumber_);
	td.number = lib.nextAvailableNumber();
	td.name = td.name + QStringLiteral(" (copy)");
	lib.addTool(td);
}

void ToolLibraryCompartment::onSearchChanged(const QString &text)
{
	searchFilter_ = text;
	refreshToolTable();
}

void ToolLibraryCompartment::updateChipLoad()
{
	if (!chipLoadLabel_) return;
	if (selectedToolNumber_ < 0) {
		chipLoadLabel_->setText(QStringLiteral("Chip Load: \u2014"));
		return;
	}
	auto &lib = ToolLibrary::instance();
	if (!lib.hasTool(selectedToolNumber_)) return;

	const auto t = lib.tool(selectedToolNumber_);
	if (t.flutes > 0 && t.spindleRpm > 0) {
		const double chipLoad = t.feedRate / (t.flutes * t.spindleRpm);
		chipLoadLabel_->setText(QStringLiteral("Chip Load: %1 mm/tooth | Feed: %2 mm/min | %3 fl \u00d7 %4 RPM")
			.arg(chipLoad, 0, 'f', 4)
			.arg(t.feedRate, 0, 'f', 0)
			.arg(t.flutes)
			.arg(t.spindleRpm, 0, 'f', 0));
	} else {
		chipLoadLabel_->setText(QStringLiteral("Chip Load: N/A (set flutes & RPM)"));
	}
}

} // namespace laserapp
