// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cardboard_box_overlay.h"
#include "mainwindow.h"
#include "cardboard_box_generator.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>

CardboardBoxOverlay::CardboardBoxOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> CardboardBoxOverlay::previewColors() const {
	return {
		QColor(255, 90, 90, 220),   // cut
		QColor(90, 220, 255, 220),  // score
		QColor(200, 200, 200, 160)  // labels
	};
}

void CardboardBoxOverlay::buildForm(QFormLayout *form) {
	const bool useInches = host()->usesInches();
	const QString unitSuffix = useInches ? QStringLiteral(" in") : QStringLiteral(" mm");
	const int dimDec = useInches ? 3 : 2;
	const double dimMin = useInches ? 0.1 : 1.0;
	const double dimMax = useInches ? 200.0 : 5000.0;

	auto *note = new QLabel(QStringLiteral(
		"CUT paths + SCORE fold lines for corrugated\n"
		"cardboard (multiple styles)."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	// Style
	styleCombo_ = new QComboBox(this);
	styleCombo_->addItem(QStringLiteral("RSC (FEFCO 0201)"), int(cardboard::BoxStyle::Rsc0201));
	styleCombo_->addItem(QStringLiteral("Half Slotted (0200)"), int(cardboard::BoxStyle::HalfSlotted0200));
	styleCombo_->addItem(QStringLiteral("Full Overlap (0203)"), int(cardboard::BoxStyle::FullOverlap0203));
	styleCombo_->addItem(QStringLiteral("Mailer (Tuck Top)"), int(cardboard::BoxStyle::MailerTuckTop));
	styleCombo_->addItem(QStringLiteral("Tray"), int(cardboard::BoxStyle::Tray));
	styleCombo_->addItem(QStringLiteral("Two-Piece (Lid+Base)"), int(cardboard::BoxStyle::TwoPieceLidAndBase));
	styleCombo_->addItem(QStringLiteral("Pizza Folder"), int(cardboard::BoxStyle::PizzaFolder));
	styleCombo_->addItem(QStringLiteral("Custom Slotted"), int(cardboard::BoxStyle::CustomSlotted02xx));
	styleCombo_->addItem(QStringLiteral("Custom Folder"), int(cardboard::BoxStyle::CustomFolder04xx));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	dimModeCombo_ = new QComboBox(this);
	dimModeCombo_->addItem(QStringLiteral("Internal dimensions"), int(cardboard::DimensionMode::Internal));
	dimModeCombo_->addItem(QStringLiteral("External dimensions"), int(cardboard::DimensionMode::External));
	form->addRow(QStringLiteral("Dim mode:"), dimModeCombo_);

	// Main dimensions
	lenSpin_ = new QDoubleSpinBox(this);
	lenSpin_->setDecimals(dimDec);
	lenSpin_->setRange(dimMin, dimMax);
	lenSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Length:"), lenSpin_);

	widSpin_ = new QDoubleSpinBox(this);
	widSpin_->setDecimals(dimDec);
	widSpin_->setRange(dimMin, dimMax);
	widSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Width:"), widSpin_);

	hSpin_ = new QDoubleSpinBox(this);
	hSpin_->setDecimals(dimDec);
	hSpin_->setRange(dimMin, dimMax);
	hSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Height:"), hSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setDecimals(dimDec);
	thicknessSpin_->setRange(useInches ? 0.01 : 0.1, useInches ? 1.0 : 25.0);
	thicknessSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	foldAllowanceSpin_ = new QDoubleSpinBox(this);
	foldAllowanceSpin_->setDecimals(dimDec);
	foldAllowanceSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	foldAllowanceSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Fold allow (0=auto):"), foldAllowanceSpin_);

	glueSpin_ = new QDoubleSpinBox(this);
	glueSpin_->setDecimals(dimDec);
	glueSpin_->setRange(useInches ? 0.1 : 1.0, useInches ? 20.0 : 500.0);
	glueSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Glue flap:"), glueSpin_);

	// RSC flap controls
	topFlapsCheck_ = new QCheckBox(QStringLiteral("Top flaps"), this);
	form->addRow(topFlapsCheck_);

	bottomFlapsCheck_ = new QCheckBox(QStringLiteral("Bottom flaps"), this);
	form->addRow(bottomFlapsCheck_);

	autoFlapsCheck_ = new QCheckBox(QStringLiteral("Auto flap sizes"), this);
	form->addRow(autoFlapsCheck_);

	separateEndFlapsCheck_ = new QCheckBox(QStringLiteral("Separate top/bottom"), this);
	form->addRow(separateEndFlapsCheck_);

	majorFlapSpin_ = new QDoubleSpinBox(this);
	majorFlapSpin_->setDecimals(dimDec);
	majorFlapSpin_->setRange(0.0, dimMax);
	majorFlapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Major flap:"), majorFlapSpin_);

	minorFlapSpin_ = new QDoubleSpinBox(this);
	minorFlapSpin_->setDecimals(dimDec);
	minorFlapSpin_->setRange(0.0, dimMax);
	minorFlapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Minor flap:"), minorFlapSpin_);

	flapGapSpin_ = new QDoubleSpinBox(this);
	flapGapSpin_->setDecimals(dimDec);
	flapGapSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	flapGapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Flap gap:"), flapGapSpin_);

	// Bottom flap controls
	bottomAutoFlapsCheck_ = new QCheckBox(QStringLiteral("Bottom auto flaps"), this);
	form->addRow(bottomAutoFlapsCheck_);

	bottomMajorFlapSpin_ = new QDoubleSpinBox(this);
	bottomMajorFlapSpin_->setDecimals(dimDec);
	bottomMajorFlapSpin_->setRange(0.0, dimMax);
	bottomMajorFlapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Btm major flap:"), bottomMajorFlapSpin_);

	bottomMinorFlapSpin_ = new QDoubleSpinBox(this);
	bottomMinorFlapSpin_->setDecimals(dimDec);
	bottomMinorFlapSpin_->setRange(0.0, dimMax);
	bottomMinorFlapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Btm minor flap:"), bottomMinorFlapSpin_);

	bottomFlapGapSpin_ = new QDoubleSpinBox(this);
	bottomFlapGapSpin_->setDecimals(dimDec);
	bottomFlapGapSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	bottomFlapGapSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Btm flap gap:"), bottomFlapGapSpin_);

	// Labels / flute
	includeLabelsCheck_ = new QCheckBox(QStringLiteral("Include labels"), this);
	form->addRow(includeLabelsCheck_);

	includeFluteCheck_ = new QCheckBox(QStringLiteral("Flute direction arrow"), this);
	form->addRow(includeFluteCheck_);

	fluteCombo_ = new QComboBox(this);
	fluteCombo_->addItem(QStringLiteral("Along height"), int(cardboard::FluteDirection::AlongHeight));
	fluteCombo_->addItem(QStringLiteral("Around box"), int(cardboard::FluteDirection::AroundBox));
	form->addRow(QStringLiteral("Flute dir:"), fluteCombo_);

	// Mailer group
	mailerGroup_ = new QGroupBox(QStringLiteral("Mailer options"), this);
	auto *mailerForm = new QFormLayout(mailerGroup_);
	mailerForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	mailerForm->setSpacing(4);

	lidClearSpin_ = new QDoubleSpinBox(this);
	lidClearSpin_->setDecimals(dimDec);
	lidClearSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	lidClearSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Lid clear (0=auto):"), lidClearSpin_);

	tuckSpin_ = new QDoubleSpinBox(this);
	tuckSpin_->setDecimals(dimDec);
	tuckSpin_->setRange(0.0, useInches ? 20.0 : 5000.0);
	tuckSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Tuck flap (0=auto):"), tuckSpin_);

	dustSpin_ = new QDoubleSpinBox(this);
	dustSpin_->setDecimals(dimDec);
	dustSpin_->setRange(0.0, useInches ? 20.0 : 5000.0);
	dustSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Dust flaps (0=auto):"), dustSpin_);

	thumbNotchesCheck_ = new QCheckBox(QStringLiteral("Thumb notches"), this);
	mailerForm->addRow(QString(), thumbNotchesCheck_);

	thumbRadiusSpin_ = new QDoubleSpinBox(this);
	thumbRadiusSpin_->setDecimals(useInches ? 3 : 1);
	thumbRadiusSpin_->setRange(useInches ? 0.05 : 1.0, useInches ? 2.0 : 50.0);
	thumbRadiusSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Notch radius:"), thumbRadiusSpin_);

	folderAdvancedCheck_ = new QCheckBox(QStringLiteral("Advanced folder"), this);
	mailerForm->addRow(QString(), folderAdvancedCheck_);

	includeSideWallsCheck_ = new QCheckBox(QStringLiteral("Side walls"), this);
	mailerForm->addRow(QString(), includeSideWallsCheck_);

	includeFrontWallCheck_ = new QCheckBox(QStringLiteral("Front wall"), this);
	mailerForm->addRow(QString(), includeFrontWallCheck_);

	includeLidCheck_ = new QCheckBox(QStringLiteral("Include lid"), this);
	mailerForm->addRow(QString(), includeLidCheck_);

	sideWallSpin_ = new QDoubleSpinBox(this);
	sideWallSpin_->setDecimals(dimDec);
	sideWallSpin_->setRange(0.0, useInches ? 20.0 : 5000.0);
	sideWallSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Side wall (0=auto):"), sideWallSpin_);

	frontWallSpin_ = new QDoubleSpinBox(this);
	frontWallSpin_->setDecimals(dimDec);
	frontWallSpin_->setRange(0.0, useInches ? 20.0 : 5000.0);
	frontWallSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Front wall (0=auto):"), frontWallSpin_);

	backWallSpin_ = new QDoubleSpinBox(this);
	backWallSpin_->setDecimals(dimDec);
	backWallSpin_->setRange(0.0, useInches ? 20.0 : 5000.0);
	backWallSpin_->setSuffix(unitSuffix);
	mailerForm->addRow(QStringLiteral("Back wall (0=auto):"), backWallSpin_);

	form->addRow(mailerGroup_);

	// Two-piece group
	twoPieceGroup_ = new QGroupBox(QStringLiteral("Two-piece options"), this);
	auto *twoForm = new QFormLayout(twoPieceGroup_);
	twoForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	twoForm->setSpacing(4);

	twoPieceClearSpin_ = new QDoubleSpinBox(this);
	twoPieceClearSpin_->setDecimals(dimDec);
	twoPieceClearSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	twoPieceClearSpin_->setSuffix(unitSuffix);
	twoForm->addRow(QStringLiteral("Lid clear (0=auto):"), twoPieceClearSpin_);

	twoPieceGapSpin_ = new QDoubleSpinBox(this);
	twoPieceGapSpin_->setDecimals(dimDec);
	twoPieceGapSpin_->setRange(0.0, useInches ? 5.0 : 200.0);
	twoPieceGapSpin_->setSuffix(unitSuffix);
	twoForm->addRow(QStringLiteral("Layout gap:"), twoPieceGapSpin_);

	form->addRow(twoPieceGroup_);

	// Tray group
	trayGroup_ = new QGroupBox(QStringLiteral("Tray options"), this);
	auto *trayForm = new QFormLayout(trayGroup_);
	trayForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	trayForm->setSpacing(4);

	trayReliefSpin_ = new QDoubleSpinBox(this);
	trayReliefSpin_->setDecimals(dimDec);
	trayReliefSpin_->setRange(0.0, useInches ? 1.0 : 25.0);
	trayReliefSpin_->setSuffix(unitSuffix);
	trayForm->addRow(QStringLiteral("Corner relief (0=auto):"), trayReliefSpin_);

	form->addRow(trayGroup_);

	// --- Connect all controls to live preview ---
	auto hookD = [this](QDoubleSpinBox *spin) {
		connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	};
	hookD(lenSpin_);
	hookD(widSpin_);
	hookD(hSpin_);
	hookD(thicknessSpin_);
	hookD(foldAllowanceSpin_);
	hookD(glueSpin_);
	hookD(majorFlapSpin_);
	hookD(minorFlapSpin_);
	hookD(flapGapSpin_);
	hookD(bottomMajorFlapSpin_);
	hookD(bottomMinorFlapSpin_);
	hookD(bottomFlapGapSpin_);
	hookD(lidClearSpin_);
	hookD(tuckSpin_);
	hookD(dustSpin_);
	hookD(thumbRadiusSpin_);
	hookD(sideWallSpin_);
	hookD(frontWallSpin_);
	hookD(backWallSpin_);
	hookD(twoPieceClearSpin_);
	hookD(twoPieceGapSpin_);
	hookD(trayReliefSpin_);

	auto hookCombo = [this](QComboBox *combo) {
		connect(combo, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	};
	hookCombo(styleCombo_);
	hookCombo(dimModeCombo_);
	hookCombo(fluteCombo_);

	auto hookCheck = [this](QCheckBox *check) {
		connect(check, &QCheckBox::toggled,
				this, &GeneratorOverlay::schedulePreviewUpdate);
	};
	hookCheck(topFlapsCheck_);
	hookCheck(bottomFlapsCheck_);
	hookCheck(includeLabelsCheck_);
	hookCheck(includeFluteCheck_);
	hookCheck(separateEndFlapsCheck_);
	hookCheck(bottomAutoFlapsCheck_);
	hookCheck(folderAdvancedCheck_);
	hookCheck(includeSideWallsCheck_);
	hookCheck(includeFrontWallCheck_);
	hookCheck(includeLidCheck_);
	hookCheck(thumbNotchesCheck_);

	// Auto flaps toggles flap spin enable state
	connect(autoFlapsCheck_, &QCheckBox::toggled, this, [this](bool on) {
		majorFlapSpin_->setEnabled(!on);
		minorFlapSpin_->setEnabled(!on);
		schedulePreviewUpdate();
	});

	// Style changes visibility
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, [this](int) { updateStyleVisibility(); });
}

void CardboardBoxOverlay::updateStyleVisibility() {
	const auto style = cardboard::BoxStyle(styleCombo_->currentData().toInt());
	const bool mailer = (style == cardboard::BoxStyle::MailerTuckTop ||
						 style == cardboard::BoxStyle::PizzaFolder);
	const bool tray = (style == cardboard::BoxStyle::Tray);
	const bool twoPiece = (style == cardboard::BoxStyle::TwoPieceLidAndBase);

	mailerGroup_->setVisible(mailer);
	trayGroup_->setVisible(tray);
	twoPieceGroup_->setVisible(twoPiece);

	const bool rscLike = !(mailer || tray || twoPiece);
	glueSpin_->setEnabled(rscLike);
	topFlapsCheck_->setEnabled(rscLike);
	bottomFlapsCheck_->setEnabled(rscLike);
	autoFlapsCheck_->setEnabled(rscLike);
	majorFlapSpin_->setEnabled(rscLike && !autoFlapsCheck_->isChecked());
	minorFlapSpin_->setEnabled(rscLike && !autoFlapsCheck_->isChecked());
	flapGapSpin_->setEnabled(rscLike);
}

cardboard::Params CardboardBoxOverlay::buildParams() const {
	const double unitToMm = host()->mmPerDocUnit();
	cardboard::Params p;
	p.style = cardboard::BoxStyle(styleCombo_->currentData().toInt());
	p.dimMode = cardboard::DimensionMode(dimModeCombo_->currentData().toInt());
	p.lengthMm = lenSpin_->value() * unitToMm;
	p.widthMm = widSpin_->value() * unitToMm;
	p.heightMm = hSpin_->value() * unitToMm;
	p.materialThicknessMm = thicknessSpin_->value() * unitToMm;
	p.foldAllowanceMm = foldAllowanceSpin_->value() * unitToMm;
	p.glueFlapMm = glueSpin_->value() * unitToMm;
	p.includeTopFlaps = topFlapsCheck_->isChecked();
	p.includeBottomFlaps = bottomFlapsCheck_->isChecked();
	p.includeLabels = includeLabelsCheck_->isChecked();
	p.includeFluteArrow = includeFluteCheck_->isChecked();
	p.fluteDirection = cardboard::FluteDirection(fluteCombo_->currentData().toInt());
	p.flaps.autoSize = autoFlapsCheck_->isChecked();
	p.flaps.majorLenMm = majorFlapSpin_->value() * unitToMm;
	p.flaps.minorLenMm = minorFlapSpin_->value() * unitToMm;
	p.flaps.gapMm = flapGapSpin_->value() * unitToMm;
	p.separateEndFlaps = separateEndFlapsCheck_->isChecked();
	p.topFlaps = p.flaps;
	p.bottomFlaps.autoSize = bottomAutoFlapsCheck_->isChecked();
	p.bottomFlaps.majorLenMm = bottomMajorFlapSpin_->value() * unitToMm;
	p.bottomFlaps.minorLenMm = bottomMinorFlapSpin_->value() * unitToMm;
	p.bottomFlaps.gapMm = bottomFlapGapSpin_->value() * unitToMm;
	p.mailer.lidClearanceMm = lidClearSpin_->value() * unitToMm;
	p.mailer.tuckFlapMm = tuckSpin_->value() * unitToMm;
	p.mailer.dustFlapMm = dustSpin_->value() * unitToMm;
	p.mailer.includeThumbNotches = thumbNotchesCheck_->isChecked();
	p.mailer.thumbNotchRadiusMm = thumbRadiusSpin_->value() * unitToMm;
	p.mailer.includeSideWalls = includeSideWallsCheck_->isChecked();
	p.mailer.includeFrontWall = includeFrontWallCheck_->isChecked();
	p.mailer.includeLid = includeLidCheck_->isChecked();
	p.mailer.sideWallMm = sideWallSpin_->value() * unitToMm;
	p.mailer.frontWallMm = frontWallSpin_->value() * unitToMm;
	p.mailer.backWallMm = backWallSpin_->value() * unitToMm;
	p.twoPiece.lidClearanceMm = twoPieceClearSpin_->value() * unitToMm;
	p.twoPiece.layoutGapMm = twoPieceGapSpin_->value() * unitToMm;
	p.tray.cornerReliefMm = trayReliefSpin_->value() * unitToMm;
	p.cutStrokeWidthMm = 0.2;
	p.scoreStrokeWidthMm = 0.2;
	return p;
}

void CardboardBoxOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	const bool useInches = host()->usesInches();

	styleCombo_->setCurrentIndex(std::clamp(
		s.value(kb + QStringLiteral("style"), 0).toInt(), 0, styleCombo_->count() - 1));
	dimModeCombo_->setCurrentIndex(std::clamp(
		s.value(kb + QStringLiteral("dimMode"), 0).toInt(), 0, 1));
	lenSpin_->setValue(s.value(kb + QStringLiteral("length"), useInches ? 8.0 : 200.0).toDouble());
	widSpin_->setValue(s.value(kb + QStringLiteral("width"), useInches ? 6.0 : 150.0).toDouble());
	hSpin_->setValue(s.value(kb + QStringLiteral("height"), useInches ? 5.0 : 120.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), useInches ? 0.125 : 3.0).toDouble());
	foldAllowanceSpin_->setValue(s.value(kb + QStringLiteral("foldAllowance"), 0.0).toDouble());
	glueSpin_->setValue(s.value(kb + QStringLiteral("glueFlap"), useInches ? 1.0 : 25.0).toDouble());

	topFlapsCheck_->setChecked(s.value(kb + QStringLiteral("includeTopFlaps"), true).toBool());
	bottomFlapsCheck_->setChecked(s.value(kb + QStringLiteral("includeBottomFlaps"), true).toBool());
	autoFlapsCheck_->setChecked(s.value(kb + QStringLiteral("autoFlaps"), true).toBool());
	separateEndFlapsCheck_->setChecked(s.value(kb + QStringLiteral("separateEndFlaps"), false).toBool());
	majorFlapSpin_->setValue(s.value(kb + QStringLiteral("majorFlap"), 0.0).toDouble());
	minorFlapSpin_->setValue(s.value(kb + QStringLiteral("minorFlap"), 0.0).toDouble());
	flapGapSpin_->setValue(s.value(kb + QStringLiteral("flapGap"), useInches ? 0.12 : 3.0).toDouble());

	bottomAutoFlapsCheck_->setChecked(s.value(kb + QStringLiteral("bottom/autoFlaps"), true).toBool());
	bottomMajorFlapSpin_->setValue(s.value(kb + QStringLiteral("bottom/majorFlap"), 0.0).toDouble());
	bottomMinorFlapSpin_->setValue(s.value(kb + QStringLiteral("bottom/minorFlap"), 0.0).toDouble());
	bottomFlapGapSpin_->setValue(s.value(kb + QStringLiteral("bottom/flapGap"), useInches ? 0.12 : 3.0).toDouble());

	includeLabelsCheck_->setChecked(s.value(kb + QStringLiteral("labels"), true).toBool());
	includeFluteCheck_->setChecked(s.value(kb + QStringLiteral("fluteArrow"), true).toBool());
	fluteCombo_->setCurrentIndex(std::clamp(
		s.value(kb + QStringLiteral("fluteDir"), 0).toInt(), 0, 1));

	lidClearSpin_->setValue(s.value(kb + QStringLiteral("mailer/lidClearance"), 0.0).toDouble());
	tuckSpin_->setValue(s.value(kb + QStringLiteral("mailer/tuckFlap"), 0.0).toDouble());
	dustSpin_->setValue(s.value(kb + QStringLiteral("mailer/dustFlap"), 0.0).toDouble());
	thumbNotchesCheck_->setChecked(s.value(kb + QStringLiteral("mailer/thumbNotches"), true).toBool());
	thumbRadiusSpin_->setValue(s.value(kb + QStringLiteral("mailer/thumbRadius"), useInches ? 0.25 : 6.0).toDouble());
	folderAdvancedCheck_->setChecked(s.value(kb + QStringLiteral("mailer/advanced"), false).toBool());
	includeSideWallsCheck_->setChecked(s.value(kb + QStringLiteral("mailer/includeSideWalls"), true).toBool());
	includeFrontWallCheck_->setChecked(s.value(kb + QStringLiteral("mailer/includeFrontWall"), true).toBool());
	includeLidCheck_->setChecked(s.value(kb + QStringLiteral("mailer/includeLid"), true).toBool());
	sideWallSpin_->setValue(s.value(kb + QStringLiteral("mailer/sideWall"), 0.0).toDouble());
	frontWallSpin_->setValue(s.value(kb + QStringLiteral("mailer/frontWall"), 0.0).toDouble());
	backWallSpin_->setValue(s.value(kb + QStringLiteral("mailer/backWall"), 0.0).toDouble());

	twoPieceClearSpin_->setValue(s.value(kb + QStringLiteral("twoPiece/lidClearance"), 0.0).toDouble());
	twoPieceGapSpin_->setValue(s.value(kb + QStringLiteral("twoPiece/layoutGap"), useInches ? 0.4 : 10.0).toDouble());
	trayReliefSpin_->setValue(s.value(kb + QStringLiteral("tray/cornerRelief"), 0.0).toDouble());

	majorFlapSpin_->setEnabled(!autoFlapsCheck_->isChecked());
	minorFlapSpin_->setEnabled(!autoFlapsCheck_->isChecked());
	updateStyleVisibility();
}

void CardboardBoxOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("style"), styleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("dimMode"), dimModeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("length"), lenSpin_->value());
	s.setValue(kb + QStringLiteral("width"), widSpin_->value());
	s.setValue(kb + QStringLiteral("height"), hSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("foldAllowance"), foldAllowanceSpin_->value());
	s.setValue(kb + QStringLiteral("glueFlap"), glueSpin_->value());
	s.setValue(kb + QStringLiteral("includeTopFlaps"), topFlapsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("includeBottomFlaps"), bottomFlapsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("autoFlaps"), autoFlapsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("majorFlap"), majorFlapSpin_->value());
	s.setValue(kb + QStringLiteral("minorFlap"), minorFlapSpin_->value());
	s.setValue(kb + QStringLiteral("flapGap"), flapGapSpin_->value());
	s.setValue(kb + QStringLiteral("separateEndFlaps"), separateEndFlapsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("bottom/autoFlaps"), bottomAutoFlapsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("bottom/majorFlap"), bottomMajorFlapSpin_->value());
	s.setValue(kb + QStringLiteral("bottom/minorFlap"), bottomMinorFlapSpin_->value());
	s.setValue(kb + QStringLiteral("bottom/flapGap"), bottomFlapGapSpin_->value());
	s.setValue(kb + QStringLiteral("labels"), includeLabelsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("fluteArrow"), includeFluteCheck_->isChecked());
	s.setValue(kb + QStringLiteral("fluteDir"), fluteCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("mailer/lidClearance"), lidClearSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/tuckFlap"), tuckSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/dustFlap"), dustSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/thumbNotches"), thumbNotchesCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mailer/thumbRadius"), thumbRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/advanced"), folderAdvancedCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mailer/includeSideWalls"), includeSideWallsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mailer/includeFrontWall"), includeFrontWallCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mailer/includeLid"), includeLidCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mailer/sideWall"), sideWallSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/frontWall"), frontWallSpin_->value());
	s.setValue(kb + QStringLiteral("mailer/backWall"), backWallSpin_->value());
	s.setValue(kb + QStringLiteral("twoPiece/lidClearance"), twoPieceClearSpin_->value());
	s.setValue(kb + QStringLiteral("twoPiece/layoutGap"), twoPieceGapSpin_->value());
	s.setValue(kb + QStringLiteral("tray/cornerRelief"), trayReliefSpin_->value());
}

QPainterPath CardboardBoxOverlay::shapesToLocalPath(
	const QVector<laserapp::SvgShape> &shapes, const QPointF &translate) const {
	QPainterPath pp;
	for (const auto &s : shapes) {
		if (s.type == laserapp::SvgShapeType::Text) continue;
		const QTransform tr = s.transform *
			QTransform::fromTranslate(s.translate.x() + translate.x(),
									  s.translate.y() + translate.y());
		if (s.type == laserapp::SvgShapeType::Path) {
			pp.addPath(tr.map(s.path));
		} else if (s.type == laserapp::SvgShapeType::Rect) {
			pp.addRect(tr.mapRect(s.rect));
		} else if (s.type == laserapp::SvgShapeType::Polygon) {
			if (!s.points.isEmpty()) {
				QPainterPath poly;
				poly.moveTo(s.points[0]);
				for (int i = 1; i < s.points.size(); ++i)
					poly.lineTo(s.points[i]);
				poly.closeSubpath();
				pp.addPath(tr.map(poly));
			}
		}
	}
	return pp;
}

QVector<QPainterPath> CardboardBoxOverlay::generatePreviewPaths() {
	const auto p = buildParams();
	const auto r = cardboard::makeBoxNet(p);
	if (r.cutShapes.isEmpty() && r.scoreShapes.isEmpty()) return {};

	const QRectF wa = host()->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - r.bounds.center().x(),
						wa.center().y() - r.bounds.center().y());

	QPainterPath cutP = shapesToLocalPath(r.cutShapes, delta);
	QPainterPath scoreP = shapesToLocalPath(r.scoreShapes, delta);
	QPainterPath annoP = shapesToLocalPath(r.labelShapes, delta);

	return {cutP, scoreP, annoP};
}

void CardboardBoxOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto *mw = static_cast<MainWindow*>(h);
	const auto p = buildParams();
	const auto r = cardboard::makeBoxNet(p);
	if (r.cutShapes.isEmpty() && r.scoreShapes.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	if (after.layers.isEmpty()) {
		laserapp::SvgLayer l;
		l.name = QStringLiteral("Layer 1");
		l.color = mw->nextLayerColor(0);
		after.layers.push_back(l);
	}
	int cutLayerIdx = h->activeLayerIndex();
	if (cutLayerIdx < 0 || cutLayerIdx >= after.layers.size()) cutLayerIdx = 0;

	// Score layer
	laserapp::SvgLayer scoreLayer = after.layers[cutLayerIdx];
	scoreLayer.name = MainWindow::uniqueLayerName(after.layers, QStringLiteral("Cardboard Score"));
	scoreLayer.color = mw->generatorAccent(-25, 0.08);
	scoreLayer.opType = laserapp::LayerOperationType::Engrave;
	scoreLayer.engraveMode = laserapp::EngraveMode::Line;
	const int scoreLayerIdx = after.layers.size();
	after.layers.push_back(std::move(scoreLayer));

	// Label layer
	laserapp::SvgLayer labelLayer = after.layers[cutLayerIdx];
	labelLayer.name = MainWindow::uniqueLayerName(after.layers, QStringLiteral("Cardboard Labels"));
	labelLayer.color = mw->generatorNeutral(0.75);
	labelLayer.opType = laserapp::LayerOperationType::Label;
	labelLayer.engraveMode = laserapp::EngraveMode::Line;
	labelLayer.locked = false;
	const int labelLayerIdx = after.layers.size();
	after.layers.push_back(std::move(labelLayer));

	const QRectF wa = h->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - r.bounds.center().x(),
						wa.center().y() - r.bounds.center().y());

	QVector<int> newIndices;

	// CUT shapes
	for (auto s : r.cutShapes) {
		s.layerIndex = cutLayerIdx;
		s.style.stroke = after.layers[cutLayerIdx].color;
		s.style.fillNone = true;
		s.style.fill = Qt::transparent;
		s.translate += delta;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// SCORE shapes
	for (auto s : r.scoreShapes) {
		s.layerIndex = scoreLayerIdx;
		s.style.stroke = after.layers[scoreLayerIdx].color;
		s.style.fillNone = true;
		s.style.fill = Qt::transparent;
		s.translate += delta;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// LABEL shapes
	for (auto s : r.labelShapes) {
		s.layerIndex = labelLayerIdx;
		if (s.type == laserapp::SvgShapeType::Text) {
			s.style.fillNone = false;
			s.style.fill = after.layers[labelLayerIdx].color;
			s.style.stroke = Qt::transparent;
			s.style.strokeWidth = 0.0;
		} else {
			s.style.stroke = after.layers[labelLayerIdx].color;
			s.style.fillNone = true;
			s.style.fill = Qt::transparent;
		}
		s.translate += delta;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Cardboard Box"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated cardboard box (%1 style).")
		.arg(styleCombo_->currentText()), 4000);
}
