// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include <QGraphicsItem>
#include <QPainterPath>
#include <QTransform>
#include <cmath>

QRect SvgView::selectionOverlayViewportRect() const {
	if (!structuredMode_ || tool_ != Tool::Select) {
		return QRect();
	}
	QRectF bounds;
	if (!selectionShapeBounds(bounds)) {
		return QRect();
	}

	const qreal px = sceneUnitsPerPixel();
	const qreal handleSizeScene = 14.0 * px;
	const qreal rotRadius = 6.5 * px;

	QRectF overlay = bounds;
	const auto pts = handlePointsForBounds(bounds);
	for (const auto &hp : pts) {
		const TransformHandle h = hp.first;
		const QPointF pt = hp.second;
		if (h == TransformHandle::Rotate) {
			overlay |= QRectF(pt.x() - rotRadius, pt.y() - rotRadius, 2.0 * rotRadius, 2.0 * rotRadius);
		} else {
			overlay |= handleRectAt(pt, handleSizeScene);
		}
	}

	int textIdx = -1;
	int circleIdx = -1;
	laserapp::TextItem *txt = selectedSingleTextItem(textIdx);
	if (!txt) {
		if (selectedTextAndCircle(textIdx, circleIdx) && textIdx >= 0 && textIdx < structuredItems_.size()) {
			txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[textIdx]);
		}
	}
	if (txt) {
		const QPointF bendPt = textBendHandleScenePoint(txt);
		overlay |= QRectF(bendPt.x() - rotRadius, bendPt.y() - rotRadius, 2.0 * rotRadius, 2.0 * rotRadius);
	}

	// Add a small safety margin (AA, pen width).
	overlay = overlay.adjusted(-2.0 * px, -2.0 * px, 2.0 * px, 2.0 * px);
	QRect vp = mapFromScene(overlay).boundingRect();
	return vp.adjusted(-2, -2, 2, 2);
}

static QPainterPath localPathForShape(const laserapp::SvgShape &shape) {
	QPainterPath local;
	switch (shape.type) {
		case laserapp::SvgShapeType::Path:
			local = shape.path;
			break;
		case laserapp::SvgShapeType::Polyline:
		case laserapp::SvgShapeType::Polygon: {
			if (!shape.points.isEmpty()) {
				local.moveTo(shape.points[0]);
				for (int i = 1; i < shape.points.size(); ++i) {
					local.lineTo(shape.points[i]);
				}
				if (shape.type == laserapp::SvgShapeType::Polygon) {
					local.closeSubpath();
				}
			}
			break;
		}
		case laserapp::SvgShapeType::Line:
			local.moveTo(shape.p1);
			local.lineTo(shape.p2);
			break;
		default:
			break;
	}
	return local;
}

bool pointToSegmentDistance(const QPointF &p, const QPointF &a, const QPointF &b, double &outDist, double &outT) {
	const QPointF ab = b - a;
	const double denom = (ab.x() * ab.x() + ab.y() * ab.y());
	if (denom <= 1e-12) {
		outT = 0.0;
		outDist = QLineF(p, a).length();
		return false;
	}
	const QPointF ap = p - a;
	double t = (ap.x() * ab.x() + ap.y() * ab.y()) / denom;
	if (t < 0.0) t = 0.0;
	if (t > 1.0) t = 1.0;
	const QPointF proj = a + ab * t;
	outT = t;
	outDist = QLineF(p, proj).length();
	return true;
}

void splitCubic(const QPointF &p0,
	const QPointF &p1,
	const QPointF &p2,
	const QPointF &p3,
	double t,
	QPointF &outLeftC1,
	QPointF &outLeftC2,
	QPointF &outMid,
	QPointF &outRightC1,
	QPointF &outRightC2) {
	const QPointF a = lerpPoint(p0, p1, t);
	const QPointF b = lerpPoint(p1, p2, t);
	const QPointF c = lerpPoint(p2, p3, t);
	const QPointF d = lerpPoint(a, b, t);
	const QPointF e = lerpPoint(b, c, t);
	const QPointF f = lerpPoint(d, e, t);
	outLeftC1 = a;
	outLeftC2 = d;
	outMid = f;
	outRightC1 = e;
	outRightC2 = c;
}

// Forward declaration (defined below, needed by fillet helpers)
bool pathPrevPointBeforeElement(const QVector<QPainterPath::Element> &elems, int elementIndex, QPointF &outPrev);

// ---- Fillet (corner rounding) helpers ----

static double cross2(const QPointF &a, const QPointF &b) {
	return a.x() * b.y() - a.y() * b.x();
}

static double vecLen(const QPointF &v) {
	return std::sqrt(v.x() * v.x() + v.y() * v.y());
}

static QPointF vecNorm(const QPointF &v) {
	const double len = vecLen(v);
	if (len < 1e-12) return QPointF(0, 0);
	return v / len;
}

static QPointF cubicPoint(const QPointF &p0, const QPointF &c1, const QPointF &c2, const QPointF &p3, double t) {
	const double u = 1.0 - t;
	return u * u * u * p0 + 3.0 * u * u * t * c1 + 3.0 * u * t * t * c2 + t * t * t * p3;
}

struct FilletSegInfo {
	QPointF anchor;
	// Incoming segment
	QPointF inPrev;           // start of incoming segment
	bool inIsCubic = false;
	QPointF inC1, inC2;       // cubic control points (incoming CurveToElement triplet)
	int inCubicStart = -1;    // element index of CurveToElement for incoming cubic
	double inLength = 0.0;
	// Outgoing segment
	QPointF outNext;          // end of outgoing segment
	bool outIsCubic = false;
	QPointF outC1, outC2;     // cubic control points (outgoing CurveToElement triplet)
	int outStart = -1;        // element index where outgoing segment begins
	double outLength = 0.0;
	// Tangent directions (unit vectors)
	QPointF tanIn;            // points toward anchor along incoming segment
	QPointF tanOut;           // points away from anchor along outgoing segment
	bool valid = false;
	// Closed-path wrap-around: outgoing wraps to first segment after MoveTo
	bool outgoingWraps = false;
	int wrapMoveToIdx = -1;
};

static FilletSegInfo classifyFilletAnchor(const QVector<QPainterPath::Element> &elems, int ei) {
	FilletSegInfo info;
	if (ei < 0 || ei >= elems.size()) return info;

	const auto &e = elems[ei];
	info.anchor = QPointF(e.x, e.y);

	// Determine if this element is a valid anchor (LineTo endpoint or cubic endpoint)
	bool isLineAnchor = (e.type == QPainterPath::LineToElement);
	bool isCubicAnchor = false;
	if (e.type == QPainterPath::CurveToDataElement && ei >= 2 &&
		elems[ei - 2].type == QPainterPath::CurveToElement) {
		isCubicAnchor = true;
	}
	if (!isLineAnchor && !isCubicAnchor) return info;

	// Find incoming segment info
	if (isCubicAnchor) {
		// Incoming is the cubic [ei-2, ei-1, ei]
		info.inCubicStart = ei - 2;
		info.inC1 = QPointF(elems[ei - 2].x, elems[ei - 2].y);
		info.inC2 = QPointF(elems[ei - 1].x, elems[ei - 1].y);
		info.inIsCubic = true;
		QPointF prev;
		if (!pathPrevPointBeforeElement(elems, ei - 2, prev)) return info;
		info.inPrev = prev;
		info.inLength = QLineF(prev, info.anchor).length(); // chord length approx
		// Tangent at t=1: direction from ctrl2 to endpoint
		QPointF tanDir = info.anchor - info.inC2;
		if (vecLen(tanDir) < 1e-9) tanDir = info.anchor - info.inC1;
		if (vecLen(tanDir) < 1e-9) tanDir = info.anchor - prev;
		info.tanIn = vecNorm(tanDir);
	} else {
		// Incoming is whatever ends at this LineTo
		QPointF prev;
		if (!pathPrevPointBeforeElement(elems, ei, prev)) return info;
		info.inPrev = prev;
		info.inIsCubic = false;
		info.inLength = QLineF(prev, info.anchor).length();
		info.tanIn = vecNorm(info.anchor - prev);
	}

	// Find outgoing segment info
	int nextEi = ei + 1;

	// Check for closed-path wrap-around: if we're at the last element (or next is a new MoveTo),
	// see if this subpath is closed (anchor position matches its MoveTo position).
	if (nextEi >= elems.size() || elems[nextEi].type == QPainterPath::MoveToElement) {
		// Find the MoveTo that starts this subpath
		int moveToIdx = -1;
		for (int k = ei; k >= 0; --k) {
			if (elems[k].type == QPainterPath::MoveToElement) {
				moveToIdx = k;
				break;
			}
		}
		if (moveToIdx < 0) return info;

		QPointF moveToPos(elems[moveToIdx].x, elems[moveToIdx].y);
		if (QLineF(info.anchor, moveToPos).length() > 0.5) return info; // not closed

		nextEi = moveToIdx + 1;
		if (nextEi >= elems.size() || elems[nextEi].type == QPainterPath::MoveToElement) return info;

		info.outgoingWraps = true;
		info.wrapMoveToIdx = moveToIdx;
	}

	const auto &ne = elems[nextEi];
	if (ne.type == QPainterPath::MoveToElement) return info; // new subpath, can't fillet

	if (ne.type == QPainterPath::LineToElement) {
		info.outStart = nextEi;
		info.outNext = QPointF(ne.x, ne.y);
		info.outIsCubic = false;
		info.outLength = QLineF(info.anchor, info.outNext).length();
		info.tanOut = vecNorm(info.outNext - info.anchor);
	} else if (ne.type == QPainterPath::CurveToElement && nextEi + 2 < elems.size()) {
		info.outStart = nextEi;
		info.outC1 = QPointF(ne.x, ne.y);
		info.outC2 = QPointF(elems[nextEi + 1].x, elems[nextEi + 1].y);
		info.outNext = QPointF(elems[nextEi + 2].x, elems[nextEi + 2].y);
		info.outIsCubic = true;
		info.outLength = QLineF(info.anchor, info.outNext).length(); // chord
		// Tangent at t=0: direction from anchor to ctrl1
		QPointF tanDir = info.outC1 - info.anchor;
		if (vecLen(tanDir) < 1e-9) tanDir = info.outC2 - info.anchor;
		if (vecLen(tanDir) < 1e-9) tanDir = info.outNext - info.anchor;
		info.tanOut = vecNorm(tanDir);
	} else {
		return info; // unsupported element type
	}

	// Validate tangent directions
	if (vecLen(info.tanIn) < 0.5 || vecLen(info.tanOut) < 0.5) return info;
	if (info.inLength < 1e-6 || info.outLength < 1e-6) return info;

	info.valid = true;
	return info;
}

struct FilletGeometry {
	QPointF T1, T2;  // tangent points
	QPointF C1, C2;  // cubic control points for the arc
	double usedRadius = 0.0;
	double trimDistIn = 0.0;
	double trimDistOut = 0.0;
};

static bool computeFilletGeometry(const FilletSegInfo &seg, double requestedRadius, FilletGeometry &out) {
	// Angle between incoming and outgoing
	const QPointF dirAway1 = -seg.tanIn; // direction away from anchor along incoming
	const QPointF dirAway2 = seg.tanOut; // direction away from anchor along outgoing
	const double dotVal = std::clamp(dirAway1.x() * dirAway2.x() + dirAway1.y() * dirAway2.y(), -1.0, 1.0);
	const double fullAngle = std::acos(dotVal);
	const double halfAngle = fullAngle / 2.0;

	// Reject collinear or nearly collinear segments
	if (halfAngle < 0.01 || halfAngle > M_PI - 0.01) return false;

	// Distance from anchor to tangent points
	double d = requestedRadius / std::tan(halfAngle);

	// Clamp to avoid exceeding segment lengths
	const double maxD = 0.95 * std::min(seg.inLength, seg.outLength);
	if (d > maxD) d = maxD;
	if (d < 1e-6) return false;

	const double R = d * std::tan(halfAngle);
	out.usedRadius = R;
	out.trimDistIn = d;
	out.trimDistOut = d;

	// Tangent points
	out.T1 = seg.anchor - seg.tanIn * d;  // back along incoming
	out.T2 = seg.anchor + seg.tanOut * d;  // forward along outgoing

	// Determine arc center side via cross product
	const double crossVal = cross2(seg.tanIn, seg.tanOut);
	QPointF perpIn;
	if (crossVal > 0) {
		perpIn = QPointF(-seg.tanIn.y(), seg.tanIn.x());
	} else {
		perpIn = QPointF(seg.tanIn.y(), -seg.tanIn.x());
	}
	const QPointF center = out.T1 + R * perpIn;

	// Arc sweep angle
	const double arcAngle = M_PI - fullAngle;

	// Cubic Bezier control points for circular arc approximation
	const double kappa = (4.0 / 3.0) * std::tan(arcAngle / 4.0);
	const double handleLen = kappa * R;

	// Tangent to arc at T1: perpendicular to radius, directed toward T2
	QPointF radial1 = out.T1 - center;
	QPointF arcTan1 = QPointF(-radial1.y(), radial1.x());
	if (arcTan1.x() * (out.T2.x() - out.T1.x()) + arcTan1.y() * (out.T2.y() - out.T1.y()) < 0)
		arcTan1 = -arcTan1;
	arcTan1 = vecNorm(arcTan1);

	// Tangent to arc at T2: perpendicular to radius, directed toward T1
	QPointF radial2 = out.T2 - center;
	QPointF arcTan2 = QPointF(-radial2.y(), radial2.x());
	if (arcTan2.x() * (out.T1.x() - out.T2.x()) + arcTan2.y() * (out.T1.y() - out.T2.y()) < 0)
		arcTan2 = -arcTan2;
	arcTan2 = vecNorm(arcTan2);

	out.C1 = out.T1 + handleLen * arcTan1;
	out.C2 = out.T2 + handleLen * arcTan2;

	return true;
}

bool applyFilletToElements(
	QVector<QPainterPath::Element> &elems,
	QSet<int> &smoothAnchors,
	int anchorEi,
	double radius,
	int &outNewSelectedHandle)
{
	const FilletSegInfo seg = classifyFilletAnchor(elems, anchorEi);
	if (!seg.valid) return false;

	FilletGeometry geo;
	if (!computeFilletGeometry(seg, radius, geo)) return false;

	// Build the fillet cubic elements
	QPainterPath::Element eC1;
	eC1.type = QPainterPath::CurveToElement;
	eC1.x = geo.C1.x(); eC1.y = geo.C1.y();
	QPainterPath::Element eC2;
	eC2.type = QPainterPath::CurveToDataElement;
	eC2.x = geo.C2.x(); eC2.y = geo.C2.y();
	QPainterPath::Element eEnd;
	eEnd.type = QPainterPath::CurveToDataElement;
	eEnd.x = geo.T2.x(); eEnd.y = geo.T2.y();

	// Determine element indices for incoming and outgoing segments
	int anchorIdx = anchorEi;

	if (!seg.inIsCubic && !seg.outIsCubic) {
		// Line-Line: anchor is a LineToElement
		// Change anchor endpoint to T1
		elems[anchorIdx].x = geo.T1.x();
		elems[anchorIdx].y = geo.T1.y();
		// Insert fillet cubic after anchor
		elems.insert(anchorIdx + 1, eC1);
		elems.insert(anchorIdx + 2, eC2);
		elems.insert(anchorIdx + 3, eEnd);
		// T1 anchor = anchorIdx (LineTo), T2 anchor = anchorIdx + 3
		smoothAnchors.clear();
		smoothAnchors.insert(anchorIdx);
		smoothAnchors.insert(anchorIdx + 3);
		outNewSelectedHandle = anchorIdx + 3;
	} else if (!seg.inIsCubic && seg.outIsCubic) {
		// Line-Curve: trim incoming line to T1, trim outgoing cubic
		elems[anchorIdx].x = geo.T1.x();
		elems[anchorIdx].y = geo.T1.y();
		// Trim outgoing cubic: find t where it's close to T2
		int outCi = seg.outStart; // CurveToElement index
		QPointF p0 = seg.anchor;
		QPointF p1 = seg.outC1;
		QPointF p2 = seg.outC2;
		QPointF p3 = seg.outNext;
		double tTrim = std::clamp(geo.trimDistOut / std::max(seg.outLength, 1e-6), 0.01, 0.99);
		// Refine with Newton iterations
		for (int iter = 0; iter < 4; ++iter) {
			QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
			QPointF diff = pt - geo.T2;
			double u = 1.0 - tTrim;
			QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
			double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
			if (denom < 1e-12) break;
			double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
			tTrim = std::clamp(tTrim - step, 0.01, 0.99);
		}
		QPointF lc1, lc2, mid, rc1, rc2;
		splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
		// Replace outgoing cubic with right half (starts at T2)
		elems[outCi].x = rc1.x(); elems[outCi].y = rc1.y();
		elems[outCi + 1].x = rc2.x(); elems[outCi + 1].y = rc2.y();
		// endpoint stays the same (p3)
		// Insert fillet cubic between T1 and T2
		elems.insert(anchorIdx + 1, eC1);
		elems.insert(anchorIdx + 2, eC2);
		elems.insert(anchorIdx + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorIdx);
		smoothAnchors.insert(anchorIdx + 3);
		outNewSelectedHandle = anchorIdx + 3;
	} else if (seg.inIsCubic && !seg.outIsCubic) {
		// Curve-Line: trim incoming cubic, insert fillet
		int inCi = seg.inCubicStart; // CurveToElement index
		QPointF p0 = seg.inPrev;
		QPointF p1 = seg.inC1;
		QPointF p2 = seg.inC2;
		QPointF p3 = seg.anchor;
		double tTrim = std::clamp(1.0 - geo.trimDistIn / std::max(seg.inLength, 1e-6), 0.01, 0.99);
		for (int iter = 0; iter < 4; ++iter) {
			QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
			QPointF diff = pt - geo.T1;
			double u = 1.0 - tTrim;
			QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
			double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
			if (denom < 1e-12) break;
			double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
			tTrim = std::clamp(tTrim - step, 0.01, 0.99);
		}
		QPointF lc1, lc2, mid, rc1, rc2;
		splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
		// Replace incoming cubic with left half (ends at T1)
		elems[inCi].x = lc1.x(); elems[inCi].y = lc1.y();         // ctrl1
		elems[inCi + 1].x = lc2.x(); elems[inCi + 1].y = lc2.y(); // ctrl2
		elems[inCi + 2].x = mid.x(); elems[inCi + 2].y = mid.y(); // endpoint = T1
		// The anchor (inCi + 2) is the new T1 endpoint
		// Insert fillet cubic after it, remove old outgoing start point (the original LineTo anchor)
		// Actually the original anchor is at anchorEi which is inCi + 2
		// Outgoing LineTo is at anchorEi + 1
		// Insert fillet cubic between T1 (at anchorEi) and T2 (before outgoing LineTo)
		elems.insert(anchorEi + 1, eC1);
		elems.insert(anchorEi + 2, eC2);
		elems.insert(anchorEi + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorEi);     // T1
		smoothAnchors.insert(anchorEi + 3); // T2
		outNewSelectedHandle = anchorEi + 3;
	} else {
		// Curve-Curve: trim both cubics, insert fillet
		// Trim incoming cubic
		int inCi = seg.inCubicStart;
		{
			QPointF p0 = seg.inPrev, p1 = seg.inC1, p2 = seg.inC2, p3 = seg.anchor;
			double tTrim = std::clamp(1.0 - geo.trimDistIn / std::max(seg.inLength, 1e-6), 0.01, 0.99);
			for (int iter = 0; iter < 4; ++iter) {
				QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
				QPointF diff = pt - geo.T1;
				double u = 1.0 - tTrim;
				QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
				double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
				if (denom < 1e-12) break;
				double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
				tTrim = std::clamp(tTrim - step, 0.01, 0.99);
			}
			QPointF lc1, lc2, mid, rc1, rc2;
			splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
			elems[inCi].x = lc1.x(); elems[inCi].y = lc1.y();
			elems[inCi + 1].x = lc2.x(); elems[inCi + 1].y = lc2.y();
			elems[inCi + 2].x = mid.x(); elems[inCi + 2].y = mid.y();
		}
		// Trim outgoing cubic
		int outCi = seg.outStart;
		{
			QPointF p0 = seg.anchor, p1 = seg.outC1, p2 = seg.outC2, p3 = seg.outNext;
			double tTrim = std::clamp(geo.trimDistOut / std::max(seg.outLength, 1e-6), 0.01, 0.99);
			for (int iter = 0; iter < 4; ++iter) {
				QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
				QPointF diff = pt - geo.T2;
				double u = 1.0 - tTrim;
				QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
				double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
				if (denom < 1e-12) break;
				double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
				tTrim = std::clamp(tTrim - step, 0.01, 0.99);
			}
			QPointF lc1, lc2, mid, rc1, rc2;
			splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
			elems[outCi].x = rc1.x(); elems[outCi].y = rc1.y();
			elems[outCi + 1].x = rc2.x(); elems[outCi + 1].y = rc2.y();
		}
		// Insert fillet between anchorEi (now T1) and outgoing cubic (still at same indices)
		elems.insert(anchorEi + 1, eC1);
		elems.insert(anchorEi + 2, eC2);
		elems.insert(anchorEi + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorEi);
		smoothAnchors.insert(anchorEi + 3);
		outNewSelectedHandle = anchorEi + 3;
	}

	// If the outgoing wraps around to the start of the subpath (closed-path last corner),
	// update the MoveTo to T2 so the path correctly closes through the fillet arc.
	if (seg.outgoingWraps && seg.wrapMoveToIdx >= 0) {
		elems[seg.wrapMoveToIdx].x = geo.T2.x();
		elems[seg.wrapMoveToIdx].y = geo.T2.y();
	}

	return true;
}

bool pathPrevPointBeforeElement(const QVector<QPainterPath::Element> &elems, int elementIndex, QPointF &outPrev) {
	if (elementIndex <= 0 || elementIndex >= elems.size()) {
		return false;
	}
	QPointF cur(0, 0);
	bool hasCur = false;
	int i = 0;
	while (i < elems.size()) {
		if (i == elementIndex) {
			if (!hasCur) return false;
			outPrev = cur;
			return true;
		}
		const auto e = elems[i];
		if (e.type == QPainterPath::MoveToElement) {
			cur = QPointF(e.x, e.y);
			hasCur = true;
			++i;
			continue;
		}
		if (!hasCur) {
			cur = QPointF(e.x, e.y);
			hasCur = true;
		}
		if (e.type == QPainterPath::LineToElement) {
			cur = QPointF(e.x, e.y);
			++i;
			continue;
		}
		if (e.type == QPainterPath::CurveToElement) {
			if (i + 2 >= elems.size()) {
				++i;
				continue;
			}
			cur = QPointF(elems[i + 2].x, elems[i + 2].y);
			i += 3;
			continue;
		}
		// CurveToDataElement is consumed by CurveToElement parsing.
		++i;
	}
	return false;
}

void SvgView::applyNodeEditedShapeToItem(const laserapp::SvgShape &shape) {
	if (nodeShapeIndex_ < 0 || nodeShapeIndex_ >= structuredItems_.size()) {
		qWarning() << "applyNodeEditedShapeToItem: invalid nodeShapeIndex_" << nodeShapeIndex_;
		return;
	}
	auto *base = structuredItems_[nodeShapeIndex_];
	if (!base) {
		qWarning() << "applyNodeEditedShapeToItem: null item at index" << nodeShapeIndex_;
		return;
	}
	auto *sh = dynamic_cast<laserapp::ShapeItem *>(base);
	if (!sh) {
		return;
	}
	QPainterPath local = localPathForShape(shape);
	if (local.isEmpty()) {
		qWarning() << "applyNodeEditedShapeToItem: localPathForShape returned empty path";
		return;
	}
	sh->setPath(local);
	sh->setTransform(shape.transform);
	sh->setPos(shape.translate);
}

void SvgView::clearNodeHandles() {
	for (QGraphicsItem *it : nodeHandleItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	for (QGraphicsItem *it : nodeHelperItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	nodeHandleItems_.clear();
	nodeHelperItems_.clear();
	nodeHandleIndex_.clear();
	nodeSegmentHandleIndex_.clear();
	nodePathElements_.clear();
	nodeSmoothAnchorElements_.clear();
	nodeShapeIndex_ = -1;
	nodeActiveHandle_ = -1;
	nodeSelectedHandle_ = -1;
	nodeActiveSegmentElement_ = -1;
	nodeDraggingSegment_ = false;
	nodeDragging_ = false;
	nodeDirty_ = false;
	nodeEditPendingCommit_ = false;
}

static bool shapeSupportsNodeEdit(const laserapp::SvgShape &shape) {
	switch (shape.type) {
		case laserapp::SvgShapeType::Path:
		case laserapp::SvgShapeType::Polyline:
		case laserapp::SvgShapeType::Polygon:
		case laserapp::SvgShapeType::Line:
			return true;
		default:
			return false;
	}
}

static bool shapeConvertibleToPathForNodeEdit(const laserapp::SvgShape &shape) {
	// Everything except images should be node-editable; for non-path primitives we convert to Path.
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
		case laserapp::SvgShapeType::Circle:
		case laserapp::SvgShapeType::Ellipse:
		case laserapp::SvgShapeType::Text:
			return true;
		default:
			return false;
	}
}

static QPainterPath textShapeToPath(const laserapp::SvgShape &shape) {
	QPainterPath out;
	if (shape.text.trimmed().isEmpty()) {
		return out;
	}
	QFont font;
	if (!shape.fontFamily.trimmed().isEmpty()) {
		font.setFamily(shape.fontFamily.trimmed());
	}
	font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);
	font.setBold(shape.fontBold);
	font.setItalic(shape.fontItalic);
	if (std::abs(shape.letterSpacing) > 1e-9) {
		font.setLetterSpacing(QFont::AbsoluteSpacing, shape.letterSpacing);
	}

	const double R = shape.textArcRadius;
	if (qFuzzyIsNull(R)) {
		const QStringList lines = shape.text.split('\n');
		QFontMetricsF fm(font);
		const double lh = (shape.lineHeight > 1e-9) ? shape.lineHeight : fm.height();
		int row = 0;
		for (const QString &line : lines) {
			if (shape.textVertical) {
				for (qsizetype ci = 0; ci < line.size(); ++ci) {
					const QString ch = line.mid(ci, 1);
					out.addText(shape.p1.x(), shape.p1.y() + (row * lh), font, ch);
					row++;
				}
				row++;
				continue;
			}
			double dx = 0.0;
			const double w = fm.horizontalAdvance(line);
			if (shape.textAlign == laserapp::TextAlign::Center) {
				dx = -w * 0.5;
			} else if (shape.textAlign == laserapp::TextAlign::Right) {
				dx = -w;
			}
			out.addText(shape.p1.x() + dx, shape.p1.y() + row * lh, font, line);
			row++;
		}
		if (shape.textWeldEnabled) {
			out = out.simplified();
		}
		return out;
	}

	QPointF center;
	if (shape.hasTextArcCenter) {
		center = shape.textArcCenter;
	} else {
		center = QPointF(shape.p1.x(), shape.p1.y() + R);
	}

	QFontMetricsF fm(font);
	double s = 0.0;
	const double startTheta = -M_PI_2;
	const QString arcText = shape.text.split('\n').join(" ");
	for (qsizetype i = 0; i < arcText.size(); ++i) {
		const QString ch = arcText.mid(i, 1);
		const double adv = fm.horizontalAdvance(ch);
		const double midS = s + adv * 0.5;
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
			out.addPath(tr.map(glyph));
		}
		s += adv;
	}
	if (shape.textWeldEnabled) {
		out = out.simplified();
	}
	return out;
}

static bool convertShapeToPathForNodeEdit(laserapp::SvgShape &shape) {
	if (shape.type == laserapp::SvgShapeType::Image) {
		return false;
	}
	if (shape.type == laserapp::SvgShapeType::Path) {
		return true;
	}
	QPainterPath p;
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
			// Guard against invalid rect
			if (!shape.rect.isValid() || shape.rect.isEmpty()) {
				return false;
			}
			p.addRect(shape.rect);
			break;
		case laserapp::SvgShapeType::Circle: {
			const qreal r = shape.rect.width();
			// Guard against invalid radius
			if (r <= 0.0 || !std::isfinite(r)) {
				return false;
			}
			p.addEllipse(shape.p1, r, r);
			break;
		}
		case laserapp::SvgShapeType::Ellipse:
			// Guard against invalid dimensions
			if (shape.rect.width() <= 0.0 || shape.rect.height() <= 0.0
				|| !std::isfinite(shape.rect.width()) || !std::isfinite(shape.rect.height())) {
				return false;
			}
			p.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case laserapp::SvgShapeType::Text:
			p = textShapeToPath(shape);
			break;
		default:
			return false;
	}
	if (p.isEmpty()) {
		return false;
	}
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = p;
	shape.points.clear();
	// Clear text-specific fields after conversion.
	shape.text.clear();
	shape.fontFamily.clear();
	shape.fontSize = 0.0;
	shape.textArcRadius = 0.0;
	shape.hasTextArcCenter = false;
	shape.textArcCenter = QPointF(0, 0);
	return true;
}

QPainterPath buildPathFromElements(const QVector<QPainterPath::Element> &elems) {
	QPainterPath out;
	int i = 0;
	while (i < elems.size()) {
		const QPainterPath::Element e = elems[i];
		switch (e.type) {
			case QPainterPath::MoveToElement:
				out.moveTo(e.x, e.y);
				++i;
				break;
			case QPainterPath::LineToElement:
				out.lineTo(e.x, e.y);
				++i;
				break;
			case QPainterPath::CurveToElement: {
				if (i + 2 >= elems.size()) {
					++i;
					break;
				}
				const QPainterPath::Element c1 = elems[i];
				const QPainterPath::Element c2 = elems[i + 1];
				const QPainterPath::Element end = elems[i + 2];
				out.cubicTo(QPointF(c1.x, c1.y), QPointF(c2.x, c2.y), QPointF(end.x, end.y));
				i += 3;
				break;
			}
			case QPainterPath::CurveToDataElement:
				// Data elements are consumed by CurveToElement parsing.
				++i;
				break;
		}
	}
	return out;
}

void SvgView::rebuildNodePreview() {
	// v2 behavior updates the actual shape item live; no separate preview.
	clearExternalPreview();
}

void SvgView::updateNodeHandles() {
	if (nodeDragging_) {
		return;
	}
	if (!structuredMode_ || tool_ != Tool::EditNodes) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}
	if (!hasStructuredDocCache_ || structuredDocCache_.shapes.isEmpty()) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}

	const QVector<int> sel = selectedShapeIndices();

	if (sel.size() != 1) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}
	const int idx = sel[0];

	if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}

	laserapp::SvgShape shape = structuredDocCache_.shapes[idx];

	if (!shapeSupportsNodeEdit(shape)) {
		if (shapeConvertibleToPathForNodeEdit(shape)) {
			// Try to convert to path - if it fails, just exit cleanly
			if (!convertShapeToPathForNodeEdit(shape)) {
				   qWarning() << "updateNodeHandles: convertShapeToPathForNodeEdit failed for shape type" << (int)shape.type;
				   clearNodeHandles();
				   clearExternalPreview();
				   // Explicit status bar error feedback
				   if (parentWidget()) {
					   QWidget *pw = parentWidget();
					   QMainWindow *mw = qobject_cast<QMainWindow *>(pw);
					   if (mw && mw->statusBar()) {
						   mw->statusBar()->showMessage(QStringLiteral("Cannot convert shape to editable path. Node editing unavailable for this object."), 5000);
					   }
				   }
				   return;
			}
			// Update cache immediately so handles can appear right away.
			structuredDocCache_.shapes[idx] = shape;

			// Set nodeShapeIndex_ and related state BEFORE calling applyNodeEditedShapeToItem
			// so that the validation checks pass
			nodeShapeIndex_ = idx;
			nodeShapeStart_ = shape;
			nodeShapeEdited_ = shape;
			nodeDirty_ = false;
			nodeSmoothAnchorElements_.clear();

			// If this is already a ShapeItem (rect/circle/ellipse), update it live. Text will rebuild on commit.
			applyNodeEditedShapeToItem(shape);

			// Mark the conversion as needing to be committed when node editing is done.
			// Don't commit immediately because it triggers a full document rebuild which
			// would invalidate the scene while we're still setting up node editing.
			nodeEditPendingCommit_ = true;
		} else {
			clearNodeHandles();
			clearExternalPreview();
			return;
		}
	}


	if (nodeShapeIndex_ != idx) {
		flushPendingNodeCommit();
		clearNodeHandles();
		nodeShapeIndex_ = idx;
		// Double-check the index is still valid after conversion
		if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
			qWarning() << "updateNodeHandles: index out of range after conversion" << idx;
			nodeShapeIndex_ = -1;
			return;
		}
		nodeShapeStart_ = structuredDocCache_.shapes[idx];
		nodeShapeEdited_ = structuredDocCache_.shapes[idx];
		nodeDirty_ = false;
		nodeSmoothAnchorElements_.clear();
	}

	// Preserve pending commit flag if it was set during conversion above
	const bool hadPendingCommit = nodeEditPendingCommit_;

	// (Re)build handle graphics, but preserve selection state.
	const int prevSelected = nodeSelectedHandle_;
	for (QGraphicsItem *it : nodeHandleItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	for (QGraphicsItem *it : nodeHelperItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	nodeHandleItems_.clear();
	nodeHelperItems_.clear();
	nodeHandleIndex_.clear();
	nodeSegmentHandleIndex_.clear();
	nodePathElements_.clear();
	nodeActiveHandle_ = -1;
	nodeDirty_ = false;
	nodeSelectedHandle_ = prevSelected;

	// Final bounds check before accessing shape data
	if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
		qWarning() << "updateNodeHandles: index out of range before accessing shapeForHandles" << idx;
		clearNodeHandles();
		return;
	}

	const laserapp::SvgShape shapeForHandles = structuredDocCache_.shapes[idx];
	nodeShapeIndex_ = idx;
	nodeShapeStart_ = shapeForHandles;
	nodeShapeEdited_ = shapeForHandles;

	// Restore pending commit flag if it was set during conversion
	if (hadPendingCommit) {
		nodeEditPendingCommit_ = true;
	}

	const qreal px = sceneUnitsPerPixel();
	const qreal rAnchor = 5.0 * px;
	const qreal rCtrl = 4.0 * px;
	const qreal rSeg = 3.5 * px;
	QPen helperPen(QColor(0, 120, 215, 190), 0.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	helperPen.setCosmetic(true);
	auto lerp = [](const QPointF &a, const QPointF &b, double t) {
		return QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t);
	};
	auto cubicPoint = [&](const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3, double t) {
		const QPointF p01 = lerp(p0, p1, t);
		const QPointF p12 = lerp(p1, p2, t);
		const QPointF p23 = lerp(p2, p3, t);
		const QPointF p012 = lerp(p01, p12, t);
		const QPointF p123 = lerp(p12, p23, t);
		return lerp(p012, p123, t);
	};

	auto makeAnchor = [&](const QPointF &scenePos, int handleIdx) {
		const bool selected = (handleIdx == nodeSelectedHandle_);
		const bool smooth = nodeSmoothAnchorElements_.contains(handleIdx);
		auto *e = new QGraphicsEllipseItem(QRectF(-rAnchor, -rAnchor, 2 * rAnchor, 2 * rAnchor));
		e->setBrush(QBrush(selected ? QColor(0, 200, 220) : (smooth ? QColor(225, 255, 255) : QColor(255, 255, 255))));
		e->setPen(QPen(QColor(0, 120, 215), selected ? (1.5 * px) : 0.0));
		e->setPos(scenePos);
		e->setZValue(1e9 + 10);
		e->setFlag(QGraphicsItem::ItemIsSelectable, false);
		e->setFlag(QGraphicsItem::ItemIsMovable, false);
		e->setAcceptedMouseButtons(Qt::LeftButton);
		scene_.addItem(e);
		nodeHandleItems_.push_back(e);
		nodeHandleIndex_.insert(e, handleIdx);
	};
	
	auto makeControl = [&](const QPointF &scenePos, int handleIdx) {
		const bool selected = (handleIdx == nodeSelectedHandle_);
		auto *r = new QGraphicsRectItem(QRectF(-rCtrl, -rCtrl, 2 * rCtrl, 2 * rCtrl));
		r->setBrush(QBrush(selected ? QColor(255, 255, 255) : QColor(0, 200, 220)));
		r->setPen(QPen(QColor(0, 120, 215), selected ? (1.5 * px) : 0.0));
		r->setPos(scenePos);
		r->setZValue(1e9 + 10);
		r->setFlag(QGraphicsItem::ItemIsSelectable, false);
		r->setFlag(QGraphicsItem::ItemIsMovable, false);
		r->setAcceptedMouseButtons(Qt::LeftButton);
		scene_.addItem(r);
		nodeHandleItems_.push_back(r);
		nodeHandleIndex_.insert(r, handleIdx);
	};

	int handleCounter = 0;
	if (shapeForHandles.type == laserapp::SvgShapeType::Path) {
		// Guard against empty or invalid paths
		if (shapeForHandles.path.elementCount() == 0) {
			clearNodeHandles();
			clearExternalPreview();
			return;
		}

		nodePathElements_.clear();
		nodePathElements_.reserve(shapeForHandles.path.elementCount());
		for (int i = 0; i < shapeForHandles.path.elementCount(); ++i) {
			nodePathElements_.push_back(shapeForHandles.path.elementAt(i));
		}

		// Helper visuals (tangent lines + segment mid handles).
		for (int i = 0; i < nodePathElements_.size(); ++i) {
			const QPainterPath::Element e = nodePathElements_[i];
			if (e.type == QPainterPath::CurveToElement) {
				if (i + 2 < nodePathElements_.size()
					&& nodePathElements_[i + 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[i + 2].type == QPainterPath::CurveToDataElement
					&& i - 1 >= 0) {
					const QPointF startLocal(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
					const QPointF c1Local(nodePathElements_[i].x, nodePathElements_[i].y);
					const QPointF c2Local(nodePathElements_[i + 1].x, nodePathElements_[i + 1].y);
					const QPointF endLocal(nodePathElements_[i + 2].x, nodePathElements_[i + 2].y);
					const QPointF startScene = shapeLocalToScenePoint(shapeForHandles, startLocal);
					const QPointF c1Scene = shapeLocalToScenePoint(shapeForHandles, c1Local);
					const QPointF c2Scene = shapeLocalToScenePoint(shapeForHandles, c2Local);
					const QPointF endScene = shapeLocalToScenePoint(shapeForHandles, endLocal);

					auto *l1 = new QGraphicsLineItem(QLineF(startScene, c1Scene));
					l1->setPen(helperPen);
					l1->setZValue(1e9 + 5);
					l1->setAcceptedMouseButtons(Qt::NoButton);
					scene_.addItem(l1);
					nodeHelperItems_.push_back(l1);

					auto *l2 = new QGraphicsLineItem(QLineF(endScene, c2Scene));
					l2->setPen(helperPen);
					l2->setZValue(1e9 + 5);
					l2->setAcceptedMouseButtons(Qt::NoButton);
					scene_.addItem(l2);
					nodeHelperItems_.push_back(l2);
				}
			}
			if (e.type == QPainterPath::CurveToElement) {
				if (i + 2 < nodePathElements_.size()
					&& nodePathElements_[i + 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[i + 2].type == QPainterPath::CurveToDataElement
					&& i - 1 >= 0) {
					const QPointF p0(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
					const QPointF p1(nodePathElements_[i].x, nodePathElements_[i].y);
					const QPointF p2(nodePathElements_[i + 1].x, nodePathElements_[i + 1].y);
					const QPointF p3(nodePathElements_[i + 2].x, nodePathElements_[i + 2].y);
					const QPointF midLocal = cubicPoint(p0, p1, p2, p3, 0.5);
					const QPointF midScene = shapeLocalToScenePoint(shapeForHandles, midLocal);
					auto *seg = new QGraphicsEllipseItem(QRectF(-rSeg, -rSeg, 2 * rSeg, 2 * rSeg));
					seg->setBrush(QBrush(QColor(220, 220, 220)));
					seg->setPen(QPen(QColor(0, 120, 215), 0.0));
					seg->setPos(midScene);
					seg->setZValue(1e9 + 8);
					seg->setFlag(QGraphicsItem::ItemIsSelectable, false);
					seg->setFlag(QGraphicsItem::ItemIsMovable, false);
					seg->setAcceptedMouseButtons(Qt::LeftButton);
					scene_.addItem(seg);
					nodeHelperItems_.push_back(seg);
					nodeSegmentHandleIndex_.insert(seg, i);
				}
			}
			if (e.type == QPainterPath::LineToElement && i - 1 >= 0) {
				const QPointF aLocal(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
				const QPointF bLocal(nodePathElements_[i].x, nodePathElements_[i].y);
				const QPointF midLocal = (aLocal + bLocal) * 0.5;
				const QPointF midScene = shapeLocalToScenePoint(shapeForHandles, midLocal);
				auto *seg = new QGraphicsEllipseItem(QRectF(-rSeg, -rSeg, 2 * rSeg, 2 * rSeg));
				seg->setBrush(QBrush(QColor(220, 220, 220)));
				seg->setPen(QPen(QColor(0, 120, 215), 0.0));
				seg->setPos(midScene);
				seg->setZValue(1e9 + 8);
				seg->setFlag(QGraphicsItem::ItemIsSelectable, false);
				seg->setFlag(QGraphicsItem::ItemIsMovable, false);
				seg->setAcceptedMouseButtons(Qt::LeftButton);
				scene_.addItem(seg);
				nodeHelperItems_.push_back(seg);
				nodeSegmentHandleIndex_.insert(seg, i);
			}
		}

		for (int i = 0; i < nodePathElements_.size(); ++i) {
			const QPainterPath::Element e = nodePathElements_[i];
			const QPointF localPos(e.x, e.y);
			const QPointF scenePos = shapeLocalToScenePoint(shapeForHandles, localPos);
			if (e.type == QPainterPath::CurveToElement || e.type == QPainterPath::CurveToDataElement) {
				// Distinguish control handles vs end anchors by position in the cubic triplet.
				// For CurveToElement: control1
				// For CurveToDataElement: control2 (i-? ) and end (i)
				// We treat the last element in a cubic triplet (i%3==2 relative) as an anchor.
				bool isAnchor = false;
				if (e.type == QPainterPath::CurveToDataElement) {
					// If previous element is CurveToDataElement and two back is CurveToElement, this is the end anchor.
					if (i >= 2 && nodePathElements_[i - 2].type == QPainterPath::CurveToElement) {
						isAnchor = true;
					}
				}
				if (isAnchor) {
					makeAnchor(scenePos, handleCounter++);
				} else {
					makeControl(scenePos, handleCounter++);
				}
			} else {
				// MoveTo/LineTo anchors.
				makeAnchor(scenePos, handleCounter++);
			}
		}
	} else if (shapeForHandles.type == laserapp::SvgShapeType::Polyline || shapeForHandles.type == laserapp::SvgShapeType::Polygon) {
		for (int i = 0; i < shapeForHandles.points.size(); ++i) {
			const QPointF scenePos = shapeLocalToScenePoint(shapeForHandles, shapeForHandles.points[i]);
			makeAnchor(scenePos, handleCounter++);
		}
	} else if (shapeForHandles.type == laserapp::SvgShapeType::Line) {
		makeAnchor(shapeLocalToScenePoint(shapeForHandles, shapeForHandles.p1), handleCounter++);
		makeAnchor(shapeLocalToScenePoint(shapeForHandles, shapeForHandles.p2), handleCounter++);
	}

	clearExternalPreview();
	if (!nodeHandleItems_.isEmpty()) {
		const int maxIdx = nodeHandleItems_.size() - 1;
		if (nodeSelectedHandle_ > maxIdx) nodeSelectedHandle_ = maxIdx;
	} else {
		nodeSelectedHandle_ = -1;
	}

	// Notify about the current selected handle type for status bar feedback.
	if (onNodeHandleSelected) {
		if (nodeSelectedHandle_ < 0) {
			onNodeHandleSelected(-1, false, false);
		} else {
			bool isAnchor = true;
			bool isSmooth = false;
			if (!nodePathElements_.isEmpty() && nodeSelectedHandle_ < nodePathElements_.size()) {
				const auto &e = nodePathElements_[nodeSelectedHandle_];
				if (e.type == QPainterPath::CurveToElement) {
					isAnchor = false; // First bezier control point.
				} else if (e.type == QPainterPath::CurveToDataElement) {
					// End anchor of cubic triplet iff [idx-2] is CurveToElement.
					if (nodeSelectedHandle_ >= 2
						&& nodePathElements_[nodeSelectedHandle_ - 2].type == QPainterPath::CurveToElement) {
						isAnchor = true; // End anchor.
					} else {
						isAnchor = false; // Second control point.
					}
				}
				if (isAnchor)
					isSmooth = nodeSmoothAnchorElements_.contains(nodeSelectedHandle_);
			}
			onNodeHandleSelected(nodeSelectedHandle_, isAnchor, isSmooth);
		}
	}
}

bool SvgView::beginNodeDrag(const QPointF &scenePos) {
	if (!structuredMode_ || tool_ != Tool::EditNodes || !hasStructuredDocCache_) {
		return false;
	}
	QGraphicsItem *hit = scene_.itemAt(scenePos, viewportTransform());
	if (!hit) {
		const qreal tol = 6.0 * sceneUnitsPerPixel();
		QGraphicsItem *best = nullptr;
		qreal bestDist = 1e18;
		for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
			QGraphicsItem *h = it.key();
			if (!h) continue;
			const qreal d = QLineF(scenePos, h->scenePos()).length();
			if (d <= tol && d < bestDist) {
				bestDist = d;
				best = h;
			}
		}
		for (auto it = nodeSegmentHandleIndex_.constBegin(); it != nodeSegmentHandleIndex_.constEnd(); ++it) {
			QGraphicsItem *h = it.key();
			if (!h) continue;
			const qreal d = QLineF(scenePos, h->scenePos()).length();
			if (d <= tol && d < bestDist) {
				bestDist = d;
				best = h;
			}
		}
		hit = best;
	}
	if (!hit) {
		return false;
	}
	if (nodeHandleIndex_.contains(hit)) {
		nodeActiveHandle_ = nodeHandleIndex_.value(hit);
		nodeSelectedHandle_ = nodeActiveHandle_;
		nodeDraggingSegment_ = false;
		nodeActiveSegmentElement_ = -1;
		nodeDragging_ = true;
		nodeDirty_ = false;
	} else if (nodeSegmentHandleIndex_.contains(hit)) {
		nodeActiveHandle_ = -1;
		nodeActiveSegmentElement_ = nodeSegmentHandleIndex_.value(hit);
		nodeSelectedHandle_ = nodeActiveSegmentElement_;
		nodeDraggingSegment_ = true;
		nodeDragging_ = true;
		nodeDirty_ = false;
	} else {
		return false;
	}
	// Start from current cached shape.
	if (nodeShapeIndex_ >= 0 && nodeShapeIndex_ < structuredDocCache_.shapes.size()) {
		nodeShapeStart_ = structuredDocCache_.shapes[nodeShapeIndex_];
		nodeShapeEdited_ = nodeShapeStart_;
	} else {
		// Shape index is stale — abort drag.
		nodeDragging_ = false;
		return false;
	}
	nodeSnapDiagValid_ = false;
	clearExternalPreview();
	return true;
}

void SvgView::updateNodeDrag(const QPointF &scenePosIn) {
	if (!nodeDragging_ || nodeShapeIndex_ < 0 || !hasStructuredDocCache_) {
		return;
	}
	if (nodeShapeIndex_ >= structuredDocCache_.shapes.size()) {
		return;
	}
	laserapp::SvgShape shape = nodeShapeEdited_;
	QPointF scenePos = scenePosIn;
	if (snapDiagnosticsEnabled_) {
		nodeSnapDiagValid_ = true;
		nodeSnapDiagIn_ = scenePosIn;
		nodeSnapDiagOut_ = scenePosIn;
		nodeSnapDiagUsedWeld_ = false;
		nodeSnapDiagPointObj_ = false;
		nodeSnapDiagXObj_ = false;
		nodeSnapDiagYObj_ = false;
		nodeSnapDiagXGrid_ = false;
		nodeSnapDiagYGrid_ = false;
	}
	// NOTE: Grid visibility (gridEnabled_) is not the same as snapping.
	// Snap-to-grid is controlled by snapEnabled_ and respects Alt/Shift/Ctrl modifiers.
	if (snapEnabled_) {
		const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
		if (!mods.testFlag(Qt::AltModifier)) {
			const qreal step = (gridStep_ > 0) ? gridStep_ : 1.0;
			scenePos.setX(qRound(scenePos.x() / step) * step);
			scenePos.setY(qRound(scenePos.y() / step) * step);
		}
	}

	// Welding (node snap): when dragging an anchor, snap to nearby anchors.
	auto isPathAnchorElementIndex = [&](int elementIndex) -> bool {
		if (elementIndex < 0 || elementIndex >= nodePathElements_.size()) return false;
		const auto t = nodePathElements_[elementIndex].type;
		if (t == QPainterPath::MoveToElement || t == QPainterPath::LineToElement) return true;
		if (t == QPainterPath::CurveToDataElement) {
			// End anchor of a cubic is the 2nd data element (i-2 is CurveToElement).
			return (elementIndex >= 2 && nodePathElements_[elementIndex - 2].type == QPainterPath::CurveToElement);
		}
		return false;
	};

	auto tryWeldSnapScenePos = [&](const QPointF &currentScenePos) -> QPointF {
		const qreal tol = 6.0 * sceneUnitsPerPixel();
		QPointF best = currentScenePos;
		qreal bestDist = tol;
		if (shape.type == laserapp::SvgShapeType::Path) {
			for (int i = 0; i < nodePathElements_.size(); ++i) {
				if (i == nodeActiveHandle_) continue;
				if (!isPathAnchorElementIndex(i)) continue;
				const QPointF local(nodePathElements_[i].x, nodePathElements_[i].y);
				const QPointF cand = shapeLocalToScenePoint(shape, local);
				const qreal d = QLineF(currentScenePos, cand).length();
				if (d < bestDist) {
					bestDist = d;
					best = cand;
				}
			}
		} else if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon) {
			for (int i = 0; i < shape.points.size(); ++i) {
				if (i == nodeActiveHandle_) continue;
				const QPointF cand = shapeLocalToScenePoint(shape, shape.points[i]);
				const qreal d = QLineF(currentScenePos, cand).length();
				if (d < bestDist) {
					bestDist = d;
					best = cand;
				}
			}
		} else if (shape.type == laserapp::SvgShapeType::Line) {
			const QPointF p1s = shapeLocalToScenePoint(shape, shape.p1);
			const QPointF p2s = shapeLocalToScenePoint(shape, shape.p2);
			if (nodeActiveHandle_ == 0) {
				const qreal d = QLineF(currentScenePos, p2s).length();
				if (d < bestDist) best = p2s;
			} else if (nodeActiveHandle_ == 1) {
				const qreal d = QLineF(currentScenePos, p1s).length();
				if (d < bestDist) best = p1s;
			}
		}
		return best;
	};
	// Apply weld snap only for anchor drags (not control handles or segment bending).
	if (!nodeDraggingSegment_) {
		bool isAnchorDrag = false;
		if (shape.type == laserapp::SvgShapeType::Path) {
			isAnchorDrag = isPathAnchorElementIndex(nodeActiveHandle_);
		} else if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon || shape.type == laserapp::SvgShapeType::Line) {
			isAnchorDrag = (nodeActiveHandle_ >= 0);
		}
		if (isAnchorDrag) {
			// Allow snapping to other shapes + snap-to-grid using the same rules as other tools.
			// Ignore our own shape while object-snapping.
			const QPointF beforeSnap = scenePos;
			const QPointF afterSnap = snapScenePoint(scenePos, nodeShapeIndex_);
			const QPointF afterWeld = tryWeldSnapScenePos(afterSnap);
			scenePos = afterWeld;
			if (snapDiagnosticsEnabled_) {
				nodeSnapDiagOut_ = scenePos;
				nodeSnapDiagUsedWeld_ = (afterWeld != afterSnap);
				// Capture the most recent snapScenePoint() decision flags.
				nodeSnapDiagPointObj_ = snapDiagPointObj_;
				nodeSnapDiagXObj_ = snapDiagXObj_;
				nodeSnapDiagYObj_ = snapDiagYObj_;
				nodeSnapDiagXGrid_ = snapDiagXGrid_;
				nodeSnapDiagYGrid_ = snapDiagYGrid_;
				// If snapping did nothing, keep these false.
				if (afterSnap == beforeSnap) {
					nodeSnapDiagPointObj_ = false;
					nodeSnapDiagXObj_ = false;
					nodeSnapDiagYObj_ = false;
					nodeSnapDiagXGrid_ = false;
					nodeSnapDiagYGrid_ = false;
				}
				if (viewport()) viewport()->update();
			}
		}
	}

	QPointF local;
	if (!shapeSceneToLocalPoint(shape, scenePos, local)) {
		return;
	}

	// Segment drag: bend a straight segment into a Bezier by creating/adjusting control points.
	if (nodeDraggingSegment_ && shape.type == laserapp::SvgShapeType::Path) {
		const int ei = nodeActiveSegmentElement_;
		if (ei <= 0 || ei >= nodePathElements_.size()) {
			return;
		}
		if (nodePathElements_[ei].type != QPainterPath::LineToElement && nodePathElements_[ei].type != QPainterPath::CurveToElement) {
			return;
		}
		const QPointF a(nodePathElements_[ei - 1].x, nodePathElements_[ei - 1].y);
		QPointF b;
		if (nodePathElements_[ei].type == QPainterPath::LineToElement) {
			b = QPointF(nodePathElements_[ei].x, nodePathElements_[ei].y);
		} else {
			// Already a curve: end point is (ei+2).
			if (ei + 2 >= nodePathElements_.size()) return;
			b = QPointF(nodePathElements_[ei + 2].x, nodePathElements_[ei + 2].y);
		}
		auto lerp = [](const QPointF &a, const QPointF &b, double t) {
			return QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t);
		};
		auto cubicPoint = [&](const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3, double t) {
			const QPointF p01 = lerp(p0, p1, t);
			const QPointF p12 = lerp(p1, p2, t);
			const QPointF p23 = lerp(p2, p3, t);
			const QPointF p012 = lerp(p01, p12, t);
			const QPointF p123 = lerp(p12, p23, t);
			return lerp(p012, p123, t);
		};
		QPointF mid;
		if (nodePathElements_[ei].type == QPainterPath::CurveToElement) {
			const QPointF p0 = a;
			const QPointF p1(nodePathElements_[ei].x, nodePathElements_[ei].y);
			const QPointF p2(nodePathElements_[ei + 1].x, nodePathElements_[ei + 1].y);
			const QPointF p3 = b;
			mid = cubicPoint(p0, p1, p2, p3, 0.5);
		} else {
			mid = (a + b) * 0.5;
		}
		const QPointF delta = (local - mid);
		const QPointF c1 = a + (b - a) * (1.0 / 3.0) + delta;
		const QPointF c2 = a + (b - a) * (2.0 / 3.0) + delta;

		if (nodePathElements_[ei].type == QPainterPath::LineToElement) {
			// Replace LineTo with CurveTo + 2 data elements.
			QPainterPath::Element endEl = nodePathElements_[ei];
			endEl.type = QPainterPath::CurveToDataElement;
			QPainterPath::Element c2El;
			c2El.type = QPainterPath::CurveToDataElement;
			c2El.x = c2.x();
			c2El.y = c2.y();
			nodePathElements_[ei].type = QPainterPath::CurveToElement;
			nodePathElements_[ei].x = c1.x();
			nodePathElements_[ei].y = c1.y();
			nodePathElements_.insert(ei + 1, c2El);
			nodePathElements_.insert(ei + 2, endEl);

			// Indices shifted — reset smooth set and mark new curve anchors.
			nodeSmoothAnchorElements_.clear();
			const int startAnchor = ei - 1;
			const int endAnchor = ei + 2;
			if (startAnchor >= 0) nodeSmoothAnchorElements_.insert(startAnchor);
			if (endAnchor >= 0 && endAnchor < nodePathElements_.size()) nodeSmoothAnchorElements_.insert(endAnchor);
		} else {
			// Update existing cubic's control points.
			if (ei + 1 >= nodePathElements_.size()) return;
			// “Pull” curve by moving both control points.
			nodePathElements_[ei].x += delta.x();
			nodePathElements_[ei].y += delta.y();
			nodePathElements_[ei + 1].x += delta.x();
			nodePathElements_[ei + 1].y += delta.y();
		}

		// Move the segment handle item with the cursor for immediate feedback.
		for (auto it = nodeSegmentHandleIndex_.constBegin(); it != nodeSegmentHandleIndex_.constEnd(); ++it) {
			if (it.value() == nodeActiveSegmentElement_ && it.key()) {
				it.key()->setPos(scenePos);
				break;
			}
		}

		shape.path = buildPathFromElements(nodePathElements_);
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}

	// Move the active handle item with the cursor for immediate feedback.
	for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
		if (it.value() == nodeActiveHandle_ && it.key()) {
			it.key()->setPos(scenePos);
			break;
		}
	}

	// Update geometry based on shape type.
	if (shape.type == laserapp::SvgShapeType::Path) {
		// Map handle index -> element index (1:1 with our handle creation order).
		if (nodeActiveHandle_ < 0 || nodeActiveHandle_ >= nodePathElements_.size()) {
			return;
		}
		// Update our cached elements and rebuild the painter path.
		nodePathElements_[nodeActiveHandle_].x = local.x();
		nodePathElements_[nodeActiveHandle_].y = local.y();

		// Smooth node behavior: mirror the opposite handle across the anchor.
		const int moved = nodeActiveHandle_;
		const auto movedType = nodePathElements_[moved].type;
		if (movedType == QPainterPath::CurveToElement) {
			// Moving control1 of a cubic: mirror the previous segment's control2 about the shared start anchor.
			const int anchorIdx = moved - 1;
			if (anchorIdx >= 0 && nodeSmoothAnchorElements_.contains(anchorIdx)) {
				// Previous segment is cubic if this anchor is a cubic end (CurveToDataElement with CurveToElement two back).
				if (anchorIdx >= 2
					&& nodePathElements_[anchorIdx].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[anchorIdx - 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[anchorIdx - 2].type == QPainterPath::CurveToElement) {
					const QPointF anchor(nodePathElements_[anchorIdx].x, nodePathElements_[anchorIdx].y);
					const QPointF movedPt(local.x(), local.y());
					const QPointF mirrored = anchor * 2.0 - movedPt;
					const int otherHandle = anchorIdx - 1; // previous control2
					nodePathElements_[otherHandle].x = mirrored.x();
					nodePathElements_[otherHandle].y = mirrored.y();
					// Move the other handle item for immediate feedback.
					for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
						if (it.value() == otherHandle && it.key()) {
							it.key()->setPos(shapeLocalToScenePoint(shape, mirrored));
							break;
						}
					}
				}
			}
		} else if (movedType == QPainterPath::CurveToDataElement) {
			// Could be control2 of a cubic; if so, mirror the next segment's control1 about the shared end anchor.
			if (moved - 1 >= 0
				&& nodePathElements_[moved - 1].type == QPainterPath::CurveToElement
				&& moved + 1 < nodePathElements_.size()
				&& nodePathElements_[moved + 1].type == QPainterPath::CurveToDataElement) {
				const int anchorIdx = moved + 1; // end anchor
				if (nodeSmoothAnchorElements_.contains(anchorIdx)) {
					const int nextStart = anchorIdx + 1;
					if (nextStart < nodePathElements_.size() && nodePathElements_[nextStart].type == QPainterPath::CurveToElement) {
						const QPointF anchor(nodePathElements_[anchorIdx].x, nodePathElements_[anchorIdx].y);
						const QPointF movedPt(local.x(), local.y());
						const QPointF mirrored = anchor * 2.0 - movedPt;
						const int otherHandle = nextStart; // next control1
						nodePathElements_[otherHandle].x = mirrored.x();
						nodePathElements_[otherHandle].y = mirrored.y();
						for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
							if (it.value() == otherHandle && it.key()) {
								it.key()->setPos(shapeLocalToScenePoint(shape, mirrored));
								break;
							}
						}
					}
				}
			}
		}

		shape.path = buildPathFromElements(nodePathElements_);
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
	if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon) {
		if (nodeActiveHandle_ < 0 || nodeActiveHandle_ >= shape.points.size()) {
			return;
		}
		shape.points[nodeActiveHandle_] = local;
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
	if (shape.type == laserapp::SvgShapeType::Line) {
		if (nodeActiveHandle_ == 0) {
			shape.p1 = local;
		} else if (nodeActiveHandle_ == 1) {
			shape.p2 = local;
		} else {
			return;
		}
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
}

void SvgView::endNodeDrag(bool commit) {
	if (!nodeDragging_) {
		return;
	}
	const int idx = nodeShapeIndex_;
	const bool dirty = nodeDirty_;
	const laserapp::SvgShape edited = nodeShapeEdited_;
	nodeDragging_ = false;
	nodeSnapDiagValid_ = false;
	nodeActiveHandle_ = -1;
	nodeDirty_ = false;
	clearExternalPreview();
	if (!commit && dirty) {
		// Revert the live-edited item.
		applyNodeEditedShapeToItem(nodeShapeStart_);
		updateNodeHandles();
		return;
	}
	if (commit && dirty && idx >= 0 && hasStructuredDocCache_ && idx < structuredDocCache_.shapes.size()) {
		// Update cache and scene item in-place — no full scene rebuild.
		structuredDocCache_.shapes[idx] = edited;
		applyNodeEditedShapeToItem(edited);
		nodeEditPendingCommit_ = true;
		// Defer handle rebuild so it happens after the mouse release event returns.
		// Rebuilding handles synchronously inside endNodeDrag has never been done
		// and causes crashes (scene items deleted during event processing).
		if (tool_ == Tool::EditNodes) {
			QTimer::singleShot(0, this, &SvgView::updateNodeHandles);
		}
		return;
	}
	if (tool_ == Tool::EditNodes) {
		updateNodeHandles();
	}
}

void SvgView::flushPendingNodeCommit() {
	if (!nodeEditPendingCommit_) {
		return;
	}
	nodeEditPendingCommit_ = false;
	const int idx = nodeShapeIndex_;
	if (idx < 0 || !hasStructuredDocCache_ || idx >= structuredDocCache_.shapes.size()) {
		return;
	}
	auto cb = onShapeEdited;
	if (!cb) {
		return;
	}
	const laserapp::SvgShape edited = structuredDocCache_.shapes[idx];
	cb(idx, edited, QString("Edit Nodes"));
}

