// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ornament_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>

#include <clipper2/clipper.h>
#include <cmath>

OrnamentOverlay::OrnamentOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ─── Form ──────────────────────────────────────────────────────────────────

void OrnamentOverlay::buildForm(QFormLayout *form) {
	typeCombo_ = new QComboBox(this);
	typeCombo_->addItem(QStringLiteral("Christmas tree"), 0);
	typeCombo_->addItem(QStringLiteral("Round"), 1);
	typeCombo_->addItem(QStringLiteral("Snow globe"), 2);
	typeCombo_->addItem(QStringLiteral("Bulb"), 3);
	form->addRow(QStringLiteral("Type:"), typeCombo_);

	wSpin_ = new QDoubleSpinBox(this);
	wSpin_->setRange(5.0, 1000.0); wSpin_->setDecimals(1);
	wSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), wSpin_);

	hSpin_ = new QDoubleSpinBox(this);
	hSpin_->setRange(5.0, 1000.0); hSpin_->setDecimals(1);
	hSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), hSpin_);

	holeSpin_ = new QDoubleSpinBox(this);
	holeSpin_->setRange(0.0, 100.0); holeSpin_->setDecimals(1);
	holeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole dia:"), holeSpin_);

	holeInsetSpin_ = new QDoubleSpinBox(this);
	holeInsetSpin_->setRange(0.0, 200.0); holeInsetSpin_->setDecimals(1);
	holeInsetSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole inset:"), holeInsetSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 5.0); kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf adj:"), kerfSpin_);

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	layerTable_ = new QTableWidget(0, 3, this);
	layerTable_->setHorizontalHeaderLabels({QStringLiteral("Layer"), QStringLiteral("Type"), QStringLiteral("Border W")});
	layerTable_->horizontalHeader()->setStretchLastSection(true);
	layerTable_->setMaximumHeight(160);
	form->addRow(layerTable_);

	// Connections
	connect(typeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { schedulePreviewUpdate(); });
	connect(wSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
	connect(hSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
	connect(holeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
	connect(holeInsetSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
	connect(layersSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
		rebuildLayerTable();
		schedulePreviewUpdate();
	});
}

void OrnamentOverlay::rebuildLayerTable() {
	const int n = layersSpin_->value();
	layerTable_->setRowCount(n);
	for (int i = 0; i < n; ++i) {
		// Column 0: layer number
		auto *numItem = new QTableWidgetItem(QString::number(i + 1));
		numItem->setFlags(Qt::ItemIsEnabled);
		layerTable_->setItem(i, 0, numItem);

		// Column 1: type combo (Border Only / Filled)
		if (!layerTable_->cellWidget(i, 1)) {
			auto *tc = new QComboBox(layerTable_);
			tc->addItem(QStringLiteral("Border Only"), 1);
			tc->addItem(QStringLiteral("Filled"), 0);
			layerTable_->setCellWidget(i, 1, tc);
			connect(tc, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { schedulePreviewUpdate(); });
		}

		// Column 2: border width spinner
		if (!layerTable_->cellWidget(i, 2)) {
			auto *bw = new QDoubleSpinBox(layerTable_);
			bw->setRange(0.1, 10.0); bw->setDecimals(1);
			bw->setValue(4.0);
			bw->setSuffix(QStringLiteral(" mm"));
			layerTable_->setCellWidget(i, 2, bw);
			connect(bw, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { schedulePreviewUpdate(); });
		}
	}
}

// ─── Settings ──────────────────────────────────────────────────────────────

void OrnamentOverlay::loadSettings(QSettings &s) {
	typeCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("type"), 0).toInt(), 0, 3));
	wSpin_->setValue(s.value(QStringLiteral("widthMm"), 60.0).toDouble());
	hSpin_->setValue(s.value(QStringLiteral("heightMm"), 80.0).toDouble());
	holeSpin_->setValue(s.value(QStringLiteral("holeMm"), 4.0).toDouble());
	const double defInset = std::clamp(std::max(3.0, 0.04 * hSpin_->value()), 3.0, 8.0);
	holeInsetSpin_->setValue(s.value(QStringLiteral("holeInsetFromTopMm"), defInset).toDouble());
	kerfSpin_->setValue(s.value(QStringLiteral("kerfMm"), 0.10).toDouble());
	layersSpin_->setValue(s.value(QStringLiteral("layers"), 1).toInt());

	rebuildLayerTable();

	const int n = layersSpin_->value();
	for (int i = 0; i < n; ++i) {
		const QString prefix = QStringLiteral("layer") + QString::number(i);
		auto *tc = qobject_cast<QComboBox*>(layerTable_->cellWidget(i, 1));
		auto *bw = qobject_cast<QDoubleSpinBox*>(layerTable_->cellWidget(i, 2));
		if (tc) {
			const int savedType = s.value(prefix + QStringLiteral("type"), 1).toInt();
			tc->setCurrentIndex(savedType == 0 ? 1 : 0);
		}
		if (bw) {
			bw->setValue(s.value(prefix + QStringLiteral("borderWidth"), 4.0).toDouble());
		}
	}
}

void OrnamentOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("type"), typeCombo_->currentIndex());
	s.setValue(QStringLiteral("widthMm"), wSpin_->value());
	s.setValue(QStringLiteral("heightMm"), hSpin_->value());
	s.setValue(QStringLiteral("holeMm"), holeSpin_->value());
	s.setValue(QStringLiteral("holeInsetFromTopMm"), holeInsetSpin_->value());
	s.setValue(QStringLiteral("kerfMm"), kerfSpin_->value());
	s.setValue(QStringLiteral("layers"), layersSpin_->value());

	const int n = layersSpin_->value();
	for (int i = 0; i < n; ++i) {
		const QString prefix = QStringLiteral("layer") + QString::number(i);
		auto *tc = qobject_cast<QComboBox*>(layerTable_->cellWidget(i, 1));
		auto *bw = qobject_cast<QDoubleSpinBox*>(layerTable_->cellWidget(i, 2));
		if (tc) s.setValue(prefix + QStringLiteral("type"), tc->currentData().toInt());
		if (bw) s.setValue(prefix + QStringLiteral("borderWidth"), bw->value());
	}
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> OrnamentOverlay::generatePreviewPaths() {
	auto *mw = static_cast<MainWindow*>(host());

	const int typeIdx = typeCombo_->currentIndex();
	const double w = wSpin_->value();
	const double h = hSpin_->value();
	const double holeDia = holeSpin_->value();
	const double holeInset = holeInsetSpin_->value();
	const int numLayers = layersSpin_->value();

	// Generate one set of base shapes.
	QVector<laserapp::SvgShape> baseShapes = mw->makeOrnamentShapes(typeIdx, w, h, holeDia, holeInset);
	if (baseShapes.isEmpty()) return {};

	QPainterPath acc;

	// For each layer, generate shapes (with border processing if needed) spread horizontally.
	const double spacing = w + 10.0;

	for (int li = 0; li < numLayers; ++li) {
		const double offsetX = (li - (numLayers - 1) / 2.0) * spacing;

		auto *tc = qobject_cast<QComboBox*>(layerTable_->cellWidget(li, 1));
		auto *bw = qobject_cast<QDoubleSpinBox*>(layerTable_->cellWidget(li, 2));
		const int layerType = tc ? tc->currentData().toInt() : 1;
		const double borderWidth = bw ? bw->value() : 4.0;

		if (layerType == 1 && borderWidth > 0.01) {
			// Border Only: use Clipper2 to create border ring
			using namespace Clipper2Lib;
			static constexpr double kScale = 1000.0;

			for (const auto &shape : baseShapes) {
				// Skip holes for border processing
				if (shape.type == laserapp::SvgShapeType::Circle) continue;

				Paths64 paths;
				if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {
					Path64 path;
					for (const auto &pt : shape.points) {
						QPointF tp = pt + shape.translate;
						path.push_back(Point64(
							static_cast<int64_t>(std::llround((tp.x() + offsetX) * kScale)),
							static_cast<int64_t>(std::llround(tp.y() * kScale))));
					}
					paths.push_back(path);
				} else if (shape.type == laserapp::SvgShapeType::Path) {
					// Approximate path as polygon
					QList<QPolygonF> polys = shape.path.toSubpathPolygons();
					for (const auto &poly : polys) {
						Path64 path;
						for (const auto &pt : poly) {
							QPointF tp = pt + shape.translate;
							path.push_back(Point64(
								static_cast<int64_t>(std::llround((tp.x() + offsetX) * kScale)),
								static_cast<int64_t>(std::llround(tp.y() * kScale))));
						}
						if (path.size() >= 3)
							paths.push_back(path);
					}
				}

				if (paths.empty()) continue;

				const double halfBorder = borderWidth * 0.5;
				Paths64 outer = InflatePaths(paths, static_cast<int64_t>(std::llround(halfBorder * kScale)),
											 JoinType::Round, EndType::Polygon);
				Paths64 inner = InflatePaths(paths, -static_cast<int64_t>(std::llround(halfBorder * kScale)),
											 JoinType::Round, EndType::Polygon);
				Paths64 outerU = Union(outer, FillRule::NonZero);
				Paths64 borderPaths = Difference(outerU, inner, FillRule::NonZero);

				for (const auto &bp : borderPaths) {
					if (bp.size() < 3) continue;
					QPainterPath pp;
					pp.moveTo(double(bp[0].x) / kScale, double(bp[0].y) / kScale);
					for (size_t k = 1; k < bp.size(); ++k)
						pp.lineTo(double(bp[k].x) / kScale, double(bp[k].y) / kScale);
					pp.closeSubpath();
					acc.addPath(pp);
				}
			}

			// Still show the hole
			for (const auto &shape : baseShapes) {
				if (shape.type == laserapp::SvgShapeType::Circle) {
					const double r = shape.rect.width();
					QPointF c = shape.p1 + shape.translate + QPointF(offsetX, 0);
					QPainterPath hp;
					hp.addEllipse(c, r, r);
					acc.addPath(hp);
				}
			}
		} else {
			// Filled: draw the shapes as-is
			for (const auto &shape : baseShapes) {
				QPainterPath sp;
				if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {
					QPolygonF poly(shape.points);
					sp.addPolygon(poly);
				} else if (shape.type == laserapp::SvgShapeType::Circle) {
					const double r = shape.rect.width();
					sp.addEllipse(shape.p1, r, r);
				} else if (shape.type == laserapp::SvgShapeType::Path) {
					sp = shape.path;
				}
				sp.translate(shape.translate + QPointF(offsetX, 0));
				acc.addPath(sp);
			}
		}
	}

	return {centerInWorkArea(acc)};
}

// ─── Commit ────────────────────────────────────────────────────────────────

void OrnamentOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	auto *mw = static_cast<MainWindow*>(h);

	const int typeIdx = typeCombo_->currentIndex();
	const double w = wSpin_->value();
	const double ht = hSpin_->value();
	const double holeDia = holeSpin_->value();
	const double holeInset = holeInsetSpin_->value();
	const int numLayers = layersSpin_->value();

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();

	QVector<int> layerIndices = mw->ensureGeneratorLayers(after, numLayers, QStringLiteral("Ornament"));

	const QRectF wa = h->hostWorkAreaRect();
	const double spacing = w + 10.0;
	QVector<int> newIndices;

	for (int li = 0; li < numLayers; ++li) {
		const double offsetX = (li - (numLayers - 1) / 2.0) * spacing;
		const double cx = wa.left() + (wa.width() - w) * 0.5 + offsetX;
		const double cy = wa.top() + (wa.height() - ht) * 0.5;

		auto *tc = qobject_cast<QComboBox*>(layerTable_->cellWidget(li, 1));
		auto *bw = qobject_cast<QDoubleSpinBox*>(layerTable_->cellWidget(li, 2));
		const int layerType = tc ? tc->currentData().toInt() : 1;
		const double borderWidth = bw ? bw->value() : 4.0;
		const int layerIdx = (li < layerIndices.size()) ? layerIndices[li] : 0;

		QVector<laserapp::SvgShape> baseShapes = mw->makeOrnamentShapes(typeIdx, w, ht, holeDia, holeInset);

		if (layerType == 1 && borderWidth > 0.01) {
			// Border Only: Clipper2 offset
			using namespace Clipper2Lib;
			static constexpr double kScale = 1000.0;

			for (const auto &shape : baseShapes) {
				if (shape.type == laserapp::SvgShapeType::Circle) {
					// Keep holes as-is
					laserapp::SvgShape s = shape;
					s.layerIndex = layerIdx;
					s.translate += QPointF(cx, cy);
					s.style.stroke = after.layers[layerIdx].color;
					s.style.strokeWidth = 0.1;
					s.style.fillNone = true;
					newIndices.push_back(after.shapes.size());
					after.shapes.push_back(s);
					continue;
				}

				Paths64 paths;
				if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {
					Path64 path;
					for (const auto &pt : shape.points) {
						QPointF tp = pt + shape.translate;
						path.push_back(Point64(
							static_cast<int64_t>(std::llround(tp.x() * kScale)),
							static_cast<int64_t>(std::llround(tp.y() * kScale))));
					}
					paths.push_back(path);
				} else if (shape.type == laserapp::SvgShapeType::Path) {
					QList<QPolygonF> polys = shape.path.toSubpathPolygons();
					for (const auto &poly : polys) {
						Path64 path;
						for (const auto &pt : poly) {
							QPointF tp = pt + shape.translate;
							path.push_back(Point64(
								static_cast<int64_t>(std::llround(tp.x() * kScale)),
								static_cast<int64_t>(std::llround(tp.y() * kScale))));
						}
						if (path.size() >= 3)
							paths.push_back(path);
					}
				}

				if (paths.empty()) continue;

				const double halfBorder = borderWidth * 0.5;
				Paths64 outer = InflatePaths(paths, static_cast<int64_t>(std::llround(halfBorder * kScale)),
											 JoinType::Round, EndType::Polygon);
				Paths64 inner = InflatePaths(paths, -static_cast<int64_t>(std::llround(halfBorder * kScale)),
											 JoinType::Round, EndType::Polygon);
				Paths64 outerU = Union(outer, FillRule::NonZero);
				Paths64 borderPaths = Difference(outerU, inner, FillRule::NonZero);

				for (const auto &bp : borderPaths) {
					if (bp.size() < 3) continue;
					QVector<QPointF> pts;
					pts.reserve(static_cast<int>(bp.size()));
					for (const auto &pt : bp)
						pts.push_back(QPointF(double(pt.x) / kScale, double(pt.y) / kScale));

					laserapp::SvgShape s;
					s.type = laserapp::SvgShapeType::Polygon;
					s.points = pts;
					s.layerIndex = layerIdx;
					s.translate = QPointF(cx, cy);
					s.style.stroke = after.layers[layerIdx].color;
					s.style.strokeWidth = 0.1;
					s.style.fillNone = true;
					newIndices.push_back(after.shapes.size());
					after.shapes.push_back(s);
				}
			}
		} else {
			// Filled: keep original shapes
			for (auto shape : baseShapes) {
				shape.layerIndex = layerIdx;
				shape.translate += QPointF(cx, cy);
				shape.style.stroke = after.layers[layerIdx].color;
				shape.style.strokeWidth = 0.1;
				shape.style.fillNone = true;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(shape));
			}
		}
	}

	if (newIndices.isEmpty()) {
		h->showStatusMessage(QStringLiteral("Ornament produced no shapes."), 3000);
		return;
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Ornament"), before, after, newIndices);
	h->showStatusMessage(QString("Generated ornament (%1 shapes, %2 layers).")
							 .arg(newIndices.size()).arg(numLayers), 3500);
}
