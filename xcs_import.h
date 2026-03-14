// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

/**
 * @brief Parse xTool Creative Space (.xcs) project files.
 * 
 * Converts xTool's JSON-based project format to LaserApp's editable SvgDocument.
 * 
 * Supported features:
 * - Vector paths (rectangles, circles, lines, polygons)
 * - Text objects (with font and size)
 * - Images (embedded as base64 data URIs)
 * - Layers (mapped to LaserApp layers)
 * - Transform attributes (position, rotation, scale)
 * 
 * Limitations:
 * - Currently focuses on PATH elements for laser operations
 * - Gradients and advanced fills are not preserved
 * - Bitmaps are embedded directly (may not scale well)
 * 
 * Error handling:
 * - Returns ParseResult with `reason` field if parsing fails
 * - Common errors: invalid JSON, missing required fields, malformed geometry
 * - Partial imports succeed with warning messages in `doc.metadata`
 * 
 * @param[in] jsonUtf8 UTF-8 encoded JSON content of .xcs file
 * @param[in] baseDir Directory containing .xcs file (for resolving external images)
 * @param[in] defaults Default laser parameters (speed, power) to apply
 * @return ParseResult containing editable document or error reason
 */
ParseResult tryParseXcsProjectJson(const QByteArray &jsonUtf8, const QString &baseDir, const GcodeSettings &defaults);

} // namespace laserapp
