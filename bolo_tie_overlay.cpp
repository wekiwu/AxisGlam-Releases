// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "bolo_tie_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

BoloTieOverlay::BoloTieOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BoloTieOverlay::buildForm(QFormLayout *form) {
	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItems({QStringLiteral("Oval"), QStringLiteral("Arrowhead"),
						   QStringLiteral("Round"), QStringLiteral("Diamond"),
						   QStringLiteral("Shield")});
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(25.0, 70.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	cordHoleSpin_ = new QDoubleSpinBox(this);
	cordHoleSpin_->setRange(2.0, 6.0);
	cordHoleSpin_->setDecimals(1);
	cordHoleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cord hole Ø:"), cordHoleSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("None"), QStringLiteral("Inlay border"),
							 QStringLiteral("Sunburst"), QStringLiteral("Concentric")});
	form->addRow(QStringLiteral("Detail:"), patternCombo_);

	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cordHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BoloTieOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + "shape", 0).toInt(), 0, 4));
	sizeSpin_->setValue(s.value(kb + "sizeMm", 40.0).toDouble());
	cordHoleSpin_->setValue(s.value(kb + "cordHoleMm", 3.0).toDouble());
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 3));
}

void BoloTieOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "shape", shapeCombo_->currentIndex());
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "cordHoleMm", cordHoleSpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
}

QVector<QPainterPath> BoloTieOverlay::generatePreviewPaths() {
	const double r = sizeSpin_->value() / 2.0;
	const double holeR = cordHoleSpin_->value() / 2.0;
	const int shape = shapeCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();

	QPainterPath outline;
	switch (shape) {
	case 0: outline.addEllipse(QPointF(0, 0), r, r * 0.75); break;
	case 1: { // Arrowhead
		outline.moveTo(0, -r);
		outline.lineTo(r * 0.7, r * 0.3);
		outline.lineTo(0, r);
		outline.lineTo(-r * 0.7, r * 0.3);
		outline.closeSubpath();
		break;
	}
	case 2: outline.addEllipse(QPointF(0, 0), r, r); break;
	case 3: { // Diamond
		outline.moveTo(0, -r);
		outline.lineTo(r * 0.7, 0);
		outline.lineTo(0, r);
		outline.lineTo(-r * 0.7, 0);
		outline.closeSubpath();
		break;
	}
	case 4: { // Shield
		outline.moveTo(-r * 0.8, -r);
		outline.lineTo(r * 0.8, -r);
		outline.lineTo(r * 0.8, 0);
		outline.cubicTo(r * 0.8, r * 0.6, 0, r, 0, r);
		outline.cubicTo(0, r, -r * 0.8, r * 0.6, -r * 0.8, 0);
		outline.closeSubpath();
		break;
	}
	}

	// Two cord holes near top
	const double holeSpacing = r * 0.5;
	outline.addEllipse(QPointF(-holeSpacing / 2.0, -r * 0.5), holeR, holeR);
	outline.addEllipse(QPointF(holeSpacing / 2.0, -r * 0.5), holeR, holeR);

	// Detail pattern
	if (pattern > 0) {
		const double pr = r * 0.7;
		QPainterPath deco;
		switch (pattern) {
		case 1: { // Inlay border
			switch (shape) {
			case 0: deco.addEllipse(QPointF(0, 0), pr, pr * 0.75); break;
			case 2: deco.addEllipse(QPointF(0, 0), pr, pr); break;
			default: deco.addEllipse(QPointF(0, 0), pr, pr); break;
			}
			break;
		}
		case 2: { // Sunburst
			for (int i = 0; i < 12; ++i) {
				double a = M_PI * 2.0 * i / 12.0;
				deco.moveTo(pr * 0.2 * qCos(a), pr * 0.2 * qSin(a));
				deco.lineTo(pr * 0.85 * qCos(a), pr * 0.85 * qSin(a));
			}
			break;
		}
		case 3: { // Concentric
			for (int i = 1; i <= 3; ++i) {
				double cr = pr * i / 4.0;
				deco.addEllipse(QPointF(0, 0), cr, cr);
			}
			break;
		}
		}
		outline.addPath(deco);
	}

	if (outline.isEmpty()) return {};
	return {centerInWorkArea(outline)};
}

void BoloTieOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("BoloTie"));
	const QPointF delta = h->hostWorkAreaRect().center();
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

	h->pushGeneratorCommand(QStringLiteral("Generate Bolo Tie"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Bolo tie slide created: %1, %2 mm")
		.arg(shapeCombo_->currentText())
		.arg(sizeSpin_->value(), 0, 'f', 1), 3000);
}
