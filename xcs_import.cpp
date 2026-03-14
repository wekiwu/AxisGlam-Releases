// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "xcs_import.h"

#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QStringList>
#include <QtGui/QColor>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QtGui/QPainterPath>
#include <QtGui/QTransform>

#include <algorithm>
#include <cmath>

namespace laserapp {

struct LayerSpec {
	QString key;   // typically a color like #rrggbb
	QString name;
	QColor color;
	int order = 999999;
};

struct LayerUsageStats {
	int pathCount = 0;
	int bitmapCount = 0;
	int fillPathCount = 0;
	int strokePathCount = 0;
};

// Forward declarations
QString escapeXml(const QString &s);
QRectF transformedBounds(const SvgShape &shape);
void normalizeDocToPositiveSpace(SvgDocument &doc);
QRectF computeDocBounds(const SvgDocument &doc);
QColor parseColorLenient(const QString &s, const QColor &fallback);
QString sanitizeLayerName(QString name);
struct LayerProcessSettings {
	double  feedRateMmPerMin = -1.0;  // -1 = use GcodeSettings default
	double  powerPercent     = -1.0;  // 0-100, -1 = use GcodeSettings default
	int     passes           = 1;
	QString processingType;           // "FILL_VECTOR_ENGRAVING", "VECTOR_ENGRAVING", "VECTOR_CUTTING", etc.
};
QString buildLayersAttr(const QVector<LayerSpec> &layers, const QHash<QString, LayerUsageStats> &usageByLayerName,
						  const QHash<QString, LayerProcessSettings> &processSettings,
						  const GcodeSettings &defaults);
double readJsonDouble(const QJsonObject &o, const char *key, double fallback = 0.0);
QString readJsonString(const QJsonObject &o, const char *key);

QString escapeXml(const QString &s) {
	QString out;
	out.reserve(s.size() + 16);
	for (const QChar ch : s) {
		switch (ch.unicode()) {
			case '&': out += "&amp;"; break;
			case '<': out += "&lt;"; break;
			case '>': out += "&gt;"; break;
			case '"': out += "&quot;"; break;
			case '\'': out += "&apos;"; break;
			default: out += ch; break;
		}
	}
	return out;
}

QRectF transformedBounds(const SvgShape &shape) {
	QRectF b;
	switch (shape.type) {
		case SvgShapeType::Rect: {
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		}
		case SvgShapeType::Path: {
			b = shape.path.boundingRect();
			break;
		}
		case SvgShapeType::Image: {
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		}
		case SvgShapeType::Text: {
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

void normalizeDocToPositiveSpace(SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	if (bounds.isNull() || bounds.isEmpty()) {
		return;
	}
	if (bounds.left() >= 0.0 && bounds.top() >= 0.0) {
		return;
	}
	const QPointF delta(-bounds.left(), -bounds.top());
	for (auto &s : doc.shapes) {
		s.translate += delta;
	}
}

QRectF computeDocBounds(const SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	return bounds;
}

QColor parseColorLenient(const QString &s, const QColor &fallback) {
	QColor c = QColor::fromString(s.trimmed());
	if (c.isValid()) {
		return c;
	}
	// Some XCS fields appear as integer colors.
	bool ok = false;
	const uint v = s.trimmed().toUInt(&ok);
	if (ok) {
		const QColor c2 = QColor::fromRgb(v & 0x00ffffff);
		if (c2.isValid()) return c2;
	}
	return fallback;
}

QString sanitizeLayerName(QString name) {
	name = name.trimmed();
	name.replace(';', ' ');
	name.replace('|', ' ');
	if (name.isEmpty()) {
		name = "Layer";
	}
	return name;
}

QString buildLayersAttr(const QVector<LayerSpec> &layers, const QHash<QString, LayerUsageStats> &usageByLayerName,
						  const QHash<QString, LayerProcessSettings> &processSettings,
						  const GcodeSettings &defaults) {
	QStringList parts;
	parts.reserve(layers.size());
	for (const auto &ls : layers) {
		const QString name = sanitizeLayerName(ls.name);
		const QString color = ls.color.isValid() ? ls.color.name(QColor::HexRgb) : QString("#000000");
		const LayerUsageStats usage = usageByLayerName.value(name);
		const auto lpsIt = processSettings.constFind(name);
		const LayerProcessSettings *lps = (lpsIt != processSettings.constEnd()) ? &lpsIt.value() : nullptr;

		const QString nameLower = name.toLower();
		const bool hasBitmap = usage.bitmapCount > 0;
		const bool hasFillPath = usage.fillPathCount > 0;
		const bool hasPath = usage.pathCount > 0;
		const bool hasLinePath = usage.strokePathCount > 0;

		const bool nameSuggestsCut = nameLower.contains(QStringLiteral("cut"));
		const bool nameSuggestsScore =
			nameLower.contains(QStringLiteral("score")) || nameLower.contains(QStringLiteral("line"));
		const bool nameSuggestsFill =
			nameLower.contains(QStringLiteral("engrave")) || nameLower.contains(QStringLiteral("fill")) ||
			nameLower.contains(QStringLiteral("bitmap")) || nameLower.contains(QStringLiteral("image")) ||
			nameLower.contains(QStringLiteral("photo")) || nameLower.contains(QStringLiteral("raster"));

		QString opType = QStringLiteral("engrave");
		QString engraveMode = QStringLiteral("fill");
		if (lps && !lps->processingType.isEmpty()) {
			// Use the exact XCS processing type when available.
			if (lps->processingType == QStringLiteral("VECTOR_CUTTING")) {
				opType = QStringLiteral("cut");
				engraveMode = QStringLiteral("line");
			} else if (lps->processingType == QStringLiteral("VECTOR_ENGRAVING")) {
				opType = QStringLiteral("engrave");
				engraveMode = QStringLiteral("line");
			} else {
				// FILL_VECTOR_ENGRAVING, BITMAP_ENGRAVING, etc.
				opType = QStringLiteral("engrave");
				engraveMode = QStringLiteral("fill");
			}
		} else if (hasBitmap || hasFillPath || nameSuggestsFill) {
			opType = QStringLiteral("engrave");
			engraveMode = QStringLiteral("fill");
		} else if (nameSuggestsCut) {
			opType = QStringLiteral("cut");
			engraveMode = QStringLiteral("line");
		} else if (hasLinePath || hasPath || nameSuggestsScore) {
			// Prefer line engrave (Score semantics) for vector-only content when cut intent is unknown.
			opType = QStringLiteral("engrave");
			engraveMode = QStringLiteral("line");
		}

		const double feedRate = (lps && lps->feedRateMmPerMin > 0.0) ? lps->feedRateMmPerMin : defaults.feedRateMmPerMin;
		// XCS stores power as 0-100 percent; AxisGlam powerS uses GRBL 0-1000 S-value scale.
		const double power    = (lps && lps->powerPercent  >= 0.0)   ? lps->powerPercent * 10.0 : defaults.powerS;
		const int    passes   = (lps && lps->passes > 0)             ? lps->passes           : 1;

		// name|color|opType|engraveMode|fillInterval|feed|power|passes
		parts << QString("%1|%2|%3|%4|%5|%6|%7|%8")
					 .arg(name,
						  color,
						  opType,
						  engraveMode,
						  QString::number(0.0, 'f', 3),
						  QString::number(feedRate, 'f', 3),
						  QString::number(power),
						  QString::number(passes));
	}
	return parts.join(';');
}

double readJsonDouble(const QJsonObject &o, const char *key, double fallback) {
	const QJsonValue v = o.value(QLatin1String(key));
	if (v.isDouble()) return v.toDouble();
	if (v.isString()) {
		bool ok = false;
		double d = v.toString().trimmed().toDouble(&ok);
		if (ok) return d;
	}
	return fallback;
}

QString readJsonString(const QJsonObject &o, const char *key) {
	const QJsonValue v = o.value(QLatin1String(key));
	return v.isString() ? v.toString() : QString();
}

ParseResult tryParseXcsProjectJson(const QByteArray &jsonUtf8, const QString & /*baseDir*/, const GcodeSettings &defaults) {
	ParseResult result;
	const QByteArray head = jsonUtf8.left(64).trimmed();
	if (head.isEmpty() || (!head.startsWith('{') && !head.startsWith('['))) {
		result.reason = "Not a JSON XCS project.";
		return result;
	}

	QJsonParseError err;
	const QJsonDocument jd = QJsonDocument::fromJson(jsonUtf8, &err);
	if (jd.isNull() || err.error != QJsonParseError::NoError) {
		result.reason = QString("JSON parse error: %1").arg(err.errorString());
		return result;
	}
	if (!jd.isObject()) {
		result.reason = "XCS JSON root is not an object.";
		return result;
	}

	const QJsonObject root = jd.object();
	const QJsonValue canvasV = root.value(QLatin1String("canvas"));
	if (!canvasV.isArray()) {
		result.reason = "XCS JSON missing 'canvas' array.";
		return result;
	}
	const QJsonArray canvasArr = canvasV.toArray();
	if (canvasArr.isEmpty() || !canvasArr[0].isObject()) {
		result.reason = "XCS JSON has empty/invalid 'canvas' array.";
		return result;
	}
	const QJsonObject canvas0 = canvasArr[0].toObject();

	// Older XCS files (pre-v2.4, no extendInfo) store element positions in mm.
	// Newer files embed a canvas extendInfo object and use CSS pixels (96 DPI).
	const bool hasCssPxCoords = canvas0.contains(QLatin1String("extendInfo"))
		&& canvas0.value(QLatin1String("extendInfo")).isObject()
		&& !canvas0.value(QLatin1String("extendInfo")).toObject().isEmpty();

	// Collect layers from ALL canvas pages. Page 1 wins on name conflicts.
	QVector<LayerSpec> layers;
	QSet<QString> layerKeysSeen;
	for (int ci = 0; ci < canvasArr.size(); ++ci) {
		if (!canvasArr[ci].isObject()) continue;
		const QJsonObject cv = canvasArr[ci].toObject();
		if (!cv.contains(QLatin1String("layerData")) || !cv.value(QLatin1String("layerData")).isObject()) continue;
		const QJsonObject layerData = cv.value(QLatin1String("layerData")).toObject();
		for (auto it = layerData.begin(); it != layerData.end(); ++it) {
			if (!it.value().isObject()) continue;
			if (layerKeysSeen.contains(it.key())) continue; // page 1 wins
			layerKeysSeen.insert(it.key());
			LayerSpec ls;
			ls.key = it.key();
			ls.color = QColor::fromString(it.key());
			const QJsonObject lo = it.value().toObject();
			ls.name = lo.value(QLatin1String("name")).toString();
			// XCS uses i18n template syntax for built-in color layers, e.g. "{Red}", "{Blue}".
			// Strip the braces to get a clean display name.
			if (ls.name.startsWith(QLatin1Char('{')) && ls.name.endsWith(QLatin1Char('}')))
				ls.name = ls.name.mid(1, ls.name.length() - 2);
			ls.order = lo.value(QLatin1String("order")).toInt(999999);
			if (ls.name.trimmed().isEmpty()) ls.name = ls.key;
			if (!ls.color.isValid())
				ls.color = QGuiApplication::palette().color(QPalette::Text);
			layers.push_back(std::move(ls));
		}
	}

	std::stable_sort(layers.begin(), layers.end(), [](const LayerSpec &a, const LayerSpec &b) {
		if (a.order != b.order) return a.order < b.order;
		return a.name.toLower() < b.name.toLower();
	});

	// Ensure unique layer names.
	QSet<QString> used;
	for (auto &ls : layers) {
		QString base = sanitizeLayerName(ls.name);
		QString name = base;
		int suffix = 2;
		while (used.contains(name)) {
			name = QString("%1 (%2)").arg(base).arg(suffix++);
		}
		ls.name = name;
		used.insert(name);
	}

	// XCS canvas positions are in CSS pixels (96 DPI). Multiply by this to get mm.
	static constexpr double kCssPxToMm = 25.4 / 96.0;
	const double kUnitScale = hasCssPxCoords ? kCssPxToMm : 1.0;

	// Parse per-element process settings from device.data.displays.
	// device.data is a serialised Map with two known wire formats:
	//   Old: {"dataType":"Map","value":[canvasIdString, settingsObj, ...]}
	//   New: {"dataType":"Map","value":[[canvasIdString, settingsObj], ...]}
	// settingsObj.displays is also a Map: {"dataType":"Map","value":[[elemId,{processingType,data}],...]}.
	QHash<QString, QJsonObject> elemProcessMap;
	{
		const QJsonObject deviceObj = root.value(QLatin1String("device")).toObject();
		const QJsonObject deviceData = deviceObj.value(QLatin1String("data")).toObject();
		const QJsonArray deviceDataValues = deviceData.value(QLatin1String("value")).toArray();
		for (int i = 0; i < deviceDataValues.size(); ++i) {
			QJsonObject settingsObj;
			if (deviceDataValues[i].isObject()) {
				// Old format: element is directly the settings object.
				settingsObj = deviceDataValues[i].toObject();
			} else if (deviceDataValues[i].isArray()) {
				// New format: element is a [canvasId, settingsObj] pair.
				const QJsonArray kv = deviceDataValues[i].toArray();
				if (kv.size() >= 2 && kv[1].isObject())
					settingsObj = kv[1].toObject();
			}
			if (settingsObj.isEmpty()) continue;
			const QJsonObject disp = settingsObj.value(QLatin1String("displays")).toObject();
			const QJsonArray pairs = disp.value(QLatin1String("value")).toArray();
			for (const QJsonValue &pv : pairs) {
				if (!pv.isArray()) continue;
				const QJsonArray pair = pv.toArray();
				if (pair.size() < 2 || !pair[0].isString() || !pair[1].isObject()) continue;
				elemProcessMap.insert(pair[0].toString(), pair[1].toObject());
			}
			if (!elemProcessMap.isEmpty()) break;
		}
	}

	// Per-layer process settings derived from device.data during element iteration.
	QHash<QString, LayerProcessSettings> layerProcessByName;
	// Bitmap-specific process settings tracked separately for mixed-content layer splitting.
	QHash<QString, LayerProcessSettings> layerBitmapProcessByName;

	QHash<QString, LayerUsageStats> usageByLayerName;

	// Collect displays from ALL canvas pages into one list.
	QJsonArray displays;
	for (int ci = 0; ci < canvasArr.size(); ++ci) {
		if (!canvasArr[ci].isObject()) continue;
		const QJsonObject cv = canvasArr[ci].toObject();
		const QJsonValue dispV = cv.value(QLatin1String("displays"));
		if (dispV.isArray()) {
			const QJsonArray pageDisplays = dispV.toArray();
			for (const QJsonValue &v : pageDisplays)
				displays.append(v);
		}
	}
	if (displays.isEmpty()) {
		result.reason = "XCS project has no displays to import.";
		return result;
	}

	struct PendingShape {
		QString svgMarkup;
		QString layerName;
		QColor layerColor;
		double approxRight = 0.0;
		double approxBottom = 0.0;
		bool isBitmap = false; // true for BITMAP elements; used for per-layer split detection
	};
	QVector<PendingShape> pending;
	pending.reserve(displays.size());
	double rawMinX = std::numeric_limits<double>::max();
	double rawMinY = std::numeric_limits<double>::max();
	double rawMaxX = std::numeric_limits<double>::lowest();
	double rawMaxY = std::numeric_limits<double>::lowest();
	bool hasRawBounds = false;

	auto layerNameForTag = [&](const QString &tag, const QString &colorText) -> std::pair<QString, QColor> {
		const QString t = tag.trimmed();
		QColor c = parseColorLenient(colorText, QGuiApplication::palette().color(QPalette::Text));
		if (c.isValid() && !c.alpha()) {
			c.setAlpha(255);
		}
		for (const auto &ls : layers) {
			if (!t.isEmpty() && ls.key == t) {
				return {ls.name, ls.color};
			}
			if (c.isValid() && ls.color.isValid() && ls.color.name(QColor::HexRgb) == c.name(QColor::HexRgb)) {
				return {ls.name, ls.color};
			}
		}
		QString fallbackName = !t.isEmpty() ? t : QString("Layer %1").arg(layers.size() + 1);
		fallbackName = sanitizeLayerName(fallbackName);
		return {fallbackName, c.isValid() ? c : QGuiApplication::palette().color(QPalette::Text)};
	};

	for (const auto &dv : displays) {
		if (!dv.isObject()) continue;
		const QJsonObject d = dv.toObject();

		// Skip hidden elements — they are construction/guide layers not meant for output.
		if (!d.value(QLatin1String("visible")).toBool(true)) continue;
		if (!d.value(QLatin1String("visibleState")).toBool(true)) continue;

		const QString type = readJsonString(d, "type").trimmed().toUpper();
		if (type != "PATH" && type != "BITMAP" &&
			type != "CIRCLE" && type != "ELLIPSE" && type != "LINE" && type != "RECT" &&
			type != "POLYGON" && type != "TEXT") {
			continue;
		}

		const QString layerTag = readJsonString(d, "layerTag");
		const QString layerColorText = readJsonString(d, "layerColor");
		auto [lname, lcolor] = layerNameForTag(layerTag, layerColorText);

		// Look up per-element process settings from device.data.value[1].displays.
		const QString elemId = readJsonString(d, "id");
		double elemFeedRate = defaults.feedRateMmPerMin;
		double elemPower    = defaults.powerS;
		int    elemPasses   = 1;
		QString elemProcessingType;
		if (!elemId.isEmpty() && elemProcessMap.contains(elemId)) {
			const QJsonObject eps = elemProcessMap[elemId];
			elemProcessingType = readJsonString(eps, "processingType");
			const QJsonObject epsData = eps.value(QLatin1String("data")).toObject();
			if (epsData.contains(elemProcessingType)) {
				const QJsonObject opEntry = epsData.value(elemProcessingType).toObject();
				const QString matType = readJsonString(opEntry, "materialType");
				const QJsonObject param = opEntry.value(QLatin1String("parameter")).toObject();
				QJsonObject activeParam;
				if (!matType.isEmpty() && param.contains(matType)) {
					activeParam = param.value(matType).toObject();
				} else if (param.contains(QLatin1String("customize"))) {
					activeParam = param.value(QLatin1String("customize")).toObject();
				} else if (param.contains(QLatin1String("official"))) {
					activeParam = param.value(QLatin1String("official")).toObject();
				}
				if (!activeParam.isEmpty()) {
					// XCS stores speed in mm/s; GcodeSettings uses mm/min.
					const double speedMms = readJsonDouble(activeParam, "speed", -1.0);
					if (speedMms > 0.0) elemFeedRate = speedMms * 60.0;
					const double pwr = readJsonDouble(activeParam, "power", -1.0);
					if (pwr >= 0.0) elemPower = pwr;
					const int rep = activeParam.value(QLatin1String("repeat")).toInt(1);
					if (rep > 0) elemPasses = rep;
				}
			}
		}
		// Store per-layer settings on first encounter (all elements in a layer share the same settings).
		if (!layerProcessByName.contains(lname)) {
			LayerProcessSettings lps;
			lps.feedRateMmPerMin = elemFeedRate;
			lps.powerPercent     = elemPower;
			lps.passes           = elemPasses;
			lps.processingType   = elemProcessingType;
			layerProcessByName.insert(lname, lps);
		}
		// Always record the most recent bitmap-specific settings for mixed-layer split detection.
		if (type == QStringLiteral("BITMAP")) {
			LayerProcessSettings bLps;
			bLps.feedRateMmPerMin = elemFeedRate;
			bLps.powerPercent     = elemPower;
			bLps.passes           = elemPasses;
			bLps.processingType   = elemProcessingType;
			layerBitmapProcessByName.insert(lname, bLps);
		}

		double sx = 1.0;
		double sy = 1.0;
		if (d.contains(QLatin1String("scale")) && d.value(QLatin1String("scale")).isObject()) {
			const QJsonObject so = d.value(QLatin1String("scale")).toObject();
			sx = readJsonDouble(so, "x", 1.0);
			sy = readJsonDouble(so, "y", 1.0);
		}
		if (std::abs(sx) < 1e-9) sx = 1.0;
		if (std::abs(sy) < 1e-9) sy = 1.0;

		// Bounding box of this element in CSS pixels (canvas space).
		const double wPx = readJsonDouble(d, "width", 0.0);
		const double hPx = readJsonDouble(d, "height", 0.0);
		const double rawX = readJsonDouble(d, "x", 0.0);
		const double rawY = readJsonDouble(d, "y", 0.0);
		// Track raw geometry bounds in mm (converted from CSS px).
		if (wPx > 0.0 && hPx > 0.0) {
			rawMinX = std::min(rawMinX, rawX * kUnitScale);
			rawMinY = std::min(rawMinY, rawY * kUnitScale);
			rawMaxX = std::max(rawMaxX, (rawX + wPx) * kUnitScale);
			rawMaxY = std::max(rawMaxY, (rawY + hPx) * kUnitScale);
			hasRawBounds = true;
		}

		const double offsetX = readJsonDouble(d, "offsetX", 0.0);
		const double offsetY = readJsonDouble(d, "offsetY", 0.0);
		const double angleDeg = readJsonDouble(d, "angle", 0.0);

		// XCS positions and scale factors are in CSS pixels (96 DPI). Convert to mm so that
		// SVG user units (which equal mm in our generated SVG) are correct.
		// XCS uses a Pixi.js transform model: canvas = T(offsetX,offsetY) * R(angle) * S(sx,sy) * local.
		// This means: scale first, then rotate around the local origin (pivot={0,0}), then translate
		// to (offsetX,offsetY). In SVG, transforms are applied right-to-left, so the string order is
		// translate → rotate → scale (= SVG application order scale → rotate → translate).
		const double mxx = sx * kUnitScale;
		const double myy = sy * kUnitScale;
		const double mtx = offsetX * kUnitScale;
		const double mty = offsetY * kUnitScale;
		QString transform;
		if (qFuzzyIsNull(angleDeg)) {
			// No rotation: collapse translate+scale into a single matrix for compactness.
			transform = QString("matrix(%1 0 0 %2 %3 %4)")
				.arg(QString::number(mxx, 'f', 9), QString::number(myy, 'f', 9),
					 QString::number(mtx, 'f', 6), QString::number(mty, 'f', 6));
		} else {
			// Rotation: translate(offsetX*k offsetY*k) rotate(angle) scale(sx*k sy*k).
			// The local pivot (0,0) ends up at (offsetX*k, offsetY*k) in SVG mm space;
			// rotation is around that anchor point.
			transform = QString("translate(%1 %2) rotate(%3) scale(%4 %5)")
				.arg(QString::number(mtx, 'f', 6),
					 QString::number(mty, 'f', 6),
					 QString::number(angleDeg, 'f', 6),
					 QString::number(mxx, 'f', 9),
					 QString::number(myy, 'f', 9));
		}

		PendingShape pp;
		pp.layerName = lname;
		pp.layerColor = lcolor.isValid() ? lcolor : QGuiApplication::palette().color(QPalette::Text);
		pp.approxRight  = (rawX + std::max(0.0, wPx)) * kUnitScale;
		pp.approxBottom = (rawY + std::max(0.0, hPx)) * kUnitScale;

		// For primitive shape types without a dPath field, synthesize an equivalent SVG path
		// in local coordinates so they can be processed identically to PATH elements.
		QString syntheticDPath;
		if (type == "CIRCLE" || type == "ELLIPSE") {
			// Local origin = top-left of bounding box. Ellipse centre = (rxL, ryL) in local coords.
			const double rxL = (wPx > 0.0 && std::abs(sx) > 1e-9) ? wPx / (2.0 * sx) : 0.0;
			const double ryL = (hPx > 0.0 && std::abs(sy) > 1e-9) ? hPx / (2.0 * sy) : 0.0;
			if (rxL > 0.0 && ryL > 0.0) {
				// Two 180-degree arcs from left point (0, ryL) to right point (2*rxL, ryL).
				syntheticDPath = QString("M 0 %1 A %2 %1 0 1 0 %3 %1 A %2 %1 0 1 0 0 %1 Z")
					.arg(QString::number(ryL, 'f', 6))
					.arg(QString::number(rxL, 'f', 6))
					.arg(QString::number(2.0 * rxL, 'f', 6));
			}
		} else if (type == "LINE") {
			double epX = 0.0, epY = 0.0;
			if (d.contains(QLatin1String("endPoint")) && d.value(QLatin1String("endPoint")).isObject()) {
				const QJsonObject epObj = d.value(QLatin1String("endPoint")).toObject();
				epX = readJsonDouble(epObj, "x", 0.0);
				epY = readJsonDouble(epObj, "y", 0.0);
			}
			// Fall back to bbox dimensions if endPoint is absent or zero.
			if (qFuzzyIsNull(epX) && qFuzzyIsNull(epY)) {
				epX = (std::abs(sx) > 1e-9) ? wPx / sx : 0.0;
				epY = (std::abs(sy) > 1e-9) ? hPx / sy : 0.0;
			}
			if (!qFuzzyIsNull(epX) || !qFuzzyIsNull(epY)) {
				syntheticDPath = QString("M 0 0 L %1 %2")
					.arg(QString::number(epX, 'f', 6))
					.arg(QString::number(epY, 'f', 6));
			}
		} else if (type == "POLYGON") {
			// POLYGON: flat [x0,y0,x1,y1,...] array in element-local coordinates.
			const QJsonArray pts = d.value(QLatin1String("points")).toArray();
			if (pts.size() >= 4) {
				QString poly;
				poly.reserve(pts.size() * 12);
				for (int pi = 0; pi + 1 < pts.size(); pi += 2) {
					const double px = pts[pi].toDouble();
					const double py = pts[pi + 1].toDouble();
					poly += (pi == 0 ? QStringLiteral("M ") : QStringLiteral(" L "));
					poly += QString::number(px, 'f', 4);
					poly += QLatin1Char(' ');
					poly += QString::number(py, 'f', 4);
				}
				poly += QStringLiteral(" Z");
				syntheticDPath = poly;
			}
		} else if (type == "RECT") {
			const double rW = (std::abs(sx) > 1e-9) ? wPx / sx : 0.0;
			const double rH = (std::abs(sy) > 1e-9) ? hPx / sy : 0.0;
			if (rW > 0.0 && rH > 0.0) {
				syntheticDPath = QString("M 0 0 L %1 0 L %1 %2 L 0 %2 Z")
					.arg(QString::number(rW, 'f', 6))
					.arg(QString::number(rH, 'f', 6));
			}
		}

		if (type == "PATH" || !syntheticDPath.isEmpty()) {
			const QString dPath = (type == "PATH") ? readJsonString(d, "dPath").trimmed() : syntheticDPath;
			if (dPath.isEmpty()) {
				continue;
			}

			bool isFillPath = false;
			if (d.contains(QLatin1String("isFill")) && d.value(QLatin1String("isFill")).isBool()) {
				isFillPath = d.value(QLatin1String("isFill")).toBool(false);
			}
			if (d.contains(QLatin1String("fill")) && d.value(QLatin1String("fill")).isObject()) {
				const QJsonObject fillObj = d.value(QLatin1String("fill")).toObject();
				if (fillObj.contains(QLatin1String("visible")) && fillObj.value(QLatin1String("visible")).isBool()) {
					isFillPath = isFillPath || fillObj.value(QLatin1String("visible")).toBool(false);
				}
			}

			bool hasStroke = true;
			if (d.contains(QLatin1String("stroke")) && d.value(QLatin1String("stroke")).isObject()) {
				const QJsonObject strokeObj = d.value(QLatin1String("stroke")).toObject();
				if (strokeObj.contains(QLatin1String("visible")) && strokeObj.value(QLatin1String("visible")).isBool()) {
					hasStroke = strokeObj.value(QLatin1String("visible")).toBool(true);
				}
			}

			const QString color = pp.layerColor.isValid() ? pp.layerColor.name(QColor::HexRgb) : QGuiApplication::palette().color(QPalette::Text).name(QColor::HexRgb);
			const QString fillColor = isFillPath ? color : QStringLiteral("none");
			const QString strokeColor = hasStroke ? color : QStringLiteral("none");
			pp.svgMarkup = QString("  <path d=\"%1\" data-laserapp-layer=\"%2\" data-laserapp-layer-color=\"%3\" fill=\"%4\" stroke=\"%5\" stroke-width=\"1\" transform=\"%6\"/>\n")
				.arg(escapeXml(dPath), escapeXml(pp.layerName), escapeXml(color), escapeXml(fillColor), escapeXml(strokeColor), escapeXml(transform));

			LayerUsageStats &usage = usageByLayerName[pp.layerName];
			usage.pathCount += 1;
			if (isFillPath) {
				usage.fillPathCount += 1;
			}
			if (hasStroke) {
				usage.strokePathCount += 1;
			}
			pending.push_back(std::move(pp));
			continue;
		} // end PATH/CIRCLE/ELLIPSE/LINE/RECT block

		// TEXT: render glyph outlines.
		// Prefer charJSONs (pre-computed per-character positions in canvas space) when available.
		// Fall back to fontData.glyphData + manual layout for older XCS files without charJSONs.
		if (type == "TEXT") {
			const bool isFillText = d.value(QLatin1String("isFill")).toBool(true);
			const QString color = pp.layerColor.isValid()
				? pp.layerColor.name(QColor::HexRgb)
				: QGuiApplication::palette().color(QPalette::Text).name(QColor::HexRgb);
			const QString fillColor   = isFillText ? color : QStringLiteral("none");
			const QString strokeColor = isFillText ? QStringLiteral("none") : color;

			QString glyphMarkup;

			const QJsonArray charJsonsArr = d.value(QLatin1String("charJSONs")).toArray();
			if (!charJsonsArr.isEmpty()) {
				// charJSONs path: each entry is a pre-positioned glyph in canvas coordinates.
				// Apply the same Pixi.js transform model used for other display elements:
				//   translate(offsetX * kUnitScale, offsetY * kUnitScale) rotate(angle) scale(sx * kUnitScale, sy * kUnitScale)
				for (const QJsonValue &cjv : charJsonsArr) {
					if (!cjv.isObject()) continue;
					const QJsonObject cj = cjv.toObject();
					const QString dPath = readJsonString(cj, "dPath");
					if (dPath.isEmpty()) continue;

					double csx = 1.0, csy = 1.0;
					if (cj.contains(QLatin1String("scale")) && cj.value(QLatin1String("scale")).isObject()) {
						const QJsonObject so = cj.value(QLatin1String("scale")).toObject();
						csx = readJsonDouble(so, "x", 1.0);
						csy = readJsonDouble(so, "y", 1.0);
					}
					if (std::abs(csx) < 1e-9) csx = 1.0;
					if (std::abs(csy) < 1e-9) csy = 1.0;

					const double cOffsetX = readJsonDouble(cj, "offsetX", 0.0);
					const double cOffsetY = readJsonDouble(cj, "offsetY", 0.0);
					const double cAngle   = readJsonDouble(cj, "angle",   0.0);
					const double tX  = cOffsetX * kUnitScale;
					const double tY  = cOffsetY * kUnitScale;
					const double tsX = csx * kUnitScale;
					const double tsY = csy * kUnitScale;

					QString charTransform;
					if (!qFuzzyIsNull(cAngle)) {
						charTransform = QString("translate(%1,%2) rotate(%3) scale(%4,%5)")
							.arg(QString::number(tX, 'f', 6), QString::number(tY, 'f', 6),
								 QString::number(cAngle, 'f', 3),
								 QString::number(tsX, 'f', 6), QString::number(tsY, 'f', 6));
					} else {
						charTransform = QString("translate(%1,%2) scale(%3,%4)")
							.arg(QString::number(tX, 'f', 6), QString::number(tY, 'f', 6),
								 QString::number(tsX, 'f', 6), QString::number(tsY, 'f', 6));
					}

					const bool isFillChar = cj.value(QLatin1String("isFill")).toBool(isFillText);
					const QString cFill   = isFillChar ? color : QStringLiteral("none");
					const QString cStroke = isFillChar ? QStringLiteral("none") : color;

					glyphMarkup += QString("  <path d=\"%1\" fill=\"%2\" stroke=\"%3\" stroke-width=\"0.5\""
										   " data-laserapp-layer=\"%4\" data-laserapp-layer-color=\"%5\""
										   " transform=\"%6\"/>\n")
						.arg(escapeXml(dPath), escapeXml(cFill), escapeXml(cStroke),
							 escapeXml(pp.layerName), escapeXml(color), escapeXml(charTransform));
				}
			} else {
				// Fallback: manual glyph layout from fontData.glyphData (older XCS files).
				QJsonObject glyphDataObj;
				double lineHeight = 20.0;
				double ascent     = lineHeight * 0.8;
				if (d.contains(QLatin1String("fontData")) && d.value(QLatin1String("fontData")).isObject()) {
					const QJsonObject fd = d.value(QLatin1String("fontData")).toObject();
					if (fd.contains(QLatin1String("glyphData")) && fd.value(QLatin1String("glyphData")).isObject())
						glyphDataObj = fd.value(QLatin1String("glyphData")).toObject();
					if (fd.contains(QLatin1String("fontInfo")) && fd.value(QLatin1String("fontInfo")).isObject()) {
						const QJsonObject fi = fd.value(QLatin1String("fontInfo")).toObject();
						const double lh  = readJsonDouble(fi, "lineHeight", 0.0);
						const double asc = readJsonDouble(fi, "ascent", 0.0);
						if (lh  > 0.0) lineHeight = lh;
						ascent = (asc > 0.0) ? asc : lineHeight * 0.8;
					}
				}
				if (glyphDataObj.isEmpty()) continue; // no glyph outlines — skip

				double letterSpacing = 0.0;
				double leading       = 0.0;
				QString alignStr     = QStringLiteral("left");
				double curveX        = 0.0;
				if (d.contains(QLatin1String("style")) && d.value(QLatin1String("style")).isObject()) {
					const QJsonObject styleObj = d.value(QLatin1String("style")).toObject();
					letterSpacing = readJsonDouble(styleObj, "letterSpacing", 0.0);
					leading       = readJsonDouble(styleObj, "leading",       0.0);
					alignStr      = readJsonString(styleObj, "align").toLower();
					if (alignStr.isEmpty()) alignStr = QStringLiteral("left");
					curveX        = readJsonDouble(styleObj, "curveX", 0.0);
				}

				auto lineWidthFn = [&](const QString &line) -> double {
					double w = 0.0;
					for (const QChar &ch : line) {
						const QString key(ch);
						if (ch == QLatin1Char(' ') || !glyphDataObj.contains(key)) {
							w += lineHeight / 3.0 + letterSpacing;
						} else {
							const double adv = readJsonDouble(glyphDataObj.value(key).toObject(), "advanceWidth", 0.0);
							w += (adv > 0.0 ? adv : lineHeight * 0.5) + letterSpacing;
						}
					}
					return w;
				};

				const bool hasCurve = !qFuzzyIsNull(curveX) && std::abs(curveX) > 1.0;
				const double arcR   = curveX;

				const QString textStr = readJsonString(d, "text");
				const QStringList textLines = textStr.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
				double baselineY = ascent;

				for (const QString &line : textLines) {
					const double lw = lineWidthFn(line);
					double startX = 0.0;
					if (alignStr == QLatin1String("center")) {
						const double elemW = (std::abs(sx) > 1e-9) ? wPx / sx : lw;
						startX = (elemW - lw) * 0.5;
					} else if (alignStr == QLatin1String("right")) {
						const double elemW = (std::abs(sx) > 1e-9) ? wPx / sx : lw;
						startX = elemW - lw;
					}
					double cursorX = startX;
					for (const QChar &ch : line) {
						const QString key(ch);
						double adv;
						QString gPath;
						if (ch == QLatin1Char(' ') || !glyphDataObj.contains(key)) {
							adv = lineHeight / 3.0 + letterSpacing;
						} else {
							const QJsonObject glyph = glyphDataObj.value(key).toObject();
							gPath = readJsonString(glyph, "dPath");
							adv   = readJsonDouble(glyph, "advanceWidth", 0.0);
							if (adv <= 0.0) adv = lineHeight * 0.5;
							adv += letterSpacing;
						}
						if (!gPath.isEmpty()) {
							QString glyphTransform;
							if (hasCurve) {
								const double theta = (cursorX + adv * 0.5) / arcR;
								const double gx    = arcR * std::sin(theta);
								const double gy    = baselineY - arcR * (1.0 - std::cos(theta));
								const double deg   = theta * (180.0 / M_PI);
								glyphTransform = QString("translate(%1,%2) rotate(%3)")
									.arg(QString::number(gx, 'f', 3))
									.arg(QString::number(gy, 'f', 3))
									.arg(QString::number(deg, 'f', 3));
							} else {
								glyphTransform = QString("translate(%1,%2)")
									.arg(QString::number(cursorX,   'f', 3))
									.arg(QString::number(baselineY, 'f', 3));
							}
							glyphMarkup += QString("    <path d=\"%1\" fill=\"%2\" stroke=\"%3\" stroke-width=\"0.5\" transform=\"%4\"/>\n")
								.arg(escapeXml(gPath), escapeXml(fillColor), escapeXml(strokeColor), escapeXml(glyphTransform));
						}
						cursorX += adv;
					}
					baselineY += lineHeight + leading;
				}

				if (glyphMarkup.isEmpty()) continue;
				// Wrap in group with outer element transform for glyphData path.
				glyphMarkup = QString("  <g data-laserapp-layer=\"%1\" data-laserapp-layer-color=\"%2\" transform=\"%3\">\n%4  </g>\n")
					.arg(escapeXml(pp.layerName), escapeXml(color), escapeXml(transform), glyphMarkup);
			}

			if (glyphMarkup.isEmpty()) continue;

			pp.svgMarkup = glyphMarkup;
			LayerUsageStats &usage = usageByLayerName[pp.layerName];
			usage.pathCount += 1;
			if (isFillText) usage.fillPathCount += 1;
			else usage.strokePathCount += 1;
			pending.push_back(std::move(pp));
			continue;
		} // end TEXT block

		const QString base64 = readJsonString(d, "base64");
		if (base64.trimmed().isEmpty()) {
			continue;
		}

		double originW = readJsonDouble(d, "originWidth", 0.0);
		double originH = readJsonDouble(d, "originHeight", 0.0);
		if (originW <= 0.0 && std::abs(sx) > 1e-9 && wPx > 0.0) {
			originW = wPx / std::abs(sx);
		}
		if (originH <= 0.0 && std::abs(sy) > 1e-9 && hPx > 0.0) {
			originH = hPx / std::abs(sy);
		}
		if (originW <= 0.0) originW = std::max(1.0, wPx);
		if (originH <= 0.0) originH = std::max(1.0, hPx);

		pp.svgMarkup = QString("  <image href=\"%1\" x=\"0\" y=\"0\" width=\"%2\" height=\"%3\" preserveAspectRatio=\"none\" data-laserapp-layer=\"%4\" data-laserapp-layer-color=\"%5\" transform=\"%6\"/>\n")
			.arg(escapeXml(base64),
				 QString::number(originW, 'f', 6),
				 QString::number(originH, 'f', 6),
				 escapeXml(pp.layerName),
				 escapeXml(pp.layerColor.name(QColor::HexRgb)),
				 escapeXml(transform));
		pp.isBitmap = true;
		usageByLayerName[pp.layerName].bitmapCount += 1;
		pending.push_back(std::move(pp));
	}

	if (pending.isEmpty()) {
		result.reason = "No supported geometry found in XCS (expected PATH/BITMAP/CIRCLE/LINE/RECT displays).";
		return result;
	}

	// Split mixed-content layers: if a layer has both bitmap and vector elements,
	// reroute the bitmap elements to a dedicated "(Image)" sub-layer so each gets
	// its own correct process settings (e.g. Score=1% vector vs Engrave=70% bitmap).
	{
		QVector<LayerSpec> extraLayers;
		const QStringList bitmapLayerNames = layerBitmapProcessByName.keys();
		for (const QString &bmapLname : bitmapLayerNames) {
			const LayerUsageStats &usage = usageByLayerName.value(bmapLname);
			const bool hasVectors = (usage.pathCount + usage.fillPathCount + usage.strokePathCount) > 0;
			if (!hasVectors) continue; // bitmap-only layer, no split needed
			const QString imageLname = bmapLname + QStringLiteral(" (Image)");
			// Register the bitmap process settings under the new sub-layer name.
			layerProcessByName.insert(imageLname, layerBitmapProcessByName.value(bmapLname));
			// Move bitmap pending shapes to the new sub-layer.
			for (auto &p : pending) {
				if (!p.isBitmap || p.layerName != bmapLname) continue;
				p.layerName = imageLname;
				p.svgMarkup.replace(
					QString("data-laserapp-layer=\"%1\"").arg(escapeXml(bmapLname)),
					QString("data-laserapp-layer=\"%1\"").arg(escapeXml(imageLname)));
			}
			// Update usage stats.
			usageByLayerName[imageLname].bitmapCount += usage.bitmapCount;
			usageByLayerName[bmapLname].bitmapCount = 0;
			// Create a LayerSpec for the sub-layer, inheriting the parent layer's attributes.
			LayerSpec imgSpec;
			imgSpec.name = imageLname;
			for (const auto &ls : layers) {
				if (ls.name == bmapLname) {
					imgSpec.key   = ls.key;
					imgSpec.color = ls.color;
					imgSpec.order = ls.order + 1;
					break;
				}
			}
			extraLayers.push_back(imgSpec);
		}
		for (auto &ls : extraLayers) layers.push_back(ls);
	}

	const QString layersAttr = buildLayersAttr(layers, usageByLayerName, layerProcessByName, defaults);

	double approxW = 1.0;
	double approxH = 1.0;
	for (const auto &p : pending) {
		approxW = std::max(approxW, p.approxRight);
		approxH = std::max(approxH, p.approxBottom);
	}

	QString svg;
	svg += QString("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1mm\" height=\"%2mm\" viewBox=\"0 0 %1 %2\" data-laserapp-layers=\"%3\">\n")
			 .arg(QString::number(approxW, 'f', 3),
				  QString::number(approxH, 'f', 3),
				  escapeXml(layersAttr));

	for (const auto &p : pending) {
		svg += p.svgMarkup;
	}
	svg += "</svg>\n";

	const ParseResult parsed = tryParseStructuredSvg(svg.toUtf8(), StructuredSvgMode::BestEffortEditable);
	if (!parsed.doc.has_value()) {
		result.reason = parsed.reason.isEmpty() ? "Failed to import XCS (SVG conversion parse failed)." : parsed.reason;
		return result;
	}

	SvgDocument doc = *parsed.doc;
	normalizeDocToPositiveSpace(doc);
	QRectF bounds = computeDocBounds(doc);

	// Derive final document size from actual parsed geometry bounds.
	if (bounds.isNull() || bounds.isEmpty()) {
		bounds = QRectF(0, 0, defaults.canvasWidthMm, defaults.canvasHeightMm);
	}
	// Prefer the current machine canvas size when it can contain the XCS content.
	double canvasW = std::max(1.0, bounds.width());
	double canvasH = std::max(1.0, bounds.height());
	if (hasRawBounds) {
		const double rawW = std::max(1.0, rawMaxX - rawMinX);
		const double rawH = std::max(1.0, rawMaxY - rawMinY);
		if (defaults.canvasWidthMm > 0.0 && defaults.canvasHeightMm > 0.0) {
			canvasW = std::max({ defaults.canvasWidthMm, rawW, canvasW });
			canvasH = std::max({ defaults.canvasHeightMm, rawH, canvasH });
		} else {
			canvasW = std::max(rawW, canvasW);
			canvasH = std::max(rawH, canvasH);
		}
	}
	// Use explicit mm units to avoid the default px->mm conversion later in structured parsing.
	doc.width = QString::number(canvasW, 'f', 3) + "mm";
	doc.height = QString::number(canvasH, 'f', 3) + "mm";
	doc.viewBox = QString("0 0 %1 %2").arg(QString::number(canvasW, 'f', 3), QString::number(canvasH, 'f', 3));

	result.doc = doc;
	return result;
}

} // namespace laserapp
