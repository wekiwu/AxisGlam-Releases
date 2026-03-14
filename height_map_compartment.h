// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "canvas_compartment.h"

class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QProgressBar;
class QSlider;
class QCheckBox;
class SensorReadoutWidget;
class BedLevelIndicator;
class HeightMapOverlayItem;

namespace laserapp {
class HeightMap;
class HeightMapScanner;
class SensorManager;
} // namespace laserapp

class SvgView;

/// Canvas compartment for height-map scanning, visualization, and statistics.
///
/// Sections:
///   - Scan configuration (area, grid density, feed rates)
///   - Scan control (start/pause/cancel + progress bar)
///   - Visualization toggles (heatmap, contours, labels, opacity)
///   - Statistics (min/max/range/tilt) + bed level indicator
///   - File save/load
class HeightMapCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit HeightMapCompartment(QWidget *parent = nullptr);

	/// Wire up the scanner, sensor manager, view, and height map pointers.
	void setContext(laserapp::HeightMapScanner *scanner,
	                laserapp::SensorManager *sensorMgr,
	                SvgView *view,
	                laserapp::HeightMap *map);

	/// Refresh the statistics display from the current height map.
	void updateStats();

	/// Set the overlay item that this compartment controls.
	void setOverlayItem(HeightMapOverlayItem *item);

signals:
	/// Emitted when the user clicks Start Scan.
	void scanRequested(const QRectF &areaMm, int cols, int rows,
	                   double feedMmMin, double safeZ,
	                   double settleMs, int avgCount);

	/// Emitted when the user clicks Pause/Resume.
	void scanPauseToggled();

	/// Emitted when the user clicks Cancel.
	void scanCancelled();

	/// Emitted when user wants to save the height map.
	void saveRequested();

	/// Emitted when user wants to load a height map.
	void loadRequested();

protected:
	void createContent() override;

private slots:
	void onStartScan();
	void onScanProgress(int done, int total);
	void onScanFinished();

private:
	void createScanConfigSection();
	void createScanControlSection();
	void createVisualizationSection();
	void createStatsSection();
	void createFileSection();

	// Context pointers (not owned)
	laserapp::HeightMapScanner *scanner_ = nullptr;
	laserapp::SensorManager *sensorMgr_ = nullptr;
	SvgView *view_ = nullptr;
	laserapp::HeightMap *map_ = nullptr;
	HeightMapOverlayItem *overlayItem_ = nullptr;

	// Scan config
	QDoubleSpinBox *areaXSpin_ = nullptr;
	QDoubleSpinBox *areaYSpin_ = nullptr;
	QDoubleSpinBox *areaWSpin_ = nullptr;
	QDoubleSpinBox *areaHSpin_ = nullptr;
	QSpinBox *colsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *feedSpin_ = nullptr;
	QDoubleSpinBox *safeZSpin_ = nullptr;
	QDoubleSpinBox *settleSpin_ = nullptr;
	QSpinBox *avgCountSpin_ = nullptr;

	// Scan control
	QPushButton *startBtn_ = nullptr;
	QPushButton *pauseBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
	QProgressBar *progressBar_ = nullptr;
	QLabel *progressLabel_ = nullptr;

	// Visualization
	QCheckBox *heatmapCheck_ = nullptr;
	QCheckBox *contourCheck_ = nullptr;
	QCheckBox *labelsCheck_ = nullptr;
	QSlider *opacitySlider_ = nullptr;
	QDoubleSpinBox *contourIntervalSpin_ = nullptr;

	// Stats
	QLabel *minLabel_ = nullptr;
	QLabel *maxLabel_ = nullptr;
	QLabel *rangeLabel_ = nullptr;
	QLabel *tiltLabel_ = nullptr;
	QLabel *coverageLabel_ = nullptr;
	BedLevelIndicator *levelIndicator_ = nullptr;
	SensorReadoutWidget *sensorReadout_ = nullptr;

	// File
	QPushButton *saveBtn_ = nullptr;
	QPushButton *loadBtn_ = nullptr;
};
