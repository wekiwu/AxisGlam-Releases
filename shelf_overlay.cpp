// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "shelf_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

ShelfOverlay::ShelfOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> ShelfOverlay::previewColors() const
{
	return {QColor(140, 100, 60, 220), QColor(100, 70, 40, 220)};
}

void ShelfOverlay::buildForm(QFormLayout *form)
{
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(50.0, 600.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 500.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Total height:"), heightSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(30.0, 300.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	shelfCountSpin_ = new QSpinBox(this);
	shelfCountSpin_->setRange(1, 10);
	form->addRow(QStringLiteral("Shelf count:"), shelfCountSpin_);

	backPanelCombo_ = new QComboBox(this);
	backPanelCombo_->addItems({QStringLiteral("None"),
								QStringLiteral("Solid")});
	form->addRow(QStringLiteral("Back panel:"), backPanelCombo_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shelfCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(backPanelCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ShelfOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 300.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 200.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depth"), 150.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	shelfCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("shelfCount"), 3).toInt(), 1, 10));
	backPanelCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("backPanel"), 0).toInt(), 0, 1));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void ShelfOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("depth"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("shelfCount"), shelfCountSpin_->value());
	s.setValue(kb + QStringLiteral("backPanel"), backPanelCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

void ShelfOverlay::buildAllPieces(QVector<QPainterPath> &pieces) const
{
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double d = depthSpin_->value();
	const double t = thicknessSpin_->value();
	const int nShelves = shelfCountSpin_->value();
	const bool hasBack = (backPanelCombo_->currentIndex() == 1);
	const double hk = kerfSpin_->value() * 0.5;

	const double innerW = w - 2.0 * t;
	const double spacing = h / (nShelves + 1.0);
	const double slotW = d - 2.0 * t;
	const double gap = 10.0;

	pieces.resize(2);

	if (innerW <= 0.0 || slotW <= 0.0)
		return;

	// ---- Side panels (depth x height) with horizontal slots ----
	QPainterPath sideTemplate;
	sideTemplate.addRect(0, 0, d, h);
	for (int i = 0; i < nShelves; ++i) {
		const double slotY = spacing * (i + 1.0) - t * 0.5;
		QPainterPath slot;
		slot.addRect(t - hk, slotY - hk, slotW + 2.0 * hk, t + 2.0 * hk);
		sideTemplate = main_helpers::safeDiff(sideTemplate, slot);
	}

	// Left side panel at origin
	pieces[0].addPath(sideTemplate);

	// Right side panel offset to the right
	QPainterPath side2(sideTemplate);
	side2.translate(d + gap, 0);
	pieces[0].addPath(side2);

	// ---- Shelf panels (innerW x depth) with tabs on left/right edges ----
	const double shelfX = t + hk; // offset so left tab stays in positive x
	double curY = h + gap;

	for (int i = 0; i < nShelves; ++i) {
		const double sx = shelfX;
		const double sy = curY;

		QPainterPath shelf;
		shelf.moveTo(sx, sy);
		// Front edge
		shelf.lineTo(sx + innerW, sy);
		// Right edge down to right tab
		shelf.lineTo(sx + innerW, sy + t - hk);
		// Right tab protrusion
		shelf.lineTo(sx + innerW + t + hk, sy + t - hk);
		shelf.lineTo(sx + innerW + t + hk, sy + d - t + hk);
		shelf.lineTo(sx + innerW, sy + d - t + hk);
		// Right edge to back
		shelf.lineTo(sx + innerW, sy + d);
		// Back edge
		shelf.lineTo(sx, sy + d);
		// Left edge up to left tab
		shelf.lineTo(sx, sy + d - t + hk);
		// Left tab protrusion
		shelf.lineTo(sx - t - hk, sy + d - t + hk);
		shelf.lineTo(sx - t - hk, sy + t - hk);
		shelf.lineTo(sx, sy + t - hk);
		// Left edge to front
		shelf.closeSubpath();

		pieces[0].addPath(shelf);
		curY += d + gap;
	}

	// ---- Optional back panel (width x height) ----
	if (hasBack)
		pieces[1].addRect(0, curY, w, h);
}

QVector<QPainterPath> ShelfOverlay::generatePreviewPaths()
{
	QVector<QPainterPath> pieces;
	buildAllPieces(pieces);

	if (pieces.isEmpty() || pieces[0].isEmpty())
		return {};

	QVector<QPainterPath> result;
	result.append(centerInWorkArea(pieces[0]));
	result.append(pieces[1].isEmpty() ? QPainterPath() : centerInWorkArea(pieces[1]));
	return result;
}

void ShelfOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> pieces;
	buildAllPieces(pieces);
	if (pieces.isEmpty() || pieces[0].isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("Shelf"));
	const int sidesLayer = layers.size() > 0 ? layers[0] : 0;
	const int backLayer = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	// Sides + shelves
	{
		const QRectF b = pieces[0].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() - b.height() - 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces[0];
		shape.translate = delta;
		shape.layerIndex = sidesLayer;
		shape.style.stroke = after.layers[sidesLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Back panel
	if (!pieces[1].isEmpty()) {
		const QRectF b = pieces[1].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() + 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces[1];
		shape.translate = delta;
		shape.layerIndex = backLayer;
		shape.style.stroke = after.layers[backLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Shelf"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Shelf created: %1 shelves, %2mm x %3mm x %4mm")
		.arg(shelfCountSpin_->value())
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(depthSpin_->value(), 0, 'f', 1), 3000);
}
