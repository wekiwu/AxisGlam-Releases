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

// Forward declarations
QString escapeXml(const QString &s);
QRectF transformedBounds(const SvgShape &shape);
void normalizeDocToPositiveSpace(SvgDocument &doc);
QRectF computeDocBounds(const SvgDocument &doc);
QColor parseColorLenient(const QString &s, const QColor &fallback);
QString sanitizeLayerName(QString name);
QString buildLayersAttr(const QVector<LayerSpec> &layers, const GcodeSettings &defaults);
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

QString buildLayersAttr(const QVector<LayerSpec> &layers, const GcodeSettings &defaults) {
	QStringList parts;
	parts.reserve(layers.size());
	for (const auto &ls : layers) {
		const QString name = sanitizeLayerName(ls.name);
		const QString color = ls.color.isValid() ? ls.color.name(QColor::HexRgb) : QString("#000000");
		// name|color|opType|engraveMode|fillInterval|feed|power|passes
		parts << QString("%1|%2|%3|%4|%5|%6|%7|%8")
					 .arg(name,
							  color,
							  QString("engrave"),
							  QString("fill"),
							  QString::number(0.0, 'f', 3),
							  QString::number(defaults.feedRateMmPerMin, 'f', 3),
							  QString::number(defaults.powerS),
							  QString::number(1));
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

	QVector<LayerSpec> layers;
	if (canvas0.contains(QLatin1String("layerData")) && canvas0.value(QLatin1String("layerData")).isObject()) {
		const QJsonObject layerData = canvas0.value(QLatin1String("layerData")).toObject();
		for (auto it = layerData.begin(); it != layerData.end(); ++it) {
			if (!it.value().isObject()) continue;
			LayerSpec ls;
			ls.key = it.key();
			ls.color = QColor::fromString(it.key());
			const QJsonObject lo = it.value().toObject();
			ls.name = lo.value(QLatin1String("name")).toString();
			ls.order = lo.value(QLatin1String("order")).toInt(999999);
			if (ls.name.trimmed().isEmpty()) {
				ls.name = ls.key;
			}
			if (!ls.color.isValid()) {
				// Default to a palette-derived ink color so the imported layers are visible
				// even in dark themes.
				ls.color = QGuiApplication::palette().color(QPalette::Text);
			}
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

	const QString layersAttr = buildLayersAttr(layers, defaults);

	const QJsonValue displaysV = canvas0.value(QLatin1String("displays"));
	if (!displaysV.isArray()) {
		result.reason = "XCS JSON missing 'displays' array.";
		return result;
	}
	const QJsonArray displays = displaysV.toArray();
	if (displays.isEmpty()) {
		result.reason = "XCS project has no displays to import.";
		return result;
	}

	struct PendingPath {
		QString d;
		QString layerName;
		QColor layerColor;
		QString transform;
		double approxRight = 0.0;
		double approxBottom = 0.0;
	};
	QVector<PendingPath> pending;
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
		const QString type = readJsonString(d, "type").trimmed().toUpper();
		if (type != "PATH") {
			continue;
		}
		const QString dPath = readJsonString(d, "dPath");
		if (dPath.trimmed().isEmpty()) {
			continue;
		}

		const QString layerTag = readJsonString(d, "layerTag");
		const QString layerColorText = readJsonString(d, "layerColor");
		auto [lname, lcolor] = layerNameForTag(layerTag, layerColorText);

		// XCS coordinates are typically in px; the per-display scale is commonly constant and represents px-per-mm.
		double sx = 1.0;
		double sy = 1.0;
		if (d.contains(QLatin1String("scale")) && d.value(QLatin1String("scale")).isObject()) {
			const QJsonObject so = d.value(QLatin1String("scale")).toObject();
			sx = readJsonDouble(so, "x", 1.0);
			sy = readJsonDouble(so, "y", 1.0);
		}
		if (std::abs(sx) < 1e-9) sx = 1.0;
		if (std::abs(sy) < 1e-9) sy = 1.0;
		const double invSx = 1.0 / sx;
		const double invSy = 1.0 / sy;

		const double wPx = readJsonDouble(d, "width", 0.0);
		const double hPx = readJsonDouble(d, "height", 0.0);
		const double rawX = readJsonDouble(d, "x", 0.0);
		const double rawY = readJsonDouble(d, "y", 0.0);
		if (wPx > 0.0 && hPx > 0.0) {
			rawMinX = std::min(rawMinX, rawX);
			rawMinY = std::min(rawMinY, rawY);
			rawMaxX = std::max(rawMaxX, rawX + wPx);
			rawMaxY = std::max(rawMaxY, rawY + hPx);
			hasRawBounds = true;
		}

		const bool hasOffsetX = d.contains(QLatin1String("offsetX"));
		const bool hasOffsetY = d.contains(QLatin1String("offsetY"));
		const double offsetX = hasOffsetX ? readJsonDouble(d, "offsetX", rawX) : rawX;
		const double offsetY = hasOffsetY ? readJsonDouble(d, "offsetY", rawY) : rawY;
		// Heuristic: prefer the raw x/y for placement unless offsets appear to be the
		// intended location (common when x/y are zeroed but offsets are not).
		double useX = rawX;
		double useY = rawY;
		const bool rawNearZero = (std::abs(rawX) < 1e-6 && std::abs(rawY) < 1e-6);
		const bool offsetNearRaw = (std::abs(offsetX - rawX) < 1e-6 && std::abs(offsetY - rawY) < 1e-6);
		if ((hasOffsetX || hasOffsetY) && !offsetNearRaw) {
			if (rawNearZero && (std::abs(offsetX) > 1e-6 || std::abs(offsetY) > 1e-6)) {
				useX = offsetX;
				useY = offsetY;
			}
		}
		const double tx = useX * invSx;
		const double ty = useY * invSy;
		const double angleDeg = readJsonDouble(d, "angle", 0.0);

		QString transform;
		// Apply scale (mm-per-px), then rotate (in mm space), then translate (in mm).
		transform = QString("translate(%1 %2) ").arg(QString::number(tx, 'f', 6), QString::number(ty, 'f', 6));
		if (!qFuzzyIsNull(angleDeg)) {
			transform += QString("rotate(%1) ").arg(QString::number(angleDeg, 'f', 6));
		}
		transform += QString("scale(%1 %2)").arg(QString::number(invSx, 'f', 9), QString::number(invSy, 'f', 9));

		const double wMm = wPx * invSx;
		const double hMm = hPx * invSy;

		PendingPath pp;
		pp.d = dPath;
		pp.layerName = lname;
		pp.layerColor = lcolor.isValid() ? lcolor : QGuiApplication::palette().color(QPalette::Text);
		pp.transform = transform;
		pp.approxRight = tx + std::max(0.0, wMm);
		pp.approxBottom = ty + std::max(0.0, hMm);
		pending.push_back(std::move(pp));
	}

	if (pending.isEmpty()) {
		result.reason = "No supported geometry found in XCS (expected PATH displays).";
		return result;
	}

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
		const QString color = p.layerColor.isValid() ? p.layerColor.name(QColor::HexRgb) : QGuiApplication::palette().color(QPalette::Text).name(QColor::HexRgb);
		svg += QString("  <path d=\"%1\" data-laserapp-layer=\"%2\" data-laserapp-layer-color=\"%3\" fill=\"none\" stroke=\"%3\" stroke-width=\"1\" transform=\"%4\"/>\n")
				 .arg(escapeXml(p.d), escapeXml(p.layerName), escapeXml(color), escapeXml(p.transform));
	}
	svg += "</svg>\n";

	const ParseResult parsed = tryParseStructuredSvg(svg.toUtf8(), StructuredSvgMode::BestEffortEditable);
	if (!parsed.doc.has_value()) {
		result.reason = parsed.reason.isEmpty() ? "Failed to import XCS (SVG conversion parse failed)." : parsed.reason;
		return result;
	}

	SvgDocument doc = *parsed.doc;
	normalizeDocToPositiveSpace(doc);

	// Derive final document size from actual parsed geometry bounds.
	QRectF bounds = computeDocBounds(doc);
	if (hasRawBounds && bounds.isValid() && bounds.width() > 1e-6 && bounds.height() > 1e-6) {
		const double rawW = rawMaxX - rawMinX;
		const double rawH = rawMaxY - rawMinY;
		if (rawW > 1e-6 && rawH > 1e-6) {
			const double scaleX = rawW / bounds.width();
			const double scaleY = rawH / bounds.height();
			const double scale = 0.5 * (scaleX + scaleY);
			if (std::abs(scale - 1.0) > 1e-3) {
				for (auto &shape : doc.shapes) {
					shape.transform.scale(scale, scale);
					shape.translate = QPointF(shape.translate.x() * scale, shape.translate.y() * scale);
				}
				bounds = computeDocBounds(doc);
			}
			if (bounds.isValid() && !bounds.isEmpty()) {
				const QPointF delta(rawMinX - bounds.left(), rawMinY - bounds.top());
				if (!qFuzzyIsNull(delta.x()) || !qFuzzyIsNull(delta.y())) {
					for (auto &shape : doc.shapes) {
						shape.translate += delta;
					}
					bounds.translate(delta);
				}
			}
		}
	}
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
