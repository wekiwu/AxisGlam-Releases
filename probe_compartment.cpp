#include "pch.h"
#include "probe_compartment.h"
#include "laser_controller.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QGroupBox>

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
	form->addRow(QStringLiteral("Seek Feed:"), seekFeedSpin_);

	probeFeedSpin_ = new QDoubleSpinBox();
	probeFeedSpin_->setRange(1, 1000);
	probeFeedSpin_->setValue(50);
	probeFeedSpin_->setSuffix(QStringLiteral(" mm/min"));
	probeFeedSpin_->setStyleSheet(spinStyle);
	form->addRow(QStringLiteral("Probe Feed:"), probeFeedSpin_);

	retractSpin_ = new QDoubleSpinBox();
	retractSpin_->setRange(0.1, 20);
	retractSpin_->setValue(2.0);
	retractSpin_->setSuffix(QStringLiteral(" mm"));
	retractSpin_->setStyleSheet(spinStyle);
	form->addRow(QStringLiteral("Retract:"), retractSpin_);

	maxTravelSpin_ = new QDoubleSpinBox();
	maxTravelSpin_->setRange(1, 200);
	maxTravelSpin_->setValue(30);
	maxTravelSpin_->setSuffix(QStringLiteral(" mm"));
	maxTravelSpin_->setStyleSheet(spinStyle);
	form->addRow(QStringLiteral("Max Travel:"), maxTravelSpin_);

	plateThickSpin_ = new QDoubleSpinBox();
	plateThickSpin_->setRange(0, 50);
	plateThickSpin_->setValue(0);
	plateThickSpin_->setDecimals(3);
	plateThickSpin_->setSuffix(QStringLiteral(" mm"));
	plateThickSpin_->setStyleSheet(spinStyle);
	form->addRow(QStringLiteral("Plate Thick:"), plateThickSpin_);

	targetWcsCombo_ = new QComboBox();
	targetWcsCombo_->addItem(QStringLiteral("None"), 0);
	for (int i = 1; i <= 6; ++i)
		targetWcsCombo_->addItem(QStringLiteral("G5%1").arg(i + 3), i);
	targetWcsCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background-color: rgba(0,0,0,0.3); "
		               "color: rgba(200,200,210,0.9); border: 1px solid rgba(255,100,100,0.2); "
		               "border-radius: 3px; padding: 2px; font-size: 10px; }"));
	form->addRow(QStringLiteral("Target WCS:"), targetWcsCombo_);

	contentLayout()->addLayout(form);

	// Grid-specific fields
	gridGroup_ = new QWidget();
	auto *gridForm = new QFormLayout(gridGroup_);
	gridForm->setSpacing(4);

	gridRowsSpin_ = new QSpinBox();
	gridRowsSpin_->setRange(2, 20);
	gridRowsSpin_->setValue(3);
	gridRowsSpin_->setStyleSheet(spinStyle);
	gridForm->addRow(QStringLiteral("Rows:"), gridRowsSpin_);

	gridColsSpin_ = new QSpinBox();
	gridColsSpin_->setRange(2, 20);
	gridColsSpin_->setValue(3);
	gridColsSpin_->setStyleSheet(spinStyle);
	gridForm->addRow(QStringLiteral("Cols:"), gridColsSpin_);

	gridWidthSpin_ = new QDoubleSpinBox();
	gridWidthSpin_->setRange(1, 2000);
	gridWidthSpin_->setValue(100);
	gridWidthSpin_->setSuffix(QStringLiteral(" mm"));
	gridWidthSpin_->setStyleSheet(spinStyle);
	gridForm->addRow(QStringLiteral("Width:"), gridWidthSpin_);

	gridHeightSpin_ = new QDoubleSpinBox();
	gridHeightSpin_->setRange(1, 2000);
	gridHeightSpin_->setValue(100);
	gridHeightSpin_->setSuffix(QStringLiteral(" mm"));
	gridHeightSpin_->setStyleSheet(spinStyle);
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
	connect(startBtn_, &QPushButton::clicked, this, &ProbeCompartment::onStartProbe);

	cancelBtn_ = new QPushButton(QStringLiteral("Cancel"));
	cancelBtn_->setStyleSheet(btnStyle);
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
	plateThickSpin_->setVisible(isZ);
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
	c.targetWorkOffset  = targetWcsCombo_->currentData().toInt();
	c.gridRows          = gridRowsSpin_->value();
	c.gridCols          = gridColsSpin_->value();
	c.gridWidth         = gridWidthSpin_->value();
	c.gridHeight        = gridHeightSpin_->value();
	return c;
}

void ProbeCompartment::onStartProbe()
{
	if (!controller_ || !controller_->isConnected()) {
		resultText_->setText(QStringLiteral("Error: Not connected to machine"));
		return;
	}

	startBtn_->setEnabled(false);
	cancelBtn_->setEnabled(true);
	resultText_->clear();
	resultText_->append(QStringLiteral("Starting probe..."));

	workflow_->start(buildConfig());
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
		resultText_->append(QStringLiteral("Probe OK: X=%1 Y=%2 Z=%3")
			.arg(result.x, 0, 'f', 4)
			.arg(result.y, 0, 'f', 4)
			.arg(result.z, 0, 'f', 4));
	} else {
		resultText_->append(QStringLiteral("Probe failed: %1").arg(result.message));
	}
}

void ProbeCompartment::onProbeFailed(const QString &message)
{
	startBtn_->setEnabled(true);
	cancelBtn_->setEnabled(false);
	resultText_->append(QStringLiteral("Error: %1").arg(message));
}

} // namespace laserapp
