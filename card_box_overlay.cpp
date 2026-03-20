// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "card_box_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

CardBoxOverlay::CardBoxOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CardBoxOverlay::buildForm(QFormLayout *form) {
	cardSizeCombo_ = new QComboBox(this);
	cardSizeCombo_->addItems({QStringLiteral("Poker (63×89mm)"),
							  QStringLiteral("Bridge (56×89mm)"),
							  QStringLiteral("Tarot (70×121mm)"),
							  QStringLiteral("Mini (44×68mm)")});
	form->addRow(QStringLiteral("Card size:"), cardSizeCombo_);

	wallHeightSpin_ = new QDoubleSpinBox(this);
	wallHeightSpin_->setRange(15.0, 60.0);
	wallHeightSpin_->setDecimals(1);
	wallHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Wall height:"), wallHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(2.0, 6.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material:"), thicknessSpin_);

	lidCombo_ = new QComboBox(this);
	lidCombo_->addItems({QStringLiteral("Slide"), QStringLiteral("Hinged"),
						 QStringLiteral("Open Top")});
	form->addRow(QStringLiteral("Lid style:"), lidCombo_);

	connect(cardSizeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(wallHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lidCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CardBoxOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	cardSizeCombo_->setCurrentIndex(std::clamp(s.value(kb + "cardSize", 0).toInt(), 0, 3));
	wallHeightSpin_->setValue(s.value(kb + "wallMm", 25.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + "thickMm", 3.0).toDouble());
	lidCombo_->setCurrentIndex(std::clamp(s.value(kb + "lid", 0).toInt(), 0, 2));
}

void CardBoxOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "cardSize", cardSizeCombo_->currentIndex());
	s.setValue(kb + "wallMm", wallHeightSpin_->value());
	s.setValue(kb + "thickMm", thicknessSpin_->value());
	s.setValue(kb + "lid", lidCombo_->currentIndex());
}

static void getCardDims(int idx, double &w, double &h) {
	switch (idx) {
	case 0: w = 63.0; h = 89.0; break;       // Poker
	case 1: w = 56.0; h = 89.0; break;       // Bridge
	case 2: w = 70.0; h = 121.0; break;      // Tarot
	case 3: w = 44.0; h = 68.0; break;       // Mini
	default: w = 63.0; h = 89.0; break;
	}
}

QVector<QPainterPath> CardBoxOverlay::generatePreviewPaths() {
	double cardW, cardH;
	getCardDims(cardSizeCombo_->currentIndex(), cardW, cardH);

	const double wallH = wallHeightSpin_->value();
	const double t = thicknessSpin_->value();
	const int lid = lidCombo_->currentIndex();
	const double spacing = 5.0;
	const double clearance = 2.0;  // Clearance around cards

	// Interior = card size + clearance
	double iw = cardW + clearance;
	double ih = cardH + clearance;
	// Exterior = interior + 2 * material thickness
	double ew = iw + 2.0 * t;
	double eh = ih + 2.0 * t;

	QPainterPath combined;
	double yOffset = 0;

	// Bottom plate
	combined.addRect(-ew / 2.0, yOffset, ew, eh);
	yOffset += eh + spacing;

	// 2 long walls (front/back)
	for (int i = 0; i < 2; ++i) {
		double wx = (i == 0 ? -1 : 1) * (ew / 2.0 + spacing + wallH / 2.0);
		QPainterPath wall;
		wall.addRect(-iw / 2.0, -wallH / 2.0, iw, wallH);
		// Finger-joint tabs at bottom edge
		int nTabs = qMax(2, static_cast<int>(iw / (t * 3)));
		double tabW = iw / (nTabs * 2);
		for (int j = 0; j < nTabs; ++j) {
			double tx = -iw / 2.0 + (j * 2 + 1) * tabW;
			wall.addRect(tx, wallH / 2.0, tabW, t);
		}

		if (lid == 0 && i == 0) {
			// Slide lid: groove near top
			wall.addRect(-iw / 2.0 + t, -wallH / 2.0 + t, iw - 2 * t, t * 0.8);
		}

		QTransform tr;
		tr.translate(wx, yOffset - spacing / 2.0);
		combined.addPath(tr.map(wall));
	}

	// 2 short walls (sides)
	yOffset += wallH + spacing;
	for (int i = 0; i < 2; ++i) {
		double wx = (i == 0 ? -1 : 1) * (ih / 2.0 + spacing);
		QPainterPath wall;
		wall.addRect(-ih / 2.0, -wallH / 2.0, ih, wallH);
		int nTabs = qMax(2, static_cast<int>(ih / (t * 3)));
		double tabW = ih / (nTabs * 2);
		for (int j = 0; j < nTabs; ++j) {
			double tx = -ih / 2.0 + (j * 2 + 1) * tabW;
			wall.addRect(tx, wallH / 2.0, tabW, t);
		}

		QTransform tr;
		tr.translate(wx, yOffset);
		combined.addPath(tr.map(wall));
	}
	yOffset += wallH + spacing;

	// Lid
	if (lid == 0) {
		// Slide lid - slightly larger than interior with rail tongues
		combined.addRect(-iw / 2.0, yOffset, iw, ih);
		// Finger pull notch
		combined.addEllipse(QPointF(0, yOffset + 5.0), 5.0, 3.0);
		yOffset += ih + spacing;
	} else if (lid == 1) {
		// Hinged lid - same as base but with living hinge strip
		combined.addRect(-ew / 2.0, yOffset, ew, eh);
		// Hinge strip
		double hingeW = ew;
		double hingeH = 10.0;
		double hingeY = yOffset + eh;
		QPainterPath hinge;
		hinge.addRect(-hingeW / 2.0, hingeY, hingeW, hingeH);
		// Living hinge cuts
		int nCuts = static_cast<int>(hingeW / 2.0);
		for (int i = 0; i < nCuts; ++i) {
			double cx = -hingeW / 2.0 + 1.0 + i * 2.0;
			double cy = hingeY + (i % 2 == 0 ? 1.0 : hingeH * 0.4);
			hinge.moveTo(cx, cy);
			hinge.lineTo(cx, cy + hingeH * 0.5);
		}
		combined.addPath(hinge);
	}
	// lid == 2 (open top): no lid piece

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void CardBoxOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("CardBox"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Card Box"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Card box: %1, %2 lid")
		.arg(cardSizeCombo_->currentText())
		.arg(lidCombo_->currentText()), 3000);
}
