// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "accessory_controls_widget.h"
#include "machine_session.h"
#include "vacuum_table_controller.h"
#include "dust_collection_controller.h"
#include "enclosure_controller.h"
#include "variable_air_assist_controller.h"
#include "conveyor_controller.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace laserapp {

static QLabel *makeAccSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.35); "
		               "font-size: 8px; font-weight: 700; letter-spacing: 1px; "
		               "background: transparent; border: none; padding: 0px; }"));
	return lbl;
}

static QPushButton *makeToggleBtn(const QString &text, bool active, QWidget *parent) {
	auto *btn = new QPushButton(text, parent);
	btn->setCheckable(true);
	btn->setChecked(active);
	btn->setFixedHeight(22);
	btn->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,255,255,0.06); "
		               "color: rgba(255,255,255,0.6); border: 1px solid rgba(255,255,255,0.12); "
		               "border-radius: 4px; font-size: 9px; font-weight: 600; padding: 0 8px; }"
		               "QPushButton:checked { background: rgba(64,180,255,0.20); "
		               "color: rgba(64,180,255,0.90); border-color: rgba(64,180,255,0.3); }"
		               "QPushButton:hover { background: rgba(255,255,255,0.10); }"));
	return btn;
}

AccessoryControlsWidget::AccessoryControlsWidget(QWidget *parent)
	: QWidget(parent) {}

void AccessoryControlsWidget::setSession(MachineSession *session)
{
	session_ = session;
	rebuildUi();
}

void AccessoryControlsWidget::rebuildUi()
{
	// Clear existing
	auto *old = layout();
	if (old) {
		QLayoutItem *item;
		while ((item = old->takeAt(0)) != nullptr) {
			delete item->widget();
			delete item;
		}
		delete old;
	}

	if (!session_) return;

	const bool hasVacuum = (session_->vacuumTable() != nullptr);
	const bool hasDust = (session_->dustCollection() != nullptr);
	const bool hasEnclosure = (session_->enclosure() != nullptr);
	const bool hasAirAssist = (session_->airAssist() != nullptr);
	const bool hasConveyor = (session_->conveyor() != nullptr);

	if (!hasVacuum && !hasDust && !hasEnclosure && !hasAirAssist && !hasConveyor) {
		hide();
		return;
	}

	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(6);

	// Overall section header
	mainLayout->addWidget(makeAccSectionLabel(QStringLiteral("ACCESSORIES"), this));

	if (hasVacuum) buildVacuumSection(mainLayout);
	if (hasDust) buildDustSection(mainLayout);
	if (hasEnclosure) buildEnclosureSection(mainLayout);
	if (hasAirAssist) buildAirAssistSection(mainLayout);
	if (hasConveyor) buildConveyorSection(mainLayout);

	show();
}

void AccessoryControlsWidget::buildVacuumSection(QVBoxLayout *layout)
{
	auto *vac = session_->vacuumTable();
	if (!vac) return;

	layout->addWidget(makeAccSectionLabel(QStringLiteral("VACUUM TABLE"), this));

	auto *pumpRow = new QHBoxLayout();
	pumpRow->setSpacing(4);
	auto *pumpBtn = makeToggleBtn(QStringLiteral("Pump"), vac->isPumpRunning(), this);
	connect(pumpBtn, &QPushButton::toggled, this, [vac](bool on) {
		if (on) vac->startPump(); else vac->stopPump();
	});
	pumpRow->addWidget(pumpBtn);

	auto *allOnBtn = new QPushButton(QStringLiteral("All On"), this);
	allOnBtn->setFixedHeight(22);
	allOnBtn->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,255,255,0.06); "
		               "color: rgba(255,255,255,0.6); border: 1px solid rgba(255,255,255,0.12); "
		               "border-radius: 4px; font-size: 9px; padding: 0 6px; }"));
	connect(allOnBtn, &QPushButton::clicked, vac, &VacuumTableController::enableAllZones);
	pumpRow->addWidget(allOnBtn);

	auto *allOffBtn = new QPushButton(QStringLiteral("All Off"), this);
	allOffBtn->setFixedHeight(22);
	allOffBtn->setStyleSheet(allOnBtn->styleSheet());
	connect(allOffBtn, &QPushButton::clicked, vac, &VacuumTableController::disableAllZones);
	pumpRow->addWidget(allOffBtn);
	pumpRow->addStretch();

	layout->addLayout(pumpRow);

	// Zone toggle buttons
	for (int i = 0; i < vac->zoneCount(); ++i) {
		const auto zone = vac->zoneAt(i);
		auto *zoneBtn = makeToggleBtn(
			zone.label.isEmpty() ? QStringLiteral("Zone %1").arg(i) : zone.label,
			zone.enabled, this);
		connect(zoneBtn, &QPushButton::toggled, this, [vac, i](bool on) {
			if (on) vac->enableZone(i); else vac->disableZone(i);
		});
		layout->addWidget(zoneBtn);
	}
}

void AccessoryControlsWidget::buildDustSection(QVBoxLayout *layout)
{
	auto *dust = session_->dustCollection();
	if (!dust) return;

	layout->addWidget(makeAccSectionLabel(QStringLiteral("DUST COLLECTION"), this));

	auto *row = new QHBoxLayout();
	row->setSpacing(4);
	auto *toggleBtn = makeToggleBtn(QStringLiteral("Collector"), dust->isRunning(), this);
	connect(toggleBtn, &QPushButton::toggled, this, [dust](bool on) {
		if (on) dust->start(); else dust->stop();
	});
	row->addWidget(toggleBtn);

	auto *statusLabel = new QLabel(this);
	statusLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
		               "background: transparent; }"));
	statusLabel->setText(dust->isClogged()
		? QStringLiteral("CLOGGED") : QStringLiteral("OK"));
	row->addWidget(statusLabel);
	row->addStretch();

	connect(dust, &DustCollectionController::clogDetected, statusLabel, [statusLabel]() {
		statusLabel->setText(QStringLiteral("CLOGGED"));
		statusLabel->setStyleSheet(
			QStringLiteral("QLabel { color: #ff4444; font-size: 9px; font-weight: bold; "
			               "background: transparent; }"));
	});
	connect(dust, &DustCollectionController::clogCleared, statusLabel, [statusLabel]() {
		statusLabel->setText(QStringLiteral("OK"));
		statusLabel->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
			               "background: transparent; }"));
	});

	layout->addLayout(row);
}

void AccessoryControlsWidget::buildEnclosureSection(QVBoxLayout *layout)
{
	auto *enc = session_->enclosure();
	if (!enc) return;

	layout->addWidget(makeAccSectionLabel(QStringLiteral("ENCLOSURE"), this));

	// Door status
	auto *doorLabel = new QLabel(this);
	doorLabel->setText(enc->isDoorClosed()
		? QStringLiteral("Door: CLOSED") : QStringLiteral("Door: OPEN"));
	doorLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.6); font-size: 9px; "
		               "background: transparent; }"));
	layout->addWidget(doorLabel);

	connect(enc, &EnclosureController::doorStateChanged, doorLabel, [doorLabel](bool closed) {
		doorLabel->setText(closed ? QStringLiteral("Door: CLOSED") : QStringLiteral("Door: OPEN"));
	});

	// Exhaust slider
	auto *exRow = new QHBoxLayout();
	exRow->setSpacing(4);
	auto *exLabel = new QLabel(QStringLiteral("Exhaust:"), this);
	exLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
		               "background: transparent; }"));
	exRow->addWidget(exLabel);

	auto *exSlider = new QSlider(Qt::Horizontal, this);
	exSlider->setRange(0, 255);
	exSlider->setValue(enc->exhaustSpeed());
	exSlider->setFixedHeight(16);
	exRow->addWidget(exSlider, 1);
	connect(exSlider, &QSlider::valueChanged, this, [enc](int v) {
		enc->setExhaustSpeed(v);
	});
	layout->addLayout(exRow);

	// Lighting slider
	auto *ltRow = new QHBoxLayout();
	ltRow->setSpacing(4);
	auto *ltLabel = new QLabel(QStringLiteral("Lights:"), this);
	ltLabel->setStyleSheet(exLabel->styleSheet());
	ltRow->addWidget(ltLabel);

	auto *ltSlider = new QSlider(Qt::Horizontal, this);
	ltSlider->setRange(0, 255);
	ltSlider->setValue(enc->lightingBrightness());
	ltSlider->setFixedHeight(16);
	ltRow->addWidget(ltSlider, 1);
	connect(ltSlider, &QSlider::valueChanged, this, [enc](int v) {
		enc->setLightingBrightness(v);
	});
	layout->addLayout(ltRow);
}

void AccessoryControlsWidget::buildAirAssistSection(QVBoxLayout *layout)
{
	auto *air = session_->airAssist();
	if (!air) return;

	layout->addWidget(makeAccSectionLabel(QStringLiteral("AIR ASSIST"), this));

	auto *row = new QHBoxLayout();
	row->setSpacing(4);

	auto *lowBtn = new QPushButton(QStringLiteral("Low"), this);
	lowBtn->setFixedHeight(22);
	lowBtn->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,255,255,0.06); "
		               "color: rgba(255,255,255,0.6); border: 1px solid rgba(255,255,255,0.12); "
		               "border-radius: 4px; font-size: 9px; padding: 0 8px; }"
		               "QPushButton:hover { background: rgba(255,255,255,0.10); }"));
	connect(lowBtn, &QPushButton::clicked, air, &VariableAirAssistController::setLowPreset);
	row->addWidget(lowBtn);

	auto *highBtn = new QPushButton(QStringLiteral("High"), this);
	highBtn->setFixedHeight(22);
	highBtn->setStyleSheet(lowBtn->styleSheet());
	connect(highBtn, &QPushButton::clicked, air, &VariableAirAssistController::setHighPreset);
	row->addWidget(highBtn);

	auto *offBtn = new QPushButton(QStringLiteral("Off"), this);
	offBtn->setFixedHeight(22);
	offBtn->setStyleSheet(lowBtn->styleSheet());
	connect(offBtn, &QPushButton::clicked, air, &VariableAirAssistController::turnOff);
	row->addWidget(offBtn);

	row->addStretch();
	layout->addLayout(row);

	// Pressure slider
	auto *sliderRow = new QHBoxLayout();
	sliderRow->setSpacing(4);
	auto *pLabel = new QLabel(QStringLiteral("Pressure:"), this);
	pLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
		               "background: transparent; }"));
	sliderRow->addWidget(pLabel);

	auto *pSlider = new QSlider(Qt::Horizontal, this);
	pSlider->setRange(0, 255);
	pSlider->setValue(air->currentPwm());
	pSlider->setFixedHeight(16);
	sliderRow->addWidget(pSlider, 1);
	connect(pSlider, &QSlider::valueChanged, this, [air](int v) {
		air->setPressure(v);
	});
	layout->addLayout(sliderRow);
}

void AccessoryControlsWidget::buildConveyorSection(QVBoxLayout *layout)
{
	auto *conv = session_->conveyor();
	if (!conv) return;

	layout->addWidget(makeAccSectionLabel(QStringLiteral("CONVEYOR"), this));

	auto *row = new QHBoxLayout();
	row->setSpacing(4);

	auto *startBtn = makeToggleBtn(QStringLiteral("Run"), conv->isRunning(), this);
	connect(startBtn, &QPushButton::toggled, this, [conv](bool on) {
		if (on) conv->startConveyor(); else conv->stopConveyor();
	});
	row->addWidget(startBtn);

	auto *dirBtn = makeToggleBtn(
		conv->isForward() ? QStringLiteral("FWD") : QStringLiteral("REV"),
		conv->isForward(), this);
	connect(dirBtn, &QPushButton::toggled, this, [conv, dirBtn](bool fwd) {
		conv->setDirection(fwd);
		dirBtn->setText(fwd ? QStringLiteral("FWD") : QStringLiteral("REV"));
	});
	row->addWidget(dirBtn);
	row->addStretch();
	layout->addLayout(row);

	// Speed slider
	auto *spdRow = new QHBoxLayout();
	spdRow->setSpacing(4);
	auto *spdLabel = new QLabel(QStringLiteral("Speed:"), this);
	spdLabel->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255,255,255,0.5); font-size: 9px; "
		               "background: transparent; }"));
	spdRow->addWidget(spdLabel);

	auto *spdSlider = new QSlider(Qt::Horizontal, this);
	spdSlider->setRange(0, 255);
	spdSlider->setValue(conv->speed());
	spdSlider->setFixedHeight(16);
	spdRow->addWidget(spdSlider, 1);
	connect(spdSlider, &QSlider::valueChanged, this, [conv](int v) {
		conv->setSpeed(v);
	});
	layout->addLayout(spdRow);
}

} // namespace laserapp
