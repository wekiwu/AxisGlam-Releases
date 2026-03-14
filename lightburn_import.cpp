// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "lightburn_import.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QXmlStreamReader>
#include <QtGui/QColor>
#include <QtGui/QPainterPath>
#include <QtGui/QTransform>

#include <algorithm>
#include <optional>

namespace laserapp {

namespace {

struct LbCutSetting {
	QString type;
	int index = 0;
	QString name;
	double speed = 0.0;      // LightBurn UI speed (usually mm/s)
	double maxPower = 0.0;   // percent (0..100)
	double interval = 0.0;   // mm
	int priority = 0;
	int passes = 1;
	bool doOutput = true;    // false when user has disabled the layer output in LightBurn
};

static bool toInt(const QString &s, int &out) {
	bool ok = false;
	const int v = s.trimmed().toInt(&ok);
	if (!ok) return false;
	out = v;
	return true;
}

static bool toDouble(const QString &s, double &out) {
	bool ok = false;
	const double v = s.trimmed().toDouble(&ok);
	if (!ok) return false;
	out = v;
	return true;
}

static QColor lightburnPaletteColor(int idx) {
	// A small LightBurn-ish palette. This mirrors the existing palette style in the app.
	static const QColor palette[] = {
		QColor("#ff0000"),
		QColor("#00a000"),
		QColor("#0066ff"),
		QColor("#ff00ff"),
		QColor("#ff8800"),
		QColor("#00c0c0"),
		QColor("#808000"),
		QColor("#800080"),
	};
	const int n = static_cast<int>(std::size(palette));
	if (n <= 0) return Qt::white;
	int i = idx % n;
	if (i < 0) i += n;
	return palette[i];
}

static std::optional<QTransform> parseXFormText(const QString &text) {
	QString tmp = text;
	tmp.replace(',', ' ');
	static const QRegularExpression reWhitespace(QStringLiteral("\\s+"));
	const QStringList parts = tmp.split(reWhitespace, Qt::SkipEmptyParts);
	if (parts.size() < 6) {
		return std::nullopt;
	}
	double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
	if (!toDouble(parts[0], a) || !toDouble(parts[1], b) || !toDouble(parts[2], c) || !toDouble(parts[3], d) || !toDouble(parts[4], e) || !toDouble(parts[5], f)) {
		return std::nullopt;
	}
	// LightBurn stores XForm as 6 numbers; we interpret them as QTransform(m11, m12, m21, m22, dx, dy).
	return QTransform(a, b, c, d, e, f);
}

struct LbVertex {
	QPointF p;
	QPointF c0;
	QPointF c1;
};

static bool lbParseNumber(const QString &s, int &i, double &out) {
	const int n = s.size();
	while (i < n && s[i].isSpace()) i++;
	if (i >= n) return false;
	const int start = i;
	while (i < n) {
		const QChar c = s[i];
		if (c.isDigit() || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
			i++;
			continue;
		}
		break;
	}
	if (i <= start) return false;
	bool ok = false;
	out = s.mid(start, i - start).toDouble(&ok);
	return ok;
}

static QVector<LbVertex> parseVertList(const QString &s) {
	// LightBurn encodes vertices in a compact format like:
	//   Vx y c0x<num>[c0y<num>] c1x<num>[c1y<num>] ...
	// It may omit c0y/c1y entirely when a handle is absent (often stored as c0x1 / c1x1).
	QVector<LbVertex> out;
	const int n = s.size();
	int i = 0;
	while (i < n) {
		// Find next vertex marker.
		while (i < n && s[i] != QChar('V')) i++;
		if (i >= n) break;
		i++; // consume 'V'

		double x = 0.0, y = 0.0;
		if (!lbParseNumber(s, i, x)) continue;
		if (!lbParseNumber(s, i, y)) continue;

		LbVertex v;
		v.p = QPointF(x, y);
		// Default missing handles to the anchor point (degenerates to a straight segment end).
		v.c0 = v.p;
		v.c1 = v.p;

		// Parse handle tokens until the next 'V' or end.
		for (;;) {
			while (i < n && s[i].isSpace()) i++;
			if (i >= n || s[i] == QChar('V')) break;

			const auto startsWithAt = [&](const char *lit) -> bool {
				const int L = int(std::strlen(lit));
				if (i + L > n) return false;
				return s.mid(i, L).compare(QLatin1String(lit), Qt::CaseInsensitive) == 0;
			};

			if (startsWithAt("c0x")) {
				i += 3;
				double hx = 0.0;
				if (!lbParseNumber(s, i, hx)) continue;
				// Only treat as a real handle if c0y follows.
				while (i < n && s[i].isSpace()) i++;
				if (startsWithAt("c0y")) {
					i += 3;
					double hy = 0.0;
					if (lbParseNumber(s, i, hy)) {
						v.c0 = QPointF(hx, hy);
					}
				}
				continue;
			}
			if (startsWithAt("c1x")) {
				i += 3;
				double hx = 0.0;
				if (!lbParseNumber(s, i, hx)) continue;
				// Only treat as a real handle if c1y follows.
				while (i < n && s[i].isSpace()) i++;
				if (startsWithAt("c1y")) {
					i += 3;
					double hy = 0.0;
					if (lbParseNumber(s, i, hy)) {
						v.c1 = QPointF(hx, hy);
					}
				}
				continue;
			}

			// Unknown token; advance to avoid infinite loops.
			i++;
		}

		out.push_back(v);
	}
	return out;
}

struct LbSeg {
	QChar kind; // 'L' or 'B'
	int from = 0;
	int to = 0;
};

static QVector<LbSeg> parsePrimList(const QString &s, int numVerts) {
	QVector<LbSeg> out;
	const QString trimmed = s.trimmed();

	// LightBurn supports shorthand PrimList keywords:
	//   LineClosed   - connect all vertices with lines, close the path
	//   Line         - connect all vertices with lines, open path
	//   BezierClosed - connect all vertices with bezier curves, close the path
	//   Bezier       - connect all vertices with bezier curves, open path
	bool isClosed = false;
	QChar shorthandKind = QChar(0);
	if (trimmed.compare(QLatin1String("LineClosed"), Qt::CaseInsensitive) == 0) {
		shorthandKind = QChar('L');
		isClosed = true;
	} else if (trimmed.compare(QLatin1String("Line"), Qt::CaseInsensitive) == 0) {
		shorthandKind = QChar('L');
	} else if (trimmed.compare(QLatin1String("BezierClosed"), Qt::CaseInsensitive) == 0) {
		shorthandKind = QChar('B');
		isClosed = true;
	} else if (trimmed.compare(QLatin1String("Bezier"), Qt::CaseInsensitive) == 0) {
		shorthandKind = QChar('B');
	}

	if (!shorthandKind.isNull()) {
		for (int i = 0; i + 1 < numVerts; ++i) {
			LbSeg seg;
			seg.kind = shorthandKind;
			seg.from = i;
			seg.to = i + 1;
			out.push_back(seg);
		}
		if (isClosed && numVerts >= 2) {
			LbSeg seg;
			seg.kind = shorthandKind;
			seg.from = numVerts - 1;
			seg.to = 0;
			out.push_back(seg);
		}
		return out;
	}

	// Normal per-segment format: L0 1 B1 2 L2 3 ...
	QRegularExpression re("([BL])(\\d+)\\s+(\\d+)");
	QRegularExpressionMatchIterator it = re.globalMatch(s);
	while (it.hasNext()) {
		const auto m = it.next();
		LbSeg seg;
		seg.kind = m.captured(1).at(0);
		seg.from = m.captured(2).toInt();
		seg.to = m.captured(3).toInt();
		out.push_back(seg);
	}
	return out;
}

static QPainterPath buildPathFromVertsAndPrims(const QVector<LbVertex> &verts, const QVector<LbSeg> &segs) {
	QPainterPath path;
	if (verts.isEmpty()) {
		return path;
	}

	int current = 0;
	path.moveTo(verts[0].p);

	for (const auto &seg : segs) {
		if (seg.from < 0 || seg.from >= verts.size() || seg.to < 0 || seg.to >= verts.size()) {
			continue;
		}
		if (seg.from != current) {
			path.moveTo(verts[seg.from].p);
			current = seg.from;
		}

		if (seg.kind == QChar('L')) {
			path.lineTo(verts[seg.to].p);
			current = seg.to;
			continue;
		}
		if (seg.kind == QChar('B')) {
			// LightBurn VertList stores two handles per vertex, but empirically the meaning is:
			//   c0 = outgoing handle from this vertex
			//   c1 = incoming handle to this vertex
			// So for a cubic segment from->to, we use (from.c0, to.c1).
			const QPointF c1 = verts[seg.from].c0;
			const QPointF c2 = verts[seg.to].c1;
			path.cubicTo(c1, c2, verts[seg.to].p);
			current = seg.to;
			continue;
		}
	}

	return path;
}

static QRectF transformedBounds(const SvgShape &shape) {
	QRectF b;
	switch (shape.type) {
		case SvgShapeType::Rect: {
			// LightBurn stores rects centered at origin: QRectF(-w/2, -h/2, w, h).
			// Must use shape.rect directly — not (0,0,w,h) — to get the correct bounds offset.
			b = shape.rect;
			break;
		}
		case SvgShapeType::Path: {
			b = shape.path.boundingRect();
			break;
		}
		case SvgShapeType::Image: {
			// Same as Rect: use the actual stored rect, not a (0,0,w,h) approximation.
			b = shape.rect;
			break;
		}
		case SvgShapeType::Text: {
			// Rough fallback.
			b = QRectF(0, 0, 1, 1);
			break;
		}
		default:
			b = QRectF();
			break;
	}
	QRectF mapped = shape.transform.mapRect(b);
	mapped.translate(shape.translate);
	return mapped;
}

static void normalizeDocToPositiveSpace(SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	if (bounds.isNull() || bounds.isEmpty()) {
		return;
	}
	// Always normalize to (0, 0) origin — positive offsets still create empty dead space on the canvas.
	const QPointF delta(-bounds.left(), -bounds.top());
	if (qFuzzyIsNull(delta.x()) && qFuzzyIsNull(delta.y())) {
		return;
	}
	for (auto &s : doc.shapes) {
		s.translate += delta;
	}
}

static bool parseBoolAttr(const QString &s) {
	const QString v = s.trimmed().toLower();
	return (v == "1" || v == "true" || v == "yes" || v == "on");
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

static void applyMirrorIfNeeded(SvgDocument &doc, bool mirrorX, bool mirrorY) {
	if (!mirrorX && !mirrorY) {
		return;
	}
	const QRectF bounds = computeDocBounds(doc);
	if (bounds.isNull() || bounds.isEmpty()) {
		return;
	}
	const double cx = (bounds.left() + bounds.right()) * 0.5;
	const double cy = (bounds.top() + bounds.bottom()) * 0.5;

	QTransform m;
	m.translate(cx, cy);
	// LightBurn UI semantics: MirrorX flips left/right (X), MirrorY flips top/bottom (Y).
	m.scale(mirrorX ? -1.0 : 1.0, mirrorY ? -1.0 : 1.0);
	m.translate(-cx, -cy);

	for (auto &s : doc.shapes) {
		// Imported shapes use transform (and typically no separate translate), so pre-multiply.
		s.transform = m * s.transform;
	}
}

static int ensureLayerForCutIndex(SvgDocument &doc, QHash<int, int> &cutIndexToLayerIndex, int cutIndex, const GcodeSettings &defaults) {
	if (cutIndexToLayerIndex.contains(cutIndex)) {
		return cutIndexToLayerIndex.value(cutIndex);
	}
	SvgLayer layer;
	layer.name = QString("Cut %1").arg(cutIndex);
	layer.color = lightburnPaletteColor(cutIndex);
	layer.feedRateMmPerMin = defaults.feedRateMmPerMin;
	layer.powerS = defaults.powerS;
	const int idx = doc.layers.size();
	cutIndexToLayerIndex.insert(cutIndex, idx);
	doc.layers.push_back(layer);
	return idx;
}

static void parseShapeElement(QXmlStreamReader &xs,
							 const QTransform &parentXform,
							 const QString &baseDir,
							 SvgDocument &doc,
							 QHash<int, int> &cutIndexToLayerIndex,
							 const GcodeSettings &defaults,
							 QHash<int, QString> &vertListById,
							 QHash<int, QString> &primListById) {
	if (!xs.isStartElement() || xs.name() != QLatin1String("Shape")) {
		return;
	}

	const QXmlStreamAttributes a = xs.attributes();
	const QString type = a.value("Type").toString().trimmed();
	int cutIndex = 0;
	if (a.hasAttribute("CutIndex")) {
		toInt(a.value("CutIndex").toString(), cutIndex);
	}
	int vertId = -1;
	int primId = -1;
	if (a.hasAttribute("VertID")) {
		toInt(a.value("VertID").toString(), vertId);
	}
	if (a.hasAttribute("PrimID")) {
		toInt(a.value("PrimID").toString(), primId);
	}
	const int layerIdx = ensureLayerForCutIndex(doc, cutIndexToLayerIndex, cutIndex, defaults);

	std::optional<QTransform> localXform;
	QString vertList;
	QString primList;
	QString backupVert;
	QString backupPrim;
	std::optional<QTransform> backupXform;

	// For groups, children should inherit the group transform.
	QTransform currentGroupXform = parentXform;

	// Parse nested contents.
	while (!xs.atEnd()) {
		xs.readNext();
		if (xs.isEndElement() && xs.name() == QLatin1String("Shape")) {
			break;
		}
		if (!xs.isStartElement()) {
			continue;
		}
		const auto n = xs.name();
		if (n == QLatin1String("XForm")) {
			const auto xf = parseXFormText(xs.readElementText());
			if (xf.has_value()) {
				localXform = *xf;
				currentGroupXform = parentXform * (*xf);
			}
			continue;
		}
		if (n == QLatin1String("VertList")) {
			vertList = xs.readElementText();
			if (vertId >= 0 && !vertList.trimmed().isEmpty()) {
				vertListById.insert(vertId, vertList);
			}
			continue;
		}
		if (n == QLatin1String("PrimList")) {
			primList = xs.readElementText();
			if (primId >= 0 && !primList.trimmed().isEmpty()) {
				primListById.insert(primId, primList);
			}
			continue;
		}
		if (n == QLatin1String("BackupPath")) {
			// Parse a BackupPath subtree (commonly used by Text objects).
			while (!xs.atEnd()) {
				xs.readNext();
				if (xs.isEndElement() && xs.name() == QLatin1String("BackupPath")) {
					break;
				}
				if (!xs.isStartElement()) {
					continue;
				}
				if (xs.name() == QLatin1String("XForm")) {
					backupXform = parseXFormText(xs.readElementText());
					continue;
				}
				if (xs.name() == QLatin1String("VertList")) {
					backupVert = xs.readElementText();
					continue;
				}
				if (xs.name() == QLatin1String("PrimList")) {
					backupPrim = xs.readElementText();
					continue;
				}
				xs.skipCurrentElement();
			}
			continue;
		}
		if (n == QLatin1String("Children")) {
			// LightBurn groups commonly wrap child shapes in a <Children> container.
			// Do not skip it; allow the stream to naturally visit nested <Shape> elements.
			continue;
		}
		if (n == QLatin1String("Shape")) {
			// Nested shapes (Group)
			parseShapeElement(xs, currentGroupXform, baseDir, doc, cutIndexToLayerIndex, defaults, vertListById, primListById);
			continue;
		}

		xs.skipCurrentElement();
	}

	if (type.compare("Group", Qt::CaseInsensitive) == 0) {
		// Group has no geometry of its own.
		return;
	}

	SvgShape shape;
	shape.layerIndex = layerIdx;
	shape.style.stroke = doc.layers[layerIdx].color;
	shape.style.strokeWidth = 1.0;
	shape.style.fill = Qt::transparent;
	shape.style.fillNone = true;
	{
		// The canvas rendering pipeline (setShapePositionAndTransform) expects the world
		// translation in shape.translate and the rotation/scale/shear in shape.transform with
		// dx=0, dy=0. Split the composed XForm here so the item renders at the correct position.
		const QTransform composed = parentXform * localXform.value_or(QTransform());
		shape.translate = QPointF(composed.dx(), composed.dy());
		shape.transform.setMatrix(composed.m11(), composed.m12(), composed.m13(),
								  composed.m21(), composed.m22(), composed.m23(),
								  0.0, 0.0, composed.m33());
	}

	if (type.compare("Rect", Qt::CaseInsensitive) == 0) {
		double w = 0.0, h = 0.0;
		toDouble(a.value("W").toString(), w);
		toDouble(a.value("H").toString(), h);
		shape.type = SvgShapeType::Rect;
		// LightBurn positions shapes by their center via XForm, so anchor the
		// local rect at the center (matching what Bitmap already does).
		shape.rect = QRectF(-w * 0.5, -h * 0.5, w, h);
		doc.shapes.push_back(shape);
		return;
	}

	if (type.compare("Bitmap", Qt::CaseInsensitive) == 0) {
		double w = 0.0, h = 0.0;
		toDouble(a.value("W").toString(), w);
		toDouble(a.value("H").toString(), h);
		shape.type = SvgShapeType::Image;
		// LightBurn bitmap shapes are positioned via XForm; empirically the transform
		// translates the bitmap's center. Anchor the local rect at the center so that
		// translation places it correctly.
		shape.rect = QRectF(-w * 0.5, -h * 0.5, w, h);

		const QString data = a.value("Data").toString();
		if (!data.trimmed().isEmpty()) {
			shape.href = QString("data:image/png;base64,%1").arg(data.trimmed());
		} else {
			const QString fileAttr = a.value("File").toString();
			if (!fileAttr.trimmed().isEmpty()) {
				QFileInfo fi(fileAttr);
				QString resolved = fileAttr;
				if (fi.isRelative()) {
					resolved = QFileInfo(QDir(baseDir), fileAttr).absoluteFilePath();
				}
				shape.href = QUrl::fromLocalFile(resolved).toString();
			}
		}
		doc.shapes.push_back(shape);
		return;
	}

	if (type.compare("Path", Qt::CaseInsensitive) == 0) {
		// LightBurn may de-duplicate vertex/primitive lists: shapes reference shared lists by VertID/PrimID
		// and can omit <VertList>/<PrimList> within the shape.
		QString vList = vertList;
		QString pList = primList;
		if (vList.trimmed().isEmpty() && vertId >= 0 && vertListById.contains(vertId)) {
			vList = vertListById.value(vertId);
		}
		if (pList.trimmed().isEmpty() && primId >= 0 && primListById.contains(primId)) {
			pList = primListById.value(primId);
		}
		const QVector<LbVertex> verts = parseVertList(vList);
		const QVector<LbSeg> segs = parsePrimList(pList, verts.size());
		shape.type = SvgShapeType::Path;
		shape.path = buildPathFromVertsAndPrims(verts, segs);
		doc.shapes.push_back(shape);
		return;
	}

	if (type.compare("Ellipse", Qt::CaseInsensitive) == 0) {
		double rx = 0.0, ry = 0.0;
		toDouble(a.value("Rx").toString(), rx);
		toDouble(a.value("Ry").toString(), ry);
		if (rx > 0.0 && ry > 0.0) {
			// LightBurn Ellipse: Rx/Ry are semi-axes; the XForm translates the center (same
			// convention as Rect/Bitmap). Synthesize as a closed QPainterPath arc pair.
			QPainterPath ep;
			ep.addEllipse(QPointF(0.0, 0.0), rx, ry);
			shape.type = SvgShapeType::Path;
			shape.path = ep;
			doc.shapes.push_back(shape);
		}
		return;
	}

	if (type.compare("Text", Qt::CaseInsensitive) == 0) {
		// Prefer BackupPath if available (keeps appearance consistent even if font is missing).
		if (!backupVert.isEmpty() && !backupPrim.isEmpty()) {
			SvgShape s2 = shape;
			s2.type = SvgShapeType::Path;
			const QVector<LbVertex> verts = parseVertList(backupVert);
			const QVector<LbSeg> segs = parsePrimList(backupPrim, verts.size());
			s2.path = buildPathFromVertsAndPrims(verts, segs);
			const QTransform localBackup = backupXform.value_or(localXform.value_or(QTransform()));
			const QTransform composedBackup = parentXform * localBackup;
			s2.translate = QPointF(composedBackup.dx(), composedBackup.dy());
			s2.transform.setMatrix(composedBackup.m11(), composedBackup.m12(), composedBackup.m13(),
								   composedBackup.m21(), composedBackup.m22(), composedBackup.m23(),
								   0.0, 0.0, composedBackup.m33());
			doc.shapes.push_back(s2);
		} else {
			shape.type = SvgShapeType::Text;
			shape.text = a.value("Str").toString();
			double h = 24.0;
			toDouble(a.value("H").toString(), h);
			shape.fontSize = h;
			shape.fontFamily = a.value("Font").toString();
			doc.shapes.push_back(shape);
		}
		return;
	}
}

} // namespace

ParseResult tryParseLightBurnProjectXml(const QByteArray &xmlUtf8, const QString &baseDir, const GcodeSettings &defaults) {
	ParseResult result;
	bool mirrorX = false;
	bool mirrorY = false;

	// Quick sniff.
	const QByteArray head = xmlUtf8.left(256).trimmed();
	if (head.startsWith("PK\x03\x04")) {
		result.reason = "This .lbrn/.lbrn2 appears to be a packaged/zip format. Only XML-based LightBurn files are supported right now.";
		return result;
	}

	{
		QXmlStreamReader root(xmlUtf8);
		while (!root.atEnd()) {
			root.readNext();
			if (!root.isStartElement()) {
				continue;
			}
			if (root.name() == QLatin1String("LightBurnProject")) {
				mirrorX = parseBoolAttr(root.attributes().value("MirrorX").toString());
				mirrorY = parseBoolAttr(root.attributes().value("MirrorY").toString());
				break;
			}
		}
		// ignore errors here; main parser will report.
	}

	QXmlStreamReader xr(xmlUtf8);
	QVector<LbCutSetting> cutSettings;

	auto readValueAttr = [&](const QXmlStreamAttributes &attrs) -> QString {
		return attrs.hasAttribute("Value") ? attrs.value("Value").toString() : QString();
	};

	auto parseCutSettingElement = [&](const QString &type) {
		LbCutSetting cs;
		cs.type = type;
		while (!xr.atEnd()) {
			xr.readNext();
			if (xr.isEndElement() && (xr.name() == QLatin1String("CutSetting") || xr.name() == QLatin1String("CutSetting_Img"))) {
				break;
			}
			if (!xr.isStartElement()) {
				continue;
			}
			const QString key = xr.name().toString();
			const QString val = readValueAttr(xr.attributes());
			if (key.compare("index", Qt::CaseInsensitive) == 0) {
				int v = 0;
				if (toInt(val, v)) cs.index = v;
			} else if (key.compare("name", Qt::CaseInsensitive) == 0) {
				cs.name = val;
			} else if (key.compare("speed", Qt::CaseInsensitive) == 0) {
				toDouble(val, cs.speed);
			} else if (key.compare("maxPower", Qt::CaseInsensitive) == 0) {
				toDouble(val, cs.maxPower);
			} else if (key.compare("interval", Qt::CaseInsensitive) == 0) {
				toDouble(val, cs.interval);
			} else if (key.compare("priority", Qt::CaseInsensitive) == 0) {
				toInt(val, cs.priority);
			} else if (key.compare("passes", Qt::CaseInsensitive) == 0) {
				toInt(val, cs.passes);
			} else if (key.compare("doOutput", Qt::CaseInsensitive) == 0) {
				int v = 1;
				if (toInt(val, v)) cs.doOutput = (v != 0);
			}

			// Consume element (these are typically empty nodes like <speed Value=".."/>)
			if (!xr.isEndElement()) {
				// If it has nested content, skip it.
				xr.skipCurrentElement();
			}
		}
		cutSettings.push_back(cs);
	};

	// Parse the document.
	while (!xr.atEnd()) {
		xr.readNext();
		if (!xr.isStartElement()) {
			continue;
		}
		const auto name = xr.name();
		if (name == QLatin1String("CutSetting")) {
			const QString type = xr.attributes().value("type").toString();
			parseCutSettingElement(type);
			continue;
		}
		if (name == QLatin1String("CutSetting_Img")) {
			const QString type = xr.attributes().value("type").toString();
			parseCutSettingElement(type);
			continue;
		}
		if (name == QLatin1String("Shape")) {
			// Shapes are parsed after layers are built; for now just keep streaming (we'll re-parse with a second pass).
			xr.skipCurrentElement();
			continue;
		}
	}

	if (xr.hasError()) {
		result.reason = QString("XML parse error: %1").arg(xr.errorString());
		return result;
	}

	// Build layer map ordered by (priority, index).
	std::sort(cutSettings.begin(), cutSettings.end(), [](const LbCutSetting &a, const LbCutSetting &b) {
		if (a.priority != b.priority) return a.priority < b.priority;
		return a.index < b.index;
	});

	SvgDocument doc;
	doc.layers.clear();
	doc.shapes.clear();

	QHash<int, int> cutIndexToLayerIndex;
	for (const auto &cs : cutSettings) {
		if (cutIndexToLayerIndex.contains(cs.index)) {
			continue;
		}
		SvgLayer layer;
		layer.name = cs.name.trimmed().isEmpty() ? QString("Cut %1").arg(cs.index) : cs.name.trimmed();
		layer.color = lightburnPaletteColor(cs.index);

		const QString t = cs.type.trimmed().toLower();
		if (t == "tool" || !cs.doOutput) {
			// LightBurn "Tool" layers and layers with doOutput=0 are guide/reference
			// layers — map to Label so they are imported but not sent to the machine.
			layer.opType = LayerOperationType::Label;
			layer.engraveMode = EngraveMode::Line;
			layer.feedRateMmPerMin = defaults.feedRateMmPerMin;
			layer.powerS = 0;
			layer.passes = 1;
			cutIndexToLayerIndex.insert(cs.index, doc.layers.size());
			doc.layers.push_back(layer);
			continue;
		}
		if (t == "scan" || t == "image") {
			layer.opType = LayerOperationType::Engrave;
			layer.engraveMode = EngraveMode::Fill;
			layer.engraveFillIntervalMm = cs.interval;
		} else {
			layer.opType = LayerOperationType::Cut;
			layer.engraveMode = EngraveMode::Line;
			layer.engraveFillIntervalMm = 0.0;
		}

		// LightBurn speeds are commonly stored in mm/s.
		if (cs.speed > 0.0) {
			layer.feedRateMmPerMin = cs.speed * 60.0;
		} else {
			layer.feedRateMmPerMin = defaults.feedRateMmPerMin;
		}
		const double p = std::clamp(cs.maxPower, 0.0, 100.0);
		layer.powerS = static_cast<int>(std::lround(static_cast<double>(defaults.powerS) * (p / 100.0)));
		layer.passes = std::max(1, cs.passes);

		cutIndexToLayerIndex.insert(cs.index, doc.layers.size());
		doc.layers.push_back(layer);
	}

	// Ensure at least one layer.
	if (doc.layers.isEmpty()) {
		SvgLayer layer;
		layer.name = "Imported";
		layer.color = lightburnPaletteColor(0);
		layer.feedRateMmPerMin = defaults.feedRateMmPerMin;
		layer.powerS = defaults.powerS;
		doc.layers.push_back(layer);
		cutIndexToLayerIndex.insert(0, 0);
	}

	// Second pass to actually parse shapes.
	QHash<int, QString> vertListById;
	QHash<int, QString> primListById;
	QXmlStreamReader xs(xmlUtf8);
	while (!xs.atEnd()) {
		xs.readNext();
		if (!xs.isStartElement()) {
			continue;
		}
		if (xs.name() != QLatin1String("Shape")) {
			continue;
		}
		parseShapeElement(xs, QTransform(), baseDir, doc, cutIndexToLayerIndex, defaults, vertListById, primListById);
	}

	if (xs.hasError()) {
		result.reason = QString("XML parse error (shapes): %1").arg(xs.errorString());
		return result;
	}

	normalizeDocToPositiveSpace(doc);
	// Note: LightBurn's MirrorX/MirrorY are often machine/output settings rather than a geometric
	// transform of the design for editing. Applying them here can make the imported canvas appear
	// mirrored relative to the thumbnail/UI. For editing parity, we currently ignore these flags.
	// applyMirrorIfNeeded(doc, mirrorX, mirrorY);

	// Derive document size from bounds.
	QRectF bounds = computeDocBounds(doc);
	if (bounds.isNull() || bounds.isEmpty()) {
		bounds = QRectF(0, 0, defaults.canvasWidthMm, defaults.canvasHeightMm);
	}

	const double w = std::max(1.0, bounds.right());
	const double h = std::max(1.0, bounds.bottom());
	// Use explicit mm units to avoid the default px->mm conversion in structured parsing.
	doc.width = QString::number(w, 'f', 3) + "mm";
	doc.height = QString::number(h, 'f', 3) + "mm";
	doc.viewBox = QString("0 0 %1 %2").arg(QString::number(w, 'f', 3), QString::number(h, 'f', 3));

	result.doc = doc;
	return result;
}

} // namespace laserapp
