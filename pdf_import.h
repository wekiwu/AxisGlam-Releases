// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

/// PDF import configuration options.
struct PdfImportOptions {
	/// Page number to import (1-indexed). If 0, import all pages as separate shapes.
	int pageNumber = 1;
	
	/// DPI for rasterization if vector extraction fails (default 300).
	int rasterizationDpi = 300;
	
	/// If true, attempt to extract vector paths. If false or extraction fails, rasterize.
	bool preferVectorExtraction = true;
	
	/// Scale factor applied to imported coordinates (default 1.0 = 1 PDF unit = 1 mm).
	double unitScale = 1.0;
	
	/// If true, flip Y-axis to match LaserApp's coordinate system.
	bool flipY = true;
};

/**
 * @brief Parse PDF documents (.pdf) and extract vector content.
 * 
 * Imports vector paths from PDF documents for laser cutting. Supports:
 * - Text (converted to outlines/paths)
 * - Vector shapes (lines, bezier curves, polygons)
 * - Multiple pages (import single or multiple pages)
 * - Rasterization fallback for complex PDFs
 * 
 * Supported content:
 * - PDF text as outlined paths
 * - Vector graphics (lines, curves, fills)
 * - Simple annotations
 * 
 * Not currently supported (fallback to rasterization):
 * - Embedded images
 * - Complex transparency/blending
 * - Advanced PDF features (forms, 3D, JavaScript)
 * - PDF annotations (markup, comments)
 * 
 * Implementation notes:
 * - Uses Qt6's PDF module for parsing (built-in, no external dependencies)
 * - Falls back to rasterization if vector extraction fails
 * - Rasterization uses Qt's rendering at specified DPI
 * - Font substitution occurs for missing fonts (falls back to default)
 * 
 * @param[in] pdfBytes Raw PDF file content (binary data)
 * @param[in] defaults Default laser parameters
 * @param[in] options Import configuration (page selection, DPI, scaling, etc.)
 * @return ParseResult containing editable document or error reason
 * 
 * @note For best results, export PDFs from design software with embedded fonts
 * @note Text will be converted to outlines/paths (cannot be edited as text afterward)
 * @note Large/complex PDFs may require rasterization, reducing precision
 * 
 * @see PdfImportOptions for configuration details
 */
ParseResult tryParsePdfDocument(const QByteArray &pdfBytes, const GcodeSettings &defaults, const PdfImportOptions &options = {});

} // namespace laserapp
