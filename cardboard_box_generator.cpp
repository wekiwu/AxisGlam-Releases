// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "cardboard_box_generator.h"

#include <algorithm>
#include <cmath>

#include <QtCore/QPointF>
#include <QtGui/QPainterPath>

namespace {

static double clampPos(double v, double minV) {
	if (!std::isfinite(v)) return minV;
	return std::max(minV, v);
}

static double clampRange(double v, double minV, double maxV) {
	if (!std::isfinite(v)) return minV;
	return std::clamp(v, minV, maxV);
}

static void pathAddSegment(QPainterPath &p, const QPointF &a, const QPointF &b) {
	p.moveTo(a);
	p.lineTo(b);
}

static laserapp::SvgShape makePathShape(const QPainterPath &path, double strokeWidthMm) {
	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.path = path;
	s.style.fillNone = true;
	s.style.fill = Qt::transparent;
	s.style.strokeWidth = strokeWidthMm;
	return s;
}

static laserapp::SvgShape makeTextShape(const QString &text, const QPointF &pos, double fontSizeMm) {
	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Text;
	s.text = text;
	s.p1 = pos;
	s.fontSize = fontSizeMm;
	return s;
}

static laserapp::SvgShape buildFluteArrow(const QRectF &bounds, cardboard::FluteDirection dir);

struct SegmentLayout {
	// x positions for the strip: [0]=left edge, [1]=glue fold, [2]=panel1 end, ...
	QVector<double> x;
	double bodyTopY = 0.0;
	double bodyBottomY = 0.0;
	// top/bottom flap extensions for each segment (glue + 4 panels): size 5.
	QVector<double> topExt;
	QVector<double> botExt;
};

struct MailerLayout {
	// Base is at (0,0)..(L,W)
	double baseL = 0.0;
	double baseW = 0.0;
	// Wall depths
	double backWallH = 0.0;
	double frontWallH = 0.0;
	double sideWallH = 0.0;
	double lidClear = 0.0;
	double tuckFlap = 0.0;
	double dustFlap = 0.0;
	QRectF bounds;
};

struct TrayLayout {
	double baseL = 0.0;
	double baseW = 0.0;
	double wallH = 0.0;
	double cornerRelief = 0.0;
	QPointF origin;
	QRectF bounds;
};

static double resolveFoldAllowance(const cardboard::Params &p) {
	if (p.foldAllowanceMm > 1e-9) return p.foldAllowanceMm;
	return std::max(0.0, p.materialThicknessMm);
}

static double resolveAuto(double v, double fallback) {
	if (v > 1e-9) return v;
	return std::max(0.0, fallback);
}

static QRectF padBounds(const QRectF &r, double pad) {
	QRectF out = r;
	out.adjust(-pad, -pad, pad, pad);
	return out;
}

static void adjustDimsForMode(const cardboard::Params &p, double &lenScoreMm, double &widScoreMm, double &hScoreMm) {
	const double t = std::max(0.0, p.materialThicknessMm);
	const double a = resolveFoldAllowance(p);
	// These are intentionally simple heuristics that users can tune with foldAllowanceMm.
	//
	// Score-to-score meaning: distance between adjacent score lines in the flat net.
	// We treat the user's desired dims as either internal or external, then map to score-to-score.
	if (p.dimMode == cardboard::DimensionMode::Internal) {
		lenScoreMm = p.lengthMm + a;
		widScoreMm = p.widthMm + a;
		hScoreMm = p.heightMm + 0.0; // height typically needs less compensation for RSC; leave tunable via UI later
	} else {
		// external -> approximate score-to-score smaller by allowance
		lenScoreMm = p.lengthMm - a;
		widScoreMm = p.widthMm - a;
		hScoreMm = p.heightMm;
	}
	// Avoid invalid negatives.
	lenScoreMm = clampPos(lenScoreMm, 1.0);
	widScoreMm = clampPos(widScoreMm, 1.0);
	hScoreMm = clampPos(hScoreMm, 1.0);
	(void)t;
}

static void resolveFlapLengths(const cardboard::Params &p, double lenScoreMm, double widScoreMm, double &majorFlapMm, double &minorFlapMm) {
	// Major flaps live on length panels, and usually close across half the width.
	// Minor flaps live on width panels, and usually close across half the length.
	if (p.flaps.autoSize) {
		majorFlapMm = 0.5 * widScoreMm;
		minorFlapMm = 0.5 * lenScoreMm;
	} else {
		majorFlapMm = p.flaps.majorLenMm;
		minorFlapMm = p.flaps.minorLenMm;
	}
	majorFlapMm = clampRange(majorFlapMm, 0.0, 20000.0);
	minorFlapMm = clampRange(minorFlapMm, 0.0, 20000.0);

	const double gap = clampRange(p.flaps.gapMm, 0.0, 50.0);
	// Split the gap across opposing flaps by shortening each flap.
	majorFlapMm = std::max(0.0, majorFlapMm - 0.5 * gap);
	minorFlapMm = std::max(0.0, minorFlapMm - 0.5 * gap);
}

static void resolveFlapLengthsUsing(const cardboard::Params &p, const cardboard::FlapParams &fp, double lenScoreMm, double widScoreMm, double &majorFlapMm, double &minorFlapMm) {
	// Auto sizing heuristics (classic RSC behavior)
	if (fp.autoSize) {
		majorFlapMm = 0.5 * widScoreMm;
		minorFlapMm = 0.5 * lenScoreMm;
	} else {
		majorFlapMm = clampRange(fp.majorLenMm, 0.0, 1e9);
		minorFlapMm = clampRange(fp.minorLenMm, 0.0, 1e9);
	}
	const double gap = clampRange(fp.gapMm, 0.0, 50.0);
	majorFlapMm = std::max(0.0, majorFlapMm - 0.5 * gap);
	minorFlapMm = std::max(0.0, minorFlapMm - 0.5 * gap);
	// Full overlap is handled at the layout level (style-specific).
	(void)p;
}

static SegmentLayout buildRscLikeLayout(const cardboard::Params &p, double lenScoreMm, double widScoreMm, double hScoreMm) {
	SegmentLayout layout;
	layout.bodyTopY = 0.0;
	layout.bodyBottomY = hScoreMm;
	layout.x.resize(6);
	layout.topExt = QVector<double>(5, 0.0);
	layout.botExt = QVector<double>(5, 0.0);

	const double glue = clampRange(p.glueFlapMm, 1.0, 500.0);
	layout.x[0] = 0.0;
	layout.x[1] = glue;
	layout.x[2] = glue + lenScoreMm;
	layout.x[3] = layout.x[2] + widScoreMm;
	layout.x[4] = layout.x[3] + lenScoreMm;
	layout.x[5] = layout.x[4] + widScoreMm;

	// Decide flap sizing for each end.
	cardboard::FlapParams topFp = p.separateEndFlaps ? p.topFlaps : p.flaps;
	cardboard::FlapParams botFp = p.separateEndFlaps ? p.bottomFlaps : p.flaps;
	if (p.separateEndFlaps) {
		// If caller forgot to initialize, fall back to shared values.
		if (topFp.majorLenMm == 0.0 && topFp.minorLenMm == 0.0 && topFp.gapMm == 0.0 && !topFp.autoSize) topFp = p.flaps;
		if (botFp.majorLenMm == 0.0 && botFp.minorLenMm == 0.0 && botFp.gapMm == 0.0 && !botFp.autoSize) botFp = p.flaps;
	}

	double topMajor = 0.0, topMinor = 0.0;
	double botMajor = 0.0, botMinor = 0.0;
	if (p.style == cardboard::BoxStyle::FullOverlap0203) {
		const double topGap = clampRange(topFp.gapMm, 0.0, 50.0);
		const double botGap = clampRange(botFp.gapMm, 0.0, 50.0);
		topMajor = std::max(0.0, widScoreMm - 0.5 * topGap);
		topMinor = std::max(0.0, lenScoreMm - 0.5 * topGap);
		botMajor = std::max(0.0, widScoreMm - 0.5 * botGap);
		botMinor = std::max(0.0, lenScoreMm - 0.5 * botGap);
	} else {
		resolveFlapLengthsUsing(p, topFp, lenScoreMm, widScoreMm, topMajor, topMinor);
		resolveFlapLengthsUsing(p, botFp, lenScoreMm, widScoreMm, botMajor, botMinor);
	}

	// segment index: 0=glue, 1=panel L, 2=panel W, 3=panel L, 4=panel W
	layout.topExt[0] = 0.0;
	layout.botExt[0] = 0.0;
	if (p.includeTopFlaps) {
		layout.topExt[1] = topMajor;
		layout.topExt[2] = topMinor;
		layout.topExt[3] = topMajor;
		layout.topExt[4] = topMinor;
	}
	if (p.includeBottomFlaps) {
		layout.botExt[1] = botMajor;
		layout.botExt[2] = botMinor;
		layout.botExt[3] = botMajor;
		layout.botExt[4] = botMinor;
	}

	return layout;
}

static MailerLayout buildMailerLayout(const cardboard::Params &p, double lenScoreMm, double widScoreMm, double hScoreMm) {
	MailerLayout m;
	m.baseL = lenScoreMm;
	m.baseW = widScoreMm;
	const double hb = resolveAuto(p.mailer.backWallMm, hScoreMm);
	const double hs = p.mailer.includeSideWalls ? resolveAuto(p.mailer.sideWallMm, hScoreMm) : 0.0;
	const double hf = p.mailer.includeFrontWall ? resolveAuto(p.mailer.frontWallMm, hScoreMm) : 0.0;
	m.backWallH = clampRange(hb, 0.0, 1e9);
	m.sideWallH = clampRange(hs, 0.0, 1e9);
	m.frontWallH = clampRange(hf, 0.0, 1e9);
	const double t = std::max(0.0, p.materialThicknessMm);
	m.lidClear = resolveAuto(p.mailer.lidClearanceMm, t);
	m.tuckFlap = resolveAuto(p.mailer.tuckFlapMm, 0.60 * hScoreMm);
	m.dustFlap = resolveAuto(p.mailer.dustFlapMm, 0.60 * hScoreMm);

	// Net extents:
	// X: baseL + two side dust flaps (on left/right walls at the lid side)
	// Y: lid+tuck above + base + front wall below
	// We'll keep it simple: no extra beyond left/right walls by default; dust flaps expand sideways from the side walls.
	const double minX = -m.sideWallH - m.dustFlap;
	const double maxX = m.baseL + m.sideWallH + m.dustFlap;
	const double minY = -(m.backWallH + (p.mailer.includeLid ? (m.baseW + m.lidClear + m.tuckFlap) : 0.0));
	const double maxY = m.baseW + m.frontWallH;
	m.bounds = QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
	return m;
}

static TrayLayout buildTrayLayout(const cardboard::Params &p, double lenScoreMm, double widScoreMm, double hScoreMm, const QPointF &origin) {
	TrayLayout t;
	t.baseL = lenScoreMm;
	t.baseW = widScoreMm;
	t.wallH = hScoreMm;
	t.origin = origin;
	const double cr = resolveAuto(p.tray.cornerReliefMm, std::max(0.0, p.materialThicknessMm));
	t.cornerRelief = clampRange(cr, 0.0, std::min({ lenScoreMm, widScoreMm, hScoreMm }));
	const double minX = origin.x() - t.wallH;
	const double maxX = origin.x() + t.baseL + t.wallH;
	const double minY = origin.y() - t.wallH;
	const double maxY = origin.y() + t.baseW + t.wallH;
	// Corners are relieved so the exact outer boundary is inset at the corners.
	t.bounds = QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
	return t;
}

static QPainterPath buildCutPath(const SegmentLayout &layout) {
	QPainterPath cut;
	// Horizontal outer edges (top and bottom) for each segment.
	// Segment i uses x[i]..x[i+1].
	for (int i = 0; i < 5; ++i) {
		const double x0 = layout.x[i];
		const double x1 = layout.x[i + 1];
		const double topY = layout.bodyTopY - layout.topExt[i];
		const double botY = layout.bodyBottomY + layout.botExt[i];
		pathAddSegment(cut, QPointF(x0, topY), QPointF(x1, topY));
		pathAddSegment(cut, QPointF(x0, botY), QPointF(x1, botY));
	}

	// Outer left edge (glue has no flaps)
	pathAddSegment(cut, QPointF(layout.x[0], layout.bodyTopY), QPointF(layout.x[0], layout.bodyBottomY));
	// Outer right edge (panel 4 has flaps)
	pathAddSegment(cut,
		QPointF(layout.x[5], layout.bodyTopY - layout.topExt[4]),
		QPointF(layout.x[5], layout.bodyBottomY + layout.botExt[4]));

	// Vertical cuts at each boundary between segments to form slit cuts between flaps
	// and the stepped outer boundary where flap heights differ.
	for (int b = 1; b <= 4; ++b) {
		const double x = layout.x[b];
		const double topL = layout.topExt[b - 1];
		const double topR = layout.topExt[b];
		const double botL = layout.botExt[b - 1];
		const double botR = layout.botExt[b];

		// TOP region: slits exist wherever both adjacent segments have a top flap.
		const double minTop = std::min(topL, topR);
		const double maxTop = std::max(topL, topR);
		if (minTop > 1e-9) {
			// Flap separation slit: from fold line up to the smaller flap height.
			pathAddSegment(cut, QPointF(x, layout.bodyTopY), QPointF(x, layout.bodyTopY - minTop));
		}
		if (maxTop > minTop + 1e-9) {
			// Exposed outer vertical edge for the taller flap (step).
			pathAddSegment(cut, QPointF(x, layout.bodyTopY - minTop), QPointF(x, layout.bodyTopY - maxTop));
		} else if (maxTop > 1e-9 && minTop <= 1e-9) {
			// Glue-to-flap boundary: outer edge from fold line up to flap height.
			pathAddSegment(cut, QPointF(x, layout.bodyTopY), QPointF(x, layout.bodyTopY - maxTop));
		}

		// BOTTOM region: analogous, but below bodyBottomY.
		const double minBot = std::min(botL, botR);
		const double maxBot = std::max(botL, botR);
		if (minBot > 1e-9) {
			pathAddSegment(cut, QPointF(x, layout.bodyBottomY), QPointF(x, layout.bodyBottomY + minBot));
		}
		if (maxBot > minBot + 1e-9) {
			pathAddSegment(cut, QPointF(x, layout.bodyBottomY + minBot), QPointF(x, layout.bodyBottomY + maxBot));
		} else if (maxBot > 1e-9 && minBot <= 1e-9) {
			pathAddSegment(cut, QPointF(x, layout.bodyBottomY), QPointF(x, layout.bodyBottomY + maxBot));
		}
	}

	return cut;
}

static QPainterPath buildScorePath(const SegmentLayout &layout) {
	QPainterPath score;
	// Vertical fold lines between panels, only across the body height.
	for (int b = 1; b <= 4; ++b) {
		pathAddSegment(score, QPointF(layout.x[b], layout.bodyTopY), QPointF(layout.x[b], layout.bodyBottomY));
	}
	// Horizontal fold lines between body and flaps.
	// Only across the 4 panels (not the glue flap).
	for (int i = 1; i <= 4; ++i) {
		pathAddSegment(score, QPointF(layout.x[i], layout.bodyTopY), QPointF(layout.x[i + 1], layout.bodyTopY));
		pathAddSegment(score, QPointF(layout.x[i], layout.bodyBottomY), QPointF(layout.x[i + 1], layout.bodyBottomY));
	}
	return score;
}

static QRectF computeBounds(const SegmentLayout &layout) {
	double minX = layout.x.first();
	double maxX = layout.x.last();
	double minY = layout.bodyTopY;
	double maxY = layout.bodyBottomY;
	for (int i = 0; i < 5; ++i) {
		minY = std::min(minY, layout.bodyTopY - layout.topExt[i]);
		maxY = std::max(maxY, layout.bodyBottomY + layout.botExt[i]);
	}
	return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

static QVector<laserapp::SvgShape> buildLabels(const SegmentLayout &layout, double lenScoreMm, double widScoreMm, double hScoreMm, bool includeTopBottom) {
	QVector<laserapp::SvgShape> out;
	(void)includeTopBottom;

	const double font = std::clamp(std::min({ lenScoreMm, widScoreMm, hScoreMm }) * 0.10, 4.5, 10.0);
	const double margin = std::max(2.0, font);
	// Body segment centers.
	auto centerOf = [&](int segIdx) -> QPointF {
		const double cx = 0.5 * (layout.x[segIdx] + layout.x[segIdx + 1]);
		const double cy = 0.5 * (layout.bodyTopY + layout.bodyBottomY);
		return QPointF(cx, cy);
	};

	out.push_back(makeTextShape(QStringLiteral("Glue"), centerOf(0) + QPointF(-margin, 0.0), font));
	out.push_back(makeTextShape(QStringLiteral("Front"), centerOf(1) + QPointF(-margin, 0.0), font));
	out.push_back(makeTextShape(QStringLiteral("Side"), centerOf(2) + QPointF(-margin, 0.0), font));
	out.push_back(makeTextShape(QStringLiteral("Back"), centerOf(3) + QPointF(-margin, 0.0), font));
	out.push_back(makeTextShape(QStringLiteral("Side"), centerOf(4) + QPointF(-margin, 0.0), font));

	return out;
}

static QVector<laserapp::SvgShape> buildMailerLabels(const MailerLayout &m, bool includeFluteArrow, cardboard::FluteDirection dir) {
	QVector<laserapp::SvgShape> out;
	const double font = std::clamp(std::min({ m.baseL, m.baseW, std::max({ m.backWallH, m.frontWallH, m.sideWallH }) }) * 0.10, 4.5, 10.0);
	out.push_back(makeTextShape(QStringLiteral("Base"), QPointF(0.5 * m.baseL - font, 0.5 * m.baseW), font));
	if (m.backWallH > 1e-9) {
		out.push_back(makeTextShape(QStringLiteral("Back"), QPointF(0.5 * m.baseL - font, -0.5 * m.backWallH), font));
	}
	if (m.frontWallH > 1e-9) {
		out.push_back(makeTextShape(QStringLiteral("Front"), QPointF(0.5 * m.baseL - font, m.baseW + 0.5 * m.frontWallH), font));
	}
	if (m.sideWallH > 1e-9) {
		out.push_back(makeTextShape(QStringLiteral("Side"), QPointF(-0.5 * m.sideWallH, 0.5 * m.baseW), font));
		out.push_back(makeTextShape(QStringLiteral("Side"), QPointF(m.baseL + 0.2 * m.sideWallH, 0.5 * m.baseW), font));
	}
	if (m.backWallH > 1e-9) {
		out.push_back(makeTextShape(QStringLiteral("Lid"), QPointF(0.5 * m.baseL - font, -(m.backWallH + 0.5 * m.baseW)), font));
	}

	if (includeFluteArrow) {
		out.push_back(buildFluteArrow(m.bounds, dir));
	}
	return out;
}

static QVector<laserapp::SvgShape> buildTrayLabels(const TrayLayout &t, bool includeFluteArrow, cardboard::FluteDirection dir) {
	QVector<laserapp::SvgShape> out;
	const double font = std::clamp(std::min({ t.baseL, t.baseW, t.wallH }) * 0.10, 4.5, 10.0);
	out.push_back(makeTextShape(QStringLiteral("Tray Base"), t.origin + QPointF(0.5 * t.baseL - font, 0.5 * t.baseW), font));
	if (includeFluteArrow) {
		out.push_back(buildFluteArrow(t.bounds, dir));
	}
	return out;
}

static QPainterPath buildMailerScorePath(const MailerLayout &m) {
	QPainterPath score;
	// Base rectangle at y:[0..W], x:[0..L]
	// Folds between base and each wall.
	if (m.backWallH > 1e-9) pathAddSegment(score, QPointF(0.0, 0.0), QPointF(m.baseL, 0.0));
	if (m.frontWallH > 1e-9) pathAddSegment(score, QPointF(0.0, m.baseW), QPointF(m.baseL, m.baseW));
	if (m.sideWallH > 1e-9) {
		pathAddSegment(score, QPointF(0.0, 0.0), QPointF(0.0, m.baseW));
		pathAddSegment(score, QPointF(m.baseL, 0.0), QPointF(m.baseL, m.baseW));
	}

	// Folds between back wall and lid.
	if (m.backWallH > 1e-9) {
		const double yBackWallTop = -m.backWallH;
		pathAddSegment(score, QPointF(0.0, yBackWallTop), QPointF(m.baseL, yBackWallTop));

		// Fold between lid and tuck flap.
		const double yLidTop = -(m.backWallH + m.baseW + m.lidClear);
		pathAddSegment(score, QPointF(0.0, yLidTop), QPointF(m.baseL, yLidTop));
	}

	// Dust flap folds: on side walls, at the lid side (top of side walls)
	// Left side wall is at x:[-H..0], y:[0..W]
	// Right side wall is at x:[L..L+H]
	const double xLeftWallOuter = -m.sideWallH;
	const double xRightWallOuter = m.baseL + m.sideWallH;
	// Fold line where dust flaps start (outward from wall): we fold along wall's outer edge.
	// We'll represent the fold by a short line along the wall outer edge at the back-wall side.
	if (m.sideWallH > 1e-9) {
		pathAddSegment(score, QPointF(xLeftWallOuter, 0.0), QPointF(xLeftWallOuter, m.baseW));
		pathAddSegment(score, QPointF(xRightWallOuter, 0.0), QPointF(xRightWallOuter, m.baseW));
	}

	return score;
}

static QPainterPath buildTrayScorePath(const TrayLayout &t) {
	QPainterPath score;
	const double x0 = t.origin.x();
	const double y0 = t.origin.y();
	const double L = t.baseL;
	const double W = t.baseW;
	// Folds between base and each wall.
	pathAddSegment(score, QPointF(x0, y0), QPointF(x0 + L, y0));
	pathAddSegment(score, QPointF(x0, y0 + W), QPointF(x0 + L, y0 + W));
	pathAddSegment(score, QPointF(x0, y0), QPointF(x0, y0 + W));
	pathAddSegment(score, QPointF(x0 + L, y0), QPointF(x0 + L, y0 + W));
	return score;
}

static QPainterPath buildMailerCutPath(const MailerLayout &m, bool includeThumbNotches, double notchR) {
	QPainterPath cut;
	// The mailer is built from rectangles; we'll cut the perimeters and add a couple small features.
	// Base: perimeter is not cut (it is interior), but the outer boundary is the union of walls + lid + tuck.

	// Left wall outer boundary
	if (m.sideWallH > 1e-9) {
		pathAddSegment(cut, QPointF(-m.sideWallH, 0.0), QPointF(-m.sideWallH, m.baseW));
		pathAddSegment(cut, QPointF(-m.sideWallH, 0.0), QPointF(0.0, 0.0));
		pathAddSegment(cut, QPointF(-m.sideWallH, m.baseW), QPointF(0.0, m.baseW));
	}

	// Right wall outer boundary
	if (m.sideWallH > 1e-9) {
		pathAddSegment(cut, QPointF(m.baseL + m.sideWallH, 0.0), QPointF(m.baseL + m.sideWallH, m.baseW));
		pathAddSegment(cut, QPointF(m.baseL, 0.0), QPointF(m.baseL + m.sideWallH, 0.0));
		pathAddSegment(cut, QPointF(m.baseL, m.baseW), QPointF(m.baseL + m.sideWallH, m.baseW));
	}

	// Front wall outer boundary
	if (m.frontWallH > 1e-9) {
		pathAddSegment(cut, QPointF(0.0, m.baseW + m.frontWallH), QPointF(m.baseL, m.baseW + m.frontWallH));
		pathAddSegment(cut, QPointF(0.0, m.baseW), QPointF(0.0, m.baseW + m.frontWallH));
		pathAddSegment(cut, QPointF(m.baseL, m.baseW), QPointF(m.baseL, m.baseW + m.frontWallH));
	}

	// Back wall outer boundary
	if (m.backWallH > 1e-9) {
		pathAddSegment(cut, QPointF(0.0, -m.backWallH), QPointF(0.0, 0.0));
		pathAddSegment(cut, QPointF(m.baseL, -m.backWallH), QPointF(m.baseL, 0.0));
		// If no lid, the top edge is also outer.
		// (If lid exists, the lid is attached there, so we don't cut that edge.)
		// NOTE: the lid itself is represented below.
	}

	// Lid outer boundary (above back wall): lid panel spans width W plus clearance, then tuck flap.
	if (m.backWallH > 1e-9) {
		const double yBackWallTop = -m.backWallH;
		if (m.lidClear >= 0.0) {
			const double yLidBottom = yBackWallTop - (m.baseW + m.lidClear);
			const double yTuckBottom = yLidBottom - m.tuckFlap;
			// Lid sides
			pathAddSegment(cut, QPointF(0.0, yBackWallTop), QPointF(0.0, yTuckBottom));
			pathAddSegment(cut, QPointF(m.baseL, yBackWallTop), QPointF(m.baseL, yTuckBottom));
			// Lid top edge (end of tuck flap)
			pathAddSegment(cut, QPointF(0.0, yTuckBottom), QPointF(m.baseL, yTuckBottom));
		} else {
			// Should never happen; keep safe.
			pathAddSegment(cut, QPointF(0.0, yBackWallTop), QPointF(m.baseL, yBackWallTop));
		}
	}

	// Optional thumb notches on the front lip (cut arcs by approximating with short segments).
	if (includeThumbNotches && notchR > 1e-3) {
		notchR = clampRange(notchR, 1.0, 50.0);
		constexpr double kPi = 3.1415926535897932384626433832795;
		const int steps = 12;
		const double cx = 0.5 * m.baseL;
		const double cy = m.baseW + 0.0; // notch opens on the front fold line
		QPointF prev;
		for (int i = 0; i <= steps; ++i) {
			const double t = double(i) / double(steps);
			const double angleRad = kPi * (1.0 + t); // from 180°..360° (downward semicircle in Qt Y+)
			const QPointF pt(cx + notchR * std::cos(angleRad), cy + notchR * std::sin(angleRad));
			if (i > 0) pathAddSegment(cut, prev, pt);
			prev = pt;
		}
	}

	// Dust flaps (simple rectangles) attached to the top of side walls, extending outward.
	const double df = m.dustFlap;
	if (m.sideWallH > 1e-9 && df > 1e-9) {
		// Left dust flap at the lid side (above base): at x:[-H-df..-H], y:[0..W]
		pathAddSegment(cut, QPointF(-m.sideWallH - df, 0.0), QPointF(-m.sideWallH - df, m.baseW));
		pathAddSegment(cut, QPointF(-m.sideWallH - df, 0.0), QPointF(-m.sideWallH, 0.0));
		pathAddSegment(cut, QPointF(-m.sideWallH - df, m.baseW), QPointF(-m.sideWallH, m.baseW));
		// Right dust flap
		pathAddSegment(cut, QPointF(m.baseL + m.sideWallH + df, 0.0), QPointF(m.baseL + m.sideWallH + df, m.baseW));
		pathAddSegment(cut, QPointF(m.baseL + m.sideWallH, 0.0), QPointF(m.baseL + m.sideWallH + df, 0.0));
		pathAddSegment(cut, QPointF(m.baseL + m.sideWallH, m.baseW), QPointF(m.baseL + m.sideWallH + df, m.baseW));
	}

	return cut;
}

static QPainterPath buildTrayCutPath(const TrayLayout &t) {
	QPainterPath cut;
	const double x0 = t.origin.x();
	const double y0 = t.origin.y();
	const double L = t.baseL;
	const double W = t.baseW;
	const double H = t.wallH;
	const double cr = clampRange(t.cornerRelief, 0.0, std::min({ L, W, H }));

	// Outer boundary of a cross-shaped tray net with corner relief.
	// Trace clockwise starting at left wall mid-bottom.
	const QPointF p0(x0 - H, y0 + cr);
	const QPointF p1(x0 - H, y0 + W - cr);
	const QPointF p2(x0, y0 + W - cr);
	const QPointF p3(x0, y0 + W + H);
	const QPointF p4(x0 + L, y0 + W + H);
	const QPointF p5(x0 + L, y0 + W - cr);
	const QPointF p6(x0 + L + H, y0 + W - cr);
	const QPointF p7(x0 + L + H, y0 + cr);
	const QPointF p8(x0 + L, y0 + cr);
	const QPointF p9(x0 + L, y0 - H);
	const QPointF p10(x0, y0 - H);
	const QPointF p11(x0, y0 + cr);

	pathAddSegment(cut, p0, p1);
	pathAddSegment(cut, p1, p2);
	pathAddSegment(cut, p2, p3);
	pathAddSegment(cut, p3, p4);
	pathAddSegment(cut, p4, p5);
	pathAddSegment(cut, p5, p6);
	pathAddSegment(cut, p6, p7);
	pathAddSegment(cut, p7, p8);
	pathAddSegment(cut, p8, p9);
	pathAddSegment(cut, p9, p10);
	pathAddSegment(cut, p10, p11);
	pathAddSegment(cut, p11, p0);

	return cut;
}

static laserapp::SvgShape buildFluteArrow(const QRectF &bounds, cardboard::FluteDirection dir) {
	QPainterPath p;
	const double pad = 6.0;
	const double arrowLen = std::max(20.0, 0.22 * std::min(bounds.width(), bounds.height()));
	const double arrowHead = std::max(4.0, 0.12 * arrowLen);

	QPointF a;
	QPointF b;
	if (dir == cardboard::FluteDirection::AlongHeight) {
		a = QPointF(bounds.left() + pad, bounds.top() + pad);
		b = a + QPointF(0.0, arrowLen);
	} else {
		a = QPointF(bounds.left() + pad, bounds.top() + pad);
		b = a + QPointF(arrowLen, 0.0);
	}
	pathAddSegment(p, a, b);
	// Arrow head.
	if (dir == cardboard::FluteDirection::AlongHeight) {
		pathAddSegment(p, b, b + QPointF(-arrowHead * 0.6, -arrowHead));
		pathAddSegment(p, b, b + QPointF(+arrowHead * 0.6, -arrowHead));
	} else {
		pathAddSegment(p, b, b + QPointF(-arrowHead, -arrowHead * 0.6));
		pathAddSegment(p, b, b + QPointF(-arrowHead, +arrowHead * 0.6));
	}

	auto s = makePathShape(p, 0.2);
	s.style.strokeStyle = Qt::DashLine;
	return s;
}

} // namespace

namespace cardboard {

Result makeRscBoxNet(const Params &params) {
	Params p = params;
	p.lengthMm = clampPos(p.lengthMm, 1.0);
	p.widthMm = clampPos(p.widthMm, 1.0);
	p.heightMm = clampPos(p.heightMm, 1.0);
	p.materialThicknessMm = clampRange(p.materialThicknessMm, 0.0, 20.0);
	p.glueFlapMm = clampRange(p.glueFlapMm, 1.0, 200.0);
	p.cutStrokeWidthMm = clampRange(p.cutStrokeWidthMm, 0.05, 2.0);
	p.scoreStrokeWidthMm = clampRange(p.scoreStrokeWidthMm, 0.05, 2.0);
	p.flaps.gapMm = clampRange(p.flaps.gapMm, 0.0, 20.0);

	double lenScoreMm = 0.0;
	double widScoreMm = 0.0;
	double hScoreMm = 0.0;
	adjustDimsForMode(p, lenScoreMm, widScoreMm, hScoreMm);

	const SegmentLayout layout = buildRscLikeLayout(p, lenScoreMm, widScoreMm, hScoreMm);

	Result out;
	out.bounds = computeBounds(layout);

	{
		QPainterPath cut = buildCutPath(layout);
		laserapp::SvgShape s = makePathShape(cut, p.cutStrokeWidthMm);
		out.cutShapes.push_back(std::move(s));
	}
	{
		QPainterPath score = buildScorePath(layout);
		laserapp::SvgShape s = makePathShape(score, p.scoreStrokeWidthMm);
		// Keep score toolpaths solid; visual styling belongs to the layer/UI.
		s.style.strokeStyle = Qt::SolidLine;
		out.scoreShapes.push_back(std::move(s));
	}

	if (p.includeLabels) {
		out.labelShapes = buildLabels(layout, lenScoreMm, widScoreMm, hScoreMm, true);
	}
	if (p.includeFluteArrow) {
		out.labelShapes.push_back(buildFluteArrow(out.bounds, p.fluteDirection));
	}

	return out;
}

Result makeBoxNet(const Params &params) {
	Params p = params;
	// Back-compat: if caller didn't opt into separate end flaps, mirror shared values.
	if (!p.separateEndFlaps) {
		p.topFlaps = p.flaps;
		p.bottomFlaps = p.flaps;
	}
	// Map style into flag presets.
	if (p.style == BoxStyle::HalfSlotted0200) {
		p.includeTopFlaps = true;
		p.includeBottomFlaps = false;
	}
	if (p.style == BoxStyle::Rsc0201) {
		p.includeTopFlaps = true;
		p.includeBottomFlaps = true;
	}
	if (p.style == BoxStyle::FullOverlap0203) {
		p.includeTopFlaps = true;
		p.includeBottomFlaps = true;
	}

	auto buildMailer = [&](const Params &pp) -> Result {
		Params mp = pp;
		mp.lengthMm = clampPos(mp.lengthMm, 1.0);
		mp.widthMm = clampPos(mp.widthMm, 1.0);
		mp.heightMm = clampPos(mp.heightMm, 1.0);
		mp.materialThicknessMm = clampRange(mp.materialThicknessMm, 0.0, 20.0);
		mp.cutStrokeWidthMm = clampRange(mp.cutStrokeWidthMm, 0.05, 2.0);
		mp.scoreStrokeWidthMm = clampRange(mp.scoreStrokeWidthMm, 0.05, 2.0);

		double lenScoreMm = 0.0;
		double widScoreMm = 0.0;
		double hScoreMm = 0.0;
		adjustDimsForMode(mp, lenScoreMm, widScoreMm, hScoreMm);
		const MailerLayout m = buildMailerLayout(mp, lenScoreMm, widScoreMm, hScoreMm);

		Result out;
		out.bounds = m.bounds;
		{
			QPainterPath cut = buildMailerCutPath(m, mp.mailer.includeThumbNotches, mp.mailer.thumbNotchRadiusMm);
			out.cutShapes.push_back(makePathShape(cut, mp.cutStrokeWidthMm));
		}
		{
			QPainterPath score = buildMailerScorePath(m);
			out.scoreShapes.push_back(makePathShape(score, mp.scoreStrokeWidthMm));
		}
		if (mp.includeLabels || mp.includeFluteArrow) {
			out.labelShapes = buildMailerLabels(m, mp.includeFluteArrow, mp.fluteDirection);
		}
		return out;
	};

	if (p.style == BoxStyle::MailerTuckTop) {
		return buildMailer(p);
	}

	if (p.style == BoxStyle::PizzaFolder) {
		Params pp = p;
		// Pizza folders are basically tuck-top mechanics, but typically tighter and with minimal clearance.
		pp.mailer.lidClearanceMm = 0.0;
		pp.mailer.includeThumbNotches = true;
		return buildMailer(pp);
	}

	if (p.style == BoxStyle::Tray) {
		p.lengthMm = clampPos(p.lengthMm, 1.0);
		p.widthMm = clampPos(p.widthMm, 1.0);
		p.heightMm = clampPos(p.heightMm, 1.0);
		p.materialThicknessMm = clampRange(p.materialThicknessMm, 0.0, 20.0);
		p.cutStrokeWidthMm = clampRange(p.cutStrokeWidthMm, 0.05, 2.0);
		p.scoreStrokeWidthMm = clampRange(p.scoreStrokeWidthMm, 0.05, 2.0);

		double lenScoreMm = 0.0;
		double widScoreMm = 0.0;
		double hScoreMm = 0.0;
		adjustDimsForMode(p, lenScoreMm, widScoreMm, hScoreMm);
		const TrayLayout t = buildTrayLayout(p, lenScoreMm, widScoreMm, hScoreMm, QPointF(0.0, 0.0));
		Result out;
		out.bounds = t.bounds;
		out.cutShapes.push_back(makePathShape(buildTrayCutPath(t), p.cutStrokeWidthMm));
		out.scoreShapes.push_back(makePathShape(buildTrayScorePath(t), p.scoreStrokeWidthMm));
		if (p.includeLabels || p.includeFluteArrow) {
			out.labelShapes = buildTrayLabels(t, p.includeFluteArrow, p.fluteDirection);
		}
		return out;
	}

	if (p.style == BoxStyle::TwoPieceLidAndBase) {
		Params tp = p;
		tp.lengthMm = clampPos(tp.lengthMm, 1.0);
		tp.widthMm = clampPos(tp.widthMm, 1.0);
		tp.heightMm = clampPos(tp.heightMm, 1.0);
		tp.materialThicknessMm = clampRange(tp.materialThicknessMm, 0.0, 20.0);
		tp.cutStrokeWidthMm = clampRange(tp.cutStrokeWidthMm, 0.05, 2.0);
		tp.scoreStrokeWidthMm = clampRange(tp.scoreStrokeWidthMm, 0.05, 2.0);

		double lenScoreMm = 0.0;
		double widScoreMm = 0.0;
		double hScoreMm = 0.0;
		adjustDimsForMode(tp, lenScoreMm, widScoreMm, hScoreMm);

		const double clear = resolveAuto(tp.twoPiece.lidClearanceMm, std::max(0.0, tp.materialThicknessMm));
		const double gap = clampRange(tp.twoPiece.layoutGapMm, 0.0, 200.0);
		const double lidL = lenScoreMm + 2.0 * clear;
		const double lidW = widScoreMm + 2.0 * clear;

		const TrayLayout base = buildTrayLayout(tp, lenScoreMm, widScoreMm, hScoreMm, QPointF(0.0, 0.0));
		const TrayLayout lid = buildTrayLayout(tp, lidL, lidW, hScoreMm, QPointF(base.bounds.right() + gap + hScoreMm, 0.0));

		Result out;
		out.bounds = base.bounds.united(lid.bounds);
		out.cutShapes.push_back(makePathShape(buildTrayCutPath(base), tp.cutStrokeWidthMm));
		out.cutShapes.push_back(makePathShape(buildTrayCutPath(lid), tp.cutStrokeWidthMm));
		out.scoreShapes.push_back(makePathShape(buildTrayScorePath(base), tp.scoreStrokeWidthMm));
		out.scoreShapes.push_back(makePathShape(buildTrayScorePath(lid), tp.scoreStrokeWidthMm));
		if (tp.includeLabels || tp.includeFluteArrow) {
			auto lblBase = buildTrayLabels(base, false, tp.fluteDirection);
			auto lblLid = buildTrayLabels(lid, tp.includeFluteArrow, tp.fluteDirection);
			// Rename the two labels for clarity.
			if (!lblBase.isEmpty() && lblBase[0].type == laserapp::SvgShapeType::Text) lblBase[0].text = QStringLiteral("Base Tray");
			if (!lblLid.isEmpty() && lblLid[0].type == laserapp::SvgShapeType::Text) lblLid[0].text = QStringLiteral("Lid Tray");
			out.labelShapes = lblBase;
			out.labelShapes += lblLid;
		}
		return out;
	}

	// Default: RSC-like strip generator.
	return makeRscBoxNet(p);
}

} // namespace cardboard
