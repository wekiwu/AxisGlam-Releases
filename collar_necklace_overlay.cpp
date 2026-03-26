// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "collar_necklace_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

CollarNecklaceOverlay::CollarNecklaceOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CollarNecklaceOverlay::buildForm(QFormLayout *form) {
	arcWidthSpin_ = new QDoubleSpinBox(this);
	arcWidthSpin_->setRange(100.0, 300.0);
	arcWidthSpin_->setDecimals(1);
	arcWidthSpin_->setSuffix(QStringLiteral(" mm"));
	arcWidthSpin_->setToolTip(QStringLiteral("Overall necklace span from end to end"));
	form->addRow(QStringLiteral("Necklace width:"), arcWidthSpin_);

	dropSpin_ = new QDoubleSpinBox(this);
	dropSpin_->setRange(20.0, 80.0);
	dropSpin_->setDecimals(1);
	dropSpin_->setSuffix(QStringLiteral(" mm"));
	dropSpin_->setToolTip(QStringLiteral("Height of the center (largest) panel"));
	form->addRow(QStringLiteral("Center drop:"), dropSpin_);

	panelCountSpin_ = new QSpinBox(this);
	panelCountSpin_->setRange(5, 15);
	panelCountSpin_->setToolTip(QStringLiteral("Number of panels in the necklace"));
	form->addRow(QStringLiteral("Panels:"), panelCountSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Graduated"), QStringLiteral("Scallop"),
						   QStringLiteral("Leaf"), QStringLiteral("Geometric")});
	styleCombo_->setToolTip(QStringLiteral("Panel shape style"));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	linkDiaSpin_ = new QDoubleSpinBox(this);
	linkDiaSpin_->setRange(2.0, 5.0);
	linkDiaSpin_->setDecimals(1);
	linkDiaSpin_->setSuffix(QStringLiteral(" mm"));
	linkDiaSpin_->setToolTip(QStringLiteral("Jump ring hole connecting panels"));
	form->addRow(QStringLiteral("Link hole Ø:"), linkDiaSpin_);

	connect(arcWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(dropSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(panelCountSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(linkDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CollarNecklaceOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	arcWidthSpin_->setValue(s.value(kb + "arcWidthMm", 200.0).toDouble());
	dropSpin_->setValue(s.value(kb + "dropMm", 40.0).toDouble());
	panelCountSpin_->setValue(std::clamp(s.value(kb + "panelCount", 9).toInt(), 5, 15));
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 3));
	linkDiaSpin_->setValue(s.value(kb + "linkDiaMm", 3.0).toDouble());
}

void CollarNecklaceOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "arcWidthMm", arcWidthSpin_->value());
	s.setValue(kb + "dropMm", dropSpin_->value());
	s.setValue(kb + "panelCount", panelCountSpin_->value());
	s.setValue(kb + "style", styleCombo_->currentIndex());
	s.setValue(kb + "linkDiaMm", linkDiaSpin_->value());
}

QVector<QPainterPath> CollarNecklaceOverlay::generatePreviewPaths() {
	const double arcW = arcWidthSpin_->value();
	const double drop = dropSpin_->value();
	const int nPanels = panelCountSpin_->value();
	const int style = styleCombo_->currentIndex();
	const double linkR = linkDiaSpin_->value() / 2.0;
	const double halfW = arcW / 2.0;

	// Panels are laid out flat for cutting, arranged in a grid
	const double spacing = 3.0;
	QPainterPath combined;

	const int cols = qMin(nPanels, 5);
	const int nRows = (nPanels + cols - 1) / cols;

	for (int i = 0; i < nPanels; ++i) {
		// Graduated sizing: center panel biggest
		double centerDist = qAbs(i - (nPanels - 1) / 2.0);
		double maxDist = (nPanels - 1) / 2.0;
		double scale = 1.0 - (maxDist > 0 ? centerDist / maxDist * 0.4 : 0);
		double pw = (arcW / nPanels) * scale;
		double ph = drop * scale;

		int col = i % cols;
		int row = i / cols;
		double cx = (col - (cols - 1) / 2.0) * (arcW / nPanels + spacing);
		double cy = (row - (nRows - 1) / 2.0) * (drop + spacing);

		QPainterPath panel;
		switch (style) {
		case 0: { // Graduated rectangle
			panel.addRoundedRect(-pw / 2.0, -ph / 2.0, pw, ph, 2.0, 2.0);
			break;
		}
		case 1: { // Scallop
			panel.moveTo(-pw / 2.0, -ph / 2.0);
			panel.lineTo(pw / 2.0, -ph / 2.0);
			panel.lineTo(pw / 2.0, ph / 4.0);
			panel.cubicTo(pw / 4.0, ph / 2.0, -pw / 4.0, ph / 2.0, -pw / 2.0, ph / 4.0);
			panel.closeSubpath();
			break;
		}
		case 2: { // Leaf
			panel.moveTo(0, -ph / 2.0);
			panel.cubicTo(pw / 2.0, -ph / 4.0, pw / 2.0, ph / 4.0, 0, ph / 2.0);
			panel.cubicTo(-pw / 2.0, ph / 4.0, -pw / 2.0, -ph / 4.0, 0, -ph / 2.0);
			panel.closeSubpath();
			break;
		}
		case 3: { // Geometric (hexagon)
			for (int j = 0; j < 6; ++j) {
				double a = M_PI / 3.0 * j - M_PI / 2.0;
				double rx = pw / 2.0;
				double ry = ph / 2.0;
				QPointF pt(rx * qCos(a), ry * qSin(a));
				if (j == 0) panel.moveTo(pt);
				else panel.lineTo(pt);
			}
			panel.closeSubpath();
			break;
		}
		}

		// Link holes at top and bottom
		panel.addEllipse(QPointF(0, -ph / 2.0 + linkR + 1.0), linkR, linkR);
		panel.addEllipse(QPointF(0, ph / 2.0 - linkR - 1.0), linkR, linkR);

		QTransform t;
		t.translate(cx, cy);
		combined.addPath(t.map(panel));
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void CollarNecklaceOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("CollarNecklace"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Collar Necklace"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Collar necklace: %1 panels, %2 style")
		.arg(panelCountSpin_->value())
		.arg(styleCombo_->currentText()), 3000);
}
