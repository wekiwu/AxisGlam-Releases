// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// mainwindow_boolean_ops.cpp
// Boolean and welding operations extracted from main.cpp

#include "mainwindow.h"
#include "gcode_export.h"
#include "svg_style_helpers.h"

// Qt includes
#include <QSettings>
#include <QInputDialog>
#include <QLineF>
#include <QPointer>
#include <QColor>
#include <QPalette>
#include <algorithm>
#include <cmath>

// Clipper2 for advanced path operations
#include "clipper2/clipper.h"

using laserapp::pathPolygonsPreferFill;

void MainWindow::updateBooleanPanelVisibility(const QVector<int> &indices) {

	bool show = false;

	if (structuredDoc_.has_value() && indices.size() == 2) {

		const int a = indices[0];

		const int b = indices[1];

		if (a >= 0 && a < structuredDoc_->shapes.size() && b >= 0 && b < structuredDoc_->shapes.size()) {

			const auto ta = structuredDoc_->shapes[a].type;

			const auto tb = structuredDoc_->shapes[b].type;

			show = (ta != laserapp::SvgShapeType::Image) && (tb != laserapp::SvgShapeType::Image);

		}

	}

	if (boolUnionAction_) boolUnionAction_->setEnabled(show);

	if (boolSubtractAction_) boolSubtractAction_->setEnabled(show);

	if (boolIntersectAction_) boolIntersectAction_->setEnabled(show);

	if (!show && preview_) {

		preview_->clearExternalPreview(nullptr, QStringLiteral("boolean"));

	}

	// Crop to Shape: enabled when 2+ shapes selected, topmost is not an image
	bool canCrop = false;
	if (structuredDoc_.has_value() && indices.size() >= 2) {
		int maxIdx = *std::max_element(indices.begin(), indices.end());
		if (maxIdx >= 0 && maxIdx < structuredDoc_->shapes.size()) {
			canCrop = (structuredDoc_->shapes[maxIdx].type != laserapp::SvgShapeType::Image);
		}
	}
	if (cropToShapeAction_) cropToShapeAction_->setEnabled(canCrop);

}



void MainWindow::updateBooleanPreview(BooleanOp op) {

	// Use a dedicated owner object for boolean previews so previews

	// can be managed independently of the main window `this`.

	static QPointer<QObject> booleanPreviewOwner;

	if (!booleanPreviewOwner) booleanPreviewOwner = new QObject(this);

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		return;

	}

	if (lastSelectionIndices_.size() != 2) {

		preview_->clearExternalPreview(booleanPreviewOwner, "boolean");

		return;

	}

	const int i0 = lastSelectionIndices_[0];

	const int i1 = lastSelectionIndices_[1];

	if (i0 < 0 || i0 >= structuredDoc_->shapes.size() || i1 < 0 || i1 >= structuredDoc_->shapes.size()) {

		preview_->clearExternalPreview(booleanPreviewOwner, "boolean");

		return;

	}

	if (structuredDoc_->shapes[i0].type == laserapp::SvgShapeType::Image || structuredDoc_->shapes[i1].type == laserapp::SvgShapeType::Image) {

		preview_->clearExternalPreview(booleanPreviewOwner, "boolean");

		return;

	}



	QPainterPath p0 = shapeToScenePath(structuredDoc_->shapes[i0]);

	QPainterPath p1 = shapeToScenePath(structuredDoc_->shapes[i1]);

	p0.setFillRule(Qt::OddEvenFill);

	p1.setFillRule(Qt::OddEvenFill);



	using namespace Clipper2Lib;
	static constexpr double kPrevScale = 1000.0;
	auto prevMmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kPrevScale); };
	auto prevIToMm = [&](int64_t v) -> double { return double(v) / kPrevScale; };
	auto prevPathToPaths64 = [&](const QPainterPath &path) -> Paths64 {
		Paths64 result;
		for (QPolygonF poly : pathPolygonsPreferFill(path)) {
			if (poly.size() < 3) continue;
			if (poly.first() == poly.last()) poly.removeLast();
			if (poly.size() < 3) continue;
			Path64 p;
			p.reserve(size_t(poly.size()));
			for (const auto &pt : poly)
				p.push_back(Point64(prevMmToI(pt.x()), prevMmToI(pt.y())));
			result.push_back(std::move(p));
		}
		return result;
	};
	auto prevPaths64ToPath = [&](const Paths64 &paths, Qt::FillRule fillRule) -> QPainterPath {
		QPainterPath out;
		out.setFillRule(fillRule);
		for (const auto &p : paths) {
			if (p.size() < 3) continue;
			QPolygonF poly;
			poly.reserve(int(p.size()) + 1);
			for (const auto &pt : p) poly.push_back(QPointF(prevIToMm(pt.x), prevIToMm(pt.y)));
			poly.push_back(poly.first());
			out.addPolygon(poly);
		}
		return out;
	};
	const Paths64 pp0 = prevPathToPaths64(p0);
	const Paths64 pp1 = prevPathToPaths64(p1);
	Paths64 accPaths;
	if (op == BooleanOp::Subtract) {
		// Match the subtract rule used by doBoolean(): biggest shape is base.
		const QRectF b0 = p0.boundingRect();
		const QRectF b1 = p1.boundingRect();
		const double a0 = std::abs(b0.width() * b0.height());
		const double a1 = std::abs(b1.width() * b1.height());
		accPaths = (a1 > a0) ? Difference(pp1, pp0, FillRule::EvenOdd) : Difference(pp0, pp1, FillRule::EvenOdd);
	} else if (op == BooleanOp::Union) {
		Paths64 all = pp0;
		all.insert(all.end(), pp1.begin(), pp1.end());
		accPaths = Union(all, FillRule::EvenOdd);
	} else {
		accPaths = Intersect(pp0, pp1, FillRule::EvenOdd);
	}
	const QPainterPath acc = prevPaths64ToPath(accPaths, Qt::OddEvenFill);
	if (acc.isEmpty()) {
		preview_->clearExternalPreview(booleanPreviewOwner, "boolean");
		return;
	}



	QColor c = palette().color(QPalette::Highlight);

	c.setAlpha(220);

	preview_->setExternalPreview(booleanPreviewOwner, QStringLiteral("boolean"), QVector<QPainterPath>{acc}, QVector<QColor>{c}, true);

}



void MainWindow::weldJoinSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Weld requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.size() < 2) {

		statusBar()->showMessage("Select 2 or more open paths first.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	QSettings s;

	const double lastTol = s.value(QStringLiteral("Weld/joinToleranceMm"), 0.15).toDouble();

	bool ok = false;

	const double tol = QInputDialog::getDouble(this, QStringLiteral("Weld: Join Endpoints"), QStringLiteral("Max endpoint gap (mm):"), lastTol, 0.0, 10.0, 3, &ok);

	if (!ok) return;

	s.setValue(QStringLiteral("Weld/joinToleranceMm"), tol);



	struct PolyItem {

		int shapeIndex = -1;

		QVector<QPointF> pts;

		laserapp::SvgStyle style;

		int layerIndex = 0;

	};

	QVector<PolyItem> items;

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		const auto &sh = structuredDoc_->shapes[idx];

		if (sh.type == laserapp::SvgShapeType::Image) continue;

		QPainterPath scene = shapeToScenePath(sh);

		const QList<QPolygonF> polys = pathPolygonsPreferFill(scene);

		if (polys.isEmpty()) continue;

		QPolygonF poly = polys.first();

		if (poly.size() < 2) continue;

		const bool closed = (poly.size() >= 4 && poly.first() == poly.last());

		if (closed) continue;

		PolyItem it;

		it.shapeIndex = idx;

		it.style = sh.style;

		it.layerIndex = sh.layerIndex;

		it.pts.reserve(poly.size());

		for (const auto &p : poly) it.pts.push_back(p);

		items.push_back(std::move(it));

	}

	if (items.size() < 2) {

		statusBar()->showMessage("Select 2 or more open paths first.", 5000);

		return;

	}



	auto dist = [](const QPointF &a, const QPointF &b) { return QLineF(a, b).length(); };

	auto reversePts = [](QVector<QPointF> &p) { std::reverse(p.begin(), p.end()); };



	QVector<QVector<PolyItem>> chains;

	QVector<PolyItem> remaining = items;

	while (!remaining.isEmpty()) {

		QVector<PolyItem> chain;

		chain.push_back(remaining.takeFirst());

		bool grew = true;

		while (grew) {

			grew = false;

			QVector<QPointF> chainPts;

			// Current chain points (flatten from items).

			for (int k = 0; k < chain.size(); ++k) {

				const auto &ci = chain[k];

				if (k == 0) chainPts = ci.pts;

				else {

					if (!chainPts.isEmpty() && !ci.pts.isEmpty() && chainPts.last() == ci.pts.first()) {

						for (int pi = 1; pi < ci.pts.size(); ++pi) chainPts.push_back(ci.pts[pi]);

					} else {

						for (const auto &p : ci.pts) chainPts.push_back(p);

					}

				}

			}

			if (chainPts.size() < 2) break;

			const QPointF a0 = chainPts.first();

			const QPointF a1 = chainPts.last();

			int bestIdx = -1;

			double bestD = 1e100;

			bool attachToEnd = true;

			bool reverseOther = false;

			for (int j = 0; j < remaining.size(); ++j) {

				const auto &o = remaining[j];

				if (o.pts.size() < 2) continue;

				const QPointF b0 = o.pts.first();

				const QPointF b1 = o.pts.last();

				struct Cand { double d; bool end; bool rev; };

				const Cand cands[4] = {

					{ dist(a1, b0), true, false },

					{ dist(a1, b1), true, true },

					{ dist(a0, b1), false, false },

					{ dist(a0, b0), false, true },

				};

				for (const auto &c : cands) {

					if (c.d < bestD) {

						bestD = c.d;

						bestIdx = j;

						attachToEnd = c.end;

						reverseOther = c.rev;

					}

				}

			}

			if (bestIdx < 0 || bestD > tol) break;

			PolyItem picked = remaining.takeAt(bestIdx);

			if (reverseOther) reversePts(picked.pts);

			if (attachToEnd) {

				chain.push_back(std::move(picked));

			} else {

				chain.push_front(std::move(picked));

			}

			grew = true;

		}

		chains.push_back(std::move(chain));

	}



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	// Remove selected shapes.

	for (int i = indices.size() - 1; i >= 0; --i) {

		const int idx = indices[i];

		if (idx >= 0 && idx < after.shapes.size()) after.shapes.removeAt(idx);

	}



	QVector<int> newSel;

	for (const auto &chain : chains) {

		// Build joined polyline points.

		QVector<QPointF> pts;

		for (int k = 0; k < chain.size(); ++k) {

			const auto &ci = chain[k];

			if (k == 0) {

				pts = ci.pts;

			} else {

				if (!pts.isEmpty() && !ci.pts.isEmpty() && QLineF(pts.last(), ci.pts.first()).length() <= tol) {

					// Snap the join point.

					const QPointF mid = (pts.last() + ci.pts.first()) * 0.5;

					pts.last() = mid;

					QVector<QPointF> tmp = ci.pts;

					tmp[0] = mid;

					for (int pi = 1; pi < tmp.size(); ++pi) pts.push_back(tmp[pi]);

				} else {

					for (const auto &p : ci.pts) pts.push_back(p);

				}

			}

		}

		if (pts.size() < 2) continue;



		QPainterPath p;

		p.moveTo(pts.first());

		for (int i = 1; i < pts.size(); ++i) p.lineTo(pts[i]);

		laserapp::SvgShape outShape;

		outShape.type = laserapp::SvgShapeType::Path;

		outShape.style = chain.front().style;

		outShape.layerIndex = chain.front().layerIndex;

		outShape.translate = QPointF(0, 0);

		outShape.transform = QTransform();

		outShape.path = p;

		after.shapes.push_back(std::move(outShape));

		newSel.push_back(after.shapes.size() - 1);

	}



	if (newSel.isEmpty()) {

		statusBar()->showMessage("Weld Join produced no joined paths.", 5000);

		return;

	}

	pendingReselectIndices_ = newSel;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Weld Join"), before, after));

	statusBar()->showMessage(QStringLiteral("Weld Join created %1 path(s)." ).arg(newSel.size()), 5000);

}



void MainWindow::weldMergeOverlapsSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Weld requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.size() < 2) {

		statusBar()->showMessage("Select 2 or more closed shapes first.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	struct Group {

		int layerIndex = 0;

		laserapp::SvgStyle style;

		QVector<int> idx;

	};

	QMap<QString, Group> groups;

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		const auto &sh = structuredDoc_->shapes[idx];

		if (sh.type == laserapp::SvgShapeType::Image || sh.type == laserapp::SvgShapeType::Text) continue;

		const QString k = QString::number(sh.layerIndex) + QStringLiteral("|") + svgStyleKey(sh.style);

		auto it = groups.find(k);

		if (it == groups.end()) {

			Group g;

			g.layerIndex = sh.layerIndex;

			g.style = sh.style;

			g.idx.push_back(idx);

			groups.insert(k, g);

		} else {

			it->idx.push_back(idx);

		}

	}

	if (groups.isEmpty()) {

		statusBar()->showMessage("Weld Merge Overlaps: no usable shapes selected.", 5000);

		return;

	}



	using namespace Clipper2Lib;

	static constexpr double kScale = 1000.0;

	auto mmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kScale); };

	auto iToMm = [&](int64_t v) -> double { return double(v) / kScale; };

	auto fillRuleFor = [](Qt::FillRule fr) {

		return (fr == Qt::OddEvenFill) ? FillRule::EvenOdd : FillRule::NonZero;

	};



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	// Remove selected shapes.

	for (int i = indices.size() - 1; i >= 0; --i) {

		const int idx = indices[i];

		if (idx >= 0 && idx < after.shapes.size()) after.shapes.removeAt(idx);

	}



	QVector<int> newSel;

	const int groupCount = groups.size();

	for (auto it = groups.begin(); it != groups.end(); ++it) {

		const Group &g = it.value();

		Paths64 all;

		for (int idx : g.idx) {

			if (idx < 0 || idx >= before.shapes.size()) continue;

			const auto &sh = before.shapes[idx];

			QPainterPath scene = shapeToScenePath(sh);

			const QList<QPolygonF> polys = pathPolygonsPreferFill(scene);

			for (QPolygonF poly : polys) {

				if (poly.size() < 3) continue;

				if (poly.first() == poly.last()) poly.removeLast();

				if (poly.size() < 3) continue;

				Path64 p;

				p.reserve(size_t(poly.size()));

				for (const auto &pt : poly) p.push_back(Point64(mmToI(pt.x()), mmToI(pt.y())));

				if (p.size() >= 3) all.push_back(std::move(p));

			}

		}

		if (all.empty()) continue;

		Paths64 uni = Union(all, fillRuleFor(g.style.fillRule));

		if (uni.empty()) continue;

		QPainterPath out;

		out.setFillRule(g.style.fillRule);

		for (const auto &p : uni) {

			if (p.size() < 3) continue;

			QPolygonF poly;

			poly.reserve(int(p.size()) + 1);

			for (const auto &pt : p) poly.push_back(QPointF(iToMm(pt.x), iToMm(pt.y)));

			poly.push_back(poly.first());

			out.addPolygon(poly);

		}

		// Clipper2 Union output is already clean — do NOT call out.simplified() here.
		// simplified() uses Qt's internal boolean clipper which crashes on Windows Qt 6
		// with bezier curve inputs.

		if (out.isEmpty()) continue;

		laserapp::SvgShape merged;

		merged.type = laserapp::SvgShapeType::Path;

		merged.layerIndex = g.layerIndex;

		merged.style = g.style;

		merged.translate = QPointF(0, 0);

		merged.transform = QTransform();

		merged.path = out;

		merged.path.setFillRule(g.style.fillRule);

		after.shapes.push_back(merged);

		newSel.push_back(after.shapes.size() - 1);

	}

	if (newSel.isEmpty()) {

		statusBar()->showMessage("Weld Merge Overlaps produced no result.", 5000);

		return;

	}

	pendingReselectIndices_ = newSel;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Weld Merge Overlaps"), before, after));

	{

		QString msg = QStringLiteral("Weld Merge Overlaps created %1 shape(s)." ).arg(newSel.size());

		if (groupCount > 1) {

			msg += QStringLiteral(" (%1 groups preserved)").arg(groupCount);

		}

		statusBar()->showMessage(msg, 5000);

	}

}



void MainWindow::weldCloseOpenPathsSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Weld requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.isEmpty()) {

		statusBar()->showMessage("Select one or more open paths first.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	QSettings s;

	const double lastTol = s.value(QStringLiteral("Weld/closeToleranceMm"), 0.15).toDouble();

	bool ok = false;

	const double tol = QInputDialog::getDouble(this, QStringLiteral("Weld: Close Open Paths"), QStringLiteral("Max endpoint gap (mm):"), lastTol, 0.0, 10.0, 3, &ok);

	if (!ok) return;

	s.setValue(QStringLiteral("Weld/closeToleranceMm"), tol);



	auto dist = [](const QPointF &a, const QPointF &b) { return QLineF(a, b).length(); };



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;



	int closedSubpathCount = 0;

	int changedShapeCount = 0;

	for (int idx : indices) {

		if (idx < 0 || idx >= before.shapes.size() || idx >= after.shapes.size()) continue;

		const auto &sh = before.shapes[idx];

		if (sh.type == laserapp::SvgShapeType::Image || sh.type == laserapp::SvgShapeType::Text) continue;



		QPainterPath scene = shapeToScenePath(sh);

		const QList<QPolygonF> polys = pathPolygonsPreferFill(scene);

		if (polys.isEmpty()) continue;



		QPainterPath out;

		out.setFillRule(sh.style.fillRule);

		int localClosed = 0;

		for (const QPolygonF &polyIn : polys) {

			QPolygonF poly = polyIn;

			if (poly.size() < 2) continue;

			const bool isClosed = (poly.size() >= 2 && poly.first() == poly.last());

			if (isClosed) {

				out.addPolygon(poly);

				continue;

			}

			if (dist(poly.first(), poly.last()) <= tol) {

				// Snap endpoints together (midpoint) before closing.

				const QPointF mid = (poly.first() + poly.last()) * 0.5;

				poly[0] = mid;

				poly[poly.size() - 1] = mid;

				out.addPolygon(poly);

				++localClosed;

			} else {

				QPainterPath open;

				open.moveTo(poly.first());

				for (int i = 1; i < poly.size(); ++i) open.lineTo(poly[i]);

				out.addPath(open);

			}

		}

		if (localClosed <= 0) {

			continue;

		}



		// Do NOT call out.simplified() — it uses Qt's internal boolean clipper
		// which crashes on Windows Qt 6. The path consists of straight-line polygons
		// from tessellation; no simplification is needed.

		if (out.isEmpty()) continue;



		laserapp::SvgShape outShape;

		outShape.type = laserapp::SvgShapeType::Path;

		outShape.style = sh.style;

		outShape.layerIndex = sh.layerIndex;

		outShape.translate = QPointF(0, 0);

		outShape.transform = QTransform();

		outShape.path = out;

		outShape.path.setFillRule(sh.style.fillRule);

		after.shapes[idx] = outShape;



		closedSubpathCount += localClosed;

		++changedShapeCount;

	}

	if (closedSubpathCount == 0) {

		statusBar()->showMessage("Weld Close Open Paths: nothing to close (endpoints not within tolerance).", 3500);

		return;

	}

	pendingReselectIndices_ = indices;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Weld Close Paths"), before, after));

	statusBar()->showMessage(QStringLiteral("Closed %1 subpath(s) in %2 shape(s).").arg(closedSubpathCount).arg(changedShapeCount), 5000);

}



void MainWindow::weldUnionCloseGaps() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Weld requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.size() < 2) {

		statusBar()->showMessage("Select 2 or more closed shapes first.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	QSettings s;

	const double lastTol = s.value(QStringLiteral("Weld/unionToleranceMm"), 0.15).toDouble();

	bool ok = false;

	const double tolMm = QInputDialog::getDouble(this, QStringLiteral("Weld: Union (Close Small Gaps)"), QStringLiteral("Gap tolerance (mm):"), lastTol, 0.0, 5.0, 3, &ok);

	if (!ok) return;

	s.setValue(QStringLiteral("Weld/unionToleranceMm"), tolMm);

	if (tolMm <= 0.0) {

		// Fall back to ordinary boolean union.

		doBoolean(BooleanOp::Union);

		return;

	}



	using namespace Clipper2Lib;

	static constexpr double kScale = 1000.0;

	auto mmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kScale); };

	auto iToMm = [&](int64_t v) -> double { return double(v) / kScale; };

	auto fillRuleFor = [](Qt::FillRule fr) {

		return (fr == Qt::OddEvenFill) ? FillRule::EvenOdd : FillRule::NonZero;

	};



	struct Group {

		int layerIndex = 0;

		laserapp::SvgStyle style;

		QVector<int> idx;

	};

	QMap<QString, Group> groups;

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		const auto &sh = structuredDoc_->shapes[idx];

		if (sh.type == laserapp::SvgShapeType::Image || sh.type == laserapp::SvgShapeType::Text) continue;

		const QString k = QString::number(sh.layerIndex) + QStringLiteral("|") + svgStyleKey(sh.style);

		auto it = groups.find(k);

		if (it == groups.end()) {

			Group g;

			g.layerIndex = sh.layerIndex;

			g.style = sh.style;

			g.idx.push_back(idx);

			groups.insert(k, g);

		} else {

			it->idx.push_back(idx);

		}

	}

	if (groups.isEmpty()) {

		statusBar()->showMessage("Weld Union: no usable shapes selected.", 3000);

		return;

	}



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	for (int i = indices.size() - 1; i >= 0; --i) {

		const int idx = indices[i];

		if (idx >= 0 && idx < after.shapes.size()) after.shapes.removeAt(idx);

	}



	const double delta = std::max(0.0, tolMm) * kScale;

	QVector<int> newSel;

	const int groupCount = groups.size();

	for (auto it = groups.begin(); it != groups.end(); ++it) {

		const Group &g = it.value();

		Paths64 all;

		for (int idx : g.idx) {

			if (idx < 0 || idx >= before.shapes.size()) continue;

			const auto &sh = before.shapes[idx];

			QPainterPath scene = shapeToScenePath(sh);

			const QList<QPolygonF> polys = pathPolygonsPreferFill(scene);

			for (QPolygonF poly : polys) {

				if (poly.size() < 3) continue;

				if (poly.first() == poly.last()) poly.removeLast();

				if (poly.size() < 3) continue;

				Path64 p;

				p.reserve(size_t(poly.size()));

				for (const auto &pt : poly) p.push_back(Point64(mmToI(pt.x()), mmToI(pt.y())));

				if (p.size() >= 3) all.push_back(std::move(p));

			}

		}

		if (all.empty()) continue;

		Paths64 inflated = InflatePaths(all, delta, JoinType::Round, EndType::Polygon);

		Paths64 uni = Union(inflated, fillRuleFor(g.style.fillRule));

		Paths64 deflated = InflatePaths(uni, -delta, JoinType::Round, EndType::Polygon);

		if (deflated.empty()) continue;

		QPainterPath out;

		out.setFillRule(g.style.fillRule);

		for (const auto &p : deflated) {

			if (p.size() < 3) continue;

			QPolygonF poly;

			poly.reserve(int(p.size()) + 1);

			for (const auto &pt : p) poly.push_back(QPointF(iToMm(pt.x), iToMm(pt.y)));

			poly.push_back(poly.first());

			out.addPolygon(poly);

		}

		// Clipper2 deflate output is already clean — do NOT call simplified() here.
		// simplified() uses Qt's internal clipper which crashes on Windows Qt 6.
		if (out.isEmpty()) continue;

		laserapp::SvgShape merged;

		merged.type = laserapp::SvgShapeType::Path;

		merged.layerIndex = g.layerIndex;

		merged.style = g.style;

		merged.translate = QPointF(0, 0);

		merged.transform = QTransform();

		merged.path = out;

		merged.path.setFillRule(g.style.fillRule);

		after.shapes.push_back(merged);

		newSel.push_back(after.shapes.size() - 1);

	}

	if (newSel.isEmpty()) {

		statusBar()->showMessage("Weld Union produced empty result.", 5000);

		return;

	}

	pendingReselectIndices_ = newSel;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Weld Union"), before, after));

	{

		QString msg = QStringLiteral("Weld Union applied (%1 shape(s)).").arg(newSel.size());

		if (groupCount > 1) {

			msg += QStringLiteral(" (%1 groups preserved)").arg(groupCount);

		}

		statusBar()->showMessage(msg, 5000);

	}

}



void MainWindow::doBoolean(BooleanOp op) {

	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Boolean ops require structured edit (simple SVG).", 5000);

		return;

	}



	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.size() < 2) {

		statusBar()->showMessage("Select at least 2 shapes for boolean operations.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			continue;

		}

		if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image) {

			statusBar()->showMessage("Boolean ops don't support images.", 5000);

			return;

		}

	}



	const laserapp::SvgDocument before = *structuredDoc_;

	int baseIdx = indices[0];

	if (baseIdx < 0 || baseIdx >= structuredDoc_->shapes.size()) {

		return;

	}

	if (op == BooleanOp::Subtract) {

		double bestArea = -1.0;

		for (int idx : indices) {

			if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

				continue;

			}

			const QRectF b = shapeToScenePath(structuredDoc_->shapes[idx]).boundingRect();

			const double a = std::abs(b.width() * b.height());

			if (a > bestArea) {

				bestArea = a;

				baseIdx = idx;

			}

		}

	}

	const laserapp::SvgStyle style = structuredDoc_->shapes[baseIdx].style;



	using namespace Clipper2Lib;
	static constexpr double kBoolScale = 1000.0;
	auto boolMmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kBoolScale); };
	auto boolIToMm = [&](int64_t v) -> double { return double(v) / kBoolScale; };
	auto boolPathToPaths64 = [&](const QPainterPath &path) -> Paths64 {
		Paths64 result;
		for (QPolygonF poly : pathPolygonsPreferFill(path)) {
			if (poly.size() < 3) continue;
			if (poly.first() == poly.last()) poly.removeLast();
			if (poly.size() < 3) continue;
			Path64 p;
			p.reserve(size_t(poly.size()));
			for (const auto &pt : poly)
				p.push_back(Point64(boolMmToI(pt.x()), boolMmToI(pt.y())));
			result.push_back(std::move(p));
		}
		return result;
	};
	auto boolPaths64ToPath = [&](const Paths64 &paths, Qt::FillRule fillRule) -> QPainterPath {
		QPainterPath out;
		out.setFillRule(fillRule);
		for (const auto &p : paths) {
			if (p.size() < 3) continue;
			QPolygonF poly;
			poly.reserve(int(p.size()) + 1);
			for (const auto &pt : p) poly.push_back(QPointF(boolIToMm(pt.x), boolIToMm(pt.y)));
			poly.push_back(poly.first());
			out.addPolygon(poly);
		}
		return out;
	};

	QPainterPath acc;
	if (op == BooleanOp::Union) {
		// Union via Clipper2 — avoids QPainterPath::united() which uses Qt's internal
		// boolean clipper and crashes on Windows Qt 6 with bezier curve inputs (circles,
		// ellipses, arc text, etc.).
		Paths64 allPaths;
		for (int idx : indices) {
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
			const Paths64 ps = boolPathToPaths64(shapeToScenePath(structuredDoc_->shapes[idx]));
			allPaths.insert(allPaths.end(), ps.begin(), ps.end());
		}
		acc = boolPaths64ToPath(Union(allPaths, FillRule::EvenOdd), style.fillRule);
	} else {
		// Intersect or Subtract: use Clipper2 for numerical stability
		Paths64 accPaths = boolPathToPaths64(shapeToScenePath(structuredDoc_->shapes[baseIdx]));
		for (int idx : indices) {
			if (idx == baseIdx) continue;
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
			const Paths64 clip = boolPathToPaths64(shapeToScenePath(structuredDoc_->shapes[idx]));
			if (clip.empty()) continue;
			if (op == BooleanOp::Intersect)
				accPaths = Intersect(accPaths, clip, FillRule::EvenOdd);
			else
				accPaths = Difference(accPaths, clip, FillRule::EvenOdd);
		}
		// Clipper2 output is already clean — no simplified() needed
		// (simplified() uses Qt's internal clipper which crashes on Windows Qt 6)
		acc = boolPaths64ToPath(accPaths, style.fillRule);
	}



	if (acc.isEmpty()) {

		statusBar()->showMessage("Boolean result is empty.", 5000);

		return;

	}



	laserapp::SvgDocument after = *structuredDoc_;

	// Remove selected shapes (descending indices).

	for (int i = indices.size() - 1; i >= 0; --i) {

		const int idx = indices[i];

		if (idx >= 0 && idx < after.shapes.size()) {

			after.shapes.removeAt(idx);

		}

	}



	laserapp::SvgShape merged;

	merged.type = laserapp::SvgShapeType::Path;

	merged.style = style;

	merged.style.fillRule = Qt::OddEvenFill;

	merged.translate = QPointF(0, 0);

	merged.path = acc;

	merged.path.setFillRule(Qt::OddEvenFill);

	after.shapes.push_back(merged);

	const int mergedIdx = after.shapes.size() - 1;



	QString label;

	switch (op) {

		case BooleanOp::Union:

			label = "Boolean Union";

			break;

		case BooleanOp::Subtract:

			label = "Boolean Subtract";

			break;

		case BooleanOp::Intersect:

			label = "Boolean Intersect";

			break;

	}



	pendingReselectIndices_.clear();

	pendingReselectIndices_.push_back(mergedIdx);

	undoStack_.push(new BooleanCommand(this, label, before, after, indices, QVector<int>{mergedIdx}));

	statusBar()->showMessage("Boolean operation applied.", 2000);

}

// ============================================================================
// Crop to Shape
// ============================================================================

void MainWindow::cropToShape() {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Crop to Shape requires structured edit.", 5000);
		return;
	}

	QVector<int> indices = preview_->selectedShapeIndices();
	if (indices.size() < 2) {
		statusBar()->showMessage("Select at least 2 shapes for Crop to Shape.", 5000);
		return;
	}
	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());

	// Topmost (highest z-index) is the cutter
	const int cutterIdx = indices.last();
	if (cutterIdx < 0 || cutterIdx >= structuredDoc_->shapes.size()) return;

	const auto &cutterShape = structuredDoc_->shapes[cutterIdx];
	if (cutterShape.type == laserapp::SvgShapeType::Image) {
		statusBar()->showMessage("Crop to Shape: the cutter (topmost shape) cannot be an image.", 5000);
		return;
	}

	QPainterPath cutterScenePath = shapeToScenePath(cutterShape);
	if (cutterScenePath.isEmpty()) {
		statusBar()->showMessage("Crop to Shape: cutter shape has no geometry.", 5000);
		return;
	}

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	// Build cropped results for each target shape (all selected except cutter)
	QVector<laserapp::SvgShape> croppedResults;
	int processedCount = 0;

	using namespace Clipper2Lib;
	static constexpr double kCropScale = 1000.0;
	auto cropMmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kCropScale); };
	auto cropIToMm = [&](int64_t v) -> double { return double(v) / kCropScale; };
	auto cropPathToPaths64 = [&](const QPainterPath &path) -> Paths64 {
		Paths64 result;
		for (QPolygonF poly : pathPolygonsPreferFill(path)) {
			if (poly.size() < 3) continue;
			if (poly.first() == poly.last()) poly.removeLast();
			if (poly.size() < 3) continue;
			Path64 p;
			p.reserve(size_t(poly.size()));
			for (const auto &pt : poly)
				p.push_back(Point64(cropMmToI(pt.x()), cropMmToI(pt.y())));
			result.push_back(std::move(p));
		}
		return result;
	};
	auto cropPaths64ToPath = [&](const Paths64 &paths, Qt::FillRule fillRule) -> QPainterPath {
		QPainterPath out;
		out.setFillRule(fillRule);
		for (const auto &p : paths) {
			if (p.size() < 3) continue;
			QPolygonF poly;
			poly.reserve(int(p.size()) + 1);
			for (const auto &pt : p) poly.push_back(QPointF(cropIToMm(pt.x), cropIToMm(pt.y)));
			poly.push_back(poly.first());
			out.addPolygon(poly);
		}
		return out;
	};

	for (int idx : indices) {
		if (idx == cutterIdx) continue;
		if (idx < 0 || idx >= after.shapes.size()) continue;

		laserapp::SvgShape shape = after.shapes[idx]; // copy

		if (shape.type == laserapp::SvgShapeType::Image) {
			// Image: apply clip-path mask in image-local coords
			QTransform toLocal = QTransform::fromTranslate(
				-shape.translate.x(), -shape.translate.y());
			QPainterPath clipLocal = toLocal.map(cutterScenePath);
			clipLocal.setFillRule(Qt::WindingFill);
			// NOTE: Do NOT call clipLocal.simplified() here.
			// simplified() uses Qt's internal path clipper which crashes in Qt 6 on
			// Windows for bezier curve inputs (same bug as QPainterPath::intersected()).
			// Clipper2 handles bezier flattening safely via toSubpathPolygons() instead.

			// If image already has a clip, intersect with existing via Clipper2
			if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
				const Paths64 sp = cropPathToPaths64(clipLocal);
				const Paths64 cp = cropPathToPaths64(shape.clipPath);
				if (!sp.empty() && !cp.empty()) {
					// Clipper2 output is already clean — no simplified() needed
					clipLocal = cropPaths64ToPath(Intersect(sp, cp, FillRule::EvenOdd), Qt::WindingFill);
				} else {
					clipLocal = QPainterPath(); // degenerate clip — hide entirely
				}
			}

			shape.hasClipPath = true;
			shape.clipPath = clipLocal;
			croppedResults.push_back(std::move(shape));
			++processedCount;

		} else if (shape.type == laserapp::SvgShapeType::Text) {
			// Skip text, keep as-is
			croppedResults.push_back(std::move(shape));

		} else {
			// Vector: boolean intersection with cutter via Clipper2 (robust integer arithmetic)
			const Paths64 subjectPaths = cropPathToPaths64(shapeToScenePath(after.shapes[idx]));
			const Paths64 clipPaths    = cropPathToPaths64(cutterScenePath);
			if (!subjectPaths.empty() && !clipPaths.empty()) {
				const Paths64 inter = Intersect(subjectPaths, clipPaths, FillRule::EvenOdd);
				if (!inter.empty()) {
					// Clipper2 output is already non-self-intersecting clean polygons —
					// do NOT call result.simplified() here. simplified() uses Qt's internal
					// path clipper which crashes on Windows Qt 6 (same bug as intersected()).
					QPainterPath result = cropPaths64ToPath(inter, shape.style.fillRule);
					if (!result.isEmpty()) {
						shape.type = laserapp::SvgShapeType::Path;
						shape.path = result;
						shape.path.setFillRule(shape.style.fillRule);
						shape.translate = QPointF(0, 0);
						shape.transform = QTransform();
						shape.rect = QRectF();
						shape.points.clear();
						shape.hasClipPath = false;
						shape.clipPath = QPainterPath();
						croppedResults.push_back(std::move(shape));
					}
				}
			}
			++processedCount;
		}
	}

	if (processedCount == 0) {
		statusBar()->showMessage("Crop to Shape: no shapes were modified.", 5000);
		return;
	}

	// Remove all selected shapes from 'after' (descending order)
	for (int i = indices.size() - 1; i >= 0; --i) {
		const int idx = indices[i];
		if (idx >= 0 && idx < after.shapes.size())
			after.shapes.removeAt(idx);
	}

	// Append cropped results
	QVector<int> newSel;
	for (auto &s : croppedResults) {
		after.shapes.push_back(std::move(s));
		newSel.push_back(after.shapes.size() - 1);
	}

	pendingReselectIndices_ = newSel;
	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Crop to Shape"), before, after));
	statusBar()->showMessage(
		QStringLiteral("Crop to Shape applied to %1 shape(s).").arg(processedCount), 2000);
}

