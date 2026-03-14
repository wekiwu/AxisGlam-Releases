// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gear_animator_dialog.h"
#include "gear_animation.h"
#include "gear_material.h"
#include "helical_gears.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QGroupBox>
#include <QComboBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QSizePolicy>
#include <QScrollArea>
#include <QFrame>
#include <QSplitter>
#include <QTabWidget>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
template <typename Func>
QMetaObject::Connection connectCheckStateChangedCompat(QCheckBox *check, const QObject *context, Func slot) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	return QObject::connect(check, &QCheckBox::checkStateChanged, context, slot);
#else
	return QObject::connect(check, &QCheckBox::stateChanged, context,
		[slot](int state) { slot(static_cast<Qt::CheckState>(state)); });
#endif
}
}

namespace {
struct PlanetarySolveResult {
	int ringTeeth = 0;
	int sunTeeth = 0;
	int planetTeeth = 0;
	int planetCount = 1;
	bool adjusted = false;
	bool countAdjusted = false;
	bool evenOk = false;
	bool phaseOk = false;
};

PlanetarySolveResult solvePlanetary(int ringInput, int sunInput, int planetCount) {
	PlanetarySolveResult result;
	const int count = std::max(1, planetCount);
	int baseRing = std::max(12, std::max(ringInput, sunInput + 6));
	int baseSun = std::clamp(sunInput, 6, baseRing - 6);
	int bestRing = baseRing;
	int bestSun = baseSun;
	int bestScore = std::numeric_limits<int>::max();
	bool found = false;
	for (int dRing = -16; dRing <= 16; ++dRing) {
		int ring = std::max(12, baseRing + dRing);
		for (int dSun = -16; dSun <= 16; ++dSun) {
			int sun = std::clamp(baseSun + dSun, 6, ring - 6);
			int diff = ring - sun;
			if (diff < 12) continue;
			if ((diff % 2) != 0) continue;
			if ((diff % count) != 0) continue;
			int score = std::abs(ring - baseRing) + std::abs(sun - baseSun);
			if (score < bestScore) {
				bestScore = score;
				bestRing = ring;
				bestSun = sun;
				found = true;
			}
		}
	}
	if (found) {
		result.ringTeeth = bestRing;
		result.sunTeeth = bestSun;
		result.adjusted = (bestRing != baseRing) || (bestSun != baseSun);
	} else {
		result.ringTeeth = baseRing;
		result.sunTeeth = baseSun;
		result.adjusted = false;
	}
	const int diff = result.ringTeeth - result.sunTeeth;
	result.planetTeeth = std::max(6, diff / 2);
	result.evenOk = (diff % 2) == 0 && diff >= 12;
	result.phaseOk = (diff % count) == 0;
	result.planetCount = count;
	if (result.evenOk && !result.phaseOk) {
		int bestCount = count;
		int bestDelta = std::numeric_limits<int>::max();
		for (int c = 1; c <= 12; ++c) {
			if ((diff % c) == 0) {
				int delta = std::abs(c - count);
				if (delta < bestDelta) {
					bestDelta = delta;
					bestCount = c;
				}
			}
		}
		if (bestCount != count) {
			result.planetCount = bestCount;
			result.countAdjusted = true;
			result.phaseOk = true;
		}
	}
	return result;
}
} // namespace

GearAnimatorDialog::GearAnimatorDialog(QWidget *parent)
	: QDialog(parent)
	, animWidget_(std::make_unique<GearAnimationWidget>(this))
	, gear1TeethSpin_(nullptr)
	, gear2TeethSpin_(nullptr)
	, moduleSpin_(nullptr)
	, pressureAngleSpin_(nullptr)
	, backlashSpin_(nullptr)
	, clearanceSpin_(nullptr)
	, kerfSpin_(nullptr)
	, speedSpin_(nullptr)
	, infoLabel_(nullptr)
	, pitchCirclesCheck_(nullptr)
	, baseCirclesCheck_(nullptr)
	, involutesCheck_(nullptr)
	, contactPointsCheck_(nullptr)
	, centerMarkersCheck_(nullptr)
	, groupOutputCheck_(nullptr)
	, optionsTabs_(nullptr)
	, gearABoreSpin_(nullptr)
	, gearABoreShapeCombo_(nullptr)
	, gearADFlatSpin_(nullptr)
	, gearAKeyEnableCheck_(nullptr)
	, gearAKeyWidthSpin_(nullptr)
	, gearAKeyDepthSpin_(nullptr)
	, gearAKeyAngleSpin_(nullptr)
	, gearAHubEnableCheck_(nullptr)
	, gearAHubDiameterSpin_(nullptr)
	, gearAHolesEnableCheck_(nullptr)
	, gearAHolesCountSpin_(nullptr)
	, gearAHolesBcdSpin_(nullptr)
	, gearAHolesDiaSpin_(nullptr)
	, gearASpokesEnableCheck_(nullptr)
	, gearASpokesCountSpin_(nullptr)
	, gearASpokesWidthSpin_(nullptr)
	, gearASolidSpokesEnableCheck_(nullptr)
	, gearASolidSpokesCountSpin_(nullptr)
	, gearASolidSpokesWidthSpin_(nullptr)
	, gearBBoreSpin_(nullptr)
	, gearBBoreShapeCombo_(nullptr)
	, gearBDFlatSpin_(nullptr)
	, gearBKeyEnableCheck_(nullptr)
	, gearBKeyWidthSpin_(nullptr)
	, gearBKeyDepthSpin_(nullptr)
	, gearBKeyAngleSpin_(nullptr)
	, gearBHubEnableCheck_(nullptr)
	, gearBHubDiameterSpin_(nullptr)
	, gearBHolesEnableCheck_(nullptr)
	, gearBHolesCountSpin_(nullptr)
	, gearBHolesBcdSpin_(nullptr)
	, gearBHolesDiaSpin_(nullptr)
	, gearBSpokesEnableCheck_(nullptr)
	, gearBSpokesCountSpin_(nullptr)
	, gearBSpokesWidthSpin_(nullptr)
	, gearBSolidSpokesEnableCheck_(nullptr)
	, gearBSolidSpokesCountSpin_(nullptr)
	, gearBSolidSpokesWidthSpin_(nullptr)
	, gearCBoreSpin_(nullptr)
	, gearCBoreShapeCombo_(nullptr)
	, gearCDFlatSpin_(nullptr)
	, gearCKeyEnableCheck_(nullptr)
	, gearCKeyWidthSpin_(nullptr)
	, gearCKeyDepthSpin_(nullptr)
	, gearCKeyAngleSpin_(nullptr)
	, gearCHubEnableCheck_(nullptr)
	, gearCHubDiameterSpin_(nullptr)
	, gearCHolesEnableCheck_(nullptr)
	, gearCHolesCountSpin_(nullptr)
	, gearCHolesBcdSpin_(nullptr)
	, gearCHolesDiaSpin_(nullptr)
	, gearCSpokesEnableCheck_(nullptr)
	, gearCSpokesCountSpin_(nullptr)
	, gearCSpokesWidthSpin_(nullptr)
	, gearCSolidSpokesEnableCheck_(nullptr)
	, gearCSolidSpokesCountSpin_(nullptr)
	, gearCSolidSpokesWidthSpin_(nullptr)
	, rackHolesEnableCheck_(nullptr)
	, rackHolesCountSpin_(nullptr)
	, rackHolesDiaSpin_(nullptr)
	, rackHolesEdgeSpin_(nullptr)
	, rackHeightSpin_(nullptr)
	, setupModeLabel_(nullptr)
	, setupModeCombo_(nullptr)
	, gear1Label_(nullptr)
	, gear2Label_(nullptr)
	, planetCountLabel_(nullptr)
	, planetCountSpin_(nullptr)
	, planetLockLabel_(nullptr)
	, planetLockCombo_(nullptr)
	, gearTrainGroup_(nullptr)
	, gearTrainTargetRatioSpin_(nullptr)
	, gearTrainMinTeethSpin_(nullptr)
	, gearTrainMaxTeethSpin_(nullptr)
	, gearTrainStagesCombo_(nullptr)
	, gearTrainLayerOffsetCheck_(nullptr)
	, gearTrainLayerOffsetAutoCheck_(nullptr)
	, gearTrainLayerOffsetSpin_(nullptr)
	, gearTrainSolutionsTable_(nullptr)
	, gearTrainStatusLabel_(nullptr)
	, gearTrainBranchesTable_(nullptr)
	, gearTrainAddBranchButton_(nullptr)
	, gearTrainRemoveBranchButton_(nullptr)
	, mechanismGroup_(nullptr)
	, mechanismAutoLayoutCheck_(nullptr)
	, mechanismSampleChainButton_(nullptr)
	, mechanismSampleBranchButton_(nullptr)
	, mechanismSampleInternalButton_(nullptr)
	, mechanismSampleBeltButton_(nullptr)
	, mechanismSampleRatchetButton_(nullptr)
	, mechanismNodesTable_(nullptr)
	, mechanismAddGearNodeButton_(nullptr)
	, mechanismAddInternalNodeButton_(nullptr)
	, mechanismAddRackNodeButton_(nullptr)
	, mechanismAddPulleyNodeButton_(nullptr)
	, mechanismAddRatchetNodeButton_(nullptr)
	, mechanismRemoveNodeButton_(nullptr)
	, mechanismEdgesTable_(nullptr)
	, mechanismAddExternalEdgeButton_(nullptr)
	, mechanismAddInternalEdgeButton_(nullptr)
	, mechanismAddRigidEdgeButton_(nullptr)
	, mechanismAddBeltEdgeButton_(nullptr)
	, mechanismAddOneWayEdgeButton_(nullptr)
	, mechanismRemoveEdgeButton_(nullptr)
	, useConfigButton_(nullptr) {
	
	setWindowTitle("Gear Animator - Interactive Meshing Preview");
	setWindowIcon(QIcon(":/resources/gear.png"));
	resize(1100, 680);
	setMinimumSize(900, 600);

	setStyleSheet(
		"QDialog { "
		"    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"        stop:0 #14161f, stop:1 #0f1217); "
		"}"
		"QGroupBox { "
		"    color: #ebf0fa; "
		"    border: 1px solid rgba(16, 185, 210, 40); "
		"    border-radius: 10px; "
		"    margin-top: 14px; "
		"    padding-top: 16px; "
		"    background: rgba(255, 255, 255, 6); "
		"    font-weight: 600; "
		"}"
		"QGroupBox::title { "
		"    subcontrol-origin: margin; "
		"    left: 12px; "
		"    padding: 4px 10px; "
		"    font-weight: 600; "
		"    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
		"        stop:0 rgba(16, 185, 210, 30), stop:1 rgba(16, 185, 210, 20)); "
		"    border: 1px solid rgba(16, 185, 210, 80); "
		"    border-radius: 6px; "
		"    color: white; "
		"}"
		"QLabel { color: #d5dce8; }"
		"QComboBox, QSpinBox, QDoubleSpinBox { "
		"    background: rgba(12, 15, 22, 180); "
		"    color: #ebf0fa; "
		"    border: 1px solid rgba(255, 255, 255, 25); "
		"    border-radius: 8px; "
		"    padding: 6px 10px; "
		"}"
		"QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"    border: 2px solid rgba(16, 185, 210, 140); "
		"}"
		"QComboBox::drop-down { "
		"    border: none; "
		"    border-top-right-radius: 7px; "
		"    border-bottom-right-radius: 7px; "
		"    width: 28px; "
		"    background: rgba(255, 255, 255, 10); "
		"}"
		"QComboBox::drop-down:hover { background: rgba(16, 185, 210, 25); }"
		"QComboBox::down-arrow { "
		"    image: none; "
		"    border-left: 5px solid transparent; "
		"    border-right: 5px solid transparent; "
		"    border-top: 6px solid #d5dce8; "
		"}"
		"QComboBox QAbstractItemView { "
		"    background: #1a1e2b; "
		"    border: 1px solid rgba(16, 185, 210, 80); "
		"    border-radius: 8px; "
		"    padding: 4px; "
		"    selection-background-color: rgba(16, 185, 210, 45); "
		"    selection-color: white; "
		"}"
		"QPushButton { "
		"    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"        stop:0 rgba(255, 255, 255, 12), stop:1 rgba(255, 255, 255, 6)); "
		"    color: #ebf0fa; "
		"    border: 1px solid rgba(16, 185, 210, 60); "
		"    border-radius: 10px; "
		"    padding: 8px 16px; "
		"    font-weight: 500; "
		"}"
		"QPushButton:hover { "
		"    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"        stop:0 rgba(16, 185, 210, 20), stop:1 rgba(16, 185, 210, 12)); "
		"    border: 1px solid rgba(16, 185, 210, 150); "
		"}"
		"QPushButton:pressed { "
		"    background: rgba(16, 185, 210, 35); "
		"}"
		"QCheckBox { "
		"    color: #d5dce8; "
		"    spacing: 8px; "
		"}"
		"QCheckBox::indicator { "
		"    width: 20px; "
		"    height: 20px; "
		"    border-radius: 5px; "
		"    border: 2px solid rgba(255, 255, 255, 30); "
		"    background: rgba(12, 15, 22, 180); "
		"}"
		"QCheckBox::indicator:hover { "
		"    border: 2px solid rgba(16, 185, 210, 100); "
		"}"
		"QCheckBox::indicator:checked { "
		"    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, "
		"        stop:0 #10b9d2, stop:1 #0da8c0); "
		"    border: 2px solid #0da8c0; "
		"}"
		"QScrollArea { background: transparent; }"
		"QScrollBar:vertical { "
		"    background: rgba(255, 255, 255, 5); "
		"    width: 14px; "
		"    border-radius: 7px; "
		"}"
		"QScrollBar::handle:vertical { "
		"    background: rgba(16, 185, 210, 60); "
		"    min-height: 30px; "
		"    border-radius: 7px; "
		"}"
		"QScrollBar::handle:vertical:hover { "
		"    background: rgba(16, 185, 210, 90); "
		"}"
	);
	
	setupUI();
	connectSignals();
	animWidget_->setAnimationSpeed(speedSpin_->value());
	
	// Default setup: Two 20 and 30 tooth gears
	setupGearPair(30, 20, 2.0, 20.0);
}

GearAnimatorDialog::~GearAnimatorDialog() = default;

void GearAnimatorDialog::setupUI() {
	QHBoxLayout *mainLayout = new QHBoxLayout(this);
	mainLayout->setContentsMargins(10, 10, 10, 10);
	mainLayout->setSpacing(10);

	QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
	splitter->setChildrenCollapsible(false);

	// Left: Animation widget (main area)
	animWidget_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	splitter->addWidget(animWidget_.get());

	// Right: Scrollable control panel
	QWidget *panel = new QWidget(this);
	panel->setMinimumWidth(360);
	panel->setMaximumWidth(460);
	QVBoxLayout *panelLayout = new QVBoxLayout(panel);
	panelLayout->setContentsMargins(10, 10, 10, 10);
	panelLayout->setSpacing(10);

	QGroupBox *controlGroup = new QGroupBox("Gear Configuration", panel);
	QGridLayout *controlLayout = new QGridLayout(controlGroup);
	controlLayout->setHorizontalSpacing(10);
	controlLayout->setVerticalSpacing(8);
	int row = 0;

	// Setup mode
	setupModeLabel_ = new QLabel("Setup:", this);
	setupModeCombo_ = new QComboBox(this);
	setupModeCombo_->addItem("Gear Pair", int(SetupMode::TwoExternalGears));
	setupModeCombo_->addItem("Internal + Pinion", int(SetupMode::InternalAndPinion));
	setupModeCombo_->addItem("Rack + Pinion", int(SetupMode::RackAndPinion));
	setupModeCombo_->addItem("Planetary (Ring + Sun)", int(SetupMode::Planetary));
	setupModeCombo_->addItem("Gear Train Solver", int(SetupMode::GearTrainSolver));
	setupModeCombo_->addItem("Pulley + Belt", int(SetupMode::PulleyBelt));
	setupModeCombo_->addItem("Ratchet", int(SetupMode::Ratchet));
	setupModeCombo_->addItem("Mechanism Builder (MVP)", int(SetupMode::MechanismBuilder));
	setupModeCombo_->addItem("Helical Pair (preview)", int(SetupMode::HelicalPair));
	setupModeCombo_->addItem("Bevel Pair (preview)", int(SetupMode::BevelPair));
	setupModeCombo_->addItem("Worm + Wheel (preview)", int(SetupMode::WormGear));
	controlLayout->addWidget(setupModeLabel_, row, 0);
	controlLayout->addWidget(setupModeCombo_, row, 1, 1, 3);
	row++;

	// Gear 1 configuration
	gear1Label_ = new QLabel("Gear A Teeth:", this);
	controlLayout->addWidget(gear1Label_, row, 0);
	gear1TeethSpin_ = new QSpinBox(this);
	gear1TeethSpin_->setRange(6, 200);
	gear1TeethSpin_->setValue(30);
	controlLayout->addWidget(gear1TeethSpin_, row, 1);

	gear2Label_ = new QLabel("Gear B Teeth:", this);
	controlLayout->addWidget(gear2Label_, row, 2);
	gear2TeethSpin_ = new QSpinBox(this);
	gear2TeethSpin_->setRange(6, 200);
	gear2TeethSpin_->setValue(20);
	controlLayout->addWidget(gear2TeethSpin_, row, 3);
	row++;

	planetCountLabel_ = new QLabel("Planet Count:", this);
	planetCountSpin_ = new QSpinBox(this);
	planetCountSpin_->setRange(1, 12);
	planetCountSpin_->setValue(3);
	controlLayout->addWidget(planetCountLabel_, row, 0);
	controlLayout->addWidget(planetCountSpin_, row, 1);
	planetCountLabel_->setVisible(false);
	planetCountSpin_->setVisible(false);
	row++;

	planetLockLabel_ = new QLabel("Planetary Lock:", this);
	planetLockCombo_ = new QComboBox(this);
	planetLockCombo_->addItem("Ring (fixed)", 0);
	planetLockCombo_->addItem("Sun (fixed)", 1);
	planetLockCombo_->addItem("Carrier (fixed)", 2);
	controlLayout->addWidget(planetLockLabel_, row, 0);
	controlLayout->addWidget(planetLockCombo_, row, 1, 1, 3);
	planetLockLabel_->setVisible(false);
	planetLockCombo_->setVisible(false);
	row++;

	// Module and Pressure Angle
	controlLayout->addWidget(new QLabel("Module (mm):"), row, 0);
	moduleSpin_ = new QDoubleSpinBox(this);
	moduleSpin_->setRange(0.5, 50.0);
	moduleSpin_->setDecimals(3);
	moduleSpin_->setValue(2.0);
	controlLayout->addWidget(moduleSpin_, row, 1);

	controlLayout->addWidget(new QLabel("Pressure Angle (°):"), row, 2);
	pressureAngleSpin_ = new QDoubleSpinBox(this);
	pressureAngleSpin_->setRange(14.5, 45.0);
	pressureAngleSpin_->setDecimals(1);
	pressureAngleSpin_->setValue(20.0);
	controlLayout->addWidget(pressureAngleSpin_, row, 3);
	row++;

	// Animation speed
	controlLayout->addWidget(new QLabel("Speed (RPM):"), row, 0);
	speedSpin_ = new QDoubleSpinBox(this);
	speedSpin_->setRange(0.1, 1000.0);
	speedSpin_->setDecimals(1);
	speedSpin_->setValue(5.0);
	controlLayout->addWidget(speedSpin_, row, 1);
	row++;

	// Backlash
	controlLayout->addWidget(new QLabel("Backlash (mm):"), row, 0);
	backlashSpin_ = new QDoubleSpinBox(this);
	backlashSpin_->setRange(-1.0, 5.0);
	backlashSpin_->setDecimals(3);
	backlashSpin_->setValue(0.15);
	controlLayout->addWidget(backlashSpin_, row, 1);

	// Clearance
	controlLayout->addWidget(new QLabel("Root Clearance (mm):"), row, 2);
	clearanceSpin_ = new QDoubleSpinBox(this);
	clearanceSpin_->setRange(0.0, 10.0);
	clearanceSpin_->setDecimals(3);
	clearanceSpin_->setValue(0.10);
	controlLayout->addWidget(clearanceSpin_, row, 3);
	row++;

	// Kerf
	controlLayout->addWidget(new QLabel("Kerf (mm):"), row, 0);
	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 5.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setValue(0.10);
	controlLayout->addWidget(kerfSpin_, row, 1);
	row++;

	// Info display
	infoLabel_ = new QLabel(this);
	infoLabel_->setStyleSheet("QLabel { color: #9be35f; font-family: monospace; }");
	controlLayout->addWidget(new QLabel("Info:"), row, 0);
	controlLayout->addWidget(infoLabel_, row, 1, 1, 3);

	controlGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	panelLayout->addWidget(controlGroup);

	// Embedded Gear Train Solver (shown only in Gear Train mode)
	gearTrainGroup_ = new QGroupBox("Gear Train Solver", panel);
	QGridLayout *trainLayout = new QGridLayout(gearTrainGroup_);
	trainLayout->setHorizontalSpacing(10);
	trainLayout->setVerticalSpacing(8);
	int tr = 0;

	trainLayout->addWidget(new QLabel("Target reduction:"), tr, 0);
	gearTrainTargetRatioSpin_ = new QDoubleSpinBox(gearTrainGroup_);
	gearTrainTargetRatioSpin_->setRange(1.0, 500.0);
	gearTrainTargetRatioSpin_->setDecimals(4);
	gearTrainTargetRatioSpin_->setValue(3.0000);
	trainLayout->addWidget(gearTrainTargetRatioSpin_, tr, 1);

	trainLayout->addWidget(new QLabel("Stages:"), tr, 2);
	gearTrainStagesCombo_ = new QComboBox(gearTrainGroup_);
	gearTrainStagesCombo_->addItem("1", 1);
	gearTrainStagesCombo_->addItem("2", 2);
	gearTrainStagesCombo_->setCurrentIndex(1);
	trainLayout->addWidget(gearTrainStagesCombo_, tr, 3);
	tr++;

	trainLayout->addWidget(new QLabel("Min teeth:"), tr, 0);
	gearTrainMinTeethSpin_ = new QSpinBox(gearTrainGroup_);
	gearTrainMinTeethSpin_->setRange(6, 200);
	gearTrainMinTeethSpin_->setValue(12);
	trainLayout->addWidget(gearTrainMinTeethSpin_, tr, 1);

	trainLayout->addWidget(new QLabel("Max teeth:"), tr, 2);
	gearTrainMaxTeethSpin_ = new QSpinBox(gearTrainGroup_);
	gearTrainMaxTeethSpin_->setRange(6, 400);
	gearTrainMaxTeethSpin_->setValue(100);
	trainLayout->addWidget(gearTrainMaxTeethSpin_, tr, 3);
	tr++;

	gearTrainLayerOffsetCheck_ = new QCheckBox("Offset stage 2 (layer view)", gearTrainGroup_);
	gearTrainLayerOffsetCheck_->setChecked(true);
	trainLayout->addWidget(gearTrainLayerOffsetCheck_, tr, 0, 1, 2);

	gearTrainLayerOffsetSpin_ = new QDoubleSpinBox(gearTrainGroup_);
	gearTrainLayerOffsetSpin_->setRange(-5000.0, 5000.0);
	gearTrainLayerOffsetSpin_->setDecimals(2);
	gearTrainLayerOffsetSpin_->setValue(30.0);
	trainLayout->addWidget(new QLabel("Offset (mm):"), tr, 2);
	gearTrainLayerOffsetAutoCheck_ = new QCheckBox("Auto", gearTrainGroup_);
	gearTrainLayerOffsetAutoCheck_->setChecked(true);
	trainLayout->addWidget(gearTrainLayerOffsetAutoCheck_, tr, 2, Qt::AlignRight);
	trainLayout->addWidget(gearTrainLayerOffsetSpin_, tr, 3);
	tr++;

	gearTrainStatusLabel_ = new QLabel(gearTrainGroup_);
	gearTrainStatusLabel_->setStyleSheet("QLabel { color: #9be35f; font-family: monospace; }");
	trainLayout->addWidget(gearTrainStatusLabel_, tr, 0, 1, 4);
	tr++;

	gearTrainSolutionsTable_ = new QTableWidget(gearTrainGroup_);
	gearTrainSolutionsTable_->setColumnCount(7);
	gearTrainSolutionsTable_->setHorizontalHeaderLabels({"G1", "G2", "G3", "G4", "Ratio", "Err", "Stages"});
	gearTrainSolutionsTable_->verticalHeader()->setVisible(false);
	gearTrainSolutionsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	gearTrainSolutionsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	gearTrainSolutionsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	gearTrainSolutionsTable_->setAlternatingRowColors(true);
	gearTrainSolutionsTable_->setMinimumHeight(180);
	gearTrainSolutionsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	trainLayout->addWidget(gearTrainSolutionsTable_, tr, 0, 1, 4);
	tr++;

	// Branch outputs
	trainLayout->addWidget(new QLabel("Branches:"), tr, 0);
	gearTrainAddBranchButton_ = new QPushButton("+", gearTrainGroup_);
	gearTrainRemoveBranchButton_ = new QPushButton("-", gearTrainGroup_);
	trainLayout->addWidget(gearTrainAddBranchButton_, tr, 2);
	trainLayout->addWidget(gearTrainRemoveBranchButton_, tr, 3);
	tr++;

	gearTrainBranchesTable_ = new QTableWidget(gearTrainGroup_);
	gearTrainBranchesTable_->setColumnCount(4);
	gearTrainBranchesTable_->setHorizontalHeaderLabels({"Source", "Reduction", "Angle°", "Teeth"});
	gearTrainBranchesTable_->verticalHeader()->setVisible(false);
	gearTrainBranchesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	gearTrainBranchesTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	gearTrainBranchesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	gearTrainBranchesTable_->setAlternatingRowColors(true);
	gearTrainBranchesTable_->setMinimumHeight(120);
	gearTrainBranchesTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	trainLayout->addWidget(gearTrainBranchesTable_, tr, 0, 1, 4);

	gearTrainGroup_->setVisible(false);
	panelLayout->addWidget(gearTrainGroup_);

	// Mechanism Builder (MVP)
	mechanismGroup_ = new QGroupBox("Mechanism Builder (MVP)", panel);
	QGridLayout *mechLayout = new QGridLayout(mechanismGroup_);
	mechLayout->setHorizontalSpacing(10);
	mechLayout->setVerticalSpacing(8);
	int mr = 0;
	mechanismAutoLayoutCheck_ = new QCheckBox("Auto layout", mechanismGroup_);
	mechanismAutoLayoutCheck_->setChecked(true);
	mechLayout->addWidget(mechanismAutoLayoutCheck_, mr, 0, 1, 2);
	mr++;
	mechLayout->addWidget(new QLabel("Samples:"), mr, 0);
	mechanismSampleChainButton_ = new QPushButton("3-gear chain", mechanismGroup_);
	mechanismSampleBranchButton_ = new QPushButton("Branch output", mechanismGroup_);
	mechanismSampleInternalButton_ = new QPushButton("Internal mesh", mechanismGroup_);
	mechanismSampleBeltButton_ = new QPushButton("Belt drive", mechanismGroup_);
	mechanismSampleRatchetButton_ = new QPushButton("Ratchet", mechanismGroup_);
	mechLayout->addWidget(mechanismSampleChainButton_, mr, 1);
	mr++;
	mechLayout->addWidget(mechanismSampleBranchButton_, mr, 1);
	mr++;
	mechLayout->addWidget(mechanismSampleInternalButton_, mr, 1);
	mr++;
	mechLayout->addWidget(mechanismSampleBeltButton_, mr, 1);
	mr++;
	mechLayout->addWidget(mechanismSampleRatchetButton_, mr, 1);
	mr++;

	mechLayout->addWidget(new QLabel("Nodes:"), mr, 0);
	QHBoxLayout *nodeBtns = new QHBoxLayout;
	mechanismAddGearNodeButton_ = new QPushButton("+Gear", mechanismGroup_);
	mechanismAddInternalNodeButton_ = new QPushButton("+Internal", mechanismGroup_);
	mechanismAddRackNodeButton_ = new QPushButton("+Rack", mechanismGroup_);
	mechanismAddPulleyNodeButton_ = new QPushButton("+Pulley", mechanismGroup_);
	mechanismAddRatchetNodeButton_ = new QPushButton("+Ratchet", mechanismGroup_);
	mechanismRemoveNodeButton_ = new QPushButton("-", mechanismGroup_);
	nodeBtns->addWidget(mechanismAddGearNodeButton_);
	nodeBtns->addWidget(mechanismAddInternalNodeButton_);
	nodeBtns->addWidget(mechanismAddRackNodeButton_);
	nodeBtns->addWidget(mechanismAddPulleyNodeButton_);
	nodeBtns->addWidget(mechanismAddRatchetNodeButton_);
	nodeBtns->addStretch();
	nodeBtns->addWidget(mechanismRemoveNodeButton_);
	mechLayout->addLayout(nodeBtns, mr, 1);
	mr++;

	mechanismNodesTable_ = new QTableWidget(mechanismGroup_);
	mechanismNodesTable_->setColumnCount(5);
	mechanismNodesTable_->setHorizontalHeaderLabels({"Type", "Teeth", "X", "Y", "Lock"});
	mechanismNodesTable_->verticalHeader()->setVisible(false);
	mechanismNodesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	mechanismNodesTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	mechanismNodesTable_->setAlternatingRowColors(true);
	mechanismNodesTable_->setMinimumHeight(140);
	mechanismNodesTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	mechLayout->addWidget(mechanismNodesTable_, mr, 0, 1, 2);
	mr++;

	mechLayout->addWidget(new QLabel("Edges:"), mr, 0);
	QHBoxLayout *edgeBtns = new QHBoxLayout;
	mechanismAddExternalEdgeButton_ = new QPushButton("+Mesh", mechanismGroup_);
	mechanismAddInternalEdgeButton_ = new QPushButton("+Internal", mechanismGroup_);
	mechanismAddRigidEdgeButton_ = new QPushButton("+Rigid", mechanismGroup_);
	mechanismAddBeltEdgeButton_ = new QPushButton("+Belt", mechanismGroup_);
	mechanismAddOneWayEdgeButton_ = new QPushButton("+One-way", mechanismGroup_);
	mechanismRemoveEdgeButton_ = new QPushButton("-", mechanismGroup_);
	edgeBtns->addWidget(mechanismAddExternalEdgeButton_);
	edgeBtns->addWidget(mechanismAddInternalEdgeButton_);
	edgeBtns->addWidget(mechanismAddRigidEdgeButton_);
	edgeBtns->addWidget(mechanismAddBeltEdgeButton_);
	edgeBtns->addWidget(mechanismAddOneWayEdgeButton_);
	edgeBtns->addStretch();
	edgeBtns->addWidget(mechanismRemoveEdgeButton_);
	mechLayout->addLayout(edgeBtns, mr, 1);
	mr++;

	mechanismEdgesTable_ = new QTableWidget(mechanismGroup_);
	mechanismEdgesTable_->setColumnCount(4);
	mechanismEdgesTable_->setHorizontalHeaderLabels({"Type", "From", "To", "Angle°"});
	mechanismEdgesTable_->verticalHeader()->setVisible(false);
	mechanismEdgesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	mechanismEdgesTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	mechanismEdgesTable_->setAlternatingRowColors(true);
	mechanismEdgesTable_->setMinimumHeight(120);
	mechanismEdgesTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	mechLayout->addWidget(mechanismEdgesTable_, mr, 0, 1, 2);

	mechanismGroup_->setVisible(false);
	panelLayout->addWidget(mechanismGroup_);

	// Gear options
	QGroupBox *optionsGroup = new QGroupBox("Gear Options", panel);
	QVBoxLayout *optionsLayout = new QVBoxLayout(optionsGroup);
	optionsTabs_ = new QTabWidget(optionsGroup);
	optionsLayout->addWidget(optionsTabs_);

	auto buildGearOptionsTab = [&](
			QDoubleSpinBox *&boreSpin,
			QComboBox *&boreShapeCombo,
			QDoubleSpinBox *&dFlatSpin,
			QCheckBox *&keyEnableCheck,
			QDoubleSpinBox *&keyWidthSpin,
			QDoubleSpinBox *&keyDepthSpin,
			QDoubleSpinBox *&keyAngleSpin,
			QCheckBox *&hubEnableCheck,
			QDoubleSpinBox *&hubDiaSpin,
			QCheckBox *&holesEnableCheck,
			QSpinBox *&holesCountSpin,
			QDoubleSpinBox *&holesBcdSpin,
			QDoubleSpinBox *&holesDiaSpin,
			QCheckBox *&slotsEnableCheck,
			QSpinBox *&slotsCountSpin,
			QDoubleSpinBox *&slotsWidthSpin,
			QCheckBox *&solidSpokesEnableCheck,
			QSpinBox *&solidSpokesCountSpin,
			QDoubleSpinBox *&solidSpokesWidthSpin) {
		QWidget *tab = new QWidget(optionsGroup);
		QGridLayout *g = new QGridLayout(tab);
		g->setHorizontalSpacing(10);
		g->setVerticalSpacing(8);
		int r = 0;

		g->addWidget(new QLabel("Bore Ø (mm):"), r, 0);
		boreSpin = new QDoubleSpinBox(tab);
		boreSpin->setRange(0.0, 500.0);
		boreSpin->setDecimals(3);
		boreSpin->setValue(5.0);
		g->addWidget(boreSpin, r, 1);

		g->addWidget(new QLabel("Bore shape:"), r, 2);
		boreShapeCombo = new QComboBox(tab);
		boreShapeCombo->addItem(QStringLiteral("Round"));
		boreShapeCombo->addItem(QStringLiteral("D-flat"));
		g->addWidget(boreShapeCombo, r, 3);
		r++;

		g->addWidget(new QLabel("D-flat offset (mm):"), r, 0);
		dFlatSpin = new QDoubleSpinBox(tab);
		dFlatSpin->setRange(0.0, 500.0);
		dFlatSpin->setDecimals(3);
		dFlatSpin->setValue(0.0);
		dFlatSpin->setEnabled(false);
		g->addWidget(dFlatSpin, r, 1);
		r++;

		keyEnableCheck = new QCheckBox("Keyway", tab);
		g->addWidget(keyEnableCheck, r, 0);
		keyWidthSpin = new QDoubleSpinBox(tab);
		keyWidthSpin->setRange(0.0, 200.0);
		keyWidthSpin->setDecimals(3);
		keyWidthSpin->setValue(3.0);
		keyWidthSpin->setEnabled(false);
		g->addWidget(new QLabel("Width (mm):"), r, 2);
		g->addWidget(keyWidthSpin, r, 3);
		r++;

		g->addWidget(new QLabel("Depth (mm):"), r, 2);
		keyDepthSpin = new QDoubleSpinBox(tab);
		keyDepthSpin->setRange(0.0, 200.0);
		keyDepthSpin->setDecimals(3);
		keyDepthSpin->setValue(1.5);
		keyDepthSpin->setEnabled(false);
		g->addWidget(keyDepthSpin, r, 3);
		keyAngleSpin = new QDoubleSpinBox(tab);
		keyAngleSpin->setRange(-180.0, 180.0);
		keyAngleSpin->setDecimals(1);
		keyAngleSpin->setValue(0.0);
		keyAngleSpin->setEnabled(false);
		g->addWidget(new QLabel("Angle (°):"), r, 0);
		g->addWidget(keyAngleSpin, r, 1);
		r++;

		hubEnableCheck = new QCheckBox("Hub circle", tab);
		g->addWidget(hubEnableCheck, r, 0);
		hubDiaSpin = new QDoubleSpinBox(tab);
		hubDiaSpin->setRange(0.0, 2000.0);
		hubDiaSpin->setDecimals(3);
		hubDiaSpin->setValue(0.0);
		hubDiaSpin->setEnabled(false);
		g->addWidget(new QLabel("Hub Ø (mm):"), r, 2);
		g->addWidget(hubDiaSpin, r, 3);
		r++;

		holesEnableCheck = new QCheckBox("Lightening holes", tab);
		g->addWidget(holesEnableCheck, r, 0);
		holesCountSpin = new QSpinBox(tab);
		holesCountSpin->setRange(1, 64);
		holesCountSpin->setValue(6);
		holesCountSpin->setEnabled(false);
		g->addWidget(new QLabel("Count:"), r, 2);
		g->addWidget(holesCountSpin, r, 3);
		r++;

		g->addWidget(new QLabel("Bolt circle Ø (mm):"), r, 0);
		holesBcdSpin = new QDoubleSpinBox(tab);
		holesBcdSpin->setRange(0.0, 5000.0);
		holesBcdSpin->setDecimals(3);
		holesBcdSpin->setValue(0.0);
		holesBcdSpin->setEnabled(false);
		g->addWidget(holesBcdSpin, r, 1);

		g->addWidget(new QLabel("Hole Ø (mm):"), r, 2);
		holesDiaSpin = new QDoubleSpinBox(tab);
		holesDiaSpin->setRange(0.0, 500.0);
		holesDiaSpin->setDecimals(3);
		holesDiaSpin->setValue(0.0);
		holesDiaSpin->setEnabled(false);
		g->addWidget(holesDiaSpin, r, 3);
		r++;

		slotsEnableCheck = new QCheckBox("Slots (cutouts)", tab);
		g->addWidget(slotsEnableCheck, r, 0);
		slotsCountSpin = new QSpinBox(tab);
		slotsCountSpin->setRange(2, 24);
		slotsCountSpin->setValue(4);
		slotsCountSpin->setEnabled(false);
		g->addWidget(new QLabel("Count:"), r, 2);
		g->addWidget(slotsCountSpin, r, 3);
		r++;

		g->addWidget(new QLabel("Slot width (mm):"), r, 0);
		slotsWidthSpin = new QDoubleSpinBox(tab);
		slotsWidthSpin->setRange(0.5, 100.0);
		slotsWidthSpin->setDecimals(2);
		slotsWidthSpin->setValue(3.0);
		slotsWidthSpin->setEnabled(false);
		g->addWidget(slotsWidthSpin, r, 1);
		r++;

		solidSpokesEnableCheck = new QCheckBox("Spokes (solid)", tab);
		g->addWidget(solidSpokesEnableCheck, r, 0);
		solidSpokesCountSpin = new QSpinBox(tab);
		solidSpokesCountSpin->setRange(2, 24);
		solidSpokesCountSpin->setValue(4);
		solidSpokesCountSpin->setEnabled(false);
		g->addWidget(new QLabel("Count:"), r, 2);
		g->addWidget(solidSpokesCountSpin, r, 3);
		r++;

		g->addWidget(new QLabel("Spoke width (mm):"), r, 0);
		solidSpokesWidthSpin = new QDoubleSpinBox(tab);
		solidSpokesWidthSpin->setRange(0.5, 100.0);
		solidSpokesWidthSpin->setDecimals(2);
		solidSpokesWidthSpin->setValue(3.0);
		solidSpokesWidthSpin->setEnabled(false);
		g->addWidget(solidSpokesWidthSpin, r, 1);

		return tab;
	};

	optionsTabs_->addTab(buildGearOptionsTab(
		gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
		gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
		gearAHubEnableCheck_, gearAHubDiameterSpin_,
		gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
		gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
		gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_),
		QStringLiteral("Gear A / Ring"));

	optionsTabs_->addTab(buildGearOptionsTab(
		gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
		gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
		gearBHubEnableCheck_, gearBHubDiameterSpin_,
		gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
		gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
		gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_),
		QStringLiteral("Gear B / Pinion"));

	optionsTabs_->addTab(buildGearOptionsTab(
		gearCBoreSpin_, gearCBoreShapeCombo_, gearCDFlatSpin_,
		gearCKeyEnableCheck_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_,
		gearCHubEnableCheck_, gearCHubDiameterSpin_,
		gearCHolesEnableCheck_, gearCHolesCountSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_,
		gearCSpokesEnableCheck_, gearCSpokesCountSpin_, gearCSpokesWidthSpin_,
		gearCSolidSpokesEnableCheck_, gearCSolidSpokesCountSpin_, gearCSolidSpokesWidthSpin_),
		QStringLiteral("Gear C / Sun"));

	QWidget *rackTab = new QWidget(optionsGroup);
	QGridLayout *rackLayout = new QGridLayout(rackTab);
	rackLayout->setHorizontalSpacing(10);
	rackLayout->setVerticalSpacing(8);
	int rr = 0;
	rackHolesEnableCheck_ = new QCheckBox("Rack mounting holes", rackTab);
	rackLayout->addWidget(rackHolesEnableCheck_, rr, 0);
	rackHolesCountSpin_ = new QSpinBox(rackTab);
	rackHolesCountSpin_->setRange(1, 64);
	rackHolesCountSpin_->setValue(4);
	rackHolesCountSpin_->setEnabled(false);
	rackLayout->addWidget(new QLabel("Count:"), rr, 2);
	rackLayout->addWidget(rackHolesCountSpin_, rr, 3);
	rr++;

	rackLayout->addWidget(new QLabel("Hole Ø (mm):"), rr, 0);
	rackHolesDiaSpin_ = new QDoubleSpinBox(rackTab);
	rackHolesDiaSpin_->setRange(0.0, 500.0);
	rackHolesDiaSpin_->setDecimals(3);
	rackHolesDiaSpin_->setValue(3.0);
	rackHolesDiaSpin_->setEnabled(false);
	rackLayout->addWidget(rackHolesDiaSpin_, rr, 1);

	rackLayout->addWidget(new QLabel("Edge offset (mm):"), rr, 2);
	rackHolesEdgeSpin_ = new QDoubleSpinBox(rackTab);
	rackHolesEdgeSpin_->setRange(0.0, 500.0);
	rackHolesEdgeSpin_->setDecimals(3);
	rackHolesEdgeSpin_->setValue(6.0);
	rackHolesEdgeSpin_->setEnabled(false);
	rackLayout->addWidget(rackHolesEdgeSpin_, rr, 3);
	rr++;

	rackLayout->addWidget(new QLabel("Rack height (mm):"), rr, 0);
	rackHeightSpin_ = new QDoubleSpinBox(rackTab);
	rackHeightSpin_->setRange(1.0, 500.0);
	rackHeightSpin_->setDecimals(3);
	rackHeightSpin_->setValue(20.0);
	rackLayout->addWidget(rackHeightSpin_, rr, 1);

	optionsTabs_->addTab(rackTab, QStringLiteral("Rack"));

	// Material and Analysis tab
	QWidget *materialTab = new QWidget(optionsGroup);
	QVBoxLayout *materialLayout = new QVBoxLayout(materialTab);
	materialLayout->setContentsMargins(10, 10, 10, 10);
	materialLayout->setSpacing(10);

	QGroupBox *materialGroup = new QGroupBox("Materials", materialTab);
	QGridLayout *matGrid = new QGridLayout(materialGroup);
	matGrid->setHorizontalSpacing(10);
	matGrid->setVerticalSpacing(8);

	matGrid->addWidget(new QLabel("Gear A Material:"), 0, 0);
	materialACombo_ = new QComboBox(materialGroup);
	auto &matDb = geargen::GearMaterialDatabase::instance();
	for (const auto &mat : matDb.materials()) {
		materialACombo_->addItem(mat.name);
	}
	materialACombo_->setCurrentText("1045 Carbon Steel");
	matGrid->addWidget(materialACombo_, 0, 1);

	matGrid->addWidget(new QLabel("Gear B Material:"), 1, 0);
	materialBCombo_ = new QComboBox(materialGroup);
	for (const auto &mat : matDb.materials()) {
		materialBCombo_->addItem(mat.name);
	}
	materialBCombo_->setCurrentText("1045 Carbon Steel");
	matGrid->addWidget(materialBCombo_, 1, 1);

	materialLayout->addWidget(materialGroup);

	QGroupBox *analysisGroup = new QGroupBox("Noise & Vibration Analysis", materialTab);
	QVBoxLayout *analysisLayout = new QVBoxLayout(analysisGroup);

	analysisLabel_ = new QLabel(analysisGroup);
	analysisLabel_->setStyleSheet("QLabel { font-family: monospace; background-color: #2d2d2d; padding: 10px; border-radius: 5px; }");
	analysisLabel_->setWordWrap(true);
	analysisLabel_->setText("Select materials and animate gears to see noise analysis...");
	analysisLayout->addWidget(analysisLabel_);

	materialLayout->addWidget(analysisGroup);

	optionsTabs_->addTab(materialTab, QStringLiteral("Materials"));

	panelLayout->addWidget(optionsGroup);

	// Playback
	QGroupBox *playbackGroup = new QGroupBox("Playback", panel);
	QGridLayout *playbackLayout = new QGridLayout(playbackGroup);
	playbackLayout->setHorizontalSpacing(10);
	playbackLayout->setVerticalSpacing(8);

	QPushButton *playBtn = new QPushButton("Play", this);
	playBtn->setMinimumWidth(110);
	connect(playBtn, &QPushButton::clicked, this, &GearAnimatorDialog::onPlayClicked);
	playbackLayout->addWidget(playBtn, 0, 0);

	QPushButton *pauseBtn = new QPushButton("Pause", this);
	pauseBtn->setMinimumWidth(110);
	connect(pauseBtn, &QPushButton::clicked, this, &GearAnimatorDialog::onPauseClicked);
	playbackLayout->addWidget(pauseBtn, 0, 1);

	useConfigButton_ = new QPushButton("Apply to Canvas", this);
	useConfigButton_->setToolTip("Apply the current on-screen gear setup to the main canvas");
	playbackLayout->addWidget(useConfigButton_, 1, 0, 1, 2);

	groupOutputCheck_ = new QCheckBox("Group output", this);
	groupOutputCheck_->setChecked(true);
	playbackLayout->addWidget(groupOutputCheck_, 2, 0, 1, 2);

	playbackGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	panelLayout->addWidget(playbackGroup);

	// Display options
	QGroupBox *displayGroup = new QGroupBox("Display", panel);
	QGridLayout *displayLayout = new QGridLayout(displayGroup);
	displayLayout->setHorizontalSpacing(10);
	displayLayout->setVerticalSpacing(8);

	pitchCirclesCheck_ = new QCheckBox("Pitch Circles", this);
	pitchCirclesCheck_->setChecked(true);
	displayLayout->addWidget(pitchCirclesCheck_, 0, 0);

	baseCirclesCheck_ = new QCheckBox("Base Circles", this);
	displayLayout->addWidget(baseCirclesCheck_, 0, 1);

	involutesCheck_ = new QCheckBox("Involutes", this);
	displayLayout->addWidget(involutesCheck_, 1, 0);

	contactPointsCheck_ = new QCheckBox("Contact Points", this);
	contactPointsCheck_->setChecked(true);
	displayLayout->addWidget(contactPointsCheck_, 1, 1);

	centerMarkersCheck_ = new QCheckBox("Center markers", this);
	centerMarkersCheck_->setChecked(true);
	displayLayout->addWidget(centerMarkersCheck_, 2, 0);

	displayGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	panelLayout->addWidget(displayGroup);
	panelLayout->addStretch();

	QScrollArea *scrollArea = new QScrollArea(this);
	scrollArea->setWidget(panel);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	splitter->addWidget(scrollArea);
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 0);
	mainLayout->addWidget(splitter);
}

void GearAnimatorDialog::connectSignals() {
	connect(setupModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &GearAnimatorDialog::onSetupModeChanged);
	connect(useConfigButton_, &QPushButton::clicked, this, &GearAnimatorDialog::onUseConfigurationClicked);
	connect(gear1TeethSpin_, QOverload<int>::of(&QSpinBox::valueChanged), 
			this, &GearAnimatorDialog::onGear1TeethChanged);
	connect(gear2TeethSpin_, QOverload<int>::of(&QSpinBox::valueChanged), 
			this, &GearAnimatorDialog::onGear2TeethChanged);
	connect(moduleSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), 
			this, &GearAnimatorDialog::onModuleChanged);
	connect(pressureAngleSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), 
			this, &GearAnimatorDialog::onPressureAngleChanged);
	connect(speedSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), 
			this, &GearAnimatorDialog::onSpeedChanged);

	connectCheckStateChangedCompat(pitchCirclesCheck_, this, [this](Qt::CheckState state) { onShowOption(static_cast<int>(state)); });
	connectCheckStateChangedCompat(baseCirclesCheck_, this, [this](Qt::CheckState state) { onShowOption(static_cast<int>(state)); });
	connectCheckStateChangedCompat(involutesCheck_, this, [this](Qt::CheckState state) { onShowOption(static_cast<int>(state)); });
	connectCheckStateChangedCompat(contactPointsCheck_, this, [this](Qt::CheckState state) { onShowOption(static_cast<int>(state)); });
	connectCheckStateChangedCompat(centerMarkersCheck_, this, [this](Qt::CheckState state) { onShowOption(static_cast<int>(state)); });

	auto wireBoreShape = [&](QComboBox *combo, QDoubleSpinBox *dFlat) {
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
				[dFlat](int idx) { dFlat->setEnabled(idx == 1); });
	};
	auto wireKeyway = [&](QCheckBox *check, QDoubleSpinBox *w, QDoubleSpinBox *d, QDoubleSpinBox *a) {
		connect(check, &QCheckBox::toggled, this, [w, d, a](bool on) {
			w->setEnabled(on);
			d->setEnabled(on);
			a->setEnabled(on);
		});
	};
	auto wireHub = [&](QCheckBox *check, QDoubleSpinBox *dia) {
		connect(check, &QCheckBox::toggled, this, [dia](bool on) { dia->setEnabled(on); });
	};
	auto wireHoles = [&](QCheckBox *check, QSpinBox *count, QDoubleSpinBox *bcd, QDoubleSpinBox *dia) {
		connect(check, &QCheckBox::toggled, this, [count, bcd, dia](bool on) {
			count->setEnabled(on);
			bcd->setEnabled(on);
			dia->setEnabled(on);
		});
	};
	auto wireSpokes = [&](QCheckBox *check, QSpinBox *count, QDoubleSpinBox *width) {
		connect(check, &QCheckBox::toggled, this, [count, width](bool on) {
			count->setEnabled(on);
			width->setEnabled(on);
		});
	};

	wireBoreShape(gearABoreShapeCombo_, gearADFlatSpin_);
	wireKeyway(gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_);
	wireHub(gearAHubEnableCheck_, gearAHubDiameterSpin_);
	wireHoles(gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_);
	wireSpokes(gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_);
	wireSpokes(gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

	wireBoreShape(gearBBoreShapeCombo_, gearBDFlatSpin_);
	wireKeyway(gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_);
	wireHub(gearBHubEnableCheck_, gearBHubDiameterSpin_);
	wireHoles(gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_);
	wireSpokes(gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_);
	wireSpokes(gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);

	wireBoreShape(gearCBoreShapeCombo_, gearCDFlatSpin_);
	wireKeyway(gearCKeyEnableCheck_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_);
	wireHub(gearCHubEnableCheck_, gearCHubDiameterSpin_);
	wireHoles(gearCHolesEnableCheck_, gearCHolesCountSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_);
	wireSpokes(gearCSpokesEnableCheck_, gearCSpokesCountSpin_, gearCSpokesWidthSpin_);
	wireSpokes(gearCSolidSpokesEnableCheck_, gearCSolidSpokesCountSpin_, gearCSolidSpokesWidthSpin_);

	connect(rackHolesEnableCheck_, &QCheckBox::toggled, this, [this](bool on) {
		rackHolesCountSpin_->setEnabled(on);
		rackHolesDiaSpin_->setEnabled(on);
		rackHolesEdgeSpin_->setEnabled(on);
	});

	auto apply = [this]() { applyCurrentConfig(); };
	connect(backlashSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, apply);
	connect(clearanceSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, apply);
	connect(kerfSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, apply);
	connect(planetCountSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, apply);
	if (planetLockCombo_) {
		connect(planetLockCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, apply);
	}
	if (gearTrainTargetRatioSpin_) {
		connect(gearTrainTargetRatioSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
				[this](double) { recomputeGearTrainSolutions(); });
	}
	if (gearTrainMinTeethSpin_) {
		connect(gearTrainMinTeethSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
				[this](int) { recomputeGearTrainSolutions(); });
	}
	if (gearTrainMaxTeethSpin_) {
		connect(gearTrainMaxTeethSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
				[this](int) { recomputeGearTrainSolutions(); });
	}
	if (gearTrainStagesCombo_) {
		connect(gearTrainStagesCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
				[this](int) { recomputeGearTrainSolutions(); });
	}
	if (gearTrainLayerOffsetCheck_) {
		connect(gearTrainLayerOffsetCheck_, &QCheckBox::toggled, this, [this](bool on) {
			if (gearTrainLayerOffsetSpin_) {
				const bool autoOn = gearTrainLayerOffsetAutoCheck_ ? gearTrainLayerOffsetAutoCheck_->isChecked() : false;
				gearTrainLayerOffsetSpin_->setEnabled(on && !autoOn);
			}
			if (gearTrainLayerOffsetAutoCheck_) {
				gearTrainLayerOffsetAutoCheck_->setEnabled(on);
			}
			applyCurrentConfig();
		});
	}
	if (gearTrainLayerOffsetAutoCheck_) {
		connect(gearTrainLayerOffsetAutoCheck_, &QCheckBox::toggled, this, [this](bool on) {
			if (gearTrainLayerOffsetSpin_) {
				const bool enabled = gearTrainLayerOffsetCheck_ ? gearTrainLayerOffsetCheck_->isChecked() : true;
				gearTrainLayerOffsetSpin_->setEnabled(enabled && !on);
			}
			applyCurrentConfig();
		});
	}
	if (gearTrainLayerOffsetSpin_) {
		const bool enabled = gearTrainLayerOffsetCheck_ ? gearTrainLayerOffsetCheck_->isChecked() : true;
		const bool autoOn = gearTrainLayerOffsetAutoCheck_ ? gearTrainLayerOffsetAutoCheck_->isChecked() : false;
		gearTrainLayerOffsetSpin_->setEnabled(enabled && !autoOn);
		connect(gearTrainLayerOffsetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
				[this](double) { applyCurrentConfig(); });
	}
	if (gearTrainSolutionsTable_) {
		connect(gearTrainSolutionsTable_, &QTableWidget::itemSelectionChanged, this, [this]() {
			syncGearTrainPreviewFromSelection();
		});
	}
	if (mechanismSampleChainButton_) {
		connect(mechanismSampleChainButton_, &QPushButton::clicked, this, [this]() {
			mechanismSampleIndex_ = 0;
			setupSampleMechanism(mechanismSampleIndex_);
		});
	}
	if (mechanismSampleBranchButton_) {
		connect(mechanismSampleBranchButton_, &QPushButton::clicked, this, [this]() {
			mechanismSampleIndex_ = 1;
			setupSampleMechanism(mechanismSampleIndex_);
		});
	}
	if (mechanismSampleInternalButton_) {
		connect(mechanismSampleInternalButton_, &QPushButton::clicked, this, [this]() {
			mechanismSampleIndex_ = 2;
			setupSampleMechanism(mechanismSampleIndex_);
		});
	}
	if (mechanismSampleBeltButton_) {
		connect(mechanismSampleBeltButton_, &QPushButton::clicked, this, [this]() {
			mechanismSampleIndex_ = 3;
			setupSampleMechanism(mechanismSampleIndex_);
		});
	}
	if (mechanismSampleRatchetButton_) {
		connect(mechanismSampleRatchetButton_, &QPushButton::clicked, this, [this]() {
			mechanismSampleIndex_ = 4;
			setupSampleMechanism(mechanismSampleIndex_);
		});
	}
	if (mechanismAutoLayoutCheck_) {
		connect(mechanismAutoLayoutCheck_, &QCheckBox::toggled, this, [this](bool) {
			if (setupMode_ == SetupMode::MechanismBuilder) {
				applyCurrentConfig();
			}
		});
	}
	if (mechanismAddGearNodeButton_) {
		connect(mechanismAddGearNodeButton_, &QPushButton::clicked, this, [this]() { addMechanismNode(0); });
	}
	if (mechanismAddInternalNodeButton_) {
		connect(mechanismAddInternalNodeButton_, &QPushButton::clicked, this, [this]() { addMechanismNode(1); });
	}
	if (mechanismAddRackNodeButton_) {
		connect(mechanismAddRackNodeButton_, &QPushButton::clicked, this, [this]() { addMechanismNode(2); });
	}
	if (mechanismAddPulleyNodeButton_) {
		connect(mechanismAddPulleyNodeButton_, &QPushButton::clicked, this, [this]() { addMechanismNode(3); });
	}
	if (mechanismAddRatchetNodeButton_) {
		connect(mechanismAddRatchetNodeButton_, &QPushButton::clicked, this, [this]() { addMechanismNode(4); });
	}
	if (mechanismRemoveNodeButton_) {
		connect(mechanismRemoveNodeButton_, &QPushButton::clicked, this, [this]() { removeSelectedMechanismNode(); });
	}
	if (mechanismAddExternalEdgeButton_) {
		connect(mechanismAddExternalEdgeButton_, &QPushButton::clicked, this, [this]() { addMechanismEdge(0); });
	}
	if (mechanismAddInternalEdgeButton_) {
		connect(mechanismAddInternalEdgeButton_, &QPushButton::clicked, this, [this]() { addMechanismEdge(1); });
	}
	if (mechanismAddRigidEdgeButton_) {
		connect(mechanismAddRigidEdgeButton_, &QPushButton::clicked, this, [this]() { addMechanismEdge(2); });
	}
	if (mechanismAddBeltEdgeButton_) {
		connect(mechanismAddBeltEdgeButton_, &QPushButton::clicked, this, [this]() { addMechanismEdge(4); });
	}
	if (mechanismAddOneWayEdgeButton_) {
		connect(mechanismAddOneWayEdgeButton_, &QPushButton::clicked, this, [this]() { addMechanismEdge(5); });
	}
	if (mechanismRemoveEdgeButton_) {
		connect(mechanismRemoveEdgeButton_, &QPushButton::clicked, this, [this]() { removeSelectedMechanismEdge(); });
	}
	if (gearTrainAddBranchButton_) {
		connect(gearTrainAddBranchButton_, &QPushButton::clicked, this, [this]() { addGearTrainBranch(); });
	}
	if (gearTrainRemoveBranchButton_) {
		connect(gearTrainRemoveBranchButton_, &QPushButton::clicked, this, [this]() { removeSelectedGearTrainBranch(); });
	}

	for (QDoubleSpinBox *spin : { gearABoreSpin_, gearADFlatSpin_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubDiameterSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_, gearASpokesWidthSpin_, gearASolidSpokesWidthSpin_,
			gearBBoreSpin_, gearBDFlatSpin_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubDiameterSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_, gearBSpokesWidthSpin_, gearBSolidSpokesWidthSpin_,
			gearCBoreSpin_, gearCDFlatSpin_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_,
			gearCHubDiameterSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_, gearCSpokesWidthSpin_, gearCSolidSpokesWidthSpin_,
			rackHolesDiaSpin_, rackHolesEdgeSpin_, rackHeightSpin_ }) {
		if (spin) connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, apply);
	}
	for (QSpinBox *spin : { gearAHolesCountSpin_, gearASpokesCountSpin_, gearASolidSpokesCountSpin_,
			gearBHolesCountSpin_, gearBSpokesCountSpin_, gearBSolidSpokesCountSpin_,
			gearCHolesCountSpin_, gearCSpokesCountSpin_, gearCSolidSpokesCountSpin_,
			rackHolesCountSpin_ }) {
		if (spin) connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, apply);
	}
	for (QComboBox *combo : { gearABoreShapeCombo_, gearBBoreShapeCombo_, gearCBoreShapeCombo_ }) {
		if (combo) connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, apply);
	}
	for (QCheckBox *check : { gearAKeyEnableCheck_, gearAHubEnableCheck_, gearAHolesEnableCheck_, gearASpokesEnableCheck_, gearASolidSpokesEnableCheck_,
			gearBKeyEnableCheck_, gearBHubEnableCheck_, gearBHolesEnableCheck_, gearBSpokesEnableCheck_, gearBSolidSpokesEnableCheck_,
			gearCKeyEnableCheck_, gearCHubEnableCheck_, gearCHolesEnableCheck_, gearCSpokesEnableCheck_, gearCSolidSpokesEnableCheck_,
			rackHolesEnableCheck_ }) {
		if (check) connect(check, &QCheckBox::toggled, this, apply);
	}

	// Material analysis connections
	connect(materialACombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { updateAnalysis(); });
	connect(materialBCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { updateAnalysis(); });
}

void GearAnimatorDialog::rebuildMechanismTables() {
	if (!mechanismNodesTable_ || !mechanismEdgesTable_) return;
	QSignalBlocker bn(mechanismNodesTable_);
	QSignalBlocker be(mechanismEdgesTable_);

	mechanismNodesTable_->setRowCount(mechanismNodes_.size());
	for (int i = 0; i < mechanismNodes_.size(); ++i) {
		const auto &r = mechanismNodes_[i];
		auto *typeCombo = new QComboBox(mechanismNodesTable_);
		typeCombo->addItem("Gear", 0);
		typeCombo->addItem("Internal", 1);
		typeCombo->addItem("Rack", 2);
		typeCombo->addItem("Pulley", 3);
		typeCombo->addItem("Ratchet", 4);
		typeCombo->setCurrentIndex(std::clamp(r.typeIndex, 0, 4));
		typeCombo->setProperty("row", i);
		mechanismNodesTable_->setCellWidget(i, 0, typeCombo);

		auto *teethSpin = new QSpinBox(mechanismNodesTable_);
		teethSpin->setRange(1, 600);
		teethSpin->setValue(std::max(1, r.teeth));
		teethSpin->setProperty("row", i);
		mechanismNodesTable_->setCellWidget(i, 1, teethSpin);

		auto *xSpin = new QDoubleSpinBox(mechanismNodesTable_);
		xSpin->setDecimals(2);
		xSpin->setRange(-10000.0, 10000.0);
		xSpin->setValue(r.x);
		xSpin->setProperty("row", i);
		mechanismNodesTable_->setCellWidget(i, 2, xSpin);

		auto *ySpin = new QDoubleSpinBox(mechanismNodesTable_);
		ySpin->setDecimals(2);
		ySpin->setRange(-10000.0, 10000.0);
		ySpin->setValue(r.y);
		ySpin->setProperty("row", i);
		mechanismNodesTable_->setCellWidget(i, 3, ySpin);

		auto *lockCheck = new QCheckBox(mechanismNodesTable_);
		lockCheck->setChecked(r.lock);
		lockCheck->setProperty("row", i);
		mechanismNodesTable_->setCellWidget(i, 4, lockCheck);

		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, typeCombo](int) {
			const int row = typeCombo->property("row").toInt();
			if (row < 0 || row >= mechanismNodes_.size()) return;
			mechanismNodes_[row].typeIndex = typeCombo->currentData().toInt();
			applyCurrentConfig();
		});
		connect(teethSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, teethSpin](int v) {
			const int row = teethSpin->property("row").toInt();
			if (row < 0 || row >= mechanismNodes_.size()) return;
			mechanismNodes_[row].teeth = v;
			applyCurrentConfig();
		});
		connect(xSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, xSpin](double v) {
			const int row = xSpin->property("row").toInt();
			if (row < 0 || row >= mechanismNodes_.size()) return;
			mechanismNodes_[row].x = v;
			applyCurrentConfig();
		});
		connect(ySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, ySpin](double v) {
			const int row = ySpin->property("row").toInt();
			if (row < 0 || row >= mechanismNodes_.size()) return;
			mechanismNodes_[row].y = v;
			applyCurrentConfig();
		});
		connect(lockCheck, &QCheckBox::toggled, this, [this, lockCheck](bool on) {
			const int row = lockCheck->property("row").toInt();
			if (row < 0 || row >= mechanismNodes_.size()) return;
			mechanismNodes_[row].lock = on;
			applyCurrentConfig();
		});
	}

	mechanismEdgesTable_->setRowCount(mechanismEdges_.size());
	const int nodeMaxIndex = std::max(0, int(mechanismNodes_.size()) - 1);
	for (int i = 0; i < mechanismEdges_.size(); ++i) {
		const auto &r = mechanismEdges_[i];
		auto *typeCombo = new QComboBox(mechanismEdgesTable_);
		typeCombo->addItem("Mesh", 0);
		typeCombo->addItem("Internal", 1);
		typeCombo->addItem("Rigid", 2);
		typeCombo->addItem("Rack", 3);
		typeCombo->addItem("Belt", 4);
		typeCombo->addItem("One-way", 5);
		typeCombo->setCurrentIndex(std::clamp(r.typeIndex, 0, 5));
		typeCombo->setProperty("row", i);
		mechanismEdgesTable_->setCellWidget(i, 0, typeCombo);

		auto *fromSpin = new QSpinBox(mechanismEdgesTable_);
		fromSpin->setRange(0, nodeMaxIndex);
		fromSpin->setValue(std::clamp(r.from, 0, nodeMaxIndex));
		fromSpin->setProperty("row", i);
		mechanismEdgesTable_->setCellWidget(i, 1, fromSpin);

		auto *toSpin = new QSpinBox(mechanismEdgesTable_);
		toSpin->setRange(0, nodeMaxIndex);
		toSpin->setValue(std::clamp(r.to, 0, nodeMaxIndex));
		toSpin->setProperty("row", i);
		mechanismEdgesTable_->setCellWidget(i, 2, toSpin);

		auto *angleSpin = new QDoubleSpinBox(mechanismEdgesTable_);
		angleSpin->setDecimals(1);
		angleSpin->setRange(-360.0, 360.0);
		angleSpin->setSingleStep(5.0);
		angleSpin->setValue(r.angleDeg);
		angleSpin->setProperty("row", i);
		mechanismEdgesTable_->setCellWidget(i, 3, angleSpin);

		connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, typeCombo](int) {
			const int row = typeCombo->property("row").toInt();
			if (row < 0 || row >= mechanismEdges_.size()) return;
			mechanismEdges_[row].typeIndex = typeCombo->currentData().toInt();
			applyCurrentConfig();
		});
		connect(fromSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, fromSpin](int v) {
			const int row = fromSpin->property("row").toInt();
			if (row < 0 || row >= mechanismEdges_.size()) return;
			mechanismEdges_[row].from = v;
			applyCurrentConfig();
		});
		connect(toSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, toSpin](int v) {
			const int row = toSpin->property("row").toInt();
			if (row < 0 || row >= mechanismEdges_.size()) return;
			mechanismEdges_[row].to = v;
			applyCurrentConfig();
		});
		connect(angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, angleSpin](double v) {
			const int row = angleSpin->property("row").toInt();
			if (row < 0 || row >= mechanismEdges_.size()) return;
			mechanismEdges_[row].angleDeg = v;
			applyCurrentConfig();
		});
	}
}

void GearAnimatorDialog::addMechanismNode(int typeIndex) {
	MechanismNodeRow r;
	r.typeIndex = std::clamp(typeIndex, 0, 4);
	if (r.typeIndex == 2) {
		r.teeth = 8;
	} else if (r.typeIndex == 3) {
		r.teeth = 40; // pulley size (acts like tooth count for ratios)
	} else {
		r.teeth = 20;
	}
	r.x = 0.0;
	r.y = 0.0;
	r.lock = false;
	mechanismNodes_.push_back(r);
	rebuildMechanismTables();
	if (mechanismNodesTable_) mechanismNodesTable_->selectRow(mechanismNodes_.size() - 1);
	applyCurrentConfig();
}

void GearAnimatorDialog::removeSelectedMechanismNode() {
	if (!mechanismNodesTable_) return;
	const int row = mechanismNodesTable_->currentRow();
	if (row < 0 || row >= mechanismNodes_.size()) return;
	mechanismNodes_.removeAt(row);
	// Drop edges referencing invalid indices.
	QVector<MechanismEdgeRow> kept;
	kept.reserve(mechanismEdges_.size());
	for (const auto &e : mechanismEdges_) {
		if (e.from == row || e.to == row) continue;
		MechanismEdgeRow e2 = e;
		if (e2.from > row) e2.from--;
		if (e2.to > row) e2.to--;
		kept.push_back(e2);
	}
	mechanismEdges_ = kept;
	rebuildMechanismTables();
	applyCurrentConfig();
}

void GearAnimatorDialog::addMechanismEdge(int typeIndex) {
	if (mechanismNodes_.size() < 2) {
		addMechanismNode(0);
		addMechanismNode(0);
	}
	MechanismEdgeRow e;
	e.typeIndex = std::clamp(typeIndex, 0, 5);
	e.from = 0;
	e.to = std::min(1, int(mechanismNodes_.size() - 1));
	e.angleDeg = 0.0;
	mechanismEdges_.push_back(e);
	rebuildMechanismTables();
	if (mechanismEdgesTable_) mechanismEdgesTable_->selectRow(mechanismEdges_.size() - 1);
	applyCurrentConfig();
}

void GearAnimatorDialog::removeSelectedMechanismEdge() {
	if (!mechanismEdgesTable_) return;
	const int row = mechanismEdgesTable_->currentRow();
	if (row < 0 || row >= mechanismEdges_.size()) return;
	mechanismEdges_.removeAt(row);
	rebuildMechanismTables();
	applyCurrentConfig();
}

void GearAnimatorDialog::setupSampleMechanism(int sampleIndex) {
	if (setupMode_ != SetupMode::MechanismBuilder) {
		return;
	}
	if (!animWidget_) {
		return;
	}

	mechanismNodes_.clear();
	mechanismEdges_.clear();
	if (sampleIndex == 0) {
		mechanismNodes_.push_back({0, 24, 0.0, 0.0, true});
		mechanismNodes_.push_back({0, 16, 0.0, 0.0, false});
		mechanismNodes_.push_back({0, 32, 0.0, 0.0, false});
		mechanismEdges_.push_back({0, 0, 1, 0.0});
		mechanismEdges_.push_back({0, 1, 2, 0.0});
	} else if (sampleIndex == 1) {
		mechanismNodes_.push_back({0, 20, 0.0, 0.0, true});
		mechanismNodes_.push_back({0, 40, 0.0, 0.0, false});
		mechanismNodes_.push_back({0, 30, 0.0, 0.0, false});
		mechanismEdges_.push_back({0, 0, 1, 0.0});
		mechanismEdges_.push_back({0, 0, 2, 120.0});
	} else if (sampleIndex == 2) {
		mechanismNodes_.push_back({1, 80, 0.0, 0.0, true});
		mechanismNodes_.push_back({0, 20, 0.0, 0.0, false});
		mechanismEdges_.push_back({1, 0, 1, 0.0});
	} else if (sampleIndex == 3) {
		// Belt drive: pulley 0 to pulley 1
		mechanismNodes_.push_back({3, 40, 0.0, 0.0, true});
		mechanismNodes_.push_back({3, 20, 0.0, 0.0, false});
		mechanismEdges_.push_back({4, 0, 1, 0.0});
	} else {
		// Ratchet: gear 0 drives ratchet 1 through one-way coupling
		mechanismNodes_.push_back({0, 24, 0.0, 0.0, true});
		mechanismNodes_.push_back({4, 24, 0.0, 0.0, false});
		mechanismEdges_.push_back({5, 0, 1, 0.0});
	}
	rebuildMechanismTables();
	applyCurrentConfig();
}

int GearAnimatorDialog::currentGearTrainTeeth(int gearIndex) const {
	if (gearTrainSelectedIndex_ < 0 || gearTrainSelectedIndex_ >= gearTrainSolutions_.size()) {
		return 0;
	}
	const auto &s = gearTrainSolutions_[gearTrainSelectedIndex_];
	switch (gearIndex) {
		case 1: return s.z1;
		case 2: return s.z2;
		case 3: return s.z3;
		case 4: return s.z4;
		default: return 0;
	}
}

void GearAnimatorDialog::recomputeGearTrainBranchDrivenTeeth(int rowIndex) {
	if (rowIndex < 0 || rowIndex >= gearTrainBranches_.size()) {
		return;
	}
	auto &br = gearTrainBranches_[rowIndex];
	const int sourceTeeth = currentGearTrainTeeth(br.sourceGear);
	const double reduction = std::max(1e-6, br.reduction);
	int driven = 0;
	if (sourceTeeth > 0) {
		driven = int(std::lround(double(sourceTeeth) * reduction));
		const int minTeeth = gearTrainMinTeethSpin_ ? std::max(6, gearTrainMinTeethSpin_->value()) : 6;
		const int maxTeeth = gearTrainMaxTeethSpin_ ? std::max(minTeeth, gearTrainMaxTeethSpin_->value()) : std::max(minTeeth, driven);
		driven = std::clamp(driven, minTeeth, maxTeeth);
	}
	br.drivenTeeth = driven;
	if (gearTrainBranchesTable_) {
		QTableWidgetItem *it = gearTrainBranchesTable_->item(rowIndex, 3);
		if (!it) {
			it = new QTableWidgetItem;
			it->setTextAlignment(Qt::AlignCenter);
			it->setFlags(it->flags() & ~Qt::ItemIsEditable);
			gearTrainBranchesTable_->setItem(rowIndex, 3, it);
		}
		it->setText((driven > 0) ? QString::number(driven) : QString("-"));
	}
}

void GearAnimatorDialog::rebuildGearTrainBranchesTable() {
	if (!gearTrainBranchesTable_) {
		return;
	}
	QSignalBlocker blocker(gearTrainBranchesTable_);
	gearTrainBranchesTable_->setRowCount(gearTrainBranches_.size());

	for (int i = 0; i < gearTrainBranches_.size(); ++i) {
		const auto &row = gearTrainBranches_[i];

		auto *sourceCombo = new QComboBox(gearTrainBranchesTable_);
		sourceCombo->addItem("G1", 1);
		sourceCombo->addItem("G2", 2);
		sourceCombo->addItem("G3", 3);
		sourceCombo->addItem("G4", 4);
		sourceCombo->setProperty("branchRow", i);
		{
			const int idx = sourceCombo->findData(row.sourceGear);
			if (idx >= 0) sourceCombo->setCurrentIndex(idx);
		}
		gearTrainBranchesTable_->setCellWidget(i, 0, sourceCombo);

		auto *reductionSpin = new QDoubleSpinBox(gearTrainBranchesTable_);
		reductionSpin->setDecimals(4);
		reductionSpin->setRange(0.01, 1000.0);
		reductionSpin->setSingleStep(0.1);
		reductionSpin->setValue(std::max(0.01, row.reduction));
		reductionSpin->setProperty("branchRow", i);
		gearTrainBranchesTable_->setCellWidget(i, 1, reductionSpin);

		auto *angleSpin = new QDoubleSpinBox(gearTrainBranchesTable_);
		angleSpin->setDecimals(1);
		angleSpin->setRange(-360.0, 360.0);
		angleSpin->setSingleStep(5.0);
		angleSpin->setValue(row.angleDeg);
		angleSpin->setProperty("branchRow", i);
		gearTrainBranchesTable_->setCellWidget(i, 2, angleSpin);

		auto *teethItem = new QTableWidgetItem;
		teethItem->setTextAlignment(Qt::AlignCenter);
		teethItem->setFlags(teethItem->flags() & ~Qt::ItemIsEditable);
		gearTrainBranchesTable_->setItem(i, 3, teethItem);

		connect(sourceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
				[this, sourceCombo](int) {
					const int r = sourceCombo->property("branchRow").toInt();
					if (r < 0 || r >= gearTrainBranches_.size()) return;
					gearTrainBranches_[r].sourceGear = sourceCombo->currentData().toInt();
					recomputeGearTrainBranchDrivenTeeth(r);
					applyCurrentConfig();
				});
		connect(reductionSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
				[this, reductionSpin](double v) {
					const int r = reductionSpin->property("branchRow").toInt();
					if (r < 0 || r >= gearTrainBranches_.size()) return;
					gearTrainBranches_[r].reduction = std::max(1e-6, v);
					recomputeGearTrainBranchDrivenTeeth(r);
					applyCurrentConfig();
				});
		connect(angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
				[this, angleSpin](double v) {
					const int r = angleSpin->property("branchRow").toInt();
					if (r < 0 || r >= gearTrainBranches_.size()) return;
					gearTrainBranches_[r].angleDeg = v;
					applyCurrentConfig();
				});

		recomputeGearTrainBranchDrivenTeeth(i);
	}
}

void GearAnimatorDialog::addGearTrainBranch() {
	GearTrainBranchRow row;
	row.sourceGear = 2;
	row.reduction = 2.0;
	row.angleDeg = 0.0;
	row.drivenTeeth = 0;
	gearTrainBranches_.push_back(row);
	rebuildGearTrainBranchesTable();
	if (gearTrainBranchesTable_) {
		gearTrainBranchesTable_->selectRow(gearTrainBranches_.size() - 1);
	}
	applyCurrentConfig();
}

void GearAnimatorDialog::removeSelectedGearTrainBranch() {
	if (!gearTrainBranchesTable_) {
		return;
	}
	const int row = gearTrainBranchesTable_->currentRow();
	if (row < 0 || row >= gearTrainBranches_.size()) {
		return;
	}
	gearTrainBranches_.removeAt(row);
	rebuildGearTrainBranchesTable();
	if (!gearTrainBranches_.isEmpty()) {
		gearTrainBranchesTable_->selectRow(std::min(row, int(gearTrainBranches_.size()) - 1));
	}
	applyCurrentConfig();
}

void GearAnimatorDialog::setupGearPair(int teeth1, int teeth2, double moduleMm, double pressureAngleDeg) {
	setupMode_ = SetupMode::TwoExternalGears;
	if (setupModeCombo_) {
		setupModeCombo_->setCurrentIndex(0);
	}
	gear1TeethSpin_->setValue(teeth1);
	gear2TeethSpin_->setValue(teeth2);
	moduleSpin_->setValue(moduleMm);
	pressureAngleSpin_->setValue(pressureAngleDeg);
	updateModeLabels();
	applyCurrentConfig();
}

void GearAnimatorDialog::setupInternalGear(int ringTeeth, int pinionTeeth, double moduleMm, double pressureAngleDeg) {
	setupMode_ = SetupMode::InternalAndPinion;
	if (setupModeCombo_) {
		setupModeCombo_->setCurrentIndex(1);
	}
	gear1TeethSpin_->setValue(ringTeeth);
	gear2TeethSpin_->setValue(pinionTeeth);
	moduleSpin_->setValue(moduleMm);
	pressureAngleSpin_->setValue(pressureAngleDeg);
	updateModeLabels();
	applyCurrentConfig();
}

void GearAnimatorDialog::setupRackPinion(int pinionTeeth, int rackModule, double moduleMm, double pressureAngleDeg) {
	setupMode_ = SetupMode::RackAndPinion;
	if (setupModeCombo_) {
		setupModeCombo_->setCurrentIndex(2);
	}
	gear1TeethSpin_->setValue(pinionTeeth);
	gear2TeethSpin_->setValue(rackModule);
	moduleSpin_->setValue(moduleMm);
	pressureAngleSpin_->setValue(pressureAngleDeg);
	updateModeLabels();
	applyCurrentConfig();
}

void GearAnimatorDialog::onGear1TeethChanged(int value) {
	Q_UNUSED(value);
	applyCurrentConfig();
}

void GearAnimatorDialog::onGear2TeethChanged(int value) {
	Q_UNUSED(value);
	applyCurrentConfig();
}

void GearAnimatorDialog::onModuleChanged(double value) {
	Q_UNUSED(value);
	applyCurrentConfig();
}

void GearAnimatorDialog::onPressureAngleChanged(double value) {
	Q_UNUSED(value);
	applyCurrentConfig();
}

void GearAnimatorDialog::onSetupModeChanged(int index) {
	const int data = setupModeCombo_->itemData(index).toInt();
	setupMode_ = SetupMode(data);
	if (setupMode_ != SetupMode::GearTrainSolver) {
		lastSetupMode_ = setupMode_;
	}
	updateModeLabels();
	if (setupMode_ == SetupMode::GearTrainSolver) {
		recomputeGearTrainSolutions();
	} else if (setupMode_ == SetupMode::MechanismBuilder) {
		setupSampleMechanism(mechanismSampleIndex_);
	}
	applyCurrentConfig();
}

void GearAnimatorDialog::onUseConfigurationClicked() {
	GeneratorTarget target = GeneratorTarget::GearPair;
	if (setupMode_ == SetupMode::GearTrainSolver) {
		target = GeneratorTarget::GearTrain;
	} else if (setupMode_ == SetupMode::InternalAndPinion) {
		target = GeneratorTarget::InternalGearPinion;
	} else if (setupMode_ == SetupMode::RackAndPinion) {
		target = GeneratorTarget::RackPinion;
	} else if (setupMode_ == SetupMode::Planetary) {
		target = GeneratorTarget::Planetary;
	} else if (setupMode_ == SetupMode::PulleyBelt || setupMode_ == SetupMode::Ratchet) {
		target = GeneratorTarget::Mechanism;
	} else if (setupMode_ == SetupMode::HelicalPair) {
		target = GeneratorTarget::HelicalPair;
	} else if (setupMode_ == SetupMode::BevelPair) {
		target = GeneratorTarget::BevelPair;
	} else if (setupMode_ == SetupMode::WormGear) {
		target = GeneratorTarget::WormGear;
	}

	QVariantMap payload;
	payload.insert(QStringLiteral("teeth1"), gear1TeethSpin_->value());
	payload.insert(QStringLiteral("teeth2"), gear2TeethSpin_->value());
	payload.insert(QStringLiteral("planetCount"), planetCountSpin_ ? planetCountSpin_->value() : 1);
	payload.insert(QStringLiteral("moduleMm"), moduleSpin_->value());
	payload.insert(QStringLiteral("pressureAngleDeg"), pressureAngleSpin_->value());
	payload.insert(QStringLiteral("backlashMm"), backlashSpin_->value());
	payload.insert(QStringLiteral("clearanceMm"), clearanceSpin_->value());
	payload.insert(QStringLiteral("kerfMm"), kerfSpin_->value());
	payload.insert(QStringLiteral("groupOutput"), groupOutputCheck_ ? groupOutputCheck_->isChecked() : true);
	if (setupMode_ == SetupMode::PulleyBelt) {
		payload.insert(QStringLiteral("mechanism.kind"), QStringLiteral("pulleyBelt"));
	} else if (setupMode_ == SetupMode::Ratchet) {
		payload.insert(QStringLiteral("mechanism.kind"), QStringLiteral("ratchet"));
	}

	auto addGearPayload = [&](const QString &prefix,
			QDoubleSpinBox *boreSpin,
			QComboBox *boreShapeCombo,
			QDoubleSpinBox *dFlatSpin,
			QCheckBox *keyEnableCheck,
			QDoubleSpinBox *keyWidthSpin,
			QDoubleSpinBox *keyDepthSpin,
			QDoubleSpinBox *keyAngleSpin,
			QCheckBox *hubEnableCheck,
			QDoubleSpinBox *hubDiaSpin,
			QCheckBox *holesEnableCheck,
			QSpinBox *holesCountSpin,
			QDoubleSpinBox *holesBcdSpin,
			QDoubleSpinBox *holesDiaSpin,
			QCheckBox *slotsEnableCheck,
			QSpinBox *slotsCountSpin,
			QDoubleSpinBox *slotsWidthSpin,
			QCheckBox *solidSpokesEnableCheck,
			QSpinBox *solidSpokesCountSpin,
			QDoubleSpinBox *solidSpokesWidthSpin) {
		payload.insert(prefix + QStringLiteral("boreMm"), boreSpin ? boreSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("boreShape"), boreShapeCombo ? boreShapeCombo->currentIndex() : 0);
		payload.insert(prefix + QStringLiteral("dFlatOffsetMm"), dFlatSpin ? dFlatSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("keywayEnabled"), keyEnableCheck ? keyEnableCheck->isChecked() : false);
		payload.insert(prefix + QStringLiteral("keyWidthMm"), keyWidthSpin ? keyWidthSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("keyDepthMm"), keyDepthSpin ? keyDepthSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("keyAngleDeg"), keyAngleSpin ? keyAngleSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("hubEnabled"), hubEnableCheck ? hubEnableCheck->isChecked() : false);
		payload.insert(prefix + QStringLiteral("hubOuterMm"), hubDiaSpin ? hubDiaSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("holesEnabled"), holesEnableCheck ? holesEnableCheck->isChecked() : false);
		payload.insert(prefix + QStringLiteral("holesCount"), holesCountSpin ? holesCountSpin->value() : 0);
		payload.insert(prefix + QStringLiteral("holesBcdMm"), holesBcdSpin ? holesBcdSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("holesDiaMm"), holesDiaSpin ? holesDiaSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("slotsEnabled"), slotsEnableCheck ? slotsEnableCheck->isChecked() : false);
		payload.insert(prefix + QStringLiteral("slotsCount"), slotsCountSpin ? slotsCountSpin->value() : 0);
		payload.insert(prefix + QStringLiteral("slotsWidthMm"), slotsWidthSpin ? slotsWidthSpin->value() : 0.0);
		payload.insert(prefix + QStringLiteral("solidSpokesEnabled"), solidSpokesEnableCheck ? solidSpokesEnableCheck->isChecked() : false);
		payload.insert(prefix + QStringLiteral("solidSpokesCount"), solidSpokesCountSpin ? solidSpokesCountSpin->value() : 0);
		payload.insert(prefix + QStringLiteral("solidSpokesWidthMm"), solidSpokesWidthSpin ? solidSpokesWidthSpin->value() : 0.0);
	};

	addGearPayload(QStringLiteral("gearA."),
		gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
		gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
		gearAHubEnableCheck_, gearAHubDiameterSpin_,
		gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
		gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
		gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

	addGearPayload(QStringLiteral("gearB."),
		gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
		gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
		gearBHubEnableCheck_, gearBHubDiameterSpin_,
		gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
		gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
		gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);

	addGearPayload(QStringLiteral("gearC."),
		gearCBoreSpin_, gearCBoreShapeCombo_, gearCDFlatSpin_,
		gearCKeyEnableCheck_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_,
		gearCHubEnableCheck_, gearCHubDiameterSpin_,
		gearCHolesEnableCheck_, gearCHolesCountSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_,
		gearCSpokesEnableCheck_, gearCSpokesCountSpin_, gearCSpokesWidthSpin_,
		gearCSolidSpokesEnableCheck_, gearCSolidSpokesCountSpin_, gearCSolidSpokesWidthSpin_);

	payload.insert(QStringLiteral("rack.holesEnabled"), rackHolesEnableCheck_ ? rackHolesEnableCheck_->isChecked() : false);
	payload.insert(QStringLiteral("rack.holesCount"), rackHolesCountSpin_ ? rackHolesCountSpin_->value() : 0);
	payload.insert(QStringLiteral("rack.holeDiaMm"), rackHolesDiaSpin_ ? rackHolesDiaSpin_->value() : 0.0);
	payload.insert(QStringLiteral("rack.edgeOffsetMm"), rackHolesEdgeSpin_ ? rackHolesEdgeSpin_->value() : 0.0);
	payload.insert(QStringLiteral("rack.heightMm"), rackHeightSpin_ ? rackHeightSpin_->value() : 20.0);

	if (setupMode_ == SetupMode::GearTrainSolver && gearTrainSelectedIndex_ >= 0 && gearTrainSelectedIndex_ < gearTrainSolutions_.size()) {
		const auto &s = gearTrainSolutions_[gearTrainSelectedIndex_];
		payload.insert(QStringLiteral("train.z1"), s.z1);
		payload.insert(QStringLiteral("train.z2"), s.z2);
		payload.insert(QStringLiteral("train.z3"), s.z3);
		payload.insert(QStringLiteral("train.z4"), s.z4);
		payload.insert(QStringLiteral("train.stage2OffsetYmm"),
			(gearTrainLayerOffsetCheck_ && gearTrainLayerOffsetCheck_->isChecked())
				? (gearTrainLayerOffsetSpin_ ? gearTrainLayerOffsetSpin_->value() : 0.0)
				: 0.0);
		payload.insert(QStringLiteral("train.branchCount"), gearTrainBranches_.size());
		for (int i = 0; i < gearTrainBranches_.size(); ++i) {
			const auto &br = gearTrainBranches_[i];
			payload.insert(QString("train.branch%1.source").arg(i), br.sourceGear);
			payload.insert(QString("train.branch%1.angleDeg").arg(i), br.angleDeg);
			payload.insert(QString("train.branch%1.drivenTeeth").arg(i), br.drivenTeeth);
			payload.insert(QString("train.branch%1.reduction").arg(i), br.reduction);
		}
	}

	emit requestApplyToCanvas(target, payload);
}

void GearAnimatorDialog::onPlayClicked() {
	animWidget_->startAnimation();
}

void GearAnimatorDialog::onPauseClicked() {
	animWidget_->stopAnimation();
}

void GearAnimatorDialog::recomputeGearTrainSolutions() {
	if (!gearTrainTargetRatioSpin_ || !gearTrainMinTeethSpin_ || !gearTrainMaxTeethSpin_ || !gearTrainStagesCombo_ || !gearTrainSolutionsTable_) {
		return;
	}
	if (setupMode_ != SetupMode::GearTrainSolver) {
		return;
	}

	const double target = std::max(1e-6, gearTrainTargetRatioSpin_->value());
	int minTeeth = std::max(6, gearTrainMinTeethSpin_->value());
	int maxTeeth = std::max(6, gearTrainMaxTeethSpin_->value());
	if (minTeeth > maxTeeth) {
		std::swap(minTeeth, maxTeeth);
		QSignalBlocker b1(gearTrainMinTeethSpin_);
		QSignalBlocker b2(gearTrainMaxTeethSpin_);
		gearTrainMinTeethSpin_->setValue(minTeeth);
		gearTrainMaxTeethSpin_->setValue(maxTeeth);
	}
	const int stages = gearTrainStagesCombo_->currentData().toInt();

	const QVector<helical_gears::GearTrainSolution> sols = helical_gears::solveGearTrain(target, minTeeth, maxTeeth, stages);
	gearTrainSolutions_.clear();
	gearTrainSolutionsTable_->setRowCount(0);
	gearTrainSelectedIndex_ = -1;

	gearTrainSolutionsTable_->setRowCount(sols.size());
	for (int i = 0; i < sols.size(); ++i) {
		const auto &s = sols[i];
		GearTrainSolutionRow row;
		row.z1 = s.gear1Teeth;
		row.z2 = s.gear2Teeth;
		row.z3 = s.gear3Teeth;
		row.z4 = s.gear4Teeth;
		row.ratio = s.actualRatio;
		row.error = s.error;
		gearTrainSolutions_.push_back(row);

		auto setItem = [&](int col, const QString &text) {
			auto *it = new QTableWidgetItem(text);
			it->setTextAlignment(Qt::AlignCenter);
			gearTrainSolutionsTable_->setItem(i, col, it);
		};
		setItem(0, QString::number(row.z1));
		setItem(1, QString::number(row.z2));
		setItem(2, (row.z3 > 0) ? QString::number(row.z3) : QString("-"));
		setItem(3, (row.z4 > 0) ? QString::number(row.z4) : QString("-"));
		setItem(4, QString::number(row.ratio, 'f', 4));
		setItem(5, QString::number(row.error, 'f', 6));
		setItem(6, (row.z3 > 0 && row.z4 > 0) ? QString("2") : QString("1"));
	}

	if (gearTrainStatusLabel_) {
		if (gearTrainSolutions_.isEmpty()) {
			gearTrainStatusLabel_->setText("No solutions found (tolerance: 0.1%).");
		} else {
			gearTrainStatusLabel_->setText(QString("%1 solution(s) found.").arg(gearTrainSolutions_.size()));
		}
	}

	if (!gearTrainSolutions_.isEmpty()) {
		QSignalBlocker blocker(gearTrainSolutionsTable_);
		gearTrainSolutionsTable_->selectRow(0);
	}
	// Apply preview for the current selection.
	syncGearTrainPreviewFromSelection();
}

void GearAnimatorDialog::syncGearTrainPreviewFromSelection() {
	if (setupMode_ != SetupMode::GearTrainSolver) {
		return;
	}
	if (!gearTrainSolutionsTable_) {
		return;
	}

	int row = gearTrainSolutionsTable_->currentRow();
	if (row < 0 && !gearTrainSolutions_.isEmpty()) {
		row = 0;
		QSignalBlocker blocker(gearTrainSolutionsTable_);
		gearTrainSolutionsTable_->selectRow(0);
	}
	if (row < 0 || row >= gearTrainSolutions_.size()) {
		gearTrainSelectedIndex_ = -1;
		applyCurrentConfig();
		return;
	}

	gearTrainSelectedIndex_ = row;
	const auto &s = gearTrainSolutions_[row];
	// Mirror G1/G2 teeth in the standard spins for visibility (disabled in train mode).
	if (gear1TeethSpin_ && gear2TeethSpin_) {
		QSignalBlocker b1(gear1TeethSpin_);
		QSignalBlocker b2(gear2TeethSpin_);
		gear1TeethSpin_->setValue(s.z1);
		gear2TeethSpin_->setValue(s.z2);
	}
	// Recompute any branch derived teeth when the source train changes.
	for (int i = 0; i < gearTrainBranches_.size(); ++i) {
		recomputeGearTrainBranchDrivenTeeth(i);
	}
	applyCurrentConfig();
}

void GearAnimatorDialog::onSpeedChanged(double rpm) {
	animWidget_->setAnimationSpeed(rpm);
}

void GearAnimatorDialog::onShowOption(int state) {
	animWidget_->setShowPitchCircles(pitchCirclesCheck_->isChecked());
	animWidget_->setShowBaseCircles(baseCirclesCheck_->isChecked());
	animWidget_->setShowTrueInvolutes(involutesCheck_->isChecked());
	animWidget_->setShowContactPoints(contactPointsCheck_->isChecked());
	animWidget_->setShowCenterMarkers(centerMarkersCheck_ && centerMarkersCheck_->isChecked());
}

void GearAnimatorDialog::applyCurrentConfig() {
	if (setupMode_ != SetupMode::GearTrainSolver) {
		animWidget_->clearGearTrainConfig();
	}
	if (setupMode_ != SetupMode::MechanismBuilder) {
		animWidget_->clearMechanismConfig();
	}

	const int z1 = gear1TeethSpin_->value();
	const int z2 = gear2TeethSpin_->value();
	const double m = moduleSpin_->value();
	const double pa = pressureAngleSpin_->value();

	GearAnimationWidget::GearConfig gearA, gearB, gearC;
	auto applyOptions = [&](GearAnimationWidget::GearConfig &gear,
			QDoubleSpinBox *boreSpin,
			QComboBox *boreShapeCombo,
			QDoubleSpinBox *dFlatSpin,
			QCheckBox *keyEnableCheck,
			QDoubleSpinBox *keyWidthSpin,
			QDoubleSpinBox *keyDepthSpin,
			QDoubleSpinBox *keyAngleSpin,
			QCheckBox *hubEnableCheck,
			QDoubleSpinBox *hubDiaSpin,
			QCheckBox *holesEnableCheck,
			QSpinBox *holesCountSpin,
			QDoubleSpinBox *holesBcdSpin,
			QDoubleSpinBox *holesDiaSpin,
			QCheckBox *slotsEnableCheck,
			QSpinBox *slotsCountSpin,
			QDoubleSpinBox *slotsWidthSpin,
			QCheckBox *solidSpokesEnableCheck,
			QSpinBox *solidSpokesCountSpin,
			QDoubleSpinBox *solidSpokesWidthSpin) {
		gear.boreMm = boreSpin ? boreSpin->value() : 0.0;
		gear.boreShape = (boreShapeCombo && boreShapeCombo->currentIndex() == 1)
			? GearAnimationWidget::BoreShape::DFlat : GearAnimationWidget::BoreShape::Round;
		gear.dFlatOffsetMm = dFlatSpin ? dFlatSpin->value() : 0.0;
		gear.keywayEnabled = keyEnableCheck ? keyEnableCheck->isChecked() : false;
		gear.keyWidthMm = keyWidthSpin ? keyWidthSpin->value() : 0.0;
		gear.keyDepthMm = keyDepthSpin ? keyDepthSpin->value() : 0.0;
		gear.keyAngleDeg = keyAngleSpin ? keyAngleSpin->value() : 0.0;
		gear.hubEnabled = hubEnableCheck ? hubEnableCheck->isChecked() : false;
		gear.hubOuterMm = hubDiaSpin ? hubDiaSpin->value() : 0.0;
		gear.holesEnabled = holesEnableCheck ? holesEnableCheck->isChecked() : false;
		gear.holesCount = holesCountSpin ? holesCountSpin->value() : 0;
		gear.holesBcdMm = holesBcdSpin ? holesBcdSpin->value() : 0.0;
		gear.holesDiaMm = holesDiaSpin ? holesDiaSpin->value() : 0.0;
		gear.slotsEnabled = slotsEnableCheck ? slotsEnableCheck->isChecked() : false;
		gear.slotsCount = slotsCountSpin ? slotsCountSpin->value() : 0;
		gear.slotsWidthMm = slotsWidthSpin ? slotsWidthSpin->value() : 0.0;
		gear.solidSpokesEnabled = solidSpokesEnableCheck ? solidSpokesEnableCheck->isChecked() : false;
		gear.solidSpokesCount = solidSpokesCountSpin ? solidSpokesCountSpin->value() : 0;
		gear.solidSpokesWidthMm = solidSpokesWidthSpin ? solidSpokesWidthSpin->value() : 0.0;
	};
	bool useGearC = false;
	if (setupMode_ == SetupMode::GearTrainSolver) {
		GearAnimationWidget::GearConfig baseA, baseB, baseC;
		baseA.type = GearAnimationWidget::GearType::External;
		baseA.moduleMm = m;
		baseA.pressureAngleDeg = pa;
		applyOptions(baseA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		baseB.type = GearAnimationWidget::GearType::External;
		baseB.moduleMm = m;
		baseB.pressureAngleDeg = pa;
		applyOptions(baseB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);

		baseC.type = GearAnimationWidget::GearType::External;
		baseC.moduleMm = m;
		baseC.pressureAngleDeg = pa;
		applyOptions(baseC,
			gearCBoreSpin_, gearCBoreShapeCombo_, gearCDFlatSpin_,
			gearCKeyEnableCheck_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_,
			gearCHubEnableCheck_, gearCHubDiameterSpin_,
			gearCHolesEnableCheck_, gearCHolesCountSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_,
			gearCSpokesEnableCheck_, gearCSpokesCountSpin_, gearCSpokesWidthSpin_,
			gearCSolidSpokesEnableCheck_, gearCSolidSpokesCountSpin_, gearCSolidSpokesWidthSpin_);

		if (gearTrainSelectedIndex_ < 0 || gearTrainSelectedIndex_ >= gearTrainSolutions_.size()) {
			animWidget_->clearGearTrainConfig();
			updateGearInfo();
			return;
		}
		const auto &s = gearTrainSolutions_[gearTrainSelectedIndex_];
		GearAnimationWidget::GearTrainConfig train;
		train.gear1 = baseA;
		train.gear2 = baseB;
		// Stage 2 uses Gear C options (applies cleanly to both G3/G4).
		train.gear3 = baseC;
		train.gear4 = baseC;
		train.gear1.teeth = std::max(6, s.z1);
		train.gear2.teeth = std::max(6, s.z2);
		train.gear3.teeth = s.z3;
		train.gear4.teeth = s.z4;
		train.stage2OffsetYmm = 0.0;
		if (gearTrainLayerOffsetCheck_ && gearTrainLayerOffsetCheck_->isChecked()) {
			if (gearTrainLayerOffsetAutoCheck_ && gearTrainLayerOffsetAutoCheck_->isChecked()) {
				// Safe visual-only offset based on approximate outer radii.
				const double mod = std::max(0.01, moduleSpin_ ? moduleSpin_->value() : 2.0);
				auto approxOuterR = [&](int teeth) {
					const int z = std::max(1, teeth);
					const double rp = 0.5 * mod * double(z);
					return rp + mod; // addendum ~= 1*m
				};
				const double r12 = std::max(approxOuterR(s.z1), approxOuterR(s.z2));
				const double r34 = std::max(approxOuterR(std::max(1, s.z3)), approxOuterR(std::max(1, s.z4)));
				const double margin = std::max(8.0, 2.0 * mod);
				train.stage2OffsetYmm = r12 + r34 + margin;
				if (gearTrainLayerOffsetSpin_) {
					QSignalBlocker b(gearTrainLayerOffsetSpin_);
					gearTrainLayerOffsetSpin_->setValue(train.stage2OffsetYmm);
				}
			} else {
				train.stage2OffsetYmm = gearTrainLayerOffsetSpin_ ? gearTrainLayerOffsetSpin_->value() : 0.0;
			}
		}
		if (train.gear3.teeth <= 0 || train.gear4.teeth <= 0) {
			train.gear3.teeth = 0;
			train.gear4.teeth = 0;
			train.stage2OffsetYmm = 0.0;
		}
		train.branches.clear();
		for (int i = 0; i < gearTrainBranches_.size(); ++i) {
			const auto &brRow = gearTrainBranches_[i];
			const int sourceTeeth = currentGearTrainTeeth(brRow.sourceGear);
			if (sourceTeeth <= 0) continue;
			if (brRow.drivenTeeth <= 0) continue;
			GearAnimationWidget::GearTrainConfig::Branch br;
			switch (brRow.sourceGear) {
				case 1: br.source = GearAnimationWidget::GearTrainConfig::Branch::SourceGear::G1; break;
				case 2: br.source = GearAnimationWidget::GearTrainConfig::Branch::SourceGear::G2; break;
				case 3: br.source = GearAnimationWidget::GearTrainConfig::Branch::SourceGear::G3; break;
				case 4: br.source = GearAnimationWidget::GearTrainConfig::Branch::SourceGear::G4; break;
				default: br.source = GearAnimationWidget::GearTrainConfig::Branch::SourceGear::G2; break;
			}
			br.driven = baseC;
			br.driven.type = GearAnimationWidget::GearType::External;
			br.driven.moduleMm = m;
			br.driven.pressureAngleDeg = pa;
			br.driven.teeth = brRow.drivenTeeth;
			br.angleDeg = brRow.angleDeg;
			train.branches.push_back(br);
		}
		animWidget_->setGearTrainConfig(train);
		updateGearInfo();
		return;
	}
	if (setupMode_ == SetupMode::PulleyBelt) {
		GearAnimationWidget::GearConfig baseA;
		baseA.type = GearAnimationWidget::GearType::External;
		baseA.moduleMm = m;
		baseA.pressureAngleDeg = pa;
		applyOptions(baseA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);
		GearAnimationWidget::GearConfig baseB = baseA;
		applyOptions(baseB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);

		GearAnimationWidget::MechanismConfig mech;
		mech.autoLayout = true;
		mech.driveNode = 0;
		GearAnimationWidget::MechanismConfig::Node a;
		a.type = GearAnimationWidget::MechanismConfig::NodeType::Pulley;
		a.gear = baseA;
		a.gear.teeth = std::max(1, z1);
		a.lockPosition = true;
		a.x = 0.0;
		a.y = 0.0;
		GearAnimationWidget::MechanismConfig::Node b;
		b.type = GearAnimationWidget::MechanismConfig::NodeType::Pulley;
		b.gear = baseB;
		b.gear.teeth = std::max(1, z2);
		b.lockPosition = false;
		b.x = 0.0;
		b.y = 0.0;
		mech.nodes = {a, b};
		mech.edges = { { GearAnimationWidget::MechanismConfig::EdgeType::Belt, 0, 1, 0.0 } };

		animWidget_->clearGearTrainConfig();
		animWidget_->clearGearC();
		animWidget_->setMechanismConfig(mech);
		updateGearInfo();
		return;
	}
	if (setupMode_ == SetupMode::Ratchet) {
		GearAnimationWidget::GearConfig base;
		base.type = GearAnimationWidget::GearType::External;
		base.moduleMm = m;
		base.pressureAngleDeg = pa;
		applyOptions(base,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		GearAnimationWidget::MechanismConfig mech;
		mech.autoLayout = true;
		mech.driveNode = 0;
		GearAnimationWidget::MechanismConfig::Node driver;
		driver.type = GearAnimationWidget::MechanismConfig::NodeType::Gear;
		driver.gear = base;
		driver.gear.teeth = std::max(6, z1);
		driver.lockPosition = true;
		driver.x = 0.0;
		driver.y = 0.0;
		GearAnimationWidget::MechanismConfig::Node rat;
		rat.type = GearAnimationWidget::MechanismConfig::NodeType::Ratchet;
		rat.gear = base;
		rat.gear.teeth = std::max(6, z2);
		rat.lockPosition = false;
		rat.x = 0.0;
		rat.y = 0.0;
		mech.nodes = {driver, rat};
		mech.edges = { { GearAnimationWidget::MechanismConfig::EdgeType::OneWayCouple, 0, 1, 0.0 } };

		animWidget_->clearGearTrainConfig();
		animWidget_->clearGearC();
		animWidget_->setMechanismConfig(mech);
		updateGearInfo();
		return;
	}
	if (setupMode_ == SetupMode::MechanismBuilder) {
		GearAnimationWidget::GearConfig base;
		base.type = GearAnimationWidget::GearType::External;
		base.moduleMm = m;
		base.pressureAngleDeg = pa;
		applyOptions(base,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		GearAnimationWidget::MechanismConfig mech;
		mech.autoLayout = mechanismAutoLayoutCheck_ ? mechanismAutoLayoutCheck_->isChecked() : true;
		mech.driveNode = 0;
		mech.nodes.clear();
		mech.edges.clear();

		mech.nodes.reserve(mechanismNodes_.size());
		for (const auto &r : mechanismNodes_) {
			GearAnimationWidget::MechanismConfig::Node n;
			GearAnimationWidget::GearConfig g = base;
			g.teeth = std::max(1, r.teeth);
			switch (r.typeIndex) {
				case 1:
					g.type = GearAnimationWidget::GearType::Internal;
					n.type = GearAnimationWidget::MechanismConfig::NodeType::Gear;
					break;
				case 2:
					g.type = GearAnimationWidget::GearType::Rack;
					n.type = GearAnimationWidget::MechanismConfig::NodeType::Rack;
					break;
				case 3:
					g.type = GearAnimationWidget::GearType::External;
					n.type = GearAnimationWidget::MechanismConfig::NodeType::Pulley;
					break;
				case 4:
					g.type = GearAnimationWidget::GearType::External;
					n.type = GearAnimationWidget::MechanismConfig::NodeType::Ratchet;
					break;
				case 0:
				default:
					g.type = GearAnimationWidget::GearType::External;
					n.type = GearAnimationWidget::MechanismConfig::NodeType::Gear;
					break;
			}
			n.gear = g;
			n.lockPosition = r.lock;
			n.x = r.x;
			n.y = r.y;
			mech.nodes.push_back(n);
		}

		const int nodeCount = mech.nodes.size();
		mech.edges.reserve(mechanismEdges_.size());
		for (const auto &e : mechanismEdges_) {
			if (nodeCount <= 0) break;
			const int from = e.from;
			const int to = e.to;
			if (from < 0 || from >= nodeCount) continue;
			if (to < 0 || to >= nodeCount) continue;
			if (from == to) continue;
			GearAnimationWidget::MechanismConfig::Edge edge;
			switch (e.typeIndex) {
				case 1: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::InternalMesh; break;
				case 2: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::RigidCouple; break;
				case 3: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::RackPinion; break;
				case 4: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::Belt; break;
				case 5: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::OneWayCouple; break;
				case 0:
				default: edge.type = GearAnimationWidget::MechanismConfig::EdgeType::ExternalMesh; break;
			}
			edge.from = from;
			edge.to = to;
			edge.angleDeg = e.angleDeg;
			mech.edges.push_back(edge);
		}

		animWidget_->clearGearTrainConfig();
		animWidget_->clearGearC();
		animWidget_->setMechanismConfig(mech);
		updateGearInfo();
		return;
	}

	if (setupMode_ == SetupMode::TwoExternalGears) {
		gearA.type = GearAnimationWidget::GearType::External;
		gearA.teeth = z1;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::External;
		gearB.teeth = z2;
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		applyOptions(gearB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);
	} else if (setupMode_ == SetupMode::InternalAndPinion) {
		gearA.type = GearAnimationWidget::GearType::Internal;
		gearA.teeth = z1;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::External;
		gearB.teeth = z2;
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		gearB.posX = 0.5 * m * (z1 - z2);
		gearB.posY = 0.0;
		applyOptions(gearB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);
	} else if (setupMode_ == SetupMode::Planetary) {
		const int planetCount = planetCountSpin_ ? planetCountSpin_->value() : 1;
		const PlanetarySolveResult solved = solvePlanetary(z1, z2, planetCount);
		const int ringTeeth = solved.ringTeeth;
		const int sunTeeth = solved.sunTeeth;
		const int planetTeeth = solved.planetTeeth;

		gearA.type = GearAnimationWidget::GearType::Internal;
		gearA.teeth = ringTeeth;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::External;
		gearB.teeth = planetTeeth;
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		applyOptions(gearB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);

		gearC.type = GearAnimationWidget::GearType::External;
		gearC.teeth = sunTeeth;
		gearC.moduleMm = m;
		gearC.pressureAngleDeg = pa;
		applyOptions(gearC,
			gearCBoreSpin_, gearCBoreShapeCombo_, gearCDFlatSpin_,
			gearCKeyEnableCheck_, gearCKeyWidthSpin_, gearCKeyDepthSpin_, gearCKeyAngleSpin_,
			gearCHubEnableCheck_, gearCHubDiameterSpin_,
			gearCHolesEnableCheck_, gearCHolesCountSpin_, gearCHolesBcdSpin_, gearCHolesDiaSpin_,
			gearCSpokesEnableCheck_, gearCSpokesCountSpin_, gearCSpokesWidthSpin_,
			gearCSolidSpokesEnableCheck_, gearCSolidSpokesCountSpin_, gearCSolidSpokesWidthSpin_);
		useGearC = true;
	} else if (setupMode_ == SetupMode::HelicalPair || setupMode_ == SetupMode::BevelPair) {
		gearA.type = GearAnimationWidget::GearType::External;
		gearA.teeth = z1;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::External;
		gearB.teeth = z2;
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		applyOptions(gearB,
			gearBBoreSpin_, gearBBoreShapeCombo_, gearBDFlatSpin_,
			gearBKeyEnableCheck_, gearBKeyWidthSpin_, gearBKeyDepthSpin_, gearBKeyAngleSpin_,
			gearBHubEnableCheck_, gearBHubDiameterSpin_,
			gearBHolesEnableCheck_, gearBHolesCountSpin_, gearBHolesBcdSpin_, gearBHolesDiaSpin_,
			gearBSpokesEnableCheck_, gearBSpokesCountSpin_, gearBSpokesWidthSpin_,
			gearBSolidSpokesEnableCheck_, gearBSolidSpokesCountSpin_, gearBSolidSpokesWidthSpin_);
	} else if (setupMode_ == SetupMode::WormGear) {
		gearA.type = GearAnimationWidget::GearType::External;
		gearA.teeth = z1;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::Rack;
		gearB.teeth = std::max(6, z2 * 6);
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		gearB.posX = 0.0;
		gearB.posY = -0.5 * m * z1 - 5.0;
		gearB.rackHolesEnabled = rackHolesEnableCheck_ ? rackHolesEnableCheck_->isChecked() : false;
		gearB.rackHolesCount = rackHolesCountSpin_ ? rackHolesCountSpin_->value() : 0;
		gearB.rackHoleDiaMm = rackHolesDiaSpin_ ? rackHolesDiaSpin_->value() : 0.0;
		gearB.rackEdgeOffsetMm = rackHolesEdgeSpin_ ? rackHolesEdgeSpin_->value() : 0.0;
		gearB.rackHeightMm = rackHeightSpin_ ? rackHeightSpin_->value() : gearB.rackHeightMm;
	} else {
		gearA.type = GearAnimationWidget::GearType::External;
		gearA.teeth = z1;
		gearA.moduleMm = m;
		gearA.pressureAngleDeg = pa;
		applyOptions(gearA,
			gearABoreSpin_, gearABoreShapeCombo_, gearADFlatSpin_,
			gearAKeyEnableCheck_, gearAKeyWidthSpin_, gearAKeyDepthSpin_, gearAKeyAngleSpin_,
			gearAHubEnableCheck_, gearAHubDiameterSpin_,
			gearAHolesEnableCheck_, gearAHolesCountSpin_, gearAHolesBcdSpin_, gearAHolesDiaSpin_,
			gearASpokesEnableCheck_, gearASpokesCountSpin_, gearASpokesWidthSpin_,
			gearASolidSpokesEnableCheck_, gearASolidSpokesCountSpin_, gearASolidSpokesWidthSpin_);

		gearB.type = GearAnimationWidget::GearType::Rack;
		gearB.teeth = z2;  // Used as rack length factor
		gearB.moduleMm = m;
		gearB.pressureAngleDeg = pa;
		gearB.posX = 0.0;
		gearB.posY = -0.5 * m * z1 - 5.0;
		gearB.rackHolesEnabled = rackHolesEnableCheck_ ? rackHolesEnableCheck_->isChecked() : false;
		gearB.rackHolesCount = rackHolesCountSpin_ ? rackHolesCountSpin_->value() : 0;
		gearB.rackHoleDiaMm = rackHolesDiaSpin_ ? rackHolesDiaSpin_->value() : 0.0;
		gearB.rackEdgeOffsetMm = rackHolesEdgeSpin_ ? rackHolesEdgeSpin_->value() : 0.0;
		gearB.rackHeightMm = rackHeightSpin_ ? rackHeightSpin_->value() : gearB.rackHeightMm;
	}

	animWidget_->setGearA(gearA);
	animWidget_->setGearB(gearB);
	if (useGearC) {
		animWidget_->setGearC(gearC);
	} else {
		animWidget_->clearGearC();
	}
	if (setupMode_ == SetupMode::Planetary && planetCountSpin_) {
		const int desired = planetCountSpin_->value();
		const PlanetarySolveResult solved = solvePlanetary(gear1TeethSpin_->value(), gear2TeethSpin_->value(), desired);
		if (solved.countAdjusted && solved.planetCount != desired) {
			planetCountSpin_->setValue(solved.planetCount);
		}
		animWidget_->setPlanetCount(solved.planetCount);
	}
	if (setupMode_ == SetupMode::Planetary && planetLockCombo_) {
		switch (planetLockCombo_->currentIndex()) {
		case 1:
			animWidget_->setPlanetaryLockMode(GearAnimationWidget::PlanetaryLock::SunFixed);
			break;
		case 2:
			animWidget_->setPlanetaryLockMode(GearAnimationWidget::PlanetaryLock::CarrierFixed);
			break;
		case 0:
		default:
			animWidget_->setPlanetaryLockMode(GearAnimationWidget::PlanetaryLock::RingFixed);
			break;
		}
	}
	updateGearInfo();
}

void GearAnimatorDialog::updateModeLabels() {
	if (!gear1Label_ || !gear2Label_) return;
	if (planetCountLabel_ && planetCountSpin_) {
		planetCountLabel_->setVisible(setupMode_ == SetupMode::Planetary);
		planetCountSpin_->setVisible(setupMode_ == SetupMode::Planetary);
	}
	if (planetLockLabel_ && planetLockCombo_) {
		planetLockLabel_->setVisible(setupMode_ == SetupMode::Planetary);
		planetLockCombo_->setVisible(setupMode_ == SetupMode::Planetary);
	}
	if (gearTrainGroup_) {
		gearTrainGroup_->setVisible(setupMode_ == SetupMode::GearTrainSolver);
	}
	if (mechanismGroup_) {
		mechanismGroup_->setVisible(setupMode_ == SetupMode::MechanismBuilder);
	}
	if (gear1TeethSpin_ && gear2TeethSpin_) {
		const bool manualTeeth = (setupMode_ != SetupMode::GearTrainSolver);
		gear1TeethSpin_->setEnabled(manualTeeth);
		gear2TeethSpin_->setEnabled(manualTeeth);
	}
	if (useConfigButton_) {
		const bool exportSupported = (setupMode_ == SetupMode::TwoExternalGears
			|| setupMode_ == SetupMode::InternalAndPinion
			|| setupMode_ == SetupMode::RackAndPinion
			|| setupMode_ == SetupMode::Planetary
			|| setupMode_ == SetupMode::GearTrainSolver
			|| setupMode_ == SetupMode::PulleyBelt
			|| setupMode_ == SetupMode::Ratchet
			|| setupMode_ == SetupMode::HelicalPair
			|| setupMode_ == SetupMode::BevelPair
			|| setupMode_ == SetupMode::WormGear);
		useConfigButton_->setEnabled(exportSupported);
	}
	if (optionsTabs_) {
		optionsTabs_->setTabEnabled(2, setupMode_ == SetupMode::Planetary || setupMode_ == SetupMode::GearTrainSolver);
		optionsTabs_->setTabEnabled(3, setupMode_ == SetupMode::RackAndPinion || setupMode_ == SetupMode::WormGear);
	}
	if (setupMode_ == SetupMode::TwoExternalGears) {
		gear1Label_->setText("Gear A Teeth:");
		gear2Label_->setText("Gear B Teeth:");
	} else if (setupMode_ == SetupMode::InternalAndPinion) {
		gear1Label_->setText("Ring Teeth:");
		gear2Label_->setText("Pinion Teeth:");
	} else if (setupMode_ == SetupMode::Planetary) {
		gear1Label_->setText("Ring Teeth:");
		gear2Label_->setText("Sun Teeth:");
	} else if (setupMode_ == SetupMode::HelicalPair || setupMode_ == SetupMode::BevelPair) {
		gear1Label_->setText("Gear A Teeth:");
		gear2Label_->setText("Gear B Teeth:");
	} else if (setupMode_ == SetupMode::WormGear) {
		gear1Label_->setText("Wheel Teeth:");
		gear2Label_->setText("Worm Starts:");
	} else if (setupMode_ == SetupMode::GearTrainSolver) {
		gear1Label_->setText("(Solver drives teeth)");
		gear2Label_->setText("(Solver drives teeth)");
	} else if (setupMode_ == SetupMode::MechanismBuilder) {
		gear1Label_->setText("(Use samples below)");
		gear2Label_->setText("(Use samples below)");
	} else if (setupMode_ == SetupMode::PulleyBelt) {
		gear1Label_->setText("Pulley A Size:");
		gear2Label_->setText("Pulley B Size:");
	} else if (setupMode_ == SetupMode::Ratchet) {
		gear1Label_->setText("Driver Teeth:");
		gear2Label_->setText("Ratchet Teeth:");
	} else {
		gear1Label_->setText("Pinion Teeth:");
		gear2Label_->setText("Rack Length (pitches):");
	}
}

void GearAnimatorDialog::updateGearInfo() {
	int z1 = gear1TeethSpin_->value();
	int z2 = gear2TeethSpin_->value();
	double ratio = (z2 > 0) ? double(z1) / double(z2) : 0.0;
	const double m = moduleSpin_->value();

	QString info;
	if (setupMode_ == SetupMode::GearTrainSolver) {
		if (gearTrainSelectedIndex_ >= 0 && gearTrainSelectedIndex_ < gearTrainSolutions_.size()) {
			const auto &s = gearTrainSolutions_[gearTrainSelectedIndex_];
			const bool twoStage = (s.z3 > 0 && s.z4 > 0);
			QString stages;
			if (twoStage) {
				stages = QString("G1 %1 → G2 %2 (shaft)  |  G3 %3 → G4 %4")
					.arg(s.z1).arg(s.z2).arg(s.z3).arg(s.z4);
			} else {
				stages = QString("G1 %1 → G2 %2")
					.arg(s.z1).arg(s.z2);
			}
			const double target = gearTrainTargetRatioSpin_ ? gearTrainTargetRatioSpin_->value() : 0.0;
			info = QString("Target: %1:1  |  Actual: %2:1  |  Err: %3  |  %4")
				.arg(QString::number(target, 'f', 4))
				.arg(QString::number(s.ratio, 'f', 4))
				.arg(QString::number(s.error, 'f', 6))
				.arg(stages);
		} else {
			info = QStringLiteral("Select a solution to preview.");
		}
		if (infoLabel_) {
			infoLabel_->setText(info);
		}
		return;
	}
	if (setupMode_ == SetupMode::InternalAndPinion) {
		info = QString("Ratio: %1:1  |  Center Distance: %2 mm  |  Contact Ratio: theoretical")
			.arg(QString::number(ratio, 'f', 3))
			.arg(QString::number(m * std::abs(z1 - z2) / 2.0, 'f', 2));
	} else if (setupMode_ == SetupMode::Planetary) {
		const int planetCount = planetCountSpin_ ? planetCountSpin_->value() : 1;
		const PlanetarySolveResult solved = solvePlanetary(z1, z2, planetCount);
		const int ringTeeth = solved.ringTeeth;
		const int sunTeeth = solved.sunTeeth;
		const int planetTeeth = solved.planetTeeth;
		const double carrierRatio = 1.0 + (double(ringTeeth) / double(std::max(1, sunTeeth)));
		QString warn;
		if (!solved.evenOk) {
			warn += QStringLiteral("  (invalid ring/sun)");
		} else if (!solved.phaseOk) {
			warn += QStringLiteral("  (phase mismatch)");
		}
		if (solved.adjusted) {
			warn += QStringLiteral("  (sun adjusted)");
		}
		if (solved.countAdjusted) {
			warn += QStringLiteral("  (count adjusted)");
		}
		info = QString("Ring: %1  |  Sun: %2  |  Planet: %3  |  Count: %4  |  Carrier Ratio: %5:1%6")
			.arg(ringTeeth)
			.arg(sunTeeth)
			.arg(planetTeeth)
			.arg(solved.planetCount)
			.arg(QString::number(carrierRatio, 'f', 3))
			.arg(warn);
	} else if (setupMode_ == SetupMode::WormGear) {
		info = QString("Wheel teeth: %1  |  Worm starts: %2  |  Preview uses rack approximation")
			.arg(z1)
			.arg(z2);
	} else if (setupMode_ == SetupMode::RackAndPinion) {
		const double pitch = m * M_PI;
		info = QString("Rack pitch: %1 mm  |  Pinion teeth: %2  |  Contact Ratio: theoretical")
			.arg(QString::number(pitch, 'f', 2))
			.arg(z1);
	} else if (setupMode_ == SetupMode::HelicalPair) {
		info = QString("Helical preview: Ratio %1:1  |  Center Distance: %2 mm")
			.arg(QString::number(ratio, 'f', 3))
			.arg(QString::number(m * (z1 + z2) / 2.0, 'f', 2));
	} else if (setupMode_ == SetupMode::BevelPair) {
		info = QString("Bevel preview: Ratio %1:1  |  Pitch Diameter Sum: %2 mm")
			.arg(QString::number(ratio, 'f', 3))
			.arg(QString::number(m * (z1 + z2), 'f', 2));
	} else {
		info = QString("Ratio: %1:1  |  Center Distance: %2 mm  |  Contact Ratio: theoretical")
			.arg(QString::number(ratio, 'f', 3))
			.arg(QString::number(m * (z1 + z2) / 2.0, 'f', 2));
	}
	
	infoLabel_->setText(info);
	updateAnalysis();
}

void GearAnimatorDialog::updateAnalysis() {
	if (!analysisLabel_ || !animWidget_) return;

	// Only show analysis for gear pair modes
	if (setupMode_ != SetupMode::TwoExternalGears &&
		setupMode_ != SetupMode::InternalAndPinion &&
		setupMode_ != SetupMode::RackAndPinion) {
		analysisLabel_->setText("Analysis available for gear pairs only.");
		return;
	}

	const QString matA = materialACombo_ ? materialACombo_->currentText() : QString();
	const QString matB = materialBCombo_ ? materialBCombo_->currentText() : QString();

	const auto analysis = animWidget_->analyzeNoiseAndVibration(matA, matB);
	analysisLabel_->setText(analysis.recommendations);
}
