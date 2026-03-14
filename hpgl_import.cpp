// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "hpgl_import.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QRegularExpression>
#include <QtGui/QPainterPath>
#include <algorithm>
#include <cmath>

namespace laserapp {

namespace {

static double hpglUnitsToMm(double v, int unitsPerInch) {
	if (unitsPerInch <= 0) unitsPerInch = 1016;
	return v * 25.4 / double(unitsPerInch);
}

static QRectF shapeBounds(const SvgShape &shape) {
	if (shape.type == SvgShapeType::Path) {
		QRectF r = shape.path.boundingRect();
		r.translate(shape.translate);
		return r;
	}
	if (shape.type == SvgShapeType::Polyline || shape.type == SvgShapeType::Polygon) {
		QRectF r;
		for (const auto &p : shape.points) {
			const QPointF pt = p + shape.translate;
			if (r.isNull()) r = QRectF(pt, QSizeF(0, 0));
			else r = r.united(QRectF(pt, QSizeF(0, 0)));
		}
		return r;
	}
	if (shape.type == SvgShapeType::Line) {
		QRectF r(shape.p1 + shape.translate, shape.p2 + shape.translate);
		return r.normalized();
	}
	if (shape.type == SvgShapeType::Rect || shape.type == SvgShapeType::Ellipse || shape.type == SvgShapeType::Circle) {
		QRectF r = shape.rect;
		r.translate(shape.translate);
		return r;
	}
	return QRectF();
}

static QRectF computeDocBounds(const SvgDocument &doc) {
	QRectF bounds;
	bool have = false;
	for (const auto &s : doc.shapes) {
		const QRectF r = shapeBounds(s);
		if (!r.isValid() || r.isNull()) continue;
		if (!have) {
			bounds = r;
			have = true;
		} else {
			bounds = bounds.united(r);
		}
	}
	return bounds;
}

static void normalizeDocToPositiveSpace(SvgDocument &doc) {
	const QRectF bounds = computeDocBounds(doc);
	if (!bounds.isValid()) return;
	const QPointF shift(-bounds.left(), -bounds.top());
	for (auto &s : doc.shapes) {
		s.translate += shift;
	}
}

static QVector<double> parseNumbers(const QString &s) {
	QVector<double> out;
	static const QRegularExpression re(R"(([-+]?\d*\.?\d+(?:[eE][-+]?\d+)?))");
	auto it = re.globalMatch(s);
	while (it.hasNext()) {
		const auto m = it.next();
		bool ok = false;
		double v = m.captured(1).toDouble(&ok);
		if (ok) out.push_back(v);
	}
	return out;
}

} // namespace

ParseResult tryParseHpgl(const QByteArray &bytes, const GcodeSettings &defaults, const HpglImportOptions &options) {
	ParseResult result;
	QString text = QString::fromLatin1(bytes);
	if (text.trimmed().isEmpty()) {
		result.reason = QStringLiteral("HPGL file is empty.");
		return result;
	}

	SvgDocument doc;
	SvgLayer layer;
	layer.name = QStringLiteral("HPGL");
	layer.color = Qt::white;
	layer.opType = LayerOperationType::Cut;
	layer.engraveMode = EngraveMode::Line;
	layer.feedRateMmPerMin = defaults.feedRateMmPerMin;
	layer.powerS = defaults.powerS;
	layer.passes = 1;
	doc.layers.push_back(layer);

	bool penDown = false;
	bool absolute = true;
	QPointF cur(0, 0);
	QVector<QPointF> currentPoly;

	auto flushCurrent = [&]() {
		if (currentPoly.size() < 2) {
			currentPoly.clear();
			return;
		}
		QPainterPath p;
		p.moveTo(currentPoly.first());
		for (int i = 1; i < currentPoly.size(); ++i) {
			p.lineTo(currentPoly[i]);
		}
		SvgShape shape;
		shape.type = SvgShapeType::Path;
		shape.layerIndex = 0;
		shape.style.stroke = doc.layers[0].color;
		shape.style.strokeWidth = 0.2;
		shape.style.fillNone = true;
		shape.path = p;
		shape.translate = QPointF(0, 0);
		doc.shapes.push_back(shape);
		currentPoly.clear();
	};

	const QStringList cmds = text.split(';', Qt::SkipEmptyParts);
	for (QString cmd : cmds) {
		cmd = cmd.trimmed();
		if (cmd.isEmpty()) continue;
		QString op = cmd.left(2).toUpper();
		QString payload = cmd.mid(2).trimmed();

		if (op == QStringLiteral("IN")) {
			penDown = false;
			absolute = true;
			cur = QPointF(0, 0);
			flushCurrent();
			continue;
		}
		if (op == QStringLiteral("PA")) {
			absolute = true;
			if (payload.isEmpty()) continue;
		}
		if (op == QStringLiteral("PR")) {
			absolute = false;
			if (payload.isEmpty()) continue;
		}

		if (op == QStringLiteral("PU") || op == QStringLiteral("PD") || op == QStringLiteral("PA") || op == QStringLiteral("PR")) {
			const QVector<double> nums = parseNumbers(payload);
			if (op == QStringLiteral("PU")) {
				flushCurrent();
				penDown = false;
			} else if (op == QStringLiteral("PD")) {
				penDown = true;
				if (currentPoly.isEmpty()) currentPoly.push_back(cur);
			}

			for (int i = 0; i + 1 < nums.size(); i += 2) {
				double x = nums[i];
				double y = nums[i + 1];
				if (!absolute) {
					x += cur.x();
					y += cur.y();
				}
				cur = QPointF(x, y);
				const QPointF pt(hpglUnitsToMm(cur.x(), options.unitsPerInch), hpglUnitsToMm(options.flipY ? -cur.y() : cur.y(), options.unitsPerInch));
				if (penDown) {
					if (currentPoly.isEmpty()) currentPoly.push_back(pt);
					else currentPoly.push_back(pt);
				}
			}
			continue;
		}
	}

	flushCurrent();

	if (doc.shapes.isEmpty()) {
		result.reason = QStringLiteral("No drawable paths found in HPGL file.");
		return result;
	}

	normalizeDocToPositiveSpace(doc);
	const QRectF bounds = computeDocBounds(doc);
	const double w = std::max(1.0, bounds.width());
	const double h = std::max(1.0, bounds.height());
	doc.width = QString::number(w, 'f', 3);
	doc.height = QString::number(h, 'f', 3);
	doc.viewBox = QString("0 0 %1 %2").arg(QString::number(w, 'f', 3), QString::number(h, 'f', 3));

	result.doc = doc;
	return result;
}

} // namespace laserapp
