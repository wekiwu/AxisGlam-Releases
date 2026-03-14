// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "potrace_curve_fit.h"

#include <cmath>
#include <algorithm>
#include <vector>
#include <numeric>

namespace laserapp {
namespace {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kEpsilon = 1e-12;

static inline double dist(const QPointF &a, const QPointF &b) {
	const double dx = a.x() - b.x();
	const double dy = a.y() - b.y();
	return std::sqrt(dx * dx + dy * dy);
}

static inline double dot(const QPointF &a, const QPointF &b) {
	return a.x() * b.x() + a.y() * b.y();
}

static inline double cross(const QPointF &a, const QPointF &b) {
	return a.x() * b.y() - a.y() * b.x();
}

static inline QPointF normalize(const QPointF &v) {
	const double len = std::sqrt(v.x() * v.x() + v.y() * v.y());
	if (len < kEpsilon) return QPointF(0.0, 0.0);
	return QPointF(v.x() / len, v.y() / len);
}

/// Evaluate cubic Bezier at parameter t.
static QPointF cubicBezier(const QPointF &p0, const QPointF &c1,
                           const QPointF &c2, const QPointF &p3, double t) {
	const double u = 1.0 - t;
	const double uu = u * u;
	const double tt = t * t;
	return QPointF(
		uu * u * p0.x() + 3.0 * uu * t * c1.x() +
		3.0 * u * tt * c2.x() + tt * t * p3.x(),
		uu * u * p0.y() + 3.0 * uu * t * c1.y() +
		3.0 * u * tt * c2.y() + tt * t * p3.y());
}

/// Maximum squared distance from any data point to the fitted Bezier curve.
static double maxErrorSq(const QVector<QPointF> &pts,
                         const QVector<double> &params,
                         const QPointF &p0, const QPointF &c1,
                         const QPointF &c2, const QPointF &p3,
                         int &worstIndex) {
	double maxD2 = 0.0;
	worstIndex = 0;
	for (int i = 0; i < pts.size(); ++i) {
		const QPointF q = cubicBezier(p0, c1, c2, p3, params[i]);
		const double dx = pts[i].x() - q.x();
		const double dy = pts[i].y() - q.y();
		const double d2 = dx * dx + dy * dy;
		if (d2 > maxD2) {
			maxD2 = d2;
			worstIndex = i;
		}
	}
	return maxD2;
}

// ---------------------------------------------------------------------------
// Phase 0: Polygon smoothing — eliminate marching-squares staircase noise
// ---------------------------------------------------------------------------

/// Smooth a closed polygon using Gaussian-weighted moving average.
/// Marching-squares produces vertices at pixel-edge midpoints with 90-degree
/// staircase turns.  This smoothing averages out that systematic noise while
/// preserving the overall shape and genuine corners.
///
/// The window size adapts to polygon density: denser polygons (more vertices
/// per unit length) get larger windows to see through more staircase steps.
static QVector<QPointF> smoothPolygon(const QVector<QPointF> &pts, int iterations) {
	const int n = pts.size();
	if (n < 5) return pts;

	// Estimate average edge length to gauge polygon density.
	double totalLen = 0.0;
	for (int i = 0; i < n; ++i) {
		totalLen += dist(pts[i], pts[(i + 1) % n]);
	}
	const double avgEdge = totalLen / n;

	// For marching-squares at pixel resolution, avgEdge ~ 0.5–1.0.
	// We want a smoothing radius just large enough to eliminate the
	// ~0.5 pixel staircase noise, but small enough to preserve fine
	// details like dots and small features (5–10 px wide).
	const double targetRadius = 1.0; // pixels of smoothing radius
	int W = static_cast<int>(std::round(targetRadius / std::max(avgEdge, 0.1)));
	W = std::max(1, std::min(W, n / 6)); // At least 1, at most n/6

	// Build Gaussian kernel.
	const double sigma = W / 2.0;
	const double twoSigmaSq = 2.0 * sigma * sigma;
	QVector<double> kernel(2 * W + 1);
	double kSum = 0.0;
	for (int d = -W; d <= W; ++d) {
		kernel[d + W] = std::exp(-(d * d) / twoSigmaSq);
		kSum += kernel[d + W];
	}
	for (int i = 0; i < kernel.size(); ++i) kernel[i] /= kSum;

	QVector<QPointF> current = pts;

	for (int iter = 0; iter < iterations; ++iter) {
		QVector<QPointF> smoothed(n);
		for (int i = 0; i < n; ++i) {
			double sx = 0.0, sy = 0.0;
			for (int d = -W; d <= W; ++d) {
				const int j = ((i + d) % n + n) % n;
				sx += current[j].x() * kernel[d + W];
				sy += current[j].y() * kernel[d + W];
			}
			smoothed[i] = QPointF(sx, sy);
		}
		current = smoothed;
	}

	return current;
}

// ---------------------------------------------------------------------------
// Phase 1: Corner detection (windowed curvature method)
// ---------------------------------------------------------------------------

/// Compute alpha using windowed curvature — looks at direction change
/// over W vertices ahead/behind instead of just 3 consecutive points.
/// This correctly handles marching-squares staircase patterns where
/// individual 90° steps are noise, not real corners.
///
/// Alpha measures how close the angle is to 180 degrees (straight).
///   alpha ~ 0   => very sharp corner
///   alpha ~ 4/3 => perfectly straight
static double computeWindowedAlpha(const QVector<QPointF> &pts, int i, int windowSize) {
	const int n = pts.size();
	if (n < 3) return 0.0;

	// Adaptive window: use at least 2, cap at n/6
	const int W = std::max(2, std::min(windowSize, n / 6));

	// Direction vector looking W steps back and W steps forward
	const QPointF &pBack = pts[((i - W) % n + n) % n];
	const QPointF &pHere = pts[i];
	const QPointF &pFwd  = pts[(i + W) % n];

	const QPointF v1(pHere.x() - pBack.x(), pHere.y() - pBack.y());
	const QPointF v2(pFwd.x() - pHere.x(), pFwd.y() - pHere.y());

	const double len1 = std::sqrt(v1.x() * v1.x() + v1.y() * v1.y());
	const double len2 = std::sqrt(v2.x() * v2.x() + v2.y() * v2.y());

	if (len1 < kEpsilon || len2 < kEpsilon) {
		return 10.0; // Degenerate — treat as smooth.
	}

	const double cr = cross(v1, v2);
	const double dt = dot(v1, v2);
	const double angle = std::atan2(std::abs(cr), dt);

	if (angle < kEpsilon) {
		return 4.0 / 3.0; // Perfectly straight.
	}

	return (kPi - angle) / kPi * (4.0 / 3.0);
}

/// Classify each vertex as corner (true) or smooth (false).
/// Uses windowed curvature to see through marching-squares staircase noise.
static std::vector<bool> classifyCorners(const QVector<QPointF> &pts,
                                          double alphaMax) {
	const int n = pts.size();
	std::vector<bool> isCorner(n, false);

	if (alphaMax <= 0.0) {
		// All corners.
		std::fill(isCorner.begin(), isCorner.end(), true);
		return isCorner;
	}

	// Adaptive window size: larger polygons need larger windows
	// to see through staircase noise from marching squares.
	const int windowSize = std::max(2, std::min(n / 8, 30));

	// Compute raw alpha for each vertex.
	std::vector<double> alphas(n);
	for (int i = 0; i < n; ++i) {
		alphas[i] = computeWindowedAlpha(pts, i, windowSize);
		isCorner[i] = (alphas[i] < alphaMax);
	}

	// Corner cluster suppression: within a window of nearby corners,
	// keep only the sharpest one (lowest alpha). This prevents
	// redundant corners from staircase patterns.
	const int suppressRadius = std::max(1, windowSize / 2);
	std::vector<bool> refined(n, false);
	for (int i = 0; i < n; ++i) {
		if (!isCorner[i]) continue;
		// Check if this is the sharpest corner in its local neighborhood.
		bool isSharpest = true;
		for (int d = -suppressRadius; d <= suppressRadius; ++d) {
			if (d == 0) continue;
			const int j = ((i + d) % n + n) % n;
			if (isCorner[j] && alphas[j] < alphas[i]) {
				isSharpest = false;
				break;
			}
		}
		if (isSharpest) {
			refined[i] = true;
		}
	}

	return refined;
}

// ---------------------------------------------------------------------------
// Phase 2: Cubic Bezier curve fitting
// ---------------------------------------------------------------------------

/// Assign parameter values to data points using chord-length parameterization.
static QVector<double> chordLengthParameterize(const QVector<QPointF> &pts) {
	const int n = pts.size();
	QVector<double> params(n, 0.0);
	if (n <= 1) return params;

	for (int i = 1; i < n; ++i) {
		params[i] = params[i - 1] + dist(pts[i], pts[i - 1]);
	}
	const double total = params.last();
	if (total > kEpsilon) {
		for (int i = 1; i < n; ++i) {
			params[i] /= total;
		}
	}
	params.last() = 1.0; // Ensure exact endpoint.
	return params;
}

/// Fit a single cubic Bezier to data points with prescribed tangent directions
/// at the endpoints.  Based on the Schneider algorithm (Graphics Gems I).
///
/// pts       - data points (first and last are the endpoints of the Bezier)
/// params    - parameter values in [0,1] for each data point
/// tanStart  - unit tangent direction at the start point
/// tanEnd    - unit tangent direction at the end point
///
/// Returns the two control points (c1, c2).
static void fitCubicBezier(const QVector<QPointF> &pts,
                           const QVector<double> &params,
                           const QPointF &tanStart,
                           const QPointF &tanEnd,
                           QPointF &c1Out, QPointF &c2Out) {
	const int n = pts.size();
	const QPointF &p0 = pts.first();
	const QPointF &p3 = pts.last();

	if (n <= 2) {
		// Only endpoints — distribute control points at 1/3 and 2/3.
		const double d = dist(p0, p3) / 3.0;
		c1Out = QPointF(p0.x() + tanStart.x() * d, p0.y() + tanStart.y() * d);
		c2Out = QPointF(p3.x() + tanEnd.x() * d, p3.y() + tanEnd.y() * d);
		return;
	}

	// Build the C and X matrices for least-squares fitting.
	// See "An Algorithm for Automatically Fitting Digitized Curves"
	// by Philip J. Schneider, Graphics Gems I.
	double c11 = 0.0, c12 = 0.0, c22 = 0.0;
	double x1 = 0.0, x2 = 0.0;

	for (int i = 0; i < n; ++i) {
		const double t = params[i];
		const double u = 1.0 - t;
		const double b1 = 3.0 * u * u * t;       // Bernstein basis B_1,3
		const double b2 = 3.0 * u * t * t;       // Bernstein basis B_2,3
		const double b0 = u * u * u;
		const double b3 = t * t * t;

		const QPointF a1(tanStart.x() * b1, tanStart.y() * b1);
		const QPointF a2(tanEnd.x() * b2, tanEnd.y() * b2);

		c11 += dot(a1, a1);
		c12 += dot(a1, a2);
		c22 += dot(a2, a2);

		// tmp = data point minus the base Bezier (with c1=p0, c2=p3).
		const QPointF tmp(
			pts[i].x() - (p0.x() * b0 + p0.x() * b1 + p3.x() * b2 + p3.x() * b3),
			pts[i].y() - (p0.y() * b0 + p0.y() * b1 + p3.y() * b2 + p3.y() * b3));

		x1 += dot(a1, tmp);
		x2 += dot(a2, tmp);
	}

	// Solve the 2x2 system  [c11 c12; c12 c22] * [alpha1; alpha2] = [x1; x2]
	const double det = c11 * c22 - c12 * c12;
	double alpha1, alpha2;
	if (std::abs(det) < kEpsilon) {
		// Fallback: distribute evenly.
		const double d = dist(p0, p3) / 3.0;
		alpha1 = d;
		alpha2 = d;
	} else {
		alpha1 = (c22 * x1 - c12 * x2) / det;
		alpha2 = (c11 * x2 - c12 * x1) / det;
	}

	// Clamp alphas to prevent wild overshoot from ill-conditioned data.
	// Alpha values represent the distance from the endpoint to the control
	// point along the tangent.  They should never exceed the total arc length
	// of the data, and for well-behaved curves, they should be at most about
	// segLen.  Clamp to segLen to keep control points sane.
	const double segLen = dist(p0, p3);
	double totalArc = 0.0;
	for (int i = 1; i < n; ++i) totalArc += dist(pts[i - 1], pts[i]);
	const double maxAlpha = std::max(segLen, totalArc * 0.5);
	const double eps2 = kEpsilon * segLen;

	if (std::isnan(alpha1) || std::isinf(alpha1)) alpha1 = segLen / 3.0;
	if (std::isnan(alpha2) || std::isinf(alpha2)) alpha2 = segLen / 3.0;
	if (alpha1 > maxAlpha) alpha1 = maxAlpha;
	if (alpha2 > maxAlpha) alpha2 = maxAlpha;
	if (alpha1 < eps2 || alpha2 < eps2) {
		const double d = segLen / 3.0;
		alpha1 = d;
		alpha2 = d;
	}

	c1Out = QPointF(p0.x() + tanStart.x() * alpha1, p0.y() + tanStart.y() * alpha1);
	c2Out = QPointF(p3.x() + tanEnd.x() * alpha2, p3.y() + tanEnd.y() * alpha2);
}

/// Recursively fit cubic Bezier curves to a sequence of data points.
/// Splits at the worst-fitting point if error exceeds tolerance.
static void fitCubicRecursive(const QVector<QPointF> &pts,
                              const QPointF &tanStart,
                              const QPointF &tanEnd,
                              double toleranceSq,
                              int maxDepth,
                              QPainterPath &out) {
	const int n = pts.size();

	if (n <= 2) {
		// Just a line.
		out.lineTo(pts.last());
		return;
	}

	if (maxDepth <= 0) {
		// Maximum recursion — emit a line.
		out.lineTo(pts.last());
		return;
	}

	// Parameterize.
	QVector<double> params = chordLengthParameterize(pts);

	// Fit.
	QPointF c1, c2;
	fitCubicBezier(pts, params, tanStart, tanEnd, c1, c2);

	// Check error.
	int worstIdx = 0;
	const double errSq = maxErrorSq(pts, params, pts.first(), c1, c2, pts.last(), worstIdx);

	if (errSq <= toleranceSq) {
		// Good enough — emit the Bezier.
		out.cubicTo(c1, c2, pts.last());
		return;
	}

	// Newton-Raphson reparameterization: try once to improve params.
	// (simplified: just split at the worst point)
	if (worstIdx <= 0) worstIdx = 1;
	if (worstIdx >= n - 1) worstIdx = n - 2;

	// Compute tangent at split point (forward direction).
	QPointF tanMid = normalize(QPointF(
		pts[worstIdx + 1].x() - pts[worstIdx - 1].x(),
		pts[worstIdx + 1].y() - pts[worstIdx - 1].y()));
	if (dot(tanMid, tanMid) < kEpsilon) {
		tanMid = tanStart; // Fallback.
	}

	// Split and recurse.
	// Per Schneider convention: tanStart points forward, tanEnd points backward.
	// tanMid points forward, so negate it when used as tanEnd for the left half.
	QVector<QPointF> left = pts.mid(0, worstIdx + 1);
	QVector<QPointF> right = pts.mid(worstIdx);
	const QPointF negTanMid(-tanMid.x(), -tanMid.y());

	fitCubicRecursive(left, tanStart, negTanMid, toleranceSq, maxDepth - 1, out);
	fitCubicRecursive(right, tanMid, tanEnd, toleranceSq, maxDepth - 1, out);
}

// ---------------------------------------------------------------------------
// Phase 3: Curve optimization — merge adjacent Bezier segments
// ---------------------------------------------------------------------------

/// A single cubic Bezier segment.
struct CubicSeg {
	QPointF p0, c1, c2, p3;
};

/// Compute the maximum squared distance from any of the given points to
/// a candidate Bezier segment (for optimization merging).
static double segMaxErrorSq(const QVector<QPointF> &pts,
                            const CubicSeg &seg) {
	if (pts.isEmpty()) return 0.0;
	double maxD2 = 0.0;
	const int n = pts.size();
	for (int i = 0; i < n; ++i) {
		const double t = (n <= 1) ? 0.5 : double(i) / double(n - 1);
		const QPointF q = cubicBezier(seg.p0, seg.c1, seg.c2, seg.p3, t);
		const double dx = pts[i].x() - q.x();
		const double dy = pts[i].y() - q.y();
		maxD2 = std::max(maxD2, dx * dx + dy * dy);
	}
	return maxD2;
}

/// Try to merge adjacent Bezier segments when the error stays below tolerance.
static QVector<CubicSeg> optimizeSegments(const QVector<CubicSeg> &segs,
                                           const QVector<QVector<QPointF>> &segPoints,
                                           double optToleranceSq) {
	if (segs.size() <= 1) return segs;

	QVector<CubicSeg> result;
	result.reserve(segs.size());

	int i = 0;
	while (i < segs.size()) {
		CubicSeg merged = segs[i];
		QVector<QPointF> mergedPts = segPoints[i];
		int j = i + 1;

		while (j < segs.size()) {
			// Try to merge segs[i..j] into a single Bezier.
			QVector<QPointF> combinedPts = mergedPts;
			combinedPts.append(segPoints[j]);

			CubicSeg candidate;
			candidate.p0 = merged.p0;
			candidate.p3 = segs[j].p3;

			// Re-fit a Bezier to the combined points.
			QVector<double> params = chordLengthParameterize(combinedPts);
			QPointF tanStart = normalize(QPointF(
				merged.c1.x() - merged.p0.x(),
				merged.c1.y() - merged.p0.y()));
			QPointF tanEnd = normalize(QPointF(
				segs[j].p3.x() - segs[j].c2.x(),
				segs[j].p3.y() - segs[j].c2.y()));

			if (dot(tanStart, tanStart) < kEpsilon) {
				tanStart = normalize(QPointF(
					candidate.p3.x() - candidate.p0.x(),
					candidate.p3.y() - candidate.p0.y()));
			}
			if (dot(tanEnd, tanEnd) < kEpsilon) {
				tanEnd = tanStart;
			}

			fitCubicBezier(combinedPts, params, tanStart, tanEnd,
			               candidate.c1, candidate.c2);

			const double errSq = segMaxErrorSq(combinedPts, candidate);
			if (errSq <= optToleranceSq) {
				merged = candidate;
				mergedPts = combinedPts;
				++j;
			} else {
				break;
			}
		}

		result.push_back(merged);
		i = j;
	}

	return result;
}

// ---------------------------------------------------------------------------
// Build smooth path from classified polygon
// ---------------------------------------------------------------------------

/// Convert a closed polygon with corner classification into a QPainterPath
/// with cubic Bezier curves for smooth segments and lines for corners.
static QPainterPath buildSmoothPath(const QVector<QPointF> &pts,
                                     const std::vector<bool> &isCorner,
                                     const CurveFitOptions &opts) {
	const int n = pts.size();
	QPainterPath path;

	if (n < 3) {
		if (n >= 1) {
			path.moveTo(pts[0]);
			for (int i = 1; i < n; ++i) path.lineTo(pts[i]);
			if (n > 1) path.closeSubpath();
		}
		return path;
	}

	// Tolerance for Bezier fitting.
	// Use a distance proportional to the polygon's bounding size.
	QRectF bb;
	for (const QPointF &p : pts) {
		if (bb.isNull()) bb = QRectF(p, QSizeF(0, 0));
		else {
			if (p.x() < bb.left()) bb.setLeft(p.x());
			if (p.x() > bb.right()) bb.setRight(p.x());
			if (p.y() < bb.top()) bb.setTop(p.y());
			if (p.y() > bb.bottom()) bb.setBottom(p.y());
		}
	}
	const double diagLen = std::sqrt(bb.width() * bb.width() + bb.height() * bb.height());
	// Base tolerance: 0.8% of diagonal, minimum 0.1 pixel.
	// The polygon is pre-smoothed so we can use a tighter tolerance
	// to preserve detail in small features.
	const double baseTol = std::max(0.1, diagLen * 0.008);
	const double toleranceSq = baseTol * baseTol;
	const double optToleranceSq = (baseTol * opts.optTolerance) * (baseTol * opts.optTolerance);

	// Collect segments: runs of smooth vertices between corners.
	// For a closed polygon, we need to handle wrap-around.
	struct Run {
		int startIdx;      // Index of the corner/start vertex
		int endIdx;        // Index of the next corner/end vertex
		QVector<QPointF> points; // All points in this run (inclusive of endpoints)
	};

	// Find the first corner (or 0 if no corners).
	int firstCorner = -1;
	for (int i = 0; i < n; ++i) {
		if (isCorner[i]) {
			firstCorner = i;
			break;
		}
	}

	if (firstCorner < 0) {
		// No corners at all — fit smooth closed Bezier curves.
		// Split into ~4 segments anchored at quarter points and use
		// recursive fitting for each segment for better approximation.
		const int quarterN = std::max(1, n / 4);
		path.moveTo(pts[0]);

		for (int seg = 0; seg < 4; ++seg) {
			const int startI = seg * quarterN;
			int endI = (seg == 3) ? n : (seg + 1) * quarterN;
			if (endI > n) endI = n;

			QVector<QPointF> run;
			for (int i = startI; i <= endI && i < n; ++i) {
				run.push_back(pts[i]);
			}
			if (seg == 3) {
				run.push_back(pts[0]); // Close.
			}

			if (run.size() < 2) continue;

			const QPointF tanStart = normalize(QPointF(
				run[1].x() - run[0].x(), run[1].y() - run[0].y()));
			// End tangent must point BACKWARD (into the curve), per Schneider convention.
			const QPointF tanEnd = normalize(QPointF(
				run[run.size() - 2].x() - run.last().x(),
				run[run.size() - 2].y() - run.last().y()));

			// Use recursive fitting for better approximation of long runs.
			QPainterPath runPath;
			runPath.moveTo(run.first());
			fitCubicRecursive(run, tanStart, tanEnd, toleranceSq, 8, runPath);

			// Extract segments from the sub-path.
			for (int ei = 0; ei < runPath.elementCount(); ++ei) {
				const QPainterPath::Element &e = runPath.elementAt(ei);
				if (e.type == QPainterPath::MoveToElement) {
					// Skip — we're already at the right position.
				} else if (e.type == QPainterPath::LineToElement) {
					path.lineTo(e.x, e.y);
				} else if (e.type == QPainterPath::CurveToElement) {
					if (ei + 2 < runPath.elementCount()) {
						const auto &cd1 = runPath.elementAt(ei + 1);
						const auto &cd2 = runPath.elementAt(ei + 2);
						path.cubicTo(e.x, e.y, cd1.x, cd1.y, cd2.x, cd2.y);
					}
				}
			}
		}

		path.closeSubpath();
		return path;
	}

	// General case: at least one corner exists.
	path.moveTo(pts[firstCorner]);

	// Walk from firstCorner around the polygon.
	int current = firstCorner;
	int guard = 0;

	do {
		// Collect the run of smooth vertices after 'current' until the next corner.
		QVector<QPointF> run;
		run.push_back(pts[current]);

		int next = (current + 1) % n;
		while (!isCorner[next] && next != firstCorner && guard++ < n + 10) {
			run.push_back(pts[next]);
			next = (next + 1) % n;
		}
		run.push_back(pts[next]);

		if (run.size() <= 2) {
			// Just a line to the next corner.
			path.lineTo(pts[next]);
		} else {
			// Fit cubic Bezier(s) to this smooth run.
			const QPointF tanStart = normalize(QPointF(
				run[1].x() - run[0].x(), run[1].y() - run[0].y()));
			// End tangent must point BACKWARD (into the curve), per Schneider convention.
			const QPointF tanEnd = normalize(QPointF(
				run[run.size() - 2].x() - run.last().x(),
				run[run.size() - 2].y() - run.last().y()));

			// Use recursive fitting for long runs.
			QPainterPath runPath;
			runPath.moveTo(run.first());
			fitCubicRecursive(run, tanStart, tanEnd, toleranceSq, 8, runPath);

			// Extract segments from the sub-path for optimization.
			// (For now, just add the run path elements directly.)
			for (int ei = 0; ei < runPath.elementCount(); ++ei) {
				const QPainterPath::Element &e = runPath.elementAt(ei);
				if (e.type == QPainterPath::MoveToElement) {
					// Skip — we're already at the right position.
				} else if (e.type == QPainterPath::LineToElement) {
					path.lineTo(e.x, e.y);
				} else if (e.type == QPainterPath::CurveToElement) {
					// cubicTo requires 3 elements: CurveTo, CurveToData, CurveToData
					if (ei + 2 < runPath.elementCount()) {
						const auto &cd1 = runPath.elementAt(ei + 1);
						const auto &cd2 = runPath.elementAt(ei + 2);
						path.cubicTo(e.x, e.y, cd1.x, cd1.y, cd2.x, cd2.y);
					}
				}
				// CurveToDataElement is consumed by the CurveToElement handler above.
			}
		}

		current = next;
	} while (current != firstCorner && guard++ < n * 2 + 10);

	path.closeSubpath();
	return path;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

QPainterPath fitCurvesToPolygon(const QPolygonF &polygon,
                                const CurveFitOptions &opts) {
	// Remove the closing duplicate if present.
	QVector<QPointF> pts;
	pts.reserve(polygon.size());
	for (int i = 0; i < polygon.size(); ++i) {
		pts.push_back(polygon[i]);
	}

	// Remove closing duplicate.
	while (pts.size() > 1 && pts.first() == pts.last()) {
		pts.removeLast();
	}

	const int n = pts.size();
	if (n < 3) {
		QPainterPath path;
		if (!polygon.isEmpty()) {
			path.moveTo(polygon.first());
			for (int i = 1; i < polygon.size(); ++i) {
				path.lineTo(polygon[i]);
			}
			if (polygon.size() > 2) path.closeSubpath();
		}
		return path;
	}

	// Phase 0: smooth the polygon to eliminate marching-squares staircase
	// noise.  1 iteration of Gaussian smoothing removes the systematic
	// pixel-edge bias while preserving detail in small features.
	QVector<QPointF> smooth = smoothPolygon(pts, 1);

	// Phase 1: classify corners on the smoothed data.
	std::vector<bool> isCorner = classifyCorners(smooth, opts.alphaMax);

	// Phase 2 + 3: build smooth path from the smoothed polygon.
	return buildSmoothPath(smooth, isCorner, opts);
}

QVector<QPainterPath> fitCurvesToPolygons(const QVector<QPolygonF> &polygons,
                                          const CurveFitOptions &opts) {
	QVector<QPainterPath> result;
	result.reserve(polygons.size());
	for (const QPolygonF &poly : polygons) {
		result.push_back(fitCurvesToPolygon(poly, opts));
	}
	return result;
}

} // namespace laserapp
