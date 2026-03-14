// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QJsonObject>
#include <QRectF>
#include <QString>
#include <QVector>

namespace laserapp {

/// Grid-based height map for workpiece surface profiling.
///
/// Stores Z-height measurements at a regular grid of (col, row) points
/// covering a rectangular area in machine coordinates (mm).
class HeightMap {
public:
	struct PlaneCoeffs {
		double a = 0; // X coefficient
		double b = 0; // Y coefficient
		double c = 0; // constant (z = a*x + b*y + c)
	};

	struct GridPoint {
		double z = 0;
		bool valid = false;
	};

	HeightMap() {}

	// ── Grid setup ──────────────────────────────────────────────

	/// Define the grid dimensions and coverage area.
	void setGrid(const QRectF &areaMm, int cols, int rows);

	/// Store a measured Z value at a grid point.
	void setPoint(int col, int row, double z, bool valid = true);

	/// Clear all measurements (keeps grid dimensions).
	void clearData();

	// ── Query ───────────────────────────────────────────────────

	/// Grid dimensions.
	int cols() const { return cols_; }
	int rows() const { return rows_; }
	QRectF areaMm() const { return area_; }
	bool isEmpty() const { return cols_ <= 0 || rows_ <= 0; }

	/// Access a single grid point.
	GridPoint point(int col, int row) const;

	/// Convenience: check if a grid point has valid data.
	bool isPointValid(int col, int row) const;

	/// Convenience: get Z value at a grid point (0 if invalid).
	double pointZ(int col, int row) const;

	/// Machine-coordinate position of a grid point.
	double gridX(int col) const;
	double gridY(int row) const;

	/// Count of valid measurements.
	int validCount() const;

	/// Fraction of grid points that have valid readings [0..1].
	double coverage() const;

	// ── Interpolation ───────────────────────────────────────────

	/// Bilinear interpolation of Z at an arbitrary (x, y) in machine mm.
	/// Returns 0.0 if the point is outside the grid or has no valid neighbours.
	double interpolateZ(double x, double y) const;

	/// True if (x, y) falls within the grid area and has enough valid
	/// neighbours for interpolation.
	bool canInterpolate(double x, double y) const;

	// ── Statistics ──────────────────────────────────────────────

	double minZ() const;
	double maxZ() const;
	double rangeZ() const { return maxZ() - minZ(); }
	double meanZ() const;

	/// Least-squares best-fit plane through all valid points.
	PlaneCoeffs fitPlane() const;

	/// Tilt angle (degrees) of the best-fit plane relative to XY.
	double tiltDeg() const;

	// ── Persistence ─────────────────────────────────────────────

	QJsonObject toJson() const;
	static HeightMap fromJson(const QJsonObject &obj);

	bool saveToFile(const QString &path) const;
	static HeightMap loadFromFile(const QString &path);

private:
	QRectF area_;           // Machine-coordinate bounding rect (mm)
	int cols_ = 0;
	int rows_ = 0;
	QVector<GridPoint> data_; // row-major: index = row * cols_ + col
};

} // namespace laserapp
