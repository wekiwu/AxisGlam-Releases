#include "layer_toolbar_compartment.h"
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

LayerToolbarCompartment::LayerToolbarCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QString(), QColor(64, 180, 255), 290, 280);
	// Apply modern styling to input fields
	setStyleSheet(
		"QLabel#CompartmentHeader { color: rgba(207,227,255,0.9); font-size: 9px; "
		"  font-weight: 700; letter-spacing: 1.1px; } "
		"QWidget#ContentWidget { background: rgba(0,0,0,0.6); "
		"  border: 1px solid rgba(79,170,255,0.25); border-radius: 10px; } "
		"QLabel#FieldLabel { color: rgba(207,227,255,0.9); font-size: 10px; "
		"  font-weight: 600; letter-spacing: 0px; } "
		"QLabel#SectionLabel { color: rgba(79,170,255,0.7); font-size: 9px; "
		"  font-weight: 600; letter-spacing: 0.5px; } "
		"QFrame#SectionDivider { border-top: 1px solid rgba(79,170,255,0.25); } "
		"QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { "
		"  background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.2); "
	"  border-radius: 5px; padding: 2px 6px; color: #cfe3ff; font-size: 10px; "
	"  min-height: 22px; max-height: 22px; "
		"} "
		"QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"  border-color: rgba(79,170,255,0.5); } "
		"QComboBox::drop-down { border: none; width: 16px; } "
		"QCheckBox { color: rgba(255,255,255,0.75); font-size: 10px; spacing: 5px; } "
		"QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px; "
		"  border: 1px solid rgba(79,170,255,0.3); background: rgba(0,0,0,0.3); } "
		"QCheckBox::indicator:checked { background: rgba(79,170,255,0.45); "
		"  border-color: rgba(79,170,255,0.65); }"
		"QPushButton#AdvancedBtn { "
		"  background: rgba(79,170,255,0.15); color: rgba(207,227,255,0.9); "
		"  border: 1px solid rgba(79,170,255,0.3); border-radius: 5px; "
		"  font-size: 9px; font-weight: 600; padding: 4px 8px; min-height: 24px; }"
		"QPushButton#AdvancedBtn:hover { background: rgba(79,170,255,0.25); }"
		"QPushButton#AdvancedBtn:pressed { background: rgba(79,170,255,0.35); }"
	);
}

void LayerToolbarCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(4);
	layout->setContentsMargins(6, 4, 6, 6);

	auto *titleRow = new QHBoxLayout();
	titleRow->setContentsMargins(0, 0, 0, 0);
	titleRow->setSpacing(4);

	auto *titleLabel = new QLabel("LAYER PROPERTIES", getContentWidget());
	titleLabel->setObjectName("CompartmentHeader");
	titleRow->addWidget(titleLabel);
	titleRow->addStretch(1);

	layout->addLayout(titleRow);

	auto addSectionHeader = [this, layout](const QString &title) {
		auto *row = new QHBoxLayout();
		row->setContentsMargins(0, 2, 0, 1);
		row->setSpacing(4);

		auto *label = new QLabel(title, getContentWidget());
		label->setObjectName("SectionLabel");
		row->addWidget(label);

		auto *divider = new QFrame(getContentWidget());
		divider->setObjectName("SectionDivider");
		divider->setFrameShape(QFrame::HLine);
		divider->setFrameShadow(QFrame::Plain);
		divider->setFixedHeight(1);
		row->addWidget(divider, 1);

		layout->addLayout(row);
	};

	auto makeFieldLabel = [this](const QString &text) {
		auto *label = new QLabel(text, getContentWidget());
		label->setObjectName("FieldLabel");
		label->setMinimumWidth(65);
		label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		return label;
	};

	auto makeSectionGrid = []() {
		auto *grid = new QGridLayout();
		grid->setContentsMargins(0, 2, 0, 4);
		grid->setHorizontalSpacing(6);
		grid->setVerticalSpacing(3);
		grid->setColumnStretch(1, 1);
		return grid;
	};

	auto addGridRow = [this, &makeFieldLabel](QGridLayout *grid,
									int &row,
									const QString &labelText,
									QWidget *field,
									const QString &toolTip = QString()) {
		auto *label = makeFieldLabel(labelText);
		if (!toolTip.isEmpty()) {
			label->setToolTip(toolTip);
		}
		grid->addWidget(label, row, 0, Qt::AlignRight);
		grid->addWidget(field, row, 1);
		row += 1;
	};

	addSectionHeader("BASIC");

	auto *basicGrid = makeSectionGrid();
	int basicRow = 0;

	nameEdit_ = new QLineEdit(getContentWidget());
	nameEdit_->setPlaceholderText("Enter layer name");
	addGridRow(basicGrid, basicRow, "Name", nameEdit_, "Layer name");

	typeCombo_ = new QComboBox(getContentWidget());
	typeCombo_->addItem("Cut", static_cast<int>(laserapp::LayerOperationType::Cut));
	typeCombo_->addItem("Engrave", static_cast<int>(laserapp::LayerOperationType::Engrave));
	typeCombo_->addItem("Tool", static_cast<int>(laserapp::LayerOperationType::Tool));
	typeCombo_->addItem("Label", static_cast<int>(laserapp::LayerOperationType::Label));
	addGridRow(basicGrid, basicRow, "Type", typeCombo_, "Operation type");

	modeCombo_ = new QComboBox(getContentWidget());
	modeCombo_->addItem("Fill", static_cast<int>(laserapp::EngraveMode::Fill));
	modeCombo_->addItem("Line", static_cast<int>(laserapp::EngraveMode::Line));
	addGridRow(basicGrid, basicRow, "Mode", modeCombo_, "Fill mode");

	speedSpin_ = new QDoubleSpinBox(getContentWidget());
	speedSpin_->setDecimals(2);
	speedSpin_->setRange(0.01, 2000.0);
	speedSpin_->setSuffix(" mm/s");
	speedSpin_->setKeyboardTracking(false);
	addGridRow(basicGrid, basicRow, "Speed", speedSpin_, "Cut/engrave speed");

	powerSpin_ = new QDoubleSpinBox(getContentWidget());
	powerSpin_->setDecimals(1);
	powerSpin_->setRange(0.0, 100.0);
	powerSpin_->setSuffix(" %");
	powerSpin_->setKeyboardTracking(false);
	addGridRow(basicGrid, basicRow, "Power", powerSpin_, "Laser power percentage");

	passesSpin_ = new QSpinBox(getContentWidget());
	passesSpin_->setRange(1, 100);
	passesSpin_->setKeyboardTracking(false);
	addGridRow(basicGrid, basicRow, "Passes", passesSpin_, "Number of passes");

	layout->addLayout(basicGrid);

	// Advanced toggle button
	advancedBtn_ = new QPushButton("⚙ Advanced", getContentWidget());
	advancedBtn_->setObjectName("AdvancedBtn");
	advancedBtn_->setCursor(Qt::PointingHandCursor);
	advancedBtn_->setToolTip("Open advanced layer properties");
	layout->addWidget(advancedBtn_);
	
	// Connect advanced button to emit signal
	connect(advancedBtn_, &QPushButton::clicked, this, &LayerToolbarCompartment::advancedClicked);
}
