// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include <limits>

// ─── Snap settings ───────────────────────────────────────────────────────────

void SvgView::setSnapEnabled(bool enabled) {
	snapEnabled_ = enabled;
	for (auto *item : structuredItems_) {
		item->setSnapEnabled(enabled);
	}
}

QPointF SvgView::snapScenePoint(const QPointF &scenePos, int ignoreShapeIndex) const {
	QPointF out = scenePos;
	const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
	// Allow temporarily disabling snapping while dragging/placing.
	if (mods.testFlag(Qt::AltModifier)) {
		return out;
	}
	if (!snapEnabled_ && !snapToObjectsEnabled_) {
		return out;
	}
	// Shift: avoid point-to-point (reduces jumpiness).
	const bool allowPointToPointSnap = !mods.testFlag(Qt::ShiftModifier);
	// Ctrl: grid-only snapping (ignore objects).
	const bool allowObjectSnap = !mods.testFlag(Qt::ControlModifier);

	const qreal unitsPerPx = sceneUnitsPerPixel();
	const qreal minDist = 6.0 * unitsPerPx;
	const qreal dist = std::max(snapDistanceMm_, minDist);
	const qreal step = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
	bool snappedPointObj = false;

	bool snappedXObj = false;
	bool snappedYObj = false;
	bool snappedXGrid = false;
	bool snappedYGrid = false;

	if (snapToObjectsEnabled_ && allowObjectSnap && dist > 0.0) {
		auto forEachSnapItem = [&](const std::function<void(laserapp::IndexedItemBase *)> &fn) {
			if (!structuredItems_.isEmpty()) {
				for (auto *it : structuredItems_) {
					if (it) fn(it);
				}
				return;
			}
			const QList<QGraphicsItem *> items = scene() ? scene()->items() : QList<QGraphicsItem *>();
			for (QGraphicsItem *gi : items) {
				auto *it = dynamic_cast<laserapp::IndexedItemBase *>(gi);
				if (it) fn(it);
			}
		};
		// 1) Point-to-point snapping (snap cursor/handle to object points).
		qreal bestAbsPoint = std::numeric_limits<qreal>::infinity();
		QPointF bestPoint;
		if (allowPointToPointSnap) {
			forEachSnapItem([&](laserapp::IndexedItemBase *it) {
				if (!it) return;
				if (ignoreShapeIndex >= 0 && it->shapeIndex() == ignoreShapeIndex) return;
				if (it->isSelected()) return;
				const QRectF r = it->sceneBoundingRect();
				if (!r.isValid() || r.isEmpty()) return;
				if (!r.adjusted(-dist, -dist, dist, dist).contains(out)) return;
				const QVector<QPointF> pts = it->snapPointsScene();
				for (const QPointF &p : pts) {
					const qreal d = QLineF(out, p).length();
					if (d <= dist && d < bestAbsPoint) {
						bestAbsPoint = d;
						bestPoint = p;
					}
				}
			});
		}
		if (bestAbsPoint <= dist) {
			out = bestPoint;
			snappedPointObj = true;
			snappedXObj = true;
			snappedYObj = true;
		} else {
			qreal bestAbsDx = std::numeric_limits<qreal>::infinity();
			qreal bestAbsDy = std::numeric_limits<qreal>::infinity();
			qreal bestDx = 0.0;
			qreal bestDy = 0.0;

			forEachSnapItem([&](laserapp::IndexedItemBase *it) {
				if (!it) return;
				if (ignoreShapeIndex >= 0 && it->shapeIndex() == ignoreShapeIndex) return;
				if (it->isSelected()) return;
				const QRectF r = it->sceneBoundingRect();
				if (!r.isValid() || r.isEmpty()) return;

				const qreal xs[] = {r.left(), r.center().x(), r.right()};
				for (qreal x : xs) {
					const qreal dx = x - out.x();
					const qreal adx = std::abs(dx);
					if (adx <= dist && adx < bestAbsDx) {
						bestAbsDx = adx;
						bestDx = dx;
					}
				}

				const qreal ys[] = {r.top(), r.center().y(), r.bottom()};
				for (qreal y : ys) {
					const qreal dy = y - out.y();
					const qreal ady = std::abs(dy);
					if (ady <= dist && ady < bestAbsDy) {
						bestAbsDy = ady;
						bestDy = dy;
					}
				}
			});

			if (bestAbsDx <= dist) {
				out.setX(out.x() + bestDx);
				snappedXObj = true;
			}
			if (bestAbsDy <= dist) {
				out.setY(out.y() + bestDy);
				snappedYObj = true;
			}
		}
	}

	if (snapEnabled_) {
		if (!snappedXObj) {
			const qreal gx = qRound(out.x() / step) * step;
			snappedXGrid = (gx != out.x());
			out.setX(gx);
		}
		if (!snappedYObj) {
			const qreal gy = qRound(out.y() / step) * step;
			snappedYGrid = (gy != out.y());
			out.setY(gy);
		}
	}

	if (snapDiagnosticsEnabled_) {
		snapDiagValid_ = true;
		snapDiagIn_ = scenePos;
		snapDiagOut_ = out;
		snapDiagPointObj_ = snappedPointObj;
		snapDiagXObj_ = snappedXObj;
		snapDiagYObj_ = snappedYObj;
		snapDiagXGrid_ = snappedXGrid;
		snapDiagYGrid_ = snappedYGrid;
		// Request a repaint so the overlay stays current.
		if (viewport()) {
			viewport()->update();
		}
	}

	return out;
}

void SvgView::setSnapToObjectsEnabled(bool enabled) {
	snapToObjectsEnabled_ = enabled;
	for (auto *item : structuredItems_) {
		item->setSnapToObjectsEnabled(enabled);
	}
}

bool SvgView::isSnapToObjectsEnabled() const { return snapToObjectsEnabled_; }

void SvgView::setSnapDistanceMm(qreal distanceMm) {
	snapDistanceMm_ = (distanceMm >= 0.0) ? distanceMm : 0.0;
	for (auto *item : structuredItems_) {
		item->setSnapDistance(snapDistanceMm_);
	}
}

qreal SvgView::snapDistanceMm() const { return snapDistanceMm_; }

void SvgView::setSnapDiagnosticsEnabled(bool enabled) {
	snapDiagnosticsEnabled_ = enabled;
	snapDiagValid_ = false;
	nodeSnapDiagValid_ = false;
	rotateDiagValid_ = false;
	for (auto *item : structuredItems_) {
		if (item) {
			item->setSnapDiagnosticsEnabled(enabled);
		}
	}
	if (viewport()) {
		viewport()->update();
	}
}

bool SvgView::isSnapDiagnosticsEnabled() const { return snapDiagnosticsEnabled_; }

// ─── Grid settings ───────────────────────────────────────────────────────────

void SvgView::setGridEnabled(bool enabled) {
	gridEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isGridEnabled() const { return gridEnabled_; }

void SvgView::setGridStep(qreal stepMm) {
	gridStep_ = (stepMm > 0.0) ? stepMm : kDefaultGridStep;
	for (auto *item : structuredItems_) {
		item->setGridStep(gridStep_);
	}
	viewport()->update();
}

qreal SvgView::gridStep() const { return gridStep_; }

void SvgView::setGridColor(const QColor &color) {
	gridColor_ = color;
	viewport()->update();
}

QColor SvgView::gridColor() const { return gridColor_; }

void SvgView::setGridOpacity(int opacity) {
	gridOpacity_ = std::clamp(opacity, 0, 100);
	viewport()->update();
}

int SvgView::gridOpacity() const { return gridOpacity_; }

void SvgView::setGridGlowIntensity(int intensity) {
	gridGlowIntensity_ = std::clamp(intensity, 0, 100);
	viewport()->update();
}

int SvgView::gridGlowIntensity() const { return gridGlowIntensity_; }

void SvgView::setGridStyle(int style) {
	gridStyle_ = std::clamp(style, 0, 2);
	viewport()->update();
}

int SvgView::gridStyle() const { return gridStyle_; }

void SvgView::setCanvasBackgroundLight(bool light) {
	canvasBackgroundLight_ = light;
	viewport()->update();
}

bool SvgView::isCanvasBackgroundLight() const { return canvasBackgroundLight_; }

// ─── Kerf preview ────────────────────────────────────────────────────────────

void SvgView::setKerfPreviewEnabled(bool enabled) {
	kerfPreviewEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isKerfPreviewEnabled() const { return kerfPreviewEnabled_; }

void SvgView::setKerfSettings(double kerfWidthMm, int kerfMode) {
	kerfWidthMm_ = kerfWidthMm;
	kerfMode_ = kerfMode;
	if (kerfPreviewEnabled_) {
		viewport()->update();
	}
}

// ─── Path order ──────────────────────────────────────────────────────────────

void SvgView::setPathOrderVisible(bool visible) {
	pathOrderVisible_ = visible;
	viewport()->update();
}

bool SvgView::isPathOrderVisible() const { return pathOrderVisible_; }

// ─── Guides ──────────────────────────────────────────────────────────────────

void SvgView::setGuidesEnabled(bool enabled) {
	guidesEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isGuidesEnabled() const { return guidesEnabled_; }

void SvgView::clearGuides() {
	hGuides_.clear();
	vGuides_.clear();
	viewport()->update();
}

void SvgView::addHorizontalGuide(qreal yScene) {
	hGuides_.push_back(yScene);
	viewport()->update();
}

void SvgView::addVerticalGuide(qreal xScene) {
	vGuides_.push_back(xScene);
	viewport()->update();
}
