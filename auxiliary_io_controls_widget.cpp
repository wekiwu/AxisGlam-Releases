// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_io_controls_widget.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

constexpr int AuxiliaryIOControlsWidget::kPwmPins[];

// ─── Dark theme styles ──────────────────────────────────────────────────────

static const char *kGroupStyle =
	"QGroupBox { "
	"  color: rgba(100, 200, 140, 0.6); "
	"  font-size: 9px; "
	"  font-weight: 700; "
	"  letter-spacing: 0.8px; "
	"  background: transparent; "
	"  border: 1px solid rgba(100, 200, 140, 0.12); "
	"  border-radius: 4px; "
	"  margin-top: 12px; "
	"  padding-top: 4px; "
	"} "
	"QGroupBox::title { "
	"  subcontrol-origin: margin; "
	"  subcontrol-position: top left; "
	"  left: 8px; "
	"  padding: 0px 4px; "
	"  color: rgba(100, 200, 140, 0.6); "
	"  background: transparent; "
	"}";

static const char *kCheckboxStyle =
	"QCheckBox { "
	"  color: rgba(200, 220, 200, 0.8); "
	"  font-size: 10px; "
	"  spacing: 4px; "
	"  background: transparent; "
	"} "
	"QCheckBox:disabled { "
	"  color: rgba(200, 220, 200, 0.3); "
	"} "
	"QCheckBox::indicator { "
	"  width: 14px; height: 14px; "
	"  border: 1px solid rgba(100, 200, 140, 0.3); "
	"  border-radius: 3px; "
	"  background: rgba(0, 0, 0, 0.2); "
	"} "
	"QCheckBox::indicator:checked { "
	"  background: rgba(100, 200, 140, 0.4); "
	"  border: 1px solid rgba(100, 200, 140, 0.6); "
	"} "
	"QCheckBox::indicator:disabled { "
	"  border: 1px solid rgba(100, 200, 140, 0.1); "
	"  background: rgba(0, 0, 0, 0.1); "
	"}";

static const char *kSliderStyle =
	"QSlider { background: transparent; } "
	"QSlider::groove:horizontal { "
	"  height: 4px; "
	"  background: rgba(100, 200, 140, 0.15); "
	"  border-radius: 2px; "
	"} "
	"QSlider::handle:horizontal { "
	"  width: 12px; height: 12px; "
	"  margin: -4px 0; "
	"  background: rgba(100, 200, 140, 0.6); "
	"  border: 1px solid rgba(100, 200, 140, 0.8); "
	"  border-radius: 6px; "
	"} "
	"QSlider::handle:horizontal:hover { "
	"  background: rgba(100, 200, 140, 0.8); "
	"} "
	"QSlider::handle:horizontal:disabled { "
	"  background: rgba(100, 200, 140, 0.2); "
	"  border: 1px solid rgba(100, 200, 140, 0.15); "
	"} "
	"QSlider::groove:horizontal:disabled { "
	"  background: rgba(100, 200, 140, 0.08); "
	"}";

static const char *kIoLabelStyle =
	"QLabel { "
	"  color: rgba(180, 210, 190, 0.6); "
	"  font-size: 10px; "
	"  background: transparent; "
	"  border: none; "
	"}";

static const char *kIoBtnStyle =
	"QPushButton { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(100, 200, 140, 0.12); "
	"  border: 1px solid rgba(100, 200, 140, 0.25); "
	"  border-radius: 4px; "
	"  padding: 4px 8px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(100, 200, 140, 0.22); "
	"  border: 1px solid rgba(100, 200, 140, 0.4); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(100, 200, 140, 0.3); "
	"} "
	"QPushButton:disabled { "
	"  color: rgba(200, 220, 200, 0.3); "
	"  background: rgba(100, 200, 140, 0.05); "
	"  border: 1px solid rgba(100, 200, 140, 0.1); "
	"}";

static const char *kPwmValueStyle =
	"QLabel { "
	"  color: rgba(100, 200, 140, 0.8); "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"  background: transparent; "
	"  border: none; "
	"}";

// ─── Construction ───────────────────────────────────────────────────────────

AuxiliaryIOControlsWidget::AuxiliaryIOControlsWidget(laserapp::AuxiliaryManager *manager, QWidget *parent)
	: QWidget(parent)
	, manager_(manager)
{
	buildUi();

	pollTimer_ = new QTimer(this);
	pollTimer_->setInterval(500);
	connect(pollTimer_, &QTimer::timeout, this, &AuxiliaryIOControlsWidget::onPollInputs);
}

void AuxiliaryIOControlsWidget::buildUi() {
	auto *scrollArea = new QScrollArea(this);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setStyleSheet(
		QStringLiteral("QScrollArea { background: transparent; border: none; } "
					   "QScrollBar:vertical { width: 5px; background: transparent; } "
					   "QScrollBar::handle:vertical { background: rgba(100,200,140,0.3); border-radius: 2px; } "
					   "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

	auto *container = new QWidget;
	container->setAttribute(Qt::WA_StyledBackground, true);
	container->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *mainLayout = new QVBoxLayout(container);
	mainLayout->setContentsMargins(4, 4, 4, 4);
	mainLayout->setSpacing(4);

	// --- Digital Outputs ---
	digitalOutGroup_ = new QGroupBox(QStringLiteral("Digital Outputs"), container);
	digitalOutGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *doGrid = new QGridLayout(digitalOutGroup_);
	doGrid->setContentsMargins(6, 8, 6, 6);
	doGrid->setSpacing(2);
	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		const int pin = kDigitalOutStart + i;
		auto *cb = new QCheckBox(QStringLiteral("D%1").arg(pin), digitalOutGroup_);
		cb->setStyleSheet(QLatin1String(kCheckboxStyle));
		cb->setEnabled(false);
		digitalOutChecks_[i] = cb;
		doGrid->addWidget(cb, i / 4, i % 4);
		connect(cb, &QCheckBox::toggled, this, [this, pin](bool checked) {
			onDigitalOutputToggled(pin, checked);
		});
	}
	mainLayout->addWidget(digitalOutGroup_);

	// --- Digital Inputs ---
	digitalInGroup_ = new QGroupBox(QStringLiteral("Digital Inputs"), container);
	digitalInGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *diGrid = new QGridLayout(digitalInGroup_);
	diGrid->setContentsMargins(6, 8, 6, 6);
	diGrid->setSpacing(2);
	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		const int pin = kDigitalOutStart + i;
		auto *lbl = new QLabel(QStringLiteral("D%1: --").arg(pin), digitalInGroup_);
		lbl->setStyleSheet(QLatin1String(kIoLabelStyle));
		digitalInLabels_[i] = lbl;
		diGrid->addWidget(lbl, i / 4, i % 4);
	}
	mainLayout->addWidget(digitalInGroup_);

	// --- PWM Controls ---
	pwmGroup_ = new QGroupBox(QStringLiteral("PWM Outputs"), container);
	pwmGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *pwmLayout = new QVBoxLayout(pwmGroup_);
	pwmLayout->setContentsMargins(6, 8, 6, 6);
	pwmLayout->setSpacing(2);
	for (int i = 0; i < kPwmCount; ++i) {
		const int pin = kPwmPins[i];
		auto *row = new QHBoxLayout;
		row->setSpacing(4);
		auto *pinLabel = new QLabel(QStringLiteral("D%1:").arg(pin), pwmGroup_);
		pinLabel->setStyleSheet(QLatin1String(kIoLabelStyle));
		pinLabel->setFixedWidth(28);
		row->addWidget(pinLabel);
		auto *slider = new QSlider(Qt::Horizontal, pwmGroup_);
		slider->setStyleSheet(QLatin1String(kSliderStyle));
		slider->setRange(0, 255);
		slider->setValue(0);
		slider->setEnabled(false);
		pwmSliders_[i] = slider;
		row->addWidget(slider, 1);
		auto *valLabel = new QLabel(QStringLiteral("0"), pwmGroup_);
		valLabel->setStyleSheet(QLatin1String(kPwmValueStyle));
		valLabel->setFixedWidth(28);
		valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		pwmLabels_[i] = valLabel;
		row->addWidget(valLabel);
		pwmLayout->addLayout(row);
		connect(slider, &QSlider::valueChanged, this, [this, pin, i](int val) {
			pwmLabels_[i]->setText(QString::number(val));
			onPwmChanged(pin, val);
		});
	}
	mainLayout->addWidget(pwmGroup_);

	// --- Analog Inputs ---
	analogGroup_ = new QGroupBox(QStringLiteral("Analog Inputs"), container);
	analogGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *aiGrid = new QGridLayout(analogGroup_);
	aiGrid->setContentsMargins(6, 8, 6, 6);
	aiGrid->setSpacing(2);
	for (int i = 0; i < kAnalogCount; ++i) {
		auto *lbl = new QLabel(QStringLiteral("A%1: --").arg(i), analogGroup_);
		lbl->setStyleSheet(QLatin1String(kIoLabelStyle));
		analogLabels_[i] = lbl;
		aiGrid->addWidget(lbl, i / 3, i % 3);
	}
	mainLayout->addWidget(analogGroup_);

	// --- Servo Controls ---
	servoGroup_ = new QGroupBox(QStringLiteral("Servo"), container);
	servoGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *servoLayout = new QVBoxLayout(servoGroup_);
	servoLayout->setContentsMargins(6, 8, 6, 6);
	servoLayout->setSpacing(2);
	for (int i = 0; i < kServoCount; ++i) {
		auto *row = new QHBoxLayout;
		row->setSpacing(4);
		auto *pinCombo = new QComboBox(servoGroup_);
		pinCombo->setStyleSheet(
			QStringLiteral("QComboBox { color: rgba(200,220,200,0.8); "
				"background: rgba(0,0,0,0.2); border: 1px solid rgba(100,200,140,0.25); "
				"border-radius: 3px; padding: 1px 4px; font-size: 10px; } "
				"QComboBox::drop-down { border: none; } "
				"QComboBox QAbstractItemView { color: rgba(200,220,200,0.9); "
				"background: rgba(30,30,30,0.95); border: 1px solid rgba(100,200,140,0.3); }"));
		pinCombo->addItem(QStringLiteral("--"), -1);
		for (int p = kDigitalOutStart; p <= kDigitalOutEnd; ++p) {
			pinCombo->addItem(QStringLiteral("D%1").arg(p), p);
		}
		pinCombo->setFixedWidth(52);
		pinCombo->setEnabled(false);
		servoPinCombos_[i] = pinCombo;
		row->addWidget(pinCombo);
		auto *slider = new QSlider(Qt::Horizontal, servoGroup_);
		slider->setStyleSheet(QLatin1String(kSliderStyle));
		slider->setRange(0, 180);
		slider->setValue(90);
		slider->setEnabled(false);
		servoSliders_[i] = slider;
		row->addWidget(slider, 1);
		auto *valLabel = new QLabel(QStringLiteral("90\xC2\xB0"), servoGroup_);
		valLabel->setStyleSheet(QLatin1String(kPwmValueStyle));
		valLabel->setFixedWidth(32);
		valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		servoLabels_[i] = valLabel;
		row->addWidget(valLabel);
		servoLayout->addLayout(row);
		connect(slider, &QSlider::valueChanged, this, [this, i](int val) {
			servoLabels_[i]->setText(QStringLiteral("%1\xC2\xB0").arg(val));
		});
		connect(slider, &QSlider::sliderReleased, this, [this, i]() {
			onServoChanged(i);
		});
	}
	mainLayout->addWidget(servoGroup_);

	// --- Conveyor Controls ---
	convGroup_ = new QGroupBox(QStringLiteral("Conveyor"), container);
	convGroup_->setStyleSheet(QLatin1String(kGroupStyle));
	auto *convLayout = new QVBoxLayout(convGroup_);
	convLayout->setContentsMargins(6, 8, 6, 6);
	convLayout->setSpacing(4);

	auto *convBtnRow = new QHBoxLayout;
	convBtnRow->setSpacing(3);
	convStartStopBtn_ = new QPushButton(QStringLiteral("Start"), convGroup_);
	convStartStopBtn_->setStyleSheet(QLatin1String(kIoBtnStyle));
	convStartStopBtn_->setCursor(Qt::PointingHandCursor);
	convStartStopBtn_->setEnabled(false);
	convBtnRow->addWidget(convStartStopBtn_);
	convDirBtn_ = new QPushButton(QStringLiteral("Forward"), convGroup_);
	convDirBtn_->setStyleSheet(QLatin1String(kIoBtnStyle));
	convDirBtn_->setCursor(Qt::PointingHandCursor);
	convDirBtn_->setEnabled(false);
	convBtnRow->addWidget(convDirBtn_);
	convLayout->addLayout(convBtnRow);

	auto *convSpeedRow = new QHBoxLayout;
	convSpeedRow->setSpacing(4);
	auto *speedLabel = new QLabel(QStringLiteral("Speed:"), convGroup_);
	speedLabel->setStyleSheet(QLatin1String(kIoLabelStyle));
	convSpeedRow->addWidget(speedLabel);
	convSpeedSlider_ = new QSlider(Qt::Horizontal, convGroup_);
	convSpeedSlider_->setStyleSheet(QLatin1String(kSliderStyle));
	convSpeedSlider_->setRange(0, 255);
	convSpeedSlider_->setValue(128);
	convSpeedSlider_->setEnabled(false);
	convSpeedRow->addWidget(convSpeedSlider_, 1);
	convSpeedLabel_ = new QLabel(QStringLiteral("128"), convGroup_);
	convSpeedLabel_->setStyleSheet(QLatin1String(kPwmValueStyle));
	convSpeedLabel_->setFixedWidth(28);
	convSpeedLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	convSpeedRow->addWidget(convSpeedLabel_);
	convLayout->addLayout(convSpeedRow);

	mainLayout->addWidget(convGroup_);

	mainLayout->addStretch();

	scrollArea->setWidget(container);
	auto *outerLayout = new QVBoxLayout(this);
	outerLayout->setContentsMargins(0, 0, 0, 0);
	outerLayout->addWidget(scrollArea);

	// Connect conveyor buttons
	connect(convStartStopBtn_, &QPushButton::clicked, this, &AuxiliaryIOControlsWidget::onConveyorStartStop);
	connect(convSpeedSlider_, &QSlider::valueChanged, this, &AuxiliaryIOControlsWidget::onConveyorSpeedChanged);
	connect(convDirBtn_, &QPushButton::clicked, this, &AuxiliaryIOControlsWidget::onConveyorDirChanged);
}

void AuxiliaryIOControlsWidget::setCurrentDeviceIndex(int index) {
	currentDeviceIndex_ = index;
	updateUiEnabled();

	if (index >= 0 && index < manager_->deviceCount()) {
		auto *dev = manager_->deviceAt(index);
		if (dev && dev->isConnected()) {
			if (!pollTimer_->isActive()) {
				pollTimer_->start();
			}
		} else {
			pollTimer_->stop();
		}
	} else {
		pollTimer_->stop();
	}
}

void AuxiliaryIOControlsWidget::updateUiEnabled() {
	const bool hasDevice = (currentDeviceIndex_ >= 0
		&& currentDeviceIndex_ < manager_->deviceCount());
	const bool isConn = hasDevice && manager_->deviceAt(currentDeviceIndex_)->isConnected();

	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		digitalOutChecks_[i]->setEnabled(isConn);
	}
	for (int i = 0; i < kPwmCount; ++i) {
		pwmSliders_[i]->setEnabled(isConn);
	}
	convStartStopBtn_->setEnabled(isConn);
	convSpeedSlider_->setEnabled(isConn);
	convDirBtn_->setEnabled(isConn);
	for (int i = 0; i < kServoCount; ++i) {
		servoPinCombos_[i]->setEnabled(isConn);
		servoSliders_[i]->setEnabled(isConn);
	}
}

void AuxiliaryIOControlsWidget::onPollInputs() {
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (!dev || !dev->isConnected()) {
		pollTimer_->stop();
		return;
	}

	// Poll digital inputs
	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		const int pin = kDigitalOutStart + i;
		const int val = dev->digitalRead(pin);
		digitalInLabels_[i]->setText(QStringLiteral("D%1: %2")
			.arg(pin).arg(val >= 0 ? QString::number(val) : QStringLiteral("--")));
	}

	// Poll analog inputs
	for (int i = 0; i < kAnalogCount; ++i) {
		const int val = dev->analogRead(i);
		analogLabels_[i]->setText(QStringLiteral("A%1: %2")
			.arg(i).arg(val >= 0 ? QString::number(val) : QStringLiteral("--")));
	}
}

void AuxiliaryIOControlsWidget::onDigitalOutputToggled(int pin, bool state) {
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (dev && dev->isConnected()) {
		dev->digitalWrite(pin, state ? 1 : 0);
	}
}

void AuxiliaryIOControlsWidget::onPwmChanged(int pin, int value) {
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (dev && dev->isConnected()) {
		dev->setPwm(pin, value);
	}
}

void AuxiliaryIOControlsWidget::onServoChanged(int slot) {
	if (slot < 0 || slot >= kServoCount) return;
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (!dev || !dev->isConnected()) return;
	const int pin = servoPinCombos_[slot]->currentData().toInt();
	if (pin < 0) return;
	const int angle = servoSliders_[slot]->value();
	dev->setServo(pin, angle);
}

void AuxiliaryIOControlsWidget::onConveyorStartStop() {
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (!dev || !dev->isConnected()) return;

	const QString cmd = convRunning_ ? QStringLiteral("CONVEYOR STOP") : QStringLiteral("CONVEYOR START");
	const QString resp = dev->sendCommand(cmd);
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		convRunning_ = !convRunning_;
		convStartStopBtn_->setText(convRunning_ ? QStringLiteral("Stop") : QStringLiteral("Start"));
	}
}

void AuxiliaryIOControlsWidget::onConveyorSpeedChanged(int value) {
	convSpeedLabel_->setText(QString::number(value));
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (dev && dev->isConnected()) {
		dev->sendCommandAsync(QStringLiteral("CONVEYOR SPEED %1").arg(value));
	}
}

void AuxiliaryIOControlsWidget::onConveyorDirChanged() {
	if (currentDeviceIndex_ < 0 || currentDeviceIndex_ >= manager_->deviceCount()) return;
	auto *dev = manager_->deviceAt(currentDeviceIndex_);
	if (!dev || !dev->isConnected()) return;

	convForward_ = !convForward_;
	const QString resp = dev->sendCommand(QStringLiteral("CONVEYOR DIR %1").arg(convForward_ ? 0 : 1));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		convDirBtn_->setText(convForward_ ? QStringLiteral("Forward") : QStringLiteral("Reverse"));
	} else {
		convForward_ = !convForward_; // revert
	}
}
