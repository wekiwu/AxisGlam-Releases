// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#define _USE_MATH_DEFINES
#include "dxf_import.h"

#include <QtCore/QHash>
#include <QtCore/QStringList>
#include <QtGui/QColor>
#include <QtGui/QPainterPath>
#include <QtGui/QTransform>

#include <algorithm>
#include <cmath>

namespace laserapp {

namespace {

struct DxfPair {
	int code = 0;
	QString value;
};

static QVector<DxfPair> tokenizeAsciiDxf(const QByteArray &bytes) {
	QString text = QString::fromUtf8(bytes);
	text.replace("\r\n", "\n");
	text.replace('\r', '\n');
	QStringList lines = text.split('\n');
	QVector<DxfPair> out;
	out.reserve(lines.size() / 2);
	for (int i = 0; i + 1 < lines.size(); i += 2) {
		const QString codeText = lines[i].trimmed();
		const QString valueText = lines[i + 1];
		bool ok = false;
		int code = codeText.toInt(&ok);
		if (!ok) {
			continue;
		}
		out.push_back(DxfPair{code, valueText.trimmed()});
	}
	return out;
}

static double toDouble(const QString &s, bool *okOut = nullptr) {
	bool ok = false;
	double v = s.trimmed().toDouble(&ok);
	if (okOut) *okOut = ok;
	return ok ? v : 0.0;
}

static int ensureLayer(SvgDocument &doc, QHash<QString, int> &indexByName, QString name) {
	name = name.trimmed();
	if (name.isEmpty()) name = "Layer 1";
	auto it = indexByName.find(name);
	if (it != indexByName.end()) {
		return it.value();
	}
	const int idx = doc.layers.size();
	SvgLayer layer;
	layer.name = name;
	layer.color = (idx == 0) ? QColor(Qt::white) : QColor(Qt::black);
	doc.layers.push_back(layer);
	indexByName.insert(name, idx);
	return idx;
}

static QRectF transformedBounds(const SvgShape &shape) {
	QRectF b;
	switch (shape.type) {
		case SvgShapeType::Rect:
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		case SvgShapeType::Path:
			b = shape.path.boundingRect();
			break;
		case SvgShapeType::Image:
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		case SvgShapeType::Text:
			b = QRectF(0, 0, 1, 1);
			break;
		default:
			b = QRectF();
			break;
	}
	QRectF mapped = shape.transform.mapRect(b);
	mapped.translate(shape.translate);
	return mapped;
}

static QRectF computeDocBounds(const SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	return bounds;
}

static void normalizeDocToPositiveSpace(SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	if (bounds.isNull() || bounds.isEmpty()) return;
	if (bounds.left() >= 0.0 && bounds.top() >= 0.0) return;
	const QPointF delta(-bounds.left(), -bounds.top());
	for (auto &s : doc.shapes) {
		s.translate += delta;
	}
}

static void flipDocYWithinBounds(SvgDocument &doc, const QRectF &bounds) {
	if (bounds.isNull() || bounds.isEmpty()) return;
	const double sum = bounds.top() + bounds.bottom();
	const QTransform A(1, 0, 0, -1, 0, 0); // linear part only
	const QPointF t(0.0, sum);
	for (auto &s : doc.shapes) {
		s.transform = A * s.transform;
		s.translate = A.map(s.translate) + t;
	}
}

static void pushPathShape(SvgDocument &doc, int layerIndex, QPainterPath path) {
	if (path.isEmpty()) return;
	SvgShape s;
	s.type = SvgShapeType::Path;
	s.layerIndex = layerIndex;
	s.style.stroke = (layerIndex >= 0 && layerIndex < doc.layers.size()) ? doc.layers[layerIndex].color : QColor(Qt::white);
	s.style.strokeWidth = 1.0;
	s.style.fill = Qt::transparent;
	s.style.fillNone = true;
	s.path = std::move(path);
	doc.shapes.push_back(std::move(s));
}

struct PolyVertex {
	QPointF p;
	double bulgeToNext = 0.0; // tan(theta/4), segment from this vertex to next
};

static void addBulgeSegment(QPainterPath &path, const QPointF &p0, const QPointF &p1, double bulge) {
	// Bulge is tan(theta/4), where theta is the included arc angle.
	if (qFuzzyIsNull(bulge)) {
		path.lineTo(p1);
		return;
	}
	const double theta = 4.0 * std::atan(bulge);
	const double cdx = p1.x() - p0.x();
	const double cdy = p1.y() - p0.y();
	const double chord = std::hypot(cdx, cdy);
	if (!(chord > 1e-9)) {
		path.lineTo(p1);
		return;
	}
	const double ab = std::abs(bulge);
	const double r = chord * (1.0 + ab * ab) / (4.0 * ab);
	// Midpoint and perpendicular
	const QPointF mid((p0.x() + p1.x()) * 0.5, (p0.y() + p1.y()) * 0.5);
	QPointF n(-cdy / chord, cdx / chord);
	const double half = chord * 0.5;
	const double h2 = std::max(0.0, r * r - half * half);
	const double h = std::sqrt(h2);
	const double sgn = (bulge >= 0.0) ? 1.0 : -1.0;
	const QPointF center(mid.x() + n.x() * sgn * h, mid.y() + n.y() * sgn * h);

	const double a0 = std::atan2(p0.y() - center.y(), p0.x() - center.x());
	// Step along theta in its signed direction.
	const int segs = std::clamp(int(std::ceil(std::abs(theta) * 16.0 / M_PI)), 4, 96);
	for (int k = 1; k <= segs; ++k) {
		const double t = double(k) / double(segs);
		const double a = a0 + theta * t;
		const QPointF pt(center.x() + r * std::cos(a), center.y() + r * std::sin(a));
		path.lineTo(pt);
	}
}

static void pushPolylinePath(SvgDocument &doc, int layerIndex, const QVector<PolyVertex> &verts, bool closed) {
	if (verts.size() < 2) return;
	QPainterPath p;
	p.moveTo(verts[0].p);
	for (int i = 0; i + 1 < verts.size(); ++i) {
		addBulgeSegment(p, verts[i].p, verts[i + 1].p, verts[i].bulgeToNext);
	}
	if (closed) {
		addBulgeSegment(p, verts.last().p, verts.first().p, verts.last().bulgeToNext);
		p.closeSubpath();
	}
	pushPathShape(doc, layerIndex, p);
}

static void parseEntities(const QVector<DxfPair> &pairs, SvgDocument &doc) {
	QHash<QString, int> layerIndexByName;
	ensureLayer(doc, layerIndexByName, "Layer 1");

	auto skipEntity = [&](int &i) {
		// i points at (0, TYPE). Skip to the next (0, ...) or end.
		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
		}
	};

	auto parseLine = [&](int &i) {
		QString layerName;
		double x1 = 0, y1 = 0;
		double x2 = 0, y2 = 0;
		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
			if (pairs[i].code == 8) layerName = pairs[i].value.trimmed();
			else if (pairs[i].code == 10) x1 = toDouble(pairs[i].value);
			else if (pairs[i].code == 20) y1 = toDouble(pairs[i].value);
			else if (pairs[i].code == 11) x2 = toDouble(pairs[i].value);
			else if (pairs[i].code == 21) y2 = toDouble(pairs[i].value);
		}
		const int layerIdx = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName);
		QPainterPath p;
		p.moveTo(x1, y1);
		p.lineTo(x2, y2);
		pushPathShape(doc, layerIdx, p);
	};

	auto parseCircle = [&](int &i) {
		QString layerName;
		double cx = 0, cy = 0;
		double r = 0;
		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
			if (pairs[i].code == 8) layerName = pairs[i].value.trimmed();
			else if (pairs[i].code == 10) cx = toDouble(pairs[i].value);
			else if (pairs[i].code == 20) cy = toDouble(pairs[i].value);
			else if (pairs[i].code == 40) r = toDouble(pairs[i].value);
		}
		const int layerIdx = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName);
		QPainterPath p;
		p.addEllipse(QPointF(cx, cy), r, r);
		pushPathShape(doc, layerIdx, p);
	};

	auto parseArc = [&](int &i) {
		QString layerName;
		double cx = 0, cy = 0;
		double r = 0;
		double ang0 = 0, ang1 = 0;
		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
			if (pairs[i].code == 8) layerName = pairs[i].value.trimmed();
			else if (pairs[i].code == 10) cx = toDouble(pairs[i].value);
			else if (pairs[i].code == 20) cy = toDouble(pairs[i].value);
			else if (pairs[i].code == 40) r = toDouble(pairs[i].value);
			else if (pairs[i].code == 50) ang0 = toDouble(pairs[i].value);
			else if (pairs[i].code == 51) ang1 = toDouble(pairs[i].value);
		}
		const int layerIdx = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName);
		QPainterPath p;
		const QRectF rect(cx - r, cy - r, 2 * r, 2 * r);
		p.arcMoveTo(rect, ang0);
		double sweep = ang1 - ang0;
		if (sweep <= -360.0 || sweep >= 360.0) {
			sweep = std::fmod(sweep, 360.0);
		}
		if (sweep <= -360.0) sweep += 360.0;
		if (sweep >= 360.0) sweep -= 360.0;
		p.arcTo(rect, ang0, sweep);
		pushPathShape(doc, layerIdx, p);
	};

	auto parseLwPolyline = [&](int &i) {
		QString layerName;
		int flags = 0;
		QVector<PolyVertex> verts;
		verts.reserve(256);
		bool havePendingX = false;
		double pendingX = 0.0;
		double pendingBulge = 0.0;

		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
			const int code = pairs[i].code;
			const QString val = pairs[i].value;
			if (code == 8) {
				layerName = val.trimmed();
			} else if (code == 70) {
				flags = val.trimmed().toInt();
			} else if (code == 10) {
				havePendingX = true;
				pendingX = toDouble(val);
				pendingBulge = 0.0;
			} else if (code == 42) {
				// Bulge applies to the segment starting at this vertex.
				pendingBulge = toDouble(val);
			} else if (code == 20) {
				if (havePendingX) {
					PolyVertex v;
					v.p = QPointF(pendingX, toDouble(val));
					v.bulgeToNext = pendingBulge;
					verts.push_back(v);
					havePendingX = false;
					pendingBulge = 0.0;
				}
			}
		}
		const int layerIdx = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName);
		const bool closed = (flags & 1) != 0;
		pushPolylinePath(doc, layerIdx, verts, closed);
	};

	auto parsePolylineWithVertices = [&](int &i) {
		// Classic POLYLINE uses subsequent VERTEX entities terminated by SEQEND.
		QString layerName;
		int flags = 0;
		++i;
		for (; i < pairs.size(); ++i) {
			if (pairs[i].code == 0) break;
			if (pairs[i].code == 8) layerName = pairs[i].value.trimmed();
			else if (pairs[i].code == 70) flags = pairs[i].value.trimmed().toInt();
		}
		const int layerIdx = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName);
		const bool closed = (flags & 1) != 0;
		QVector<PolyVertex> verts;
		verts.reserve(512);

		while (i < pairs.size() && pairs[i].code == 0) {
			const QString t = pairs[i].value.trimmed().toUpper();
			if (t == "VERTEX") {
				// Parse one VERTEX entity.
				double vx = 0.0, vy = 0.0;
				double bulge = 0.0;
				bool hasX = false, hasY = false;
				++i;
				for (; i < pairs.size(); ++i) {
					if (pairs[i].code == 0) break;
					if (pairs[i].code == 10) {
						vx = toDouble(pairs[i].value);
						hasX = true;
					} else if (pairs[i].code == 20) {
						vy = toDouble(pairs[i].value);
						hasY = true;
					} else if (pairs[i].code == 42) {
						bulge = toDouble(pairs[i].value);
					}
				}
				if (hasX && hasY) {
					PolyVertex v;
					v.p = QPointF(vx, vy);
					v.bulgeToNext = bulge;
					verts.push_back(v);
				}
				continue;
			}
			if (t == "SEQEND") {
				skipEntity(i);
				break;
			}
			// Unexpected entity; stop consuming.
			break;
		}

		pushPolylinePath(doc, layerIdx, verts, closed);
	};

	for (int i = 0; i < pairs.size();) {
		if (pairs[i].code != 0) {
			++i;
			continue;
		}
		const QString v = pairs[i].value.trimmed().toUpper();
		if (v == "SECTION" || v == "ENDSEC") {
			skipEntity(i);
			continue;
		}
		if (v == "LINE") {
			parseLine(i);
			continue;
		}
		if (v == "CIRCLE") {
			parseCircle(i);
			continue;
		}
		if (v == "ARC") {
			parseArc(i);
			continue;
		}
		if (v == "LWPOLYLINE") {
			parseLwPolyline(i);
			continue;
		}
		if (v == "POLYLINE") {
			parsePolylineWithVertices(i);
			continue;
		}
		// Ignore unsupported entities.
		skipEntity(i);
	}
}

} // namespace

ParseResult tryParseDxfAscii(const QByteArray &dxfBytes, const GcodeSettings &defaults, const DxfImportOptions &options) {
	ParseResult result;
	const QByteArray head = dxfBytes.left(128);
	if (head.indexOf('\0') != -1) {
		result.reason = "DXF appears to be binary; only ASCII DXF is supported.";
		return result;
	}

	const QVector<DxfPair> pairs = tokenizeAsciiDxf(dxfBytes);
	if (pairs.isEmpty()) {
		result.reason = "DXF parse failed (no group code pairs found).";
		return result;
	}

	SvgDocument doc;
	parseEntities(pairs, doc);
	if (doc.shapes.isEmpty()) {
		result.reason = "No supported entities found in DXF (expected LINE/CIRCLE/ARC/LWPOLYLINE).";
		return result;
	}

	if (options.flipY) {
		const QRectF preBounds = computeDocBounds(doc);
		flipDocYWithinBounds(doc, preBounds);
	}

	normalizeDocToPositiveSpace(doc);
	QRectF bounds = computeDocBounds(doc);
	if (bounds.isNull() || bounds.isEmpty()) {
		bounds = QRectF(0, 0, defaults.canvasWidthMm, defaults.canvasHeightMm);
	}
	const double w = std::max(1.0, bounds.right());
	const double h = std::max(1.0, bounds.bottom());
	doc.width = QString::number(w, 'f', 3);
	doc.height = QString::number(h, 'f', 3);
	doc.viewBox = QString("0 0 %1 %2").arg(QString::number(w, 'f', 3), QString::number(h, 'f', 3));

	result.doc = doc;
	return result;
}

} // namespace laserapp
