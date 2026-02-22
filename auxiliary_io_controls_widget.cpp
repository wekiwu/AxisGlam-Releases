#include "pch.h"
#include "auxiliary_io_controls_widget.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

constexpr int AuxiliaryIOControlsWidget::kPwmPins[];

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

	auto *container = new QWidget;
	auto *mainLayout = new QVBoxLayout(container);
	mainLayout->setContentsMargins(4, 4, 4, 4);
	mainLayout->setSpacing(4);

	// --- Digital Outputs ---
	digitalOutGroup_ = new QGroupBox(QStringLiteral("Digital Outputs"), container);
	auto *doGrid = new QGridLayout(digitalOutGroup_);
	doGrid->setContentsMargins(4, 4, 4, 4);
	doGrid->setSpacing(2);
	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		const int pin = kDigitalOutStart + i;
		auto *cb = new QCheckBox(QStringLiteral("D%1").arg(pin), digitalOutGroup_);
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
	auto *diGrid = new QGridLayout(digitalInGroup_);
	diGrid->setContentsMargins(4, 4, 4, 4);
	diGrid->setSpacing(2);
	for (int i = 0; i < (kDigitalOutEnd - kDigitalOutStart + 1); ++i) {
		const int pin = kDigitalOutStart + i;
		auto *lbl = new QLabel(QStringLiteral("D%1: --").arg(pin), digitalInGroup_);
		lbl->setStyleSheet(QStringLiteral("font-size: 10px; color: #aaa;"));
		digitalInLabels_[i] = lbl;
		diGrid->addWidget(lbl, i / 4, i % 4);
	}
	mainLayout->addWidget(digitalInGroup_);

	// --- PWM Controls ---
	pwmGroup_ = new QGroupBox(QStringLiteral("PWM Outputs"), container);
	auto *pwmLayout = new QVBoxLayout(pwmGroup_);
	pwmLayout->setContentsMargins(4, 4, 4, 4);
	pwmLayout->setSpacing(2);
	for (int i = 0; i < kPwmCount; ++i) {
		const int pin = kPwmPins[i];
		auto *row = new QHBoxLayout;
		row->addWidget(new QLabel(QStringLiteral("D%1:").arg(pin), pwmGroup_));
		auto *slider = new QSlider(Qt::Horizontal, pwmGroup_);
		slider->setRange(0, 255);
		slider->setValue(0);
		slider->setEnabled(false);
		pwmSliders_[i] = slider;
		row->addWidget(slider, 1);
		auto *valLabel = new QLabel(QStringLiteral("0"), pwmGroup_);
		valLabel->setFixedWidth(30);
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
	auto *aiGrid = new QGridLayout(analogGroup_);
	aiGrid->setContentsMargins(4, 4, 4, 4);
	aiGrid->setSpacing(2);
	for (int i = 0; i < kAnalogCount; ++i) {
		auto *lbl = new QLabel(QStringLiteral("A%1: --").arg(i), analogGroup_);
		lbl->setStyleSheet(QStringLiteral("font-size: 10px; color: #aaa;"));
		analogLabels_[i] = lbl;
		aiGrid->addWidget(lbl, i / 3, i % 3);
	}
	mainLayout->addWidget(analogGroup_);

	// --- Conveyor Controls ---
	convGroup_ = new QGroupBox(QStringLiteral("Conveyor"), container);
	auto *convLayout = new QVBoxLayout(convGroup_);
	convLayout->setContentsMargins(4, 4, 4, 4);
	convLayout->setSpacing(4);

	auto *convBtnRow = new QHBoxLayout;
	convStartStopBtn_ = new QPushButton(QStringLiteral("Start"), convGroup_);
	convStartStopBtn_->setEnabled(false);
	convBtnRow->addWidget(convStartStopBtn_);
	convDirBtn_ = new QPushButton(QStringLiteral("Forward"), convGroup_);
	convDirBtn_->setEnabled(false);
	convBtnRow->addWidget(convDirBtn_);
	convLayout->addLayout(convBtnRow);

	auto *convSpeedRow = new QHBoxLayout;
	convSpeedRow->addWidget(new QLabel(QStringLiteral("Speed:"), convGroup_));
	convSpeedSlider_ = new QSlider(Qt::Horizontal, convGroup_);
	convSpeedSlider_->setRange(0, 255);
	convSpeedSlider_->setValue(128);
	convSpeedSlider_->setEnabled(false);
	convSpeedRow->addWidget(convSpeedSlider_, 1);
	convSpeedLabel_ = new QLabel(QStringLiteral("128"), convGroup_);
	convSpeedLabel_->setFixedWidth(30);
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
