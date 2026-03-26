// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "brooch_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

BroochOverlay::BroochOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BroochOverlay::buildForm(QFormLayout *form) {
	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItems({QStringLiteral("Circle"), QStringLiteral("Oval"),
						   QStringLiteral("Shield"), QStringLiteral("Starburst"),
						   QStringLiteral("Cameo")});
	shapeCombo_->setToolTip(QStringLiteral("Brooch outline shape"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(20.0, 80.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	sizeSpin_->setToolTip(QStringLiteral("Overall brooch diameter"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	borderSpin_ = new QDoubleSpinBox(this);
	borderSpin_->setRange(1.0, 8.0);
	borderSpin_->setDecimals(1);
	borderSpin_->setSuffix(QStringLiteral(" mm"));
	borderSpin_->setToolTip(QStringLiteral("Width of the decorative border ring"));
	form->addRow(QStringLiteral("Border:"), borderSpin_);

	filigreeCombo_ = new QComboBox(this);
	filigreeCombo_->addItems({QStringLiteral("None"), QStringLiteral("Scrollwork"),
							  QStringLiteral("Radial"), QStringLiteral("Scallop")});
	filigreeCombo_->setToolTip(QStringLiteral("Engrave filigree detail inside the border"));
	form->addRow(QStringLiteral("Filigree:"), filigreeCombo_);

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 3);
	layersSpin_->setToolTip(QStringLiteral("Stacked layers for 3D effect"));
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(filigreeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(layersSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BroochOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + "shape", 0).toInt(), 0, 4));
	sizeSpin_->setValue(s.value(kb + "sizeMm", 40.0).toDouble());
	borderSpin_->setValue(s.value(kb + "borderMm", 3.0).toDouble());
	filigreeCombo_->setCurrentIndex(std::clamp(s.value(kb + "filigree", 0).toInt(), 0, 3));
	layersSpin_->setValue(std::clamp(s.value(kb + "layers", 1).toInt(), 1, 3));
}

void BroochOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "shape", shapeCombo_->currentIndex());
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "borderMm", borderSpin_->value());
	s.setValue(kb + "filigree", filigreeCombo_->currentIndex());
	s.setValue(kb + "layers", layersSpin_->value());
}

static QPainterPath makeShieldPath(double r) {
	QPainterPath p;
	p.moveTo(0, -r);
	p.cubicTo(r, -r, r, 0, r * 0.8, r * 0.4);
	p.lineTo(0, r);
	p.lineTo(-r * 0.8, r * 0.4);
	p.cubicTo(-r, 0, -r, -r, 0, -r);
	p.closeSubpath();
	return p;
}

static QPainterPath makeStarburstPath(double r, int points = 12) {
	QPainterPath p;
	for (int i = 0; i < points * 2; ++i) {
		double a = M_PI * i / points - M_PI / 2.0;
		double cr = (i % 2 == 0) ? r : r * 0.65;
		QPointF pt(cr * qCos(a), cr * qSin(a));
		if (i == 0) p.moveTo(pt);
		else p.lineTo(pt);
	}
	p.closeSubpath();
	return p;
}

QVector<QPainterPath> BroochOverlay::generatePreviewPaths() {
	const double r = sizeSpin_->value() / 2.0;
	const double border = borderSpin_->value();
	const int shape = shapeCombo_->currentIndex();
	const int filigree = filigreeCombo_->currentIndex();
	const int numLayers = layersSpin_->value();

	QPainterPath combined;

	for (int layer = 0; layer < numLayers; ++layer) {
		double lr = r - layer * 3.0;
		if (lr < 5.0) break;

		QPainterPath outline;
		switch (shape) {
		case 0: outline.addEllipse(QPointF(0, 0), lr, lr); break;
		case 1: outline.addEllipse(QPointF(0, 0), lr, lr * 0.75); break;
		case 2: outline = makeShieldPath(lr); break;
		case 3: outline = makeStarburstPath(lr); break;
		case 4: { // Cameo: oval with flat bottom
			outline.addEllipse(QPointF(0, -lr * 0.1), lr, lr * 0.85);
			break;
		}
		}

		if (layer == 0) {
			combined = outline;
			// Border ring on outermost layer
			if (border > 0.5 && lr - border > 3.0) {
				QPainterPath inner;
				double ir = lr - border;
				switch (shape) {
				case 0: inner.addEllipse(QPointF(0, 0), ir, ir); break;
				case 1: inner.addEllipse(QPointF(0, 0), ir, ir * 0.75); break;
				default: inner.addEllipse(QPointF(0, 0), ir, ir); break;
				}
				combined.addPath(inner);
			}
		} else {
			// Offset layer pieces for cutting
			QTransform t;
			t.translate(r * 2.5 * layer, 0);
			combined.addPath(t.map(outline));
		}
	}

	// Filigree pattern
	if (filigree > 0) {
		double fr = r - border - 1.0;
		if (shape == 3) fr = qMin(fr, r * 0.60); // Starburst inner valleys
		QPainterPath deco;
		switch (filigree) {
		case 1: { // Scrollwork: spirals
			for (int q = 0; q < 4; ++q) {
				double baseA = M_PI / 2.0 * q;
				const int segs = 20;
				for (int i = 0; i < segs; ++i) {
					double t = static_cast<double>(i) / segs;
					double sr = fr * 0.15 + fr * 0.2 * t;
					double a = baseA + t * M_PI * 1.5;
					QPointF center(fr * 0.4 * qCos(baseA + M_PI / 4.0),
								   fr * 0.4 * qSin(baseA + M_PI / 4.0));
					QPointF pt(center.x() + sr * qCos(a), center.y() + sr * qSin(a));
					if (i == 0) deco.moveTo(pt);
					else deco.lineTo(pt);
				}
			}
			break;
		}
		case 2: { // Radial
			for (int i = 0; i < 8; ++i) {
				double a = M_PI * 2.0 * i / 8.0;
				deco.moveTo(fr * 0.2 * qCos(a), fr * 0.2 * qSin(a));
				deco.lineTo(fr * 0.9 * qCos(a), fr * 0.9 * qSin(a));
			}
			break;
		}
		case 3: { // Scallop border
			const int scallops = 12;
			for (int i = 0; i < scallops; ++i) {
				double a = M_PI * 2.0 * i / scallops;
				double na = M_PI * 2.0 * (i + 1) / scallops;
				double mid = (a + na) / 2.0;
				QPointF p1(fr * qCos(a), fr * qSin(a));
				QPointF p2(fr * qCos(na), fr * qSin(na));
				QPointF ctrl(fr * 0.8 * qCos(mid), fr * 0.8 * qSin(mid));
				deco.moveTo(p1);
				deco.quadTo(ctrl, p2);
			}
			break;
		}
		}
		combined.addPath(deco);
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void BroochOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Brooch"));
	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	const double r = sizeSpin_->value() / 2.0;
	const double border = borderSpin_->value();
	const int shape = shapeCombo_->currentIndex();
	const int filigree = filigreeCombo_->currentIndex();
	const int numLayers = layersSpin_->value();

	// Cut layer: all stacked-layer outlines
	QPainterPath cutPath;
	for (int layer = 0; layer < numLayers; ++layer) {
		double lr = r - layer * 3.0;
		if (lr < 5.0) break;
		QPainterPath outline;
		switch (shape) {
		case 0: outline.addEllipse(QPointF(0, 0), lr, lr); break;
		case 1: outline.addEllipse(QPointF(0, 0), lr, lr * 0.75); break;
		case 2: outline = makeShieldPath(lr); break;
		case 3: outline = makeStarburstPath(lr); break;
		case 4: outline.addEllipse(QPointF(0, -lr * 0.1), lr, lr * 0.85); break;
		}
		if (layer == 0) {
			cutPath = outline;
		} else {
			QTransform t;
			t.translate(r * 2.5 * layer, 0);
			cutPath.addPath(t.map(outline));
		}
	}

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = cutPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Engrave layer: border ring + filigree
	QPainterPath engravePath;
	if (border > 0.5 && r - border > 3.0) {
		double ir = r - border;
		switch (shape) {
		case 0: engravePath.addEllipse(QPointF(0, 0), ir, ir); break;
		case 1: engravePath.addEllipse(QPointF(0, 0), ir, ir * 0.75); break;
		default: engravePath.addEllipse(QPointF(0, 0), ir, ir); break;
		}
	}
	if (filigree > 0) {
		double fr = r - border - 1.0;
		if (shape == 3) fr = qMin(fr, r * 0.60);
		switch (filigree) {
		case 1: {
			for (int q = 0; q < 4; ++q) {
				double baseA = M_PI / 2.0 * q;
				const int segs = 20;
				for (int i = 0; i < segs; ++i) {
					double t = static_cast<double>(i) / segs;
					double sr = fr * 0.15 + fr * 0.2 * t;
					double a = baseA + t * M_PI * 1.5;
					QPointF center(fr * 0.4 * qCos(baseA + M_PI / 4.0),
								   fr * 0.4 * qSin(baseA + M_PI / 4.0));
					QPointF pt(center.x() + sr * qCos(a), center.y() + sr * qSin(a));
					if (i == 0) engravePath.moveTo(pt);
					else engravePath.lineTo(pt);
				}
			}
			break;
		}
		case 2: {
			for (int i = 0; i < 8; ++i) {
				double a = M_PI * 2.0 * i / 8.0;
				engravePath.moveTo(fr * 0.2 * qCos(a), fr * 0.2 * qSin(a));
				engravePath.lineTo(fr * 0.9 * qCos(a), fr * 0.9 * qSin(a));
			}
			break;
		}
		case 3: {
			const int scallops = 12;
			for (int i = 0; i < scallops; ++i) {
				double a = M_PI * 2.0 * i / scallops;
				double na = M_PI * 2.0 * (i + 1) / scallops;
				double mid = (a + na) / 2.0;
				QPointF p1(fr * qCos(a), fr * qSin(a));
				QPointF p2(fr * qCos(na), fr * qSin(na));
				QPointF ctrl(fr * 0.8 * qCos(mid), fr * 0.8 * qSin(mid));
				engravePath.moveTo(p1);
				engravePath.quadTo(ctrl, p2);
			}
			break;
		}
		}
	}
	if (!engravePath.isEmpty()) {
		laserapp::SvgShape eng;
		eng.type = laserapp::SvgShapeType::Path;
		eng.layerIndex = layers[1];
		eng.path = engravePath;
		eng.translate = delta;
		eng.style.stroke = after.layers[layers[1]].color;
		eng.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(eng));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Brooch"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Brooch created: %1, %2 mm")
		.arg(shapeCombo_->currentText())
		.arg(sizeSpin_->value(), 0, 'f', 1), 3000);
}
