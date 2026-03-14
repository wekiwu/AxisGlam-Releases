// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "probe_compartment.h"
#include "laser_controller.h"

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
	if (probeTypeCombo_) probeTypeCombo_->setCurrentIndex(settings.value(QStringLiteral("probeType"), 0).toInt());
	if (probeCommandCombo_) probeCommandCombo_->setCurrentIndex(settings.value(QStringLiteral("probeCommand"), 0).toInt());
	if (unitCombo_) unitCombo_->setCurrentIndex(settings.value(QStringLiteral("unit"), 0).toInt());
	if (targetWcsCombo_) targetWcsCombo_->setCurrentIndex(settings.value(QStringLiteral("targetWcs"), 0).toInt());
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
	if (probeTypeCombo_) settings.setValue(QStringLiteral("probeType"), probeTypeCombo_->currentIndex());
	if (probeCommandCombo_) settings.setValue(QStringLiteral("probeCommand"), probeCommandCombo_->currentIndex());
	if (unitCombo_) settings.setValue(QStringLiteral("unit"), unitCombo_->currentIndex());
	if (targetWcsCombo_) settings.setValue(QStringLiteral("targetWcs"), targetWcsCombo_->currentIndex());
	if (gridRowsSpin_) settings.setValue(QStringLiteral("gridRows"), gridRowsSpin_->value());
	if (gridColsSpin_) settings.setValue(QStringLiteral("gridCols"), gridColsSpin_->value());
	if (gridWidthSpin_) settings.setValue(QStringLiteral("gridWidth"), gridWidthSpin_->value());
	if (gridHeightSpin_) settings.setValue(QStringLiteral("gridHeight"), gridHeightSpin_->value());
	settings.endGroup();
}

void ProbeCompartment::setController(LaserController *ctrl)
{
	controller_ = ctrl;
	workflow_->setController(ctrl);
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
	const QString labelStyle = QStringLiteral(
		"color: rgba(200,200,210,0.7); font-size: 10px;");

	auto *form = new QFormLayout();
	form->setSpacing(4);
	form->setLabelAlignment(Qt::AlignRight);

	seekFeedSpin_ = new QDoubleSpinBox();
	seekFeedSpin_->setRange(1, 5000);
	seekFeedSpin_->setValue(200);
	seekFeedSpin_->setSuffix(QStringLiteral(" mm/min"));
	seekFeedSpin_->setStyleSheet(spinStyle);
	seekFeedSpin_->setToolTip(QStringLiteral("Fast approach speed before probe contact"));
	form->addRow(QStringLiteral("Seek Feed:"), seekFeedSpin_);

	probeFeedSpin_ = new QDoubleSpinBox();
	probeFeedSpin_->setRange(1, 1000);
	probeFeedSpin_->setValue(50);
	probeFeedSpin_->setSuffix(QStringLiteral(" mm/min"));
	probeFeedSpin_->setStyleSheet(spinStyle);
	probeFeedSpin_->setToolTip(QStringLiteral("Slow precise probing speed after initial contact"));
	form->addRow(QStringLiteral("Probe Feed:"), probeFeedSpin_);

	retractSpin_ = new QDoubleSpinBox();
	retractSpin_->setRange(0.1, 20);
	retractSpin_->setValue(2.0);
	retractSpin_->setSuffix(QStringLiteral(" mm"));
	retractSpin_->setStyleSheet(spinStyle);
	retractSpin_->setToolTip(QStringLiteral("Distance to retract after probe contact"));
	form->addRow(QStringLiteral("Retract:"), retractSpin_);

	maxTravelSpin_ = new QDoubleSpinBox();
	maxTravelSpin_->setRange(1, 200);
	maxTravelSpin_->setValue(30);
	maxTravelSpin_->setSuffix(QStringLiteral(" mm"));
	maxTravelSpin_->setStyleSheet(spinStyle);
	maxTravelSpin_->setToolTip(QStringLiteral("Maximum distance to travel if no contact is made"));
	form->addRow(QStringLiteral("Max Travel:"), maxTravelSpin_);

	plateThickSpin_ = new QDoubleSpinBox();
	plateThickSpin_->setRange(0, 50);
	plateThickSpin_->setValue(0);
	plateThickSpin_->setDecimals(3);
	plateThickSpin_->setSuffix(QStringLiteral(" mm"));
	plateThickSpin_->setStyleSheet(spinStyle);
	plateThickSpin_->setToolTip(QStringLiteral("Thickness of the touch-off plate (subtracted from result)"));
	form->addRow(QStringLiteral("Plate Thick:"), plateThickSpin_);

	targetWcsCombo_ = new QComboBox();
	targetWcsCombo_->addItem(QStringLiteral("None"), 0);
	for (int i = 1; i <= 6; ++i)
		targetWcsCombo_->addItem(QStringLiteral("G5%1").arg(i + 3), i);
	targetWcsCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		               "border-radius: 3px; padding: 2px; font-size: 10px; }"));
	targetWcsCombo_->setToolTip(QStringLiteral("Work coordinate system to store probe result"));
	form->addRow(QStringLiteral("Target WCS:"), targetWcsCombo_);

	probeCommandCombo_ = new QComboBox();
	probeCommandCombo_->addItem(QStringLiteral("G38.2 \u2014 Contact, Error on miss"), QStringLiteral("G38.2"));
	probeCommandCombo_->addItem(QStringLiteral("G38.3 \u2014 Contact, No error"), QStringLiteral("G38.3"));
	probeCommandCombo_->addItem(QStringLiteral("G38.4 \u2014 Away, Error on miss"), QStringLiteral("G38.4"));
	probeCommandCombo_->addItem(QStringLiteral("G38.5 \u2014 Away, No error"), QStringLiteral("G38.5"));
	probeCommandCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		               "border-radius: 3px; padding: 2px; font-size: 10px; }"));
	probeCommandCombo_->setToolTip(QStringLiteral("G38.2=toward/stop, G38.3=toward/no-stop, G38.4=away/stop, G38.5=away/no-stop"));
	form->addRow(QStringLiteral("Probe Cmd:"), probeCommandCombo_);

	unitCombo_ = new QComboBox();
	unitCombo_->addItem(QStringLiteral("Metric (mm)"), 0);
	unitCombo_->addItem(QStringLiteral("Imperial (in)"), 1);
	unitCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		               "border-radius: 3px; padding: 2px; font-size: 10px; }"));
	unitCombo_->setToolTip(QStringLiteral("Switch between metric (mm) and imperial (inches)"));
	connect(unitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &ProbeCompartment::onUnitChanged);
	form->addRow(QStringLiteral("Units:"), unitCombo_);

	contentLayout()->addLayout(form);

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
	resultText_ = new QTextEdit();
	resultText_->setReadOnly(true);
	resultText_->setMaximumHeight(80);
	resultText_->setStyleSheet(
		QStringLiteral("QTextEdit { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.8); border: 1px solid rgba(255,100,100,0.15); "
		               "border-radius: 4px; font-size: 9px; font-family: 'Consolas', monospace; }"));
	resultText_->setPlaceholderText(QStringLiteral("Probe results will appear here..."));
	contentLayout()->addWidget(resultText_);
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
	const auto type = static_cast<ProbeType>(probeTypeCombo_->currentData().toInt());
	const bool isGrid = (type == ProbeType::GridLevel || type == ProbeType::ThreePointLevel);
	const bool isZ = (type == ProbeType::ZSurfaceTouch);
	gridGroup_->setVisible(isGrid);
	// Use QFormLayout::setRowVisible to hide both label and field
	if (auto *form = qobject_cast<QFormLayout*>(plateThickSpin_->parentWidget()->layout()))
		form->setRowVisible(plateThickSpin_, isZ);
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

	// Fallback path: when no live LaserController is bound (legacy GRBL flow),
	// still generate probe G-code and route it through sendGcodeRequested.
	if (!controller_ || !controller_->isConnected()) {
		workflow_->setConfig(cfg);
		const QStringList lines = workflow_->generateProbeGcode();
		if (lines.isEmpty()) {
			resultText_->setText(QStringLiteral("Error: Unable to generate probe G-code"));
			return;
		}
		emit sendGcodeRequested(lines);
		appendResult(QStringLiteral("Generated %1 probe lines and queued to machine sender")
			.arg(lines.size()));
		return;
	}

	startBtn_->setEnabled(false);
	cancelBtn_->setEnabled(true);
	resultText_->clear();
	resultText_->append(QStringLiteral("Starting probe..."));

	workflow_->start(cfg);
}

void ProbeCompartment::onCancelProbe()
{
	workflow_->cancel();
	startBtn_->setEnabled(true);
	cancelBtn_->setEnabled(false);
}

void ProbeCompartment::onProbeCompleted(const ProbeResult &result)
{
	startBtn_->setEnabled(true);
	cancelBtn_->setEnabled(false);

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
	cancelBtn_->setEnabled(false);
	appendResult(QStringLiteral("\u26A0 %1").arg(message));
}

void ProbeCompartment::onUnitChanged(int index)
{
	const QString suffix = (index == 1) ? QStringLiteral(" in") : QStringLiteral(" mm");
	const QString feedSuffix = (index == 1) ? QStringLiteral(" in/min") : QStringLiteral(" mm/min");
	seekFeedSpin_->setSuffix(feedSuffix);
	probeFeedSpin_->setSuffix(feedSuffix);
	retractSpin_->setSuffix(suffix);
	maxTravelSpin_->setSuffix(suffix);
	plateThickSpin_->setSuffix(suffix);
	gridWidthSpin_->setSuffix(suffix);
	gridHeightSpin_->setSuffix(suffix);
}

void ProbeCompartment::appendResult(const QString &line)
{
	resultHistory_.prepend(line);
	while (resultHistory_.size() > 10)
		resultHistory_.removeLast();
	resultText_->clear();
	for (const auto &entry : resultHistory_)
		resultText_->append(entry);
}

} // namespace laserapp
