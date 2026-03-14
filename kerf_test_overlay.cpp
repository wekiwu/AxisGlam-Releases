// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "kerf_test_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>

KerfTestOverlay::KerfTestOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void KerfTestOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(
		QStringLiteral("Cut squares from scrap, measure hole & plug.\n"
					   "Kerf \u2248 (hole \u2212 plug) / 2"), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.7); font-size: 10px;"));
	form->addRow(note);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(1.0, 500.0);
	sizeSpin_->setDecimals(2);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Square size:"), sizeSpin_);

	colsSpin_ = new QSpinBox(this);
	colsSpin_->setRange(1, 50);
	form->addRow(QStringLiteral("Columns:"), colsSpin_);

	rowsSpin_ = new QSpinBox(this);
	rowsSpin_->setRange(1, 50);
	form->addRow(QStringLiteral("Rows:"), rowsSpin_);

	gapSpin_ = new QDoubleSpinBox(this);
	gapSpin_->setRange(0.0, 500.0);
	gapSpin_->setDecimals(2);
	gapSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Gap:"), gapSpin_);

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(colsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(gapSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void KerfTestOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	sizeSpin_->setValue(s.value(kb + QStringLiteral("sizeMm"), 20.0).toDouble());
	colsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("cols"), 3).toInt(), 1, 50));
	rowsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rows"), 1).toInt(), 1, 50));
	gapSpin_->setValue(s.value(kb + QStringLiteral("gapMm"), 6.0).toDouble());
	layersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("layers"), 1).toInt(), 1, 64));
}

void KerfTestOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("sizeMm"), sizeSpin_->value());
	s.setValue(kb + QStringLiteral("cols"), colsSpin_->value());
	s.setValue(kb + QStringLiteral("rows"), rowsSpin_->value());
	s.setValue(kb + QStringLiteral("gapMm"), gapSpin_->value());
	s.setValue(kb + QStringLiteral("layers"), layersSpin_->value());
}

QVector<KerfTestOverlay::Cell> KerfTestOverlay::makeCells() const {
	const double s = sizeSpin_->value();
	const double g = gapSpin_->value();
	const int cols = colsSpin_->value();
	const int rows = rowsSpin_->value();
	const double border = std::clamp(s * 0.25, 3.0, 10.0);
	const double outerSize = s + 2.0 * border;
	const double innerGap = std::clamp(g * 0.30, 2.0, 10.0);
	const double labelH = std::clamp(border, 4.0, 8.0);
	const double cellW = outerSize + innerGap + s;
	const double cellH = outerSize + labelH + 2.0;

	QVector<Cell> out;
	out.reserve(std::max(0, cols) * std::max(0, rows));
	for (int yy = 0; yy < rows; ++yy) {
		for (int xx = 0; xx < cols; ++xx) {
			const double x0 = xx * (cellW + g);
			const double y0 = yy * (cellH + g);
			Cell cell;
			cell.frameOuter = QRectF(x0, y0 + labelH, outerSize, outerSize);
			cell.frameInner = QRectF(x0 + border, y0 + labelH + border, s, s);
			cell.plug = QRectF(x0 + outerSize + innerGap, y0 + labelH + border, s, s);
			cell.labelPos = QPointF(x0, y0 + labelH - 0.5);
			cell.label = QString::number(s, 'f', 2) + QStringLiteral(" mm");
			cell.fontSize = labelH;
			out.push_back(cell);
		}
	}
	return out;
}

QPointF KerfTestOverlay::computeCenterDelta() const {
	const QVector<Cell> cells = makeCells();
	QRectF b;
	for (const auto &cell : cells) {
		b = b.isNull() ? cell.frameOuter : b.united(cell.frameOuter);
		b = b.united(cell.frameInner);
		b = b.united(cell.plug);
	}
	if (b.isNull()) return QPointF(0.0, 0.0);
	const QRectF wa = host()->hostWorkAreaRect();
	return QPointF(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());
}

QVector<QPainterPath> KerfTestOverlay::generatePreviewPaths() {
	const QVector<Cell> cells = makeCells();
	if (cells.isEmpty()) return {};

	const QPointF delta = computeCenterDelta();
	QPainterPath pp;
	for (const auto &cell : cells) {
		pp.addRect(cell.frameOuter.translated(delta));
		pp.addRect(cell.frameInner.translated(delta));
		pp.addRect(cell.plug.translated(delta));
	}
	return {pp};
}

void KerfTestOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, layersSpin_->value(),
												   QStringLiteral("Kerf Test"));

	const QVector<Cell> cells = makeCells();
	const QPointF delta = computeCenterDelta();

	QVector<int> newIndices;
	for (int layerIdx : layers) {
		const QColor c = after.layers[layerIdx].color;
		for (const auto &cell : cells) {
			for (const QRectF &r : {cell.frameOuter, cell.frameInner, cell.plug}) {
				laserapp::SvgShape s;
				s.type = laserapp::SvgShapeType::Rect;
				s.layerIndex = layerIdx;
				s.rect = r;
				s.translate = delta;
				s.style.stroke = c;
				s.style.fillNone = true;
				s.style.fill = Qt::transparent;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(s));
			}

			laserapp::SvgShape t;
			t.type = laserapp::SvgShapeType::Text;
			t.layerIndex = layerIdx;
			t.p1 = cell.labelPos;
			t.translate = delta;
			t.text = cell.label;
			t.fontSize = cell.fontSize;
			t.style.fillNone = false;
			t.style.fill = c;
			t.style.stroke = Qt::transparent;
			t.style.strokeWidth = 0.0;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(t));
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Kerf Test"), before, after, newIndices);
}
