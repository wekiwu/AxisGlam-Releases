// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Path Optimization Module for G-code Export
// 
// This module was extracted from gcode_export.cpp to provide modular path optimization
// functionality for laser/CNC toolpath generation. It includes:
//
// - Entry/exit point computation for shapes
// - Distance and cost calculations for path segments
// - 2-opt refinement algorithm for local path improvement
// - Nesting detection for inner-before-outer optimization
// - Multiple optimization strategies:
//   * Greedy nearest-neighbor
//   * Greedy + 2-opt refinement
//   * Multi-start greedy with 2-opt
//   * Exact TSP solver (Held-Karp algorithm for small N)
//
// The optimizer produces a sequence of ShapePlan objects that specify:
// - Which shape to process
// - Whether to reverse the shape's path
// - Nesting level (for inner-first cutting)

#pragma once

#include <QtCore/QMap>
#include <QtCore/QPointF>
#include <QtGui/QPolygonF>
#include <QtCore/QVector>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

struct ShapePlan {
	const SvgShape *shape = nullptr;
	bool reverse = false;
	int nestingLevel = 0; // 0 = outermost, 1 = hole in outer, 2 = island in hole, etc.
};

class GcodePathOptimizer {
public:
	GcodePathOptimizer(const ViewBox &viewBox, const GcodeSettings &settings);
	
	// Optimize shape order and direction for all layers
	// Returns optimized shape plans per layer
	QVector<QVector<ShapePlan>> optimizeLayers(
		const QVector<SvgLayer> &layers,
		const QVector<QVector<const SvgShape *>> &shapesByLayer
	);
	
	// Get optimization statistics
	PathOptimizationStats getStats() const { return stats_; }

private:
	// Core optimization functions
	void computeEntryExit(const SvgShape *shapePtr, QPointF &entryMm, QPointF &exitMm) const;
	double endpointDist2(const QPointF &a, const QPointF &b) const;
	double edgeCost2(const SvgShape *aShape, const SvgShape *bShape) const;
	void refineTwoOpt(QVector<const SvgShape *> &order) const;
	void refineOrOpt(QVector<const SvgShape *> &order) const;
	void refineLocal(QVector<const SvgShape *> &order) const;
	
	// Shape analysis
	QVector<QPolygonF> shapeToPolygons(const SvgShape *sp) const;
	QVector<int> computeNestingLevels(const QVector<const SvgShape *> &shapes) const;
	
	// Direction assignment
	QVector<ShapePlan> assignDirectionsFromCursor(const QVector<const SvgShape *> &order) const;
	
	// Cost calculation
	double travelCost(const QVector<ShapePlan> &plan) const;
	
	// Greedy algorithm
	QVector<const SvgShape *> greedyFromStart(const QVector<const SvgShape *> &shapes, int startIdx) const;
	QVector<const SvgShape *> greedyWithLookahead(
		const QVector<const SvgShape *> &shapes, int startIdx, int lookahead) const;
	
	// Layer optimization strategies
	QVector<ShapePlan> optimizeLayerWithNesting(
		const QVector<const SvgShape *> &shapes,
		const QVector<int> &nestingLevels
	) const;
	
	QVector<ShapePlan> optimizeLayerStandard(const QVector<const SvgShape *> &shapes) const;
	
	// Exact TSP solver (Held-Karp)
	QVector<const SvgShape *> solveExactTsp(const QVector<const SvgShape *> &shapes) const;
	
	// Helper predicates
	bool shouldOptimize() const;
	bool wantsTwoOpt() const;
	bool wantsLocalRefinement() const;
	
	const ViewBox &vb_;
	const GcodeSettings &s_;
	PathOptimizationStats stats_;
};

} // namespace laserapp
