// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "height_map.h"
#include "sensor_source.h"

#include <QObject>
#include <QRectF>
#include <QTimer>
#include <QVector>

namespace laserapp {

class LaserController;

/// Configuration for an automated height-map scan.
struct HeightMapScanConfig {
	QRectF areaMm;                    // Machine-coordinate area to scan
	int cols = 5;                     // Grid columns (min 2)
	int rows = 5;                     // Grid rows (min 2)
	double probeFeedMmPerMin = 1000;  // XY travel speed between points
	double safeZMm = 10.0;           // Z clearance for rapid moves
	double settleTimeMs = 200;        // Pause after arriving before reading
	int averagingCount = 3;           // Readings to average per point
	int averagingIntervalMs = 50;     // Interval between averaged readings
};

/// Automated height-map scanning workflow.
///
/// Drives the machine head over a grid of points (serpentine pattern),
/// pauses at each point, reads the distance sensor, and builds a HeightMap.
///
/// Requires:
///   - A connected LaserController for XY positioning
///   - A connected SensorSource for distance measurement
class HeightMapScanner : public QObject {
	Q_OBJECT
public:
	enum class ScanState {
		Idle,
		Running,
		Paused,
		Completed,
		Error,
	};

	explicit HeightMapScanner(QObject *parent = nullptr);
	~HeightMapScanner() override = default;

	/// Start a new scan with the given configuration.
	bool startScan(const HeightMapScanConfig &config,
	               LaserController *controller,
	               SensorSource *sensor);

	/// Pause the scan (can be resumed).
	void pauseScan();

	/// Resume a paused scan.
	void resumeScan();

	/// Cancel the scan and discard partial results.
	void cancelScan();

	/// Current scan state.
	ScanState state() const { return state_; }

	/// The (possibly partial) height map built so far.
	const HeightMap &heightMap() const { return map_; }

	/// Progress as fraction [0..1].
	double progress() const;

signals:
	void scanStateChanged(laserapp::HeightMapScanner::ScanState state);
	void pointMeasured(int col, int row, double z);
	void scanProgress(int completed, int total);
	void scanCompleted(const laserapp::HeightMap &map);
	void scanError(const QString &message);

private slots:
	void onSettleTimeout();
	void onSensorReading(const laserapp::SensorReading &reading);

private:
	void advanceToNextPoint();
	void moveToCurrentPoint();
	void startMeasurement();
	void finalizeMeasurement();
	void finishScan(bool success);

	/// Convert grid (col, row) to serpentine-order index.
	int serpentineIndex(int linearIdx) const;
	void linearToColRow(int linearIdx, int &col, int &row) const;

	ScanState state_ = ScanState::Idle;
	HeightMapScanConfig config_;
	HeightMap map_;
	LaserController *controller_ = nullptr;
	SensorSource *sensor_ = nullptr;

	int currentLinearIdx_ = 0;  // 0 .. totalPoints-1
	int totalPoints_ = 0;

	// Averaging
	QVector<double> readingAccum_;
	int readingsRemaining_ = 0;

	QTimer settleTimer_;
};

} // namespace laserapp
