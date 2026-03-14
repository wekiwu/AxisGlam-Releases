// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mesh_import.h"

#include <QVector>
#include <QString>

#include <clipper2/clipper.h>

namespace laserapp {

// Integer scaling used for Clipper2 coordinates in SliceResult.
// 1 unit = 0.001 mm.
static constexpr int64_t kSliceClipperScale = 1000;

inline double sliceClipperToMm(int64_t v) { return double(v) / double(kSliceClipperScale); }

enum class SliceAxis {
	X = 0,
	Y = 1,
	Z = 2,
};

struct SliceSettings {
	SliceAxis axis = SliceAxis::Z;
	double sliceThicknessMm = 3.0;
	double modelUnitsToMm = 1.0; // scale factor applied to mesh vertices

	bool hollowEnabled = false;
	double shellThicknessMm = 2.0;

	bool infillEnabled = false;
	double infillSpacingMm = 8.0;
	double infillAngleDeg = 0.0;
};

struct SliceResult {
	// Position of the slicing plane along the selected axis (mm in model space after modelUnitsToMm).
	double planePosMm = 0.0;
	Clipper2Lib::Paths64 cutClosed;  // closed paths to cut (mm scaled)
	Clipper2Lib::Paths64 infillOpen; // open paths to engrave/score (mm scaled)
	QString warning;
	QString error;
	bool ok() const { return error.isEmpty() && (!cutClosed.empty() || !infillOpen.empty()); }
};

struct SlicesResult {
	QVector<SliceResult> slices;
	QString warning;
	QString error;
	bool ok() const { return error.isEmpty() && !slices.isEmpty(); }
};

SlicesResult sliceMeshTo2D(const TriangleMesh &mesh, const SliceSettings &settings);

} // namespace laserapp
