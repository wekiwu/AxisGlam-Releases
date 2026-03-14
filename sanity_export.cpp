// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTextStream>
#include <QtGui/QTransform>

#include "gcode_export.h"
#include "lightburn_import.h"
#include "xcs_import.h"
#include "dxf_import.h"
#include "svg_structured.h"

static QRectF transformedBounds(const laserapp::SvgShape &shape) {
	QRectF b;
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		case laserapp::SvgShapeType::Path:
			b = shape.path.boundingRect();
			break;
		case laserapp::SvgShapeType::Image:
			b = QRectF(0, 0, shape.rect.width(), shape.rect.height());
			break;
		default:
			b = QRectF();
			break;
	}
	QRectF mapped = shape.transform.mapRect(b);
	mapped.translate(shape.translate);
	return mapped;
}

static QRectF computeDocBounds(const laserapp::SvgDocument &doc) {
	QRectF bounds;
	for (const auto &s : doc.shapes) {
		const QRectF b = transformedBounds(s);
		if (b.isEmpty()) continue;
		bounds = bounds.isNull() ? b : bounds.united(b);
	}
	return bounds;
}

static void printUsage() {
	QTextStream ts(stderr);
	ts << "Usage:\n";
	ts << "  SanityExport <input.svg|input.lbrn|input.lbrn2|input.xcs|input.dxf>\n\n";
	// Output goes to stdout.
}

int main(int argc, char **argv) {
	QCoreApplication app(argc, argv);

	const QStringList args = app.arguments();
	if (args.size() != 2) {
		printUsage();
		return 2;
	}

	const QString inputPath = args[1];
	QFile f(inputPath);
	if (!f.open(QIODevice::ReadOnly)) {
		QTextStream ts(stderr);
		ts << "Failed to open: " << inputPath << "\n";
		return 1;
	}
	const QByteArray bytes = f.readAll();

	laserapp::ParseResult parsed;
	const QString ext = QFileInfo(inputPath).suffix().trimmed().toLower();
	if (ext == "lbrn" || ext == "lbrn2") {
		laserapp::GcodeSettings defaults;
		defaults.machineType = laserapp::MachineType::GrblLaser;
		parsed = laserapp::tryParseLightBurnProjectXml(bytes, QFileInfo(inputPath).absoluteDir().absolutePath(), defaults);
	} else if (ext == "xcs") {
		laserapp::GcodeSettings defaults;
		defaults.machineType = laserapp::MachineType::GrblLaser;
		parsed = laserapp::tryParseXcsProjectJson(bytes, QFileInfo(inputPath).absoluteDir().absolutePath(), defaults);
	} else if (ext == "dxf") {
		laserapp::GcodeSettings defaults;
		defaults.machineType = laserapp::MachineType::GrblLaser;
		parsed = laserapp::tryParseDxfAscii(bytes, defaults);
	} else {
		parsed = laserapp::tryParseStructuredSvg(bytes, laserapp::StructuredSvgMode::BestEffortEditable);
	}
	if (!parsed.doc.has_value()) {
		QTextStream ts(stderr);
		ts << "Parse failed: " << parsed.reason << "\n";
		return 3;
	}

	// Debug summary to help troubleshoot blank imports.
	{
		QTextStream ts(stderr);
		ts << "Layers: " << parsed.doc->layers.size() << ", Shapes: " << parsed.doc->shapes.size() << "\n";
		const QRectF b = computeDocBounds(*parsed.doc);
		ts << "Bounds: [" << b.left() << "," << b.top() << "] - [" << b.right() << "," << b.bottom() << "]\n";
	}

	// Mirror the GUI import pipeline: LightBurn -> SvgDocument -> SVG text -> re-parse structured SVG.
	if (ext == "lbrn" || ext == "lbrn2") {
		const QString svg = laserapp::documentToSvg(*parsed.doc);
		const QByteArray svgUtf8 = svg.toUtf8();
		const laserapp::ParseResult reparsed = laserapp::tryParseStructuredSvg(svgUtf8);
		QTextStream ts(stderr);
		if (!reparsed.doc.has_value()) {
			ts << "Reparse failed: " << reparsed.reason << "\n";
			const QRegularExpression pathDRe("<path\\b[^>]*\\bd=\"([^\"]*)\"");
			const QRegularExpression xformRe("\\btransform=\"([^\"]*)\"");
			auto scanAttrs = [&](const QRegularExpression &re, const QString &label) {
				int hits = 0;
				QRegularExpressionMatchIterator it = re.globalMatch(svg);
				while (it.hasNext()) {
					const QRegularExpressionMatch m = it.next();
					const QString v = m.captured(1);
					const QString lower = v.toLower();
					if (lower.contains("nan") || lower.contains("inf")) {
						ts << "  " << label << " contains nan/inf: " << v.left(200) << "\n";
						if (++hits >= 5) break;
					}
				}
				if (hits > 0) {
					ts << "  (" << hits << " " << label << " values shown)\n";
				}
			};
			scanAttrs(pathDRe, "path d");
			scanAttrs(xformRe, "transform");
		} else {
			ts << "Reparse OK. Layers: " << reparsed.doc->layers.size() << ", Shapes: " << reparsed.doc->shapes.size() << "\n";
			const QRectF b = computeDocBounds(*reparsed.doc);
			ts << "Reparse bounds: [" << b.left() << "," << b.top() << "] - [" << b.right() << "," << b.bottom() << "]\n";
		}
	}

	laserapp::GcodeSettings settings;
	settings.machineType = laserapp::MachineType::GrblLaser;

	const laserapp::GcodeResult r = laserapp::generateGrblLaserGcode(*parsed.doc, settings);

	QTextStream out(stdout);
	out << r.gcode;
	out.flush();

	if (!r.warnings.isEmpty()) {
		QTextStream ts(stderr);
		ts << "Warnings:\n" << r.warnings << "\n";
	}

	return 0;
}
