// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "bed_level_indicator.h"
#include "height_map.h"

#include <QPainter>
#include <QtMath>

BedLevelIndicator::BedLevelIndicator(QWidget *parent)
	: QWidget(parent)
{
	setMinimumSize(80, 80);
}

void BedLevelIndicator::setHeightMap(const laserapp::HeightMap *map) {
	map_ = map;
	update();
}

void BedLevelIndicator::setTolerance(double mm) {
	toleranceMm_ = qMax(0.01, mm);
	update();
}

void BedLevelIndicator::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	const int side = qMin(width(), height());
	const QPointF center(width() / 2.0, height() / 2.0);
	const double radius = side * 0.4;

	// Background circle
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(30, 30, 30));
	p.drawEllipse(center, radius, radius);

	// Ring
	QPen ringPen(QColor(60, 60, 60), 2);
	p.setPen(ringPen);
	p.setBrush(Qt::NoBrush);
	p.drawEllipse(center, radius, radius);

	if (!map_ || map_->isEmpty()) {
		// No data - gray indicator
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(80, 80, 80));
		p.drawEllipse(center, 6, 6);
		return;
	}

	// Get plane tilt
	const auto plane = map_->fitPlane();
	const double tiltDeg = map_->tiltDeg();
	const double zRange = map_->rangeZ();

	// Determine color by tilt magnitude
	QColor bubbleColor;
	if (zRange < toleranceMm_) {
		bubbleColor = QColor(0, 200, 0); // green - level
	} else if (zRange < toleranceMm_ * 2) {
		bubbleColor = QColor(255, 200, 0); // yellow - marginal
	} else {
		bubbleColor = QColor(255, 60, 60); // red - out of tolerance
	}

	// Compute bubble position based on plane coefficients
	// plane.a = dz/dx, plane.b = dz/dy
	// Normalize to a fraction of the radius
	const double maxTiltForFullScale = toleranceMm_ * 3;
	const double normA = qBound(-1.0, (plane.a * map_->areaMm().width()) / maxTiltForFullScale, 1.0);
	const double normB = qBound(-1.0, (plane.b * map_->areaMm().height()) / maxTiltForFullScale, 1.0);

	const QPointF bubblePos(
		center.x() + normA * radius * 0.7,
		center.y() + normB * radius * 0.7);

	// Draw bubble
	p.setPen(Qt::NoPen);
	p.setBrush(bubbleColor);
	p.drawEllipse(bubblePos, 8, 8);

	// Draw crosshairs at center
	QPen crossPen(QColor(60, 60, 60), 1);
	p.setPen(crossPen);
	p.drawLine(QPointF(center.x() - radius * 0.3, center.y()),
			   QPointF(center.x() + radius * 0.3, center.y()));
	p.drawLine(QPointF(center.x(), center.y() - radius * 0.3),
			   QPointF(center.x(), center.y() + radius * 0.3));

	// Tilt text below
	p.setPen(Qt::white);
	QFont font;
	font.setPixelSize(10);
	p.setFont(font);
	const QString tiltText = QString::number(tiltDeg, 'f', 2) + QStringLiteral(" deg");
	p.drawText(QRectF(0, height() - 16, width(), 16), Qt::AlignCenter, tiltText);
}
