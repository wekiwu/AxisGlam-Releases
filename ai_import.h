// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

/// Adobe Illustrator / EPS import configuration options.
struct AiImportOptions {
	/// If true, extract vector paths from AI/EPS format.
	bool extractVectors = true;
	
	/// If true, embedded preview is extracted if vector extraction unavailable.
	bool useEmbeddedPreview = true;
	
	/// Fallback DPI if rasterization is needed (default 300).
	int rasterizationDpi = 300;
	
	/// Scale factor applied to imported coordinates (default 1.0 = 1 unit = 1 mm).
	double unitScale = 1.0;
	
	/// If true, flip Y-axis to match LaserApp's coordinate system.
	bool flipY = true;
};

/**
 * @brief Parse Adobe Illustrator (.ai) and EPS (.eps) files.
 * 
 * Imports vector graphics from Adobe Illustrator and Adobe PostScript documents.
 * AI files are PDF-compatible internally; EPS files contain PostScript vector commands.
 * 
 * Supported content:
 * - Vector paths (lines, curves, beziers)
 * - Text (converted to outlines/paths)
 * - Groups and layers
 * - Colors and stroke attributes
 * 
 * Supported formats:
 * - .AI: Adobe Illustrator documents (modern PDF-based)
 * - .EPS: Encapsulated PostScript documents
 * 
 * Partially supported:
 * - Complex fills and gradients (simplified to solid colors)
 * - Text with special effects (converted to basic outlines)
 * - Masks and clipping paths (attempted extraction)
 * 
 * Not supported (fallback to rasterization):
 * - Embedded images
 * - 3D effects and complex transparency
 * - Advanced PostScript operators
 * - Pattern fills
 * 
 * Implementation notes:
 * - AI files are parsed as PDF internally (Qt6 PDF module)
 * - EPS files are parsed via PostScript command extraction
 * - Falls back to embedded preview or rasterization if extraction fails
 * - Gradients are converted to solid colors at midpoint
 * - Text is converted to outlined paths (non-editable)
 * 
 * @param[in] aiOrEpsBytes Raw AI or EPS file content (binary/text data)
 * @param[in] defaults Default laser parameters
 * @param[in] options Import configuration (vector extraction, DPI, scaling, etc.)
 * @return ParseResult containing editable document or error reason
 * 
 * @note Modern AI files exported from Illustrator work best
 * @note Older (pre-2008) AI files may have limited compatibility
 * @note EPS support is best for simple vector graphics without complex effects
 * @note For maximum compatibility, export as PDF from Illustrator instead
 * 
 * @see AiImportOptions for configuration details
 */
ParseResult tryParseAiDocument(const QByteArray &aiOrEpsBytes, const GcodeSettings &defaults, const AiImportOptions &options = {});

/**
 * @brief Parse EPS (Encapsulated PostScript) files specifically.
 * 
 * @param[in] epsBytes Raw EPS file content (ASCII text)
 * @param[in] defaults Default laser parameters
 * @param[in] options Import configuration
 * @return ParseResult containing editable document or error reason
 */
ParseResult tryParseEpsDocument(const QByteArray &epsBytes, const GcodeSettings &defaults, const AiImportOptions &options = {});

} // namespace laserapp
