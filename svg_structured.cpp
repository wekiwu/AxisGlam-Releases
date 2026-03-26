// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_structured.h"
#include "app_utils.h"

#include <QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QXmlStreamReader>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtGui/QColor>
#include <QtGui/QTransform>
#include <QGuiApplication>
#include <QPalette>

#include <algorithm>
#include <cmath>

namespace laserapp {

static constexpr const char *kTextArcRadiusAttr = "data-laserapp-text-arc-radius";
static constexpr const char *kTextArcCxAttr = "data-laserapp-text-arc-cx";
static constexpr const char *kTextArcCyAttr = "data-laserapp-text-arc-cy";
static constexpr const char *kVarTextEnabledAttr = "data-laserapp-vartext";
static constexpr const char *kVarTextTemplateAttr = "data-laserapp-vartext-template";
static constexpr const char *kVarTextSerialEnabledAttr = "data-laserapp-vartext-serial";
static constexpr const char *kVarTextSerialStartAttr = "data-laserapp-vartext-serial-start";
static constexpr const char *kVarTextSerialStepAttr = "data-laserapp-vartext-serial-step";
static constexpr const char *kVarTextSerialDigitsAttr = "data-laserapp-vartext-serial-digits";
static constexpr const char *kTextVerticalAttr = "data-laserapp-text-vertical";
static constexpr const char *kTextWeldAttr = "data-laserapp-text-weld";
static constexpr const char *kGroupIdAttr = "data-laserapp-group";
static constexpr const char *kOutputEnabledAttr = "data-laserapp-output";

static constexpr const char *kRasterOverrideAttr = "data-laserapp-raster-override";
static constexpr const char *kRasterModeAttr = "data-laserapp-raster-mode";
static constexpr const char *kRasterDpiAttr = "data-laserapp-raster-dpi";
static constexpr const char *kRasterLevelsAttr = "data-laserapp-raster-levels";
static constexpr const char *kRasterInvertAttr = "data-laserapp-raster-invert";
static constexpr const char *kRasterThresholdEnabledAttr = "data-laserapp-raster-threshold-enabled";
static constexpr const char *kRasterThresholdAutoAttr = "data-laserapp-raster-threshold-auto";
static constexpr const char *kRasterThresholdValueAttr = "data-laserapp-raster-threshold";
static constexpr const char *kRasterToneEnabledAttr = "data-laserapp-raster-tone-enabled";
static constexpr const char *kRasterToneBlackAttr = "data-laserapp-raster-tone-black";
static constexpr const char *kRasterToneWhiteAttr = "data-laserapp-raster-tone-white";
static constexpr const char *kRasterToneGammaAttr = "data-laserapp-raster-tone-gamma";
static constexpr const char *kRasterAutoLevelAttr = "data-laserapp-raster-autolevel";
static constexpr const char *kRasterContrastAttr = "data-laserapp-raster-contrast";
static constexpr const char *kRasterDespeckleAttr = "data-laserapp-raster-despeckle";
static constexpr const char *kRasterMinPowerAttr = "data-laserapp-raster-minpower";
static constexpr const char *kRasterBidirAttr = "data-laserapp-raster-bidir";
static constexpr const char *kRasterHeightStepsAttr = "data-laserapp-raster-height-steps";
static constexpr const char *kRasterHeightDepthAttr = "data-laserapp-raster-height-depth";
static constexpr const char *kRasterHeightUseZAttr = "data-laserapp-raster-height-usez";
static constexpr const char *kRasterHeightZSafeAttr = "data-laserapp-raster-height-zsafe";
static constexpr const char *kRasterScanStrategyAttr = "data-laserapp-raster-scan-strategy";
static constexpr const char *kRasterSkipBlankGapAttr = "data-laserapp-raster-skip-blank-gap";

static constexpr const char *kCropAttr = "data-laserapp-crop";
static constexpr const char *kCropPresetAttr = "data-laserapp-crop-preset";

static constexpr const char *kUserClipEnabledAttr = "data-laserapp-clip-enabled";
static constexpr const char *kUserClipDAttr = "data-laserapp-clip-d";
static constexpr const char *kUserClipRuleAttr = "data-laserapp-clip-rule";

static constexpr const char *kHueBandAttr = "data-laserapp-hue-band";
static constexpr const char *kHueStartAttr = "data-laserapp-hue-start";
static constexpr const char *kHueEndAttr = "data-laserapp-hue-end";
static constexpr const char *kHueOverlapAttr = "data-laserapp-hue-overlap";
static constexpr const char *kHueNeutralAlphaAttr = "data-laserapp-hue-neutral-alpha";

static std::optional<double> parseNumber(const QStringView s) {
	bool ok = false;
	const QString t = s.toString().trimmed();
	if (t.isEmpty()) {
		return std::nullopt;
	}
	const double v = t.toDouble(&ok);
	if (ok) {
		return v;
	}
	// Tolerate common SVG units like "px" (e.g. "12.5px").
	static const QRegularExpression re(
		"([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)");
	auto m = re.match(t);
	if (!m.hasMatch()) {
		return std::nullopt;
	}
	const double v2 = m.captured(1).toDouble(&ok);
	if (!ok) {
		return std::nullopt;
	}
	return v2;
}

static QVector<double> parseNumberList(QStringView s) {
	const QString tmp = s.toString();
	QVector<double> out;
	static const QRegularExpression re(
		"([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)");
	auto it = re.globalMatch(tmp);
	while (it.hasNext()) {
		const auto m = it.next();
		bool ok = false;
		const double v = m.captured(1).toDouble(&ok);
		if (ok) {
			out.push_back(v);
		}
	}
	return out;
}

static QColor parseColor(const QString &value, bool *isNoneOut = nullptr) {
	const QString v = value.trimmed();
	if (isNoneOut) {
		*isNoneOut = false;
	}
	if (v.isEmpty()) {
		return QColor();
	}
	if (v.compare("none", Qt::CaseInsensitive) == 0) {
		if (isNoneOut) {
			*isNoneOut = true;
		}
		return Qt::transparent;
	}
	// We don't currently support gradients/patterns in structured mode.
	// Treat them as "none" so geometry still imports.
	if (v.startsWith("url(", Qt::CaseInsensitive)) {
		if (isNoneOut) {
			*isNoneOut = true;
		}
		return Qt::transparent;
	}
	return QColor::fromString(v);
}

static Qt::FillRule parseFillRuleValue(const QString &value) {
	const QString v = value.trimmed().toLower();
	if (v == "evenodd" || v == "even-odd") {
		return Qt::OddEvenFill;
	}
	// SVG default: nonzero
	return Qt::WindingFill;
}

static QString parseHref(const QXmlStreamAttributes &attrs) {
	if (attrs.hasAttribute("href")) {
		return attrs.value("href").toString();
	}
	if (attrs.hasAttribute("xlink:href")) {
		return attrs.value("xlink:href").toString();
	}
	// Some files use namespaces; accept any attribute whose qualified name ends in ':href'.
	for (const auto &a : attrs) {
		const QString qn = a.qualifiedName().toString();
		if (qn.compare("href", Qt::CaseInsensitive) == 0 || qn.endsWith(":href", Qt::CaseInsensitive)) {
			return a.value().toString();
		}
	}
	return QString();
}

static bool tryParseUrlIdRef(const QString &sRaw, QString &outId) {
	QString s = sRaw.trimmed();
	if (s.startsWith("url", Qt::CaseInsensitive)) {
		const int l = s.indexOf('(');
		const int r = s.lastIndexOf(')');
		if (l > 0 && r > l) {
			s = s.mid(l + 1, r - l - 1).trimmed();
		}
	}
	if ((s.startsWith('"') && s.endsWith('"')) || (s.startsWith('\'') && s.endsWith('\''))) {
		s = s.mid(1, s.size() - 2).trimmed();
	}
	if (!s.startsWith('#')) {
		return false;
	}
	outId = s.mid(1).trimmed();
	return !outId.isEmpty();
}

static void applyStyleKeyValue(SvgStyle &style, const QString &key, const QString &value) {
	const QString k = key.trimmed().toLower();	
	const QString v = value.trimmed();
	if (k == "stroke") {
		style.stroke = parseColor(v);
	} else if (k == "fill-rule") {
		style.fillRule = parseFillRuleValue(v);
	} else if (k == "stroke-width") {
		auto w = parseNumber(QStringView(v));
		if (w.has_value()) {
			style.strokeWidth = *w;
		}
	} else if (k == "fill") {
		bool isNone = false;
		style.fill = parseColor(v, &isNone);
		style.fillNone = isNone;
	} else if (k == "stroke-dasharray") {
		// Simplified: any dasharray => dashed.
		if (!v.isEmpty() && v.compare("none", Qt::CaseInsensitive) != 0) {
			style.strokeStyle = Qt::DashLine;
		}
	}
}

static void parseStyleBodyInto(SvgStyle &style, const QString &body) {
	for (const QString &chunk : body.split(';', Qt::SkipEmptyParts)) {
		const int colon = chunk.indexOf(':');
		if (colon <= 0) {
			continue;
		}
		applyStyleKeyValue(style, chunk.left(colon), chunk.mid(colon + 1));
	}
}

static void parseCssStyles(const QString &css, QHash<QString, SvgStyle> &classStyles, QHash<QString, SvgStyle> &idStyles) {
	QString t = css;
	// Strip /* ... */ comments.
	t.remove(QRegularExpression("/\\*.*?\\*/", QRegularExpression::DotMatchesEverythingOption));

	QRegularExpression ruleRe("([^{}]+)\\{([^}]*)\\}");
	auto it = ruleRe.globalMatch(t);
	while (it.hasNext()) {
		const auto m = it.next();
		const QString selectors = m.captured(1);
		const QString body = m.captured(2);
		// We only support simple .class and #id selectors; ignore complex selectors.
		QRegularExpression classRe("\\.([A-Za-z0-9_-]+)");
		auto itC = classRe.globalMatch(selectors);
		while (itC.hasNext()) {
			const QString cls = itC.next().captured(1);
			SvgStyle s = classStyles.value(cls, SvgStyle());
			parseStyleBodyInto(s, body);
			classStyles.insert(cls, s);
		}
		QRegularExpression idRe("#([A-Za-z0-9_-]+)");
		auto itI = idRe.globalMatch(selectors);
		while (itI.hasNext()) {
			const QString id = itI.next().captured(1);
			SvgStyle s = idStyles.value(id, SvgStyle());
			parseStyleBodyInto(s, body);
			idStyles.insert(id, s);
		}
	}
}

static SvgStyle parseStyleAttributes(
	const QXmlStreamAttributes &attrs,
	const QHash<QString, SvgStyle> &classStyles,
	const QHash<QString, SvgStyle> &idStyles) {
	SvgStyle style;
	// Base style from CSS selectors.
	if (attrs.hasAttribute("id")) {
		const QString id = attrs.value("id").toString().trimmed();
		if (!id.isEmpty() && idStyles.contains(id)) {
			style = idStyles.value(id);
		}
	}
	if (attrs.hasAttribute("class")) {
		const QString cls = attrs.value("class").toString();
		static const QRegularExpression reWhitespace(QStringLiteral("\\s+"));
		const QStringList parts = cls.split(reWhitespace, Qt::SkipEmptyParts);
		for (const auto &p : parts) {
			const QString c = p.trimmed();
			if (!c.isEmpty() && classStyles.contains(c)) {
				SvgStyle s = classStyles.value(c);
				// Apply class style as overrides on top of current base.
				if (s.stroke.isValid()) style.stroke = s.stroke;
				style.strokeWidth = s.strokeWidth;
				style.strokeStyle = s.strokeStyle;
				style.fillRule = s.fillRule;
				if (s.fill.isValid() || s.fillNone) {
					style.fill = s.fill;
					style.fillNone = s.fillNone;
				}
			}
		}
	}

	if (attrs.hasAttribute("style")) {
		const QString styleText = attrs.value("style").toString();
		parseStyleBodyInto(style, styleText);
	}
	if (attrs.hasAttribute("stroke")) {
		applyStyleKeyValue(style, "stroke", attrs.value("stroke").toString());
	}
	if (attrs.hasAttribute("fill-rule")) {
		applyStyleKeyValue(style, "fill-rule", attrs.value("fill-rule").toString());
	}
	if (attrs.hasAttribute("stroke-width")) {
		applyStyleKeyValue(style, "stroke-width", attrs.value("stroke-width").toString());
	}
	if (attrs.hasAttribute("fill")) {
		applyStyleKeyValue(style, "fill", attrs.value("fill").toString());
	}
	return style;
}

static bool isHiddenByAttributes(const QXmlStreamAttributes &attrs) {
	if (attrs.hasAttribute("display")) {
		const QString v = attrs.value("display").toString().trimmed().toLower();
		if (v == "none") {
			return true;
		}
	}
	if (attrs.hasAttribute("visibility")) {
		const QString v = attrs.value("visibility").toString().trimmed().toLower();
		if (v == "hidden" || v == "collapse") {
			return true;
		}
	}
	if (attrs.hasAttribute("opacity")) {
		bool ok = false;
		const double o = attrs.value("opacity").toString().trimmed().toDouble(&ok);
		if (ok && o <= 0.0) {
			return true;
		}
	}
	if (attrs.hasAttribute("style")) {
		const QString s = attrs.value("style").toString().toLower();
		if (s.contains("display:none") || s.contains("display: none")) {
			return true;
		}
		if (s.contains("visibility:hidden") || s.contains("visibility: hidden") || s.contains("visibility:collapse") || s.contains("visibility: collapse")) {
			return true;
		}
		// Very common in exported SVGs.
		if (s.contains("opacity:0") || s.contains("opacity: 0")) {
			return true;
		}
	}
	return false;
}

static bool cssBodyHidesElement(const QString &body) {
	const QString b = body.toLower();
	if (b.contains("display:none") || b.contains("display: none")) {
		return true;
	}
	if (b.contains("visibility:hidden") || b.contains("visibility: hidden") || b.contains("visibility:collapse") || b.contains("visibility: collapse")) {
		return true;
	}
	QRegularExpression reOpacity("opacity\\s*:\\s*0(?:\\.0+)?(?:\\s*;|\\s*$)");
	return reOpacity.match(b).hasMatch();
}

static void parseHiddenFromCss(const QString &css, QSet<QString> &hiddenClasses, QSet<QString> &hiddenIds) {
	QString t = css;
	// Strip /* ... */ comments.
	t.remove(QRegularExpression("/\\*.*?\\*/", QRegularExpression::DotMatchesEverythingOption));

	QRegularExpression ruleRe("([^{}]+)\\{([^}]*)\\}");
	auto it = ruleRe.globalMatch(t);
	while (it.hasNext()) {
		const auto m = it.next();
		const QString selectors = m.captured(1);
		const QString body = m.captured(2);
		if (!cssBodyHidesElement(body)) {
			continue;
		}
		QRegularExpression classRe("\\.([A-Za-z0-9_-]+)");
		auto itC = classRe.globalMatch(selectors);
		while (itC.hasNext()) {
			hiddenClasses.insert(itC.next().captured(1));
		}
		QRegularExpression idRe("#([A-Za-z0-9_-]+)");
		auto itI = idRe.globalMatch(selectors);
		while (itI.hasNext()) {
			hiddenIds.insert(itI.next().captured(1));
		}
	}
}

static bool isHiddenByCssSelectors(const QXmlStreamAttributes &attrs, const QSet<QString> &hiddenClasses, const QSet<QString> &hiddenIds) {
	if (!hiddenIds.isEmpty() && attrs.hasAttribute("id")) {
		const QString id = attrs.value("id").toString().trimmed();
		if (!id.isEmpty() && hiddenIds.contains(id)) {
			return true;
		}
	}
	if (!hiddenClasses.isEmpty() && attrs.hasAttribute("class")) {
		const QString cls = attrs.value("class").toString();
		static const QRegularExpression reWs(QStringLiteral("\\s+"));
		const QStringList parts = cls.split(reWs, Qt::SkipEmptyParts);
		for (const auto &p : parts) {
			if (hiddenClasses.contains(p.trimmed())) {
				return true;
			}
		}
	}
	return false;
}

static bool parseTranslateOnlyTransform(const QString &transform, QPointF &outTranslate) {
	// Phase 1: only translate(x [y])
	const QString t = transform.trimmed();
	if (t.isEmpty()) {
		outTranslate = QPointF(0, 0);
		return true;
	}
	QRegularExpression re(
		"^translate\\s*\\(([^\\)]*)\\)\\s*$",
		QRegularExpression::CaseInsensitiveOption);
	auto m = re.match(t);
	if (!m.hasMatch()) {
		return false;
	}
	const QVector<double> nums = parseNumberList(QStringView(m.capturedView(1)));
	if (nums.size() < 1) {
		return false;
	}
	const double x = nums[0];
	const double y = nums.size() >= 2 ? nums[1] : 0.0;
	outTranslate = QPointF(x, y);
	return true;
}

static std::optional<QTransform> parseSvgTransform(const QString &transform) {
	const QString t = transform.trimmed();
	if (t.isEmpty()) {
		return QTransform();
	}

	QTransform total;
	bool sawAny = false;

	QRegularExpression re("([a-zA-Z]+)\\s*\\(([^\\)]*)\\)");
	auto it = re.globalMatch(t);
	while (it.hasNext()) {
		auto m = it.next();
		sawAny = true;
		const QString name = m.captured(1).trimmed().toLower();
		const QVector<double> nums = parseNumberList(QStringView(m.capturedView(2)));

		QTransform op;
		if (name == "translate") {
			if (nums.size() < 1) {
				return std::nullopt;
			}
			const double x = nums[0];
			const double y = nums.size() >= 2 ? nums[1] : 0.0;
			op.translate(x, y);
		} else if (name == "scale") {
			if (nums.size() < 1) {
				return std::nullopt;
			}
			const double sx = nums[0];
			const double sy = nums.size() >= 2 ? nums[1] : sx;
			op.scale(sx, sy);
		} else if (name == "rotate") {
			if (nums.size() < 1) {
				return std::nullopt;
			}
			const double a = nums[0];
			if (nums.size() >= 3) {
				const double cx = nums[1];
				const double cy = nums[2];
				op.translate(cx, cy);
				op.rotate(a);
				op.translate(-cx, -cy);
			} else {
				op.rotate(a);
			}
		} else if (name == "matrix") {
			if (nums.size() < 6) {
				return std::nullopt;
			}
			// SVG matrix(a b c d e f): x' = a*x + c*y + e, y' = b*x + d*y + f
			op = QTransform(nums[0], nums[1], nums[2], nums[3], nums[4], nums[5]);
		} else if (name == "skewx") {
			if (nums.size() < 1) {
				return std::nullopt;
			}
			const double a = nums[0] * M_PI / 180.0;
			op.shear(std::tan(a), 0.0);
		} else if (name == "skewy") {
			if (nums.size() < 1) {
				return std::nullopt;
			}
			const double a = nums[0] * M_PI / 180.0;
			op.shear(0.0, std::tan(a));
		} else {
			return std::nullopt;
		}

		// SVG applies transforms in the order provided: p' = Tn(...T2(T1(p)))
		// Therefore compose as: total = op * total.
		total = op * total;
	}

	if (!sawAny) {
		// If there were characters but no matches, treat as unsupported.
		return std::nullopt;
	}
	return total;
}

static bool isTranslateOnly(const QTransform &t) {
	return qFuzzyCompare(t.m11(), 1.0) && qFuzzyCompare(t.m22(), 1.0) && qFuzzyCompare(t.m12(), 0.0) &&
			qFuzzyCompare(t.m21(), 0.0) && qFuzzyCompare(t.m13(), 0.0) && qFuzzyCompare(t.m23(), 0.0) &&
			qFuzzyCompare(t.m31(), 0.0) && qFuzzyCompare(t.m32(), 0.0) && qFuzzyCompare(t.m33(), 1.0);
}

static QPainterPath shapeToLocalPathForTransform(const SvgShape &shape) {
	QPainterPath path;
	switch (shape.type) {
		case SvgShapeType::Rect:
			path.addRect(shape.rect);
			break;
		case SvgShapeType::Circle:
			path.addEllipse(shape.p1, shape.rect.width(), shape.rect.width());
			break;
		case SvgShapeType::Ellipse:
			path.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case SvgShapeType::Line:
			path.moveTo(shape.p1);
			path.lineTo(shape.p2);
			break;
		case SvgShapeType::Polyline:
		case SvgShapeType::Polygon:
			if (!shape.points.isEmpty()) {
				path.moveTo(shape.points[0]);
				for (int i = 1; i < shape.points.size(); ++i) {
					path.lineTo(shape.points[i]);
				}
				if (shape.type == SvgShapeType::Polygon) {
					path.closeSubpath();
				}
			}
			break;
		case SvgShapeType::Path:
			path = shape.path;
			break;
		case SvgShapeType::Text:
			// Text isn't baked into geometry in structured mode; keep transforms.
			path.addRect(QRectF(shape.p1, QSizeF(1.0, 1.0)));
			break;
		case SvgShapeType::Image:
			break;
	}
	return path;
}

static QString numberToSvg(double v) {
	return QString::number(v, 'g', 12);
}

static QString escapeXml(const QString &s) {
	QString out = s;
	out.replace('&', "&amp;");
	out.replace('"', "&quot;");
	out.replace('<', "&lt;");
	out.replace('>', "&gt;");
	return out;
}

static QString styleToSvgAttributes(const SvgStyle &style) {
	QStringList parts;
	if (style.fillNone) {
		parts << "fill=\"none\"";
	} else {
		parts << QString("fill=\"%1\"").arg(escapeXml(style.fill.name(QColor::HexRgb)));
	}
	// Preserve fill-rule so holes render correctly (e.g., boolean subtraction results).
	if (style.fillRule == Qt::OddEvenFill) {
		parts << "fill-rule=\"evenodd\"";
	}
	parts << QString("stroke=\"%1\"").arg(escapeXml(style.stroke.name(QColor::HexRgb)));
	parts << QString("stroke-width=\"%1\"").arg(numberToSvg(style.strokeWidth));
	if (style.strokeStyle == Qt::DashLine) {
		parts << "stroke-dasharray=\"4 2\"";
	}
	return parts.join(' ');
}

static constexpr auto kLayerNameAttr = "data-laserapp-layer";
static constexpr auto kLayerColorAttr = "data-laserapp-layer-color";
static constexpr auto kLayersAttr = "data-laserapp-layers";

static QString opTypeToString(LayerOperationType t) {
	switch (t) {
		case LayerOperationType::Cut:
			return "cut";
		case LayerOperationType::Engrave:
			return "engrave";
		case LayerOperationType::Tool:
			return "tool";
		case LayerOperationType::Label:
			return "label";
	}
	return "cut";
}

static QString engraveModeToString(EngraveMode m) {
	switch (m) {
		case EngraveMode::Fill:
			return "fill";
		case EngraveMode::Line:
			return "line";
	}
	return "fill";
}

static EngraveMode engraveModeFromString(const QString &s) {
	const QString v = s.trimmed().toLower();
	if (v == "line" || v == "outline") {
		return EngraveMode::Line;
	}
	return EngraveMode::Fill;
}

static LayerOperationType opTypeFromString(const QString &s) {
	const QString v = s.trimmed().toLower();
	if (v == "engrave" || v == "etch") {
		return LayerOperationType::Engrave;
	}
	if (v == "tool" || v == "tooling" || v == "mill" || v == "cnc") {
		return LayerOperationType::Tool;
	}
	if (v == "label" || v == "reference" || v == "doc") {
		return LayerOperationType::Label;
	}
	return LayerOperationType::Cut;
}

static int ensureLayer(SvgDocument &doc, QHash<QString, int> &indexByName, QString name, std::optional<QColor> color);

static QString layersToAttributeValue(const SvgDocument &doc) {
	QStringList parts;
	parts.reserve(doc.layers.size());
	for (const auto &layer : doc.layers) {
		const QString name = layer.name.isEmpty() ? QString("Layer") : layer.name;
		const QString color = layer.color.isValid() ? layer.color.name(QColor::HexRgb) : QString("#000000");
		// Fields 1-22: original layer properties
		// Fields 23-29: wobble, fill strategy, penbox (added later)
		parts << QString("%1|%2|%3|%4|%5|%6|%7|%8|%9|%10|%11|%12|%13|%14|%15|%16|%17|%18|%19|%20|%21|%22|%23|%24|%25|%26|%27|%28|%29")
				.arg(name,
					 color,
					 opTypeToString(layer.opType),
					 engraveModeToString(layer.engraveMode),
					 numberToSvg(layer.engraveFillIntervalMm),
					 numberToSvg(layer.leadInMm),
					 numberToSvg(layer.leadOutMm),
					 numberToSvg(layer.dashOnMm),
					 numberToSvg(layer.dashOffMm))
				.arg(numberToSvg(layer.passOffsetMm),
					 numberToSvg(layer.zOffsetMm),
					 QString::number(layer.minPowerS),
					 QString::number(layer.maxPowerS),
					 layer.gradientFillEnabled ? QStringLiteral("1") : QStringLiteral("0"),
					 QString::number(layer.gradientStartPowerS),
					 QString::number(layer.gradientEndPowerS),
					 numberToSvg(layer.feedRateMmPerMin),
					 QString::number(layer.powerS))
				.arg(QString::number(layer.passes),
					 numberToSvg(layer.cornerRampMm),
					 QString::number(layer.cornerPowerS),
					 numberToSvg(layer.cornerFeedScale),
					 layer.wobbleEnabled ? QStringLiteral("1") : QStringLiteral("0"),
					 QString::number(layer.wobblePattern),
					 numberToSvg(layer.wobbleRadius),
					 numberToSvg(layer.wobbleSpeed),
					 QString::number(layer.fillStrategy))
				+ QStringLiteral("|")
				+ numberToSvg(layer.fillCrossAngle2)
				+ QStringLiteral("|")
				+ layer.penboxName
				+ QStringLiteral("|")
				+ layer.machineAssignment;
	}
	return parts.join(';');
}

static void parseLayersAttributeValue(const QString &value, SvgDocument &doc, QHash<QString, int> &indexByName) {
	const QString v = value.trimmed();
	if (v.isEmpty()) {
		return;
	}
	const QStringList entries = v.split(';', Qt::SkipEmptyParts);
	for (const QString &entry : entries) {
		const QStringList fields = entry.split('|');
		const QString name = fields.value(0).trimmed();
		const QString colorText = fields.value(1).trimmed();
		const QString opText = fields.value(2).trimmed();
		// Note: older files used 6 fields; newer files include engraveMode, and later fill interval.
		QString engraveModeText;
		QString intervalText;
		QString leadInText;
		QString leadOutText;
		QString dashOnText;
		QString dashOffText;
		QString passOffsetText;
		QString zOffsetText;
		QString minPowerText;
		QString maxPowerText;
		QString gradientEnabledText;
		QString gradientStartText;
		QString gradientEndText;
		QString feedText;
		QString powerText;
		QString passesText;
		QString cornerRampText;
		QString cornerPowerText;
		QString cornerFeedText;
		QString wobbleEnabledText;
		QString wobblePatternText;
		QString wobbleRadiusText;
		QString wobbleSpeedText;
		QString fillStrategyText;
		QString fillCrossAngle2Text;
		QString penboxNameText;
		QString machineAssignmentText;
		if (fields.size() >= 30) {
			machineAssignmentText = fields.value(29).trimmed();
		}
		if (fields.size() >= 29) {
			// v29 format: includes wobble, fill strategy, penbox
			wobbleEnabledText = fields.value(22).trimmed();
			wobblePatternText = fields.value(23).trimmed();
			wobbleRadiusText = fields.value(24).trimmed();
			wobbleSpeedText = fields.value(25).trimmed();
			fillStrategyText = fields.value(26).trimmed();
			fillCrossAngle2Text = fields.value(27).trimmed();
			penboxNameText = fields.value(28).trimmed();
		}
		if (fields.size() >= 22) {
			engraveModeText = fields.value(3).trimmed();
			intervalText = fields.value(4).trimmed();
			leadInText = fields.value(5).trimmed();
			leadOutText = fields.value(6).trimmed();
			dashOnText = fields.value(7).trimmed();
			dashOffText = fields.value(8).trimmed();
			passOffsetText = fields.value(9).trimmed();
			zOffsetText = fields.value(10).trimmed();
			minPowerText = fields.value(11).trimmed();
			maxPowerText = fields.value(12).trimmed();
			gradientEnabledText = fields.value(13).trimmed();
			gradientStartText = fields.value(14).trimmed();
			gradientEndText = fields.value(15).trimmed();
			feedText = fields.value(16).trimmed();
			powerText = fields.value(17).trimmed();
			passesText = fields.value(18).trimmed();
			cornerRampText = fields.value(19).trimmed();
			cornerPowerText = fields.value(20).trimmed();
			cornerFeedText = fields.value(21).trimmed();
		} else if (fields.size() >= 19) {
			engraveModeText = fields.value(3).trimmed();
			intervalText = fields.value(4).trimmed();
			leadInText = fields.value(5).trimmed();
			leadOutText = fields.value(6).trimmed();
			dashOnText = fields.value(7).trimmed();
			dashOffText = fields.value(8).trimmed();
			passOffsetText = fields.value(9).trimmed();
			zOffsetText = fields.value(10).trimmed();
			minPowerText = fields.value(11).trimmed();
			maxPowerText = fields.value(12).trimmed();
			gradientEnabledText = fields.value(13).trimmed();
			gradientStartText = fields.value(14).trimmed();
			gradientEndText = fields.value(15).trimmed();
			feedText = fields.value(16).trimmed();
			powerText = fields.value(17).trimmed();
			passesText = fields.value(18).trimmed();
		} else if (fields.size() >= 8) {
			engraveModeText = fields.value(3).trimmed();
			intervalText = fields.value(4).trimmed();
			feedText = fields.value(5).trimmed();
			powerText = fields.value(6).trimmed();
			passesText = fields.value(7).trimmed();
		} else if (fields.size() >= 7) {
			engraveModeText = fields.value(3).trimmed();
			feedText = fields.value(4).trimmed();
			powerText = fields.value(5).trimmed();
			passesText = fields.value(6).trimmed();
		} else {
			// Legacy 6-field format.
			feedText = fields.value(3).trimmed();
			powerText = fields.value(4).trimmed();
			passesText = fields.value(5).trimmed();
		}

		std::optional<QColor> c;
		if (!colorText.isEmpty()) {
			QColor parsed = QColor::fromString(colorText);
			if (parsed.isValid()) {
				c = parsed;
			}
		}
		const int idx = ensureLayer(doc, indexByName, name, c);
		if (idx >= 0 && idx < doc.layers.size()) {
			if (!opText.isEmpty()) {
				doc.layers[idx].opType = opTypeFromString(opText);
			}
			if (!engraveModeText.isEmpty()) {
				doc.layers[idx].engraveMode = engraveModeFromString(engraveModeText);
			}
			if (!intervalText.isEmpty()) {
				bool ok = false;
				const double v = intervalText.toDouble(&ok);
				if (ok && v >= 0.0) {
					doc.layers[idx].engraveFillIntervalMm = v;
				}
			}
			if (!leadInText.isEmpty()) {
				bool ok = false;
				const double v = leadInText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].leadInMm = v;
			}
			if (!leadOutText.isEmpty()) {
				bool ok = false;
				const double v = leadOutText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].leadOutMm = v;
			}
			if (!dashOnText.isEmpty()) {
				bool ok = false;
				const double v = dashOnText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].dashOnMm = v;
			}
			if (!dashOffText.isEmpty()) {
				bool ok = false;
				const double v = dashOffText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].dashOffMm = v;
			}
			if (!passOffsetText.isEmpty()) {
				bool ok = false;
				const double v = passOffsetText.toDouble(&ok);
				if (ok) doc.layers[idx].passOffsetMm = v;
			}
			if (!zOffsetText.isEmpty()) {
				bool ok = false;
				const double v = zOffsetText.toDouble(&ok);
				if (ok) doc.layers[idx].zOffsetMm = v;
			}
			if (!minPowerText.isEmpty()) {
				bool ok = false;
				const int v = minPowerText.toInt(&ok);
				if (ok) doc.layers[idx].minPowerS = v;
			}
			if (!maxPowerText.isEmpty()) {
				bool ok = false;
				const int v = maxPowerText.toInt(&ok);
				if (ok) doc.layers[idx].maxPowerS = v;
			}
			if (!gradientEnabledText.isEmpty()) {
				doc.layers[idx].gradientFillEnabled = (gradientEnabledText.toInt() != 0);
			}
			if (!gradientStartText.isEmpty()) {
				bool ok = false;
				const int v = gradientStartText.toInt(&ok);
				if (ok) doc.layers[idx].gradientStartPowerS = v;
			}
			if (!gradientEndText.isEmpty()) {
				bool ok = false;
				const int v = gradientEndText.toInt(&ok);
				if (ok) doc.layers[idx].gradientEndPowerS = v;
			}
			if (!feedText.isEmpty()) {
				bool ok = false;
				const double f = feedText.toDouble(&ok);
				if (ok && f > 0.0) {
					doc.layers[idx].feedRateMmPerMin = f;
				}
			}
			if (!powerText.isEmpty()) {
				bool ok = false;
				const int p = powerText.toInt(&ok);
				if (ok && p >= 0) {
					doc.layers[idx].powerS = p;
				}
			}
			if (!passesText.isEmpty()) {
				bool ok = false;
				const int n = passesText.toInt(&ok);
				if (ok && n >= 1) {
					doc.layers[idx].passes = n;
				}
			}
			if (!cornerRampText.isEmpty()) {
				bool ok = false;
				const double v = cornerRampText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].cornerRampMm = v;
			}
			if (!cornerPowerText.isEmpty()) {
				bool ok = false;
				const int v = cornerPowerText.toInt(&ok);
				if (ok) doc.layers[idx].cornerPowerS = v;
			}
			if (!cornerFeedText.isEmpty()) {
				bool ok = false;
				const double v = cornerFeedText.toDouble(&ok);
				if (ok && v > 0.0) doc.layers[idx].cornerFeedScale = v;
			}
			// Wobble, fill strategy, penbox (fields 23-29)
			if (!wobbleEnabledText.isEmpty()) {
				doc.layers[idx].wobbleEnabled = (wobbleEnabledText.toInt() != 0);
			}
			if (!wobblePatternText.isEmpty()) {
				bool ok = false;
				const int v = wobblePatternText.toInt(&ok);
				if (ok) doc.layers[idx].wobblePattern = v;
			}
			if (!wobbleRadiusText.isEmpty()) {
				bool ok = false;
				const double v = wobbleRadiusText.toDouble(&ok);
				if (ok && v >= 0.0) doc.layers[idx].wobbleRadius = v;
			}
			if (!wobbleSpeedText.isEmpty()) {
				bool ok = false;
				const double v = wobbleSpeedText.toDouble(&ok);
				if (ok && v > 0.0) doc.layers[idx].wobbleSpeed = v;
			}
			if (!fillStrategyText.isEmpty()) {
				bool ok = false;
				const int v = fillStrategyText.toInt(&ok);
				if (ok) doc.layers[idx].fillStrategy = v;
			}
			if (!fillCrossAngle2Text.isEmpty()) {
				bool ok = false;
				const double v = fillCrossAngle2Text.toDouble(&ok);
				if (ok) doc.layers[idx].fillCrossAngle2 = v;
			}
			if (!penboxNameText.isEmpty()) {
				doc.layers[idx].penboxName = penboxNameText;
			}
			if (!machineAssignmentText.isEmpty()) {
				doc.layers[idx].machineAssignment = machineAssignmentText;
			}
		}
	}
}

static int ensureLayer(SvgDocument &doc, QHash<QString, int> &indexByName, QString name, std::optional<QColor> color) {
	name = name.trimmed();
	if (name.isEmpty()) {
		name = "Layer 1";
	}
	auto it = indexByName.find(name);
	if (it != indexByName.end()) {
		const int idx = it.value();
		if (color.has_value() && idx >= 0 && idx < doc.layers.size()) {
			doc.layers[idx].color = *color;
		}
		return idx;
	}
	const int newIdx = doc.layers.size();
	SvgLayer layer;
	layer.name = name;
	// Default operation settings (laser-first). These can be overridden by the stored layer list.
	layer.opType = LayerOperationType::Cut;
	layer.engraveMode = EngraveMode::Fill;
	layer.engraveFillIntervalMm = 0.0;
	layer.feedRateMmPerMin = 800.0;
	layer.powerS = 1000;
	layer.passes = 1;
	// Default Layer 1 to white for dark mode, but auto-convert to black in light mode
	if (color.has_value()) {
		layer.color = *color;
	} else {
		if (newIdx == 0 && name == "Layer 1") {
			// Use white in dark mode, black in light mode for better visibility
			layer.color = isDarkModeActive() ? QColor(Qt::white) : QColor(Qt::black);
		} else {
			layer.color = QColor(Qt::black);
		}
	}
	doc.layers.push_back(layer);
	indexByName.insert(name, newIdx);
	return newIdx;
}

static bool isPathSep(const QChar c) {
	return c.isSpace() || c == ',';
}

static void skipPathSeps(QStringView d, qsizetype &i) {
	while (i < d.size() && isPathSep(d[i])) {
		++i;
	}
}

static bool parsePathNumber(QStringView d, qsizetype &i, double &out) {
	skipPathSeps(d, i);
	if (i >= d.size()) {
		return false;
	}

	const qsizetype start = i;
	if (d[i] == '+' || d[i] == '-') {
		++i;
	}

	bool sawDigit = false;
	while (i < d.size() && d[i].isDigit()) {
		sawDigit = true;
		++i;
	}
	if (i < d.size() && d[i] == '.') {
		++i;
		while (i < d.size() && d[i].isDigit()) {
			sawDigit = true;
			++i;
		}
	}
	if (!sawDigit) {
		i = start;
		return false;
	}

	if (i < d.size() && (d[i] == 'e' || d[i] == 'E')) {
		const qsizetype ePos = i;
		++i;
		if (i < d.size() && (d[i] == '+' || d[i] == '-')) {
			++i;
		}
		bool expDigit = false;
		while (i < d.size() && d[i].isDigit()) {
			expDigit = true;
			++i;
		}
		if (!expDigit) {
			i = ePos;
		}
	}

	bool ok = false;
	out = d.mid(start, i - start).toDouble(&ok);
	if (!ok) {
		i = start;
		return false;
	}
	return true;
}

static QPointF rotatePoint(const QPointF &p, double rad) {
	const double c = std::cos(rad);
	const double s = std::sin(rad);
	return QPointF(p.x() * c - p.y() * s, p.x() * s + p.y() * c);
}

static double vectorAngle(const QPointF &u, const QPointF &v) {
	const double dot = u.x() * v.x() + u.y() * v.y();
	const double cross = u.x() * v.y() - u.y() * v.x();
	return std::atan2(cross, dot);
}

static void appendSvgArcAsCubics(QPainterPath &path,
					 const QPointF &p0,
					 const QPointF &p1,
					 double rxIn,
					 double ryIn,
					 double xAxisRotationDeg,
					 bool largeArc,
					 bool sweep) {
	// Implements SVG elliptical arc conversion to cubic Beziers (per SVG spec).
	// If radii are zero, the arc is treated as a straight line.
	double rx = std::abs(rxIn);
	double ry = std::abs(ryIn);
	if (rx < 1e-12 || ry < 1e-12) {
		path.lineTo(p1);
		return;
	}

	const double phi = xAxisRotationDeg * M_PI / 180.0;
	// Step 1: compute (x1', y1')
	const QPointF halfDelta = (p0 - p1) * 0.5;
	const QPointF dp = rotatePoint(halfDelta, -phi);
	const double x1p = dp.x();
	const double y1p = dp.y();

	// Step 2: ensure radii are large enough
	const double rx2 = rx * rx;
	const double ry2 = ry * ry;
	const double x1p2 = x1p * x1p;
	const double y1p2 = y1p * y1p;
	const double lam = (x1p2 / rx2) + (y1p2 / ry2);
	if (lam > 1.0) {
		const double s = std::sqrt(lam);
		rx *= s;
		ry *= s;
	}

	const double rx2b = rx * rx;
	const double ry2b = ry * ry;

	// Step 3: compute center (cx', cy')
	const double num = (rx2b * ry2b) - (rx2b * y1p2) - (ry2b * x1p2);
	const double den = (rx2b * y1p2) + (ry2b * x1p2);
	double coef = 0.0;
	if (den > 1e-24) {
		coef = std::sqrt(std::max(0.0, num / den));
	}
	const double sign = (largeArc != sweep) ? 1.0 : -1.0;
	const double cxp = sign * coef * ((rx * y1p) / ry);
	const double cyp = sign * coef * (-(ry * x1p) / rx);

	// Step 4: compute center (cx, cy)
	const QPointF c = rotatePoint(QPointF(cxp, cyp), phi) + (p0 + p1) * 0.5;

	// Step 5: compute angles
	const QPointF u((x1p - cxp) / rx, (y1p - cyp) / ry);
	const QPointF v((-x1p - cxp) / rx, (-y1p - cyp) / ry);
	double theta1 = vectorAngle(QPointF(1.0, 0.0), u);
	double delta = vectorAngle(u, v);
	if (!sweep && delta > 0.0) {
		delta -= 2.0 * M_PI;
	} else if (sweep && delta < 0.0) {
		delta += 2.0 * M_PI;
	}

	// Split into <= 90-degree segments.
	const int segments = std::max(1, int(std::ceil(std::abs(delta) / (M_PI / 2.0))));
	const double step = delta / double(segments);

	auto mapUnit = [&](const QPointF &q) -> QPointF {
		const QPointF e(rx * q.x(), ry * q.y());
		return rotatePoint(e, phi) + c;
	};

	for (int seg = 0; seg < segments; ++seg) {
		const double t1 = theta1 + step * double(seg);
		const double t2 = theta1 + step * double(seg + 1);
		const double dt = t2 - t1;
		const double alpha = (4.0 / 3.0) * std::tan(dt / 4.0);

		const QPointF pA(std::cos(t1), std::sin(t1));
		const QPointF pD(std::cos(t2), std::sin(t2));
		const QPointF pB(pA.x() - alpha * std::sin(t1), pA.y() + alpha * std::cos(t1));
		const QPointF pC(pD.x() + alpha * std::sin(t2), pD.y() - alpha * std::cos(t2));

		path.cubicTo(mapUnit(pB), mapUnit(pC), mapUnit(pD));
	}
}

static std::optional<QPainterPath> parseSvgPathD(const QString &dText) {
	const QStringView d(dText);
	qsizetype i = 0;
	QPainterPath path;
	QChar cmd;
	QChar prevCmd;
	QPointF lastCubicCtrl(0, 0);
	QPointF lastQuadCtrl(0, 0);
	bool haveCubicCtrl = false;
	bool haveQuadCtrl = false;

	auto currentPos = [&]() -> QPointF {
		return path.isEmpty() ? QPointF(0, 0) : path.currentPosition();
	};

	while (true) {
		skipPathSeps(d, i);
		if (i >= d.size()) {
			break;
		}

		const QChar c = d[i];
		if (c.isLetter()) {
			cmd = c;
			++i;
			skipPathSeps(d, i);
		}
		if (cmd.isNull()) {
			return std::nullopt;
		}

		switch (cmd.toLatin1()) {
			case 'M':
			case 'm': {
				bool first = true;
				while (true) {
					qsizetype before = i;
					double x = 0.0;
					double y = 0.0;
					if (!parsePathNumber(d, i, x) || !parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					QPointF p(x, y);
					if (cmd == 'm') {
						p += currentPos();
					}
					if (first) {
						path.moveTo(p);
						first = false;
					} else {
						path.lineTo(p);
					}
				}
				haveCubicCtrl = false;
				haveQuadCtrl = false;
				break;
			}
			case 'L':
			case 'l': {
				while (true) {
					qsizetype before = i;
					double x = 0.0;
					double y = 0.0;
					if (!parsePathNumber(d, i, x) || !parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					QPointF p(x, y);
					if (cmd == 'l') {
						p += currentPos();
					}
					path.lineTo(p);
				}
				haveCubicCtrl = false;
				haveQuadCtrl = false;
				break;
			}
			case 'H':
			case 'h': {
				while (true) {
					qsizetype before = i;
					double x = 0.0;
					if (!parsePathNumber(d, i, x)) {
						i = before;
						break;
					}
					QPointF p = currentPos();
					p.setX((cmd == 'h') ? (p.x() + x) : x);
					path.lineTo(p);
				}
				haveCubicCtrl = false;
				haveQuadCtrl = false;
				break;
			}
			case 'V':
			case 'v': {
				while (true) {
					qsizetype before = i;
					double y = 0.0;
					if (!parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					QPointF p = currentPos();
					p.setY((cmd == 'v') ? (p.y() + y) : y);
					path.lineTo(p);
				}
				haveCubicCtrl = false;
				haveQuadCtrl = false;
				break;
			}
			case 'C':
			case 'c': {
				while (true) {
					qsizetype before = i;
					double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0, x = 0.0, y = 0.0;
					if (!parsePathNumber(d, i, x1) || !parsePathNumber(d, i, y1) || !parsePathNumber(d, i, x2) ||
						!parsePathNumber(d, i, y2) || !parsePathNumber(d, i, x) || !parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					QPointF c1(x1, y1);
					QPointF c2(x2, y2);
					QPointF p(x, y);
					if (cmd == 'c') {
						const QPointF cur = currentPos();
						c1 += cur;
						c2 += cur;
						p += cur;
					}
					path.cubicTo(c1, c2, p);
					lastCubicCtrl = c2;
					haveCubicCtrl = true;
					haveQuadCtrl = false;
				}
				break;
			}
			case 'S':
			case 's': {
				while (true) {
					qsizetype before = i;
					double x2 = 0.0, y2 = 0.0, x = 0.0, y = 0.0;
					if (!parsePathNumber(d, i, x2) || !parsePathNumber(d, i, y2) || !parsePathNumber(d, i, x) ||
						!parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					const QPointF cur = currentPos();
					QPointF c1 = cur;
					if (haveCubicCtrl && (prevCmd == 'C' || prevCmd == 'c' || prevCmd == 'S' || prevCmd == 's')) {
						c1 = cur + (cur - lastCubicCtrl);
					}
					QPointF c2(x2, y2);
					QPointF p(x, y);
					if (cmd == 's') {
						c2 += cur;
						p += cur;
					}
					path.cubicTo(c1, c2, p);
					lastCubicCtrl = c2;
					haveCubicCtrl = true;
					haveQuadCtrl = false;
				}
				break;
			}
			case 'Q':
			case 'q': {
				while (true) {
					qsizetype before = i;
					double x1 = 0.0, y1 = 0.0, x = 0.0, y = 0.0;
					if (!parsePathNumber(d, i, x1) || !parsePathNumber(d, i, y1) || !parsePathNumber(d, i, x) ||
						!parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					QPointF c(x1, y1);
					QPointF p(x, y);
					if (cmd == 'q') {
						const QPointF cur = currentPos();
						c += cur;
						p += cur;
					}
					path.quadTo(c, p);
					lastQuadCtrl = c;
					haveQuadCtrl = true;
					haveCubicCtrl = false;
				}
				break;
			}
			case 'T':
			case 't': {
				while (true) {
					qsizetype before = i;
					double x = 0.0, y = 0.0;
					if (!parsePathNumber(d, i, x) || !parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					const QPointF cur = currentPos();
					QPointF c = cur;
					if (haveQuadCtrl && (prevCmd == 'Q' || prevCmd == 'q' || prevCmd == 'T' || prevCmd == 't')) {
						c = cur + (cur - lastQuadCtrl);
					}
					QPointF p(x, y);
					if (cmd == 't') {
						p += cur;
					}
					path.quadTo(c, p);
					lastQuadCtrl = c;
					haveQuadCtrl = true;
					haveCubicCtrl = false;
				}
				break;
			}
			case 'A':
			case 'a': {
				while (true) {
					qsizetype before = i;
					double rx = 0.0, ry = 0.0, xRot = 0.0;
					double largeFlag = 0.0, sweepFlag = 0.0;
					double x = 0.0, y = 0.0;
					if (!parsePathNumber(d, i, rx) || !parsePathNumber(d, i, ry) || !parsePathNumber(d, i, xRot) ||
						!parsePathNumber(d, i, largeFlag) || !parsePathNumber(d, i, sweepFlag) ||
						!parsePathNumber(d, i, x) || !parsePathNumber(d, i, y)) {
						i = before;
						break;
					}
					const QPointF cur = currentPos();
					QPointF end(x, y);
					if (cmd == 'a') {
						end += cur;
					}
					// Spec: if end == start, arc is a no-op.
					if (QLineF(cur, end).length() < 1e-12) {
						continue;
					}
					appendSvgArcAsCubics(path, cur, end, rx, ry, xRot, (largeFlag != 0.0), (sweepFlag != 0.0));
					lastCubicCtrl = path.currentPosition();
					haveCubicCtrl = true;
					haveQuadCtrl = false;
				}
				break;
			}
			case 'Z':
			case 'z':
				path.closeSubpath();
				haveCubicCtrl = false;
				haveQuadCtrl = false;
				break;
			default:
				return std::nullopt;
		}
		prevCmd = cmd;
	}

	return path;
}

static QString painterPathToSvgDMinimal(const QPainterPath &path) {
	// Note: this intentionally prefers M/L/Z-only output for robustness and simplicity.
	// However, Qt's toSubpathPolygons() can decompose OddEven compound paths (e.g. internal gear rings)
	// into many polygons, which then round-trips back as "separate tooth islands".
	// For OddEven paths, serialize the actual path elements instead to preserve subpaths.
	auto serializeElements = [&]() -> QString {
		QStringList e;
		QPointF subpathStart;
		QPointF lastPos;
		bool haveSubpath = false;
		bool subpathHasSegments = false;

		for (int i = 0; i < path.elementCount(); ++i) {
			const QPainterPath::Element el = path.elementAt(i);
			switch (el.type) {
				case QPainterPath::MoveToElement: {
					// Close previous subpath if its last point is near its start (indicating closure).
					if (haveSubpath && subpathHasSegments) {
						if (QLineF(lastPos, subpathStart).length() < 1e-6) {
							e << "Z";
						}
					}
					subpathStart = QPointF(el.x, el.y);
					lastPos = subpathStart;
					haveSubpath = true;
					subpathHasSegments = false;
					e << QString("M %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
					break;
				}
				case QPainterPath::LineToElement:
					subpathHasSegments = true;
					lastPos = QPointF(el.x, el.y);
					e << QString("L %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
					break;
				case QPainterPath::CurveToElement: {
					subpathHasSegments = true;
					// Cubic: CurveToElement is ctrl1, followed by 2 CurveToDataElements (ctrl2, end).
					if (i + 2 < path.elementCount()) {
						const auto c1 = el;
						const auto c2 = path.elementAt(i + 1);
						const auto end = path.elementAt(i + 2);
						e << QString("C %1 %2 %3 %4 %5 %6")
								 .arg(numberToSvg(c1.x), numberToSvg(c1.y),
									 numberToSvg(c2.x), numberToSvg(c2.y),
									 numberToSvg(end.x), numberToSvg(end.y));
						lastPos = QPointF(end.x, end.y);
						i += 2;
					} else {
						// Malformed path; best-effort emit as a line.
						lastPos = QPointF(el.x, el.y);
						e << QString("L %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
					}
					break;
				}
				case QPainterPath::CurveToDataElement:
					// Handled as part of CurveToElement.
					break;
			}
		}
		// Close final subpath if its last point is near its start.
		if (haveSubpath && subpathHasSegments) {
			if (QLineF(lastPos, subpathStart).length() < 1e-6) {
				e << "Z";
			}
		}
		return e.join(' ');
	};

	if (path.fillRule() == Qt::OddEvenFill) {
		return serializeElements();
	}

	// For WindingFill paths, use the fallback serialization to preserve the continuous path.
	// toSubpathPolygons() would decompose continuous paths (like gear tooth outlines) into separate polygons.
	
	QStringList e;
	for (int i = 0; i < path.elementCount(); ++i) {
		const QPainterPath::Element el = path.elementAt(i);
		switch (el.type) {
			case QPainterPath::MoveToElement:
				e << QString("M %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
				break;
			case QPainterPath::LineToElement:
				e << QString("L %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
				break;
			case QPainterPath::CurveToElement: {
				// Cubic: CurveToElement is ctrl1, followed by 2 CurveToDataElements (ctrl2, end).
				if (i + 2 < path.elementCount()) {
					const auto c1 = el;
					const auto c2 = path.elementAt(i + 1);
					const auto end = path.elementAt(i + 2);
					e << QString("C %1 %2 %3 %4 %5 %6")
							 .arg(numberToSvg(c1.x), numberToSvg(c1.y),
								 numberToSvg(c2.x), numberToSvg(c2.y),
								 numberToSvg(end.x), numberToSvg(end.y));
					i += 2;
				} else {
					// Malformed path; best-effort emit as a line.
					e << QString("L %1 %2").arg(numberToSvg(el.x), numberToSvg(el.y));
				}
				break;
			}
			case QPainterPath::CurveToDataElement:
				// Handled as part of CurveToElement.
				break;
		}
	}
	return e.join(' ');
}

static QString transformToSvgAttribute(const QTransform &t) {
	// SVG matrix(a b c d e f): x' = a*x + c*y + e, y' = b*x + d*y + f
	return QString("matrix(%1 %2 %3 %4 %5 %6)")
			.arg(numberToSvg(t.m11()),
				 numberToSvg(t.m12()),
				 numberToSvg(t.m21()),
				 numberToSvg(t.m22()),
				 numberToSvg(t.dx()),
				 numberToSvg(t.dy()));
}

// Search the raw SVG bytes for a <pattern id="..."> that contains an <image ... href="..."/>
static QString findPatternImageHref(const QByteArray &svgUtf8, const QString &patternId) {
	if (patternId.trimmed().isEmpty()) return QString();
	const QString id = QRegularExpression::escape(patternId);
	// Match the pattern element with the given id and capture the first <image ... href="..."> inside it.
	const QRegularExpression re(QStringLiteral("<pattern[^>]*id=\"%1\"[\\s\\S]*?<image[^>]*(?:href|xlink:href)=\"([^\"]+)\"" ).arg(id), QRegularExpression::CaseInsensitiveOption);
	auto m = re.match(QString::fromUtf8(svgUtf8));
	if (!m.hasMatch()) return QString();
	return m.captured(1);
}

static bool svgUsesPreviewOnlyFeatures(const QByteArray &svgUtf8, QString *reasonOut) {
	// Canva (and similar tools) often rely on masks/clip-path/filters. Our structured import does
	// not fully implement those rendering features; importing them as editable shapes can produce
	// large incorrect black rectangles. When detected, prefer preview-only rendering (QSvgRenderer).
	QXmlStreamReader probe(svgUtf8);
	while (!probe.atEnd()) {
		const auto token = probe.readNext();
		if (probe.hasError()) {
			// Let the real parser surface XML errors.
			return false;
		}
		if (token != QXmlStreamReader::StartElement) {
			continue;
		}
		const QString name = probe.name().toString();
		if (name == "mask" || name == "filter") {
			if (reasonOut) {
				*reasonOut = QString("SVG uses <%1> (mask/filter), preview-only for correctness").arg(name);
			}
			return true;
		}

		const auto attrs = probe.attributes();
		// Direct presentation attributes.
		if (attrs.hasAttribute("mask") || attrs.hasAttribute("filter")) {
			if (reasonOut) {
				QString which;
				if (attrs.hasAttribute("mask")) which = "mask";
				else if (attrs.hasAttribute("filter")) which = "filter";
				*reasonOut = QString("SVG uses %1=... (mask/filter), preview-only for correctness").arg(which);
			}
			return true;
		}
		// Styles (common in Canva exports): style="clip-path:url(#...)" etc.
		if (attrs.hasAttribute("style")) {
			const QString style = attrs.value("style").toString();
			const QString lower = style.toLower();
			if (lower.contains("mask:") || lower.contains("filter:")) {
				if (reasonOut) {
					*reasonOut = QString("SVG uses style-based mask/filter, preview-only for correctness");
				}
				return true;
			}
		}
	}
	return false;
}

ParseResult tryParseStructuredSvg(const QByteArray &svgUtf8, StructuredSvgMode mode, bool allowHeuristics) {
	ParseResult result;
	if (mode == StructuredSvgMode::StrictPreviewOnly) {
		QString reason;
		if (svgUsesPreviewOnlyFeatures(svgUtf8, &reason)) {
			result.reason = reason;
			return result;
		}
	}

	QXmlStreamReader xml(svgUtf8);
	SvgDocument doc;
	QHash<QString, int> layerIndexByName;
	int svgDepth = 0;
	bool inSvg = false;
	int depth = 0;
	QVector<QTransform> groupTransformStack;
	groupTransformStack.push_back(QTransform());
	int skipContainerDepth = -1;
	int styleTextDepth = -1;
	QString styleText;
	QSet<QString> hiddenClasses;
	QSet<QString> hiddenIds;
	QHash<QString, SvgStyle> classStyles;
	QHash<QString, SvgStyle> idStyles;
	SvgShape pendingTextShape;
	int pendingTextDepth = -1;
	QString pendingText;
	QHash<QString, QPainterPath> clipPaths;
	QVector<QPainterPath> clipStack;
	int clipDefDepth = -1;
	QString clipDefId;
	QPainterPath clipDefPath;
	QVector<QTransform> clipTransformStack;
	clipTransformStack.push_back(QTransform());
	bool hasLaserappMetadata = false;

	while (!xml.atEnd()) {
		const auto token = xml.readNext();
		if (xml.hasError()) {
			result.reason = xml.errorString();
			return result;
		}

		if (token == QXmlStreamReader::StartElement) {
			const int currentDepth = depth;
			depth++;
			const QString name = xml.name().toString();

			// Capture <style> blocks (often under <defs>) to honor display:none helper elements.
			if (name == "style") {
				styleTextDepth = currentDepth;
				styleText.clear();
				continue;
			}

			// Parse <clipPath> definitions (common in Canva exports).
			if (name == "clipPath") {
				const auto attrs = xml.attributes();
				clipDefDepth = currentDepth;
				clipDefId = attrs.value("id").toString().trimmed();
				clipDefPath = QPainterPath();
				clipTransformStack.clear();
				clipTransformStack.push_back(QTransform());
				continue;
			}

			if (skipContainerDepth >= 0) {
				continue;
			}

			if (name == "svg") {
				inSvg = true;
				svgDepth = currentDepth;
				const auto attrs = xml.attributes();
				doc.width = attrs.value("width").toString();
				doc.height = attrs.value("height").toString();
				doc.viewBox = attrs.value("viewBox").toString();
				if (attrs.hasAttribute(kLayersAttr)) {
					hasLaserappMetadata = true;
				}
				if (!hasLaserappMetadata) {
					for (const auto &a : attrs) {
						const QString qn = a.qualifiedName().toString();
						if (qn.startsWith(QStringLiteral("data-laserapp-"), Qt::CaseInsensitive)) {
							hasLaserappMetadata = true;
							break;
						}
					}
				}
				if (attrs.hasAttribute(kLayersAttr)) {
					parseLayersAttributeValue(attrs.value(kLayersAttr).toString(), doc, layerIndexByName);
				}
				if (doc.layers.isEmpty()) {
					ensureLayer(doc, layerIndexByName, "Layer 1", QColor(Qt::white));
				}
				continue;
			}

			if (!inSvg) {
				continue;
			}

			// If we are inside a <clipPath>, collect geometry into clipDefPath.
			if (clipDefDepth >= 0) {
				// Support groups/transforms inside clipPath.
				if (name == "g") {
					QTransform local;
					const auto attrs = xml.attributes();
					if (attrs.hasAttribute("transform")) {
						auto parsed = parseSvgTransform(attrs.value("transform").toString());
						if (parsed.has_value()) {
							local = *parsed;
						}
					}
					const QTransform parent = clipTransformStack.isEmpty() ? QTransform() : clipTransformStack.last();
					clipTransformStack.push_back(parent * local);
					continue;
				}

				const auto attrs = xml.attributes();
				SvgShape tmp;
				bool recognized = true;
				if (name == "rect") {
					tmp.type = SvgShapeType::Rect;
					const auto x = parseNumber(attrs.value("x"));
					const auto y = parseNumber(attrs.value("y"));
					const auto w = parseNumber(attrs.value("width"));
					const auto h = parseNumber(attrs.value("height"));
					tmp.rect = QRectF(x.value_or(0.0), y.value_or(0.0), w.value_or(0.0), h.value_or(0.0));
				} else if (name == "circle") {
					tmp.type = SvgShapeType::Circle;
					const auto cx = parseNumber(attrs.value("cx"));
					const auto cy = parseNumber(attrs.value("cy"));
					const auto r = parseNumber(attrs.value("r"));
					tmp.p1 = QPointF(cx.value_or(0.0), cy.value_or(0.0));
					tmp.rect = QRectF(0, 0, r.value_or(0.0), r.value_or(0.0));
				} else if (name == "ellipse") {
					tmp.type = SvgShapeType::Ellipse;
					const auto cx = parseNumber(attrs.value("cx"));
					const auto cy = parseNumber(attrs.value("cy"));
					const auto rx = parseNumber(attrs.value("rx"));
					const auto ry = parseNumber(attrs.value("ry"));
					tmp.p1 = QPointF(cx.value_or(0.0), cy.value_or(0.0));
					tmp.rect = QRectF(0, 0, rx.value_or(0.0), ry.value_or(0.0));
				} else if (name == "path") {
					tmp.type = SvgShapeType::Path;
					const QString d = attrs.value("d").toString();
					auto parsed = parseSvgPathD(d);
					if (parsed.has_value()) {
						tmp.path = *parsed;
					} else {
						recognized = false;
					}
				} else {
					recognized = false;
				}

				if (recognized) {
					// SVG clipPath supports clip-rule; default is nonzero.
					if (attrs.hasAttribute("clip-rule")) {
						if (tmp.type == SvgShapeType::Path) {
							tmp.path.setFillRule(parseFillRuleValue(attrs.value("clip-rule").toString()));
						}
					}
					QPainterPath p = shapeToLocalPathForTransform(tmp);
					QTransform local;
					if (attrs.hasAttribute("transform")) {
						auto parsed = parseSvgTransform(attrs.value("transform").toString());
						if (parsed.has_value()) {
							local = *parsed;
						}
					}
					const QTransform parent = clipTransformStack.isEmpty() ? QTransform() : clipTransformStack.last();
					const QTransform m = parent * local;
					clipDefPath.addPath(m.map(p));
				}
				continue;
			}

			// Skip common non-geometry containers produced by editors.
			if (name == "defs" || name == "metadata" || name == "namedview") {
				skipContainerDepth = currentDepth;
				continue;
			}
			if (name == "title" || name == "desc") {
				continue;
			}
			if (name == "style") {
				continue;
			}

			// Support nested groups with translate-only transforms.
			if (name == "g") {
				QTransform local;
				const auto attrs = xml.attributes();
				if (isHiddenByAttributes(attrs) || isHiddenByCssSelectors(attrs, hiddenClasses, hiddenIds)) {
					skipContainerDepth = currentDepth;
					continue;
				}
				if (attrs.hasAttribute("clip-path")) {
					QString id;
					if (tryParseUrlIdRef(attrs.value("clip-path").toString(), id) && clipPaths.contains(id)) {
						clipStack.push_back(clipPaths.value(id));
					} else {
						clipStack.push_back(QPainterPath());
					}
				} else {
					// Preserve stack depth symmetry.
					clipStack.push_back(clipStack.isEmpty() ? QPainterPath() : clipStack.last());
				}
				if (attrs.hasAttribute("transform")) {
					auto parsed = parseSvgTransform(attrs.value("transform").toString());
					if (!parsed.has_value()) {
						result.reason = "Unsupported transform on <g> in structured edit.";
						return result;
					}
					local = *parsed;
				}
				const QTransform parent = groupTransformStack.isEmpty() ? QTransform() : groupTransformStack.last();
				groupTransformStack.push_back(parent * local);
				continue;
			}

			const auto attrs = xml.attributes();
			if (isHiddenByAttributes(attrs) || isHiddenByCssSelectors(attrs, hiddenClasses, hiddenIds)) {
				skipContainerDepth = currentDepth;
				continue;
			}
			SvgShape shape;
			shape.id = attrs.value("id").toString();
			shape.style = parseStyleAttributes(attrs, classStyles, idStyles);
			if (attrs.hasAttribute(kOutputEnabledAttr)) {
				const QString v = attrs.value(kOutputEnabledAttr).toString().trimmed().toLower();
				if (v == "0" || v == "false" || v == "no" || v == "off") {
					shape.outputEnabled = false;
				}
			}
			if (attrs.hasAttribute(kGroupIdAttr)) {
				bool ok = false;
				const int gid = attrs.value(kGroupIdAttr).toString().trimmed().toInt(&ok);
				if (ok && gid > 0) {
					shape.groupId = gid;
				}
			}
			{
				const QString layerName = attrs.value(kLayerNameAttr).toString();
				std::optional<QColor> layerColor;
				if (attrs.hasAttribute(kLayerColorAttr)) {
					const QColor c = QColor::fromString(attrs.value(kLayerColorAttr).toString().trimmed());
					if (c.isValid()) {
						layerColor = c;
					}
				}
				shape.layerIndex = ensureLayer(doc, layerIndexByName, layerName.isEmpty() ? "Layer 1" : layerName, layerColor);
				if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {
					// Shapes visually inherit their layer color.
					shape.style.stroke = doc.layers[shape.layerIndex].color;
				}
			}
			QTransform local;
			if (attrs.hasAttribute("transform")) {
				auto parsed = parseSvgTransform(attrs.value("transform").toString());
				if (!parsed.has_value()) {
					result.reason = "Unsupported transform in structured edit.";
					return result;
				}
				local = *parsed;
			}
			const QTransform groupTr = groupTransformStack.isEmpty() ? QTransform() : groupTransformStack.last();
			const QTransform combinedTr = groupTr * local;
			const bool translateOnly = isTranslateOnly(combinedTr);
			// Apply clip-path if present on element or inherited from group.
			QPainterPath clip;
			bool hasClip = false;
			if (attrs.hasAttribute("clip-path")) {
				QString id;
				if (tryParseUrlIdRef(attrs.value("clip-path").toString(), id) && clipPaths.contains(id)) {
					clip = clipPaths.value(id);
					hasClip = true;
				}
			} else if (!clipStack.isEmpty() && !clipStack.last().isEmpty()) {
				clip = clipStack.last();
				hasClip = true;
			}
			shape.hasClipPath = hasClip;
			shape.clipPath = clip;
			// LaserApp user clip-path persistence (used by image masking tool).
			if (attrs.hasAttribute(kUserClipEnabledAttr) || attrs.hasAttribute(kUserClipDAttr)) {
				const QString en = attrs.value(kUserClipEnabledAttr).toString().trimmed().toLower();
				const bool want = !(en == "0" || en == "false" || en == "no" || en == "off");
				const QString d = attrs.value(kUserClipDAttr).toString();
				auto parsed = parseSvgPathD(d);
				if (want && parsed.has_value() && !parsed->isEmpty()) {
					shape.hasClipPath = true;
					shape.clipPath = *parsed;
					if (attrs.hasAttribute(kUserClipRuleAttr)) {
						shape.clipPath.setFillRule(parseFillRuleValue(attrs.value(kUserClipRuleAttr).toString()));
					}
				}
			}

			QTransform bakedTransform;
			// Default behavior: translate-only becomes SvgShape.translate; otherwise bake into geometry.
			if (translateOnly) {
				shape.translate = QPointF(combinedTr.dx(), combinedTr.dy());
				shape.transform = QTransform();
				bakedTransform = QTransform();
			} else {
				shape.translate = QPointF(0, 0);
				shape.transform = QTransform();
				bakedTransform = combinedTr;
			}

			if (name == "rect") {
				shape.type = SvgShapeType::Rect;
				const auto x = parseNumber(attrs.value("x"));
				const auto y = parseNumber(attrs.value("y"));
				const auto w = parseNumber(attrs.value("width"));
				const auto h = parseNumber(attrs.value("height"));
				// SVG spec: x and y default to 0; only width and height are required
				if (!w || !h) {
					result.reason = "Invalid <rect> attributes (missing width/height).";
					return result;
				}
				shape.rect = QRectF(x.value_or(0.0), y.value_or(0.0), *w, *h);
			// Detect pattern fills (e.g., fill="url(#p1)") and substitute with an Image shape (best-effort)
			QString fillAttr;
			if (attrs.hasAttribute("fill")) fillAttr = attrs.value("fill").toString().trimmed();
			if (!fillAttr.isEmpty() && fillAttr.startsWith("url(", Qt::CaseInsensitive)) {
				int s = fillAttr.indexOf('(');
				int e = fillAttr.lastIndexOf(')');
				if (s >= 0 && e > s) {
					QString pid = fillAttr.mid(s+1, e-(s+1)).trimmed();
					if (pid.startsWith('#')) pid.remove(0,1);
					const QString phref = findPatternImageHref(svgUtf8, pid);
					if (!phref.isEmpty()) {
						shape.type = SvgShapeType::Image;
						shape.href = phref;
						// Normalize similar to <image> handling: preserve affine when present.
						if (!bakedTransform.isIdentity()) {
							QPointF trans(bakedTransform.dx(), bakedTransform.dy());
							QTransform affine = bakedTransform;
							affine.setMatrix(affine.m11(), affine.m12(), affine.m13(), affine.m21(), affine.m22(), affine.m23(), 0.0, 0.0, affine.m33());
							shape.rect = QRectF(0.0, 0.0, *w, *h);
							shape.transform = affine;
							shape.translate += trans;
#ifdef QT_DEBUG
							qDebug() << "Rect with pattern fill converted to Image href" << phref << "affine" << affine << "trans" << trans;
#endif
						} else {
							QPointF off = shape.rect.topLeft();
							shape.rect.translate(-off);
							shape.translate += off;
						}
						doc.shapes.push_back(shape);
						continue;
					}
				}
			}
				if (!bakedTransform.isIdentity()) {
					const QPainterPath p = shapeToLocalPathForTransform(shape);
					shape.type = SvgShapeType::Path;
					shape.path = bakedTransform.map(p);
					shape.translate = QPointF(0, 0);
				} else {
					// Normalize rect to local coordinates and fold position into translate
					QPointF off = shape.rect.topLeft();
					shape.rect.translate(-off);
					shape.translate += off;
				}
				doc.shapes.push_back(shape);
			} else if (name == "circle") {
				shape.type = SvgShapeType::Circle;
				const auto cx = parseNumber(attrs.value("cx"));
				const auto cy = parseNumber(attrs.value("cy"));
				const auto r = parseNumber(attrs.value("r"));
				if (!cx || !cy || !r) {
					result.reason = "Invalid <circle> attributes.";
					return result;
				}
				shape.p1 = QPointF(*cx, *cy);
				shape.rect = QRectF(0, 0, *r, 0);
				if (!bakedTransform.isIdentity()) {
					const QPainterPath p = shapeToLocalPathForTransform(shape);
					shape.type = SvgShapeType::Path;
					shape.path = bakedTransform.map(p);
					shape.translate = QPointF(0, 0);
				} else {
					// Move center into translate and make p1 local
					QPointF off = shape.p1;
					shape.p1 = QPointF(0, 0);
					shape.translate += off;
				}
				doc.shapes.push_back(shape);
			} else if (name == "ellipse") {
				shape.type = SvgShapeType::Ellipse;
				const auto cx = parseNumber(attrs.value("cx"));
				const auto cy = parseNumber(attrs.value("cy"));
				const auto rx = parseNumber(attrs.value("rx"));
				const auto ry = parseNumber(attrs.value("ry"));
				if (!cx || !cy || !rx || !ry) {
					result.reason = "Invalid <ellipse> attributes.";
					return result;
				}
				shape.p1 = QPointF(*cx, *cy);
				shape.rect = QRectF(0, 0, *rx, *ry);
				if (!bakedTransform.isIdentity()) {
					const QPainterPath p = shapeToLocalPathForTransform(shape);
					shape.type = SvgShapeType::Path;
					shape.path = bakedTransform.map(p);
					shape.translate = QPointF(0, 0);
				} else {
					// Move center into translate and make p1 local
					QPointF off = shape.p1;
					shape.p1 = QPointF(0, 0);
					shape.translate += off;
				}
				doc.shapes.push_back(shape);
			} else if (name == "line") {
				shape.type = SvgShapeType::Line;
				const auto x1 = parseNumber(attrs.value("x1"));
				const auto y1 = parseNumber(attrs.value("y1"));
				const auto x2 = parseNumber(attrs.value("x2"));
				const auto y2 = parseNumber(attrs.value("y2"));
				if (!x1 || !y1 || !x2 || !y2) {
					result.reason = "Invalid <line> attributes.";
					return result;
				}
				shape.p1 = QPointF(*x1, *y1);
				shape.p2 = QPointF(*x2, *y2);
				if (!bakedTransform.isIdentity()) {
					const QPainterPath p = shapeToLocalPathForTransform(shape);
					shape.type = SvgShapeType::Path;
					shape.path = bakedTransform.map(p);
					shape.translate = QPointF(0, 0);
				} else {
					// Normalize line to local coordinates and fold position into translate
					QRectF br = QRectF(shape.p1, shape.p2).normalized();
					QPointF off = br.topLeft();
					shape.p1 -= off;
					shape.p2 -= off;
					shape.translate += off;
				}
				doc.shapes.push_back(shape);
			} else if (name == "polyline" || name == "polygon") {
				shape.type = (name == "polygon") ? SvgShapeType::Polygon : SvgShapeType::Polyline;
				const QString pts = attrs.value("points").toString();
				QString tmp = pts;
				tmp.replace(',', ' ');
				static const QRegularExpression reWhitespace3(QStringLiteral("\\s+"));
				const QStringList nums = tmp.split(reWhitespace3, Qt::SkipEmptyParts);
				if (nums.size() < 4 || (nums.size() % 2) != 0) {
					result.reason = "Invalid points attribute.";
					return result;
				}
				for (int i = 0; i < nums.size(); i += 2) {
					bool ok1 = false;
					bool ok2 = false;
					const double x = nums[i].toDouble(&ok1);
					const double y = nums[i + 1].toDouble(&ok2);
					if (!ok1 || !ok2) {
						result.reason = "Invalid points number.";
						return result;
					}
					shape.points.push_back(QPointF(x, y));
				}
				if (!bakedTransform.isIdentity()) {
					const QPainterPath p = shapeToLocalPathForTransform(shape);
					shape.type = SvgShapeType::Path;
					shape.path = bakedTransform.map(p);
					shape.translate = QPointF(0, 0);
				} else {
					// Normalize polygon/polyline to local coordinates and fold position into translate
					if (!shape.points.isEmpty()) {
						QRectF br;
						for (const auto &pt : shape.points) br = br.isNull() ? QRectF(pt, pt) : br.united(QRectF(pt, pt));
						QPointF off = br.topLeft();
						for (auto &pt : shape.points) pt -= off;
						shape.translate += off;
					}
				}
				doc.shapes.push_back(shape);
			} else if (name == "path") {
				shape.type = SvgShapeType::Path;
				const QString d = attrs.value("d").toString();
				if (d.trimmed().isEmpty()) {
					result.reason = "Invalid <path> d attribute.";
					return result;
				}
				auto parsed = parseSvgPathD(d);
				if (!parsed.has_value()) {
					result.reason = "Unsupported or invalid <path> data. Structured edit supports M/L/H/V/Z/C/S/Q/T/A.";
					return result;
				}
				shape.path = *parsed;
				// Apply SVG fill-rule to avoid filling holes incorrectly.
				shape.path.setFillRule(shape.style.fillRule);
				if (!bakedTransform.isIdentity()) {
					shape.path = bakedTransform.map(shape.path);
					shape.translate = QPointF(0, 0);
				}
				doc.shapes.push_back(shape);
			} else if (name == "image") {
				shape.type = SvgShapeType::Image;
				const auto x = parseNumber(attrs.value("x"));
				const auto y = parseNumber(attrs.value("y"));
				const auto w = parseNumber(attrs.value("width"));
				const auto h = parseNumber(attrs.value("height"));
				shape.rect = QRectF(x.value_or(0.0), y.value_or(0.0), w.value_or(0.0), h.value_or(0.0));
				shape.href = parseHref(attrs);

				// Infer missing width/height from the image's intrinsic dimensions.
				// SVG spec: a missing dimension is derived from the image's aspect ratio.
				// For data:image/png URIs, read dimensions directly from the PNG IHDR
				// header (first 24 bytes) to avoid decoding the entire base64 payload.
				if (shape.rect.width() <= 0 || shape.rect.height() <= 0) {
					double intrW = 0, intrH = 0;
					if (shape.href.startsWith(QLatin1String("data:image/png"))) {
						const int commaIdx = shape.href.indexOf(QLatin1Char(','));
						if (commaIdx > 0 && commaIdx + 32 < shape.href.size()) {
							const QByteArray hdr = QByteArray::fromBase64(
								shape.href.mid(commaIdx + 1, 48).toLatin1());
							if (hdr.size() >= 24) {
								const auto d = reinterpret_cast<const quint8 *>(hdr.constData());
								if (d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G') {
									intrW = double((d[16] << 24) | (d[17] << 16) | (d[18] << 8) | d[19]);
									intrH = double((d[20] << 24) | (d[21] << 16) | (d[22] << 8) | d[23]);
								}
							}
						}
					}
					if (intrW > 0 && intrH > 0) {
						if (shape.rect.width() <= 0 && shape.rect.height() <= 0) {
							shape.rect.setWidth(intrW);
							shape.rect.setHeight(intrH);
						} else if (shape.rect.height() <= 0) {
							shape.rect.setHeight(shape.rect.width() * intrH / intrW);
						} else {
							shape.rect.setWidth(shape.rect.height() * intrW / intrH);
						}
					}
				}
			// Normalize image rectangle so structured editing and item placement are consistent.
			// For images, preserve affine transforms instead of baking to axis-aligned geometry
			// so that rotations/scales are preserved visually and applied to the ImageItem.
			if (!bakedTransform.isIdentity()) {
				// Decompose baked transform into translation + affine (remove the translational part
				// from the affine so that `shape.transform` represents rotation/scale and
				// `shape.translate` carries the translation).
				QPointF trans(bakedTransform.dx(), bakedTransform.dy());
				QTransform affine = bakedTransform;
				affine.setMatrix(affine.m11(), affine.m12(), affine.m13(), affine.m21(), affine.m22(), affine.m23(), 0.0, 0.0, affine.m33());
				// Store local rectangle at origin and set transform/translate accordingly.
				shape.rect = QRectF(0.0, 0.0, shape.rect.width(), shape.rect.height());
				shape.transform = affine;
				shape.translate += trans;
			} else {
				// Fold top-left into translate for translate-only cases (consistent with other primitives)
				QPointF off = shape.rect.topLeft();
				shape.rect.translate(-off);
				shape.translate += off;
			}
				if (attrs.hasAttribute(kHueBandAttr)) {
					const QString v = attrs.value(kHueBandAttr).toString().trimmed().toLower();
					shape.hueBandEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
				}
				if (shape.hueBandEnabled) {
					{
						bool ok = false;
						const int d = attrs.value(kHueStartAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.hueStartDeg = d;
					}
					{
						bool ok = false;
						const int d = attrs.value(kHueEndAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.hueEndDeg = d;
					}
					{
						bool ok = false;
						const int d = attrs.value(kHueOverlapAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.hueOverlapDeg = d;
					}
					{
						bool ok = false;
						const int a = attrs.value(kHueNeutralAlphaAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.hueNeutralAlpha = a;
					}
					shape.hueStartDeg = std::clamp(shape.hueStartDeg, 0, 359);
					shape.hueEndDeg = std::clamp(shape.hueEndDeg, 0, 359);
					shape.hueOverlapDeg = std::clamp(shape.hueOverlapDeg, 0, 180);
					shape.hueNeutralAlpha = std::clamp(shape.hueNeutralAlpha, 0, 255);
				}

				// Optional per-image raster engraving overrides.
				if (attrs.hasAttribute(kRasterOverrideAttr)) {
					const QString v = attrs.value(kRasterOverrideAttr).toString().trimmed().toLower();
					if (!(v == "0" || v == "false" || v == "no" || v == "off")) {
						shape.rasterOverridesEnabled = true;
					}
				}

				// Optional per-image crop (normalized 0..1 rect in source image space).
				if (attrs.hasAttribute(kCropAttr)) {
					const QVector<double> ns = parseNumberList(attrs.value(kCropAttr));
					if (ns.size() >= 4) {
						double x = std::clamp(ns[0], 0.0, 1.0);
						double y = std::clamp(ns[1], 0.0, 1.0);
						double w = std::clamp(ns[2], 0.0, 1.0);
						double h = std::clamp(ns[3], 0.0, 1.0);
						// Clamp to stay within [0,1] bounds.
						w = std::clamp(w, 0.0, 1.0 - x);
						h = std::clamp(h, 0.0, 1.0 - y);
						if (w > 1e-9 && h > 1e-9) {
							shape.cropEnabled = true;
							shape.cropRect01 = QRectF(x, y, w, h);
							shape.cropPreset = 99;
						}
					}
				}
				if (attrs.hasAttribute(kCropPresetAttr)) {
					bool ok = false;
					const int p = attrs.value(kCropPresetAttr).toString().trimmed().toInt(&ok);
					if (ok) {
						shape.cropPreset = p;
						if (shape.cropPreset == 0) {
							shape.cropEnabled = false;
							shape.cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);
						}
					}
				}
				if (shape.rasterOverridesEnabled) {
					{
						bool ok = false;
						const int m = attrs.value(kRasterModeAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterModeOverride = m;
					}
					{
						bool ok = false;
						const int dpi = attrs.value(kRasterDpiAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterDpiOverride = dpi;
					}
					{
						bool ok = false;
						const int lv = attrs.value(kRasterLevelsAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterPowerLevelsOverride = lv;
					}
					if (attrs.hasAttribute(kRasterInvertAttr)) {
						const QString v = attrs.value(kRasterInvertAttr).toString().trimmed().toLower();
						shape.rasterInvertOverride = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					if (attrs.hasAttribute(kRasterThresholdEnabledAttr)) {
						const QString v = attrs.value(kRasterThresholdEnabledAttr).toString().trimmed().toLower();
						shape.rasterThresholdEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					if (attrs.hasAttribute(kRasterThresholdAutoAttr)) {
						const QString v = attrs.value(kRasterThresholdAutoAttr).toString().trimmed().toLower();
						shape.rasterThresholdAuto = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					if (attrs.hasAttribute(kRasterThresholdValueAttr)) {
						bool ok = false;
						const int t = attrs.value(kRasterThresholdValueAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterThresholdValue = std::clamp(t, 0, 255);
					}
					if (attrs.hasAttribute(kRasterToneEnabledAttr)) {
						const QString v = attrs.value(kRasterToneEnabledAttr).toString().trimmed().toLower();
						shape.rasterToneEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					if (attrs.hasAttribute(kRasterToneBlackAttr)) {
						bool ok = false;
						const int b = attrs.value(kRasterToneBlackAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterToneBlack = std::clamp(b, 0, 255);
					}
					if (attrs.hasAttribute(kRasterToneWhiteAttr)) {
						bool ok = false;
						const int w = attrs.value(kRasterToneWhiteAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterToneWhite = std::clamp(w, 0, 255);
					}
					if (attrs.hasAttribute(kRasterToneGammaAttr)) {
						bool ok = false;
						const int g = attrs.value(kRasterToneGammaAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterToneGamma100 = std::clamp(g, 10, 500);
					}
					if (attrs.hasAttribute(kRasterAutoLevelAttr)) {
						const QString v = attrs.value(kRasterAutoLevelAttr).toString().trimmed().toLower();
						shape.rasterAutoLevelOverride = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					{
						bool ok = false;
						const int c = attrs.value(kRasterContrastAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterContrastOverride = c;
					}
					{
						bool ok = false;
						const int d = attrs.value(kRasterDespeckleAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterDespeckleOverride = d;
					}
					{
						bool ok = false;
						const int mp = attrs.value(kRasterMinPowerAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterMinPowerSOverride = mp;
					}
					if (attrs.hasAttribute(kRasterBidirAttr)) {
						const QString v = attrs.value(kRasterBidirAttr).toString().trimmed().toLower();
						shape.rasterBidirectionalOverride = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					{
						bool ok = false;
						const int steps = attrs.value(kRasterHeightStepsAttr).toString().trimmed().toInt(&ok);
						if (ok) shape.rasterHeightMapStepsOverride = std::clamp(steps, 2, 64);
					}
					{
						bool ok = false;
						const double depth = attrs.value(kRasterHeightDepthAttr).toString().trimmed().toDouble(&ok);
						if (ok) shape.rasterHeightMapDepthMmOverride = std::max(0.0, depth);
					}
					if (attrs.hasAttribute(kRasterHeightUseZAttr)) {
						const QString v = attrs.value(kRasterHeightUseZAttr).toString().trimmed().toLower();
						shape.rasterHeightMapUseZOverride = !(v == "0" || v == "false" || v == "no" || v == "off");
					}
					{
						bool ok = false;
						const double zsafe = attrs.value(kRasterHeightZSafeAttr).toString().trimmed().toDouble(&ok);
						if (ok) shape.rasterHeightMapZSafeMmOverride = std::max(0.0, zsafe);
					}
					{
						bool ok = false;
						const int strat = attrs.value(kRasterScanStrategyAttr).toString().trimmed().toInt(&ok);
						if (ok && strat >= 0 && strat <= 2) shape.rasterScanStrategyOverride = strat;
					}
					{
						bool ok = false;
						const double gap = attrs.value(kRasterSkipBlankGapAttr).toString().trimmed().toDouble(&ok);
						if (ok) shape.rasterSkipBlankGapMmOverride = std::max(0.0, gap);
					}
				}

				// For images, preserve full affine transform by splitting translation into translate and keeping the rest.
				shape.translate = QPointF(combinedTr.dx(), combinedTr.dy());
				shape.transform = combinedTr;
				shape.transform.setMatrix(
					shape.transform.m11(),
					shape.transform.m12(),
					shape.transform.m13(),
					shape.transform.m21(),
					shape.transform.m22(),
					shape.transform.m23(),
					0.0,
					0.0,
					shape.transform.m33());
				// If there's no affine (only plain translation), normalize rect so
				// the rect origin is local and the absolute position is in translate.
				if (shape.transform.isIdentity()) {
					QPointF off = shape.rect.topLeft();
					shape.rect.translate(-off);
					shape.translate += off;
				}
				doc.shapes.push_back(shape);
			} else if (name == "text") {
				shape.type = SvgShapeType::Text;
				const auto x = parseNumber(attrs.value("x"));
				const auto y = parseNumber(attrs.value("y"));
				shape.p1 = QPointF(x.value_or(0.0), y.value_or(0.0));
				if (attrs.hasAttribute(kVarTextEnabledAttr)) {
					const QString v = attrs.value(kVarTextEnabledAttr).toString().trimmed().toLower();
					shape.varTextEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
				}
				if (attrs.hasAttribute(kVarTextTemplateAttr)) {
					shape.varTextTemplate = attrs.value(kVarTextTemplateAttr).toString();
				}
				if (attrs.hasAttribute(kVarTextSerialEnabledAttr)) {
					const QString v = attrs.value(kVarTextSerialEnabledAttr).toString().trimmed().toLower();
					shape.varTextSerialEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
				}
				if (attrs.hasAttribute(kVarTextSerialStartAttr)) {
					bool ok = false;
					const int s = attrs.value(kVarTextSerialStartAttr).toString().trimmed().toInt(&ok);
					if (ok) shape.varTextSerialStart = std::max(0, s);
				}
				if (attrs.hasAttribute(kVarTextSerialStepAttr)) {
					bool ok = false;
					const int st = attrs.value(kVarTextSerialStepAttr).toString().trimmed().toInt(&ok);
					if (ok) shape.varTextSerialStep = std::max(1, st);
				}
				if (attrs.hasAttribute(kVarTextSerialDigitsAttr)) {
					bool ok = false;
					const int d = attrs.value(kVarTextSerialDigitsAttr).toString().trimmed().toInt(&ok);
					if (ok) shape.varTextSerialDigits = std::clamp(d, 1, 12);
				}
				if (attrs.hasAttribute(kTextArcRadiusAttr)) {
					bool ok = false;
					const double r = attrs.value(kTextArcRadiusAttr).toString().trimmed().toDouble(&ok);
					if (ok) {
						shape.textArcRadius = r;
					}
				}
				if (attrs.hasAttribute(kTextArcCxAttr) && attrs.hasAttribute(kTextArcCyAttr)) {
					bool okx = false;
					bool oky = false;
					const double cx = attrs.value(kTextArcCxAttr).toString().trimmed().toDouble(&okx);
					const double cy = attrs.value(kTextArcCyAttr).toString().trimmed().toDouble(&oky);
					if (okx && oky) {
						shape.hasTextArcCenter = true;
						shape.textArcCenter = QPointF(cx, cy);
					}
				}
				if (attrs.hasAttribute("font-size")) {
					bool ok = false;
					const double fs = attrs.value("font-size").toString().trimmed().toDouble(&ok);
					if (ok && fs > 0.0) {
						shape.fontSize = fs;
					}
				}
				if (attrs.hasAttribute("font-family")) {
					shape.fontFamily = attrs.value("font-family").toString().trimmed();
				}
				if (attrs.hasAttribute("font-weight")) {
					const QString w = attrs.value("font-weight").toString().trimmed().toLower();
					bool ok = false;
					const int wi = w.toInt(&ok);
					shape.fontBold = (w == "bold" || w == "bolder" || (ok && wi >= 600));
				}
				if (attrs.hasAttribute("font-style")) {
					const QString st = attrs.value("font-style").toString().trimmed().toLower();
					shape.fontItalic = (st == "italic" || st == "oblique");
				}
				if (attrs.hasAttribute("text-anchor")) {
					const QString ta = attrs.value("text-anchor").toString().trimmed().toLower();
					if (ta == "middle") {
						shape.textAlign = TextAlign::Center;
					} else if (ta == "end" || ta == "right") {
						shape.textAlign = TextAlign::Right;
					} else {
						shape.textAlign = TextAlign::Left;
					}
				}
				if (attrs.hasAttribute("letter-spacing")) {
					bool ok = false;
					const double ls = attrs.value("letter-spacing").toString().trimmed().toDouble(&ok);
					if (ok) shape.letterSpacing = ls;
				}
				if (attrs.hasAttribute("line-height")) {
					bool ok = false;
					const double lh = attrs.value("line-height").toString().trimmed().toDouble(&ok);
					if (ok) shape.lineHeight = lh;
				}
				if (attrs.hasAttribute(kTextVerticalAttr)) {
					const QString v = attrs.value(kTextVerticalAttr).toString().trimmed().toLower();
					shape.textVertical = !(v == "0" || v == "false" || v == "no" || v == "off");
				}
				if (attrs.hasAttribute(kTextWeldAttr)) {
					const QString v = attrs.value(kTextWeldAttr).toString().trimmed().toLower();
					shape.textWeldEnabled = !(v == "0" || v == "false" || v == "no" || v == "off");
				}

				// Preserve full affine transform by splitting translation into translate and keeping the rest.
				shape.translate = QPointF(combinedTr.dx(), combinedTr.dy());
				shape.transform = combinedTr;
				shape.transform.setMatrix(
					shape.transform.m11(),
					shape.transform.m12(),
					shape.transform.m13(),
					shape.transform.m21(),
					shape.transform.m22(),
					shape.transform.m23(),
					0.0,
					0.0,
					shape.transform.m33());

				pendingTextShape = shape;
				pendingTextDepth = currentDepth;
				pendingText.clear();
				continue;
			} else if (name == "title" || name == "desc") {
				// ignore
			} else {
				result.reason = QString("Unsupported SVG element for structured edit: <%1>").arg(name);
				return result;
			}
		} else if (token == QXmlStreamReader::EndElement) {
			depth = qMax(0, depth - 1);
			const QString name = xml.name().toString();
			if (pendingTextDepth >= 0 && name == "text" && depth == pendingTextDepth) {
				SvgShape s = pendingTextShape;
				const QString inner = pendingText.trimmed();
				if (s.varTextEnabled) {
					if (s.varTextTemplate.trimmed().isEmpty()) {
						s.varTextTemplate = inner;
					}
					s.text = s.varTextTemplate;
				} else {
					s.text = inner;
					// Backward/forward compatibility: if the template attr exists but varText is off, keep it.
					if (s.varTextTemplate.trimmed().isEmpty()) {
						s.varTextTemplate.clear();
					}
				}
				if (!s.text.isEmpty()) {
					doc.shapes.push_back(std::move(s));
				}
				pendingTextDepth = -1;
				pendingText.clear();
				pendingTextShape = SvgShape();
			}
			if (styleTextDepth >= 0 && name == "style" && depth == styleTextDepth) {
				parseHiddenFromCss(styleText, hiddenClasses, hiddenIds);
				parseCssStyles(styleText, classStyles, idStyles);
				styleTextDepth = -1;
				styleText.clear();
			}
			if (clipDefDepth >= 0 && name == "clipPath" && depth == clipDefDepth) {
				if (!clipDefId.isEmpty() && !clipDefPath.isEmpty()) {
					// Do NOT call clipDefPath.simplified() — simplified() uses Qt's internal
					// boolean clipper which crashes on Windows Qt 6 with bezier curve inputs
					// (circles, ellipses from <circle>/<ellipse> inside <clipPath>).
					// Store the path as-is; QPainter::setClipPath handles overlapping subpaths.
					clipPaths.insert(clipDefId, clipDefPath);
				}
				clipDefDepth = -1;
				clipDefId.clear();
				clipDefPath = QPainterPath();
				clipTransformStack.clear();
				clipTransformStack.push_back(QTransform());
			}
			if (skipContainerDepth >= 0 && depth == skipContainerDepth) {
				skipContainerDepth = -1;
				continue;
			}
			if (inSvg && name == "g") {
				if (!groupTransformStack.isEmpty()) {
					groupTransformStack.pop_back();
				}
				if (groupTransformStack.isEmpty()) {
					groupTransformStack.push_back(QTransform());
				}
				if (!clipStack.isEmpty()) {
					clipStack.pop_back();
				}
			}
		} else if (token == QXmlStreamReader::Characters) {
			if (styleTextDepth >= 0) {
				styleText += xml.text().toString();
			} else if (pendingTextDepth >= 0) {
				// Best-effort: collect all character data inside <text>, ignoring nested elements.
				if (!xml.isWhitespace()) {
					pendingText += xml.text().toString();
				}
			}
		}
	}

	if (!inSvg) {
		result.reason = "No <svg> root element.";
		return result;
	}

	// Convert SVG user units to scene millimeters.
	// Many editors (Canva, etc.) emit coordinates in px while the app
	// treats scene units as mm. Compute a user-unit -> mm scale factor
	// from the root `width` (with unit) and/or `viewBox` when available.
	auto parseLengthWithUnits = [&](const QString &s) -> std::optional<std::pair<double,double>> {
		QString t = s.trimmed();
		if (t.isEmpty()) return std::nullopt;
		// Match number + optional unit suffix (e.g. "800px", "210mm").
		static const QRegularExpression re("^\\s*([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)([a-zA-Z%]*)\\s*$");
		auto m = re.match(t);
		if (!m.hasMatch()) return std::nullopt;
		bool ok = false;
		const double val = m.captured(1).toDouble(&ok);
		if (!ok) return std::nullopt;
		QString unit = m.captured(2).toLower();
		// Unitless dimensions in AxisGlam-authored SVG should be treated as mm.
		// For third-party SVGs keep SVG/CSS default (px).
		if (unit.isEmpty()) unit = hasLaserappMetadata ? "mm" : "px";
		double mm = 0.0;
		if (unit == "mm") mm = val;
		else if (unit == "cm") mm = val * 10.0;
		else if (unit == "in") mm = val * 25.4;
		else if (unit == "pt") mm = val * 25.4 / 72.0; // 1pt = 1/72in
		else if (unit == "pc") mm = val * 25.4 / 6.0;  // 1pc = 12pt = 1/6in
		else if (unit == "px") mm = val * 25.4 / 96.0; // CSS px = 1/96in
		else {
			// Unknown unit: bail out
			return std::nullopt;
		}
		return std::make_pair(val, mm);
	};

	double userUnitToMm = 25.4 / 96.0; // default: 1 user unit = 1px -> mm
	// Try root width/height + viewBox heuristics.
	std::optional<std::pair<double,double>> widthParsed;
	if (!doc.width.isEmpty()) widthParsed = parseLengthWithUnits(doc.width);
	std::optional<std::pair<double,double>> heightParsed;
	if (!doc.height.isEmpty()) heightParsed = parseLengthWithUnits(doc.height);
	const QVector<double> vbnums = parseNumberList(QStringView(doc.viewBox));
	const bool vbValid = (vbnums.size() >= 4 && vbnums[2] > 0.0 && vbnums[3] > 0.0);
	if (widthParsed.has_value() && vbValid) {
		// physical width (mm) maps to viewBox width (user units)
		userUnitToMm = widthParsed->second / vbnums[2];
	} else if (heightParsed.has_value() && vbValid) {
		userUnitToMm = heightParsed->second / vbnums[3];
	} else if (widthParsed.has_value()) {
		// No viewBox: treat numeric value as count of user-units in the given unit
		// so mm per user unit = mm / numeric
		userUnitToMm = widthParsed->second / widthParsed->first;
	} else if (heightParsed.has_value()) {
		userUnitToMm = heightParsed->second / heightParsed->first;
	}

	if (userUnitToMm <= 0.0) userUnitToMm = 25.4 / 96.0;

	if (!qFuzzyCompare(userUnitToMm, 25.4 / 96.0)) {
#ifdef QT_DEBUG
		qDebug() << "SVG unit conversion: userUnitToMm=" << userUnitToMm << "(mm per user-unit)";
#endif
	}

	// Apply conversion to all parsed geometry so structured coordinates are in mm.
	if (!qFuzzyIsNull(userUnitToMm - 1.0)) {
		const QTransform scaleT = QTransform::fromScale(userUnitToMm, userUnitToMm);
		for (auto &s : doc.shapes) {
			// scale translate
			s.translate *= userUnitToMm;
			// scale rect
			s.rect = QRectF(s.rect.left() * userUnitToMm, s.rect.top() * userUnitToMm,
							s.rect.width() * userUnitToMm, s.rect.height() * userUnitToMm);
			// points
			s.p1 *= userUnitToMm;
			s.p2 *= userUnitToMm;
			for (auto &pt : s.points) pt *= userUnitToMm;
			// path
			if (!s.path.isEmpty()) s.path = scaleT.map(s.path);
			// clip path
			if (!s.clipPath.isEmpty()) s.clipPath = scaleT.map(s.clipPath);
			// transform: scale translation components (preserve m11..m22)
			QTransform tr = s.transform;
			tr.setMatrix(tr.m11(), tr.m12(), tr.m13() * userUnitToMm,
						 tr.m21(), tr.m22(), tr.m23() * userUnitToMm,
						 tr.m31(), tr.m32(), tr.m33());
			s.transform = tr;
			// text-related sizes
			s.fontSize *= userUnitToMm;
			if (!qFuzzyIsNull(s.textArcRadius)) s.textArcRadius *= userUnitToMm;
			if (s.hasTextArcCenter) s.textArcCenter *= userUnitToMm;
		}
	}

	// Import default: images are raster engravings, so any layer that contains an <image>
	// should default to Engrave (unless a caller later overrides it).
	if (!doc.layers.isEmpty() && !doc.shapes.isEmpty()) {
		QVector<bool> hasImage;
		hasImage.resize(doc.layers.size());
		for (const auto &s : doc.shapes) {
			if (s.type != SvgShapeType::Image) {
				continue;
			}
			const int li = s.layerIndex;
			if (li >= 0 && li < hasImage.size()) {
				hasImage[li] = true;
			}
		}
		for (int li = 0; li < doc.layers.size(); ++li) {
			if (hasImage[li] && doc.layers[li].opType == LayerOperationType::Cut) {
				doc.layers[li].opType = LayerOperationType::Engrave;
				doc.layers[li].engraveMode = EngraveMode::Fill;
			}
		}
	}

	// Heuristic cleanup: Detect large, dark filled rectangles that are likely
	// background boxes exported by some tools (e.g., Canva). When found,
	// disable their output so they don't appear as solid blocks behind vector art.
	if (allowHeuristics && !doc.shapes.isEmpty()) {
		QRectF totalBounds;
		bool anyBounds = false;
		for (const auto &s : doc.shapes) {
			const QPainterPath p = shapeToLocalPathForTransform(s);
			const QTransform translateM = QTransform::fromTranslate(s.translate.x(), s.translate.y());
			const QTransform combined = translateM * s.transform;
			const QRectF b = combined.map(p).boundingRect();
			if (b.isValid() && !b.isEmpty()) {
				totalBounds = anyBounds ? (totalBounds | b) : b;
				anyBounds = true;
			}
		}
		if (anyBounds && totalBounds.isValid() && !totalBounds.isEmpty()) {
			const double totalArea = std::max(1.0, totalBounds.width() * totalBounds.height());
			for (int i = 0; i < doc.shapes.size(); ++i) {
				auto &s = doc.shapes[i];
				// Consider any filled shape (not just rects) as candidates for background suppression.
				if (s.style.fillNone) continue;
				const QColor fill = s.style.fill;
				if (!fill.isValid()) continue;
				const int brightness = (fill.red() + fill.green() + fill.blue()) / 3;
				// Target dark-ish fills (near-black) that cover a non-trivial portion
				// of the page and overlap other shapes.
				if (brightness > 60) continue; // slightly relaxed threshold
				const QPainterPath p = shapeToLocalPathForTransform(s);
				const QTransform translateM = QTransform::fromTranslate(s.translate.x(), s.translate.y());
				const QTransform combined = translateM * s.transform;
				const QRectF b = combined.map(p).boundingRect();
				if (!b.isValid() || b.isEmpty()) continue;
				double area = b.width() * b.height();
				if (area < 0.01 * totalArea) continue; // require at least 1% of page
				int overlapCount = 0;
				for (int j = 0; j < doc.shapes.size(); ++j) {
					if (i == j) continue;
					const auto &t = doc.shapes[j];
					const QPainterPath pt = shapeToLocalPathForTransform(t);
					const QRectF tb = (QTransform::fromTranslate(t.translate.x(), t.translate.y()) * t.transform).map(pt).boundingRect();
					if (!tb.isValid() || tb.isEmpty()) continue;
					if (b.intersects(tb)) ++overlapCount;
				}
				// If this big dark filled shape overlaps other shapes, assume it's a background block.
				if (overlapCount >= 2) {
					s.style.fillNone = true;
					s.style.stroke = Qt::transparent;
					s.outputEnabled = false;
					result.suppressedRects.push_back(b);
					result.suppressedMessages.push_back(QString("suppressed background fill: brightness=%1 overlaps=%2").arg(brightness).arg(overlapCount));
#ifdef QT_DEBUG
					qDebug() << "SVG import: suppressed probable background fill (type" << int(s.type) << ") at" << b << "overlaps" << overlapCount << "shapes; brightness" << brightness;
#endif
				}
			}
		}
	} else {
		// Heuristics disabled: leave doc unchanged and clear debug lists
		result.suppressedRects.clear();
		result.suppressedMessages.clear();
	}

	// Convert white layers to black when not in dark mode for better visibility
	if (!isDarkModeActive()) {
		for (auto &layer : doc.layers) {
			if (layer.color == QColor(Qt::white)) {
				layer.color = QColor(Qt::black);
			}
		}
	}

	result.doc = doc;
	return result;
}

QString documentToSvg(const SvgDocument &doc) {
	QString out;
	SvgDocument tmpDoc = doc;
	auto ensureSvgLengthHasUnit = [](const QString &value) -> QString {
		const QString trimmed = value.trimmed();
		if (trimmed.isEmpty()) {
			return trimmed;
		}
		static const QRegularExpression reLength(
			QStringLiteral("^\\s*[-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?\\s*([a-zA-Z%]*)\\s*$"));
		const auto m = reLength.match(trimmed);
		if (!m.hasMatch()) {
			return trimmed;
		}
		const QString unit = m.captured(1).trimmed();
		if (!unit.isEmpty()) {
			return trimmed;
		}
		return trimmed + QStringLiteral("mm");
	};
	auto exportDisplayLayerColor = [](const QColor &layerColor) -> QColor {
		if (!layerColor.isValid()) {
			return QColor(Qt::black);
		}
		if (layerColor == QColor(Qt::white)) {
			return QColor(Qt::black);
		}
		return layerColor;
	};
	if (tmpDoc.layers.isEmpty()) {
		SvgLayer layer;
		layer.name = "Layer 1";
		layer.color = isDarkModeActive() ? QColor(Qt::white) : QColor(Qt::black);
		tmpDoc.layers.push_back(layer);
	}

	out += "<svg xmlns=\"http://www.w3.org/2000/svg\"";
	if (!doc.width.isEmpty()) {
		out += QString(" width=\"%1\"").arg(escapeXml(ensureSvgLengthHasUnit(doc.width)));
	}
	if (!doc.height.isEmpty()) {
		out += QString(" height=\"%1\"").arg(escapeXml(ensureSvgLengthHasUnit(doc.height)));
	}
	if (!doc.viewBox.isEmpty()) {
		out += QString(" viewBox=\"%1\"").arg(escapeXml(doc.viewBox));
	}
	out += QString(" %1=\"%2\"").arg(kLayersAttr, escapeXml(layersToAttributeValue(tmpDoc)));
	out += ">\n";

	for (const auto &shape : tmpDoc.shapes) {
		QString attrs;
		if (!shape.id.isEmpty()) {
			attrs += QString(" id=\"%1\"").arg(escapeXml(shape.id));
		}
		if (shape.groupId > 0) {
			attrs += QString(" %1=\"%2\"").arg(kGroupIdAttr, QString::number(shape.groupId));
		}
		if (!shape.outputEnabled) {
			attrs += QString(" %1=\"0\"").arg(kOutputEnabledAttr);
		}
		if (shape.type == SvgShapeType::Image && shape.rasterOverridesEnabled) {
			attrs += QString(" %1=\"1\"").arg(kRasterOverrideAttr);
			attrs += QString(" %1=\"%2\"").arg(kRasterModeAttr, QString::number(shape.rasterModeOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterDpiAttr, QString::number(shape.rasterDpiOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterLevelsAttr, QString::number(shape.rasterPowerLevelsOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterInvertAttr, shape.rasterInvertOverride ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterThresholdEnabledAttr, shape.rasterThresholdEnabled ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterThresholdAutoAttr, shape.rasterThresholdAuto ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterThresholdValueAttr, QString::number(std::clamp(shape.rasterThresholdValue, 0, 255)));
			attrs += QString(" %1=\"%2\"").arg(kRasterToneEnabledAttr, shape.rasterToneEnabled ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterToneBlackAttr, QString::number(std::clamp(shape.rasterToneBlack, 0, 255)));
			attrs += QString(" %1=\"%2\"").arg(kRasterToneWhiteAttr, QString::number(std::clamp(shape.rasterToneWhite, 0, 255)));
			attrs += QString(" %1=\"%2\"").arg(kRasterToneGammaAttr, QString::number(std::clamp(shape.rasterToneGamma100, 10, 500)));
			attrs += QString(" %1=\"%2\"").arg(kRasterAutoLevelAttr, shape.rasterAutoLevelOverride ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterContrastAttr, QString::number(shape.rasterContrastOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterDespeckleAttr, QString::number(shape.rasterDespeckleOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterMinPowerAttr, QString::number(shape.rasterMinPowerSOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterBidirAttr, shape.rasterBidirectionalOverride ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterHeightStepsAttr, QString::number(std::clamp(shape.rasterHeightMapStepsOverride, 2, 64)));
			attrs += QString(" %1=\"%2\"").arg(kRasterHeightDepthAttr, numberToSvg(std::max(0.0, shape.rasterHeightMapDepthMmOverride)));
			attrs += QString(" %1=\"%2\"").arg(kRasterHeightUseZAttr, shape.rasterHeightMapUseZOverride ? "1" : "0");
			attrs += QString(" %1=\"%2\"").arg(kRasterHeightZSafeAttr, numberToSvg(std::max(0.0, shape.rasterHeightMapZSafeMmOverride)));
			if (shape.rasterScanStrategyOverride >= 0)
				attrs += QString(" %1=\"%2\"").arg(kRasterScanStrategyAttr, QString::number(shape.rasterScanStrategyOverride));
			attrs += QString(" %1=\"%2\"").arg(kRasterSkipBlankGapAttr, numberToSvg(std::max(0.0, shape.rasterSkipBlankGapMmOverride)));
		}
		if (shape.type == SvgShapeType::Image && shape.cropEnabled) {
			const QRectF cr = shape.cropRect01;
			attrs += QString(" %1=\"%2 %3 %4 %5\"")
					 .arg(kCropAttr,
							 numberToSvg(cr.x()),
							 numberToSvg(cr.y()),
							 numberToSvg(cr.width()),
							 numberToSvg(cr.height()));
			attrs += QString(" %1=\"%2\"").arg(kCropPresetAttr, QString::number(shape.cropPreset));
		}
		if (shape.type == SvgShapeType::Image && shape.hasClipPath && !shape.clipPath.isEmpty()) {
			attrs += QString(" %1=\"1\"").arg(kUserClipEnabledAttr);
			attrs += QString(" %1=\"%2\"").arg(kUserClipRuleAttr, (shape.clipPath.fillRule() == Qt::OddEvenFill) ? "evenodd" : "nonzero");
			attrs += QString(" %1=\"%2\"").arg(kUserClipDAttr, escapeXml(painterPathToSvgDMinimal(shape.clipPath)));
		}
		if (shape.type == SvgShapeType::Image && shape.hueBandEnabled) {
			attrs += QString(" %1=\"1\"").arg(kHueBandAttr);
			attrs += QString(" %1=\"%2\"").arg(kHueStartAttr, QString::number(shape.hueStartDeg));
			attrs += QString(" %1=\"%2\"").arg(kHueEndAttr, QString::number(shape.hueEndDeg));
			attrs += QString(" %1=\"%2\"").arg(kHueOverlapAttr, QString::number(shape.hueOverlapDeg));
			attrs += QString(" %1=\"%2\"").arg(kHueNeutralAlphaAttr, QString::number(shape.hueNeutralAlpha));
		}
		const int layerIdx = (shape.layerIndex >= 0 && shape.layerIndex < tmpDoc.layers.size()) ? shape.layerIndex : 0;
		attrs += QString(" %1=\"%2\"").arg(kLayerNameAttr, escapeXml(tmpDoc.layers[layerIdx].name));
		attrs += QString(" %1=\"%2\"").arg(kLayerColorAttr, escapeXml(tmpDoc.layers[layerIdx].color.name(QColor::HexRgb)));
		const QColor displayLayerColor = exportDisplayLayerColor(tmpDoc.layers[layerIdx].color);
		// Styling (not applicable to <image>; text uses fill + no stroke)
		if (shape.type == SvgShapeType::Text) {
			const QString fill = displayLayerColor.name(QColor::HexRgb);
			attrs += QString(" fill=\"%1\" stroke=\"none\"").arg(escapeXml(fill));
			if (shape.varTextEnabled) {
				attrs += QString(" %1=\"1\"").arg(kVarTextEnabledAttr);
				const QString templ = shape.varTextTemplate.trimmed().isEmpty() ? shape.text : shape.varTextTemplate;
				attrs += QString(" %1=\"%2\"").arg(kVarTextTemplateAttr, escapeXml(templ));
				if (shape.varTextSerialEnabled) {
					attrs += QString(" %1=\"1\"").arg(kVarTextSerialEnabledAttr);
					attrs += QString(" %1=\"%2\"").arg(kVarTextSerialStartAttr, QString::number(std::max(0, shape.varTextSerialStart)));
					attrs += QString(" %1=\"%2\"").arg(kVarTextSerialStepAttr, QString::number(std::max(1, shape.varTextSerialStep)));
					attrs += QString(" %1=\"%2\"").arg(kVarTextSerialDigitsAttr, QString::number(std::clamp(shape.varTextSerialDigits, 1, 12)));
				}
			}
		} else if (shape.type != SvgShapeType::Image) {
			attrs += " ";
			SvgStyle style = shape.style;
			style.stroke = displayLayerColor;
			attrs += styleToSvgAttributes(style);
		}
		// Transform: SvgShape semantics are: p' = transform(p) + translate.
		// For Qt's QTransform mapping, this corresponds to the composite matrix:
		// combined = Translate * Transform (right-hand operand applied first).
		// This order is important for non-identity transforms (e.g. scaled images):
		// using Transform * Translate would incorrectly transform the translation.
		const QTransform translateM = QTransform::fromTranslate(shape.translate.x(), shape.translate.y());
		const QTransform combined = translateM * shape.transform;
		if (!combined.isIdentity()) {
			if (isTranslateOnly(combined)) {
				attrs += QString(" transform=\"translate(%1 %2)\"")
						 .arg(numberToSvg(combined.dx()), numberToSvg(combined.dy()));
			} else {
				attrs += QString(" transform=\"%1\"").arg(escapeXml(transformToSvgAttribute(combined)));
			}
		}

		switch (shape.type) {
			case SvgShapeType::Rect:
				out += QString("  <rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\"%5/>\n")
						 .arg(numberToSvg(shape.rect.x()), numberToSvg(shape.rect.y()), numberToSvg(shape.rect.width()), numberToSvg(shape.rect.height()), attrs);
				break;
			case SvgShapeType::Circle:
				out += QString("  <circle cx=\"%1\" cy=\"%2\" r=\"%3\"%4/>\n")
						 .arg(numberToSvg(shape.p1.x()), numberToSvg(shape.p1.y()), numberToSvg(shape.rect.width()), attrs);
				break;
			case SvgShapeType::Ellipse:
				out += QString("  <ellipse cx=\"%1\" cy=\"%2\" rx=\"%3\" ry=\"%4\"%5/>\n")
						 .arg(numberToSvg(shape.p1.x()), numberToSvg(shape.p1.y()), numberToSvg(shape.rect.width()), numberToSvg(shape.rect.height()), attrs);
				break;
			case SvgShapeType::Line:
				out += QString("  <line x1=\"%1\" y1=\"%2\" x2=\"%3\" y2=\"%4\"%5/>\n")
						 .arg(numberToSvg(shape.p1.x()), numberToSvg(shape.p1.y()), numberToSvg(shape.p2.x()), numberToSvg(shape.p2.y()), attrs);
				break;
			case SvgShapeType::Polyline:
			case SvgShapeType::Polygon: {
				QStringList pts;
				pts.reserve(shape.points.size());
				for (const auto &p : shape.points) {
					pts << QString("%1,%2").arg(numberToSvg(p.x()), numberToSvg(p.y()));
				}
				const QString tag = (shape.type == SvgShapeType::Polygon) ? "polygon" : "polyline";
				out += QString("  <%1 points=\"%2\"%3/>\n").arg(tag, escapeXml(pts.join(' ')), attrs);
				break;
			}
			case SvgShapeType::Path: {
				const QString d = painterPathToSvgDMinimal(shape.path);
				if (!d.trimmed().isEmpty()) {
					out += QString("  <path d=\"%1\"%2/>\n").arg(escapeXml(d), attrs);
				}
				break;
			}
			case SvgShapeType::Text: {
				QString tAttrs = attrs;
				const double fs = (shape.fontSize > 0.0) ? shape.fontSize : 24.0;
				tAttrs += QString(" font-size=\"%1\"").arg(numberToSvg(fs));
				if (!shape.fontFamily.trimmed().isEmpty()) {
					tAttrs += QString(" font-family=\"%1\"").arg(escapeXml(shape.fontFamily.trimmed()));
				}
				if (shape.fontBold) {
					tAttrs += QString(" font-weight=\"bold\"");
				}
				if (shape.fontItalic) {
					tAttrs += QString(" font-style=\"italic\"");
				}
				if (shape.textVertical) {
					tAttrs += QString(" %1=\"1\"").arg(kTextVerticalAttr);
				}
				if (shape.textWeldEnabled) {
					tAttrs += QString(" %1=\"1\"").arg(kTextWeldAttr);
				}
				switch (shape.textAlign) {
					case TextAlign::Center:
						tAttrs += QString(" text-anchor=\"middle\"");
						break;
					case TextAlign::Right:
						tAttrs += QString(" text-anchor=\"end\"");
						break;
					default:
						break;
				}
				if (std::abs(shape.letterSpacing) > 1e-9) {
					tAttrs += QString(" letter-spacing=\"%1\"").arg(numberToSvg(shape.letterSpacing));
				}
				if (std::abs(shape.lineHeight) > 1e-9) {
					tAttrs += QString(" line-height=\"%1\"").arg(numberToSvg(shape.lineHeight));
				}
				if (!qFuzzyIsNull(shape.textArcRadius)) {
					tAttrs += QString(" %1=\"%2\"").arg(kTextArcRadiusAttr, numberToSvg(shape.textArcRadius));
				}
				if (shape.hasTextArcCenter) {
					tAttrs += QString(" %1=\"%2\"").arg(kTextArcCxAttr, numberToSvg(shape.textArcCenter.x()));
					tAttrs += QString(" %1=\"%2\"").arg(kTextArcCyAttr, numberToSvg(shape.textArcCenter.y()));
				}
				const QString textContent = (shape.varTextEnabled && !shape.varTextTemplate.trimmed().isEmpty())
					? shape.varTextTemplate
					: shape.text;
				out += QString("  <text x=\"%1\" y=\"%2\"%3>%4</text>\n")
						 .arg(numberToSvg(shape.p1.x()), numberToSvg(shape.p1.y()), tAttrs, escapeXml(textContent));
				break;
			}
			case SvgShapeType::Image: {
				const QString href = shape.href.trimmed();
				QString imgAttrs = attrs;
				if (!href.isEmpty()) {
					imgAttrs += QString(" href=\"%1\"").arg(escapeXml(href));
				}
				out += QString("  <image x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\"%5/>\n")
						 .arg(numberToSvg(shape.rect.x()),
							  numberToSvg(shape.rect.y()),
							  numberToSvg(shape.rect.width()),
							  numberToSvg(shape.rect.height()),
							  imgAttrs);
				break;
			}
		}
	}

	out += "</svg>\n";
	return out;
}

// ---------------------------------------------------------------------------
// buildImageOnlySvg  –  strip non-image top-level elements from an SVG
// ---------------------------------------------------------------------------
QByteArray buildImageOnlySvg(const QByteArray &svgUtf8)
{
	const QString s = QString::fromUtf8(svgUtf8);

	// Locate the boundary between <defs>...</defs> and the graphical content.
	// Everything before (and including) </defs> is always preserved.
	int contentStart = 0;
	{
		int idx = s.indexOf(QLatin1String("</defs>"));
		if (idx >= 0) contentStart = idx + 7;
		idx = s.indexOf(QLatin1String("</metadata>"));
		if (idx >= 0) contentStart = qMax(contentStart, idx + 11);
	}
	if (contentStart == 0) return svgUtf8;  // no defs found – return as-is

	const int svgClose = s.lastIndexOf(QLatin1String("</svg>"));
	if (svgClose < 0) return svgUtf8;

	// Scan the content region for top-level elements.  Keep only those whose
	// subtree contains an <image element.
	const QStringView content = QStringView(s).mid(contentStart, svgClose - contentStart);
	QString kept;
	int pos = 0;
	int depth = 0;
	int elemStart = -1;
	bool elemHasImage = false;

	while (pos < content.size()) {
		const int lt = content.indexOf(QLatin1Char('<'), pos);
		if (lt < 0) break;

		// Skip XML comments
		if (content.mid(lt, 4) == QLatin1String("<!--")) {
			const int ce = content.indexOf(QLatin1String("-->"), lt);
			if (ce < 0) break;
			pos = ce + 3;
			continue;
		}

		const int gt = content.indexOf(QLatin1Char('>'), lt);
		if (gt < 0) break;

		const bool isClose     = (lt + 1 < content.size() && content[lt + 1] == QLatin1Char('/'));
		const bool isSelfClose = (gt > lt && content[gt - 1] == QLatin1Char('/'));

		if (isClose) {
			depth--;
			if (depth == 0 && elemStart >= 0) {
				if (elemHasImage)
					kept += content.mid(elemStart, gt + 1 - elemStart).toString();
				elemStart = -1;
			}
		} else if (isSelfClose) {
			if (depth == 0) {
				// Standalone self-closing element at the top level
				QStringView tag = content.mid(lt, gt + 1 - lt);
				if (tag.contains(QLatin1String("image")))
					kept += tag.toString();
			} else if (elemStart >= 0) {
				// Inside a buffered element – check for <image …/>
				int nameEnd = lt + 1;
				while (nameEnd < gt && !content[nameEnd].isSpace()) ++nameEnd;
				if (content.mid(lt + 1, nameEnd - lt - 1) == QLatin1String("image"))
					elemHasImage = true;
			}
			// Self-closing tags don't change depth.
		} else {
			// Opening tag
			if (depth == 0) {
				elemStart = lt;
				elemHasImage = false;
			}
			// Check tag name for <image
			int nameEnd = lt + 1;
			while (nameEnd < gt && !content[nameEnd].isSpace() && content[nameEnd] != QLatin1Char('>'))
				++nameEnd;
			if (content.mid(lt + 1, nameEnd - lt - 1) == QLatin1String("image"))
				elemHasImage = true;
			depth++;
		}

		pos = gt + 1;
	}

	return (s.left(contentStart) + kept + s.mid(svgClose)).toUtf8();
}

} // namespace laserapp
