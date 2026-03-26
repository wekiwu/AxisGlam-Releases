// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_vector_export.h"

#include <QtCore/QBuffer>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtMath>
#include <clipper2/clipper.h>
#include <algorithm>
#include <cmath>

namespace laserapp {
namespace {

static double dist2(const QPointF &a, const QPointF &b) {
	const double dx = a.x() - b.x();
	const double dy = a.y() - b.y();
	return dx * dx + dy * dy;
}

static QPolygonF simplifyPolyline(const QPolygonF &in, double eps) {
	if (eps <= 0.0 || in.size() <= 2) {
		return in;
	}
	const double eps2 = eps * eps;
	QPolygonF out;
	out.reserve(in.size());
	out.push_back(in.first());
	for (int i = 1; i < in.size() - 1; ++i) {
		if (dist2(in[i], out.last()) >= eps2) {
			out.push_back(in[i]);
		}
	}
	out.push_back(in.last());
	return out;
}

static double signedAreaClosed(const QPolygonF &polyClosed) {
	QPolygonF poly = polyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3) {
		return 0.0;
	}
	double a = 0.0;
	for (int i = 0; i < poly.size(); ++i) {
		const QPointF p0 = poly[i];
		const QPointF p1 = poly[(i + 1) % poly.size()];
		a += (p0.x() * p1.y()) - (p1.x() * p0.y());
	}
	return 0.5 * a;
}

static double cross2(const QPointF &a, const QPointF &b) {
	return a.x() * b.y() - a.y() * b.x();
}

static bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out) {
	const double rxs = cross2(r, s);
	if (std::abs(rxs) < 1e-12) {
		return false;
	}
	const QPointF qp = q - p;
	const double t = cross2(qp, s) / rxs;
	out = p + r * t;
	return true;
}

static QPolygonF offsetClosedPolygonMiter(const QPolygonF &inPolyClosed, double offsetMm) {
	QPolygonF poly = inPolyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3 || std::abs(offsetMm) < 1e-12) {
		return poly;
	}

	using namespace Clipper2Lib;
	
	constexpr double kScale = 10000.0;
	PathD subject;
	subject.reserve(poly.size());
	for (const QPointF &pt : poly) {
		subject.push_back(PointD(pt.x() * kScale, pt.y() * kScale));
	}
	
	PathsD solution = InflatePaths({subject}, offsetMm * kScale, JoinType::Miter, EndType::Polygon, 4.0);
	
	if (solution.empty() || solution[0].empty()) {
		return poly;
	}
	
	QPolygonF result;
	result.reserve(solution[0].size());
	for (const PointD &pt : solution[0]) {
		result << QPointF(pt.x / kScale, pt.y / kScale);
	}
	
	return result;
}

static void appendCutLineWithMaxOnTime(QStringList &lines,
						   QPointF &curMm,
						   QPointF &curLogical,
						   const QPointF &targetMm,
						   double feed,
						   bool emitPower,
						   bool useM4,
						   int powerS,
						   double &onAccumSec,
						   double maxOnSec,
						   bool absolute) {
	if (maxOnSec <= 0.0) {
		if (emitPower) {
			appendCutLineWithS(lines, curMm, targetMm, feed, powerS, absolute);
		} else {
			appendCutLine(lines, curMm, targetMm, feed, absolute);
		}
		curLogical = targetMm;
		return;
	}
	while (true) {
		const double segSec = segmentTimeSec(curLogical, targetMm, feed);
		double remaining = maxOnSec - onAccumSec;
		if (remaining <= 1e-9) {
			if (emitPower) {
				lines.push_back("M5");
				lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
			}
			onAccumSec = 0.0;
			remaining = maxOnSec;
		}
		if (segSec <= remaining + 1e-9) {
			if (emitPower) {
				appendCutLineWithS(lines, curMm, targetMm, feed, powerS, absolute);
			} else {
				appendCutLine(lines, curMm, targetMm, feed, absolute);
			}
			onAccumSec += segSec;
			curLogical = targetMm;
			break;
		}
		const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
		const QPointF mid(curLogical.x() + (targetMm.x() - curLogical.x()) * t,
					  curLogical.y() + (targetMm.y() - curLogical.y()) * t);
		if (emitPower) {
			appendCutLineWithS(lines, curMm, mid, feed, powerS, absolute);
		} else {
			appendCutLine(lines, curMm, mid, feed, absolute);
		}
		curLogical = mid;
		onAccumSec += remaining;
		if (emitPower) {
			lines.push_back("M5");
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
		onAccumSec = 0.0;
	}
}

// ---------------------------------------------------------------------------
// Arc fitting helpers (G1 → G2/G3 optimization)
// ---------------------------------------------------------------------------

// Fit the unique circle through three non-collinear points.
// Returns false when the points are (near-)collinear (D ≈ 0).
static bool circleThreePoints(const QPointF &p1, const QPointF &p2, const QPointF &p3,
                               QPointF &center, double &radius) {
	const double ax = p2.x() - p1.x(), ay = p2.y() - p1.y();
	const double bx = p3.x() - p1.x(), by = p3.y() - p1.y();
	const double D  = 2.0 * (ax * by - ay * bx);
	if (std::abs(D) < 1e-12) return false;
	const double aa = ax * ax + ay * ay;
	const double bb = bx * bx + by * by;
	const double ux = (by * aa - ay * bb) / D;
	const double uy = (ax * bb - bx * aa) / D;
	center = p1 + QPointF(ux, uy);
	radius = std::hypot(ux, uy);
	return true;
}

// Path element: either a G1 line-to or a G2/G3 arc-to.
struct ArcPathElement {
	bool isArc   = false;
	QPointF end;         // endpoint (absolute mm)
	QPointF center;      // arc centre (absolute mm)  — only valid when isArc
	bool    cw   = false; // true = G2 (CW), false = G3 (CCW) — only valid when isArc
};

// Convert a polyline into a sequence of ArcPathElements using greedy arc fitting.
// Uses the first three anchor points to establish each candidate circle, then
// greedily extends the run as long as additional points lie within <tol>.
// Arcs with radius outside [minR .. maxR] are rejected (emitted as lines instead).
// yIsDown: true when machine Y increases downward (invertY=false, common for laser).
// In Y-down space, GRBL G2 (CW) corresponds to cross-product > 0; in Y-up it is < 0.
static QVector<ArcPathElement> fitPolylineArcs(const QPolygonF &poly, double tol, bool yIsDown) {
	QVector<ArcPathElement> result;
	const int n = poly.size();
	if (n < 2) return result;

	constexpr double kMinRadius = 0.05;    // mm — ignore < 50 µm circles
	constexpr double kMaxRadius = 100000.0; // mm — ignore implausibly large circles

	int i = 0;
	while (i < n - 1) {
		bool fitted = false;
		if (i + 2 < n) {
			QPointF c;
			double  r;
			if (circleThreePoints(poly[i], poly[i + 1], poly[i + 2], c, r)
			    && r >= kMinRadius && r <= kMaxRadius) {
				// Extend arc as far as all remaining points lie within tolerance.
				int arcEnd = i + 2;
				while (arcEnd + 1 < n) {
					const double d = std::abs(std::hypot(poly[arcEnd + 1].x() - c.x(),
					                                     poly[arcEnd + 1].y() - c.y()) - r);
					if (d > tol) break;
					++arcEnd;
				}
				// Determine rotation direction via cross product of the first two tangents.
				// G2 (GRBL CW) corresponds to cross > 0 in Y-down space, < 0 in Y-up space.
				const QPointF d1 = poly[i + 1] - poly[i];
				const QPointF d2 = poly[i + 2] - poly[i + 1];
				const double cross = d1.x() * d2.y() - d1.y() * d2.x();
				const bool cwArc = yIsDown ? (cross > 0.0) : (cross < 0.0);
				ArcPathElement e;
				e.isArc  = true;
				e.end    = poly[arcEnd];
				e.center = c;
				e.cw     = cwArc;
				result.push_back(e);
				i = arcEnd;
				fitted = true;
			}
		}
		if (!fitted) {
			ArcPathElement e;
			e.end = poly[i + 1];
			result.push_back(e);
			++i;
		}
	}
	return result;
}

// Emit a single G2/G3 arc command. I/J are always relative to the arc start point
// (GRBL convention for both G90 and G91 modes).
static void appendArcCommand(QStringList &lines, QPointF &cur,
                              const QPointF &end, const QPointF &center,
                              bool cw, double feed, bool absolute) {
	const double iOff = center.x() - cur.x();
	const double jOff = center.y() - cur.y();
	const char *cmd = cw ? "G2" : "G3";
	if (absolute) {
		lines.push_back(QString("%1 X%2 Y%3 I%4 J%5 F%6")
		    .arg(cmd)
		    .arg(fmt(end.x())).arg(fmt(end.y()))
		    .arg(fmt(iOff)).arg(fmt(jOff))
		    .arg(fmt(feed)));
	} else {
		lines.push_back(QString("%1 X%2 Y%3 I%4 J%5 F%6")
		    .arg(cmd)
		    .arg(fmt(end.x() - cur.x())).arg(fmt(end.y() - cur.y()))
		    .arg(fmt(iOff)).arg(fmt(jOff))
		    .arg(fmt(feed)));
	}
	cur = end;
}

} // namespace

void emitPolylineLaser(QStringList &lines,
						 const QPolygonF &poly,
						 double rapid,
						 double feed,
						 int powerS,
						 bool emitPower,
						 bool useM4,
						 bool absolute,
						 QPointF &curMm,
						 double leadInMm,
						 double leadOutMm,
						 double dashOnMm,
						 double dashOffMm,
						 double cornerRampMm,
						 int cornerPowerS,
						 double cornerFeedScale) {
	if (poly.size() < 2) {
		return;
	}
	QPolygonF work = poly;
	const bool closed = (poly.size() >= 4 && poly.first() == poly.last());
	if (!closed && (leadInMm > 1e-6 || leadOutMm > 1e-6) && poly.size() >= 2) {
		if (leadInMm > 1e-6) {
			QPointF d = poly[1] - poly[0];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.prepend(poly[0] - d * leadInMm);
			}
		}
		if (leadOutMm > 1e-6) {
			const int n = poly.size();
			QPointF d = poly[n - 1] - poly[n - 2];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.append(poly[n - 1] + d * leadOutMm);
			}
		}
	}

	const bool useDash = emitPower && (dashOnMm > 1e-6 && dashOffMm > 1e-6);
	if (useDash) {
		appendMove(lines, curMm, work[0], rapid, absolute);
		bool laserOn = false;
		bool on = true;
		double remOn = dashOnMm;
		double remOff = dashOffMm;
		for (int i = 1; i < work.size(); ++i) {
			QPointF a = work[i - 1];
			QPointF b = work[i];
			QPointF v = b - a;
			double segLen = std::hypot(v.x(), v.y());
			if (segLen < 1e-9) continue;
			QPointF dir = v / segLen;
			QPointF pos = a;
			while (segLen > 1e-9) {
				double step = on ? remOn : remOff;
				if (step <= 1e-9) {
					on = !on;
					remOn = dashOnMm;
					remOff = dashOffMm;
					continue;
				}
				if (step > segLen) step = segLen;
				QPointF next = pos + dir * step;
				if (on) {
					if (!laserOn) {
						lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
						laserOn = true;
					}
					appendCutLine(lines, curMm, next, feed, absolute);
					remOn -= step;
				} else {
					if (laserOn) {
						lines.push_back("M5");
						laserOn = false;
					}
					appendCutLine(lines, curMm, next, feed, absolute);
					remOff -= step;
				}
				segLen -= step;
				pos = next;
				if (remOn <= 1e-9 && on) { on = false; remOff = dashOffMm; }
				if (remOff <= 1e-9 && !on) { on = true; remOn = dashOnMm; }
			}
		}
		if (laserOn) lines.push_back("M5");
		return;
	}
	if (absolute && qFuzzyIsNull(curMm.x()) && qFuzzyIsNull(curMm.y())) {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	} else {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	}
	const double rampLen = std::max(0.0, cornerRampMm);
	const double rampFeed = std::clamp(cornerFeedScale, 0.05, 1.0) * feed;
	const int rampPower = (cornerPowerS >= 0) ? cornerPowerS : powerS;
	auto emitSegment = [&](const QPointF &target, double useFeed, int usePower) {
		if (emitPower) {
			appendCutLineWithS(lines, curMm, target, useFeed, usePower, absolute);
		} else {
			appendCutLine(lines, curMm, target, useFeed, absolute);
		}
	};
	auto emitRampSegment = [&](const QPointF &from, const QPointF &to, double useFeed, int startPower, int endPower) {
		const double len = QLineF(from, to).length();
		if (len < 1e-9) return;
		if (!emitPower || startPower == endPower) {
			emitSegment(to, useFeed, startPower);
			return;
		}
		int steps = std::clamp(int(std::ceil(len / 0.5)), 1, 6);
		if (startPower != endPower && steps < 2) steps = 2;
		const QPointF dir = (to - from) / len;
		for (int i = 1; i <= steps; ++i) {
			const double t = double(i) / double(steps);
			const QPointF pt = from + dir * (len * t);
			const int s = int(std::lround(double(startPower) + (double(endPower - startPower) * t)));
			emitSegment(pt, useFeed, s);
		}
	};
	for (int i = 1; i < work.size(); ++i) {
		const QPointF a = work[i - 1];
		const QPointF b = work[i];
		const double segLen = QLineF(a, b).length();
		if (rampLen > 1e-6 && segLen > rampLen + 1e-9) {
			const QPointF dir = (b - a) / segLen;
			const QPointF mid = a + dir * rampLen;
			emitRampSegment(a, mid, rampFeed, rampPower, powerS);
			emitSegment(b, feed, powerS);
		} else {
			emitSegment(b, feed, powerS);
		}
	}
	if (emitPower) {
		lines.push_back("M5");
	}
}

// Like emitPolylineLaser but converts runs of collinear-arc G1 segments to G2/G3.
// Dash mode is not compatible with arc output and falls back to plain G1 when active.
// invertY must match GcodeSettings::invertY so the CW/CCW direction is computed correctly.
void emitPolylineLaserWithArcs(QStringList &lines,
                                const QPolygonF &poly,
                                double rapid,
                                double feed,
                                int powerS,
                                bool emitPower,
                                bool useM4,
                                bool absolute,
                                QPointF &curMm,
                                double arcTol,
                                bool invertY,
                                double leadInMm,
                                double leadOutMm,
                                double dashOnMm,
                                double dashOffMm,
                                double cornerRampMm,
                                int cornerPowerS,
                                double cornerFeedScale) {
	if (poly.size() < 2) return;

	// Dash mode is incompatible with G2/G3 output; fall back to plain polyline.
	if (emitPower && (dashOnMm > 1e-6 && dashOffMm > 1e-6)) {
		emitPolylineLaser(lines, poly, rapid, feed, powerS, emitPower, useM4, absolute, curMm,
		                  leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		return;
	}

	QPolygonF work = poly;
	const bool closed = (poly.size() >= 4 && poly.first() == poly.last());
	if (!closed && (leadInMm > 1e-6 || leadOutMm > 1e-6) && poly.size() >= 2) {
		if (leadInMm > 1e-6) {
			QPointF d = poly[1] - poly[0];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) { d /= len; work.prepend(poly[0] - d * leadInMm); }
		}
		if (leadOutMm > 1e-6) {
			const int nn = poly.size();
			QPointF d = poly[nn - 1] - poly[nn - 2];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) { d /= len; work.append(poly[nn - 1] + d * leadOutMm); }
		}
	}

	appendMove(lines, curMm, work[0], rapid, absolute);
	if (emitPower) {
		lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
	}

	const double rampLen  = std::max(0.0, cornerRampMm);
	const double rampFeed = std::clamp(cornerFeedScale, 0.05, 1.0) * feed;
	const int    rampPower = (cornerPowerS >= 0) ? cornerPowerS : powerS;

	auto emitLineSegment = [&](const QPointF from, const QPointF &to) {
		const double segLen = QLineF(from, to).length();
		if (rampLen > 1e-6 && segLen > rampLen + 1e-9) {
			const QPointF dir = (to - from) / segLen;
			const QPointF mid = from + dir * rampLen;
			// ramp portion
			if (emitPower) {
				const double rl = QLineF(from, mid).length();
				int steps = std::clamp(static_cast<int>(std::ceil(rl / 0.5)), 1, 6);
				if (steps < 2) steps = 2;
				const QPointF rdir = (mid - from) / rl;
				for (int s = 1; s <= steps; ++s) {
					const double t = double(s) / double(steps);
					const QPointF pt = from + rdir * (rl * t);
					const int sp = static_cast<int>(std::lround(double(rampPower) + double(powerS - rampPower) * t));
					appendCutLineWithS(lines, curMm, pt, rampFeed, sp, absolute);
				}
			} else {
				appendCutLine(lines, curMm, mid, rampFeed, absolute);
			}
			// main portion
			if (emitPower) appendCutLineWithS(lines, curMm, to, feed, powerS, absolute);
			else           appendCutLine(lines, curMm, to, feed, absolute);
		} else {
			if (emitPower) appendCutLineWithS(lines, curMm, to, feed, powerS, absolute);
			else           appendCutLine(lines, curMm, to, feed, absolute);
		}
	};

	const QVector<ArcPathElement> elements = fitPolylineArcs(work, arcTol, !invertY);
	for (const ArcPathElement &el : elements) {
		if (el.isArc) {
			// Arc moves use feed-rate only; S value is inherited from the preceding M3/M4.
			appendArcCommand(lines, curMm, el.end, el.center, el.cw, feed, absolute);
		} else {
			emitLineSegment(curMm, el.end);
		}
	}

	if (emitPower) {
		lines.push_back("M5");
	}
}

void emitPolylineLaserWithMaxOnTime(QStringList &lines,
						 const QPolygonF &poly,
						 double rapid,
						 double feed,
						 int powerS,
						 bool emitPower,
						 bool useM4,
						 double maxOnSec,
						 bool absolute,
						 QPointF &curMm,
						 double leadInMm,
						 double leadOutMm,
						 double dashOnMm,
						 double dashOffMm,
						 double cornerRampMm,
						 int cornerPowerS,
						 double cornerFeedScale) {
	if (poly.size() < 2) {
		return;
	}
	if (emitPower && dashOnMm > 1e-6 && dashOffMm > 1e-6) {
		emitPolylineLaser(lines, poly, rapid, feed, powerS, emitPower, useM4, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		return;
	}
	QPolygonF work = poly;
	const bool closed = (poly.size() >= 4 && poly.first() == poly.last());
	if (!closed && (leadInMm > 1e-6 || leadOutMm > 1e-6) && poly.size() >= 2) {
		if (leadInMm > 1e-6) {
			QPointF d = poly[1] - poly[0];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.prepend(poly[0] - d * leadInMm);
			}
		}
		if (leadOutMm > 1e-6) {
			const int n = poly.size();
			QPointF d = poly[n - 1] - poly[n - 2];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.append(poly[n - 1] + d * leadOutMm);
			}
		}
	}
	QPointF cur = work[0];
	double onAccumSec = 0.0;
	if (absolute && qFuzzyIsNull(curMm.x()) && qFuzzyIsNull(curMm.y())) {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	} else {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	}
	const double rampLen = std::max(0.0, cornerRampMm);
	const double rampFeed = std::clamp(cornerFeedScale, 0.05, 1.0) * feed;
	const int rampPower = (cornerPowerS >= 0) ? cornerPowerS : powerS;
	auto emitSegment = [&](const QPointF &target, double useFeed, int usePower) {
		appendCutLineWithMaxOnTime(lines, curMm, cur, target, useFeed, emitPower, useM4, usePower, onAccumSec, maxOnSec, absolute);
	};
	auto emitRampSegment = [&](const QPointF &from, const QPointF &to, double useFeed, int startPower, int endPower) {
		const double len = QLineF(from, to).length();
		if (len < 1e-9) return;
		if (!emitPower || startPower == endPower) {
			emitSegment(to, useFeed, startPower);
			return;
		}
		int steps = std::clamp(int(std::ceil(len / 0.5)), 1, 6);
		if (startPower != endPower && steps < 2) steps = 2;
		const QPointF dir = (to - from) / len;
		for (int i = 1; i <= steps; ++i) {
			const double t = double(i) / double(steps);
			const QPointF pt = from + dir * (len * t);
			const int s = int(std::lround(double(startPower) + (double(endPower - startPower) * t)));
			emitSegment(pt, useFeed, s);
		}
	};
	for (int i = 1; i < work.size(); ++i) {
		const QPointF a = work[i - 1];
		const QPointF b = work[i];
		const double segLen = QLineF(a, b).length();
		if (rampLen > 1e-6 && segLen > rampLen + 1e-9) {
			const QPointF dir = (b - a) / segLen;
			const QPointF mid = a + dir * rampLen;
			emitRampSegment(a, mid, rampFeed, rampPower, powerS);
			emitSegment(b, feed, powerS);
		} else {
			emitSegment(b, feed, powerS);
		}
	}
	if (emitPower) {
		lines.push_back("M5");
	}
}

void emitPolylineSpindle(QStringList &lines, const QPolygonF &poly, const GcodeSettings &s, bool absolute, QPointF &curMm) {
	if (poly.size() < 2) {
		return;
	}
	appendMove(lines, curMm, poly[0], s.rapidRateMmPerMin, absolute);
	for (int i = 1; i < poly.size(); ++i) {
		appendCutLine(lines, curMm, poly[i], s.feedRateMmPerMin, absolute);
	}
}

void emitPolylineSpindleWithFeed(QStringList &lines, const QPolygonF &poly, double rapid, double feed, bool absolute, QPointF &curMm) {
	if (poly.size() < 2) {
		return;
	}
	appendMove(lines, curMm, poly[0], rapid, absolute);
	for (int i = 1; i < poly.size(); ++i) {
		appendCutLine(lines, curMm, poly[i], feed, absolute);
	}
}

QPainterPath shapeToScenePath(const SvgShape &shape) {
	QPainterPath local;
	switch (shape.type) {
		case SvgShapeType::Rect:
			local.addRect(shape.rect);
			break;
		case SvgShapeType::Circle: {
			const qreal r = shape.rect.width();
			local.addEllipse(shape.p1, r, r);
			break;
		}
		case SvgShapeType::Ellipse:
			local.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case SvgShapeType::Line:
			local.moveTo(shape.p1);
			local.lineTo(shape.p2);
			break;
		case SvgShapeType::Polyline:
		case SvgShapeType::Polygon: {
			if (!shape.points.isEmpty()) {
				local.moveTo(shape.points[0]);
				for (int i = 1; i < shape.points.size(); ++i) {
					local.lineTo(shape.points[i]);
				}
				if (shape.type == SvgShapeType::Polygon) {
					local.closeSubpath();
				}
			}
			break;
		}
		case SvgShapeType::Path:
			local = shape.path;
			if (local.fillRule() != shape.style.fillRule) {
				local.setFillRule(shape.style.fillRule);
			}
			break;
		case SvgShapeType::Text: {
			if (shape.text.trimmed().isEmpty()) {
				break;
			}
			QFont font;
			if (!shape.fontFamily.trimmed().isEmpty()) {
				font.setFamily(shape.fontFamily.trimmed());
			}
			font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);

			if (qFuzzyIsNull(shape.textArcRadius)) {
				local.addText(shape.p1.x(), shape.p1.y(), font, shape.text);
			} else {
				const double R = shape.textArcRadius;
				if (std::abs(R) < 1e-9) {
					local.addText(shape.p1.x(), shape.p1.y(), font, shape.text);
					break;
				}
				const QPointF center = shape.hasTextArcCenter ? shape.textArcCenter : QPointF(shape.p1.x(), shape.p1.y() + R);
				QFontMetricsF fm(font);
				double sAlong = 0.0;
				const double startTheta = -M_PI_2;
				for (qsizetype ci = 0; ci < shape.text.size(); ++ci) {
					const QString ch = shape.text.mid(ci, 1);
					const double adv = fm.horizontalAdvance(ch);
					const double midS = sAlong + adv * 0.5;
					const double theta = startTheta + (midS / R);
					const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
					const double rot = theta + M_PI_2;
					QPainterPath glyph;
					glyph.addText(0.0, 0.0, font, ch);
					if (!glyph.isEmpty()) {
						QTransform tr;
						tr.translate(pt.x(), pt.y());
						tr.rotateRadians(rot);
						tr.translate(-adv * 0.5, 0.0);
						local.addPath(tr.map(glyph));
					}
					sAlong += adv;
				}
			}
			break;
		}
		case SvgShapeType::Image:
			break;
	}
	if (!local.isEmpty() && shape.type != SvgShapeType::Path) {
		local.setFillRule(shape.style.fillRule);
	}
	const bool noTranslate = qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y());
	if (noTranslate && shape.transform.isIdentity()) {
		return local;
	}
	const QTransform translateM = QTransform::fromTranslate(shape.translate.x(), shape.translate.y());
	const QTransform combined = translateM * shape.transform;
	return combined.map(local);
}

double signedAreaPoly(const QPolygonF &polyClosed) {
	QPolygonF poly = polyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3) {
		return 0.0;
	}
	double a = 0.0;
	for (int i = 0; i < poly.size(); ++i) {
		const QPointF p0 = poly[i];
		const QPointF p1 = poly[(i + 1) % poly.size()];
		a += (p0.x() * p1.y()) - (p1.x() * p0.y());
	}
	return 0.5 * a;
}

bool pointJustInsideClosedRing(const QPolygonF &polyClosed, QPointF &out) {
	QPolygonF poly = polyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3) {
		return false;
	}
	const double area = signedAreaPoly(poly);
	const double orient = (area >= 0.0) ? 1.0 : -1.0;

	static const double epsList[] = { 1e-3, 1e-4, 1e-2 };
	for (double eps : epsList) {
		for (int i = 0; i < poly.size(); ++i) {
			const QPointF a = poly[i];
			const QPointF b = poly[(i + 1) % poly.size()];
			QPointF e = b - a;
			const double len = std::hypot(e.x(), e.y());
			if (len < 1e-9) {
				continue;
			}
			e /= len;
			QPointF n(-e.y(), e.x());
			n *= orient;
			const QPointF mid = (a + b) * 0.5;
			const QPointF test = mid + n * eps;
			if (polyClosed.containsPoint(test, Qt::OddEvenFill)) {
				out = test;
				return true;
			}
		}
	}
	return false;
}


void emitPathAsPolylinesLaserWithSettings(QStringList &lines,
										const QPainterPath &pathSvgScene,
										const ViewBox &vb,
										const GcodeSettings &s,
										double rapid,
										double feed,
										int powerS,
									bool useM4,
									bool emitPower,
										double simplifyEps,
									double kerfOffsetMm,
									double leadInMm,
									double leadOutMm,
									double dashOnMm,
									double dashOffMm,
									double cornerRampMm,
									int cornerPowerS,
									double cornerFeedScale,
										bool reverse,
										bool absolute,
										QPointF &curMm) {
	// Always use toSubpathPolygons() for polyline/cut paths — NOT toFillPolygons().
	// toFillPolygons() is a Qt rendering helper that produces tessellated fill
	// regions, which can merge separate contours with degenerate connecting edges.
	// Those connecting edges become visible bridge cuts between disconnected paths
	// (e.g., separate strokes of a letter "M").  toSubpathPolygons() returns the
	// original clean contours from the QPainterPath, one polygon per sub-path.
	QList<QPolygonF> subpathsSvg = pathSvgScene.toSubpathPolygons();
	if (reverse) {
		std::reverse(subpathsSvg.begin(), subpathsSvg.end());
	}

	QVector<QPolygonF> subpathsMm;
	subpathsMm.reserve(subpathsSvg.size());
	for (QPolygonF svgPoly : subpathsSvg) {
		if (reverse) {
			std::reverse(svgPoly.begin(), svgPoly.end());
		}
		QPolygonF mmPoly;
		mmPoly.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mmPoly.push_back(svgToMachine(pSvg, vb, s));
		}
		subpathsMm.push_back(mmPoly);
	}

	// NOTE: We intentionally do NOT run the Clipper fill-normalization here.
	// That pass used toFillPolygons() which can merge separate contours with
	// degenerate connecting edges, creating visible bridge cuts between
	// disconnected paths.  The isHole[] detection below uses containment
	// testing to correctly identify holes for kerf offset direction.

	// Snap nearly-closed polygons to exactly closed.  Floating-point rounding
	// during curve flattening (toSubpathPolygons) or coordinate transforms can
	// nudge the last point away from the first by a tiny amount.  Without this,
	// the exact first==last check would treat the polygon as open, producing a
	// shape that doesn't close properly in gcode output.
	constexpr double kCloseSnapMm = 0.01;  // 10 micron tolerance
	for (QPolygonF &poly : subpathsMm) {
		if (poly.size() >= 4 && poly.first() != poly.last()) {
			const double dx = poly.first().x() - poly.last().x();
			const double dy = poly.first().y() - poly.last().y();
			if (dx * dx + dy * dy < kCloseSnapMm * kCloseSnapMm) {
				poly.last() = poly.first();
			}
		}
	}

	QVector<bool> isHole;
	isHole.resize(subpathsMm.size());
	for (int i = 0; i < subpathsMm.size(); ++i) {
		const QPolygonF &polyI = subpathsMm[i];
		const bool isClosedI = (polyI.size() >= 4 && polyI.first() == polyI.last());
		if (!isClosedI) { isHole[i] = false; continue; }
		QPointF testPt;
		if (!pointJustInsideClosedRing(polyI, testPt)) {
			testPt = polyI.boundingRect().center();
		}
		int containCount = 0;
		for (int j = 0; j < subpathsMm.size(); ++j) {
			if (j == i) continue;
			const QPolygonF &polyJ = subpathsMm[j];
			const bool isClosedJ = (polyJ.size() >= 4 && polyJ.first() == polyJ.last());
			if (!isClosedJ) continue;
			if (polyJ.containsPoint(testPt, Qt::OddEvenFill)) {
				++containCount;
			}
		}
		isHole[i] = ((containCount % 2) == 1);
	}

	for (int i = 0; i < subpathsMm.size(); ++i) {
		QPolygonF mmPoly = subpathsMm[i];
		double subKerf = 0.0;
		if (std::abs(kerfOffsetMm) > 1e-12 && mmPoly.size() >= 4 && mmPoly.first() == mmPoly.last()) {
			if (s.kerfMode == KerfMode::Outside) {
				subKerf = isHole[i] ? (-std::abs(kerfOffsetMm)) : (std::abs(kerfOffsetMm));
			} else if (s.kerfMode == KerfMode::Inside) {
				subKerf = isHole[i] ? (std::abs(kerfOffsetMm)) : (-std::abs(kerfOffsetMm));
			} else {
				subKerf = 0.0;
			}
			if (std::abs(subKerf) > 1e-12) {
				QPolygonF off = offsetClosedPolygonMiter(mmPoly, subKerf);
				if (!off.isEmpty()) {
					off.push_back(off.first());
					mmPoly = off;
				}
			}
		}
		const QPolygonF simplified = simplifyPolyline(mmPoly, simplifyEps);
		if (s.maxContinuousLaserOnSec > 0.0) {
			emitPolylineLaserWithMaxOnTime(lines, simplified, rapid, feed, powerS, emitPower, useM4, s.maxContinuousLaserOnSec, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		} else if (s.enableArcOptimize) {
			emitPolylineLaserWithArcs(lines, simplified, rapid, feed, powerS, emitPower, useM4, absolute, curMm, s.arcOptimizeTolerance, s.invertY, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		} else {
			emitPolylineLaser(lines, simplified, rapid, feed, powerS, emitPower, useM4, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		}
	}
}

void appendSpindleMode(QStringList &lines, bool useM4, int sVal) {
	lines.push_back(useM4 ? QString("M4 S%1").arg(sVal) : QString("M3 S%1").arg(sVal));
}

int clampPowerS(int powerS, int minPowerS, int maxPowerS) {
	int out = powerS;
	if (minPowerS >= 0) out = std::max(out, minPowerS);
	if (maxPowerS >= 0) out = std::min(out, maxPowerS);
	return out;
}

bool anyClosedSubpath(const QPainterPath &pathSvgScene) {
	const QList<QPolygonF> subpaths = pathPolygonsPreferFill(pathSvgScene);
	for (const QPolygonF &p : subpaths) {
		if (p.size() >= 4 && p.first() == p.last()) {
			return true;
		}
	}
	return false;
}

void collectScanlineIntersections(const QPolygonF &polyClosed, double y, QVector<double> &xs) {
	if (polyClosed.size() < 2) {
		return;
	}
	const int n = polyClosed.size();
	for (int i = 0; i < n; ++i) {
		const QPointF a = polyClosed[i];
		const QPointF b = polyClosed[(i + 1) % n];
		const double y0 = a.y();
		const double y1 = b.y();
		if (std::abs(y1 - y0) < 1e-12) {
			continue;
		}
		const bool crosses = ((y0 < y && y1 >= y) || (y1 < y && y0 >= y));
		if (!crosses) {
			continue;
		}
		const double t = (y - y0) / (y1 - y0);
		const double x = a.x() + t * (b.x() - a.x());
		xs.push_back(x);
	}
}

void emitPathAsFillLaserWithSettings(QStringList &lines,
								const QPainterPath &pathSvgScene,
								const ViewBox &vb,
								const GcodeSettings &s,
								double rapid,
								double feed,
								int powerS,
								bool useM4,
								bool bidirectional,
									double hatchSpacingMm,
									bool gradientEnabled,
									double gradientStartS,
									double gradientEndS,
									bool emitPower,
									bool absolute,
									QPointF &curMm) {
	const QList<QPolygonF> fillPolysSvg = pathSvgScene.toFillPolygons();
	if (fillPolysSvg.isEmpty()) {
		return;
	}

	QVector<QPolygonF> fillPolysMm;
	fillPolysMm.reserve(fillPolysSvg.size());
	QRectF bounds;
	bool any = false;
	for (const QPolygonF &svgPoly : fillPolysSvg) {
		if (svgPoly.size() < 3) {
			continue;
		}
		QPolygonF mm;
		mm.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mm.push_back(svgToMachine(pSvg, vb, s));
		}
		fillPolysMm.push_back(mm);
		const QRectF b = mm.boundingRect();
		bounds = any ? (bounds | b) : b;
		any = true;
	}
	if (!any || !bounds.isValid()) {
		return;
	}

	const double angleDegRaw = s.fillScanAngleDeg;
	const double angleDeg = std::abs(angleDegRaw) < 1e-6 ? 0.0 : angleDegRaw;
	const double angRad = (angleDeg == 0.0) ? 0.0 : qDegreesToRadians(angleDeg);
	const QPointF rotCenter = bounds.center();
	auto rotPoint = [&](const QPointF &p, double ang) -> QPointF {
		const double ca = std::cos(ang);
		const double sa = std::sin(ang);
		const double x = p.x() - rotCenter.x();
		const double y = p.y() - rotCenter.y();
		return QPointF(x * ca - y * sa + rotCenter.x(), x * sa + y * ca + rotCenter.y());
	};

	QVector<QPolygonF> scanPolysMm = fillPolysMm;
	QRectF scanBounds = bounds;
	if (angRad != 0.0) {
		scanPolysMm.clear();
		scanPolysMm.reserve(fillPolysMm.size());
		scanBounds = QRectF();
		bool anyRot = false;
		for (const QPolygonF &poly : fillPolysMm) {
			QPolygonF rot;
			rot.reserve(poly.size());
			for (const QPointF &p : poly) {
				rot.push_back(rotPoint(p, angRad));
			}
			scanPolysMm.push_back(rot);
			const QRectF b = rot.boundingRect();
			scanBounds = anyRot ? (scanBounds | b) : b;
			anyRot = true;
		}
		if (!anyRot || !scanBounds.isValid()) {
			return;
		}
	}

	const double step = std::max(0.01, hatchSpacingMm);
	const double yMin = scanBounds.top();
	const double yMax = scanBounds.bottom();
	if (yMax - yMin < 1e-9) {
		return;
	}

	if (emitPower) {
		appendSpindleMode(lines, useM4, 0);
	}

	int rowIdx = 0;
	for (double y = yMin + step * 0.5; y <= yMax - step * 0.5 + 1e-9; y += step, ++rowIdx) {
		int rowPowerS = powerS;
		if (gradientEnabled) {
			const double t = (yMax - yMin > 1e-9) ? ((y - yMin) / (yMax - yMin)) : 0.0;
			const double raw = gradientStartS + (gradientEndS - gradientStartS) * t;
			rowPowerS = std::clamp((int)std::lround(raw), 0, 1000);
		}
		QVector<double> xs;
		xs.reserve(256);
		for (const QPolygonF &mmPoly : scanPolysMm) {
			collectScanlineIntersections(mmPoly, y, xs);
		}
		if (xs.size() < 2) {
			continue;
		}
		std::sort(xs.begin(), xs.end());
		if ((xs.size() % 2) == 1) {
			xs.pop_back();
		}

		const bool leftToRight = bidirectional ? ((rowIdx % 2) == 0) : true;
		if (!leftToRight) {
			std::reverse(xs.begin(), xs.end());
		}

		for (int i = 0; i + 1 < xs.size(); i += 2) {
			double x0 = xs[i];
			double x1 = xs[i + 1];
			QPointF a(x0, y);
			QPointF b(x1, y);
			if (angRad != 0.0) {
				a = rotPoint(a, -angRad);
				b = rotPoint(b, -angRad);
			}
			if (QLineF(a, b).length() < 1e-6) {
				continue;
			}
			appendMove(lines, curMm, a, rapid, absolute);
			if (emitPower) {
				appendCutLineWithS(lines, curMm, b, feed, rowPowerS, absolute);
				lines.push_back("S0");
			} else {
				appendCutLine(lines, curMm, b, feed, absolute);
			}
		}
	}

	if (emitPower) {
		lines.push_back("M5");
	}
}

void emitPathAsPolylinesSpindleWithSettings(QStringList &lines,
									 const QPainterPath &pathSvgScene,
									 const ViewBox &vb,
									 const GcodeSettings &s,
									 double rapid,
									 double feed,
									 double simplifyEps,
											 double kerfOffsetMm,
											 bool reverse,
											 bool absolute,
											 QPointF &curMm) {
	QList<QPolygonF> subpathsSvg = pathPolygonsPreferFill(pathSvgScene);
	if (reverse) {
		std::reverse(subpathsSvg.begin(), subpathsSvg.end());
	}
	QVector<QPolygonF> subpathsMm;
	subpathsMm.reserve(subpathsSvg.size());
	for (QPolygonF svgPoly : subpathsSvg) {
		if (reverse) {
			std::reverse(svgPoly.begin(), svgPoly.end());
		}
		QPolygonF mmPoly;
		mmPoly.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mmPoly.push_back(svgToMachine(pSvg, vb, s));
		}
		subpathsMm.push_back(mmPoly);
	}

	if (pathSvgScene.fillRule() == Qt::OddEvenFill) {
		QVector<QPolygonF> open;
		open.reserve(subpathsMm.size());
		for (const QPolygonF &p : subpathsMm) {
			const bool isClosed = (p.size() >= 4 && p.first() == p.last());
			if (!isClosed) open.push_back(p);
		}

		const QList<QPolygonF> fillPolysSvg = pathSvgScene.toFillPolygons();
		using namespace Clipper2Lib;
		constexpr double kScale = 10000.0;
		Paths64 subj;
		subj.reserve(fillPolysSvg.size());
		for (QPolygonF svgPoly : fillPolysSvg) {
			if (svgPoly.size() < 3) continue;
			QPolygonF mmPoly;
			mmPoly.reserve(svgPoly.size());
			for (const QPointF &pSvg : svgPoly) {
				mmPoly.push_back(svgToMachine(pSvg, vb, s));
			}
			if (mmPoly.size() >= 3 && mmPoly.first() != mmPoly.last()) {
				mmPoly.push_back(mmPoly.first());
			}
			if (mmPoly.size() < 4) continue;
			mmPoly.removeLast();
			Path64 path;
			path.reserve(mmPoly.size());
			for (const QPointF &pt : mmPoly) {
				path.push_back(Point64((int64_t)std::llround(pt.x() * kScale), (int64_t)std::llround(pt.y() * kScale)));
			}
			subj.push_back(std::move(path));
		}

		if (!subj.empty()) {
			Clipper64 cu;
			cu.AddSubject(subj);
			Paths64 solution;
			cu.Execute(ClipType::Union, FillRule::EvenOdd, solution);
			QVector<QPolygonF> normalized;
			normalized.reserve(int(solution.size()) + open.size());
			for (const Path64 &path : solution) {
				if (path.size() < 3) continue;
				QPolygonF poly;
				poly.reserve(int(path.size()) + 1);
				for (const Point64 &ip : path) {
					poly.push_back(QPointF(double(ip.x) / kScale, double(ip.y) / kScale));
				}
				poly.push_back(poly.first());
				normalized.push_back(std::move(poly));
			}
			for (const QPolygonF &p : open) {
				normalized.push_back(p);
			}
			if (!normalized.isEmpty()) {
				if (reverse) {
					std::reverse(normalized.begin(), normalized.end());
				}
				subpathsMm = std::move(normalized);
			}
		}
	}

	QVector<bool> isHole;
	isHole.resize(subpathsMm.size());
	for (int i = 0; i < subpathsMm.size(); ++i) {
		const QPolygonF &polyI = subpathsMm[i];
		const bool isClosedI = (polyI.size() >= 4 && polyI.first() == polyI.last());
		if (!isClosedI) { isHole[i] = false; continue; }
		QPointF testPt;
		if (!pointJustInsideClosedRing(polyI, testPt)) {
			testPt = polyI.boundingRect().center();
		}
		int containCount = 0;
		for (int j = 0; j < subpathsMm.size(); ++j) {
			if (j == i) continue;
			const QPolygonF &polyJ = subpathsMm[j];
			const bool isClosedJ = (polyJ.size() >= 4 && polyJ.first() == polyJ.last());
			if (!isClosedJ) continue;
			if (polyJ.containsPoint(testPt, Qt::OddEvenFill)) {
				++containCount;
			}
		}
		isHole[i] = ((containCount % 2) == 1);
	}

	for (int i = 0; i < subpathsMm.size(); ++i) {
		QPolygonF mmPoly = subpathsMm[i];
		double subKerf = 0.0;
		if (std::abs(kerfOffsetMm) > 1e-12 && mmPoly.size() >= 4 && mmPoly.first() == mmPoly.last()) {
			if (s.kerfMode == KerfMode::Outside) {
				subKerf = isHole[i] ? (-std::abs(kerfOffsetMm)) : (std::abs(kerfOffsetMm));
			} else if (s.kerfMode == KerfMode::Inside) {
				subKerf = isHole[i] ? (std::abs(kerfOffsetMm)) : (-std::abs(kerfOffsetMm));
			} else {
				subKerf = 0.0;
			}
			if (std::abs(subKerf) > 1e-12) {
				QPolygonF off = offsetClosedPolygonMiter(mmPoly, subKerf);
				if (!off.isEmpty()) {
					off.push_back(off.first());
					mmPoly = off;
				}
			}
		}
		const QPolygonF simplified = simplifyPolyline(mmPoly, simplifyEps);
		emitPolylineSpindleWithFeed(lines, simplified, rapid, feed, absolute, curMm);
	}
}

void emitCircleAsArcLaser(QStringList &lines,
						  const QPointF &centerMm,
						  double radiusMm,
						  double rapid,
						  double feed,
						  int powerS,
						  bool useM4,
						  bool emitPower,
						  bool absolute,
						  QPointF &curMm)
{
	if (radiusMm < 1e-9) return;

	// Start at the rightmost point of the circle (cx + r, cy).
	// For a full-circle G2: end == start, center offset I = -r, J = 0.
	const QPointF start(centerMm.x() + radiusMm, centerMm.y());
	appendMove(lines, curMm, start, rapid, absolute);

	if (emitPower)
		lines.push_back(QString(useM4 ? QStringLiteral("M4 S%1") : QStringLiteral("M3 S%1")).arg(powerS));

	if (absolute) {
		lines.push_back(QString("G2 X%1 Y%2 I%3 J0 F%4")
			.arg(fmt(start.x()), fmt(start.y()), fmt(-radiusMm), fmt(feed)));
	} else {
		// In relative mode: end == start means X0 Y0; I is offset to centre from current position.
		lines.push_back(QString("G2 X0 Y0 I%1 J0 F%2")
			.arg(fmt(-radiusMm), fmt(feed)));
	}
	curMm = start;

	if (emitPower)
		lines.push_back(QStringLiteral("M5"));
}

} // namespace laserapp
