// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "work_offset_compartment.h"
#include "laser_controller.h"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QMessageBox>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

WorkOffsetCompartment::WorkOffsetCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("WORK OFFSETS"), QColor(100, 200, 255), 420, 380);
	createContent();
	refreshTable();

	connect(&WorkOffsetManager::instance(), &WorkOffsetManager::offsetChanged,
	        this, [this](int) { refreshTable(); });
	connect(&WorkOffsetManager::instance(), &WorkOffsetManager::activeIndexChanged,
	        this, [this](int idx) {
		activeCombo_->setCurrentIndex(idx - 1);
		refreshTable();
	});
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void WorkOffsetCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	headerLabel_ = new QLabel(QStringLiteral("G54-G59.3 Coordinate Systems"));
	headerLabel_->setStyleSheet(
		QStringLiteral("color: rgba(100,200,255,0.95); font-weight: 700; font-size: 11px;"));
	layout->addWidget(headerLabel_);

	setupActiveSelector();
	setupOffsetTable();
}

void WorkOffsetCompartment::setupActiveSelector()
{
	auto *row = new QHBoxLayout();
	auto *label = new QLabel(QStringLiteral("Active:"));
	label->setStyleSheet(QStringLiteral("color: rgba(200,200,210,0.8); font-size: 10px;"));

	activeCombo_ = new QComboBox();
	const QStringList wcsNames = {
		QStringLiteral("G54"), QStringLiteral("G55"), QStringLiteral("G56"),
		QStringLiteral("G57"), QStringLiteral("G58"), QStringLiteral("G59"),
		QStringLiteral("G59.1"), QStringLiteral("G59.2"), QStringLiteral("G59.3")
	};
	for (const auto &name : wcsNames)
		activeCombo_->addItem(name);
	activeCombo_->setCurrentIndex(qBound(0, WorkOffsetManager::instance().activeIndex() - 1, 8));
	activeCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(100,200,255,0.25); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 10px; }"));

	activeCombo_->setToolTip(QStringLiteral("Select the active work coordinate system"));
	connect(activeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &WorkOffsetCompartment::onActiveChanged);

	row->addWidget(label);
	row->addWidget(activeCombo_);
	row->addStretch();
	contentLayout()->addLayout(row);
}

void WorkOffsetCompartment::setupOffsetTable()
{
	offsetTable_ = new QTableWidget(9, 6);
	offsetTable_->setHorizontalHeaderLabels({
		QStringLiteral("WCS"),
		QStringLiteral("X"),
		QStringLiteral("Y"),
		QStringLiteral("Z"),
		QStringLiteral("Go"),
		QStringLiteral("Actions"),
	});
	offsetTable_->setColumnWidth(4, 35);

	offsetTable_->setSelectionMode(QAbstractItemView::NoSelection);
	offsetTable_->setEditTriggers(QAbstractItemView::DoubleClicked);
	offsetTable_->verticalHeader()->setVisible(false);
	offsetTable_->horizontalHeader()->setStretchLastSection(true);
	offsetTable_->setColumnWidth(0, 40);
	offsetTable_->setColumnWidth(1, 75);
	offsetTable_->setColumnWidth(2, 75);
	offsetTable_->setColumnWidth(3, 75);

	offsetTable_->setStyleSheet(
		QStringLiteral("QTableWidget { background-color: rgba(0,0,0,0.25); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(100,200,255,0.18); "
		               "border-radius: 4px; font-size: 10px; font-family: 'Consolas', monospace; } "
		               "QHeaderView::section { background-color: rgba(0,0,0,0.4); "
		               "color: rgba(100,200,255,0.7); font-size: 9px; font-weight: 600; "
		               "border: none; padding: 3px; }"));

	offsetTable_->setMaximumHeight(280);
	contentLayout()->addWidget(offsetTable_);

	connect(offsetTable_, &QTableWidget::cellChanged,
	        this, &WorkOffsetCompartment::onCellEdited);

	sendAllBtn_ = new QPushButton(QStringLiteral("Send All to Machine"));
	sendAllBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background-color: rgba(100,200,255,0.15); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(100,200,255,0.25); "
		               "border-radius: 4px; padding: 5px 10px; font-size: 10px; font-weight: 600; } "
		               "QPushButton:hover { background-color: rgba(100,200,255,0.25); }"));
	sendAllBtn_->setToolTip(QStringLiteral("Send all work coordinate offsets to the machine"));
	sendAllBtn_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
	connect(sendAllBtn_, &QPushButton::clicked, this, &WorkOffsetCompartment::onSendAll);
	contentLayout()->addWidget(sendAllBtn_);
}

// ---------------------------------------------------------------------------
// Refresh
// ---------------------------------------------------------------------------

void WorkOffsetCompartment::refreshTable()
{
	offsetTable_->blockSignals(true);

	// Remove old cell widgets to prevent leaks
	for (int r = 0; r < offsetTable_->rowCount(); ++r) {
		for (int c = 0; c < offsetTable_->columnCount(); ++c) {
			offsetTable_->removeCellWidget(r, c);
		}
	}
	offsetTable_->setRowCount(0);  // Clear all rows
	offsetTable_->setRowCount(9);  // Re-create 9 rows for G54-G59.3

	auto &mgr = WorkOffsetManager::instance();
	const int active = mgr.activeIndex();

	const QString btnStyle = QStringLiteral(
		"QPushButton { background-color: rgba(100,200,255,0.12); "
		"color: rgba(200,200,210,0.8); border: 1px solid rgba(100,200,255,0.2); "
		"border-radius: 3px; padding: 1px 4px; font-size: 9px; } "
		"QPushButton:hover { background-color: rgba(100,200,255,0.25); }");

	for (int i = 0; i < 9; ++i) {
		const auto wo = mgr.offset(i + 1);
		const bool isActive = ((i + 1) == active);

		static const char *wcsLabels[] = {"G54","G55","G56","G57","G58","G59","G59.1","G59.2","G59.3"};
		auto *wcsItem = new QTableWidgetItem(QString::fromLatin1(wcsLabels[i]));
		wcsItem->setFlags(wcsItem->flags() & ~Qt::ItemIsEditable);
		if (isActive)
			wcsItem->setForeground(QColor(100, 255, 100));
		offsetTable_->setItem(i, 0, wcsItem);

		offsetTable_->setItem(i, 1, new QTableWidgetItem(QString::number(wo.x, 'f', 3)));
		offsetTable_->setItem(i, 2, new QTableWidgetItem(QString::number(wo.y, 'f', 3)));
		offsetTable_->setItem(i, 3, new QTableWidgetItem(QString::number(wo.z, 'f', 3)));

		// Action buttons
		auto *actionsWidget = new QWidget();
		auto *actionsLayout = new QHBoxLayout(actionsWidget);
		actionsLayout->setContentsMargins(2, 0, 2, 0);
		actionsLayout->setSpacing(2);

		auto *setBtn = new QPushButton(QStringLiteral("Set"));
		setBtn->setStyleSheet(btnStyle);
		setBtn->setToolTip(QStringLiteral("Set from current position"));
		connect(setBtn, &QPushButton::clicked, this, [this, idx = i + 1]() {
			onSetFromCurrent(idx);
		});

		auto *clrBtn = new QPushButton(QStringLiteral("Clr"));
		clrBtn->setStyleSheet(btnStyle);
		clrBtn->setToolTip(QStringLiteral("Clear offset"));
		connect(clrBtn, &QPushButton::clicked, this, [this, idx = i + 1]() {
			onClearOffset(idx);
		});

		actionsLayout->addWidget(setBtn);
		actionsLayout->addWidget(clrBtn);

		// Go To button in separate column
		auto *goBtn = new QPushButton(QStringLiteral("Go"));
		goBtn->setStyleSheet(btnStyle);
		goBtn->setToolTip(QStringLiteral("Rapid to this offset position"));
		connect(goBtn, &QPushButton::clicked, this, [this, idx = i + 1]() {
			onGoToOffset(idx);
		});

		offsetTable_->setCellWidget(i, 4, goBtn);
		offsetTable_->setCellWidget(i, 5, actionsWidget);
		offsetTable_->setRowHeight(i, 26);
	}

	offsetTable_->blockSignals(false);
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void WorkOffsetCompartment::onActiveChanged(int comboIndex)
{
	const int index = comboIndex + 1;
	WorkOffsetManager::instance().setActiveIndex(index);
	emit workOffsetSelected(index);

	// Send to machine
	const QString gcode = WorkOffsetManager::instance().generateSelectGcode(index);
	emit sendGcodeRequested(gcode);
}

void WorkOffsetCompartment::onSetFromCurrent(int offsetIndex)
{
	if (!controller_ || !controller_->isConnected()) {
		QMessageBox::information(this, QStringLiteral("Not Connected"),
			QStringLiteral("Connect to a machine to read current position."));
		return;
	}
	const auto st = controller_->status();
	WorkOffsetManager::instance().setFromCurrentPosition(
		offsetIndex, st.machineX, st.machineY, st.machineZ);
}

void WorkOffsetCompartment::onClearOffset(int offsetIndex)
{
	auto answer = QMessageBox::question(this, QStringLiteral("Clear Offset"),
		QStringLiteral("Clear all axes of this offset to zero?"),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;
	WorkOffsetManager::instance().clearOffset(offsetIndex);
}

void WorkOffsetCompartment::onSendToMachine(int offsetIndex)
{
	const QString gcode = WorkOffsetManager::instance().generateSetGcode(offsetIndex);
	emit sendGcodeRequested(gcode);
}

void WorkOffsetCompartment::onGoToOffset(int offsetIndex)
{
	if (!controller_ || !controller_->isConnected()) {
		QMessageBox::information(this, QStringLiteral("Not Connected"),
			QStringLiteral("Connect to a machine to read current position."));
		return;
	}
	auto answer = QMessageBox::question(this, QStringLiteral("Rapid Move"),
		QStringLiteral("Rapid to offset position? Machine will move."),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;
	const auto wo = WorkOffsetManager::instance().offset(offsetIndex);
	// Raise Z to safe height first for safety
	emit sendGcodeRequested(QStringLiteral("G53 G0 Z0"));
	// Then rapid to XY at the offset position
	emit sendGcodeRequested(QStringLiteral("G0 X%1 Y%2")
		.arg(wo.x, 0, 'f', 3).arg(wo.y, 0, 'f', 3));
}

void WorkOffsetCompartment::onSendAll()
{
	auto answer = QMessageBox::question(this, QStringLiteral("Send All Offsets"),
		QStringLiteral("Send all 9 work coordinate offsets to the machine?"),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;
	for (int i = 1; i <= 9; ++i) {
		const QString gcode = WorkOffsetManager::instance().generateSetGcode(i);
		if (!gcode.isEmpty())
			emit sendGcodeRequested(gcode);
	}
}

void WorkOffsetCompartment::onCellEdited(int row, int column)
{
	if (column < 1 || column > 3) return; // Only X/Y/Z
	if (row < 0 || row >= 9) return;

	auto *item = offsetTable_->item(row, column);
	if (!item) return;

	bool ok = false;
	const double val = item->text().toDouble(&ok);
	if (!ok) {
		// Revert to previous value
		offsetTable_->blockSignals(true);
		item->setText(QStringLiteral("0.000"));
		offsetTable_->blockSignals(false);
		return;
	}

	auto &mgr = WorkOffsetManager::instance();
	auto wo = mgr.offset(row + 1);
	switch (column) {
	case 1: wo.x = val; break;
	case 2: wo.y = val; break;
	case 3: wo.z = val; break;
	}
	mgr.setOffset(row + 1, wo);
}

} // namespace laserapp
