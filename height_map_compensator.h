// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "height_map.h"

#include <QPointF>
#include <QStringList>
#include <QVector>

namespace laserapp {

/// Post-processing Z compensator that adjusts G-code moves to follow
/// the measured workpiece surface profile from a HeightMap.
///
/// For each XY move, the compensated Z is:
///   compensatedZ = baseZ + (heightMap.interpolateZ(x,y) - referenceZ)
///
/// Long segments are split into sub-segments so that Z tracks the
/// surface curvature within the max segment length.
class HeightMapCompensator {
public:
	struct Config {
		double referenceZ = 0.0;       // Z datum (subtracted from map values)
		double maxCorrectionMm = 5.0;  // Clamp compensation to +/- this value
		double maxSegmentMm = 5.0;     // Split moves longer than this
	};

	HeightMapCompensator() {}
	explicit HeightMapCompensator(const HeightMap *map);
	HeightMapCompensator(const HeightMap *map, const Config &config);

	/// Set or change the underlying height map.
	void setHeightMap(const HeightMap *map) { map_ = map; }

	/// Set or change the compensation config.
	void setConfig(const Config &config) { config_ = config; }

	const HeightMap *heightMap() const { return map_; }
	const Config &config() const { return config_; }

	/// True if compensation is usable (map is set and non-empty).
	bool isReady() const;

	/// Returns the compensated Z at position (x, y).
	/// If the map has no data at that position, returns baseZ unchanged.
	double compensatedZ(double x, double y, double baseZ = 0.0) const;

	/// Split a linear move from (x0,y0) to (x1,y1) into sub-segments
	/// where each segment is at most maxSegmentMm long.
	/// Returns the intermediate points (excluding the start point).
	struct CompensatedPoint {
		double x, y, z;
	};
	QVector<CompensatedPoint> segmentMove(double x0, double y0,
	                                       double x1, double y1,
	                                       double baseZ = 0.0) const;

	/// Post-process a complete G-code string, inserting Z compensation
	/// into all G1 cutting moves. G0 rapid moves are left unmodified.
	/// Returns the compensated G-code.
	QString compensateGcode(const QString &gcode, double baseZ = 0.0) const;

private:
	double clampCorrection(double raw) const;

	const HeightMap *map_ = nullptr;
	Config config_;
};

} // namespace laserapp
