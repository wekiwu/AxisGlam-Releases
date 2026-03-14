// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gear_animator_overlay.h"
#include "mainwindow.h"
#include "gear_animator_dialog.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <cmath>

GearAnimatorOverlay::GearAnimatorOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

GearAnimatorOverlay::~GearAnimatorOverlay() {
	if (animTimer_) animTimer_->stop();
}

// ─── Form ──────────────────────────────────────────────────────────────────

void GearAnimatorOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Basic spur gear pair with live canvas animation.\n"
		"Use 'Full Editor' for advanced modes."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	teeth1Spin_ = new QSpinBox(this);
	teeth1Spin_->setRange(6, 200);
	teeth1Spin_->setValue(20);
	form->addRow(QStringLiteral("Gear 1 teeth:"), teeth1Spin_);
	connect(teeth1Spin_, qOverload<int>(&QSpinBox::valueChanged),
			this, [this](int) { updateStaticPreview(); });

	teeth2Spin_ = new QSpinBox(this);
	teeth2Spin_->setRange(6, 200);
	teeth2Spin_->setValue(40);
	form->addRow(QStringLiteral("Gear 2 teeth:"), teeth2Spin_);
	connect(teeth2Spin_, qOverload<int>(&QSpinBox::valueChanged),
			this, [this](int) { updateStaticPreview(); });

	moduleSpin_ = new QDoubleSpinBox(this);
	moduleSpin_->setRange(0.5, 50.0);
	moduleSpin_->setDecimals(2);
	moduleSpin_->setValue(2.0);
	moduleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Module:"), moduleSpin_);
	connect(moduleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updateStaticPreview(); });

	pressureSpin_ = new QDoubleSpinBox(this);
	pressureSpin_->setRange(5.0, 35.0);
	pressureSpin_->setDecimals(1);
	pressureSpin_->setValue(20.0);
	pressureSpin_->setSuffix(QStringLiteral("\u00B0"));
	form->addRow(QStringLiteral("Pressure angle:"), pressureSpin_);
	connect(pressureSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updateStaticPreview(); });

	backlashSpin_ = new QDoubleSpinBox(this);
	backlashSpin_->setRange(0.0, 5.0);
	backlashSpin_->setDecimals(3);
	backlashSpin_->setValue(0.15);
	backlashSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Backlash:"), backlashSpin_);

	clearanceSpin_ = new QDoubleSpinBox(this);
	clearanceSpin_->setRange(0.0, 10.0);
	clearanceSpin_->setDecimals(3);
	clearanceSpin_->setValue(0.10);
	clearanceSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Root clearance:"), clearanceSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 5.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setValue(0.10);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	// Animation controls
	form->addRow(new QLabel(QStringLiteral("\u2500\u2500\u2500 Animation \u2500\u2500\u2500"), this));

	speedSlider_ = new QSlider(Qt::Horizontal, this);
	speedSlider_->setRange(1, 100);
	speedSlider_->setValue(30);
	speedLabel_ = new QLabel(QStringLiteral("30 RPM"), this);
	speedLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.7); font-size: 10px;"));
	form->addRow(QStringLiteral("Speed:"), speedSlider_);
	form->addRow(QString(), speedLabel_);
	connect(speedSlider_, &QSlider::valueChanged, this, [this](int v) {
		speedLabel_->setText(QStringLiteral("%1 RPM").arg(v));
	});

	playBtn_ = new QPushButton(QStringLiteral("\u25B6 Play"), this);
	playBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background: rgba(80,200,120,0.8); color: white; "
		"border: 1px solid rgba(80,200,120,0.5); border-radius: 4px; padding: 6px 12px; }"
		"QPushButton:hover { background: rgba(90,220,140,0.9); }"));
	form->addRow(playBtn_);
	connect(playBtn_, &QPushButton::clicked, this, &GearAnimatorOverlay::onPlayPause);

	// Layer control
	form->addRow(new QLabel(QStringLiteral("\u2500\u2500\u2500 Output \u2500\u2500\u2500"), this));

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	layersSpin_->setValue(1);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	// Full editor button
	auto *fullEditorBtn = new QPushButton(QStringLiteral("Full Editor\u2026"), this);
	fullEditorBtn->setToolTip(QStringLiteral(
		"Open the full gear animator with planetary, internal, rack-pinion, "
		"mechanism builder, and advanced options"));
	fullEditorBtn->setStyleSheet(QStringLiteral(
		"QPushButton { background: rgba(100,100,120,0.6); color: white; "
		"border: 1px solid rgba(100,100,120,0.4); border-radius: 4px; padding: 6px 12px; }"
		"QPushButton:hover { background: rgba(120,120,140,0.8); }"));
	form->addRow(fullEditorBtn);
	connect(fullEditorBtn, &QPushButton::clicked, this, &GearAnimatorOverlay::onFullEditorClicked);

	// Timer
	animTimer_ = new QTimer(this);
	animTimer_->setInterval(30); // ~33 FPS
	connect(animTimer_, &QTimer::timeout, this, &GearAnimatorOverlay::onAnimationTick);

	// Stop animation when overlay is closed (deactivate or commit)
	connect(this, &GeneratorOverlay::closed, this, [this] {
		if (animTimer_) animTimer_->stop();
		playing_ = false;
		if (playBtn_) playBtn_->setText(QStringLiteral("\u25B6 Play"));
	});
}

// ─── Settings ──────────────────────────────────────────────────────────────

void GearAnimatorOverlay::loadSettings(QSettings &s) {
	teeth1Spin_->setValue(s.value(QStringLiteral("teeth1"), 20).toInt());
	teeth2Spin_->setValue(s.value(QStringLiteral("teeth2"), 40).toInt());
	moduleSpin_->setValue(s.value(QStringLiteral("module"), 2.0).toDouble());
	pressureSpin_->setValue(s.value(QStringLiteral("pressureAngle"), 20.0).toDouble());
	backlashSpin_->setValue(s.value(QStringLiteral("backlash"), 0.15).toDouble());
	clearanceSpin_->setValue(s.value(QStringLiteral("clearance"), 0.10).toDouble());
	kerfSpin_->setValue(s.value(QStringLiteral("kerf"), 0.10).toDouble());
	speedSlider_->setValue(s.value(QStringLiteral("speed"), 30).toInt());
	layersSpin_->setValue(s.value(QStringLiteral("layers"), 1).toInt());
}

void GearAnimatorOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("teeth1"), teeth1Spin_->value());
	s.setValue(QStringLiteral("teeth2"), teeth2Spin_->value());
	s.setValue(QStringLiteral("module"), moduleSpin_->value());
	s.setValue(QStringLiteral("pressureAngle"), pressureSpin_->value());
	s.setValue(QStringLiteral("backlash"), backlashSpin_->value());
	s.setValue(QStringLiteral("clearance"), clearanceSpin_->value());
	s.setValue(QStringLiteral("kerf"), kerfSpin_->value());
	s.setValue(QStringLiteral("speed"), speedSlider_->value());
	s.setValue(QStringLiteral("layers"), layersSpin_->value());
}

// ─── Animation ─────────────────────────────────────────────────────────────

void GearAnimatorOverlay::onPlayPause() {
	playing_ = !playing_;
	if (playing_) {
		animTimer_->start();
		playBtn_->setText(QStringLiteral("\u25A0 Stop"));
	} else {
		animTimer_->stop();
		playBtn_->setText(QStringLiteral("\u25B6 Play"));
		updateStaticPreview();
	}
}

void GearAnimatorOverlay::onAnimationTick() {
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	auto *mw = static_cast<MainWindow*>(host());
	const int t1 = teeth1Spin_->value();
	const int t2 = teeth2Spin_->value();
	const double m = moduleSpin_->value();
	const double pa = pressureSpin_->value();
	const double backlashMm = backlashSpin_->value();
	const double clearanceMm = clearanceSpin_->value();

	// Advance angle
	const double rpm = speedSlider_->value();
	const double degreesPerTick = rpm * 360.0 / 60.0 * 0.030; // ~30ms per tick
	angle1_ += degreesPerTick;
	if (angle1_ > 360.0) angle1_ -= 360.0;

	// Counter-rotate gear 2 based on gear ratio
	const double angle2 = -angle1_ * static_cast<double>(t1) / static_cast<double>(t2);

	// Generate gear shapes
	QVector<laserapp::SvgShape> g1 = mw->makeGearShapes(t1, m, pa, 0.0, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> g2 = mw->makeGearShapes(t2, m, pa, 0.0, backlashMm, clearanceMm);
	MainWindow::rotateShapes(g1, angle1_);
	MainWindow::rotateShapes(g2, angle2 + 180.0 - MainWindow::halfPitchDeg(t2));

	if (!g1.isEmpty()) g1 = { MainWindow::combineContoursIntoSinglePath(g1) };
	if (!g2.isEmpty()) g2 = { MainWindow::combineContoursIntoSinglePath(g2) };

	if (g1.isEmpty() || g2.isEmpty()) return;

	// Position gears
	const double cd = 0.5 * m * (t1 + t2);
	const QRectF wa = host()->hostWorkAreaRect();
	const QPointF center(wa.center().x(), wa.center().y());
	const QPointF c1 = center + QPointF(-cd * 0.5, 0.0);
	const QPointF c2 = center + QPointF(cd * 0.5, 0.0);

	QPainterPath pp1, pp2;
	const QTransform tr1 = QTransform::fromTranslate(c1.x(), c1.y());
	const QTransform tr2 = QTransform::fromTranslate(c2.x(), c2.y());
	for (const auto &s : g1)
		if (s.type == laserapp::SvgShapeType::Path) pp1.addPath(tr1.map(s.path));
	for (const auto &s : g2)
		if (s.type == laserapp::SvgShapeType::Path) pp2.addPath(tr2.map(s.path));

	preview->setExternalPreview(this, QStringLiteral("gearanim"),
		QVector<QPainterPath>{ pp1, pp2 },
		QVector<QColor>{ QColor(80, 200, 120, 220), QColor(120, 180, 255, 220) }, true);
}

void GearAnimatorOverlay::updateStaticPreview() {
	if (playing_) return; // animation tick handles preview
	angle1_ = 0.0;
	onAnimationTick(); // Draw one frame at angle 0
}

// ─── Full editor ───────────────────────────────────────────────────────────

void GearAnimatorOverlay::onFullEditorClicked() {
	auto *mw = static_cast<MainWindow*>(host());
	mw->showGearAnimator();
}

// ─── Preview (unused - manual animation) ───────────────────────────────────

QVector<QPainterPath> GearAnimatorOverlay::generatePreviewPaths() {
	return {};
}

// ─── Commit ────────────────────────────────────────────────────────────────

void GearAnimatorOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto *mw = static_cast<MainWindow*>(h);
	const int t1 = teeth1Spin_->value();
	const int t2 = teeth2Spin_->value();
	const double m = moduleSpin_->value();
	const double pa = pressureSpin_->value();
	const double backlashMm = backlashSpin_->value();
	const double clearanceMm = clearanceSpin_->value();

	QVector<laserapp::SvgShape> g1 = mw->makeGearShapes(t1, m, pa, 0.0, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> g2 = mw->makeGearShapes(t2, m, pa, 0.0, backlashMm, clearanceMm);
	MainWindow::rotateShapes(g1, 0.0);
	MainWindow::rotateShapes(g2, 180.0 - MainWindow::halfPitchDeg(t2));

	if (!g1.isEmpty()) g1 = { MainWindow::combineContoursIntoSinglePath(g1) };
	if (!g2.isEmpty()) g2 = { MainWindow::combineContoursIntoSinglePath(g2) };

	if (g1.isEmpty() || g2.isEmpty()) {
		h->showStatusMessage(QStringLiteral("Failed to generate gear shapes."), 3000);
		return;
	}

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = mw->ensureGeneratorLayers(after, layersSpin_->value(),
		QStringLiteral("Gear Pair"));

	const double cd = 0.5 * m * (t1 + t2);
	const QRectF wa = h->hostWorkAreaRect();
	const QPointF center(wa.center().x(), wa.center().y());
	const QPointF c1 = center + QPointF(-cd * 0.5, 0.0);
	const QPointF c2 = center + QPointF(cd * 0.5, 0.0);

	QVector<int> newIndices;

	for (int layerIdx : layers) {
		const QColor c = after.layers[layerIdx].color;
		for (auto s : g1) {
			s.layerIndex = layerIdx;
			s.style.stroke = c;
			s.translate += c1;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
		for (auto s : g2) {
			s.layerIndex = layerIdx;
			s.style.stroke = c;
			s.translate += c2;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Gear Pair"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated gear pair (%1 + %2 teeth, %3 shapes).")
		.arg(t1).arg(t2).arg(newIndices.size()), 3500);
}
