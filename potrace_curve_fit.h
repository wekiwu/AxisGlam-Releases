// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtGui/QPainterPath>
#include <QtCore/QVector>
#include <QtCore/QPointF>
#include <QtGui/QPolygonF>

namespace laserapp {

/// Options controlling Potrace-style Bezier curve fitting.
struct CurveFitOptions {
	/// Corner threshold (Potrace "alphamax").
	///   0      = all corners (pure polygon output)
	///   1.0    = balanced (default, matches Potrace)
	///   >= 1.334 = no corners (fully smooth curves)
	double alphaMax = 1.0;

	/// Curve optimization tolerance.  Higher = fewer segments, less fidelity.
	/// 0.0 disables optimization.  Potrace default is 0.2.
	double optTolerance = 0.2;

	/// When true, run the optimization pass that merges compatible adjacent
	/// Bezier segments into single segments.
	bool optimizeCurves = true;
};

/// Take a closed polygon (e.g. from marching squares) and fit smooth cubic
/// Bezier curves to it.  Returns a QPainterPath with cubicTo() for smooth
/// segments and lineTo() for detected corners.
///
/// The input polygon should be closed (first == last point) and have at
/// least 3 unique vertices.  If the polygon is too small or degenerate,
/// returns it as-is with lineTo().
QPainterPath fitCurvesToPolygon(const QPolygonF &polygon,
                                const CurveFitOptions &opts = {});

/// Batch version: process multiple polygons and return corresponding paths.
QVector<QPainterPath> fitCurvesToPolygons(const QVector<QPolygonF> &polygons,
                                          const CurveFitOptions &opts = {});

} // namespace laserapp
