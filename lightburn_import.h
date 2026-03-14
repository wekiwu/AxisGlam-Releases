// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

/**
 * @brief Parse LightBurn project files (.lbrn, .lbrn2).
 * 
 * Converts LightBurn's XML project format to LaserApp's editable SvgDocument.
 * This allows users to import existing LightBurn designs and continue editing in LaserApp.
 * 
 * Supported:
 * - Vector shapes (lines, polylines, circles, rectangles)
 * - Text objects with fonts
 * - Images
 * - Layers and cuts/operations
 * - Object properties (fill, stroke, opacity)
 * 
 * Limitations:
 * - .lbrn2 packaged formats (ZIP archives) not supported - extract first
 * - Some LightBurn-specific features may be simplified (advanced fills, effects)
 * - Operation parameters (speed, power) may need adjustment for GRBL/xTool
 * - Bitmap operations are converted to engravings
 * 
 * Error handling:
 * - Returns ParseResult with `reason` if XML is malformed
 * - Common errors: invalid XML structure, missing root element, encoding issues
 * - Gracefully skips unknown or unsupported elements
 * - Partial imports succeed; warnings reported in metadata
 * 
 * @param[in] xmlUtf8 UTF-8 encoded XML content of .lbrn project file
 * @param[in] baseDir Directory containing .lbrn file (for resolving external images)
 * @param[in] defaults Default laser parameters to apply when LightBurn settings unavailable
 * @return ParseResult containing editable document or error reason
 * 
 * @note For .lbrn2 files: Use a ZIP utility to extract before importing
 */
ParseResult tryParseLightBurnProjectXml(const QByteArray &xmlUtf8, const QString &baseDir, const GcodeSettings &defaults);

} // namespace laserapp
