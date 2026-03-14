// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "layer_toolbar_compartment.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPalette>

LayerToolbarCompartment::LayerToolbarCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QString(), QColor(64, 180, 255), 280, 240);
	refreshThemeStyling();
}

void LayerToolbarCompartment::refreshThemeStyling() {
	// Clear stylesheet set by setCompartmentStyle on contentWidget to prevent cascade conflicts.
	if (QWidget *cw = getContentWidget()) cw->setStyleSheet(QString());

	const bool dark = palette().color(QPalette::Window).lightness() < 128;
	if (dark) {
		setStyleSheet(
			// Panel background: dark gradient with 2px blue top accent
			"QWidget#ContentWidget {"
			"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
			"    stop:0 rgba(15,20,34,0.98), stop:1 rgba(9,13,23,0.96));"
			"  border: 1px solid rgba(64,170,255,0.16);"
			"  border-top: 2px solid rgba(64,170,255,0.55);"
			"  border-radius: 10px; }"
			// Accent dot
			"QWidget#LayerIndicator {"
			"  background: rgba(64,170,255,0.80); border-radius: 2px; }"
			// "LAYER PROPERTIES" header label
			"QLabel#CompartmentHeader {"
			"  color: rgba(64,170,255,0.60);"
			"  font-size: 8px; font-weight: 800; letter-spacing: 2px;"
			"  background: transparent; border: none; }"
			// Name field in header row
			"QLineEdit#NameEdit {"
			"  background: rgba(255,255,255,0.05);"
			"  border: 1px solid rgba(64,170,255,0.18);"
			"  border-radius: 5px; padding: 0px 8px;"
			"  color: rgba(215,232,255,0.95);"
			"  font-size: 12px; font-weight: 500;"
			"  min-height: 24px; max-height: 24px; }"
			"QLineEdit#NameEdit:focus {"
			"  border-color: rgba(64,170,255,0.58);"
			"  background: rgba(64,170,255,0.07); }"
			// Horizontal divider
			"QWidget#Divider { background: rgba(64,170,255,0.10); }"
			// Parameter labels (TYPE, MODE, etc.)
			"QLabel#FieldLabel {"
			"  color: rgba(75,140,200,0.80);"
			"  font-size: 8px; font-weight: 700; letter-spacing: 1px;"
			"  background: transparent; border: none; padding: 0; }"
			// Dropdowns and spinners
			"QComboBox, QSpinBox, QDoubleSpinBox {"
			"  background: rgba(255,255,255,0.06);"
			"  border: 1px solid rgba(64,170,255,0.18);"
			"  border-radius: 5px; padding: 0px 5px;"
			"  color: rgba(200,220,255,0.90); font-size: 10px;"
			"  min-height: 22px; max-height: 22px; }"
			"QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover {"
			"  border-color: rgba(64,170,255,0.38);"
			"  background: rgba(255,255,255,0.09); }"
			"QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus {"
			"  border-color: rgba(64,170,255,0.58); }"
			"QComboBox::drop-down { border: none; width: 14px; }"
			// Hide spinner arrows for a cleaner inline look
			"QSpinBox::up-button, QSpinBox::down-button,"
			"QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {"
			"  width: 0; border: none; }"
			// Advanced ghost button
			"QPushButton#AdvancedBtn {"
			"  background: transparent;"
			"  color: rgba(85,148,210,0.85);"
			"  border: 1px solid rgba(64,170,255,0.22);"
			"  border-radius: 5px;"
			"  font-size: 9px; font-weight: 600;"
			"  padding: 0px 10px; min-height: 22px; }"
			"QPushButton#AdvancedBtn:hover {"
			"  background: rgba(64,170,255,0.12);"
			"  border-color: rgba(64,170,255,0.52);"
			"  color: rgba(155,205,255,1.0); }"
			"QPushButton#AdvancedBtn:pressed {"
			"  background: rgba(64,170,255,0.22); }"
			// Close (×) button
			"QPushButton#CloseBtn {"
			"  background: transparent;"
			"  color: rgba(140,160,195,0.40);"
			"  border: none; font-size: 15px; font-weight: 300; padding: 0 2px; }"
			"QPushButton#CloseBtn:hover {"
			"  color: rgba(255,80,60,1.0);"
			"  background: rgba(255,50,35,0.14); border-radius: 4px; }"
			"QPushButton#CloseBtn:pressed {"
			"  background: rgba(255,50,35,0.28); border-radius: 4px; }");
		return;
	}

	// Light theme
	setStyleSheet(
		"QWidget#ContentWidget {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
		"    stop:0 rgba(248,252,255,0.99), stop:1 rgba(236,245,255,0.98));"
		"  border: 1px solid rgba(36,120,185,0.20);"
		"  border-top: 2px solid rgba(36,120,185,0.55);"
		"  border-radius: 10px; }"
		"QWidget#LayerIndicator {"
		"  background: rgba(36,120,185,0.75); border-radius: 2px; }"
		"QLabel#CompartmentHeader {"
		"  color: rgba(36,120,185,0.68);"
		"  font-size: 8px; font-weight: 800; letter-spacing: 2px;"
		"  background: transparent; border: none; }"
		"QLineEdit#NameEdit {"
		"  background: rgba(255,255,255,0.96);"
		"  border: 1px solid rgba(36,120,185,0.22);"
		"  border-radius: 5px; padding: 0px 8px;"
		"  color: rgba(15,38,68,0.95);"
		"  font-size: 12px; font-weight: 500;"
		"  min-height: 24px; max-height: 24px; }"
		"QLineEdit#NameEdit:focus {"
		"  border-color: rgba(36,120,185,0.62);"
		"  background: rgba(36,120,185,0.04); }"
		"QWidget#Divider { background: rgba(36,120,185,0.12); }"
		"QLabel#FieldLabel {"
		"  color: rgba(30,95,158,0.78);"
		"  font-size: 8px; font-weight: 700; letter-spacing: 1px;"
		"  background: transparent; border: none; padding: 0; }"
		"QComboBox, QSpinBox, QDoubleSpinBox {"
		"  background: rgba(255,255,255,0.97);"
		"  border: 1px solid rgba(36,120,185,0.20);"
		"  border-radius: 5px; padding: 0px 5px;"
		"  color: rgba(15,38,68,0.90); font-size: 10px;"
		"  min-height: 22px; max-height: 22px; }"
		"QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover {"
		"  border-color: rgba(36,120,185,0.42); }"
		"QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus {"
		"  border-color: rgba(36,120,185,0.60); }"
		"QComboBox::drop-down { border: none; width: 14px; }"
		"QSpinBox::up-button, QSpinBox::down-button,"
		"QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {"
		"  width: 0; border: none; }"
		"QPushButton#AdvancedBtn {"
		"  background: transparent;"
		"  color: rgba(30,95,158,0.85);"
		"  border: 1px solid rgba(36,120,185,0.28);"
		"  border-radius: 5px;"
		"  font-size: 9px; font-weight: 600;"
		"  padding: 0px 10px; min-height: 22px; }"
		"QPushButton#AdvancedBtn:hover {"
		"  background: rgba(36,120,185,0.10);"
		"  border-color: rgba(36,120,185,0.58);"
		"  color: rgba(20,70,135,1.0); }"
		"QPushButton#AdvancedBtn:pressed {"
		"  background: rgba(36,120,185,0.20); }"
		"QPushButton#CloseBtn {"
		"  background: transparent;"
		"  color: rgba(100,130,165,0.42);"
		"  border: none; font-size: 15px; font-weight: 300; padding: 0 2px; }"
		"QPushButton#CloseBtn:hover {"
		"  color: rgba(200,35,18,1.0);"
		"  background: rgba(200,35,18,0.10); border-radius: 4px; }"
		"QPushButton#CloseBtn:pressed {"
		"  background: rgba(200,35,18,0.22); border-radius: 4px; }");
}

void LayerToolbarCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(0);
	layout->setContentsMargins(10, 8, 10, 9);

	// Helper: creates an 8px uppercase field label
	auto makeLbl = [this](const QString &text) -> QLabel * {
		auto *l = new QLabel(text, getContentWidget());
		l->setObjectName("FieldLabel");
		return l;
	};

	// Helper: adds a label+field column to a row layout
	auto makeParam = [&](QHBoxLayout *row, const QString &lbl, QWidget *field, int stretch = 1) {
		auto *col = new QVBoxLayout();
		col->setContentsMargins(0, 0, 0, 0);
		col->setSpacing(2);
		col->addWidget(makeLbl(lbl));
		col->addWidget(field);
		row->addLayout(col, stretch);
	};

	// ── Header: dot · LAYER PROPERTIES · × ──────────────────────────────────
	auto *headerRow = new QHBoxLayout();
	headerRow->setContentsMargins(0, 0, 0, 0);
	headerRow->setSpacing(6);

	auto *indicator = new QWidget(getContentWidget());
	indicator->setObjectName("LayerIndicator");
	indicator->setFixedSize(3, 12);
	headerRow->addWidget(indicator, 0, Qt::AlignVCenter);

	auto *titleLabel = new QLabel("LAYER PROPERTIES", getContentWidget());
	titleLabel->setObjectName("CompartmentHeader");
	headerRow->addWidget(titleLabel, 0, Qt::AlignVCenter);
	headerRow->addStretch(1);

	closeBtn_ = new QPushButton("\xC3\x97", getContentWidget());  // UTF-8 ×
	closeBtn_->setObjectName("CloseBtn");
	closeBtn_->setCursor(Qt::PointingHandCursor);
	closeBtn_->setFocusPolicy(Qt::NoFocus);
	closeBtn_->setToolTip("Close");
	closeBtn_->setFixedSize(20, 20);
	headerRow->addWidget(closeBtn_, 0, Qt::AlignVCenter);

	layout->addLayout(headerRow);

	// ── Divider ──────────────────────────────────────────────────────────────
	layout->addSpacing(4);
	auto *divider = new QWidget(getContentWidget());
	divider->setObjectName("Divider");
	divider->setFixedHeight(1);
	layout->addWidget(divider);
	layout->addSpacing(6);

	// ── Name (full width) ────────────────────────────────────────────────────
	layout->addWidget(makeLbl("NAME"));
	layout->addSpacing(2);
	nameEdit_ = new QLineEdit(getContentWidget());
	nameEdit_->setObjectName("NameEdit");
	nameEdit_->setPlaceholderText("Layer name");
	layout->addWidget(nameEdit_);

	// ── TYPE / MODE ──────────────────────────────────────────────────────────
	layout->addSpacing(6);
	auto *row1 = new QHBoxLayout();
	row1->setContentsMargins(0, 0, 0, 0);
	row1->setSpacing(8);

	typeCombo_ = new QComboBox(getContentWidget());
	typeCombo_->addItem("Cut",     static_cast<int>(laserapp::LayerOperationType::Cut));
	typeCombo_->addItem("Engrave", static_cast<int>(laserapp::LayerOperationType::Engrave));
	typeCombo_->addItem("Score",   static_cast<int>(laserapp::LayerOperationType::Engrave));
	typeCombo_->addItem("Tool",    static_cast<int>(laserapp::LayerOperationType::Tool));
	typeCombo_->addItem("Label",   static_cast<int>(laserapp::LayerOperationType::Label));

	modeCombo_ = new QComboBox(getContentWidget());
	modeCombo_->addItem("Fill", static_cast<int>(laserapp::EngraveMode::Fill));
	modeCombo_->addItem("Line", static_cast<int>(laserapp::EngraveMode::Line));

	makeParam(row1, "TYPE", typeCombo_);
	makeParam(row1, "MODE", modeCombo_);
	layout->addLayout(row1);

	// ── SPEED / POWER ────────────────────────────────────────────────────────
	layout->addSpacing(6);
	auto *row2 = new QHBoxLayout();
	row2->setContentsMargins(0, 0, 0, 0);
	row2->setSpacing(8);

	speedSpin_ = new QDoubleSpinBox(getContentWidget());
	speedSpin_->setDecimals(2);
	speedSpin_->setRange(0.01, 2000.0);
	speedSpin_->setSuffix(" mm/s");
	speedSpin_->setKeyboardTracking(false);
	speedSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);

	powerSpin_ = new QDoubleSpinBox(getContentWidget());
	powerSpin_->setDecimals(1);
	powerSpin_->setRange(0.0, 100.0);
	powerSpin_->setSuffix(" %");
	powerSpin_->setKeyboardTracking(false);
	powerSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);

	makeParam(row2, "SPEED", speedSpin_);
	makeParam(row2, "POWER", powerSpin_);
	layout->addLayout(row2);

	// ── PASSES / Advanced ────────────────────────────────────────────────────
	layout->addSpacing(6);
	auto *row3 = new QHBoxLayout();
	row3->setContentsMargins(0, 0, 0, 0);
	row3->setSpacing(8);

	passesSpin_ = new QSpinBox(getContentWidget());
	passesSpin_->setRange(1, 100);
	passesSpin_->setKeyboardTracking(false);
	passesSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	makeParam(row3, "PASSES", passesSpin_);

	// Advanced button aligned to field baseline (blank label above)
	auto *advCol = new QVBoxLayout();
	advCol->setContentsMargins(0, 0, 0, 0);
	advCol->setSpacing(2);
	advCol->addWidget(makeLbl(""));  // blank spacer to align with field labels
	advancedBtn_ = new QPushButton("Advanced \xe2\x80\xba", getContentWidget());  // "Advanced ›"
	advancedBtn_->setObjectName("AdvancedBtn");
	advancedBtn_->setCursor(Qt::PointingHandCursor);
	advancedBtn_->setFocusPolicy(Qt::NoFocus);
	advancedBtn_->setToolTip("Open advanced layer properties");
	advCol->addWidget(advancedBtn_);
	row3->addLayout(advCol, 1);

	layout->addLayout(row3);

	connect(advancedBtn_, &QPushButton::clicked, this, &LayerToolbarCompartment::advancedClicked);
	connect(closeBtn_,    &QPushButton::clicked, this, &LayerToolbarCompartment::closeRequested);
}
