// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "svg_structured.h"
#include "gcode_export.h"

namespace laserapp {

struct HpglImportOptions {
	// HPGL typically uses 1016 units per inch.
	int unitsPerInch = 1016;
	bool flipY = false;
};

ParseResult tryParseHpgl(const QByteArray &bytes, const GcodeSettings &defaults, const HpglImportOptions &options = {});

} // namespace laserapp
