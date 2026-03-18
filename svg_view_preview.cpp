// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "image_item.h"

// ─── External preview paths ──────────────────────────────────────────────────

void SvgView::setExternalPreviewPath(const QPainterPath &path, const QColor &color) {
	if (path.isEmpty()) {
		setExternalPreviewPaths(QVector<QPainterPath>(), QVector<QColor>());
		return;
	}
	setExternalPreviewPaths(QVector<QPainterPath>{path}, QVector<QColor>{color});
}

void SvgView::setExternalPreviewPaths(const QVector<QPainterPath> &paths, const QVector<QColor> &colors) {
	// Backwards-compatible: create a global (owner==nullptr) filled preview.
	setExternalPreview(nullptr, QString(), paths, colors, true);
}

void SvgView::clearExternalPreview() {
	clearExternalPreview(nullptr, QString());
}

// Ensure we are connected to the owner's destroyed() signal once so we auto-clear.
static void ensureOwnerConnectionHelper(SvgView *view, QObject *owner) {
	if (!owner) return;
	// Use a property on the owner to avoid duplicates of the same connection.
	const char *prop = "_svg_view_preview_connected";
	if (owner->property(prop).toBool()) return;
	QObject::connect(owner, &QObject::destroyed, view, [view, owner]() {
		view->clearExternalPreview(owner, QString());
	});
	owner->setProperty(prop, true);
}

void SvgView::setExternalPreview(QObject *owner, const QString &id, const QVector<QPainterPath> &paths, const QVector<QColor> &colors, bool fill) {
	// Replace existing preview for owner/id.
	clearExternalPreview(owner, id);
	if (paths.isEmpty()) return;

	ensureOwnerConnectionHelper(this, owner);

	QVector<QGraphicsPathItem*> items;
	const int n = paths.size();
	for (int i = 0; i < n; ++i) {
		if (paths[i].isEmpty()) continue;
		auto *it = new QGraphicsPathItem();
		QColor c = (i < colors.size()) ? colors[i] : QColor(0, 200, 220);
		if (c.alpha() == 255) c.setAlpha(200);
		QPen pen(c, 0.0, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
		pen.setCosmetic(true);
		it->setPen(pen);
		if (fill) {
			QColor fillCol = c;
			fillCol.setAlpha(qMin(80, c.alpha()));
			it->setBrush(QBrush(fillCol));
		} else {
			it->setBrush(Qt::NoBrush);
		}
		it->setPath(paths[i]);
		it->setZValue(1e9 - 2);
		it->setVisible(externalPreviewsVisible_);
		scene_.addItem(it);
		items.push_back(it);
	}
	externalPreviewsByOwner_[owner][id] = items;
	viewport()->update();
}

void SvgView::clearExternalPreview(QObject *owner, const QString &id) {
	if (!owner) {
		// clear across all owners if id is empty; otherwise clear matching id for all owners
		if (id.isEmpty()) {
			// clear everything
			for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
				for (auto &vec : itOwner.value()) {
					for (QGraphicsPathItem *it : vec) {
						if (it) {
							scene_.removeItem(it);
							delete it;
						}
					}
				}
			}
			externalPreviewsByOwner_.clear();
		} else {
			// clear id across all owners
			for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
				if (itOwner.value().contains(id)) {
					for (QGraphicsPathItem *it : itOwner.value()[id]) {
						if (it) { scene_.removeItem(it); delete it; }
					}
					itOwner.value().remove(id);
				}
			}
		}
		viewport()->update();
		return;
	}

	if (!externalPreviewsByOwner_.contains(owner)) return;
	if (id.isEmpty()) {
		// clear all ids for this owner
		auto &m = externalPreviewsByOwner_[owner];
		for (auto &vec : m) {
			for (QGraphicsPathItem *it : vec) {
				if (it) { scene_.removeItem(it); delete it; }
			}
		}
		externalPreviewsByOwner_.remove(owner);
		viewport()->update();
		return;
	}

	if (!externalPreviewsByOwner_[owner].contains(id)) return;
	for (QGraphicsPathItem *it : externalPreviewsByOwner_[owner][id]) {
		if (it) { scene_.removeItem(it); delete it; }
	}
	externalPreviewsByOwner_[owner].remove(id);
	if (externalPreviewsByOwner_[owner].isEmpty()) externalPreviewsByOwner_.remove(owner);
	viewport()->update();
}

void SvgView::clearAllExternalPreviews() {
	clearExternalPreview(nullptr, QString());
}

void SvgView::setExternalPreviewsVisible(bool visible) {
	if (externalPreviewsVisible_ == visible) return;
	externalPreviewsVisible_ = visible;
	if (externalPreview_) externalPreview_->setVisible(visible);
	for (QGraphicsPathItem *it : externalPreviewItems_) if (it) it->setVisible(visible);
	for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
		for (auto itId = itOwner->begin(); itId != itOwner->end(); ++itId) {
			for (QGraphicsPathItem *item : itId.value()) if (item) item->setVisible(visible);
		}
	}
	viewport()->update();
}

bool SvgView::externalPreviewsVisible() const { return externalPreviewsVisible_; }

// ─── Dead debug overlay stubs ────────────────────────────────────────────────

void SvgView::setImportDebugOverlayRects(const QVector<QRectF> &, const QVector<QString> &) {
	// Disabled: debug visualization no longer needed.
}

void SvgView::clearImportDebugOverlay() {
	// Disabled: debug visualization no longer needed.
}

// ─── Selection query helpers ─────────────────────────────────────────────────

bool SvgView::selectedBounds(QRectF &outBounds) const {
	return selectionShapeBounds(outBounds);
}

bool SvgView::selectionShapeBounds(QRectF &outBounds) const {
	QRectF bounds;
	bool any = false;
	for (auto *item : structuredItems_) {
		if (!item || !item->isSelected()) {
			continue;
		}
		QRectF b;
		// For images, prefer the content rect (no visual padding).
		if (auto *img = dynamic_cast<laserapp::ImageItem *>(item)) {
			b = img->sceneContentBoundingRect();
		} else {
			b = item->mapToScene(item->shape()).boundingRect();
			// Fallback for items whose shape() may be empty.
			if (!b.isValid() || b.isEmpty()) {
				b = item->sceneBoundingRect();
			}
		}
		if (!b.isValid() || b.isEmpty()) continue;
		bounds = any ? (bounds | b) : b;
		any = true;
	}
	if (!any || !bounds.isValid() || bounds.isEmpty()) {
		return false;
	}
	outBounds = bounds;
	return true;
}

QVector<QPair<SvgView::TransformHandle, QPointF>> SvgView::handlePointsForBounds(const QRectF &bounds) const {
	const QPointF tl = bounds.topLeft();
	const QPointF tr = bounds.topRight();
	const QPointF bl = bounds.bottomLeft();
	const QPointF br = bounds.bottomRight();
	const QPointF tc(bounds.center().x(), bounds.top());
	const QPointF bc(bounds.center().x(), bounds.bottom());
	const QPointF lc(bounds.left(), bounds.center().y());
	const QPointF rc(bounds.right(), bounds.center().y());
	const qreal rotOffsetPx = 24.0;
	const QPointF rot = tc + QPointF(0, -rotOffsetPx * sceneUnitsPerPixel());
	return {
		{TransformHandle::TopLeft, tl},
		{TransformHandle::Top, tc},
		{TransformHandle::TopRight, tr},
		{TransformHandle::Right, rc},
		{TransformHandle::BottomRight, br},
		{TransformHandle::Bottom, bc},
		{TransformHandle::BottomLeft, bl},
		{TransformHandle::Left, lc},
		{TransformHandle::Rotate, rot},
	};
}

laserapp::TextItem *SvgView::selectedSingleTextItem(int &outShapeIndex) const {
	outShapeIndex = -1;
	laserapp::TextItem *txt = nullptr;
	int selectedCount = 0;
	for (auto *item : structuredItems_) {
		if (!item || !item->isSelected()) {
			continue;
		}
		selectedCount++;
		if (selectedCount > 1) {
			return nullptr;
		}
		txt = dynamic_cast<laserapp::TextItem *>(item);
		if (!txt) {
			return nullptr;
		}
		outShapeIndex = item->shapeIndex();
	}
	return (selectedCount == 1) ? txt : nullptr;
}

bool SvgView::selectedTextAndCircle(int &outTextIndex, int &outCircleIndex) const {
	outTextIndex = -1;
	outCircleIndex = -1;
	QVector<int> sel = selectedShapeIndices();
	if (sel.size() != 2) {
		return false;
	}
	const int a = sel[0];
	const int b = sel[1];
	if (a < 0 || b < 0 || a >= structuredTypes_.size() || b >= structuredTypes_.size()) {
		return false;
	}
	auto isCircleLike = [](laserapp::SvgShapeType t) {
		return t == laserapp::SvgShapeType::Circle || t == laserapp::SvgShapeType::Ellipse;
	};
	const auto ta = structuredTypes_[a];
	const auto tb = structuredTypes_[b];
	if (ta == laserapp::SvgShapeType::Text && isCircleLike(tb)) {
		outTextIndex = a;
		outCircleIndex = b;
		return true;
	}
	if (tb == laserapp::SvgShapeType::Text && isCircleLike(ta)) {
		outTextIndex = b;
		outCircleIndex = a;
		return true;
	}
	return false;
}

QPointF SvgView::textBendHandleScenePoint(const laserapp::TextItem *item) const {
	if (!item) {
		return QPointF();
	}
	int textIdx = -1;
	int circleIdx = -1;
	if (selectedTextAndCircle(textIdx, circleIdx) && textIdx == item->shapeIndex()) {
		if (circleIdx >= 0 && circleIdx < structuredItems_.size() && structuredItems_[circleIdx]) {
			const QRectF b = structuredItems_[circleIdx]->mapToScene(structuredItems_[circleIdx]->shape()).boundingRect();
			return b.center();
		}
	}
	const qreal px = sceneUnitsPerPixel();
	const QPointF baselineLocal = item->baselineLocal();
	const QPointF baselineScene = item->mapToScene(baselineLocal);
	if (item->hasArcCenterLocal()) {
		return item->mapToScene(item->arcCenterLocal());
	}
	const double r = item->arcRadiusLocal();
	if (!qFuzzyIsNull(r)) {
		return item->mapToScene(baselineLocal + QPointF(0.0, r));
	}
	// Default handle position when unbent: below baseline so dragging can introduce curvature.
	return baselineScene + QPointF(0.0, 30.0 * px);
}

// ─── Enqueue / deferred image conversion ─────────────────────────────────────

void SvgView::enqueueFullImageForConversion(QObject *item) {
	// Disabled: automatic full-pixmap conversion has been unstable for some images.
	return;
	if (!item) return;
	auto *it = dynamic_cast<laserapp::ImageItem *>(item);
	if (!it) return;
	for (const QPointer<laserapp::ImageItem> &qp : pendingFullImageQueue_) {
		if (qp.data() == it) {
			return;
		}
	}
	if (!it->hasStoredFullImage() || it->isConvertingFullPixmap()) {
		return;
	}
	pendingFullImageQueue_.enqueue(it);
	if (!pendingFullImageTimer_.isActive()) pendingFullImageTimer_.start();
}

// ─── Job bounds overlay ──────────────────────────────────────────────────────

void SvgView::setJobBoundsRect(const QRectF &rectMm) {
	if (!jobBoundsOverlay_) {
		return;
	}
	if (!rectMm.isValid() || rectMm.isEmpty()) {
		jobBoundsOverlay_->setVisible(false);
		return;
	}
	jobBoundsOverlay_->setRect(rectMm.normalized());
	{
		QColor c = palette().color(QPalette::Highlight);
		c.setAlpha(200);
		QPen p(c);
		p.setCosmetic(true);
		p.setWidthF(1.0);
		p.setStyle(Qt::DashLine);
		jobBoundsOverlay_->setPen(p);
	}
	jobBoundsOverlay_->setVisible(true);
}

void SvgView::clearJobBoundsRect() {
	if (!jobBoundsOverlay_) {
		return;
	}
	jobBoundsOverlay_->setVisible(false);
}
