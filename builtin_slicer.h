// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// builtin_slicer.h — Built-in FDM slicer using mesh_import + mesh_slicer.
//
// Converts STL/OBJ → layered tool paths → FDM G-code, without requiring
// any external slicer (PrusaSlicer / OrcaSlicer / CuraEngine).

#include "mesh_import.h"
#include "mesh_slicer.h"

#include <QString>

namespace laserapp {

// ---------------------------------------------------------------------------
// FDM print profile
// ---------------------------------------------------------------------------
struct FdmProfile {
	// Layer
	double layerHeightMm       = 0.2;
	double firstLayerHeightMm  = 0.3;
	double nozzleDiameterMm    = 0.4;

	// Shells
	int    wallLoops            = 3;
	int    topLayers            = 4;
	int    bottomLayers         = 4;

	// Infill
	double infillPercent        = 20.0;   // 0–100
	double infillAngleDeg       = 45.0;
	double infillAngleIncrement = 90.0;   // rotate each layer

	// Temperatures
	double extruderTemp         = 200.0;
	double firstLayerExtruderTemp = 205.0;
	double bedTemp              = 60.0;

	// Speeds (mm/s)
	double printSpeed           = 50.0;
	double firstLayerSpeed      = 25.0;
	double infillSpeed          = 60.0;
	double travelSpeed          = 120.0;

	// Retraction
	double retractionDistMm     = 5.0;
	double retractionSpeedMmS   = 45.0;

	// Extrusion
	double filamentDiameterMm   = 1.75;
	double extrusionMultiplier  = 1.0;

	// Fan
	int    fanSpeedPercent      = 100;   // 0–100
	int    fanDisableFirstLayers = 2;

	// Bed size (for centering)
	double bedWidthMm           = 235.0;  // Ender 3 V2
	double bedDepthMm           = 235.0;

	// Skirt / brim
	int    skirtLoops           = 2;
	double skirtDistanceMm      = 5.0;
};

// ---------------------------------------------------------------------------
// Built-in slicer result
// ---------------------------------------------------------------------------
struct BuiltinSliceResult {
	bool    success          = false;
	QString gcode;
	QString errorMessage;
	int     layerCount       = 0;
	double  estimatedTimeSec = 0.0;
	double  filamentUsedMm   = 0.0;
};

// ---------------------------------------------------------------------------
// Built-in slicer engine
// ---------------------------------------------------------------------------

/// Slice a mesh file (STL/OBJ) into FDM G-code using the built-in engine.
BuiltinSliceResult builtinSlice(const QString &meshFilePath,
                                 const FdmProfile &profile);

/// Slice a pre-loaded mesh into FDM G-code.
BuiltinSliceResult builtinSlice(const TriangleMesh &mesh,
                                 const FdmProfile &profile);

} // namespace laserapp
