// Path Optimization Module Implementation
// 
// Extracted from gcode_export.cpp to provide reusable path optimization.
// See gcode_path_optimizer.h for module documentation.

#include "gcode_path_optimizer.h"
#include "gcode_vector_export.h"
#include "gcode_raster_export.h"

#include <QtCore/QMap>
#include <QtGui/QPainterPath>
#include <QtGui/QPolygonF>

#include <algorithm>
#include <cmath>
#include <limits>

namespace laserapp {

namespace {

} // anonymous namespace

GcodePathOptimizer::GcodePathOptimizer(const ViewBox &viewBox, const GcodeSettings &settings)
	: vb_(viewBox), s_(settings)
{
}

void GcodePathOptimizer::computeEntryExit(const SvgShape *shapePtr, QPointF &entryMm, QPointF &exitMm) const {
	entryMm = QPointF(0, 0);
	exitMm = QPointF(0, 0);
	if (!shapePtr) return;
	if (shapePtr->type == SvgShapeType::Image) {
		const QRectF r = shapePtr->rect.normalized();
		const QPointF cLocal = r.center();
		const QPointF cSvg = mapImageLocalToSvgScene(*shapePtr, cLocal);
		const QPointF cMm = svgToMachine(cSvg, vb_, s_);
		entryMm = cMm;
		exitMm = cMm;
		return;
	}
	QPainterPath scenePath = shapeToScenePath(*shapePtr);
	if (scenePath.isEmpty()) return;
	const QList<QPolygonF> subpaths = pathPolygonsPreferFill(scenePath);
	bool any = false;
	for (const QPolygonF &poly : subpaths) {
		if (poly.isEmpty()) continue;
		QPointF firstMm = svgToMachine(poly.first(), vb_, s_);
		QPointF lastMm = svgToMachine(poly.last(), vb_, s_);
		if (!any) {
			entryMm = firstMm;
			any = true;
		}
		exitMm = lastMm;
	}
}

double GcodePathOptimizer::endpointDist2(const QPointF &a, const QPointF &b) const {
	const double dx = a.x() - b.x();
	const double dy = a.y() - b.y();
	return dx * dx + dy * dy;
}

double GcodePathOptimizer::edgeCost2(const SvgShape *aShape, const SvgShape *bShape) const {
	QPointF a0, a1, b0, b1;
	computeEntryExit(aShape, a0, a1);
	computeEntryExit(bShape, b0, b1);
	if (!s_.optimizeAllowReverse) {
		return endpointDist2(a1, b0);
	}
	double best = endpointDist2(a0, b0);
	best = std::min(best, endpointDist2(a0, b1));
	best = std::min(best, endpointDist2(a1, b0));
	best = std::min(best, endpointDist2(a1, b1));
	return best;
}

void GcodePathOptimizer::refineTwoOpt(QVector<const SvgShape *> &order) const {
	const int n = order.size();
	if (n < 4) return;
	const int maxPasses = 8;
	for (int pass = 0; pass < maxPasses; ++pass) {
		bool improved = false;
		for (int i = 0; i < n - 3; ++i) {
			for (int k = i + 1; k < n - 1; ++k) {
				const SvgShape *a = order[i];
				const SvgShape *b = order[i + 1];
				const SvgShape *c = order[k];
				const SvgShape *d = order[k + 1];
				const double before = edgeCost2(a, b) + edgeCost2(c, d);
				const double after = edgeCost2(a, c) + edgeCost2(b, d);
				if (after + 1e-9 < before) {
					std::reverse(order.begin() + (i + 1), order.begin() + (k + 1));
					improved = true;
				}
			}
		}
		if (!improved) break;
	}
}

QVector<QPolygonF> GcodePathOptimizer::shapeToPolygons(const SvgShape *sp) const {
	QVector<QPolygonF> result;
	if (!sp) return result;
	
	QPainterPath path = shapeToScenePath(*sp);
	QList<QPolygonF> subpaths = pathPolygonsPreferFill(path);
	for (const QPolygonF &poly : subpaths) {
		if (poly.size() >= 3) {
			result.push_back(poly);
		}
	}
	return result;
}

QVector<int> GcodePathOptimizer::computeNestingLevels(const QVector<const SvgShape *> &shapes) const {
	QVector<int> levels(shapes.size(), 0);
	QVector<QVector<QPolygonF>> allPolys(shapes.size());
	
	for (int i = 0; i < shapes.size(); ++i) {
		allPolys[i] = shapeToPolygons(shapes[i]);
	}
	
	for (int i = 0; i < shapes.size(); ++i) {
		if (allPolys[i].isEmpty()) continue;
		
		QPointF testPt = allPolys[i][0].isEmpty() ? QPointF(0, 0) : allPolys[i][0][0];
		
		int containCount = 0;
		for (int j = 0; j < shapes.size(); ++j) {
			if (i == j) continue;
			for (const QPolygonF &poly : allPolys[j]) {
				if (poly.size() >= 3 && poly.containsPoint(testPt, Qt::OddEvenFill)) {
					containCount++;
					break;
				}
			}
		}
		
		levels[i] = containCount;
	}
	
	return levels;
}

QVector<ShapePlan> GcodePathOptimizer::assignDirectionsFromCursor(const QVector<const SvgShape *> &order) const {
	QVector<ShapePlan> out;
	out.reserve(order.size());
	QPointF cursor(0, 0);
	for (const SvgShape *sp : order) {
		ShapePlan p;
		p.shape = sp;
		p.reverse = false;
		if (s_.optimizeAllowReverse && sp && sp->type != SvgShapeType::Image) {
			QPointF entryMm, exitMm;
			computeEntryExit(sp, entryMm, exitMm);
			const double dEntry = endpointDist2(cursor, entryMm);
			const double dExit = endpointDist2(cursor, exitMm);
			if (dExit + 1e-9 < dEntry) {
				p.reverse = true;
				cursor = entryMm;
			} else {
				cursor = exitMm;
			}
		} else {
			QPointF entryMm, exitMm;
			computeEntryExit(sp, entryMm, exitMm);
			cursor = exitMm;
		}
		out.push_back(p);
	}
	return out;
}

double GcodePathOptimizer::travelCost(const QVector<ShapePlan> &plan) const {
	double total = 0.0;
	QPointF cursor(0, 0);
	for (const auto &p : plan) {
		if (!p.shape) continue;
		QPointF entryMm, exitMm;
		computeEntryExit(p.shape, entryMm, exitMm);
		const QPointF start = p.reverse ? exitMm : entryMm;
		const QPointF end = p.reverse ? entryMm : exitMm;
		total += std::hypot(start.x() - cursor.x(), start.y() - cursor.y());
		cursor = end;
	}
	return total;
}

QVector<const SvgShape *> GcodePathOptimizer::greedyFromStart(const QVector<const SvgShape *> &shapes, int startIdx) const {
	QVector<const SvgShape *> remaining;
	remaining.reserve(shapes.size());
	for (int i = 0; i < shapes.size(); ++i) {
		if (i == startIdx) continue;
		remaining.push_back(shapes[i]);
	}
	QVector<const SvgShape *> order;
	order.reserve(shapes.size());
	order.push_back(shapes[startIdx]);
	QPointF cursor(0, 0);
	{
		QPointF entryMm, exitMm;
		computeEntryExit(shapes[startIdx], entryMm, exitMm);
		if (s_.optimizeAllowReverse && shapes[startIdx]->type != SvgShapeType::Image) {
			cursor = (endpointDist2(cursor, exitMm) + 1e-9 < endpointDist2(cursor, entryMm)) ? entryMm : exitMm;
		} else {
			cursor = exitMm;
		}
	}
	while (!remaining.isEmpty()) {
		int bestIdx = 0;
		double bestD2 = std::numeric_limits<double>::infinity();
		for (int i = 0; i < remaining.size(); ++i) {
			QPointF entryMm, exitMm;
			computeEntryExit(remaining[i], entryMm, exitMm);
			double d2 = endpointDist2(cursor, entryMm);
			if (s_.optimizeAllowReverse && remaining[i]->type != SvgShapeType::Image) {
				d2 = std::min(d2, endpointDist2(cursor, exitMm));
			}
			if (d2 < bestD2) {
				bestD2 = d2;
				bestIdx = i;
			}
		}
		const SvgShape *picked = remaining.takeAt(bestIdx);
		order.push_back(picked);
		QPointF entryMm, exitMm;
		computeEntryExit(picked, entryMm, exitMm);
		cursor = exitMm;
	}
	return order;
}

QVector<ShapePlan> GcodePathOptimizer::optimizeLayerWithNesting(
	const QVector<const SvgShape *> &shapes,
	const QVector<int> &nestingLevels
) const {
	QMap<int, QVector<int>> shapesByNesting;
	int maxNesting = 0;
	for (int i = 0; i < shapes.size(); ++i) {
		const int level = nestingLevels[i];
		shapesByNesting[level].push_back(i);
		maxNesting = std::max(maxNesting, level);
	}
	
	QVector<ShapePlan> finalPlan;
	finalPlan.reserve(shapes.size());
	QPointF cursor(0, 0);
	
	for (int nestLevel = maxNesting; nestLevel >= 0; --nestLevel) {
		if (!shapesByNesting.contains(nestLevel)) continue;
		
		const QVector<int> &indices = shapesByNesting[nestLevel];
		if (indices.isEmpty()) continue;
		
		QVector<const SvgShape *> levelShapes;
		for (int idx : indices) {
			if (shapes[idx]) {
				levelShapes.push_back(shapes[idx]);
			}
		}
		
		if (levelShapes.isEmpty()) continue;
		
		QVector<bool> used(levelShapes.size(), false);
		for (int picked = 0; picked < levelShapes.size(); ++picked) {
			int bestIdx = -1;
			double bestD2 = std::numeric_limits<double>::infinity();
			
			for (int i = 0; i < levelShapes.size(); ++i) {
				if (used[i]) continue;
				QPointF entryMm, exitMm;
				computeEntryExit(levelShapes[i], entryMm, exitMm);
				double d2 = endpointDist2(cursor, entryMm);
				if (s_.optimizeAllowReverse && levelShapes[i]->type != SvgShapeType::Image) {
					d2 = std::min(d2, endpointDist2(cursor, exitMm));
				}
				if (d2 < bestD2) {
					bestD2 = d2;
					bestIdx = i;
				}
			}
			
			if (bestIdx < 0) break;
			used[bestIdx] = true;
			
			const SvgShape *sp = levelShapes[bestIdx];
			ShapePlan p;
			p.shape = sp;
			p.nestingLevel = nestLevel;
			p.reverse = false;
			
			if (s_.optimizeAllowReverse && sp && sp->type != SvgShapeType::Image) {
				QPointF entryMm, exitMm;
				computeEntryExit(sp, entryMm, exitMm);
				const double dEntry = endpointDist2(cursor, entryMm);
				const double dExit = endpointDist2(cursor, exitMm);
				if (dExit + 1e-9 < dEntry) {
					p.reverse = true;
					cursor = entryMm;
				} else {
					cursor = exitMm;
				}
			} else {
				QPointF entryMm, exitMm;
				computeEntryExit(sp, entryMm, exitMm);
				cursor = exitMm;
			}
			
			finalPlan.push_back(p);
		}
	}
	
	return finalPlan;
}

QVector<const SvgShape *> GcodePathOptimizer::solveExactTsp(const QVector<const SvgShape *> &shapes) const {
	const int n = shapes.size();
	const int N = n + 1;
	QVector<QVector<double>> dist;
	dist.resize(N);
	for (int i = 0; i < N; ++i) dist[i].resize(N);
	
	for (int i = 0; i < n; ++i) {
		QPointF entryMm, exitMm;
		computeEntryExit(shapes[i], entryMm, exitMm);
		dist[0][i + 1] = std::sqrt(std::min(endpointDist2(QPointF(0, 0), entryMm), endpointDist2(QPointF(0, 0), exitMm)));
		dist[i + 1][0] = dist[0][i + 1];
	}
	for (int i = 0; i < n; ++i) {
		dist[i + 1][i + 1] = 0.0;
		for (int j = i + 1; j < n; ++j) {
			const double d = std::sqrt(edgeCost2(shapes[i], shapes[j]));
			dist[i + 1][j + 1] = d;
			dist[j + 1][i + 1] = d;
		}
	}

	const int FULL = (1 << n);
	QVector<QVector<double>> dp(FULL, QVector<double>(n, std::numeric_limits<double>::infinity()));
	QVector<QVector<int>> parent(FULL, QVector<int>(n, -1));
	for (int i = 0; i < n; ++i) {
		dp[1 << i][i] = dist[0][i + 1];
	}
	for (int mask = 1; mask < FULL; ++mask) {
		for (int last = 0; last < n; ++last) {
			if (!(mask & (1 << last))) continue;
			const double curCost = dp[mask][last];
			if (!std::isfinite(curCost)) continue;
			for (int nxt = 0; nxt < n; ++nxt) {
				if (mask & (1 << nxt)) continue;
				const int nmask = mask | (1 << nxt);
				const double cand = curCost + dist[last + 1][nxt + 1];
				if (cand + 1e-12 < dp[nmask][nxt]) {
					dp[nmask][nxt] = cand;
					parent[nmask][nxt] = last;
				}
			}
		}
	}
	int bestLast = 0;
	double best = std::numeric_limits<double>::infinity();
	const int fullMask = FULL - 1;
	for (int last = 0; last < n; ++last) {
		if (dp[fullMask][last] < best) {
			best = dp[fullMask][last];
			bestLast = last;
		}
	}
	QVector<const SvgShape *> order;
	order.reserve(n);
	int mask = fullMask;
	int last = bestLast;
	while (last >= 0) {
		order.push_back(shapes[last]);
		const int prev = parent[mask][last];
		mask &= ~(1 << last);
		last = prev;
	}
	std::reverse(order.begin(), order.end());
	return order;
}

QVector<ShapePlan> GcodePathOptimizer::optimizeLayerStandard(const QVector<const SvgShape *> &shapes) const {
	if (shapes.isEmpty()) return QVector<ShapePlan>();

	QVector<const SvgShape *> bestOrder;
	double bestCost = std::numeric_limits<double>::infinity();

	if (s_.pathOptimizeMode == PathOptimizeMode::ExactTsp && shapes.size() <= std::max(4, s_.pathOptimizeExactMaxShapes)) {
		bestOrder = solveExactTsp(shapes);
	} else if (s_.pathOptimizeMode == PathOptimizeMode::MultiStartTwoOpt) {
		const int n = shapes.size();
		const int tries = std::clamp(s_.pathOptimizeMultiStarts, 1, std::min(64, n));
		for (int t = 0; t < tries; ++t) {
			const int startIdx = (t * n) / tries;
			QVector<const SvgShape *> order = greedyFromStart(shapes, startIdx);
			if (wantsTwoOpt()) refineTwoOpt(order);
			QVector<ShapePlan> plan = assignDirectionsFromCursor(order);
			const double cost = travelCost(plan);
			if (cost + 1e-9 < bestCost) {
				bestCost = cost;
				bestOrder = order;
			}
		}
	} else {
		bestOrder = greedyFromStart(shapes, 0);
		if (wantsTwoOpt()) refineTwoOpt(bestOrder);
	}

	return assignDirectionsFromCursor(bestOrder);
}

bool GcodePathOptimizer::shouldOptimize() const {
	return s_.pathOptimizeMode != PathOptimizeMode::Off;
}

bool GcodePathOptimizer::wantsTwoOpt() const {
	return s_.pathOptimizeMode == PathOptimizeMode::GreedyTwoOpt
		|| s_.pathOptimizeMode == PathOptimizeMode::MultiStartTwoOpt;
}

QVector<QVector<ShapePlan>> GcodePathOptimizer::optimizeLayers(
	const QVector<SvgLayer> &layers,
	const QVector<QVector<const SvgShape *>> &shapesByLayer
) {
	QVector<QVector<ShapePlan>> plansByLayer;
	plansByLayer.resize(layers.size());
	
	for (int li = 0; li < layers.size(); ++li) {
		plansByLayer[li].reserve(shapesByLayer[li].size());
		
		QVector<int> nestingLevels;
		if (s_.optimizeInnerBeforeOuter && layers[li].opType == LayerOperationType::Cut) {
			nestingLevels = computeNestingLevels(shapesByLayer[li]);
		}
		
		for (int i = 0; i < shapesByLayer[li].size(); ++i) {
			const SvgShape *sp = shapesByLayer[li][i];
			ShapePlan p;
			p.shape = sp;
			p.reverse = false;
			p.nestingLevel = (nestingLevels.isEmpty()) ? 0 : nestingLevels[i];
			plansByLayer[li].push_back(p);
		}
	}

	stats_.wasOptimized = shouldOptimize();
	
	if (shouldOptimize()) {
		double baselineTravelMm = 0.0;
		int totalShapes = 0;
		int maxNestingLevel = 0;
		for (int li = 0; li < plansByLayer.size(); ++li) {
			baselineTravelMm += travelCost(plansByLayer[li]);
			totalShapes += plansByLayer[li].size();
			for (const auto &p : plansByLayer[li]) {
				maxNestingLevel = std::max(maxNestingLevel, p.nestingLevel);
			}
		}
		stats_.travelDistanceBeforeMm = baselineTravelMm;
		stats_.shapeCount = totalShapes;
		stats_.nestingLevels = maxNestingLevel + 1;
		
		switch (s_.pathOptimizeMode) {
			case PathOptimizeMode::Greedy:
				stats_.method = "Greedy";
				break;
			case PathOptimizeMode::GreedyTwoOpt:
				stats_.method = "Greedy + 2-opt";
				break;
			case PathOptimizeMode::MultiStartTwoOpt:
				stats_.method = QString("Multi-start (%1) + 2-opt").arg(s_.pathOptimizeMultiStarts);
				break;
			case PathOptimizeMode::ExactTsp:
				stats_.method = "Exact TSP";
				break;
			default:
				stats_.method = "Unknown";
		}
		if (s_.optimizeInnerBeforeOuter && maxNestingLevel > 0) {
			stats_.method += " + Inner-first";
		}
		
		for (int li = 0; li < plansByLayer.size(); ++li) {
			bool useNestingPriority = s_.optimizeInnerBeforeOuter 
				&& li < layers.size() 
				&& layers[li].opType == LayerOperationType::Cut;
			
			if (useNestingPriority) {
				QVector<int> nestingLevels;
				nestingLevels.reserve(plansByLayer[li].size());
				for (const auto &p : plansByLayer[li]) {
					nestingLevels.push_back(p.nestingLevel);
				}
				
				QVector<const SvgShape *> shapes;
				shapes.reserve(plansByLayer[li].size());
				for (const auto &p : plansByLayer[li]) {
					if (p.shape) shapes.push_back(p.shape);
				}
				
				plansByLayer[li] = optimizeLayerWithNesting(shapes, nestingLevels);
			} else {
				QVector<const SvgShape *> shapes;
				shapes.reserve(plansByLayer[li].size());
				for (const auto &p : plansByLayer[li]) {
					if (p.shape) shapes.push_back(p.shape);
				}
				if (!shapes.isEmpty()) {
					plansByLayer[li] = optimizeLayerStandard(shapes);
				}
			}
		}
		
		double optimizedTravelMm = 0.0;
		for (int li = 0; li < plansByLayer.size(); ++li) {
			optimizedTravelMm += travelCost(plansByLayer[li]);
		}
		stats_.travelDistanceAfterMm = optimizedTravelMm;
		
		const double distanceSavedMm = stats_.travelDistanceBeforeMm - stats_.travelDistanceAfterMm;
		if (distanceSavedMm > 0.0 && s_.rapidRateMmPerMin > 0.0) {
			stats_.timeSavedSeconds = (distanceSavedMm / s_.rapidRateMmPerMin) * 60.0;
		}
	}
	
	return plansByLayer;
}

} // namespace laserapp
