// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_control_compartment.h"
#include "laser_controller.h"
#include "machine_session.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QComboBox>
#include <QKeyEvent>
#include <QSettings>

namespace laserapp {

// ─── Styling helpers ────────────────────────────────────────────────────────

static QLabel *makeSectionLabel(const QString &text, const QColor &accent, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(%1,%2,%3,0.50); "
		               "font-size: 8px; font-weight: 700; letter-spacing: 1px; "
		               "background: transparent; border: none; padding: 0px; }")
		.arg(accent.red()).arg(accent.green()).arg(accent.blue()));
	return lbl;
}

// ---------------------------------------------------------------------------

static QColor accentForCategory(MachineCategory cat) {
	switch (cat) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:   return QColor(255, 80, 80);
	case MachineCategory::CncMill:       return QColor(64, 180, 255);
	case MachineCategory::Printer3D:     return QColor(255, 120, 50);
	case MachineCategory::MultiAxisRobot:return QColor(180, 100, 255);
	case MachineCategory::PlasmaTable:   return QColor(255, 200, 0);
	case MachineCategory::VinylCutter:   return QColor(100, 255, 200);
	}
	return QColor(64, 180, 255);
}

// ---------------------------------------------------------------------------

double MachineControlCompartment::jogFeedForStep(double stepMm)
{
	// Scale: 0.01mm → 100 mm/min, 0.1mm → 300, 1mm → 1000, 10mm → 3000, 100mm → 5000
	if (stepMm <= 0.01) return 100;
	if (stepMm <= 0.1) return 300;
	if (stepMm <= 1.0) return 1000;
	if (stepMm <= 10.0) return 3000;
	return 5000;
}

MachineControlCompartment::MachineControlCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("MACHINE CONTROL"), QColor(64, 180, 255), 320, 0);
	setMaximumHeight(600);
	createContent();
}

void MachineControlCompartment::createContent()
{
	rebuildForCategory();
}

void MachineControlCompartment::setController(LaserController *ctrl)
{
	controller_ = ctrl;
	if (cncControls_) cncControls_->setController(ctrl);
	if (printerControls_) printerControls_->setController(ctrl);

	if (dro_) {
		connect(dro_, &DroWidget::zeroAxisRequested, this, [this](char axis) {
			if (controller_)
				controller_->sendCommand(QStringLiteral("G10 L20 P0 %1 0").arg(QChar(axis)));
		});
		connect(dro_, &DroWidget::zeroAllRequested, this, [this]() {
			if (controller_)
				controller_->sendCommand(QStringLiteral("G10 L20 P0 X0 Y0 Z0"));
		});
	}
}

void MachineControlCompartment::setSession(MachineSession *session)
{
	session_ = session;
	if (accessoryControls_)
		accessoryControls_->setSession(session);
	if (plasmaControls_ && session)
		plasmaControls_->setThcController(session->plasmaTHC());
}

void MachineControlCompartment::setMachineCategory(MachineCategory cat)
{
	if (cat == category_) return;
	category_ = cat;
	rebuildForCategory();
}

void MachineControlCompartment::rebuildForCategory()
{
	// Clear existing content
	auto *layout = contentLayout();
	if (!layout) return;

	QLayoutItem *item;
	while ((item = layout->takeAt(0)) != nullptr) {
		delete item->widget();
		delete item;
	}
	dro_ = nullptr;
	cncControls_ = nullptr;
	printerControls_ = nullptr;
	plasmaControls_ = nullptr;
	accessoryControls_ = nullptr;
	eStopBtn_ = nullptr;
	homeAllBtn_ = nullptr;
	homeXBtn_ = nullptr;
	homeYBtn_ = nullptr;
	homeZBtn_ = nullptr;
	stateLabel_ = nullptr;
	feedOverrideSlider_ = nullptr;
	feedOverrideLabel_ = nullptr;
	spindleOverrideSlider_ = nullptr;
	spindleOverrideLabel_ = nullptr;
	jogStepCombo_ = nullptr;

	const QColor accent = accentForCategory(category_);

	// ── E-STOP (always at the very top) ─────────────────────────────
	buildEStopSection(layout, accent);

	// ── MACHINE STATE indicator ─────────────────────────────────────
	buildStateIndicator(layout, accent);

	// POSITION section header
	layout->addWidget(makeSectionLabel(QStringLiteral("POSITION"), accent, getContentWidget()));
	layout->addSpacing(2);

	// DRO is always present
	dro_ = new DroWidget();

	switch (category_) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:
	case MachineCategory::VinylCutter:
		// Laser/cutter: simple X/Y/Z DRO
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);
		break;

	case MachineCategory::PlasmaTable: {
		// Plasma: X/Y/Z DRO + THC controls
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		plasmaControls_ = new PlasmaControlsWidget();
		layout->addWidget(plasmaControls_);
		break;
	}

	case MachineCategory::CncMill: {
		// CNC: XYZ DRO + spindle + coolant + tool
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		dro_->setShowSpindleSpeed(true);
		dro_->setShowActiveWcs(true);
		dro_->setShowActiveTool(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		cncControls_ = new CncControlsWidget();
		if (controller_) cncControls_->setController(controller_);
		layout->addWidget(cncControls_);
		break;
	}

	case MachineCategory::Printer3D: {
		// 3D printer: XYZ DRO + temperatures
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		printerControls_ = new PrinterControlsWidget();
		if (controller_) printerControls_->setController(controller_);
		layout->addWidget(printerControls_);
		break;
	}

	case MachineCategory::MultiAxisRobot:
		// Robot: 6-axis DRO
		dro_->setVisibleAxes({'X', 'Y', 'Z', 'A', 'B', 'C'});
		dro_->setShowFeedRate(true);
		dro_->setShowActiveTool(true);
		layout->addWidget(dro_);
		break;
	}

	// Update title/color based on category
	switch (category_) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:
		setCompartmentStyle(QStringLiteral("LASER CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::CncMill:
		setCompartmentStyle(QStringLiteral("CNC CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::Printer3D:
		setCompartmentStyle(QStringLiteral("3D PRINTER"), accent, 320, 0);
		break;
	case MachineCategory::MultiAxisRobot:
		setCompartmentStyle(QStringLiteral("ROBOT CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::PlasmaTable:
		setCompartmentStyle(QStringLiteral("PLASMA CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::VinylCutter:
		setCompartmentStyle(QStringLiteral("BLADE CONTROL"), accent, 320, 0);
		break;
	}

	// Accessory controls — shown for all categories when a session has accessories
	layout->addSpacing(6);
	accessoryControls_ = new AccessoryControlsWidget();
	if (session_)
		accessoryControls_->setSession(session_);
	layout->addWidget(accessoryControls_);

	// ── HOMING section ──────────────────────────────────────────────
	buildHomingSection(layout, accent);

	// ── JOG CONTROLS ────────────────────────────────────────────────
	buildJogSection(layout, accent);

	// ── OVERRIDE SLIDERS ────────────────────────────────────────────
	buildOverrideSliders(layout, accent);

	setMaximumHeight(900);
	// Trigger re-layout if already visible
	if (isVisible()) {
		adjustSize();
	}
}

void MachineControlCompartment::updateFromStatus(const ControllerStatus &status)
{
	if (dro_) dro_->updateFromStatus(status);
	if (cncControls_) {
		cncControls_->updateSpindleSpeed(status.spindleSpeed);
		cncControls_->updateActiveTool(status.activeTool);
	}
	updateMachineState(status.stateString);
}

void MachineControlCompartment::updateThermalState(const ThermalState &state)
{
	if (printerControls_)
		printerControls_->updateThermalState(state);
}

// ─── Section builders ────────────────────────────────────────────────────────

void MachineControlCompartment::buildEStopSection(QVBoxLayout *layout, const QColor & /*accent*/)
{
	eStopBtn_ = new QPushButton(QStringLiteral("\u26A0  E-STOP"), getContentWidget());
	eStopBtn_->setMinimumHeight(48);
	eStopBtn_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	eStopBtn_->setStyleSheet(
		QStringLiteral(
			"QPushButton { background: #cc0000; color: white; font-size: 16px; "
			"font-weight: bold; border: 2px solid #ff3333; border-radius: 6px; padding: 6px; } "
			"QPushButton:hover { background: #ff0000; } "
			"QPushButton:pressed { background: #990000; }"));
	eStopBtn_->setToolTip(QStringLiteral("Emergency Stop \u2014 sends soft reset to machine"));
	connect(eStopBtn_, &QPushButton::clicked, this, [this]() { onEStop(); });
	layout->addWidget(eStopBtn_);
	layout->addSpacing(6);
}

void MachineControlCompartment::buildHomingSection(QVBoxLayout *layout, const QColor &accent)
{
	layout->addSpacing(6);
	layout->addWidget(makeSectionLabel(QStringLiteral("HOMING"), accent, getContentWidget()));
	layout->addSpacing(2);

	auto *homingRow = new QHBoxLayout();
	homingRow->setSpacing(4);

	const QString btnStyle = QStringLiteral(
		"QPushButton { background: rgba(255,255,255,0.07); color: #ddd; font-size: 10px; "
		"font-weight: 600; border: 1px solid rgba(255,255,255,0.12); border-radius: 4px; "
		"padding: 5px 8px; } "
		"QPushButton:hover { background: rgba(255,255,255,0.14); }");

	homeAllBtn_ = new QPushButton(QStringLiteral("Home All"), getContentWidget());
	homeAllBtn_->setStyleSheet(btnStyle);
	homeAllBtn_->setToolTip(QStringLiteral("Home all axes ($H)"));
	connect(homeAllBtn_, &QPushButton::clicked, this, [this]() { onHomeAll(); });
	homingRow->addWidget(homeAllBtn_);

	homeXBtn_ = new QPushButton(QStringLiteral("X"), getContentWidget());
	homeXBtn_->setStyleSheet(btnStyle);
	homeXBtn_->setToolTip(QStringLiteral("Home X axis ($HX)"));
	connect(homeXBtn_, &QPushButton::clicked, this, [this]() { onHomeAxis(QStringLiteral("X")); });
	homingRow->addWidget(homeXBtn_);

	homeYBtn_ = new QPushButton(QStringLiteral("Y"), getContentWidget());
	homeYBtn_->setStyleSheet(btnStyle);
	homeYBtn_->setToolTip(QStringLiteral("Home Y axis ($HY)"));
	connect(homeYBtn_, &QPushButton::clicked, this, [this]() { onHomeAxis(QStringLiteral("Y")); });
	homingRow->addWidget(homeYBtn_);

	homeZBtn_ = new QPushButton(QStringLiteral("Z"), getContentWidget());
	homeZBtn_->setStyleSheet(btnStyle);
	homeZBtn_->setToolTip(QStringLiteral("Home Z axis ($HZ)"));
	connect(homeZBtn_, &QPushButton::clicked, this, [this]() { onHomeAxis(QStringLiteral("Z")); });
	homingRow->addWidget(homeZBtn_);

	layout->addLayout(homingRow);

	// Go to Zero button
	auto *goZeroBtn = new QPushButton(QStringLiteral("Go to Zero"), getContentWidget());
	goZeroBtn->setStyleSheet(btnStyle);
	goZeroBtn->setFixedHeight(28);
	goZeroBtn->setToolTip(QStringLiteral("Rapid to work coordinate zero (G0 X0 Y0)"));
	connect(goZeroBtn, &QPushButton::clicked, this, [this]() {
		if (controller_) controller_->sendCommand(QStringLiteral("G0 X0 Y0"));
	});
	layout->addWidget(goZeroBtn);
}

void MachineControlCompartment::buildStateIndicator(QVBoxLayout *layout, const QColor &accent)
{
	layout->addWidget(makeSectionLabel(QStringLiteral("STATE"), accent, getContentWidget()));
	layout->addSpacing(2);

	stateLabel_ = new QLabel(QStringLiteral("Disconnected"), getContentWidget());
	stateLabel_->setAlignment(Qt::AlignCenter);
	updateMachineState(QStringLiteral("Disconnected"));
	layout->addWidget(stateLabel_);
	layout->addSpacing(4);
}

void MachineControlCompartment::buildJogSection(QVBoxLayout *layout, const QColor &accent)
{
	layout->addSpacing(6);
	layout->addWidget(makeSectionLabel(QStringLiteral("JOG CONTROLS"), accent, getContentWidget()));
	layout->addSpacing(2);

	// Step size combo
	auto *stepRow = new QHBoxLayout();
	stepRow->setSpacing(4);
	auto *stepLabel = new QLabel(QStringLiteral("Step:"), getContentWidget());
	stepLabel->setStyleSheet(QStringLiteral("QLabel { color: rgba(200,200,210,0.6); font-size: 9px; background: transparent; border: none; }"));
	stepRow->addWidget(stepLabel);

	jogStepCombo_ = new QComboBox(getContentWidget());
	jogStepCombo_->addItems({QStringLiteral("0.01"), QStringLiteral("0.1"), QStringLiteral("1"),
	                         QStringLiteral("10"), QStringLiteral("100")});
	jogStepCombo_->setCurrentIndex(2); // 1mm default
	jogStepCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background: rgba(0,0,0,0.2); "
		"color: rgba(200,200,210,0.85); border: 1px solid rgba(255,255,255,0.12); "
		"border-radius: 3px; font-size: 9px; padding: 2px 6px; }"));
	jogStepCombo_->setToolTip(QStringLiteral("Jog step size (use +/- keys to change)"));
	{
		QSettings s;
		const int savedIdx = s.value(QStringLiteral("MachineControl/jogStep"), 2).toInt();
		jogStepCombo_->setCurrentIndex(qBound(0, savedIdx, jogStepCombo_->count() - 1));
	}
	connect(jogStepCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int idx) {
		QSettings s;
		s.setValue(QStringLiteral("MachineControl/jogStep"), idx);
	});
	stepRow->addWidget(jogStepCombo_);
	stepRow->addStretch();
	layout->addLayout(stepRow);

	layout->addSpacing(2);

	// Jog pad grid: Y+, X- X+, Y-, Z+ Z-
	auto *padGrid = new QGridLayout();
	padGrid->setSpacing(4);

	const QString jogBtnStyle = QStringLiteral(
		"QPushButton { background: rgba(255,255,255,0.07); color: #ddd; font-size: 10px; "
		"font-weight: 600; border: 1px solid rgba(255,255,255,0.12); border-radius: 4px; } "
		"QPushButton:hover { background: rgba(255,255,255,0.14); } "
		"QPushButton:pressed { background: rgba(255,255,255,0.20); }");

	auto makeJogBtn = [this, &jogBtnStyle](const QString &label, const QString &axis, int dir, const QString &tooltip) {
		auto *btn = new QPushButton(label, getContentWidget());
		btn->setFixedSize(40, 32);
		btn->setStyleSheet(jogBtnStyle);
		btn->setToolTip(tooltip);
		connect(btn, &QPushButton::clicked, this, [this, axis, dir]() {
			if (!controller_) return;
			double stepVal = jogStepCombo_->currentText().toDouble();
			double step = stepVal * dir;
			const double feed = jogFeedForStep(stepVal);
			const char axisChar = axis.isEmpty() ? 'X' : axis.at(0).toLatin1();
			if (!controller_->jogAxes({ qMakePair(axisChar, step) }, feed)) {
				controller_->sendCommand(QStringLiteral("$J=G91 %1%2 F%3").arg(axis).arg(step).arg(feed));
			}
		});
		return btn;
	};

	padGrid->addWidget(makeJogBtn(QStringLiteral("Y+"), QStringLiteral("Y"), 1, QStringLiteral("Jog Y+ (\u2191 key)")), 0, 1);
	padGrid->addWidget(makeJogBtn(QStringLiteral("X\u2212"), QStringLiteral("X"), -1, QStringLiteral("Jog X\u2212 (\u2190 key)")), 1, 0);
	padGrid->addWidget(makeJogBtn(QStringLiteral("X+"), QStringLiteral("X"), 1, QStringLiteral("Jog X+ (\u2192 key)")), 1, 2);
	padGrid->addWidget(makeJogBtn(QStringLiteral("Y\u2212"), QStringLiteral("Y"), -1, QStringLiteral("Jog Y\u2212 (\u2193 key)")), 2, 1);
	padGrid->addWidget(makeJogBtn(QStringLiteral("Z+"), QStringLiteral("Z"), 1, QStringLiteral("Jog Z+ (PgUp key)")), 0, 3);
	padGrid->addWidget(makeJogBtn(QStringLiteral("Z\u2212"), QStringLiteral("Z"), -1, QStringLiteral("Jog Z\u2212 (PgDn key)")), 2, 3);
	padGrid->addWidget(makeJogBtn(QStringLiteral("A+"), QStringLiteral("A"), 1, QStringLiteral("Jog A+")), 0, 4);
	padGrid->addWidget(makeJogBtn(QStringLiteral("A\u2212"), QStringLiteral("A"), -1, QStringLiteral("Jog A\u2212")), 2, 4);
	padGrid->addWidget(makeJogBtn(QStringLiteral("B+"), QStringLiteral("B"), 1, QStringLiteral("Jog B+")), 0, 5);
	padGrid->addWidget(makeJogBtn(QStringLiteral("B\u2212"), QStringLiteral("B"), -1, QStringLiteral("Jog B\u2212")), 2, 5);
	padGrid->addWidget(makeJogBtn(QStringLiteral("C+"), QStringLiteral("C"), 1, QStringLiteral("Jog C+")), 0, 6);
	padGrid->addWidget(makeJogBtn(QStringLiteral("C\u2212"), QStringLiteral("C"), -1, QStringLiteral("Jog C\u2212")), 2, 6);

	layout->addLayout(padGrid);
}

void MachineControlCompartment::buildOverrideSliders(QVBoxLayout *layout, const QColor &accent)
{
	layout->addSpacing(6);
	layout->addWidget(makeSectionLabel(QStringLiteral("OVERRIDES"), accent, getContentWidget()));
	layout->addSpacing(2);

	const QString sliderStyle = QStringLiteral(
		"QSlider::groove:horizontal { background: rgba(255,255,255,0.08); height: 6px; "
		"border-radius: 3px; } "
		"QSlider::handle:horizontal { background: #ccc; width: 14px; margin: -4px 0; "
		"border-radius: 7px; } "
		"QSlider::handle:horizontal:hover { background: white; }");
	const QString labelStyle = QStringLiteral(
		"QLabel { color: #aaa; font-size: 10px; background: transparent; border: none; }");

	// Feed override
	{
		auto *row = new QHBoxLayout();
		row->setSpacing(6);
		auto *titleLbl = new QLabel(QStringLiteral("Feed"), getContentWidget());
		titleLbl->setStyleSheet(labelStyle);
		titleLbl->setFixedWidth(42);
		row->addWidget(titleLbl);

		feedOverrideSlider_ = new QSlider(Qt::Horizontal, getContentWidget());
		feedOverrideSlider_->setRange(10, 200);
		feedOverrideSlider_->setValue(QSettings().value(QStringLiteral("MachineControl/feedOverride"), 100).toInt());
		feedOverrideSlider_->setStyleSheet(sliderStyle);
		feedOverrideSlider_->setToolTip(QStringLiteral("Feed rate override (10\u2013200%)"));
		row->addWidget(feedOverrideSlider_, 1);

		feedOverrideLabel_ = new QLabel(QStringLiteral("%1%").arg(feedOverrideSlider_->value()), getContentWidget());
		feedOverrideLabel_->setStyleSheet(labelStyle);
		feedOverrideLabel_->setFixedWidth(36);
		feedOverrideLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		row->addWidget(feedOverrideLabel_);

		connect(feedOverrideSlider_, &QSlider::valueChanged, this,
		        [this](int v) { onFeedOverrideChanged(v); });

		layout->addLayout(row);
	}

	// Spindle / laser power override
	{
		auto *row = new QHBoxLayout();
		row->setSpacing(6);
		auto *titleLbl = new QLabel(QStringLiteral("Power"), getContentWidget());
		titleLbl->setStyleSheet(labelStyle);
		titleLbl->setFixedWidth(42);
		row->addWidget(titleLbl);

		spindleOverrideSlider_ = new QSlider(Qt::Horizontal, getContentWidget());
		spindleOverrideSlider_->setRange(10, 200);
		spindleOverrideSlider_->setValue(QSettings().value(QStringLiteral("MachineControl/spindleOverride"), 100).toInt());
		spindleOverrideSlider_->setStyleSheet(sliderStyle);
		spindleOverrideSlider_->setToolTip(QStringLiteral("Spindle / laser power override (10\u2013200%)"));
		row->addWidget(spindleOverrideSlider_, 1);

		spindleOverrideLabel_ = new QLabel(QStringLiteral("%1%").arg(spindleOverrideSlider_->value()), getContentWidget());
		spindleOverrideLabel_->setStyleSheet(labelStyle);
		spindleOverrideLabel_->setFixedWidth(36);
		spindleOverrideLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		row->addWidget(spindleOverrideLabel_);

		connect(spindleOverrideSlider_, &QSlider::valueChanged, this,
		        [this](int v) { onSpindleOverrideChanged(v); });

		layout->addLayout(row);
	}
}

// ─── Slots / actions ─────────────────────────────────────────────────────────

void MachineControlCompartment::onEStop()
{
	if (!controller_) return;
	// Send feed-hold first, then soft-reset (Ctrl+X)
	controller_->pause();
	controller_->sendCommand(QStringLiteral("\x18"));

	// Verify reset took effect within 2 seconds
	QTimer::singleShot(500, this, [this]() {
		if (!controller_) return;
		controller_->requestStatusReport();

		QTimer::singleShot(1500, this, [this]() {
			if (!controller_) return;
			auto st = controller_->status();
			if (st.job != laserapp::JobState::Idle
				&& st.stateString != QStringLiteral("Alarm")) {
				controller_->sendCommand(QStringLiteral("\x18"));
				if (stateLabel_)
					stateLabel_->setText(QStringLiteral("E-STOP: retrying reset..."));
			}
		});
	});
}

void MachineControlCompartment::onHomeAll()
{
	if (!controller_ || !controller_->isConnected()) {
		if (stateLabel_)
			stateLabel_->setText(QStringLiteral("Not connected"));
		return;
	}
	controller_->home();
}

void MachineControlCompartment::onHomeAxis(const QString &axis)
{
	if (!controller_ || !controller_->isConnected()) {
		if (stateLabel_)
			stateLabel_->setText(QStringLiteral("Not connected"));
		return;
	}
	controller_->sendCommand(QStringLiteral("$H%1").arg(axis));
}

void MachineControlCompartment::updateMachineState(const QString &state)
{
	if (!stateLabel_) return;

	struct StateStyle {
		QString bg;
		QString fg;
	};

	StateStyle style;
	const QString s = state.trimmed().toUpper();

	if (s.contains(QStringLiteral("IDLE")))
		style = {QStringLiteral("#1a6b1a"), QStringLiteral("#a0ffa0")};
	else if (s.contains(QStringLiteral("RUN")))
		style = {QStringLiteral("#0055aa"), QStringLiteral("#88ccff")};
	else if (s.contains(QStringLiteral("HOLD")))
		style = {QStringLiteral("#886600"), QStringLiteral("#ffdd66")};
	else if (s.contains(QStringLiteral("ALARM")))
		style = {QStringLiteral("#990000"), QStringLiteral("#ff6666")};
	else if (s.contains(QStringLiteral("DOOR")))
		style = {QStringLiteral("#884400"), QStringLiteral("#ffaa44")};
	else if (s.contains(QStringLiteral("HOME")))
		style = {QStringLiteral("#336633"), QStringLiteral("#99dd99")};
	else if (s.contains(QStringLiteral("SLEEP")))
		style = {QStringLiteral("#333355"), QStringLiteral("#9999cc")};
	else if (s.contains(QStringLiteral("CHECK")))
		style = {QStringLiteral("#555533"), QStringLiteral("#cccc88")};
	else
		style = {QStringLiteral("#333333"), QStringLiteral("#888888")};

	stateLabel_->setText(state.isEmpty() ? QStringLiteral("Disconnected") : state);
	stateLabel_->setStyleSheet(
		QStringLiteral(
			"QLabel { background: %1; color: %2; font-size: 11px; font-weight: 700; "
			"border-radius: 4px; padding: 4px 8px; border: none; }")
		.arg(style.bg, style.fg));
}

void MachineControlCompartment::onFeedOverrideChanged(int value)
{
	if (feedOverrideLabel_)
		feedOverrideLabel_->setText(QStringLiteral("%1%").arg(value));
	if (controller_)
		controller_->overrideFeedRate(value);
	QSettings().setValue(QStringLiteral("MachineControl/feedOverride"), value);
}

void MachineControlCompartment::onSpindleOverrideChanged(int value)
{
	if (spindleOverrideLabel_)
		spindleOverrideLabel_->setText(QStringLiteral("%1%").arg(value));
	if (controller_)
		controller_->overrideLaserPower(value);
	QSettings().setValue(QStringLiteral("MachineControl/spindleOverride"), value);
}

void MachineControlCompartment::keyPressEvent(QKeyEvent *event)
{
	if (!controller_ || !jogStepCombo_) {
		CanvasCompartment::keyPressEvent(event);
		return;
	}

	const double step = jogStepCombo_->currentText().toDouble();
	const double feed = jogFeedForStep(step);
	bool handled = true;

	switch (event->key()) {
	case Qt::Key_Left:
		controller_->sendCommand(QStringLiteral("$J=G91 X%1 F%2").arg(-step).arg(feed));
		break;
	case Qt::Key_Right:
		controller_->sendCommand(QStringLiteral("$J=G91 X%1 F%2").arg(step).arg(feed));
		break;
	case Qt::Key_Up:
		controller_->sendCommand(QStringLiteral("$J=G91 Y%1 F%2").arg(step).arg(feed));
		break;
	case Qt::Key_Down:
		controller_->sendCommand(QStringLiteral("$J=G91 Y%1 F%2").arg(-step).arg(feed));
		break;
	case Qt::Key_PageUp:
		controller_->sendCommand(QStringLiteral("$J=G91 Z%1 F%2").arg(step).arg(feed));
		break;
	case Qt::Key_PageDown:
		controller_->sendCommand(QStringLiteral("$J=G91 Z%1 F%2").arg(-step).arg(feed));
		break;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		if (jogStepCombo_->currentIndex() < jogStepCombo_->count() - 1)
			jogStepCombo_->setCurrentIndex(jogStepCombo_->currentIndex() + 1);
		break;
	case Qt::Key_Minus:
		if (jogStepCombo_->currentIndex() > 0)
			jogStepCombo_->setCurrentIndex(jogStepCombo_->currentIndex() - 1);
		break;
	default:
		handled = false;
		break;
	}

	if (!handled)
		CanvasCompartment::keyPressEvent(event);
}

} // namespace laserapp
