// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "printer_controls_widget.h"
#include "laser_controller.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(255, 120, 50, 0.50); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kInfoLabelStyle =
	"QLabel { "
	"  color: rgba(200, 200, 210, 0.75); "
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

PrinterControlsWidget::PrinterControlsWidget(QWidget *parent)
	: QWidget(parent)
{
	buildUi();
}

void PrinterControlsWidget::buildUi()
{
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(4);

	mainLayout->addWidget(makeSectionLabel(QStringLiteral("TEMPERATURES"), this));
	mainLayout->addSpacing(2);

	// Default heater rows: Extruder 0 + Bed
	addHeaterRow(QStringLiteral("Extruder"), 0, false);
	addHeaterRow(QStringLiteral("Bed"), 0, true);

	// Fan controls
	mainLayout->addSpacing(6);
	mainLayout->addWidget(makeSectionLabel(QStringLiteral("FAN"), this));
	mainLayout->addSpacing(2);

	auto *fanRow = new QHBoxLayout();
	fanRow->setContentsMargins(0, 0, 0, 0);
	fanLabel_ = new QLabel(QStringLiteral("0%"));
	fanLabel_->setStyleSheet(QLatin1String(kInfoLabelStyle));
	fanLabel_->setMinimumWidth(30);

	fanSlider_ = new QSlider(Qt::Horizontal);
	fanSlider_->setRange(0, 255);
	fanSlider_->setValue(0);
	connect(fanSlider_, &QSlider::valueChanged, this, [this](int val) {
		fanLabel_->setText(QStringLiteral("%1%").arg(val * 100 / 255));
		emit fanSpeedRequested(0, val);
		if (controller_)
			controller_->setFanSpeed(0, val);
	});

	fanOffBtn_ = new QPushButton(QStringLiteral("Off"));
	fanOffBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,80,80,0.12); "
		               "color: rgba(255,120,120,0.85); border: 1px solid rgba(255,80,80,0.20); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 9px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(255,80,80,0.25); }"));
	fanOffBtn_->setCursor(Qt::PointingHandCursor);
	connect(fanOffBtn_, &QPushButton::clicked, this, [this]() {
		fanSlider_->setValue(0);
	});

	fanRow->addWidget(fanLabel_);
	fanRow->addWidget(fanSlider_, 1);
	fanRow->addWidget(fanOffBtn_);
	mainLayout->addLayout(fanRow);
}

void PrinterControlsWidget::addHeaterRow(const QString &name, int heaterIndex, bool isBed)
{
	auto *mainLayout = qobject_cast<QVBoxLayout*>(layout());
	if (!mainLayout) return;

	HeaterRow row;

	// Name + current + target
	auto *infoRow = new QHBoxLayout();
	infoRow->setContentsMargins(0, 0, 0, 0);

	row.nameLabel = new QLabel(name);
	row.nameLabel->setStyleSheet(QLatin1String(kInfoLabelStyle));

	row.currentLabel = new QLabel(QStringLiteral("0.0"));
	row.currentLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(100,200,255,0.85); font-family: 'Consolas'; "
		               "font-size: 13px; font-weight: bold; background: transparent; border: none; }"));
	row.currentLabel->setAlignment(Qt::AlignRight);

	row.targetLabel = new QLabel(QStringLiteral("/ 0.0"));
	row.targetLabel->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(200,200,210,0.45); font-size: 10px; background: transparent; border: none; }"));

	infoRow->addWidget(row.nameLabel);
	infoRow->addStretch();
	infoRow->addWidget(row.currentLabel);
	infoRow->addWidget(row.targetLabel);
	mainLayout->addLayout(infoRow);

	// Progress bar
	row.bar = new QProgressBar();
	row.bar->setRange(0, 300);
	row.bar->setValue(0);
	row.bar->setTextVisible(false);
	row.bar->setMaximumHeight(5);
	row.bar->setStyleSheet(
		QStringLiteral("QProgressBar { background: rgba(0,0,0,0.25); border: none; border-radius: 2px; } "
		               "QProgressBar::chunk { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
		               "stop:0 rgba(100,200,255,0.45), stop:1 rgba(255,100,50,0.7)); border-radius: 2px; }"));
	mainLayout->addWidget(row.bar);

	// Set temperature controls
	auto *setRow = new QHBoxLayout();
	setRow->setContentsMargins(0, 0, 0, 0);
	setRow->setSpacing(4);

	row.setSpin = new QDoubleSpinBox();
	row.setSpin->setRange(0, isBed ? 150 : 350);
	row.setSpin->setValue(isBed ? 60 : 200);
	row.setSpin->setDecimals(0);
	row.setSpin->setSuffix(QStringLiteral(" C"));
	row.setSpin->setStyleSheet(
		QStringLiteral("QDoubleSpinBox { background: rgba(0,0,0,0.2); color: rgba(200,200,210,0.85); "
		               "border: 1px solid rgba(255,120,50,0.18); border-radius: 3px; "
		               "padding: 2px 4px; font-size: 10px; }"));

	row.setBtn = new QPushButton(QStringLiteral("Set"));
	row.setBtn->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,120,50,0.12); "
		               "color: rgba(255,180,140,0.90); border: 1px solid rgba(255,120,50,0.25); "
		               "border-radius: 3px; padding: 2px 8px; font-size: 10px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(255,120,50,0.22); }"));
	row.setBtn->setCursor(Qt::PointingHandCursor);
	connect(row.setBtn, &QPushButton::clicked, this, [this, isBed, heaterIndex, &row]() {
		const double temp = row.setSpin->value();
		if (isBed) {
			emit bedTempRequested(temp);
			if (controller_) controller_->setBedTemp(temp);
		} else {
			emit extruderTempRequested(heaterIndex, temp);
			if (controller_) controller_->setExtruderTemp(heaterIndex, temp);
		}
	});

	row.offBtn = new QPushButton(QStringLiteral("Off"));
	row.offBtn->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,80,80,0.12); "
		               "color: rgba(255,120,120,0.85); border: 1px solid rgba(255,80,80,0.20); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 10px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(255,80,80,0.25); }"));
	row.offBtn->setCursor(Qt::PointingHandCursor);
	connect(row.offBtn, &QPushButton::clicked, this, [this, isBed, heaterIndex]() {
		if (isBed) {
			emit bedTempRequested(0);
			if (controller_) controller_->setBedTemp(0);
		} else {
			emit extruderTempRequested(heaterIndex, 0);
			if (controller_) controller_->setExtruderTemp(heaterIndex, 0);
		}
	});

	setRow->addWidget(row.setSpin, 1);
	setRow->addWidget(row.setBtn);
	setRow->addWidget(row.offBtn);
	mainLayout->addLayout(setRow);

	heaterRows_.append(row);
}

// ---------------------------------------------------------------------------
// Update display
// ---------------------------------------------------------------------------

void PrinterControlsWidget::updateThermalState(const ThermalState &state)
{
	for (const auto &reading : state.readings) {
		int rowIdx = -1;
		if (reading.type == ThermalReading::HeaterType::Extruder && reading.index == 0)
			rowIdx = 0;
		else if (reading.type == ThermalReading::HeaterType::Bed)
			rowIdx = 1;

		if (rowIdx >= 0 && rowIdx < heaterRows_.size())
			updateHeaterRow(heaterRows_[rowIdx], reading.current, reading.target);
	}
}

void PrinterControlsWidget::updateHeaterRow(HeaterRow &row, double current, double target)
{
	row.currentLabel->setText(QString::number(current, 'f', 1));
	row.targetLabel->setText(QStringLiteral("/ %1").arg(target, 0, 'f', 0));
	row.bar->setValue(static_cast<int>(current));

	const QColor c = tempColor(current, target);
	row.currentLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(%1,%2,%3,0.85); font-family: 'Consolas'; "
		               "font-size: 13px; font-weight: bold; background: transparent; border: none; }")
		.arg(c.red()).arg(c.green()).arg(c.blue()));
}

QColor PrinterControlsWidget::tempColor(double current, double target) const
{
	if (target <= 0)
		return QColor(100, 200, 255);  // Blue = cold / off

	const double ratio = current / target;
	if (ratio < 0.8)
		return QColor(100, 200, 255);  // Blue = heating up
	if (ratio < 1.05)
		return QColor(100, 230, 120);  // Green = at target
	return QColor(255, 80, 50);        // Red = overtemp
}

} // namespace laserapp
