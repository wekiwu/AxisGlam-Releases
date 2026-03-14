// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "advanced_layer_properties_compartment.h"
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QVBoxLayout>

AdvancedLayerPropertiesCompartment::AdvancedLayerPropertiesCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QString(), QColor(64, 180, 255), 290, 280);
	refreshThemeStyling();
}

void AdvancedLayerPropertiesCompartment::refreshThemeStyling() {
	const bool dark = palette().color(QPalette::Window).lightness() < 128;
	if (dark) {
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
			"  min-height: 22px; max-height: 22px; } "
			"QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
			"  border-color: rgba(79,170,255,0.5); } "
			"QComboBox::drop-down { border: none; width: 16px; } "
			"QCheckBox { color: rgba(255,255,255,0.75); font-size: 10px; spacing: 5px; } "
			"QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px; "
			"  border: 1px solid rgba(79,170,255,0.3); background: rgba(0,0,0,0.3); } "
			"QCheckBox::indicator:checked { background: rgba(79,170,255,0.45); "
			"  border-color: rgba(79,170,255,0.65); }");
		return;
	}

	setStyleSheet(
		"QLabel#CompartmentHeader { color: rgba(20,42,70,0.95); font-size: 9px; "
		"  font-weight: 700; letter-spacing: 1.1px; } "
		"QWidget#ContentWidget { background: rgba(255,255,255,0.94); "
		"  border: 1px solid rgba(36,120,185,0.28); border-radius: 10px; } "
		"QLabel#FieldLabel { color: rgba(24,48,77,0.9); font-size: 10px; "
		"  font-weight: 600; letter-spacing: 0px; } "
		"QLabel#SectionLabel { color: rgba(36,120,185,0.8); font-size: 9px; "
		"  font-weight: 600; letter-spacing: 0.5px; } "
		"QFrame#SectionDivider { border-top: 1px solid rgba(36,120,185,0.24); } "
		"QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { "
		"  background: rgba(255,255,255,0.98); border: 1px solid rgba(36,120,185,0.2); "
		"  border-radius: 5px; padding: 2px 6px; color: #1a2f49; font-size: 10px; "
		"  min-height: 22px; max-height: 22px; } "
		"QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"  border-color: rgba(36,120,185,0.58); } "
		"QComboBox::drop-down { border: none; width: 16px; } "
		"QCheckBox { color: rgba(24,48,77,0.9); font-size: 10px; spacing: 5px; } "
		"QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px; "
		"  border: 1px solid rgba(36,120,185,0.35); background: rgba(255,255,255,0.96); } "
		"QCheckBox::indicator:checked { background: rgba(36,120,185,0.25); "
		"  border-color: rgba(36,120,185,0.58); }");
}

void AdvancedLayerPropertiesCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(4);
	layout->setContentsMargins(6, 4, 6, 6);

	auto *titleRow = new QHBoxLayout();
	titleRow->setContentsMargins(0, 0, 0, 0);
	titleRow->setSpacing(4);

	auto *titleLabel = new QLabel("ADVANCED PROPERTIES", getContentWidget());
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

	addSectionHeader("WOBBLE");

	auto *wobbleGrid = makeSectionGrid();
	int wobbleRow = 0;

	wobbleCheck_ = new QCheckBox("Enable", getContentWidget());
	wobbleCheck_->setToolTip("Apply wobble oscillation to cut paths");
	addGridRow(wobbleGrid, wobbleRow, "Wobble", wobbleCheck_);

	wobblePatternCombo_ = new QComboBox(getContentWidget());
	wobblePatternCombo_->addItem("Circle", 0);
	wobblePatternCombo_->addItem("Sine", 1);
	wobblePatternCombo_->addItem("SawTooth", 2);
	wobblePatternCombo_->addItem("Square", 3);
	wobblePatternCombo_->addItem("Gear", 5);
	wobblePatternCombo_->addItem("Meander", 6);
	wobblePatternCombo_->addItem("Figure-8", 7);
	wobblePatternCombo_->addItem("Spiral", 9);
	wobblePatternCombo_->setEnabled(false);
	addGridRow(wobbleGrid, wobbleRow, "Pattern", wobblePatternCombo_, "Wobble pattern type");

	layout->addLayout(wobbleGrid);
	
	addSectionHeader("FILL");

	auto *fillGrid = makeSectionGrid();
	int fillRow = 0;

	fillStrategyCombo_ = new QComboBox(getContentWidget());
	fillStrategyCombo_->addItem("Default", -1);
	fillStrategyCombo_->addItem("Scanline", 0);
	fillStrategyCombo_->addItem("Cross-Hatch", 1);
	fillStrategyCombo_->addItem("Eulerian", 2);
	fillStrategyCombo_->addItem("Spiral", 3);
	fillStrategyCombo_->setToolTip("Fill pattern strategy for engrave-fill layers");
	addGridRow(fillGrid, fillRow, "Fill", fillStrategyCombo_, "Fill pattern strategy");

	penboxCombo_ = new QComboBox(getContentWidget());
	penboxCombo_->addItem("(None)", QString());
	penboxCombo_->setToolTip("Per-pass parameter modifier");
	addGridRow(fillGrid, fillRow, "Penbox", penboxCombo_, "Parameter modifier");

	layout->addLayout(fillGrid);
	
	addSectionHeader("FLAGS");

	auto *flagsGrid = makeSectionGrid();
	int flagsRow = 0;

	auto *flagsContainer = new QWidget(getContentWidget());
	auto *flagsLayout = new QHBoxLayout(flagsContainer);
	flagsLayout->setContentsMargins(0, 0, 0, 0);
	flagsLayout->setSpacing(12);

	visibleCheck_ = new QCheckBox("Visible", flagsContainer);
	visibleCheck_->setChecked(true);
	visibleCheck_->setToolTip("Toggle visibility");
	flagsLayout->addWidget(visibleCheck_);

	lockedCheck_ = new QCheckBox("Locked", flagsContainer);
	lockedCheck_->setToolTip("Toggle lock");
	flagsLayout->addWidget(lockedCheck_);
	flagsLayout->addStretch();

	addGridRow(flagsGrid, flagsRow, "Flags", flagsContainer, "Visibility and lock");

	layout->addLayout(flagsGrid);
}
