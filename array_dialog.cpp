// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "array_dialog.h"
#include "svg_structured.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QRadioButton>
#include <QGroupBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QLabel>
#include <QPushButton>

ArrayDialog::ArrayDialog(const QRectF &selectionBounds,
						 const laserapp::SvgLayer &baseLayer,
						 QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("Create Array"));

	auto *outer = new QVBoxLayout(this);
	outer->setSpacing(12);

	// ── Mode radio buttons + side-by-side panels ──
	auto *topRow = new QHBoxLayout();
	topRow->setSpacing(16);

	// ── LEFT: Linear Grid ──
	auto *leftCol = new QVBoxLayout();
	linearRadio_ = new QRadioButton(QStringLiteral("Linear Grid"), this);
	linearRadio_->setChecked(true);
	leftCol->addWidget(linearRadio_);

	linearPanel_ = new QWidget(this);
	auto *linearForm = new QFormLayout(linearPanel_);
	linearForm->setContentsMargins(0, 4, 0, 0);
	linearForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	cols_ = new QSpinBox(this);
	cols_->setRange(1, 50);
	cols_->setValue(5);
	linearForm->addRow(QStringLiteral("Columns:"), cols_);

	rows_ = new QSpinBox(this);
	rows_->setRange(1, 50);
	rows_->setValue(5);
	linearForm->addRow(QStringLiteral("Rows:"), rows_);

	gapX_ = new QDoubleSpinBox(this);
	gapX_->setDecimals(3);
	gapX_->setRange(0.0, 100000.0);
	gapX_->setSuffix(QStringLiteral(" mm"));
	gapX_->setValue(5.0);
	linearForm->addRow(QStringLiteral("Gap X:"), gapX_);

	gapY_ = new QDoubleSpinBox(this);
	gapY_->setDecimals(3);
	gapY_->setRange(0.0, 100000.0);
	gapY_->setSuffix(QStringLiteral(" mm"));
	gapY_->setValue(5.0);
	linearForm->addRow(QStringLiteral("Gap Y:"), gapY_);

	brickOffset_ = new QDoubleSpinBox(this);
	brickOffset_->setDecimals(3);
	brickOffset_->setRange(-100000.0, 100000.0);
	brickOffset_->setSuffix(QStringLiteral(" mm"));
	brickOffset_->setValue(0.0);
	brickOffset_->setToolTip(QStringLiteral("Extra X offset applied to every other row (brick pattern)."));
	linearForm->addRow(QStringLiteral("Brick offset:"), brickOffset_);

	brickEveryOther_ = new QCheckBox(QStringLiteral("Odd rows only"), this);
	brickEveryOther_->setChecked(true);
	brickEveryOther_->setToolTip(QStringLiteral("When checked, the row offset applies to rows 1,3,5,... (brick pattern)."));
	linearForm->addRow(QString(), brickEveryOther_);

	leftCol->addWidget(linearPanel_);
	leftCol->addStretch(1);

	// ── Vertical separator ──
	auto *sep = new QFrame(this);
	sep->setFrameShape(QFrame::VLine);
	sep->setFrameShadow(QFrame::Sunken);

	// ── RIGHT: Circular Array ──
	auto *rightCol = new QVBoxLayout();
	circularRadio_ = new QRadioButton(QStringLiteral("Circular Array"), this);
	rightCol->addWidget(circularRadio_);

	circularPanel_ = new QWidget(this);
	auto *circForm = new QFormLayout(circularPanel_);
	circForm->setContentsMargins(0, 4, 0, 0);
	circForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	circCount_ = new QSpinBox(this);
	circCount_->setRange(2, 100);
	circCount_->setValue(8);
	circCount_->setToolTip(QStringLiteral("Number of copies including original"));
	circForm->addRow(QStringLiteral("Count:"), circCount_);

	circAngle_ = new QDoubleSpinBox(this);
	circAngle_->setDecimals(1);
	circAngle_->setRange(-720.0, 720.0);
	circAngle_->setSuffix(QStringLiteral("\u00B0"));
	circAngle_->setValue(360.0);
	circAngle_->setToolTip(QStringLiteral("Total angle to sweep (360\u00B0 for full circle)"));
	circForm->addRow(QStringLiteral("Angle:"), circAngle_);

	circRadius_ = new QDoubleSpinBox(this);
	circRadius_->setDecimals(3);
	circRadius_->setRange(0.0, 10000.0);
	circRadius_->setSuffix(QStringLiteral(" mm"));
	circRadius_->setValue(50.0);
	circRadius_->setToolTip(QStringLiteral("Radius from selection center"));
	circForm->addRow(QStringLiteral("Radius:"), circRadius_);

	circGap_ = new QDoubleSpinBox(this);
	circGap_->setDecimals(3);
	circGap_->setRange(0.0, 10000.0);
	circGap_->setSuffix(QStringLiteral(" mm"));
	circGap_->setValue(0.0);
	circGap_->setToolTip(QStringLiteral("Desired gap between adjacent copies along the ring"));
	circForm->addRow(QStringLiteral("Gap:"), circGap_);

	circRotate_ = new QCheckBox(QStringLiteral("Rotate around center"), this);
	circRotate_->setChecked(false);
	circRotate_->setToolTip(QStringLiteral("If checked, shapes rotate as they orbit"));
	circForm->addRow(circRotate_);

	circOffsetRadius_ = new QDoubleSpinBox(this);
	circOffsetRadius_->setDecimals(3);
	circOffsetRadius_->setRange(-100000.0, 100000.0);
	circOffsetRadius_->setSuffix(QStringLiteral(" mm"));
	circOffsetRadius_->setValue(0.0);
	circOffsetRadius_->setToolTip(QStringLiteral("Extra radius shift per ring position (radial stagger)."));
	circForm->addRow(QStringLiteral("Offset Radius:"), circOffsetRadius_);

	circOffsetAngle_ = new QDoubleSpinBox(this);
	circOffsetAngle_->setDecimals(1);
	circOffsetAngle_->setRange(-360.0, 360.0);
	circOffsetAngle_->setSuffix(QStringLiteral(" \u00B0"));
	circOffsetAngle_->setValue(0.0);
	circOffsetAngle_->setToolTip(QStringLiteral("Extra angle shift per position (angular stagger)."));
	circForm->addRow(QStringLiteral("Offset Angle:"), circOffsetAngle_);

	circAlternateOffsets_ = new QCheckBox(QStringLiteral("Zigzag offsets"), this);
	circAlternateOffsets_->setChecked(false);
	circAlternateOffsets_->setToolTip(QStringLiteral("When enabled, offsets apply only on every other position (zigzag pattern)."));
	circForm->addRow(QString(), circAlternateOffsets_);

	rightCol->addWidget(circularPanel_);
	rightCol->addStretch(1);

	topRow->addLayout(leftCol, 1);
	topRow->addWidget(sep);
	topRow->addLayout(rightCol, 1);
	outer->addLayout(topRow);

	// ── Test Grid ──
	testGridGroup_ = new QGroupBox(QStringLiteral("Test Grid (power/speed variation per position)"), this);
	testGridGroup_->setCheckable(true);
	testGridGroup_->setChecked(false);
	auto *tgLayout = new QFormLayout(testGridGroup_);
	tgLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	speedStart_ = new QDoubleSpinBox(this);
	speedStart_->setDecimals(1);
	speedStart_->setRange(1.0, 50000.0);
	speedStart_->setSuffix(QStringLiteral(" mm/min"));
	speedStart_->setValue(std::max(1.0, baseLayer.feedRateMmPerMin));
	speedStart_->setToolTip(QStringLiteral("Speed varies across columns: start + step \u00D7 column"));
	tgLayout->addRow(QStringLiteral("Speed start:"), speedStart_);

	speedStep_ = new QDoubleSpinBox(this);
	speedStep_->setDecimals(1);
	speedStep_->setRange(-50000.0, 50000.0);
	speedStep_->setSuffix(QStringLiteral(" mm/min"));
	speedStep_->setValue(100.0);
	tgLayout->addRow(QStringLiteral("Speed step / col:"), speedStep_);

	powerStart_ = new QSpinBox(this);
	powerStart_->setRange(0, 100000);
	powerStart_->setValue(std::max(0, baseLayer.powerS));
	powerStart_->setToolTip(QStringLiteral("Power varies down rows: start + step \u00D7 row"));
	tgLayout->addRow(QStringLiteral("Power start (S):"), powerStart_);

	powerStep_ = new QSpinBox(this);
	powerStep_->setRange(-100000, 100000);
	powerStep_->setValue(10);
	tgLayout->addRow(QStringLiteral("Power step / row (S):"), powerStep_);

	outer->addWidget(testGridGroup_);

	// ── Buttons ──
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	auto *createBtn = buttons->addButton(QStringLiteral("Create"), QDialogButtonBox::AcceptRole);
	createBtn->setDefault(true);
	outer->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	// ── Mode switching ──
	connect(linearRadio_, &QRadioButton::toggled, this, &ArrayDialog::onModeChanged);
	onModeChanged();

	// ── Wire all controls to parametersChanged ──
	connect(cols_, QOverload<int>::of(&QSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(rows_, QOverload<int>::of(&QSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(gapX_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(gapY_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(brickOffset_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(brickEveryOther_, &QCheckBox::toggled, this, &ArrayDialog::emitChanged);
	connect(circCount_, QOverload<int>::of(&QSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circAngle_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circRadius_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circGap_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circRotate_, &QCheckBox::toggled, this, &ArrayDialog::emitChanged);
	connect(circOffsetRadius_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circOffsetAngle_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(circAlternateOffsets_, &QCheckBox::toggled, this, &ArrayDialog::emitChanged);
	connect(testGridGroup_, &QGroupBox::toggled, this, &ArrayDialog::emitChanged);
	connect(speedStart_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(speedStep_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(powerStart_, QOverload<int>::of(&QSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
	connect(powerStep_, QOverload<int>::of(&QSpinBox::valueChanged), this, &ArrayDialog::emitChanged);
}

void ArrayDialog::onModeChanged() {
	const bool linear = linearRadio_->isChecked();
	linearPanel_->setEnabled(linear);
	circularPanel_->setEnabled(!linear);
	emitChanged();
}

void ArrayDialog::emitChanged() {
	emit parametersChanged();
}

ArrayDialog::Result ArrayDialog::result() const {
	Result r;
	r.isLinear = linearRadio_->isChecked();
	// Linear
	r.cols = cols_->value();
	r.rows = rows_->value();
	r.gapX = gapX_->value();
	r.gapY = gapY_->value();
	r.brickOffset = brickOffset_->value();
	r.brickEveryOther = brickEveryOther_->isChecked();
	// Circular
	r.circCount = circCount_->value();
	r.circAngle = circAngle_->value();
	r.circRadius = circRadius_->value();
	r.circGap = circGap_->value();
	r.circRotate = circRotate_->isChecked();
	r.circOffsetRadius = circOffsetRadius_->value();
	r.circOffsetAngle = circOffsetAngle_->value();
	r.circAlternateOffsets = circAlternateOffsets_->isChecked();
	// Test grid
	r.testGrid = testGridGroup_->isChecked();
	r.speedStart = speedStart_->value();
	r.speedStep = speedStep_->value();
	r.powerStart = powerStart_->value();
	r.powerStep = powerStep_->value();
	return r;
}
