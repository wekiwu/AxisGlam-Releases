// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "probe_compartment.h"
#include "laser_controller.h"
#include "svg_view.h"
#include "height_map.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QSettings>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

ProbeCompartment::ProbeCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("PROBING"), QColor(255, 100, 100), 360, 520);

	workflow_ = new ProbeWorkflow(this);
	connect(workflow_, &ProbeWorkflow::completed, this, &ProbeCompartment::onProbeCompleted);
	connect(workflow_, &ProbeWorkflow::failed, this, &ProbeCompartment::onProbeFailed);
	connect(workflow_, &ProbeWorkflow::gcodeGenerated, this, &ProbeCompartment::sendGcodeRequested);

	createContent();

	// Restore settings
	QSettings settings;
	settings.beginGroup(QStringLiteral("ProbeCompartment"));
	if (seekFeedSpin_) seekFeedSpin_->setValue(settings.value(QStringLiteral("seekFeed"), 200.0).toDouble());
	if (probeFeedSpin_) probeFeedSpin_->setValue(settings.value(QStringLiteral("probeFeed"), 50.0).toDouble());
	if (retractSpin_) retractSpin_->setValue(settings.value(QStringLiteral("retract"), 2.0).toDouble());
	if (maxTravelSpin_) maxTravelSpin_->setValue(settings.value(QStringLiteral("maxTravel"), 50.0).toDouble());
	if (plateThickSpin_) plateThickSpin_->setValue(settings.value(QStringLiteral("plateThick"), 0.0).toDouble());
	if (edgeApproachSpin_) edgeApproachSpin_->setValue(settings.value(QStringLiteral("edgeApproach"), 10.0).toDouble());
	if (safeHeightSpin_) safeHeightSpin_->setValue(settings.value(QStringLiteral("safeHeight"), 5.0).toDouble());
	if (probeTypeCombo_) {
		const int savedType = settings.value(QStringLiteral("probeType"),
			static_cast<int>(ProbeType::ZSurfaceTouch)).toInt();
		const int idx = probeTypeCombo_->findData(savedType);
		probeTypeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
	}
	if (probeCommandCombo_) {
		const QString savedCmd = settings.value(QStringLiteral("probeCommand"), QStringLiteral("G38.2")).toString();
		const int ci = probeCommandCombo_->findData(savedCmd);
		probeCommandCombo_->setCurrentIndex(ci >= 0 ? ci : 0);
	}
	if (unitCombo_) {
		const int savedUnit = settings.value(QStringLiteral("unit"), 0).toInt();
		unitCombo_->setCurrentIndex(qBound(0, savedUnit, unitCombo_->count() - 1));
	}
	if (targetWcsCombo_) {
		const int savedWcs = settings.value(QStringLiteral("targetWcs"), 0).toInt();
		const int wi = targetWcsCombo_->findData(savedWcs);
		targetWcsCombo_->setCurrentIndex(wi >= 0 ? wi : 0);
	}
	if (xDirCombo_) {
		const double savedXDir = settings.value(QStringLiteral("xDir"), -1.0).toDouble();
		const int xi = xDirCombo_->findData(savedXDir);
		xDirCombo_->setCurrentIndex(xi >= 0 ? xi : 0);
	}
	if (yDirCombo_) {
		const double savedYDir = settings.value(QStringLiteral("yDir"), -1.0).toDouble();
		const int yi = yDirCombo_->findData(savedYDir);
		yDirCombo_->setCurrentIndex(yi >= 0 ? yi : 0);
	}
	if (gridRowsSpin_) gridRowsSpin_->setValue(settings.value(QStringLiteral("gridRows"), 3).toInt());
	if (gridColsSpin_) gridColsSpin_->setValue(settings.value(QStringLiteral("gridCols"), 3).toInt());
	if (gridWidthSpin_) gridWidthSpin_->setValue(settings.value(QStringLiteral("gridWidth"), 100.0).toDouble());
	if (gridHeightSpin_) gridHeightSpin_->setValue(settings.value(QStringLiteral("gridHeight"), 100.0).toDouble());
	settings.endGroup();
}

ProbeCompartment::~ProbeCompartment()
{
	QSettings settings;
	settings.beginGroup(QStringLiteral("ProbeCompartment"));
	if (seekFeedSpin_) settings.setValue(QStringLiteral("seekFeed"), seekFeedSpin_->value());
	if (probeFeedSpin_) settings.setValue(QStringLiteral("probeFeed"), probeFeedSpin_->value());
	if (retractSpin_) settings.setValue(QStringLiteral("retract"), retractSpin_->value());
	if (maxTravelSpin_) settings.setValue(QStringLiteral("maxTravel"), maxTravelSpin_->value());
	if (plateThickSpin_) settings.setValue(QStringLiteral("plateThick"), plateThickSpin_->value());
	if (edgeApproachSpin_) settings.setValue(QStringLiteral("edgeApproach"), edgeApproachSpin_->value());
	if (safeHeightSpin_) settings.setValue(QStringLiteral("safeHeight"), safeHeightSpin_->value());
	if (probeTypeCombo_) settings.setValue(QStringLiteral("probeType"), probeTypeCombo_->currentData().toInt());
	if (probeCommandCombo_) settings.setValue(QStringLiteral("probeCommand"), probeCommandCombo_->currentData().toString());
	if (unitCombo_) settings.setValue(QStringLiteral("unit"), unitCombo_->currentIndex());
	if (targetWcsCombo_) settings.setValue(QStringLiteral("targetWcs"), targetWcsCombo_->currentData().toInt());
	if (xDirCombo_) settings.setValue(QStringLiteral("xDir"), xDirCombo_->currentData().toDouble());
	if (yDirCombo_) settings.setValue(QStringLiteral("yDir"), yDirCombo_->currentData().toDouble());
	if (gridRowsSpin_) settings.setValue(QStringLiteral("gridRows"), gridRowsSpin_->value());
	if (gridColsSpin_) settings.setValue(QStringLiteral("gridCols"), gridColsSpin_->value());
	if (gridWidthSpin_) settings.setValue(QStringLiteral("gridWidth"), gridWidthSpin_->value());
	if (gridHeightSpin_) settings.setValue(QStringLiteral("gridHeight"), gridHeightSpin_->value());
	settings.endGroup();
}

void ProbeCompartment::setController(LaserController *ctrl)
{
	// Disconnect old controller's probeTriggered signal if any
	if (controller_)
		disconnect(controller_, nullptr, this, nullptr);

	controller_ = ctrl;
	workflow_->setController(ctrl);

	if (ctrl)
		connect(ctrl, &LaserController::probeTriggered,
		        this, &ProbeCompartment::onProbeTriggered);
}

void ProbeCompartment::setSvgView(SvgView *view)
{
	svgView_ = view;
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void ProbeCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupProbeTypeRow();
	setupConfigFields();
	setupResultArea();
	updateVisibleFields();
}

void ProbeCompartment::setupProbeTypeRow()
{
	auto *row = new QHBoxLayout();
	auto *label = new QLabel(QStringLiteral("Probe Type:"));
	label->setStyleSheet(QStringLiteral("color: rgba(200,200,210,0.8); font-size: 10px;"));

	probeTypeCombo_ = new QComboBox();
	probeTypeCombo_->addItem(QStringLiteral("Z Surface Touch"),   static_cast<int>(ProbeType::ZSurfaceTouch));
	probeTypeCombo_->addItem(QStringLiteral("Tool Length"),        static_cast<int>(ProbeType::ToolLengthOffset));
	probeTypeCombo_->addItem(QStringLiteral("X Edge"),             static_cast<int>(ProbeType::XEdgeFinder));
	probeTypeCombo_->addItem(QStringLiteral("Y Edge"),             static_cast<int>(ProbeType::YEdgeFinder));
	probeTypeCombo_->addItem(QStringLiteral("Corner"),             static_cast<int>(ProbeType::CornerFinder));
	probeTypeCombo_->addItem(QStringLiteral("Center"),             static_cast<int>(ProbeType::CenterFinder));
	probeTypeCombo_->addItem(QStringLiteral("3-Point Level"),      static_cast<int>(ProbeType::ThreePointLevel));
	probeTypeCombo_->addItem(QStringLiteral("Grid Level"),         static_cast<int>(ProbeType::GridLevel));
	probeTypeCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.25); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 10px; }"));
	probeTypeCombo_->setToolTip(QStringLiteral("Select probe operation type"));

	connect(probeTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &ProbeCompartment::onProbeTypeChanged);

	row->addWidget(label);
	row->addWidget(probeTypeCombo_);
	contentLayout()->addLayout(row);
}

void ProbeCompartment::setupConfigFields()
{
	const QString spinStyle = QStringLiteral(
		"QDoubleSpinBox, QSpinBox { background-color: rgba(0,0,0,0.25); "
		"color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		"border-radius: 3px; padding: 2px; font-size: 10px; }");
	const QString comboStyle = QStringLiteral(
		"QComboBox { background-color: rgba(0,0,0,0.3); "
		"color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		"border-radius: 3px; padding: 2px; font-size: 10px; }");

	configForm_ = new QFormLayout();
	configForm_->setSpacing(4);
	configForm_->setLabelAlignment(Qt::AlignRight);

	seekFeedSpin_ = new QDoubleSpinBox();
	seekFeedSpin_->setRange(1, 5000);
	seekFeedSpin_->setValue(200);
	seekFeedSpin_->setSuffix(QStringLiteral(" mm/min"));
	seekFeedSpin_->setStyleSheet(spinStyle);
	seekFeedSpin_->setToolTip(QStringLiteral("Fast approach speed before probe contact"));
	configForm_->addRow(QStringLiteral("Seek Feed:"), seekFeedSpin_);

	probeFeedSpin_ = new QDoubleSpinBox();
	probeFeedSpin_->setRange(1, 1000);
	probeFeedSpin_->setValue(50);
	probeFeedSpin_->setSuffix(QStringLiteral(" mm/min"));
	probeFeedSpin_->setStyleSheet(spinStyle);
	probeFeedSpin_->setToolTip(QStringLiteral("Slow precise probing speed after initial contact"));
	configForm_->addRow(QStringLiteral("Probe Feed:"), probeFeedSpin_);

	retractSpin_ = new QDoubleSpinBox();
	retractSpin_->setRange(0.1, 20);
	retractSpin_->setValue(2.0);
	retractSpin_->setSuffix(QStringLiteral(" mm"));
	retractSpin_->setStyleSheet(spinStyle);
	retractSpin_->setToolTip(QStringLiteral("Distance to retract after probe contact"));
	configForm_->addRow(QStringLiteral("Retract:"), retractSpin_);

	maxTravelSpin_ = new QDoubleSpinBox();
	maxTravelSpin_->setRange(1, 200);
	maxTravelSpin_->setValue(30);
	maxTravelSpin_->setSuffix(QStringLiteral(" mm"));
	maxTravelSpin_->setStyleSheet(spinStyle);
	maxTravelSpin_->setToolTip(QStringLiteral("Maximum distance to travel if no contact is made"));
	configForm_->addRow(QStringLiteral("Max Travel:"), maxTravelSpin_);

	plateThickSpin_ = new QDoubleSpinBox();
	plateThickSpin_->setRange(0, 50);
	plateThickSpin_->setValue(0);
	plateThickSpin_->setDecimals(3);
	plateThickSpin_->setSuffix(QStringLiteral(" mm"));
	plateThickSpin_->setStyleSheet(spinStyle);
	plateThickSpin_->setToolTip(QStringLiteral("Thickness of the touch-off plate (subtracted from result)"));
	configForm_->addRow(QStringLiteral("Plate Thick:"), plateThickSpin_);

	edgeApproachSpin_ = new QDoubleSpinBox();
	edgeApproachSpin_->setRange(0.5, 200);
	edgeApproachSpin_->setValue(10.0);
	edgeApproachSpin_->setSuffix(QStringLiteral(" mm"));
	edgeApproachSpin_->setStyleSheet(spinStyle);
	edgeApproachSpin_->setToolTip(QStringLiteral(
		"Distance to probe toward the edge.\n"
		"Position the tool this far away from the part edge before starting."));
	configForm_->addRow(QStringLiteral("Approach:"), edgeApproachSpin_);

	safeHeightSpin_ = new QDoubleSpinBox();
	safeHeightSpin_->setRange(0.5, 100);
	safeHeightSpin_->setValue(5.0);
	safeHeightSpin_->setSuffix(QStringLiteral(" mm"));
	safeHeightSpin_->setStyleSheet(spinStyle);
	safeHeightSpin_->setToolTip(QStringLiteral("Z clearance height when moving between probe points"));
	configForm_->addRow(QStringLiteral("Safe Z:"), safeHeightSpin_);

	xDirCombo_ = new QComboBox();
	xDirCombo_->addItem(QStringLiteral("-X  (probe toward -X, part is to the left)"),  -1.0);
	xDirCombo_->addItem(QStringLiteral("+X  (probe toward +X, part is to the right)"), +1.0);
	xDirCombo_->setStyleSheet(comboStyle);
	xDirCombo_->setToolTip(QStringLiteral("Which X direction to probe.\nPosition the probe on the correct side before starting."));
	configForm_->addRow(QStringLiteral("X Direction:"), xDirCombo_);

	yDirCombo_ = new QComboBox();
	yDirCombo_->addItem(QStringLiteral("-Y  (probe toward -Y, part is to the front)"), -1.0);
	yDirCombo_->addItem(QStringLiteral("+Y  (probe toward +Y, part is to the back)"),  +1.0);
	yDirCombo_->setStyleSheet(comboStyle);
	yDirCombo_->setToolTip(QStringLiteral("Which Y direction to probe.\nPosition the probe on the correct side before starting."));
	configForm_->addRow(QStringLiteral("Y Direction:"), yDirCombo_);

	targetWcsCombo_ = new QComboBox();
	targetWcsCombo_->addItem(QStringLiteral("None"), 0);
	for (int i = 1; i <= 6; ++i)
		targetWcsCombo_->addItem(QStringLiteral("G5%1").arg(i + 3), i);
	// Extended work offsets (grblHAL)
	targetWcsCombo_->addItem(QStringLiteral("G59.1  (extended)"), 7);
	targetWcsCombo_->addItem(QStringLiteral("G59.2  (extended)"), 8);
	targetWcsCombo_->addItem(QStringLiteral("G59.3  (extended)"), 9);
	targetWcsCombo_->setStyleSheet(comboStyle);
	targetWcsCombo_->setToolTip(QStringLiteral("Work coordinate system to store probe result"));
	configForm_->addRow(QStringLiteral("Target WCS:"), targetWcsCombo_);

	probeCommandCombo_ = new QComboBox();
	probeCommandCombo_->addItem(QStringLiteral("G38.2 \u2014 Contact, Error on miss"), QStringLiteral("G38.2"));
	probeCommandCombo_->addItem(QStringLiteral("G38.3 \u2014 Contact, No error"),      QStringLiteral("G38.3"));
	probeCommandCombo_->addItem(QStringLiteral("G38.4 \u2014 Away, Error on miss"),    QStringLiteral("G38.4"));
	probeCommandCombo_->addItem(QStringLiteral("G38.5 \u2014 Away, No error"),         QStringLiteral("G38.5"));
	probeCommandCombo_->setStyleSheet(comboStyle);
	probeCommandCombo_->setToolTip(QStringLiteral("G38.2=toward/stop, G38.3=toward/no-stop, G38.4=away/stop, G38.5=away/no-stop"));
	configForm_->addRow(QStringLiteral("Probe Cmd:"), probeCommandCombo_);

	unitCombo_ = new QComboBox();
	unitCombo_->addItem(QStringLiteral("Metric (mm)"),    0);
	unitCombo_->addItem(QStringLiteral("Imperial (in)"),  1);
	unitCombo_->setStyleSheet(comboStyle);
	unitCombo_->setToolTip(QStringLiteral("Switch between metric (mm) and imperial (inches)"));
	connect(unitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &ProbeCompartment::onUnitChanged);
	configForm_->addRow(QStringLiteral("Units:"), unitCombo_);

	contentLayout()->addLayout(configForm_);

	// Grid-specific fields
	gridGroup_ = new QWidget();
	auto *gridForm = new QFormLayout(gridGroup_);
	gridForm->setSpacing(4);

	gridRowsSpin_ = new QSpinBox();
	gridRowsSpin_->setRange(2, 20);
	gridRowsSpin_->setValue(3);
	gridRowsSpin_->setStyleSheet(spinStyle);
	gridRowsSpin_->setToolTip(QStringLiteral("Number of probe rows in grid"));
	gridForm->addRow(QStringLiteral("Rows:"), gridRowsSpin_);

	gridColsSpin_ = new QSpinBox();
	gridColsSpin_->setRange(2, 20);
	gridColsSpin_->setValue(3);
	gridColsSpin_->setStyleSheet(spinStyle);
	gridColsSpin_->setToolTip(QStringLiteral("Number of probe columns in grid"));
	gridForm->addRow(QStringLiteral("Cols:"), gridColsSpin_);

	gridWidthSpin_ = new QDoubleSpinBox();
	gridWidthSpin_->setRange(1, 2000);
	gridWidthSpin_->setValue(100);
	gridWidthSpin_->setSuffix(QStringLiteral(" mm"));
	gridWidthSpin_->setStyleSheet(spinStyle);
	gridWidthSpin_->setToolTip(QStringLiteral("Total grid width for leveling probe"));
	gridForm->addRow(QStringLiteral("Width:"), gridWidthSpin_);

	gridHeightSpin_ = new QDoubleSpinBox();
	gridHeightSpin_->setRange(1, 2000);
	gridHeightSpin_->setValue(100);
	gridHeightSpin_->setSuffix(QStringLiteral(" mm"));
	gridHeightSpin_->setStyleSheet(spinStyle);
	gridHeightSpin_->setToolTip(QStringLiteral("Total grid height for leveling probe"));
	gridForm->addRow(QStringLiteral("Height:"), gridHeightSpin_);

	contentLayout()->addWidget(gridGroup_);

	// Buttons
	const QString btnStyle = QStringLiteral(
		"QPushButton { background-color: rgba(255,100,100,0.2); "
		"color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.3); "
		"border-radius: 4px; padding: 5px 12px; font-size: 11px; font-weight: 600; } "
		"QPushButton:hover { background-color: rgba(255,100,100,0.35); } "
		"QPushButton:disabled { color: rgba(200,200,210,0.3); }");

	auto *btnRow = new QHBoxLayout();
	startBtn_ = new QPushButton(QStringLiteral("Start Probe"));
	startBtn_->setStyleSheet(btnStyle);
	startBtn_->setToolTip(QStringLiteral("Start probing cycle with current settings"));
	startBtn_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Return")));
	connect(startBtn_, &QPushButton::clicked, this, &ProbeCompartment::onStartProbe);

	cancelBtn_ = new QPushButton(QStringLiteral("Cancel"));
	cancelBtn_->setStyleSheet(btnStyle);
	cancelBtn_->setToolTip(QStringLiteral("Cancel running probe operation"));
	cancelBtn_->setEnabled(false);
	connect(cancelBtn_, &QPushButton::clicked, this, &ProbeCompartment::onCancelProbe);

	btnRow->addWidget(startBtn_);
	btnRow->addWidget(cancelBtn_);
	contentLayout()->addLayout(btnRow);
}

void ProbeCompartment::setupResultArea()
{
	resultText_ = new QPlainTextEdit();
	resultText_->setReadOnly(true);
	resultText_->setMaximumHeight(120);
	resultText_->document()->setMaximumBlockCount(20);
	resultText_->setStyleSheet(
		QStringLiteral("QPlainTextEdit { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.8); border: 1px solid rgba(255,100,100,0.15); "
		               "border-radius: 4px; font-size: 9px; font-family: 'Consolas', monospace; }"));
	resultText_->setPlaceholderText(QStringLiteral("Probe results will appear here..."));
	contentLayout()->addWidget(resultText_);

	// Progress indicator for multi-step probe sequences
	progressLabel_ = new QLabel();
	progressLabel_->setAlignment(Qt::AlignCenter);
	progressLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(255,200,80,0.9); font-size: 10px; font-weight: 600;"));
	progressLabel_->setVisible(false);
	contentLayout()->addWidget(progressLabel_);

	// "Set Origin Here" button — enabled once a contact position is known
	const QString originBtnStyle = QStringLiteral(
		"QPushButton { background-color: rgba(100,255,150,0.15); "
		"color: rgba(180,255,200,0.85); border: 1px solid rgba(100,255,150,0.3); "
		"border-radius: 4px; padding: 4px 10px; font-size: 10px; } "
		"QPushButton:hover { background-color: rgba(100,255,150,0.28); } "
		"QPushButton:disabled { color: rgba(200,200,210,0.25); }");
	setOriginBtn_ = new QPushButton(QStringLiteral("\u2316 Set Document Origin Here"));
	setOriginBtn_->setStyleSheet(originBtnStyle);
	setOriginBtn_->setToolTip(QStringLiteral(
		"Shift all design shapes so that the probed contact position becomes\n"
		"the new document origin (0, 0). This aligns the design to the part"));
	setOriginBtn_->setEnabled(false);
	connect(setOriginBtn_, &QPushButton::clicked, this, [this]() {
		if (hasProbeXY_)
			emit setOriginFromProbeRequested(lastProbeX_, lastProbeY_);
	});
	contentLayout()->addWidget(setOriginBtn_);
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void ProbeCompartment::onProbeTypeChanged(int index)
{
	Q_UNUSED(index);
	updateVisibleFields();
}

void ProbeCompartment::updateVisibleFields()
{
	if (!configForm_) return;
	const auto type = static_cast<ProbeType>(probeTypeCombo_->currentData().toInt());
	const bool isZ      = (type == ProbeType::ZSurfaceTouch || type == ProbeType::ToolLengthOffset);
	const bool isXEdge  = (type == ProbeType::XEdgeFinder || type == ProbeType::CornerFinder || type == ProbeType::CenterFinder);
	const bool isYEdge  = (type == ProbeType::YEdgeFinder || type == ProbeType::CornerFinder || type == ProbeType::CenterFinder);
	const bool hasEdge  = (type == ProbeType::XEdgeFinder || type == ProbeType::YEdgeFinder
	                   || type == ProbeType::CornerFinder || type == ProbeType::CenterFinder);
	const bool isGrid   = (type == ProbeType::GridLevel || type == ProbeType::ThreePointLevel);

	gridGroup_->setVisible(isGrid);
	configForm_->setRowVisible(plateThickSpin_,   isZ);
	configForm_->setRowVisible(edgeApproachSpin_,  hasEdge);
	configForm_->setRowVisible(safeHeightSpin_,    hasEdge || isGrid);
	configForm_->setRowVisible(xDirCombo_,         isXEdge);
	configForm_->setRowVisible(yDirCombo_,         isYEdge);
}

ProbeConfig ProbeCompartment::buildConfig() const
{
	ProbeConfig c;
	c.type              = static_cast<ProbeType>(probeTypeCombo_->currentData().toInt());
	c.seekFeedRate      = seekFeedSpin_->value();
	c.probeFeedRate     = probeFeedSpin_->value();
	c.retractDistance   = retractSpin_->value();
	c.maxTravelDistance = maxTravelSpin_->value();
	c.touchPlateThickness = plateThickSpin_->value();
	c.edgeApproachDist  = edgeApproachSpin_ ? edgeApproachSpin_->value() : 10.0;
	c.edgeSafeHeight    = safeHeightSpin_   ? safeHeightSpin_->value()   : 5.0;
	c.edgeDirectionX    = xDirCombo_ ? xDirCombo_->currentData().toDouble() : -1.0;
	c.edgeDirectionY    = yDirCombo_ ? yDirCombo_->currentData().toDouble() : -1.0;
	c.probeCommand      = probeCommandCombo_ ? probeCommandCombo_->currentData().toString() : QStringLiteral("G38.2");
	c.targetWorkOffset  = targetWcsCombo_->currentData().toInt();
	c.gridRows          = gridRowsSpin_->value();
	c.gridCols          = gridColsSpin_->value();
	c.gridWidth         = gridWidthSpin_->value();
	c.gridHeight        = gridHeightSpin_->value();
	return c;
}

void ProbeCompartment::onStartProbe()
{
	const ProbeConfig cfg = buildConfig();

	// Reset per-cycle state regardless of connection mode
	probeMarkerPaths_.clear();
	probeCycleCount_ = 0;
	gridProbeZ_.clear();
	centerContacts_.clear();
	cornerEdgeX_ = 0.0;
	hasProbeXY_ = false;
	setOriginBtn_->setEnabled(false);
	if (svgView_)
		svgView_->clearExternalPreview(this, QStringLiteral("probe_markers"));
	if (progressLabel_) {
		const int expTotal = ProbeWorkflow::expectedPrbCount(cfg);
		progressLabel_->setText(QStringLiteral("Contact 0 / %1").arg(expTotal / 2));
		progressLabel_->setVisible(expTotal > 2);
	}

	// Fallback path: when no live LaserController is bound (legacy GRBL flow),
	// still generate probe G-code and route it through sendGcodeRequested.
	if (!controller_ || !controller_->isConnected()) {
		workflow_->setConfig(cfg);
		const QStringList lines = workflow_->generateProbeGcode();
		if (lines.isEmpty()) {
			resultText_->setPlainText(QStringLiteral("Error: Unable to generate probe G-code"));
			return;
		}
		startBtn_->setEnabled(false);
		cancelBtn_->setEnabled(true);
		startBtn_->setText(QStringLiteral("Probing\u2026"));
		emit sendGcodeRequested(lines);
		appendResult(QStringLiteral("Generated %1 probe lines and queued to machine sender")
			.arg(lines.size()));
		// Offline path has no completion signal — re-enable immediately after queueing.
		startBtn_->setEnabled(true);
		cancelBtn_->setEnabled(false);
		startBtn_->setText(QStringLiteral("Start Probe"));
		return;
	}

	startBtn_->setEnabled(false);
	startBtn_->setText(QStringLiteral("Probing\u2026"));
	cancelBtn_->setEnabled(true);
	resultText_->clear();
	resultText_->appendPlainText(QStringLiteral("Starting probe..."));
	if (cfg.type == ProbeType::ToolLengthOffset)
		appendResult(QStringLiteral("\u2139 G43.1 Z#5003 requires grblHAL. On stock GRBL 1.1 this will alarm."));

	workflow_->start(cfg);
}

void ProbeCompartment::onCancelProbe()
{
	workflow_->cancel();
	startBtn_->setEnabled(true);
	startBtn_->setText(QStringLiteral("Start Probe"));
	cancelBtn_->setEnabled(false);
	if (progressLabel_) progressLabel_->setVisible(false);
}

void ProbeCompartment::onProbeCompleted(const ProbeResult &result)
{
	startBtn_->setEnabled(true);
	startBtn_->setText(QStringLiteral("Start Probe"));
	cancelBtn_->setEnabled(false);
	if (progressLabel_) progressLabel_->setVisible(false);

	if (result.success) {
		appendResult(QStringLiteral("\u2713 X=%1 Y=%2 Z=%3")
			.arg(result.x, 0, 'f', 4)
			.arg(result.y, 0, 'f', 4)
			.arg(result.z, 0, 'f', 4));
	} else {
		appendResult(QStringLiteral("\u2717 %1").arg(result.message));
	}
}

void ProbeCompartment::onProbeFailed(const QString &message)
{
	startBtn_->setEnabled(true);
	startBtn_->setText(QStringLiteral("Start Probe"));
	cancelBtn_->setEnabled(false);
	if (progressLabel_) progressLabel_->setVisible(false);
	appendResult(QStringLiteral("\u26A0 %1").arg(message));
}

void ProbeCompartment::onUnitChanged(int index)
{
	// All generators hard-code G21 (metric), so we always interpret values as mm.
	// Switching to imperial converts all current values and changes the feed/distance
	// suffixes so the user works in natural units — the underlying mm values are what
	// get written into G-code and the G21 preamble keeps GRBL in metric mode.
	const bool isImperial = (index == 1);
	const double factor = isImperial ? (1.0 / 25.4) : 25.4; // direction of this switch

	// Avoid double-conversion: only scale when actually changing mode.
	const int prevIndex = isImperial ? 0 : 1;  // previous mode
	Q_UNUSED(prevIndex); // factor is directional; always apply once on signal

	if (isImperial) {
		seekFeedSpin_->setValue(seekFeedSpin_->value() / 25.4);
		probeFeedSpin_->setValue(probeFeedSpin_->value() / 25.4);
		retractSpin_->setValue(retractSpin_->value() / 25.4);
		maxTravelSpin_->setValue(maxTravelSpin_->value() / 25.4);
		plateThickSpin_->setValue(plateThickSpin_->value() / 25.4);
		edgeApproachSpin_->setValue(edgeApproachSpin_->value() / 25.4);
		safeHeightSpin_->setValue(safeHeightSpin_->value() / 25.4);
		gridWidthSpin_->setValue(gridWidthSpin_->value() / 25.4);
		gridHeightSpin_->setValue(gridHeightSpin_->value() / 25.4);
	} else {
		seekFeedSpin_->setValue(seekFeedSpin_->value() * 25.4);
		probeFeedSpin_->setValue(probeFeedSpin_->value() * 25.4);
		retractSpin_->setValue(retractSpin_->value() * 25.4);
		maxTravelSpin_->setValue(maxTravelSpin_->value() * 25.4);
		plateThickSpin_->setValue(plateThickSpin_->value() * 25.4);
		edgeApproachSpin_->setValue(edgeApproachSpin_->value() * 25.4);
		safeHeightSpin_->setValue(safeHeightSpin_->value() * 25.4);
		gridWidthSpin_->setValue(gridWidthSpin_->value() * 25.4);
		gridHeightSpin_->setValue(gridHeightSpin_->value() * 25.4);
	}

	const QString suffix = isImperial ? QStringLiteral(" in") : QStringLiteral(" mm");
	const QString feedSuffix = isImperial ? QStringLiteral(" in/min") : QStringLiteral(" mm/min");
	seekFeedSpin_->setSuffix(feedSuffix);
	probeFeedSpin_->setSuffix(feedSuffix);
	retractSpin_->setSuffix(suffix);
	maxTravelSpin_->setSuffix(suffix);
	plateThickSpin_->setSuffix(suffix);
	edgeApproachSpin_->setSuffix(suffix);
	safeHeightSpin_->setSuffix(suffix);
	gridWidthSpin_->setSuffix(suffix);
	gridHeightSpin_->setSuffix(suffix);
}

void ProbeCompartment::appendResult(const QString &line)
{
	resultText_->appendPlainText(line);
}

// ---------------------------------------------------------------------------
// Live probe contact feedback — emitted by the controller when [PRB:...] arrives
// ---------------------------------------------------------------------------

void ProbeCompartment::onProbeTriggered(double x, double y, double z)
{
	// Show the raw machine contact position immediately.
	appendResult(QStringLiteral("\u25cf PRB  X=%1  Y=%2  Z=%3")
		.arg(x, 0, 'f', 4)
		.arg(y, 0, 'f', 4)
		.arg(z, 0, 'f', 4));

	// Update last known XY contact and enable Set Origin button
	lastProbeX_ = x;
	lastProbeY_ = y;
	hasProbeXY_ = true;
	if (setOriginBtn_)
		setOriginBtn_->setEnabled(true);

	// Canvas marker: small crosshair + circle at (x, y) in scene/mm coords.
	// Fast (odd-numbered) contacts are drawn dimmed — the slow precision contact
	// that follows is the accurate one.
	if (svgView_) {
		constexpr double r = 1.5;       // circle radius, mm
		constexpr double arm = 3.0;     // cross arm half-length, mm
		QPainterPath marker;
		marker.addEllipse(QPointF(x, y), r, r);
		marker.moveTo(x - arm, y);  marker.lineTo(x + arm, y);
		marker.moveTo(x, y - arm);  marker.lineTo(x, y + arm);
		probeMarkerPaths_.append(marker);
		// Rebuild color list: fast contacts dimmed, slow contacts full opacity.
		// probeCycleCount_ was just incremented above, so odd = fast, even = slow.
		const int n = probeMarkerPaths_.size();
		QVector<QColor> colors;
		colors.reserve(n);
		for (int i = 1; i <= n; ++i)
			colors.append((i % 2 == 0)
				? QColor(255, 100, 80, 220)   // slow precision — full
				: QColor(255, 100, 80, 70));   // fast approach — dimmed
		svgView_->setExternalPreview(this, QStringLiteral("probe_markers"),
		                              probeMarkerPaths_, colors, /*fill=*/false);
	}

	// Accumulate contacts across a multi-step probe sequence.
	// Each probe point generates 2 PRB signals: fast approach then slow precision.
	// Contact index is 1-based after this increment; even index = slow precision.
	++probeCycleCount_;
	const ProbeType t = workflow_ ? workflow_->config().type : ProbeType::ZSurfaceTouch;
	const bool isSlowContact = (probeCycleCount_ % 2 == 0);

	// ── CenterFinder host computation ─────────────────────────────────────────────
	if (t == ProbeType::CenterFinder) {
		if (isSlowContact)
			centerContacts_.append(QPointF(x, y));
		if (progressLabel_) {
			progressLabel_->setText(QStringLiteral("Contact %1 / 4")
				.arg(centerContacts_.size()));
		}
		if (centerContacts_.size() == 4) {
			// G-code touch order: +X(0), -X(1), +Y(2), -Y(3)
			const double cx = (centerContacts_[0].x() + centerContacts_[1].x()) * 0.5;
			const double cy = (centerContacts_[2].y() + centerContacts_[3].y()) * 0.5;
			appendResult(QStringLiteral("Center: X=%1  Y=%2").arg(cx, 0, 'f', 4).arg(cy, 0, 'f', 4));
			// Override Set Origin position with the computed center
			lastProbeX_ = cx;
			lastProbeY_ = cy;
			// Draw a larger blue center marker on top of the 4 contact markers
			if (svgView_) {
				constexpr double rc = 2.5, armc = 5.0;
				QPainterPath cm;
				cm.addEllipse(QPointF(cx, cy), rc, rc);
				cm.moveTo(cx - armc, cy); cm.lineTo(cx + armc, cy);
				cm.moveTo(cx, cy - armc); cm.lineTo(cx, cy + armc);
				probeMarkerPaths_.append(cm);
				const int n = probeMarkerPaths_.size();
				QVector<QColor> colors(n - 1, QColor(255, 100, 80, 220));
				colors.append(QColor(80, 200, 255, 255));
				svgView_->setExternalPreview(this, QStringLiteral("probe_markers"),
				                              probeMarkerPaths_, colors, false);
			}
			if (progressLabel_) progressLabel_->setVisible(false);
			if (workflow_) workflow_->markCompleted(cx, cy, 0.0);
		}
		return;
	}

	// ── Grid / 3-point leveling ──────────────────────────────────────────────
	if (t == ProbeType::GridLevel || t == ProbeType::ThreePointLevel) {
		if (isSlowContact)
			gridProbeZ_.append(z);
		const ProbeConfig &cfg = workflow_->config();
		const int expected = (t == ProbeType::ThreePointLevel) ? 3
		                       : cfg.gridRows * cfg.gridCols;
		if (progressLabel_) {
			progressLabel_->setText(QStringLiteral("Point %1 / %2")
				.arg(gridProbeZ_.size()).arg(expected));
		}
		if (gridProbeZ_.size() == expected) {
			laserapp::HeightMap map;

			if (t == ProbeType::GridLevel) {
				map.setGrid(QRectF(0, 0, cfg.gridWidth, cfg.gridHeight),
				            cfg.gridCols, cfg.gridRows);
				for (int i = 0; i < gridProbeZ_.size(); ++i) {
					const int row = i / cfg.gridCols;
					const int col = (row % 2 == 0)
						? (i % cfg.gridCols)
						: (cfg.gridCols - 1 - i % cfg.gridCols);
					map.setPoint(col, row, gridProbeZ_[i]);
				}
			} else {
				// Three-point level: fit plane Z = a*X + b*Y + c
				// from P0(0,0), P1(W,0), P2(W/2,H)
				const double z0 = gridProbeZ_[0];
				const double z1 = gridProbeZ_[1];
				const double z2 = gridProbeZ_[2];
				const double W  = cfg.gridWidth;
				const double H  = cfg.gridHeight;
				const double c = z0;
				const double a = (W > 0.0) ? (z1 - z0) / W : 0.0;
				const double b = (H > 0.0) ? (z2 - c - a * (W * 0.5)) / H : 0.0;
				map.setGrid(QRectF(0, 0, W, H), 2, 2);
				map.setPoint(0, 0, c);
				map.setPoint(1, 0, a * W + c);
				map.setPoint(0, 1, b * H + c);
				map.setPoint(1, 1, a * W + b * H + c);
				const double xTilt = qRadiansToDegrees(std::atan2(z1 - z0, W));
				const double yTilt = qRadiansToDegrees(std::atan2(z2 - z0 - a * (W * 0.5), H));
				appendResult(QStringLiteral("Plane: X-tilt=%1\u00b0  Y-tilt=%2\u00b0")
					.arg(xTilt, 0, 'f', 3).arg(yTilt, 0, 'f', 3));
			}
			emit gridProbeCompleted(map);
			if (progressLabel_) progressLabel_->setVisible(false);
			if (workflow_) workflow_->markCompleted(x, y, z);
		}
		return;
	}

	// ── Single-point probe types (Z surface, TLO, X/Y edge, corner) ────────────
	// These emit exactly expectedPrbCount() PRB signals total.
	if (workflow_) {
		const int expTotal = ProbeWorkflow::expectedPrbCount(workflow_->config());
		// CornerFinder: capture the X-edge contact on the 2nd (slow) PRB so we can
		// report the true corner (X-edge X, Y-edge Y) rather than the last Y contact.
		if (t == ProbeType::CornerFinder && probeCycleCount_ == 2 && isSlowContact)
			cornerEdgeX_ = x;
		// Update progress for multi-step single-point types (e.g. CornerFinder shows 1/2 → 2/2)
		if (progressLabel_ && isSlowContact && expTotal > 2) {
			progressLabel_->setText(QStringLiteral("Contact %1 / %2")
				.arg(probeCycleCount_ / 2).arg(expTotal / 2));
		}
		if (probeCycleCount_ >= expTotal) {
			const double completedX = (t == ProbeType::CornerFinder) ? cornerEdgeX_ : x;
			workflow_->markCompleted(completedX, y, z);
		}
	}
}

} // namespace laserapp
