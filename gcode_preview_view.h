// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QGraphicsView>
#include <QPointF>
#include <QString>
#include <QVector>

class QWheelEvent;

// Constants for work area dimensions
constexpr double kWorkAreaMm = 400.0;
constexpr double kWorkAreaMarginMm = 5.0;

// Represents a single segment in the GCode path
enum class GcodeLayerOp {
	Unknown,
	Cut,
	Engrave,
	Tool
};

struct GcodePreviewSegment {
	QPointF a;
	QPointF b;
	bool rapid = false;
	bool laserOn = false;
	int powerS = 0;  // 0-255 for laser intensity
	QString layer;   // Layer name for grouping
	GcodeLayerOp layerOp = GcodeLayerOp::Unknown;
	
	// Returns the color for this segment for rendering
	// Cyan: rapid moves (G0)
	// Red: cutting (layer op == Cut)
	// Green: engraving (layer op == Engrave)
	QColor getSegmentColor() const {
		if (rapid) return QColor(0, 191, 255);    // Cyan for rapid
		if (!laserOn) return QColor(0, 191, 255); // Cyan for travel
		// Explicit layer op takes priority
		if (layerOp == GcodeLayerOp::Cut) return QColor(255, 60, 60);     // Red for cutting
		if (layerOp == GcodeLayerOp::Engrave) return QColor(0, 255, 120); // Green for engraving
		if (layerOp == GcodeLayerOp::Tool) return QColor(255, 200, 60);   // Orange for tool
		// Fallback when layer op is Unknown: guess from power level
		if (powerS > 200) return QColor(255, 60, 60);   // High power → red (cut)
		return QColor(0, 255, 120);                       // Low power → green (engrave)
	}
};

// Statistics for a single layer in GCode estimation
struct GcodeEstimateLayer {
	QString name;
	double timeSec = 0.0;
	double laserOnTimeSec = 0.0;
	double travelMm = 0.0;
	double laserOnMm = 0.0;
	double energyJ = 0.0;
};

// Overall GCode estimation statistics
struct GcodeEstimate {
	double totalTimeSec = 0.0;
	double totalLaserOnTimeSec = 0.0;
	double totalTravelMm = 0.0;
	double totalLaserOnMm = 0.0;
	double totalEnergyJ = 0.0;
	QVector<GcodeEstimateLayer> layers;
};

// Format duration in seconds as "Xh Ym Zs" or "Ym Zs" or "Zs"
QString formatDurationHms(double seconds);

// Parse layer name from a GCode comment line like "; --- Layer: NAME (cut|engrave|tool) ---"
QString parseLayerNameFromMarker(const QString &lineTrimmed);
GcodeLayerOp parseLayerOpFromMarker(const QString &lineTrimmed);

// A QGraphicsView subclass for displaying GCode preview with zoom and pan
class GcodePreviewView final : public QGraphicsView {
	Q_OBJECT

public:
	explicit GcodePreviewView(QWidget *parent = nullptr);

	void setCurrentPosition(double x, double y);
	QPointF currentPosition() const;
	
	// Display settings
	void setShowMaterialBounds(bool show) { showMaterialBounds_ = show; viewport()->update(); }
	void setShowLayerLabels(bool show) { showLayerLabels_ = show; viewport()->update(); }
	void setWorkAreaSizeMm(double w, double h) { workAreaW_ = w; workAreaH_ = h; viewport()->update(); }
	
	// Statistics to display on preview
	struct JobStats {
		QString estimatedTime;  // e.g., "2m 34s"
		QString maxPower;       // e.g., "120W"
		QString areaStatus;     // e.g., "430×290 (FITS)" or "OVERSIZED"
		int warningCount = 0;
	};
	void setJobStats(const JobStats &stats) { jobStats_ = stats; viewport()->update(); }

protected:
	void wheelEvent(QWheelEvent *event) override;
	void drawForeground(QPainter *painter, const QRectF &rect) override;

private:
	QPointF currentPosition_;
	bool showMaterialBounds_ = true;
	bool showLayerLabels_ = false;
	double workAreaW_ = 400.0;  // xTool D1 Pro 2 default
	double workAreaH_ = 400.0;
	JobStats jobStats_;
};
