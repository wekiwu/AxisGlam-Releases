#include "pdf_import.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtGui/QPainterPath>
#include <QtGui/QColor>


namespace laserapp {

/**
 * Extract vector content from PDF page using text-based path parsing.
 * This is a simplified approach that handles basic vector PDFs.
 */
static QVector<QPainterPath> extractPathsFromPdf(const QString &pdfContent, bool flipY) {
	QVector<QPainterPath> paths;
	
	// Simple regex-based parser for PDF path commands
	// Matches basic PDF operators: m (moveto), l (lineto), c (curveto), etc.
	
	// Pattern for path data: numbers followed by path operators
	QRegularExpression pathOp(R"([\d\.\-\s]+(m|l|c|h|re|S|s|f|F|B|b|n))");
	
	auto matches = pathOp.globalMatch(pdfContent);
	
	QPainterPath currentPath;
	double currentX = 0, currentY = 0;
	
	while (matches.hasNext()) {
		auto match = matches.next();
		QString command = match.captured(match.lastCapturedIndex());
		
		// Extract numbers from the match
		QString numStr = match.captured(0).left(match.captured(0).length() - 1).trimmed();
		QStringList numbers = numStr.split(QRegularExpression(R"(\s+)"));
		
		QVector<double> coords;
		for (const auto &num : numbers) {
			bool ok;
			double val = num.toDouble(&ok);
			if (ok) {
				if (flipY) val = -val; // Flip Y coordinate
				coords.append(val);
			}
		}
		
		// Process based on operator
		if (command == "m" && coords.size() >= 2) {
			// moveto
			currentPath = QPainterPath();
			currentPath.moveTo(coords[0], coords[1]);
			currentX = coords[0];
			currentY = coords[1];
		}
		else if (command == "l" && coords.size() >= 2) {
			// lineto
			currentPath.lineTo(coords[0], coords[1]);
			currentX = coords[0];
			currentY = coords[1];
		}
		else if (command == "c" && coords.size() >= 6) {
			// curveto (bezier)
			currentPath.cubicTo(coords[0], coords[1], coords[2], coords[3], coords[4], coords[5]);
			currentX = coords[4];
			currentY = coords[5];
		}
		else if (command == "h") {
			// closepath
			currentPath.closeSubpath();
		}
		else if (command == "re" && coords.size() >= 4) {
			// rectangle
			QPainterPath rect;
			rect.addRect(coords[0], coords[1], coords[2], coords[3]);
			paths.append(rect);
		}
		else if (command == "f" || command == "F" || command == "B" || command == "b") {
			// Fill or fill+stroke: add path if not empty
			if (!currentPath.isEmpty()) {
				paths.append(currentPath);
				currentPath = QPainterPath();
			}
		}
	}
	
	// Add any remaining path
	if (!currentPath.isEmpty()) {
		paths.append(currentPath);
	}
	
	return paths;
}

ParseResult tryParsePdfDocument(const QByteArray &pdfBytes, const GcodeSettings &defaults, const PdfImportOptions &options) {
	ParseResult result;
	result.doc.reset();
	
	if (pdfBytes.isEmpty()) {
		result.reason = "PDF file is empty";
		return result;
	}
	
	// Initialize document
	auto doc = std::make_optional<SvgDocument>();
	
	// Add default layer
	SvgLayer layer;
	layer.name = "PDF Import";
	layer.color = QColor(0, 0, 0);
	doc->layers.push_back(layer);
	
		// Validate PDF header
		if (!pdfBytes.startsWith("%PDF")) {
			result.reason = "Not a valid PDF file (missing PDF header)";
			return result;
		}
	
		try {
			// Convert bytes to string for text-based pattern matching
			QString pdfText = QString::fromLatin1(pdfBytes);
		
			// Extract vector paths using regex-based parsing
			auto paths = extractPathsFromPdf(pdfText, options.flipY);
		
			if (paths.isEmpty()) {
				result.reason = "No vector paths found in PDF. For complex PDFs, please export as SVG or DXF from your design application.";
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
			
				// Apply unit scaling
				if (options.unitScale != 1.0) {
					QTransform scale;
					scale.scale(options.unitScale, options.flipY ? -options.unitScale : options.unitScale);
					shape.path = scale.map(shape.path);
				}
			
				doc->shapes.push_back(shape);
			}
		
			result.doc = doc;
			result.reason = QString("PDF imported successfully (%1 paths extracted). For best results with complex PDFs, export as SVG or DXF.").arg(paths.size());
			return result;
		
		} catch (const std::exception &e) {
			result.reason = QString("PDF parsing error: %1").arg(QString::fromStdString(std::string(e.what())));
		return result;
	}
	
	return result;
}

} // namespace laserapp
