// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fractal_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QFormLayout>
#include <QtMath>

FractalOverlay::FractalOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void FractalOverlay::buildForm(QFormLayout *form) {
	fractalTypeCombo_ = new QComboBox(this);
	fractalTypeCombo_->addItem(QStringLiteral("Koch Snowflake"));
	fractalTypeCombo_->addItem(QStringLiteral("Sierpinski Triangle"));
	fractalTypeCombo_->addItem(QStringLiteral("Sierpinski Carpet"));
	fractalTypeCombo_->addItem(QStringLiteral("Dragon Curve"));
	form->addRow(QStringLiteral("Fractal type:"), fractalTypeCombo_);

	iterationsSpin_ = new QSpinBox(this);
	iterationsSpin_->setRange(1, 7);
	form->addRow(QStringLiteral("Iterations:"), iterationsSpin_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(20.0, 500.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	lineWidthSpin_ = new QDoubleSpinBox(this);
	lineWidthSpin_->setRange(0.1, 5.0);
	lineWidthSpin_->setDecimals(2);
	lineWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Line width:"), lineWidthSpin_);

	connect(fractalTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(iterationsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lineWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void FractalOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	fractalTypeCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("fractalType"), 0).toInt(), 0, 3));
	iterationsSpin_->setValue(
		std::clamp(s.value(kb + QStringLiteral("iterations"), 3).toInt(), 1, 7));
	sizeSpin_->setValue(s.value(kb + QStringLiteral("sizeMm"), 100.0).toDouble());
	lineWidthSpin_->setValue(s.value(kb + QStringLiteral("lineWidthMm"), 0.5).toDouble());
}

void FractalOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("fractalType"), fractalTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("iterations"), iterationsSpin_->value());
	s.setValue(kb + QStringLiteral("sizeMm"), sizeSpin_->value());
	s.setValue(kb + QStringLiteral("lineWidthMm"), lineWidthSpin_->value());
}

// ---------------------------------------------------------------------------
// Koch Snowflake helpers
// ---------------------------------------------------------------------------

QVector<QPointF> FractalOverlay::kochSubdivide(const QPointF &p1, const QPointF &p2, int depth) {
	if (depth == 0)
		return {p1, p2};

	const QPointF d = (p2 - p1) / 3.0;
	const QPointF a = p1;
	const QPointF b = p1 + d;
	const QPointF e = p1 + d * 2.0;
	const QPointF f = p2;

	// Peak of the equilateral bump: rotate d by -60 degrees around b
	const double cos60 = 0.5;
	const double sin60 = qSqrt(3.0) / 2.0;
	const QPointF peak(b.x() + d.x() * cos60 - d.y() * sin60,
					   b.y() + d.x() * sin60 + d.y() * cos60);

	QVector<QPointF> result;
	result << kochSubdivide(a, b, depth - 1);
	result.removeLast(); // avoid duplicate at junction
	result << kochSubdivide(b, peak, depth - 1);
	result.removeLast();
	result << kochSubdivide(peak, e, depth - 1);
	result.removeLast();
	result << kochSubdivide(e, f, depth - 1);
	return result;
}

// ---------------------------------------------------------------------------
// Sierpinski Triangle helper
// ---------------------------------------------------------------------------

void FractalOverlay::sierpinskiTriangle(const QPointF &a, const QPointF &b, const QPointF &c,
										  int depth, QPainterPath &path) {
	if (depth == 0) {
		QPolygonF tri;
		tri << a << b << c << a;
		path.addPolygon(tri);
		return;
	}

	const QPointF ab = (a + b) / 2.0;
	const QPointF bc = (b + c) / 2.0;
	const QPointF ca = (c + a) / 2.0;

	sierpinskiTriangle(a, ab, ca, depth - 1, path);
	sierpinskiTriangle(ab, b, bc, depth - 1, path);
	sierpinskiTriangle(ca, bc, c, depth - 1, path);
	// center triangle (ab, bc, ca) is intentionally skipped
}

// ---------------------------------------------------------------------------
// Sierpinski Carpet helper
// ---------------------------------------------------------------------------

void FractalOverlay::sierpinskiCarpet(const QRectF &rect, int depth, QPainterPath &path) {
	if (depth == 0) {
		path.addRect(rect);
		return;
	}

	const double w3 = rect.width() / 3.0;
	const double h3 = rect.height() / 3.0;

	for (int row = 0; row < 3; ++row) {
		for (int col = 0; col < 3; ++col) {
			if (row == 1 && col == 1)
				continue; // remove center

			const QRectF sub(rect.x() + col * w3,
							  rect.y() + row * h3,
							  w3, h3);
			sierpinskiCarpet(sub, depth - 1, path);
		}
	}
}

// ---------------------------------------------------------------------------
// Fractal generation dispatcher
// ---------------------------------------------------------------------------

QPainterPath FractalOverlay::generateFractal() {
	const int type = fractalTypeCombo_->currentIndex();
	const int iterations = iterationsSpin_->value();
	const double size = sizeSpin_->value();

	QPainterPath fractalPath;

	if (type == 0) {
		// ---- Koch Snowflake ----
		const double radius = size / 2.0;
		const QPointF center(0.0, 0.0);

		// Equilateral triangle vertices at angles 90, 210, 330 degrees
		const QPointF v0(center.x() + radius * qCos(qDegreesToRadians(90.0)),
						  center.y() - radius * qSin(qDegreesToRadians(90.0)));
		const QPointF v1(center.x() + radius * qCos(qDegreesToRadians(210.0)),
						  center.y() - radius * qSin(qDegreesToRadians(210.0)));
		const QPointF v2(center.x() + radius * qCos(qDegreesToRadians(330.0)),
						  center.y() - radius * qSin(qDegreesToRadians(330.0)));

		// Subdivide each edge of the triangle
		QVector<QPointF> points;

		QVector<QPointF> seg1 = kochSubdivide(v0, v1, iterations);
		seg1.removeLast();
		points << seg1;

		QVector<QPointF> seg2 = kochSubdivide(v1, v2, iterations);
		seg2.removeLast();
		points << seg2;

		QVector<QPointF> seg3 = kochSubdivide(v2, v0, iterations);
		points << seg3;

		fractalPath.moveTo(points.first());
		for (int i = 1; i < points.size(); ++i)
			fractalPath.lineTo(points[i]);
		fractalPath.closeSubpath();

	} else if (type == 1) {
		// ---- Sierpinski Triangle ----
		const double radius = size / 2.0;
		const QPointF center(0.0, 0.0);

		const QPointF v0(center.x() + radius * qCos(qDegreesToRadians(90.0)),
						  center.y() - radius * qSin(qDegreesToRadians(90.0)));
		const QPointF v1(center.x() + radius * qCos(qDegreesToRadians(210.0)),
						  center.y() - radius * qSin(qDegreesToRadians(210.0)));
		const QPointF v2(center.x() + radius * qCos(qDegreesToRadians(330.0)),
						  center.y() - radius * qSin(qDegreesToRadians(330.0)));

		sierpinskiTriangle(v0, v1, v2, iterations, fractalPath);

	} else if (type == 2) {
		// ---- Sierpinski Carpet ----
		const QRectF rect(-size / 2.0, -size / 2.0, size, size);
		sierpinskiCarpet(rect, iterations, fractalPath);

	} else if (type == 3) {
		// ---- Dragon Curve (L-system) ----
		// Axiom: "FX", rules: X -> "X+YF+", Y -> "-FX-Y"
		QString state = QStringLiteral("FX");

		for (int i = 0; i < iterations; ++i) {
			QString next;
			next.reserve(state.size() * 3);
			for (const QChar &ch : state) {
				if (ch == QLatin1Char('X'))
					next += QStringLiteral("X+YF+");
				else if (ch == QLatin1Char('Y'))
					next += QStringLiteral("-FX-Y");
				else
					next += ch;
			}
			state = next;
		}

		// step size scaled so the result fits roughly within `size`
		const double stepSize = size / qSqrt(qPow(2.0, iterations));

		double x = 0.0;
		double y = 0.0;
		double angle = 0.0; // degrees, 0 = right

		fractalPath.moveTo(x, y);

		for (const QChar &ch : state) {
			if (ch == QLatin1Char('F')) {
				x += stepSize * qCos(qDegreesToRadians(angle));
				y += stepSize * qSin(qDegreesToRadians(angle));
				fractalPath.lineTo(x, y);
			} else if (ch == QLatin1Char('+')) {
				angle += 90.0; // turn right
			} else if (ch == QLatin1Char('-')) {
				angle -= 90.0; // turn left
			}
			// X and Y are ignored
		}
	}

	return fractalPath;
}

// ---------------------------------------------------------------------------
// GeneratorOverlay overrides
// ---------------------------------------------------------------------------

QVector<QPainterPath> FractalOverlay::generatePreviewPaths() {
	QPainterPath fractalPath = generateFractal();
	if (fractalPath.isEmpty()) return {};
	return {centerInWorkArea(fractalPath)};
}

void FractalOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Fractal"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = generateFractal();
	if (pp.isEmpty()) return;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = pp;
	shape.translate = delta;
	shape.layerIndex = layerIdx;
	shape.style.stroke = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone = true;
	shape.outputEnabled = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	const QString typeName = fractalTypeCombo_->currentText();
	const int iterations = iterationsSpin_->value();

	h->pushGeneratorCommand(QStringLiteral("Generate Fractal"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Fractal created: %1, %2 iterations")
		.arg(typeName)
		.arg(iterations), 3000);
}
