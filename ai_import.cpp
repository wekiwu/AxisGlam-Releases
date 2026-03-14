// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "ai_import.h"
#include "pdf_import.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QRegularExpression>
#include <QtGui/QPainterPath>
#include <QtGui/QColor>
#include <cmath>

namespace laserapp {

/**
 * Parse EPS/PostScript path commands and extract vector paths.
 * Handles basic PostScript operators used in EPS files.
 */
static QVector<QPainterPath> extractPathsFromEps(const QString &epsContent) {
	QVector<QPainterPath> paths;
	QPainterPath currentPath;
	
	// Split into tokens
	QStringList tokens = epsContent.split(QRegularExpression(R"(\s+)"));
	
	double x = 0, y = 0;
	
	for (int i = 0; i < tokens.size(); ++i) {
		const QString &token = tokens[i];
		
		// Skip comments
		if (token.startsWith('%')) continue;
		
		// PostScript operators (stack-based)
		if (token == "m" || token == "moveto") {
			// moveto: x y m
			if (i >= 2) {
				bool okX, okY;
				y = tokens[i-2].toDouble(&okX);
				x = tokens[i-1].toDouble(&okY);
				if (okX && okY) {
					currentPath = QPainterPath();
					currentPath.moveTo(x, y);
				}
			}
		}
		else if (token == "l" || token == "lineto") {
			// lineto: x y l
			if (i >= 2) {
				bool okX, okY;
				double nx = tokens[i-2].toDouble(&okX);
				double ny = tokens[i-1].toDouble(&okY);
				if (okX && okY) {
					currentPath.lineTo(nx, ny);
					x = nx;
					y = ny;
				}
			}
		}
		else if (token == "c" || token == "curveto") {
			// curveto: x1 y1 x2 y2 x3 y3 c
			if (i >= 6) {
				bool ok[6];
				double coords[6];
				for (int j = 0; j < 6; ++j) {
					coords[j] = tokens[i-6+j].toDouble(&ok[j]);
				}
				if (ok[0] && ok[1] && ok[2] && ok[3] && ok[4] && ok[5]) {
					currentPath.cubicTo(coords[0], coords[1], coords[2], coords[3], coords[4], coords[5]);
					x = coords[4];
					y = coords[5];
				}
			}
		}
		else if (token == "h" || token == "closepath") {
			// closepath
			currentPath.closeSubpath();
		}
		else if (token == "re" || token == "rectfill") {
			// rectangle: x y width height re
			if (i >= 4) {
				bool ok[4];
				double rect[4];
				for (int j = 0; j < 4; ++j) {
					rect[j] = tokens[i-4+j].toDouble(&ok[j]);
				}
				if (ok[0] && ok[1] && ok[2] && ok[3]) {
					QPainterPath rectPath;
					rectPath.addRect(rect[0], rect[1], rect[2], rect[3]);
					paths.append(rectPath);
				}
			}
		}
		else if (token == "f" || token == "fill" || token == "F" || token == "eofill") {
			// Fill operation: finalize current path
			if (!currentPath.isEmpty()) {
				paths.append(currentPath);
				currentPath = QPainterPath();
			}
		}
		else if (token == "S" || token == "stroke") {
			// Stroke operation: add path without fill
			if (!currentPath.isEmpty()) {
				paths.append(currentPath);
				currentPath = QPainterPath();
			}
		}
		else if (token == "n" || token == "newpath") {
			// Start new path
			if (!currentPath.isEmpty()) {
				paths.append(currentPath);
			}
			currentPath = QPainterPath();
		}
	}
	
	// Add remaining path if not empty
	if (!currentPath.isEmpty()) {
		paths.append(currentPath);
	}
	
	return paths;
}

ParseResult tryParseAiDocument(const QByteArray &aiOrEpsBytes, const GcodeSettings &defaults, const AiImportOptions &options) {
	ParseResult result;
	result.doc.reset();
	
	if (aiOrEpsBytes.isEmpty()) {
		result.reason = "AI/EPS file is empty";
		return result;
	}
	
	// Try to detect format
	QString header(aiOrEpsBytes.left(100));
	
	if (header.contains("%!PS") || header.contains("%PDF")) {
		// EPS or PDF-based AI file
		if (aiOrEpsBytes.startsWith("%!PS")) {
			// EPS format
			return tryParseEpsDocument(aiOrEpsBytes, defaults, options);
		} else if (aiOrEpsBytes.startsWith("%PDF")) {
			// Modern AI file (PDF-based) — use PDF parser
			PdfImportOptions pdfOpts;
			pdfOpts.flipY = options.flipY;
			pdfOpts.unitScale = options.unitScale;
			return tryParsePdfDocument(aiOrEpsBytes, defaults, pdfOpts);
		}
	}
	
	// Try as EPS anyway
	return tryParseEpsDocument(aiOrEpsBytes, defaults, options);
}

ParseResult tryParseEpsDocument(const QByteArray &epsBytes, const GcodeSettings &defaults, const AiImportOptions &options) {
	ParseResult result;
	result.doc.reset();
	
	if (epsBytes.isEmpty()) {
		result.reason = "EPS file is empty";
		return result;
	}
	
	try {
		// Validate EPS header
		QString epsHeader(epsBytes.left(100));
		if (!epsHeader.contains("%!PS") && !epsHeader.contains("%!")) {
			result.reason = "Not a valid EPS file (missing PostScript header)";
			return result;
		}
		
		// Convert bytes to string for parsing
		QString epsContent = QString::fromUtf8(epsBytes);
		if (epsContent.isEmpty()) {
			result.reason = "EPS file could not be decoded as UTF-8";
			return result;
		}
		
		// Initialize document
		auto doc = std::make_optional<SvgDocument>();
		
		// Add default layer
		SvgLayer layer;
		layer.name = "EPS Import";
		layer.color = QColor(0, 0, 0);
		doc->layers.push_back(layer);
		
		// Extract vector paths
		auto paths = extractPathsFromEps(epsContent);
		
		if (paths.isEmpty()) {
			result.reason = "No vector paths found in EPS file";
			return result;
		}
		
		// Convert paths to shapes
		for (const auto &path : paths) {
			if (path.isEmpty()) continue;
			
			SvgShape shape;
			shape.type = SvgShapeType::Path;
			shape.path = path;
			shape.layerIndex = 0;
			shape.outputEnabled = true;
			shape.style.fillNone = true;
			shape.style.stroke = QColor(0, 0, 0);
			shape.style.strokeWidth = 1.0;
			
			// Apply scaling
			if (options.unitScale != 1.0) {
				QTransform scale;
				scale.scale(options.unitScale, options.flipY ? -options.unitScale : options.unitScale);
				shape.path = scale.map(shape.path);
			}
			
			doc->shapes.push_back(shape);
		}
		
		result.doc = doc;
		result.reason = QString("EPS imported successfully (%1 paths extracted)").arg(paths.size());
		return result;
		
	} catch (const std::exception &e) {
		result.reason = QString("EPS parsing error: %1").arg(QString::fromStdString(std::string(e.what())));
		return result;
	}
}

} // namespace laserapp
