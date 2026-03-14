// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>

namespace laserapp {
class HeightMap;
} // namespace laserapp

/// Circular bubble-level widget showing X/Y tilt from a height map's
/// best-fit plane. Corner height values and green/yellow/red color coding.
class BedLevelIndicator : public QWidget {
	Q_OBJECT
public:
	explicit BedLevelIndicator(QWidget *parent = nullptr);

	/// Set the height map to derive tilt information from.
	void setHeightMap(const laserapp::HeightMap *map);

	/// Tolerance (mm). Green if tilt < tolerance, yellow if < 2x, red if more.
	void setTolerance(double mm);
	double tolerance() const { return toleranceMm_; }

protected:
	void paintEvent(QPaintEvent *event) override;
	QSize sizeHint() const override { return QSize(120, 120); }
	QSize minimumSizeHint() const override { return QSize(80, 80); }

private:
	const laserapp::HeightMap *map_ = nullptr;
	double toleranceMm_ = 0.1;
};
