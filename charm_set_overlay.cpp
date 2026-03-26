// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "charm_set_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

CharmSetOverlay::CharmSetOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CharmSetOverlay::buildForm(QFormLayout *form) {
	themeCombo_ = new QComboBox(this);
	themeCombo_->addItems({QStringLiteral("Hearts"), QStringLiteral("Stars"),
						   QStringLiteral("Animals"), QStringLiteral("Nature"),
						   QStringLiteral("Geometric")});
	themeCombo_->setToolTip(QStringLiteral("Shape theme for the charm set"));
	form->addRow(QStringLiteral("Theme:"), themeCombo_);

	charmSizeSpin_ = new QDoubleSpinBox(this);
	charmSizeSpin_->setRange(8.0, 30.0);
	charmSizeSpin_->setDecimals(1);
	charmSizeSpin_->setSuffix(QStringLiteral(" mm"));
	charmSizeSpin_->setToolTip(QStringLiteral("Size of each individual charm"));
	form->addRow(QStringLiteral("Charm size:"), charmSizeSpin_);

	countSpin_ = new QSpinBox(this);
	countSpin_->setRange(3, 12);
	countSpin_->setToolTip(QStringLiteral("Number of charms in the set"));
	form->addRow(QStringLiteral("Count:"), countSpin_);

	jumpRingSpin_ = new QDoubleSpinBox(this);
	jumpRingSpin_->setRange(1.0, 4.0);
	jumpRingSpin_->setDecimals(1);
	jumpRingSpin_->setSuffix(QStringLiteral(" mm"));
	jumpRingSpin_->setToolTip(QStringLiteral("Jump ring hole for attaching to chain or bracelet"));
	form->addRow(QStringLiteral("Jump ring Ø:"), jumpRingSpin_);

	connect(charmSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(jumpRingSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(countSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(themeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CharmSetOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	themeCombo_->setCurrentIndex(std::clamp(s.value(kb + "theme", 0).toInt(), 0, 4));
	charmSizeSpin_->setValue(s.value(kb + "charmSizeMm", 15.0).toDouble());
	countSpin_->setValue(std::clamp(s.value(kb + "count", 6).toInt(), 3, 12));
	jumpRingSpin_->setValue(s.value(kb + "jumpRingMm", 2.0).toDouble());
}

void CharmSetOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "theme", themeCombo_->currentIndex());
	s.setValue(kb + "charmSizeMm", charmSizeSpin_->value());
	s.setValue(kb + "count", countSpin_->value());
	s.setValue(kb + "jumpRingMm", jumpRingSpin_->value());
}

static QPainterPath makeHeartCharm(double r) {
	QPainterPath p;
	p.moveTo(0, r * 0.6);
	p.cubicTo(-r * 0.1, r * 0.8, -r, r * 0.3, -r, -r * 0.1);
	p.cubicTo(-r, -r * 0.7, -r * 0.3, -r, 0, -r * 0.5);
	p.cubicTo(r * 0.3, -r, r, -r * 0.7, r, -r * 0.1);
	p.cubicTo(r, r * 0.3, r * 0.1, r * 0.8, 0, r * 0.6);
	p.closeSubpath();
	return p;
}

static QPainterPath makeStarCharm(double r) {
	QPainterPath p;
	for (int i = 0; i < 10; ++i) {
		double a = M_PI / 5.0 * i - M_PI / 2.0;
		double cr = (i % 2 == 0) ? r : r * 0.4;
		QPointF pt(cr * qCos(a), cr * qSin(a));
		if (i == 0) p.moveTo(pt);
		else p.lineTo(pt);
	}
	p.closeSubpath();
	return p;
}

static QPainterPath makeAnimalCharm(double r, int variant) {
	QPainterPath p;
	switch (variant % 4) {
	case 0: // Cat silhouette (simplified)
		p.addEllipse(QPointF(0, 0), r * 0.7, r * 0.7);
		// Ears
		p.moveTo(-r * 0.5, -r * 0.5);
		p.lineTo(-r * 0.3, -r);
		p.lineTo(-r * 0.1, -r * 0.5);
		p.moveTo(r * 0.5, -r * 0.5);
		p.lineTo(r * 0.3, -r);
		p.lineTo(r * 0.1, -r * 0.5);
		break;
	case 1: // Bird
		p.moveTo(-r, 0);
		p.cubicTo(-r, -r * 0.8, r * 0.5, -r, r, -r * 0.3);
		p.lineTo(r * 0.5, 0);
		p.cubicTo(r * 0.3, r * 0.5, -r * 0.5, r * 0.8, -r, 0);
		p.closeSubpath();
		break;
	case 2: // Fish
		p.moveTo(-r, 0);
		p.cubicTo(-r * 0.5, -r * 0.6, r * 0.3, -r * 0.5, r * 0.5, 0);
		p.cubicTo(r * 0.3, r * 0.5, -r * 0.5, r * 0.6, -r, 0);
		p.closeSubpath();
		// Tail
		p.moveTo(r * 0.5, 0);
		p.lineTo(r, -r * 0.4);
		p.lineTo(r, r * 0.4);
		p.closeSubpath();
		break;
	case 3: // Butterfly
		p.addEllipse(QPointF(-r * 0.4, -r * 0.3), r * 0.5, r * 0.4);
		p.addEllipse(QPointF(r * 0.4, -r * 0.3), r * 0.5, r * 0.4);
		p.addEllipse(QPointF(-r * 0.3, r * 0.2), r * 0.35, r * 0.3);
		p.addEllipse(QPointF(r * 0.3, r * 0.2), r * 0.35, r * 0.3);
		// Body line
		p.moveTo(0, -r * 0.8);
		p.lineTo(0, r * 0.6);
		break;
	}
	return p;
}

static QPainterPath makeNatureCharm(double r, int variant) {
	QPainterPath p;
	switch (variant % 4) {
	case 0: { // Leaf
		p.moveTo(0, -r);
		p.cubicTo(r * 0.8, -r * 0.5, r * 0.8, r * 0.5, 0, r);
		p.cubicTo(-r * 0.8, r * 0.5, -r * 0.8, -r * 0.5, 0, -r);
		p.closeSubpath();
		p.moveTo(0, -r * 0.7);
		p.lineTo(0, r * 0.7);
		break;
	}
	case 1: // Flower
		for (int i = 0; i < 5; ++i) {
			double a = M_PI * 2.0 * i / 5.0 - M_PI / 2.0;
			p.addEllipse(QPointF(r * 0.45 * qCos(a), r * 0.45 * qSin(a)), r * 0.3, r * 0.3);
		}
		p.addEllipse(QPointF(0, 0), r * 0.2, r * 0.2);
		break;
	case 2: // Moon
		p.addEllipse(QPointF(0, 0), r, r);
		{
			QPainterPath inner;
			inner.addEllipse(QPointF(r * 0.35, 0), r * 0.8, r * 0.8);
			p = p.subtracted(inner);
		}
		break;
	case 3: // Sun
		p.addEllipse(QPointF(0, 0), r * 0.5, r * 0.5);
		for (int i = 0; i < 8; ++i) {
			double a = M_PI * 2.0 * i / 8.0;
			p.moveTo(r * 0.6 * qCos(a), r * 0.6 * qSin(a));
			p.lineTo(r * qCos(a), r * qSin(a));
		}
		break;
	}
	return p;
}

static QPainterPath makeGeomCharm(double r, int variant) {
	QPainterPath p;
	const int sides = 3 + (variant % 4); // triangle, square, pentagon, hexagon
	for (int i = 0; i < sides; ++i) {
		double a = M_PI * 2.0 * i / sides - M_PI / 2.0;
		QPointF pt(r * qCos(a), r * qSin(a));
		if (i == 0) p.moveTo(pt);
		else p.lineTo(pt);
	}
	p.closeSubpath();
	return p;
}

QVector<QPainterPath> CharmSetOverlay::generatePreviewPaths() {
	const int theme = themeCombo_->currentIndex();
	const double sz = charmSizeSpin_->value();
	const double r = sz / 2.0;
	const int count = countSpin_->value();
	const double jrR = jumpRingSpin_->value() / 2.0;

	// Arrange in a grid
	const int cols = qMin(count, 4);
	const int rows = (count + cols - 1) / cols;
	const double spacing = sz + 5.0;

	QPainterPath combined;
	for (int i = 0; i < count; ++i) {
		int col = i % cols;
		int row = i / cols;
		double cx = (col - (cols - 1) / 2.0) * spacing;
		double cy = (row - (rows - 1) / 2.0) * spacing;

		QPainterPath charm;
		switch (theme) {
		case 0: charm = makeHeartCharm(r); break;
		case 1: charm = makeStarCharm(r); break;
		case 2: charm = makeAnimalCharm(r, i); break;
		case 3: charm = makeNatureCharm(r, i); break;
		case 4: charm = makeGeomCharm(r, i); break;
		}

		// Jump ring hole at top
		QPainterPath hole;
		hole.addEllipse(QPointF(0, -r + jrR + 0.5), jrR, jrR);
		charm.addPath(hole);

		QTransform t;
		t.translate(cx, cy);
		combined.addPath(t.map(charm));
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void CharmSetOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Charms"));
	QVector<int> newIndices;

	auto paths = generatePreviewPaths();
	if (paths.isEmpty()) return;

	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.layerIndex = layers[0];
	s.path = paths[0];
	s.style.stroke = after.layers[layers[0]].color;
	s.style.fillNone = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(s));

	h->pushGeneratorCommand(QStringLiteral("Generate Charm Set"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Charm set: %1 theme, %2 charms, %3 mm")
		.arg(themeCombo_->currentText())
		.arg(countSpin_->value())
		.arg(charmSizeSpin_->value(), 0, 'f', 1), 3000);
}
