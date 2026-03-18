// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Fillet (corner rounding) helpers, shape conversion utilities, and path
// building extracted from svg_view_node_edit.cpp to keep files under 1000 lines.

#include "pch.h"
#include "svg_view_internal.h"
#include "main_helpers.h"
#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QSet>
#include <QStringList>
#include <QTransform>
#include <QVector>
#include <cmath>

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

// ---- Shape conversion utilities ----

bool shapeSupportsNodeEdit(const laserapp::SvgShape &shape) {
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

bool shapeConvertibleToPathForNodeEdit(const laserapp::SvgShape &shape) {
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
			out = main_helpers::safeSimplify(out);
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
		out = main_helpers::safeSimplify(out);
	}
	return out;
}

bool convertShapeToPathForNodeEdit(laserapp::SvgShape &shape) {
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

// ---- Path element building ----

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
