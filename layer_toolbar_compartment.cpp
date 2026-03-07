#include "layer_toolbar_compartment.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPalette>

LayerToolbarCompartment::LayerToolbarCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QString(), QColor(64, 180, 255), 860, 94);
	refreshThemeStyling();
}

void LayerToolbarCompartment::refreshThemeStyling() {
	const bool dark = palette().color(QPalette::Window).lightness() < 128;
	if (dark) {
		setStyleSheet(
			"QLabel#CompartmentHeader { color: rgba(207,227,255,0.9); font-size: 9px; "
			"  font-weight: 700; letter-spacing: 1.1px; } "
			"QWidget#ContentWidget { background: rgba(0,0,0,0.6); "
			"  border: 1px solid rgba(79,170,255,0.25); border-radius: 10px; } "
			"QLabel#FieldLabel { color: rgba(207,227,255,0.9); font-size: 9px; "
			"  font-weight: 600; letter-spacing: 0px; } "
			"QWidget#FieldBlock { background: rgba(0,0,0,0.2); border: 1px solid rgba(79,170,255,0.15); "
			"  border-radius: 7px; } "
			"QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { "
			"  background: rgba(0,0,0,0.4); border: 1px solid rgba(79,170,255,0.2); "
			"  border-radius: 5px; padding: 2px 6px; color: #cfe3ff; font-size: 10px; "
			"  min-height: 24px; max-height: 24px; } "
			"QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
			"  border-color: rgba(79,170,255,0.5); } "
			"QComboBox::drop-down { border: none; width: 16px; } "
			"QPushButton#AdvancedBtn { "
			"  background: rgba(79,170,255,0.15); color: rgba(207,227,255,0.9); "
			"  border: 1px solid rgba(79,170,255,0.3); border-radius: 5px; "
			"  font-size: 9px; font-weight: 600; padding: 4px 8px; min-height: 24px; }"
			"QPushButton#AdvancedBtn:hover { background: rgba(79,170,255,0.25); }"
			"QPushButton#AdvancedBtn:pressed { background: rgba(79,170,255,0.35); }");
		return;
	}

	setStyleSheet(
		"QLabel#CompartmentHeader { color: rgba(20,42,70,0.95); font-size: 9px; "
		"  font-weight: 700; letter-spacing: 1.1px; } "
		"QWidget#ContentWidget { background: rgba(255,255,255,0.94); "
		"  border: 1px solid rgba(36,120,185,0.28); border-radius: 10px; } "
		"QLabel#FieldLabel { color: rgba(24,48,77,0.9); font-size: 9px; "
		"  font-weight: 600; letter-spacing: 0px; } "
		"QWidget#FieldBlock { background: rgba(244,250,255,0.9); border: 1px solid rgba(36,120,185,0.18); "
		"  border-radius: 7px; } "
		"QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { "
		"  background: rgba(255,255,255,0.98); border: 1px solid rgba(36,120,185,0.2); "
		"  border-radius: 5px; padding: 2px 6px; color: #1a2f49; font-size: 10px; "
		"  min-height: 24px; max-height: 24px; } "
		"QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"  border-color: rgba(36,120,185,0.58); } "
		"QComboBox::drop-down { border: none; width: 16px; } "
		"QPushButton#AdvancedBtn { "
		"  background: rgba(36,120,185,0.12); color: rgba(24,48,77,0.92); "
		"  border: 1px solid rgba(36,120,185,0.35); border-radius: 5px; "
		"  font-size: 9px; font-weight: 600; padding: 4px 8px; min-height: 24px; }"
		"QPushButton#AdvancedBtn:hover { background: rgba(36,120,185,0.2); }"
		"QPushButton#AdvancedBtn:pressed { background: rgba(36,120,185,0.3); }");
}

void LayerToolbarCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(6);
	layout->setContentsMargins(8, 6, 8, 8);

	auto *titleRow = new QHBoxLayout();
	titleRow->setContentsMargins(0, 0, 0, 0);
	titleRow->setSpacing(6);

	auto *titleLabel = new QLabel("LAYER PROPERTIES", getContentWidget());
	titleLabel->setObjectName("CompartmentHeader");
	titleRow->addWidget(titleLabel);
	titleRow->addStretch(1);

	advancedBtn_ = new QPushButton("Advanced", getContentWidget());
	advancedBtn_->setObjectName("AdvancedBtn");
	advancedBtn_->setCursor(Qt::PointingHandCursor);
	advancedBtn_->setToolTip("Open advanced layer properties");
	titleRow->addWidget(advancedBtn_);

	layout->addLayout(titleRow);

	auto *fieldsRow = new QHBoxLayout();
	fieldsRow->setContentsMargins(0, 0, 0, 0);
	fieldsRow->setSpacing(8);

	auto addFieldBlock = [this, fieldsRow](const QString &labelText,
									   QWidget *field,
									   const QString &toolTip,
									   int stretch = 1) {
		auto *block = new QWidget(getContentWidget());
		block->setObjectName("FieldBlock");
		auto *blockLayout = new QVBoxLayout(block);
		blockLayout->setContentsMargins(6, 4, 6, 5);
		blockLayout->setSpacing(3);

		auto *label = new QLabel(labelText, block);
		label->setObjectName("FieldLabel");
		label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		if (!toolTip.isEmpty()) {
			label->setToolTip(toolTip);
			field->setToolTip(toolTip);
		}
		blockLayout->addWidget(label);
		blockLayout->addWidget(field);

		fieldsRow->addWidget(block, stretch);
	};

	nameEdit_ = new QLineEdit(getContentWidget());
	nameEdit_->setPlaceholderText("Enter layer name");

	typeCombo_ = new QComboBox(getContentWidget());
	typeCombo_->addItem("Cut", static_cast<int>(laserapp::LayerOperationType::Cut));
	typeCombo_->addItem("Engrave", static_cast<int>(laserapp::LayerOperationType::Engrave));
	typeCombo_->addItem("Tool", static_cast<int>(laserapp::LayerOperationType::Tool));
	typeCombo_->addItem("Label", static_cast<int>(laserapp::LayerOperationType::Label));

	modeCombo_ = new QComboBox(getContentWidget());
	modeCombo_->addItem("Fill", static_cast<int>(laserapp::EngraveMode::Fill));
	modeCombo_->addItem("Line", static_cast<int>(laserapp::EngraveMode::Line));

	speedSpin_ = new QDoubleSpinBox(getContentWidget());
	speedSpin_->setDecimals(2);
	speedSpin_->setRange(0.01, 2000.0);
	speedSpin_->setSuffix(" mm/s");
	speedSpin_->setKeyboardTracking(false);

	powerSpin_ = new QDoubleSpinBox(getContentWidget());
	powerSpin_->setDecimals(1);
	powerSpin_->setRange(0.0, 100.0);
	powerSpin_->setSuffix(" %");
	powerSpin_->setKeyboardTracking(false);

	passesSpin_ = new QSpinBox(getContentWidget());
	passesSpin_->setRange(1, 100);
	passesSpin_->setKeyboardTracking(false);

	addFieldBlock("Name", nameEdit_, "Layer name", 2);
	addFieldBlock("Type", typeCombo_, "Operation type");
	addFieldBlock("Mode", modeCombo_, "Fill mode");
	addFieldBlock("Speed", speedSpin_, "Cut/engrave speed");
	addFieldBlock("Power", powerSpin_, "Laser power percentage");
	addFieldBlock("Passes", passesSpin_, "Number of passes");

	layout->addLayout(fieldsRow);
	
	// Connect advanced button to emit signal
	connect(advancedBtn_, &QPushButton::clicked, this, &LayerToolbarCompartment::advancedClicked);
}
