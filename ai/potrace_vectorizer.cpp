// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "potrace_vectorizer.h"

#include <cmath>
#include <unordered_map>
#include <algorithm>
#include <numeric>

namespace laserapp::ai {

static constexpr double kPi = 3.14159265358979323846;

// ============================================================
// Marching squares lookup table
// ============================================================

// Cell corners: TL=bit3, TR=bit2, BR=bit1, BL=bit0
// Edges: 0=top, 1=right, 2=bottom, 3=left
static constexpr int8_t kSegTable[16][4] = {
	{-1, -1, -1, -1}, //  0: 0000
	{ 3,  2, -1, -1}, //  1: 0001
	{ 2,  1, -1, -1}, //  2: 0010
	{ 3,  1, -1, -1}, //  3: 0011
	{ 0,  1, -1, -1}, //  4: 0100
	{ 0,  3,  1,  2}, //  5: 0101 saddle
	{ 0,  2, -1, -1}, //  6: 0110
	{ 0,  3, -1, -1}, //  7: 0111
	{ 0,  3, -1, -1}, //  8: 1000
	{ 0,  2, -1, -1}, //  9: 1001
	{ 0,  1,  3,  2}, // 10: 1010 saddle
	{ 0,  1, -1, -1}, // 11: 1011
	{ 1,  3, -1, -1}, // 12: 1100
	{ 1,  2, -1, -1}, // 13: 1101
	{ 2,  3, -1, -1}, // 14: 1110
	{-1, -1, -1, -1}, // 15: 1111
};

// ============================================================
// Segment structures for contour linking
// ============================================================

// Point key: quantized to 1/256 pixel for sub-pixel hashing
static inline int64_t subpixelKey(double x, double y) {
	auto ix = static_cast<int32_t>(std::round(x * 256.0));
	auto iy = static_cast<int32_t>(std::round(y * 256.0));
	return (static_cast<int64_t>(iy) << 32) | static_cast<uint32_t>(ix);
}

struct MarchSeg {
	int64_t k1, k2;
	double x1, y1, x2, y2;
	bool visited = false;
};

// ============================================================
// Zhang-Suen morphological thinning
// ============================================================

QImage PotraceVectorizer::thinEdges(const QImage &edges, int threshold) {
	QImage bin = edges.convertToFormat(QImage::Format_Grayscale8);
	if (bin.isNull()) return edges;
	const int w = bin.width(), h = bin.height();
	if (w < 3 || h < 3) return bin;

	// Binarize
	std::vector<uchar> img(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = bin.constScanLine(y);
		for (int x = 0; x < w; ++x)
			img[y * w + x] = (row[x] > threshold) ? 1 : 0;
	}

	auto at = [&](int x, int y) -> uchar { return img[y * w + x]; };

	bool changed = true;
	while (changed) {
		changed = false;
		// Sub-iteration 1
		std::vector<int> toRemove;
		for (int y = 1; y < h - 1; ++y) {
			for (int x = 1; x < w - 1; ++x) {
				if (!at(x, y)) continue;
				const int p2 = at(x, y-1), p3 = at(x+1, y-1), p4 = at(x+1, y);
				const int p5 = at(x+1, y+1), p6 = at(x, y+1), p7 = at(x-1, y+1);
				const int p8 = at(x-1, y), p9 = at(x-1, y-1);
				const int B = p2+p3+p4+p5+p6+p7+p8+p9;
				if (B < 2 || B > 6) continue;
				int A = 0;
				if (!p2 && p3) A++; if (!p3 && p4) A++; if (!p4 && p5) A++;
				if (!p5 && p6) A++; if (!p6 && p7) A++; if (!p7 && p8) A++;
				if (!p8 && p9) A++; if (!p9 && p2) A++;
				if (A != 1) continue;
				if (p2 && p4 && p6) continue;
				if (p4 && p6 && p8) continue;
				toRemove.push_back(y * w + x);
			}
		}
		for (int idx : toRemove) { img[idx] = 0; changed = true; }

		// Sub-iteration 2
		toRemove.clear();
		for (int y = 1; y < h - 1; ++y) {
			for (int x = 1; x < w - 1; ++x) {
				if (!at(x, y)) continue;
				const int p2 = at(x, y-1), p3 = at(x+1, y-1), p4 = at(x+1, y);
				const int p5 = at(x+1, y+1), p6 = at(x, y+1), p7 = at(x-1, y+1);
				const int p8 = at(x-1, y), p9 = at(x-1, y-1);
				const int B = p2+p3+p4+p5+p6+p7+p8+p9;
				if (B < 2 || B > 6) continue;
				int A = 0;
				if (!p2 && p3) A++; if (!p3 && p4) A++; if (!p4 && p5) A++;
				if (!p5 && p6) A++; if (!p6 && p7) A++; if (!p7 && p8) A++;
				if (!p8 && p9) A++; if (!p9 && p2) A++;
				if (A != 1) continue;
				if (p2 && p4 && p8) continue;
				if (p2 && p6 && p8) continue;
				toRemove.push_back(y * w + x);
			}
		}
		for (int idx : toRemove) { img[idx] = 0; changed = true; }
	}

	QImage result(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		uchar *row = result.scanLine(y);
		for (int x = 0; x < w; ++x)
			row[x] = img[y * w + x] ? 255 : 0;
	}
	return result;
}

// ============================================================
// Sub-pixel marching squares (grayscale interpolation)
// ============================================================

static inline double lerp01(double va, double vb, double thr) {
	const double d = vb - va;
	if (std::abs(d) < 0.5) return 0.5;
	return std::clamp((thr - va) / d, 0.0, 1.0);
}

std::vector<PotraceVectorizer::Contour> PotraceVectorizer::extractContoursSubpixel(
	const std::vector<uchar> &gray, int w, int h, int threshold, bool invert)
{
	if (w < 2 || h < 2) return {};

	const double thr = static_cast<double>(threshold);
	auto val = [&](int x, int y) -> double {
		double v = static_cast<double>(gray[y * w + x]);
		return invert ? (255.0 - v) : v;
	};
	auto above = [&](double v) { return v >= thr; };

	std::vector<MarchSeg> segs;
	constexpr int64_t kMaxSegs = 2000000;
	segs.reserve(static_cast<size_t>(std::min<int64_t>(static_cast<int64_t>(w) * h / 4, kMaxSegs)));

	bool limitHit = false;
	for (int cy = 0; cy < h - 1 && !limitHit; ++cy) {
		for (int cx = 0; cx < w - 1 && !limitHit; ++cx) {
			const double vTL = val(cx, cy);
			const double vTR = val(cx + 1, cy);
			const double vBR = val(cx + 1, cy + 1);
			const double vBL = val(cx, cy + 1);

			const int ci = (above(vTL) ? 8 : 0) | (above(vTR) ? 4 : 0)
			             | (above(vBR) ? 2 : 0) | (above(vBL) ? 1 : 0);
			if (ci == 0 || ci == 15) continue;

			// Sub-pixel edge positions via linear interpolation
			// Edge 0: top    (cx,cy)   -> (cx+1,cy)
			// Edge 1: right  (cx+1,cy) -> (cx+1,cy+1)
			// Edge 2: bottom (cx,cy+1) -> (cx+1,cy+1)
			// Edge 3: left   (cx,cy)   -> (cx,cy+1)
			double ex[4], ey[4];
			{ double t = lerp01(vTL, vTR, thr); ex[0] = cx + t;     ey[0] = cy; }
			{ double t = lerp01(vTR, vBR, thr); ex[1] = cx + 1;     ey[1] = cy + t; }
			{ double t = lerp01(vBL, vBR, thr); ex[2] = cx + t;     ey[2] = cy + 1; }
			{ double t = lerp01(vTL, vBL, thr); ex[3] = cx;         ey[3] = cy + t; }

			const int8_t *e = kSegTable[ci];
			for (int s = 0; s < 4; s += 2) {
				if (e[s] < 0) break;
				const int e1 = e[s], e2 = e[s + 1];
				segs.push_back({subpixelKey(ex[e1], ey[e1]), subpixelKey(ex[e2], ey[e2]),
				                ex[e1], ey[e1], ex[e2], ey[e2], false});
			}
			if (static_cast<int64_t>(segs.size()) >= kMaxSegs) limitHit = true;
		}
	}
	if (segs.empty()) return {};

	// Build adjacency graph and link contours
	std::unordered_multimap<int64_t, int> adj;
	adj.reserve(segs.size() * 2);
	for (int i = 0; i < static_cast<int>(segs.size()); ++i) {
		adj.emplace(segs[i].k1, i);
		adj.emplace(segs[i].k2, i);
	}

	std::vector<Contour> contours;
	constexpr int kMaxContours = 4000;
	constexpr int kMaxTotalPts = 500000;
	int totalPts = 0;

	for (int si = 0; si < static_cast<int>(segs.size()); ++si) {
		if (segs[si].visited) continue;
		if (static_cast<int>(contours.size()) >= kMaxContours || totalPts >= kMaxTotalPts) break;

		Contour c;
		segs[si].visited = true;
		c.points.push_back(QPointF(segs[si].x1, segs[si].y1));
		c.points.push_back(QPointF(segs[si].x2, segs[si].y2));
		int64_t frontKey = segs[si].k2;
		const int64_t startKey = segs[si].k1;

		for (int steps = 0; steps < kMaxTotalPts; ++steps) {
			if (frontKey == startKey) break;
			int nextIdx = -1;
			auto range = adj.equal_range(frontKey);
			for (auto it = range.first; it != range.second; ++it) {
				if (!segs[it->second].visited) { nextIdx = it->second; break; }
			}
			if (nextIdx < 0) break;
			segs[nextIdx].visited = true;
			if (segs[nextIdx].k1 == frontKey) {
				frontKey = segs[nextIdx].k2;
				c.points.push_back(QPointF(segs[nextIdx].x2, segs[nextIdx].y2));
			} else {
				frontKey = segs[nextIdx].k1;
				c.points.push_back(QPointF(segs[nextIdx].x1, segs[nextIdx].y1));
			}
		}

		if (c.points.size() >= 3) {
			if (frontKey == startKey && c.points.size() > 3) {
				const auto &f = c.points.front();
				const auto &l = c.points.back();
				if (std::abs(f.x() - l.x()) < 0.01 && std::abs(f.y() - l.y()) < 0.01)
					c.points.pop_back();
			}
			c.area = contourArea(c.points);
			totalPts += static_cast<int>(c.points.size());
			contours.push_back(std::move(c));
		}
	}
	return contours;
}

// ============================================================
// Binary marching squares (for masks without grayscale data)
// ============================================================

std::vector<PotraceVectorizer::Contour> PotraceVectorizer::extractContoursBinary(
	const std::vector<bool> &mask, int w, int h)
{
	if (w < 2 || h < 2) return {};

	// Uses half-integer grid (same as old code) since no grayscale to interpolate
	struct EdgeOff { int dx, dy; };
	static constexpr EdgeOff kEdge[4] = {{1, 0}, {2, 1}, {1, 2}, {0, 1}};

	std::vector<MarchSeg> segs;
	constexpr int64_t kMaxSegs = 2000000;
	segs.reserve(static_cast<size_t>(std::min<int64_t>(static_cast<int64_t>(w) * h / 4, kMaxSegs)));

	bool limitHit = false;
	for (int cy = 0; cy < h - 1 && !limitHit; ++cy) {
		for (int cx = 0; cx < w - 1 && !limitHit; ++cx) {
			const int ci = (mask[cy * w + cx] ? 8 : 0)
			             | (mask[cy * w + cx + 1] ? 4 : 0)
			             | (mask[(cy + 1) * w + cx + 1] ? 2 : 0)
			             | (mask[(cy + 1) * w + cx] ? 1 : 0);
			if (ci == 0 || ci == 15) continue;

			const int8_t *e = kSegTable[ci];
			for (int s = 0; s < 4; s += 2) {
				if (e[s] < 0) break;
				const double x1 = (cx * 2 + kEdge[e[s]].dx) * 0.5;
				const double y1 = (cy * 2 + kEdge[e[s]].dy) * 0.5;
				const double x2 = (cx * 2 + kEdge[e[s + 1]].dx) * 0.5;
				const double y2 = (cy * 2 + kEdge[e[s + 1]].dy) * 0.5;
				segs.push_back({subpixelKey(x1, y1), subpixelKey(x2, y2),
				                x1, y1, x2, y2, false});
			}
			if (static_cast<int64_t>(segs.size()) >= kMaxSegs) limitHit = true;
		}
	}
	if (segs.empty()) return {};

	std::unordered_multimap<int64_t, int> adj;
	adj.reserve(segs.size() * 2);
	for (int i = 0; i < static_cast<int>(segs.size()); ++i) {
		adj.emplace(segs[i].k1, i);
		adj.emplace(segs[i].k2, i);
	}

	std::vector<Contour> contours;
	constexpr int kMaxContours = 4000;
	constexpr int kMaxTotalPts = 500000;
	int totalPts = 0;

	for (int si = 0; si < static_cast<int>(segs.size()); ++si) {
		if (segs[si].visited) continue;
		if (static_cast<int>(contours.size()) >= kMaxContours || totalPts >= kMaxTotalPts) break;

		Contour c;
		segs[si].visited = true;
		c.points.push_back(QPointF(segs[si].x1, segs[si].y1));
		c.points.push_back(QPointF(segs[si].x2, segs[si].y2));
		int64_t frontKey = segs[si].k2;
		const int64_t startKey = segs[si].k1;

		for (int steps = 0; steps < kMaxTotalPts; ++steps) {
			if (frontKey == startKey) break;
			int nextIdx = -1;
			auto range = adj.equal_range(frontKey);
			for (auto it = range.first; it != range.second; ++it) {
				if (!segs[it->second].visited) { nextIdx = it->second; break; }
			}
			if (nextIdx < 0) break;
			segs[nextIdx].visited = true;
			if (segs[nextIdx].k1 == frontKey) {
				frontKey = segs[nextIdx].k2;
				c.points.push_back(QPointF(segs[nextIdx].x2, segs[nextIdx].y2));
			} else {
				frontKey = segs[nextIdx].k1;
				c.points.push_back(QPointF(segs[nextIdx].x1, segs[nextIdx].y1));
			}
		}

		if (c.points.size() >= 3) {
			if (frontKey == startKey && c.points.size() > 3) {
				const auto &f = c.points.front();
				const auto &l = c.points.back();
				if (std::abs(f.x() - l.x()) < 0.01 && std::abs(f.y() - l.y()) < 0.01)
					c.points.pop_back();
			}
			c.area = contourArea(c.points);
			totalPts += static_cast<int>(c.points.size());
			contours.push_back(std::move(c));
		}
	}
	return contours;
}

// ============================================================
// Contour area (shoelace formula)
// ============================================================

double PotraceVectorizer::contourArea(const std::vector<QPointF> &pts) {
	const int n = static_cast<int>(pts.size());
	if (n < 3) return 0.0;
	double area = 0.0;
	for (int i = 0; i < n; ++i) {
		const int j = (i + 1) % n;
		area += pts[i].x() * pts[j].y();
		area -= pts[j].x() * pts[i].y();
	}
	return area * 0.5;
}

// ============================================================
// Douglas-Peucker with corner detection
// ============================================================

bool PotraceVectorizer::isSharpCorner(const QPointF &prev, const QPointF &cur,
                                       const QPointF &next, double thresholdDeg)
{
	const double v1x = cur.x() - prev.x(), v1y = cur.y() - prev.y();
	const double v2x = next.x() - cur.x(), v2y = next.y() - cur.y();
	const double len1 = std::sqrt(v1x * v1x + v1y * v1y);
	const double len2 = std::sqrt(v2x * v2x + v2y * v2y);
	if (len1 < 1e-6 || len2 < 1e-6) return false;

	double cosA = (v1x * v2x + v1y * v2y) / (len1 * len2);
	cosA = std::clamp(cosA, -1.0, 1.0);
	return std::acos(cosA) * (180.0 / kPi) > thresholdDeg;
}

void PotraceVectorizer::dpRecurse(const std::vector<QPointF> &pts, int start, int end,
                                    double epsilon, std::vector<bool> &keep)
{
	if (end - start < 2) return;

	const QPointF &a = pts[start];
	const QPointF &b = pts[end];
	const double abx = b.x() - a.x(), aby = b.y() - a.y();
	const double abLen = std::sqrt(abx * abx + aby * aby);

	double maxDist = 0;
	int maxIdx = start;

	if (abLen < 1e-6) {
		for (int i = start + 1; i < end; ++i) {
			const double dx = pts[i].x() - a.x(), dy = pts[i].y() - a.y();
			const double d = std::sqrt(dx * dx + dy * dy);
			if (d > maxDist) { maxDist = d; maxIdx = i; }
		}
	} else {
		for (int i = start + 1; i < end; ++i) {
			const double dx = pts[i].x() - a.x(), dy = pts[i].y() - a.y();
			const double d = std::abs(dx * aby - dy * abx) / abLen;
			if (d > maxDist) { maxDist = d; maxIdx = i; }
		}
	}

	if (maxDist > epsilon) {
		keep[maxIdx] = true;
		dpRecurse(pts, start, maxIdx, epsilon, keep);
		dpRecurse(pts, maxIdx, end, epsilon, keep);
	}
}

std::vector<QPointF> PotraceVectorizer::simplifyContour(
	const std::vector<QPointF> &pts, double epsilon, bool detectCorners, double cornerAngle)
{
	const int n = static_cast<int>(pts.size());
	if (n <= 3) return pts;

	std::vector<QPointF> work = pts;

	// For closed contours, rotate so a sharp corner (if any) is at index 0
	if (detectCorners) {
		int firstCorner = -1;
		for (int i = 0; i < n; ++i) {
			const int prev = (i - 1 + n) % n;
			const int next = (i + 1) % n;
			if (isSharpCorner(work[prev], work[i], work[next], cornerAngle)) {
				firstCorner = i;
				break;
			}
		}
		if (firstCorner > 0)
			std::rotate(work.begin(), work.begin() + firstCorner, work.end());
	}

	// Duplicate first point to treat closed contour as open for DP
	work.push_back(work[0]);
	const int m = static_cast<int>(work.size());

	std::vector<bool> keep(m, false);
	keep[0] = true;
	keep[m - 1] = true;

	if (detectCorners) {
		for (int i = 1; i < m - 1; ++i) {
			if (isSharpCorner(work[i - 1], work[i], work[i + 1], cornerAngle))
				keep[i] = true;
		}
	}

	std::vector<int> anchors;
	for (int i = 0; i < m; ++i) {
		if (keep[i]) anchors.push_back(i);
	}
	for (size_t k = 0; k + 1 < anchors.size(); ++k)
		dpRecurse(work, anchors[k], anchors[k + 1], epsilon, keep);

	std::vector<QPointF> result;
	result.reserve(static_cast<size_t>(m) / 2);
	for (int i = 0; i < m - 1; ++i) {
		if (keep[i]) result.push_back(work[i]);
	}
	return result;
}

// ============================================================
// Cubic Bezier curve fitting (Catmull-Rom tangents)
// ============================================================

void PotraceVectorizer::appendCurves(QPainterPath &path, const std::vector<QPointF> &pts,
                                       double smoothness, bool closed)
{
	const int n = static_cast<int>(pts.size());
	if (n == 0) return;
	if (n == 1) { path.moveTo(pts[0]); return; }
	if (n == 2) {
		path.moveTo(pts[0]);
		path.lineTo(pts[1]);
		if (closed) path.closeSubpath();
		return;
	}

	if (smoothness < 0.01) {
		path.moveTo(pts[0]);
		for (int i = 1; i < n; ++i) path.lineTo(pts[i]);
		if (closed) path.closeSubpath();
		return;
	}

	// Compute chord lengths for non-uniform Catmull-Rom parametrization
	std::vector<double> chord(n);
	for (int i = 0; i < n; ++i) {
		const QPointF &p0 = closed ? pts[(i - 1 + n) % n] : (i > 0 ? pts[i - 1] : pts[i]);
		const QPointF &p1 = pts[i];
		const QPointF &p2 = closed ? pts[(i + 1) % n] : (i < n - 1 ? pts[i + 1] : pts[i]);
		const double d01 = std::sqrt(std::pow(p1.x()-p0.x(),2) + std::pow(p1.y()-p0.y(),2));
		const double d12 = std::sqrt(std::pow(p2.x()-p1.x(),2) + std::pow(p2.y()-p1.y(),2));
		chord[i] = d01 + d12;
	}

	// Compute unit tangent at each point (weighted by chord lengths)
	std::vector<double> tx(n), ty(n);
	for (int i = 0; i < n; ++i) {
		const QPointF &prev = closed ? pts[(i - 1 + n) % n] : (i > 0 ? pts[i - 1] : pts[i]);
		const QPointF &next = closed ? pts[(i + 1) % n] : (i < n - 1 ? pts[i + 1] : pts[i]);
		double dx = next.x() - prev.x(), dy = next.y() - prev.y();
		double len = std::sqrt(dx * dx + dy * dy);
		if (len > 1e-6) { tx[i] = dx / len; ty[i] = dy / len; }
		else             { tx[i] = 0;        ty[i] = 0; }
	}

	path.moveTo(pts[0]);
	const int segs = closed ? n : n - 1;
	for (int i = 0; i < segs; ++i) {
		const int j = (i + 1) % n;
		const double segLen = std::sqrt(std::pow(pts[j].x()-pts[i].x(),2) +
		                                std::pow(pts[j].y()-pts[i].y(),2));
		// Scale control point distance by smoothness and segment length
		const double t1 = smoothness * segLen / 3.0;
		const double t2 = smoothness * segLen / 3.0;

		const QPointF cp1(pts[i].x() + tx[i] * t1, pts[i].y() + ty[i] * t1);
		const QPointF cp2(pts[j].x() - tx[j] * t2, pts[j].y() - ty[j] * t2);
		path.cubicTo(cp1, cp2, pts[j]);
	}
	if (closed) path.closeSubpath();
}

// ============================================================
// Build result from contours
// ============================================================

VectorizeResult PotraceVectorizer::buildResult(std::vector<Contour> &contours,
                                                const PotraceOptions &opts, int rawPts)
{
	static constexpr double kEps[4] = {0.3, 0.8, 1.5, 3.5};
	const double eps = kEps[std::clamp(opts.simplifyLevel, 0, 3)];
	const double cornerAng = std::clamp(opts.cornerAngle, 30.0, 120.0);
	const double minAbsArea = static_cast<double>(std::max(0, opts.minArea));

	// Speckle filter: remove small contours by area
	if (minAbsArea > 0) {
		contours.erase(std::remove_if(contours.begin(), contours.end(),
			[minAbsArea](const Contour &c) { return std::abs(c.area) < minAbsArea; }),
			contours.end());
	}

	// Sort by area descending (outer contours first, holes nested inside)
	std::sort(contours.begin(), contours.end(),
		[](const Contour &a, const Contour &b) {
			return std::abs(a.area) > std::abs(b.area);
		});

	VectorizeResult result;
	result.rawPointCount = rawPts;
	result.contourCount = static_cast<int>(contours.size());

	for (auto &c : contours) {
		auto simplified = simplifyContour(c.points, eps, opts.detectCorners, cornerAng);
		if (simplified.size() < 3) continue;

		result.totalNodes += static_cast<int>(simplified.size());

		QPainterPath single;
		appendCurves(single, simplified, opts.smoothness, opts.closedPaths);
		result.contours.push_back(single);
		appendCurves(result.combinedPath, simplified, opts.smoothness, opts.closedPaths);
	}
	result.contourCount = static_cast<int>(result.contours.size());
	return result;
}

// ============================================================
// Public API: QImage vectorization
// ============================================================

QPainterPath PotraceVectorizer::vectorize(const QImage &image, const PotraceOptions &opts) {
	return vectorizeFull(image, opts).combinedPath;
}

VectorizeResult PotraceVectorizer::vectorizeFull(const QImage &image, const PotraceOptions &opts)
{
	QImage src = image;

	// Optional morphological thinning for edge images
	if (opts.thinEdges) {
		src = thinEdges(src, opts.threshold);
		// After thinning, threshold at 128 (thinEdges outputs binary 0/255)
		QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
		if (gray.isNull()) return {};
		const int w = gray.width(), h = gray.height();
		if (w < 2 || h < 2) return {};
		if (static_cast<int64_t>(w) * h > 16 * 1024 * 1024) return {};

		std::vector<uchar> grayData(static_cast<size_t>(w) * h);
		for (int y = 0; y < h; ++y) {
			const uchar *row = gray.constScanLine(y);
			std::memcpy(&grayData[y * w], row, w);
		}

		int rawPts = 0;
		auto contours = extractContoursSubpixel(grayData, w, h, 128, false);
		for (const auto &c : contours) rawPts += static_cast<int>(c.points.size());
		return buildResult(contours, opts, rawPts);
	}

	QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
	if (gray.isNull()) return {};
	const int w = gray.width(), h = gray.height();
	if (w < 2 || h < 2) return {};
	if (static_cast<int64_t>(w) * h > 16 * 1024 * 1024) return {};

	std::vector<uchar> grayData(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = gray.constScanLine(y);
		std::memcpy(&grayData[y * w], row, w);
	}

	int rawPts = 0;
	auto contours = extractContoursSubpixel(grayData, w, h,
	                                         std::clamp(opts.threshold, 0, 255), opts.invert);
	for (const auto &c : contours) rawPts += static_cast<int>(c.points.size());
	return buildResult(contours, opts, rawPts);
}

// ============================================================
// Public API: Binary mask vectorization
// ============================================================

QPainterPath PotraceVectorizer::vectorizeMask(const std::vector<bool> &mask, int maskW, int maskH,
                                                int outputW, int outputH, const PotraceOptions &opts)
{
	return vectorizeMaskFull(mask, maskW, maskH, outputW, outputH, opts).combinedPath;
}

VectorizeResult PotraceVectorizer::vectorizeMaskFull(const std::vector<bool> &mask, int maskW, int maskH,
                                                      int outputW, int outputH, const PotraceOptions &opts)
{
	if (maskW < 2 || maskH < 2 || outputW < 1 || outputH < 1) return {};
	if (mask.size() != static_cast<size_t>(maskW) * static_cast<size_t>(maskH)) return {};

	auto contours = extractContoursBinary(mask, maskW, maskH);

	const double sx = static_cast<double>(outputW) / maskW;
	const double sy = static_cast<double>(outputH) / maskH;
	for (auto &c : contours) {
		for (auto &p : c.points) {
			p.setX(p.x() * sx);
			p.setY(p.y() * sy);
		}
		c.area *= sx * sy; // Scale area too
	}

	int rawPts = 0;
	for (const auto &c : contours) rawPts += static_cast<int>(c.points.size());

	// Scale epsilon to output space
	PotraceOptions scaledOpts = opts;
	scaledOpts.minArea = static_cast<int>(opts.minArea * sx * sy);

	return buildResult(contours, scaledOpts, rawPts);
}

} // namespace laserapp::ai
