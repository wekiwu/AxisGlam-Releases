// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "map_sign_generator.h"

#include <QtCore/QHash>
#include <QtCore/QLineF>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

#include <QtGui/QPolygonF>

#include <clipper2/clipper.h>

#include <cmath>
#include <limits>

namespace laserapp::mapsign {

static constexpr int64_t kClipperScale = 1000; // 1 unit = 0.001mm

static int64_t mmToClipper(double vMm) {
	return int64_t(std::llround(vMm * double(kClipperScale)));
}

static double clipperToMm(int64_t v) {
	return double(v) / double(kClipperScale);
}

static Clipper2Lib::Path64 pointsToOpenClipperPath(const QVector<QPointF> &pts) {
	using namespace Clipper2Lib;
	Path64 p;
	p.reserve(pts.size());
	Point64 last;
	bool hasLast = false;
	for (const QPointF &pt : pts) {
		const Point64 cur(mmToClipper(pt.x()), mmToClipper(pt.y()));
		if (hasLast && cur == last) continue;
		p.push_back(cur);
		last = cur;
		hasLast = true;
	}
	return p;
}

static QPainterPath roadsPiecesFromCenterlines(
	const Clipper2Lib::Paths64 &centerlines,
	double strokeWidthMm,
	double simplifyEpsMm,
	double minAreaMm2) {
	using namespace Clipper2Lib;
	QPainterPath out;
	if (centerlines.empty()) return out;

	const double halfW = std::max(0.01, strokeWidthMm) * 0.5;
	const double delta = double(mmToClipper(halfW));
	const double arcTol = std::max(1.0, double(mmToClipper(std::max(0.02, simplifyEpsMm))));

	Paths64 inflated = InflatePaths(centerlines, delta, JoinType::Round, EndType::Round, 2.0, arcTol);
	if (inflated.empty()) return out;

	Paths64 uni = Union(inflated, FillRule::NonZero);
	if (uni.empty()) return out;

	const int64_t eps = std::max<int64_t>(1, mmToClipper(std::max(0.01, simplifyEpsMm)));
	for (auto &p : uni) {
		if (p.size() < 3) continue;
		p = RamerDouglasPeucker(p, eps);
	}

	const double minAreaScaled = minAreaMm2 * double(kClipperScale) * double(kClipperScale);
	for (auto p : uni) {
		if (p.size() < 3) continue;
		double a = Area(p);
		// Drop tiny scraps; keep all remaining rings but normalize orientation
		// so the fill is always solid for laser cutting.
		if (std::abs(a) < minAreaScaled) continue;
		if (a < 0.0) {
			std::reverse(p.begin(), p.end());
			a = -a;
		}
		out.moveTo(clipperToMm(p[0].x), clipperToMm(p[0].y));
		for (int i = 1; i < p.size(); ++i) {
			out.lineTo(clipperToMm(p[i].x), clipperToMm(p[i].y));
		}
		out.closeSubpath();
	}
	out.setFillRule(Qt::WindingFill);
	return out;
}

static double clampLat(double latDeg) {
	// Web mercator practical limit
	const double lim = 85.05112878;
	if (!std::isfinite(latDeg)) return 0.0;
	return std::clamp(latDeg, -lim, lim);
}

bool BBox::isValid(QString *errOut) const {
	auto fail = [&](const QString &msg) {
		if (errOut) *errOut = msg;
		return false;
	};
	if (!(std::isfinite(south) && std::isfinite(west) && std::isfinite(north) && std::isfinite(east))) {
		return fail(QStringLiteral("BBox contains non-finite values."));
	}
	if (south >= north) {
		return fail(QStringLiteral("BBox must have south < north."));
	}
	if (west >= east) {
		return fail(QStringLiteral("BBox must have west < east."));
	}
	if (std::abs(south) > 90.0 || std::abs(north) > 90.0 || std::abs(west) > 180.0 || std::abs(east) > 180.0) {
		return fail(QStringLiteral("BBox values out of range (lat ±90, lon ±180)."));
	}
	return true;
}

QString buildOverpassQuery(const Params &p) {
	// Keep it conservative: request only what we can render robustly.
	// Note: bbox is (south,west,north,east)
	const QString bb = QString("%1,%2,%3,%4")
						.arg(QString::number(p.bbox.south, 'f', 7))
						.arg(QString::number(p.bbox.west, 'f', 7))
						.arg(QString::number(p.bbox.north, 'f', 7))
						.arg(QString::number(p.bbox.east, 'f', 7));

	QStringList blocks;
	if (p.includeRoads) {
		QString highwayRegex = QStringLiteral("motorway|trunk|primary|secondary|tertiary");
		switch (std::clamp(p.roadDetailPreset, 0, 3)) {
			case 0:
				highwayRegex = QStringLiteral("motorway|trunk|primary|secondary");
				break;
			case 1:
				highwayRegex = QStringLiteral("motorway|trunk|primary|secondary|tertiary");
				break;
			case 2:
				highwayRegex = QStringLiteral("motorway|trunk|primary|secondary|tertiary|residential|unclassified|living_street");
				break;
			case 3:
				highwayRegex = QStringLiteral("motorway|trunk|primary|secondary|tertiary|residential|unclassified|living_street|service|track|pedestrian|path|footway|cycleway");
				break;
		}
		blocks << QStringLiteral("  way[\"highway\"~\"%1\"][\"area\"!=\"yes\"](%2);").arg(highwayRegex, bb);
	}
	if (p.includeWater) {
		blocks << QStringLiteral("  way[\"natural\"=\"water\"](%1);").arg(bb);
		blocks << QStringLiteral("  relation[\"natural\"=\"water\"](%1);").arg(bb);
		blocks << QStringLiteral("  way[\"waterway\"](%1);").arg(bb);
		blocks << QStringLiteral("  relation[\"waterway\"](%1);").arg(bb);
	}
	if (p.includeParks) {
		blocks << QStringLiteral("  way[\"leisure\"=\"park\"](%1);").arg(bb);
		blocks << QStringLiteral("  way[\"landuse\"=\"park\"](%1);").arg(bb);
		blocks << QStringLiteral("  relation[\"leisure\"=\"park\"](%1);").arg(bb);
		blocks << QStringLiteral("  relation[\"landuse\"=\"park\"](%1);").arg(bb);
	}

	const QString query =
		QStringLiteral("[out:json][timeout:25];\n(\n%1\n);\n(._;>;);\nout body;\n")
			.arg(blocks.join('\n'));
	return query;
}

static QPointF mercatorMeters(double latDeg, double lonDeg) {
	constexpr double R = 6378137.0;
	const double lat = clampLat(latDeg) * (M_PI / 180.0);
	const double lon = lonDeg * (M_PI / 180.0);
	const double x = R * lon;
	const double y = R * std::log(std::tan(M_PI * 0.25 + lat * 0.5));
	return QPointF(x, y);
}

static bool jsonToDouble(const QJsonValue &v, double &out) {
	if (v.isDouble()) {
		out = v.toDouble();
		return std::isfinite(out);
	}
	if (v.isString()) {
		bool ok = false;
		out = v.toString().toDouble(&ok);
		return ok && std::isfinite(out);
	}
	return false;
}

static void thinConsecutive(QVector<QPointF> &pts, double epsMm) {
	if (pts.size() < 2) return;
	QVector<QPointF> out;
	out.reserve(pts.size());
	out.push_back(pts[0]);
	for (int i = 1; i < pts.size(); ++i) {
		const QPointF a = out.back();
		const QPointF b = pts[i];
		const double dx = b.x() - a.x();
		const double dy = b.y() - a.y();
		if ((dx * dx + dy * dy) >= (epsMm * epsMm)) {
			out.push_back(b);
		}
	}
	pts = std::move(out);
}

std::optional<Result> generateFromOverpassJson(const QByteArray &jsonUtf8, const Params &p, QString *errOut) {
	QString bboxErr;
	if (!p.bbox.isValid(&bboxErr)) {
		if (errOut) *errOut = bboxErr;
		return std::nullopt;
	}
	if (!(p.widthMm > 1.0 && p.heightMm > 1.0)) {
		if (errOut) *errOut = QStringLiteral("Invalid output size.");
		return std::nullopt;
	}
	if (!(p.marginMm >= 0.0 && p.marginMm * 2.0 < p.widthMm && p.marginMm * 2.0 < p.heightMm)) {
		if (errOut) *errOut = QStringLiteral("Invalid margin.");
		return std::nullopt;
	}

	QJsonParseError jerr;
	const QJsonDocument jd = QJsonDocument::fromJson(jsonUtf8, &jerr);
	if (jd.isNull() || !jd.isObject()) {
		if (errOut) *errOut = QStringLiteral("Overpass JSON parse failed: %1").arg(jerr.errorString());
		return std::nullopt;
	}
	const QJsonObject root = jd.object();
	const QJsonValue elementsV = root.value(QStringLiteral("elements"));
	if (!elementsV.isArray()) {
		if (errOut) *errOut = QStringLiteral("Overpass JSON missing 'elements' array.");
		return std::nullopt;
	}

	const QPointF bbSW = mercatorMeters(p.bbox.south, p.bbox.west);
	const QPointF bbNE = mercatorMeters(p.bbox.north, p.bbox.east);
	double xMin = std::min(bbSW.x(), bbNE.x());
	double xMax = std::max(bbSW.x(), bbNE.x());
	double yMin = std::min(bbSW.y(), bbNE.y());
	double yMax = std::max(bbSW.y(), bbNE.y());
	const double wM = xMax - xMin;
	const double hM = yMax - yMin;
	if (!(wM > 0.0 && hM > 0.0 && std::isfinite(wM) && std::isfinite(hM))) {
		if (errOut) *errOut = QStringLiteral("Invalid projected bbox (too small or non-finite).");
		return std::nullopt;
	}

	const double innerW = p.widthMm - 2.0 * p.marginMm;
	const double innerH = p.heightMm - 2.0 * p.marginMm;
	const double scale = std::min(innerW / wM, innerH / hM);
	if (!(scale > 0.0 && std::isfinite(scale))) {
		if (errOut) *errOut = QStringLiteral("Invalid scale.");
		return std::nullopt;
	}
	const double contentW = wM * scale;
	const double contentH = hM * scale;
	const double offX = (p.widthMm - contentW) * 0.5;
	const double offY = (p.heightMm - contentH) * 0.5;

	auto mapToMm = [&](double latDeg, double lonDeg) -> QPointF {
		const QPointF m = mercatorMeters(latDeg, lonDeg);
		const double x = (m.x() - xMin) * scale + offX;
		const double y = (yMax - m.y()) * scale + offY;
		return QPointF(x, y);
	};

	QHash<qint64, QPointF> nodeMm;
	nodeMm.reserve(elementsV.toArray().size());

	const QJsonArray elements = elementsV.toArray();
	for (const QJsonValue &ev : elements) {
		if (!ev.isObject()) continue;
		const QJsonObject o = ev.toObject();
		if (o.value(QStringLiteral("type")).toString() != QStringLiteral("node")) continue;
		const qint64 id = qint64(o.value(QStringLiteral("id")).toDouble());
		double lat = 0.0;
		double lon = 0.0;
		if (!jsonToDouble(o.value(QStringLiteral("lat")), lat) || !jsonToDouble(o.value(QStringLiteral("lon")), lon)) continue;
		nodeMm.insert(id, mapToMm(lat, lon));
	}

	QPainterPath roads;
	Clipper2Lib::Paths64 roadCenterlines;
	QPainterPath waterFill;
	QPainterPath waterLines;
	QPainterPath parksFill;

	auto tagsObj = [&](const QJsonObject &o) -> QJsonObject {
		const QJsonValue tv = o.value(QStringLiteral("tags"));
		return tv.isObject() ? tv.toObject() : QJsonObject();
	};

	auto isWaterArea = [&](const QJsonObject &tags) -> bool {
		const QString natural = tags.value(QStringLiteral("natural")).toString();
		if (natural == QStringLiteral("water")) return true;
		const QString landuse = tags.value(QStringLiteral("landuse")).toString();
		if (landuse == QStringLiteral("reservoir")) return true;
		const QString water = tags.value(QStringLiteral("water")).toString();
		if (!water.isEmpty()) return true;
		const QString area = tags.value(QStringLiteral("area")).toString();
		if (area == QStringLiteral("yes")) return true;
		return false;
	};
	
	auto isParkArea = [&](const QJsonObject &tags) -> bool {
		const QString leisure = tags.value(QStringLiteral("leisure")).toString();
		const QString landuse = tags.value(QStringLiteral("landuse")).toString();
		return (leisure == QStringLiteral("park")) || (landuse == QStringLiteral("park"));
	};

	int waysSeen = 0;
	int waysUsed = 0;
	for (const QJsonValue &ev : elements) {
		if (!ev.isObject()) continue;
		const QJsonObject o = ev.toObject();
		if (o.value(QStringLiteral("type")).toString() != QStringLiteral("way")) continue;
		++waysSeen;

		const QJsonArray nodesA = o.value(QStringLiteral("nodes")).toArray();
		if (nodesA.size() < 2) continue;
		QVector<QPointF> pts;
		pts.reserve(nodesA.size());
		for (const QJsonValue &nv : nodesA) {
			const qint64 nid = qint64(nv.toDouble());
			auto it = nodeMm.constFind(nid);
			if (it == nodeMm.constEnd()) continue;
			pts.push_back(*it);
		}
		thinConsecutive(pts, std::max(0.005, p.simplifyEpsMm));
		if (pts.size() < 2) continue;

		const QJsonObject tags = tagsObj(o);
		const bool isHighway = tags.contains(QStringLiteral("highway"));
		const bool isWater = tags.contains(QStringLiteral("waterway")) || (tags.value(QStringLiteral("natural")).toString() == QStringLiteral("water"));
		const bool isPark = isParkArea(tags);
		if (!(isHighway || isWater || isPark)) continue;

		const bool closed = (pts.size() >= 4) && (QLineF(pts.front(), pts.back()).length() < 1e-6);

		if (isHighway && p.includeRoads) {
			roads.moveTo(pts[0]);
			for (int i = 1; i < pts.size(); ++i) roads.lineTo(pts[i]);
			auto cl = pointsToOpenClipperPath(pts);
			if (cl.size() >= 2) {
				roadCenterlines.push_back(std::move(cl));
			}
			++waysUsed;
			continue;
		}

		if (isWater && p.includeWater) {
			if (closed && isWaterArea(tags)) {
				QPolygonF poly(pts);
				waterFill.addPolygon(poly);
			} else {
				waterLines.moveTo(pts[0]);
				for (int i = 1; i < pts.size(); ++i) waterLines.lineTo(pts[i]);
			}
			++waysUsed;
			continue;
		}

		if (isPark && p.includeParks) {
			if (closed) {
				QPolygonF poly(pts);
				parksFill.addPolygon(poly);
				++waysUsed;
			}
		}
	}

	if (waysSeen == 0) {
		if (errOut) *errOut = QStringLiteral("Overpass result contained no ways.");
		return std::nullopt;
	}
	if (waysUsed == 0) {
		if (errOut) *errOut = QStringLiteral("No usable features found in this area (try enabling more layers or expanding bbox)." );
		return std::nullopt;
	}

	Result r;
	r.signRectMm = QRectF(0, 0, p.widthMm, p.heightMm);
	r.attribution = QStringLiteral("© OpenStreetMap contributors");

	auto addShape = [&](const QString &id, const QPainterPath &path, bool fill, double strokeWidthMm) {
		if (path.isEmpty()) return;
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.id = id;
		s.path = path;
		if (fill) {
			s.style.fillNone = false;
			s.style.strokeWidth = 0.0;
			s.style.stroke = Qt::transparent;
			s.style.fillRule = Qt::WindingFill;
		} else {
			s.style.fillNone = true;
			s.style.strokeWidth = strokeWidthMm;
			s.style.fill = Qt::transparent;
		}
		r.shapes.push_back(std::move(s));
	};

	if (p.roadsAsRaisedPieces) {
		const double simplify = std::max(0.02, std::min(0.50, p.simplifyEpsMm));
		const double minArea = std::max(0.10, 0.03 * p.roadStrokeMm * p.roadStrokeMm);
		QPainterPath roadPieces = roadsPiecesFromCenterlines(roadCenterlines, p.roadStrokeMm, simplify, minArea);
		addShape(QStringLiteral("roads_pieces"), roadPieces, false, 0.2);
	} else {
		addShape(QStringLiteral("roads"), roads, false, p.roadStrokeMm);
	}
	addShape(QStringLiteral("water_fill"), waterFill, true, 0.0);
	addShape(QStringLiteral("water_lines"), waterLines, false, p.waterStrokeMm);
	addShape(QStringLiteral("parks"), parksFill, true, p.parkStrokeMm);

	if (r.shapes.isEmpty()) {
		if (errOut) *errOut = QStringLiteral("No shapes generated.");
		return std::nullopt;
	}

	return r;
}

} // namespace laserapp::mapsign
