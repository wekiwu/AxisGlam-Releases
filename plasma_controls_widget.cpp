// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "plasma_controls_widget.h"
#include "plasma_thc_controller.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace laserapp {

PlasmaControlsWidget::PlasmaControlsWidget(QWidget *parent)
	: QWidget(parent)
{
	buildUi();
}

void PlasmaControlsWidget::setThcController(PlasmaThcController *thc)
{
	thc_ = thc;
	if (!thc_) return;

	connect(thc_, &PlasmaThcController::voltageUpdated,
		this, &PlasmaControlsWidget::updateVoltage);
	connect(thc_, &PlasmaThcController::correctionApplied,
		this, &PlasmaControlsWidget::updateCorrection);
	connect(thc_, &PlasmaThcController::arcEstablished,
		this, [this]() { updateArcState(true); });
	connect(thc_, &PlasmaThcController::arcLost,
		this, [this]() { updateArcState(false); });
	connect(thc_, &PlasmaThcController::stateChanged,
		this, [this]() { updateThcState(thc_->isActive()); });

	connect(startBtn_, &QPushButton::clicked, this, [this]() {
		if (thc_) thc_->startTHC();
	});
	connect(stopBtn_, &QPushButton::clicked, this, [this]() {
		if (thc_) thc_->stopTHC();
	});
	connect(targetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
		this, [this](double v) {
			if (thc_) thc_->setTargetVoltage(v);
		});

	targetSpin_->setValue(thc_->config().targetVoltage);
	updateThcState(thc_->isActive());
	updateArcState(thc_->isArcEstablished());
}

void PlasmaControlsWidget::updateVoltage(double volts)
{
	voltageLabel_->setText(QStringLiteral("%1 V").arg(volts, 0, 'f', 1));
	voltageBar_->setValue(static_cast<int>(volts));
}

void PlasmaControlsWidget::updateCorrection(double mm)
{
	correctionLabel_->setText(QStringLiteral("Z Corr: %1 mm")
		.arg(mm, 0, 'f', 3));
}

void PlasmaControlsWidget::updateArcState(bool established)
{
	if (established) {
		arcStateLabel_->setText(QStringLiteral("ARC ON"));
		arcStateLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: #00ff88; font-weight: bold; "
			               "font-size: 10px; background: transparent; }"));
	} else {
		arcStateLabel_->setText(QStringLiteral("ARC OFF"));
		arcStateLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: #ff4444; font-weight: bold; "
			               "font-size: 10px; background: transparent; }"));
	}
}

void PlasmaControlsWidget::updateThcState(bool active)
{
	startBtn_->setEnabled(!active);
	stopBtn_->setEnabled(active);
}

void PlasmaControlsWidget::buildUi()
{
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(4);

	// Section label
	auto *sectionLabel = new QLabel(QStringLiteral("TORCH HEIGHT CONTROL"), this);
	sectionLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,200,0,0.50); "
		               "font-size: 8px; font-weight: 700; letter-spacing: 1px; "
		               "background: transparent; border: none; padding: 0px; }"));
	mainLayout->addWidget(sectionLabel);

	// Arc state indicator
	arcStateLabel_ = new QLabel(QStringLiteral("ARC OFF"), this);
	arcStateLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: #ff4444; font-weight: bold; "
		               "font-size: 10px; background: transparent; }"));
	mainLayout->addWidget(arcStateLabel_);

	// Voltage bar
	auto *voltRow = new QHBoxLayout();
	voltRow->setSpacing(6);
	voltageBar_ = new QProgressBar(this);
	voltageBar_->setRange(0, 300);
	voltageBar_->setValue(0);
	voltageBar_->setTextVisible(false);
	voltageBar_->setFixedHeight(12);
	voltageBar_->setStyleSheet(
		QStringLiteral("QProgressBar { background: rgba(255,255,255,0.06); "
		               "border: 1px solid rgba(255,200,0,0.20); border-radius: 3px; }"
		               "QProgressBar::chunk { background: qlineargradient("
		               "x1:0,y1:0,x2:1,y2:0, stop:0 rgba(255,200,0,0.6), "
		               "stop:1 rgba(255,120,0,0.8)); border-radius: 2px; }"));
	voltRow->addWidget(voltageBar_, 1);

	voltageLabel_ = new QLabel(QStringLiteral("0.0 V"), this);
	voltageLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,200,0,0.85); font-size: 11px; "
		               "font-weight: 600; background: transparent; }"));
	voltageLabel_->setFixedWidth(60);
	voltageLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	voltRow->addWidget(voltageLabel_);
	mainLayout->addLayout(voltRow);

	// Correction readout
	correctionLabel_ = new QLabel(QStringLiteral("Z Corr: 0.000 mm"), this);
	correctionLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
		               "background: transparent; }"));
	mainLayout->addWidget(correctionLabel_);

	// Target voltage spinner
	auto *targetRow = new QHBoxLayout();
	targetRow->setSpacing(6);
	auto *targetLabel = new QLabel(QStringLiteral("Target:"), this);
	targetLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.6); font-size: 10px; "
		               "background: transparent; }"));
	targetRow->addWidget(targetLabel);

	targetSpin_ = new QDoubleSpinBox(this);
	targetSpin_->setRange(50.0, 250.0);
	targetSpin_->setSingleStep(1.0);
	targetSpin_->setSuffix(QStringLiteral(" V"));
	targetSpin_->setValue(120.0);
	targetSpin_->setFixedWidth(90);
	targetRow->addWidget(targetSpin_);
	targetRow->addStretch();
	mainLayout->addLayout(targetRow);

	// Start / Stop buttons
	auto *btnRow = new QHBoxLayout();
	btnRow->setSpacing(6);

	startBtn_ = new QPushButton(QStringLiteral("Start THC"), this);
	startBtn_->setFixedHeight(24);
	startBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(0,200,100,0.15); "
		               "color: rgba(0,200,100,0.85); border: 1px solid rgba(0,200,100,0.3); "
		               "border-radius: 4px; font-size: 10px; font-weight: 600; }"
		               "QPushButton:hover { background: rgba(0,200,100,0.25); }"
		               "QPushButton:disabled { opacity: 0.4; }"));
	btnRow->addWidget(startBtn_);

	stopBtn_ = new QPushButton(QStringLiteral("Stop THC"), this);
	stopBtn_->setFixedHeight(24);
	stopBtn_->setEnabled(false);
	stopBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,80,80,0.15); "
		               "color: rgba(255,80,80,0.85); border: 1px solid rgba(255,80,80,0.3); "
		               "border-radius: 4px; font-size: 10px; font-weight: 600; }"
		               "QPushButton:hover { background: rgba(255,80,80,0.25); }"
		               "QPushButton:disabled { opacity: 0.4; }"));
	btnRow->addWidget(stopBtn_);

	mainLayout->addLayout(btnRow);
}

} // namespace laserapp
