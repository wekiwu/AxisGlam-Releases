// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "height_map_overlay.h"
#include "height_map.h"

#include <QPainter>
#include <QtMath>

// ─── Construction ─────────────────────────────────────────────────────────────

HeightMapOverlayItem::HeightMapOverlayItem(QGraphicsItem *parent)
	: QGraphicsItem(parent)
{
	setFlag(QGraphicsItem::ItemIsSelectable, false);
	setFlag(QGraphicsItem::ItemIsMovable, false);
	setAcceptHoverEvents(false);
}

// ─── Setters ──────────────────────────────────────────────────────────────────

void HeightMapOverlayItem::setHeightMap(const laserapp::HeightMap *map) {
	map_ = map;
	update();
}

void HeightMapOverlayItem::setAreaRect(const QRectF &rect) {
	prepareGeometryChange();
	areaRect_ = rect;
	update();
}

void HeightMapOverlayItem::setOverlayOpacity(double opacity) {
	opacity_ = qBound(0.0, opacity, 1.0);
	update();
}

void HeightMapOverlayItem::setContourInterval(double interval) {
	contourInterval_ = interval;
	update();
}

void HeightMapOverlayItem::setShowLabels(bool show) {
	showLabels_ = show;
	update();
}

void HeightMapOverlayItem::setOverlayEnabled(bool enabled) {
	enabled_ = enabled;
	setVisible(enabled);
	update();
}

void HeightMapOverlayItem::invalidate() {
	update();
}

// ─── QGraphicsItem ───────────────────────────────────────────────────────────

QRectF HeightMapOverlayItem::boundingRect() const {
	return areaRect_;
}

void HeightMapOverlayItem::paint(QPainter *p,
								  const QStyleOptionGraphicsItem *,
								  QWidget *) {
	if (!enabled_ || !map_ || areaRect_.isEmpty()) return;

	const int cols = map_->cols();
	const int rows = map_->rows();
	if (cols < 2 || rows < 2) return;

	const double zMin = map_->minZ();
	const double zMax = map_->maxZ();
	const double zRange = zMax - zMin;
	if (zRange < 1e-9) return; // flat surface, nothing to visualize

	const double cellW = areaRect_.width() / (cols - 1);
	const double cellH = areaRect_.height() / (rows - 1);

	p->save();
	p->setOpacity(opacity_);

	// Draw filled cells
	for (int r = 0; r < rows - 1; ++r) {
		for (int c = 0; c < cols - 1; ++c) {
			// Average Z of four corners
			double z = 0;
			int validCount = 0;
			for (int dr = 0; dr <= 1; ++dr) {
				for (int dc = 0; dc <= 1; ++dc) {
					if (map_->isPointValid(c + dc, r + dr)) {
						z += map_->pointZ(c + dc, r + dr);
						++validCount;
					}
				}
			}
			if (validCount == 0) continue;
			z /= validCount;

			const double t = (z - zMin) / zRange;
			const QColor color = heatColor(t);

			const QRectF cellRect(
				areaRect_.x() + c * cellW,
				areaRect_.y() + r * cellH,
				cellW, cellH);

			p->fillRect(cellRect, color);
		}
	}

	// Draw contour lines
	if (contourInterval_ > 0 && zRange > contourInterval_) {
		QPen contourPen(Qt::white, 0.5);
		contourPen.setCosmetic(true);
		p->setPen(contourPen);
		p->setOpacity(opacity_ * 0.7);

		// Simple grid-based contour: draw edges between cells where Z crosses a contour level
		for (double zLevel = zMin + contourInterval_; zLevel < zMax; zLevel += contourInterval_) {
			for (int r = 0; r < rows; ++r) {
				for (int c = 0; c < cols - 1; ++c) {
					if (!map_->isPointValid(c, r) || !map_->isPointValid(c + 1, r)) continue;
					const double z0 = map_->pointZ(c, r);
					const double z1 = map_->pointZ(c + 1, r);
					if ((z0 < zLevel) != (z1 < zLevel)) {
						const double frac = (zLevel - z0) / (z1 - z0);
						const double x = areaRect_.x() + (c + frac) * cellW;
						const double y = areaRect_.y() + r * cellH;
						p->drawEllipse(QPointF(x, y), 1.0, 1.0);
					}
				}
			}
		}
	}

	// Draw numeric labels
	if (showLabels_) {
		p->setOpacity(1.0);
		QFont font;
		font.setPixelSize(8);
		p->setFont(font);
		p->setPen(Qt::white);

		for (int r = 0; r < rows; ++r) {
			for (int c = 0; c < cols; ++c) {
				if (!map_->isPointValid(c, r)) continue;
				const double z = map_->pointZ(c, r);
				const double x = areaRect_.x() + c * cellW;
				const double y = areaRect_.y() + r * cellH;
				const QString label = QString::number(z, 'f', 2);
				p->drawText(QPointF(x + 2, y - 2), label);
			}
		}
	}

	p->restore();
}

// ─── Color mapping ───────────────────────────────────────────────────────────

QColor HeightMapOverlayItem::heatColor(double t) {
	// Blue (0) -> Green (0.5) -> Red (1.0)
	t = qBound(0.0, t, 1.0);
	int r, g, b;
	if (t < 0.5) {
		const double s = t * 2.0;
		r = 0;
		g = static_cast<int>(255 * s);
		b = static_cast<int>(255 * (1.0 - s));
	} else {
		const double s = (t - 0.5) * 2.0;
		r = static_cast<int>(255 * s);
		g = static_cast<int>(255 * (1.0 - s));
		b = 0;
	}
	return QColor(r, g, b);
}
