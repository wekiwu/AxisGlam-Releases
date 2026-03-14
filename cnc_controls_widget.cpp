// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cnc_controls_widget.h"
#include "laser_controller.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QInputDialog>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(64, 180, 255, 0.50); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kButtonStyle =
	"QPushButton { "
	"  color: rgba(180, 210, 255, 0.90); "
	"  background: rgba(64, 180, 255, 0.12); "
	"  border: 1px solid rgba(64, 180, 255, 0.25); "
	"  border-radius: 4px; "
	"  padding: 4px 8px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(64, 180, 255, 0.22); "
	"  border: 1px solid rgba(64, 180, 255, 0.40); "
	"} "
	"QPushButton:checked { "
	"  background: rgba(64, 180, 255, 0.30); "
	"  border: 1px solid rgba(64, 180, 255, 0.50); "
	"}";

static const char *kInfoLabelStyle =
	"QLabel { "
	"  color: rgba(200, 200, 210, 0.70); "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"  background: transparent; "
	"  border: none; "
	"}";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ---------------------------------------------------------------------------

CncControlsWidget::CncControlsWidget(QWidget *parent)
	: QWidget(parent)
{
	buildUi();
}

void CncControlsWidget::buildUi()
{
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(4);

	// -- Spindle section --
	mainLayout->addWidget(makeSectionLabel(QStringLiteral("SPINDLE"), this));
	mainLayout->addSpacing(2);

	auto *rpmRow = new QHBoxLayout();
	rpmRow->setContentsMargins(0, 0, 0, 0);
	auto *rpmLabel = new QLabel(QStringLiteral("RPM:"));
	rpmLabel->setStyleSheet(QLatin1String(kInfoLabelStyle));

	rpmSpin_ = new QSpinBox();
	rpmSpin_->setRange(0, 30000);
	rpmSpin_->setValue(12000);
	rpmSpin_->setSingleStep(500);
	rpmSpin_->setStyleSheet(
		QStringLiteral("QSpinBox { background: rgba(0,0,0,0.2); color: rgba(200,200,210,0.85); "
		               "border: 1px solid rgba(64,180,255,0.18); border-radius: 3px; "
		               "padding: 2px 4px; font-size: 10px; }"));

	rpmRow->addWidget(rpmLabel);
	rpmRow->addWidget(rpmSpin_, 1);
	mainLayout->addLayout(rpmRow);

	rpmSlider_ = new QSlider(Qt::Horizontal);
	rpmSlider_->setRange(0, 30000);
	rpmSlider_->setValue(12000);
	connect(rpmSlider_, &QSlider::valueChanged, rpmSpin_, &QSpinBox::setValue);
	connect(rpmSpin_, QOverload<int>::of(&QSpinBox::valueChanged), rpmSlider_, &QSlider::setValue);
	mainLayout->addWidget(rpmSlider_);

	auto *spindleBtnRow = new QHBoxLayout();
	spindleBtnRow->setSpacing(4);
	cwBtn_ = new QPushButton(QStringLiteral("CW"));
	cwBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	cwBtn_->setCursor(Qt::PointingHandCursor);
	cwBtn_->setToolTip(QStringLiteral("Spindle clockwise (M3)"));
	connect(cwBtn_, &QPushButton::clicked, this, &CncControlsWidget::onSpindleCW);

	ccwBtn_ = new QPushButton(QStringLiteral("CCW"));
	ccwBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	ccwBtn_->setCursor(Qt::PointingHandCursor);
	ccwBtn_->setToolTip(QStringLiteral("Spindle counter-clockwise (M4)"));
	connect(ccwBtn_, &QPushButton::clicked, this, &CncControlsWidget::onSpindleCCW);

	stopBtn_ = new QPushButton(QStringLiteral("Stop"));
	stopBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,80,80,0.12); "
		               "color: rgba(255,120,120,0.90); border: 1px solid rgba(255,80,80,0.25); "
		               "border-radius: 4px; padding: 4px 8px; font-size: 10px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(255,80,80,0.25); }"));
	stopBtn_->setCursor(Qt::PointingHandCursor);
	connect(stopBtn_, &QPushButton::clicked, this, &CncControlsWidget::onSpindleStop);

	spindleBtnRow->addWidget(cwBtn_);
	spindleBtnRow->addWidget(ccwBtn_);
	spindleBtnRow->addWidget(stopBtn_);
	mainLayout->addLayout(spindleBtnRow);

	spindleLabel_ = new QLabel(QStringLiteral("Stopped"));
	spindleLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(200,200,210,0.45); font-size: 9px; background: transparent; border: none; }"));
	mainLayout->addWidget(spindleLabel_);

	// -- Coolant section --
	mainLayout->addSpacing(6);
	mainLayout->addWidget(makeSectionLabel(QStringLiteral("COOLANT"), this));
	mainLayout->addSpacing(2);

	auto *coolantRow = new QHBoxLayout();
	coolantRow->setSpacing(4);
	mistBtn_ = new QPushButton(QStringLiteral("Mist (M7)"));
	mistBtn_->setCheckable(true);
	mistBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	mistBtn_->setCursor(Qt::PointingHandCursor);
	connect(mistBtn_, &QPushButton::clicked, this, &CncControlsWidget::onMistToggled);

	floodBtn_ = new QPushButton(QStringLiteral("Flood (M8)"));
	floodBtn_->setCheckable(true);
	floodBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	floodBtn_->setCursor(Qt::PointingHandCursor);
	connect(floodBtn_, &QPushButton::clicked, this, &CncControlsWidget::onFloodToggled);

	coolantRow->addWidget(mistBtn_);
	coolantRow->addWidget(floodBtn_);
	mainLayout->addLayout(coolantRow);

	// -- Tool section --
	mainLayout->addSpacing(6);
	mainLayout->addWidget(makeSectionLabel(QStringLiteral("TOOL"), this));
	mainLayout->addSpacing(2);

	auto *toolRow = new QHBoxLayout();
	toolLabel_ = new QLabel(QStringLiteral("T1"));
	toolLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,200,0,0.85); font-family: 'Consolas'; "
		               "font-size: 14px; font-weight: bold; background: transparent; border: none; }"));

	toolChangeBtn_ = new QPushButton(QStringLiteral("Change..."));
	toolChangeBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	toolChangeBtn_->setCursor(Qt::PointingHandCursor);
	connect(toolChangeBtn_, &QPushButton::clicked, this, [this]() {
		bool ok = false;
		const int currentTool = qMax(1, toolLabel_ ? toolLabel_->text().mid(1).toInt() : 1);
		const int toolNumber = QInputDialog::getInt(this,
			QStringLiteral("Tool Change"),
			QStringLiteral("Tool number:"),
			currentTool,
			1,
			999,
			1,
			&ok);
		if (!ok) return;

		emit toolChangeRequested(toolNumber);
		updateActiveTool(toolNumber);
		if (controller_) {
			controller_->sendCommand(QStringLiteral("T%1 M6").arg(toolNumber));
		}
	});

	toolRow->addWidget(toolLabel_);
	toolRow->addStretch();
	toolRow->addWidget(toolChangeBtn_);
	mainLayout->addLayout(toolRow);
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void CncControlsWidget::onSpindleCW()
{
	const double rpm = rpmSpin_->value();
	emit spindleStartRequested(rpm, true);
	spindleLabel_->setText(QStringLiteral("CW @ %1 RPM").arg(rpm));
	spindleLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(100,230,120,0.8); font-size: 9px; background: transparent; border: none; }"));

	if (controller_) {
		controller_->setSpindleSpeed(rpm);
		controller_->spindleOn(true);
	}
}

void CncControlsWidget::onSpindleCCW()
{
	const double rpm = rpmSpin_->value();
	emit spindleStartRequested(rpm, false);
	spindleLabel_->setText(QStringLiteral("CCW @ %1 RPM").arg(rpm));
	spindleLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(100,230,120,0.8); font-size: 9px; background: transparent; border: none; }"));

	if (controller_) {
		controller_->setSpindleSpeed(rpm);
		controller_->spindleOn(false);
	}
}

void CncControlsWidget::onSpindleStop()
{
	emit spindleStopRequested();
	spindleLabel_->setText(QStringLiteral("Stopped"));
	spindleLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(200,200,210,0.45); font-size: 9px; background: transparent; border: none; }"));

	if (controller_)
		controller_->spindleOff();
}

void CncControlsWidget::onMistToggled()
{
	mistOn_ = mistBtn_->isChecked();
	emit coolantChanged(mistOn_, floodOn_);
	if (controller_)
		controller_->setCoolant(mistOn_, floodOn_);
}

void CncControlsWidget::onFloodToggled()
{
	floodOn_ = floodBtn_->isChecked();
	emit coolantChanged(mistOn_, floodOn_);
	if (controller_)
		controller_->setCoolant(mistOn_, floodOn_);
}

void CncControlsWidget::updateSpindleSpeed(double rpm)
{
	rpmSpin_->setValue(static_cast<int>(rpm));
}

void CncControlsWidget::updateActiveTool(int toolNumber)
{
	toolLabel_->setText(QStringLiteral("T%1").arg(toolNumber));
}

} // namespace laserapp
