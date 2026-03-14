// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QGraphicsItem>
#include <QColor>

namespace laserapp {
class HeightMap;
} // namespace laserapp

/// QGraphicsItem that renders a height-map heatmap overlay on the SvgView canvas.
///
/// Blue (low) -> Green (mid) -> Red (high) color gradient.
/// Optional contour lines and numeric labels at grid points.
class HeightMapOverlayItem final : public QGraphicsItem {
public:
	explicit HeightMapOverlayItem(QGraphicsItem *parent = nullptr);

	/// Set the height map to visualize.
	void setHeightMap(const laserapp::HeightMap *map);
	const laserapp::HeightMap *heightMap() const { return map_; }

	/// Set the scene rectangle that the map covers (mm workspace area).
	void setAreaRect(const QRectF &rect);
	QRectF areaRect() const { return areaRect_; }

	/// Overlay opacity (0.0 - 1.0).
	void setOverlayOpacity(double opacity);
	double overlayOpacity() const { return opacity_; }

	/// Show contour lines at given Z interval (0 disables).
	void setContourInterval(double interval);
	double contourInterval() const { return contourInterval_; }

	/// Show numeric Z labels at grid points.
	void setShowLabels(bool show);
	bool showLabels() const { return showLabels_; }

	/// Toggle visibility.
	void setOverlayEnabled(bool enabled);
	bool isOverlayEnabled() const { return enabled_; }

	/// Force re-render when height map data changes.
	void invalidate();

	// QGraphicsItem
	QRectF boundingRect() const override;
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

private:
	static QColor heatColor(double t); // t in [0,1] -> blue->green->red

	const laserapp::HeightMap *map_ = nullptr;
	QRectF areaRect_;
	double opacity_ = 0.4;
	double contourInterval_ = 0.0;
	bool showLabels_ = false;
	bool enabled_ = false;
};
