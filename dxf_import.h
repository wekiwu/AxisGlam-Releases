// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

/// DXF import configuration options.
struct DxfImportOptions {
	/// If true, mirror Y coordinates so DXF (typically Y-up) appears correctly in the app's Y-down view.
	bool flipY = false;
};

/**
 * @brief Parse AutoCAD DXF (.dxf) files.
 * 
 * Reads ASCII DXF files and converts geometry to LaserApp's SvgDocument format.
 * 
 * Supported entities:
 * - LINE: Straight line segments
 * - CIRCLE: Full circles (converted to paths)
 * - ARC: Circular arcs (with start, end, center, radius)
 * - LWPOLYLINE/POLYLINE: Polylines and polygons
 * - TEXT: Text objects with font and height
 * - RECT/XLINE/RAY: Basic shapes
 * 
 * Not supported:
 * - SPLINE: B-splines (skipped with warning)
 * - BLOCK references (expanded inline if possible)
 * - HATCH: Hatch patterns (ignored)
 * - Advanced DXF extensions
 * 
 * Error handling:
 * - Returns ParseResult with `reason` if file cannot be parsed
 * - Common errors: non-ASCII encoding, corrupted file, missing ENTITIES section
 * - Malformed entities are skipped; import continues
 * - DXF units assumed to be mm (no unit header parsing yet)
 * 
 * @param[in] dxfBytes UTF-8 or ASCII encoded DXF file content
 * @param[in] defaults Default laser parameters
 * @param[in] options Import configuration (e.g., Y-flip for coordinate systems)
 * @return ParseResult containing editable document or error reason
 * 
 * @note Ensure DXF is in ASCII format, not binary or compressed
 */
ParseResult tryParseDxfAscii(const QByteArray &dxfBytes, const GcodeSettings &defaults, const DxfImportOptions &options = {});

} // namespace laserapp
