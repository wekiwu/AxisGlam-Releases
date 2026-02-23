#include "pch.h"
#include "work_offset_compartment.h"
#include "laser_controller.h"

#include <QHeaderView>
#include <QHBoxLayout>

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

	headerLabel_ = new QLabel(QStringLiteral("G54-G59 Coordinate Systems"));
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
	for (int i = 1; i <= 6; ++i)
		activeCombo_->addItem(QStringLiteral("G5%1").arg(i + 3));
	activeCombo_->setCurrentIndex(WorkOffsetManager::instance().activeIndex() - 1);
	activeCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(100,200,255,0.25); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 10px; }"));

	connect(activeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &WorkOffsetCompartment::onActiveChanged);

	row->addWidget(label);
	row->addWidget(activeCombo_);
	row->addStretch();
	contentLayout()->addLayout(row);
}

void WorkOffsetCompartment::setupOffsetTable()
{
	offsetTable_ = new QTableWidget(6, 5);
	offsetTable_->setHorizontalHeaderLabels({
		QStringLiteral("WCS"),
		QStringLiteral("X"),
		QStringLiteral("Y"),
		QStringLiteral("Z"),
		QStringLiteral("Actions"),
	});

	offsetTable_->setSelectionMode(QAbstractItemView::NoSelection);
	offsetTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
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

	offsetTable_->setMaximumHeight(200);
	contentLayout()->addWidget(offsetTable_);
}

// ---------------------------------------------------------------------------
// Refresh
// ---------------------------------------------------------------------------

void WorkOffsetCompartment::refreshTable()
{
	auto &mgr = WorkOffsetManager::instance();
	const int active = mgr.activeIndex();

	const QString btnStyle = QStringLiteral(
		"QPushButton { background-color: rgba(100,200,255,0.12); "
		"color: rgba(200,200,210,0.8); border: 1px solid rgba(100,200,255,0.2); "
		"border-radius: 3px; padding: 1px 4px; font-size: 9px; } "
		"QPushButton:hover { background-color: rgba(100,200,255,0.25); }");

	for (int i = 0; i < 6; ++i) {
		const auto wo = mgr.offset(i + 1);
		const bool isActive = ((i + 1) == active);

		auto *wcsItem = new QTableWidgetItem(QStringLiteral("G5%1").arg(i + 4));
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
		offsetTable_->setCellWidget(i, 4, actionsWidget);
		offsetTable_->setRowHeight(i, 26);
	}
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
	if (!controller_ || !controller_->isConnected()) return;
	const auto st = controller_->status();
	WorkOffsetManager::instance().setFromCurrentPosition(
		offsetIndex, st.machineX, st.machineY, st.machineZ);
}

void WorkOffsetCompartment::onClearOffset(int offsetIndex)
{
	WorkOffsetManager::instance().clearOffset(offsetIndex);
}

void WorkOffsetCompartment::onSendToMachine(int offsetIndex)
{
	const QString gcode = WorkOffsetManager::instance().generateSetGcode(offsetIndex);
	emit sendGcodeRequested(gcode);
}

} // namespace laserapp
