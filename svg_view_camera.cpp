// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "camera_overlay_item.h"
#include "height_map_overlay.h"
#include "svg_image_utils.h"

// ─── Legacy camera overlay ───────────────────────────────────────────────────

void SvgView::setCameraOverlayEnabled(bool enabled) {
	cameraOverlayEnabled_ = enabled;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setEnabled(cameraOverlayEnabled_);
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_);
	}
	updateSceneRectForOverlay();
	// Camera overlay is drawn in drawBackground(). With CacheBackground enabled, QGraphicsView
	// may reuse a cached background pixmap and never repaint the overlay as new frames arrive.
	// Disable background caching while the live overlay is enabled.
	setCacheMode(cameraOverlayEnabled_ ? QGraphicsView::CacheNone : QGraphicsView::CacheBackground);
	viewport()->update();
}

bool SvgView::isCameraOverlayEnabled() const { return cameraOverlayEnabled_; }

void SvgView::setCameraOverlayEditable(bool editable) {
	cameraOverlayEditable_ = editable;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_);
	}
	updateSceneRectForOverlay();
}

void SvgView::setCameraOverlayImage(const QImage &image) {
	cameraOverlayImage_ = image;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setImage(cameraOverlayImage_);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

void SvgView::clearCameraOverlayImage() {
	cameraOverlayImage_ = QImage();
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setImage(cameraOverlayImage_);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

void SvgView::setCameraOverlayImageToSceneTransform(const QTransform &imageToScene) {
	cameraOverlayImageToScene_ = imageToScene;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setTransform(cameraOverlayImageToScene_);
		// Only allow drag/resize for simple unregistered transforms.
		qreal s = 1.0;
		const bool simple = svg_image_utils::isUniformScaleTranslateOnly(cameraOverlayImageToScene_, &s);
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_ && simple);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

QTransform SvgView::cameraOverlayImageToSceneTransform() const { return cameraOverlayImageToScene_; }

void SvgView::setCameraOverlayOpacity(double opacity) {
	cameraOverlayOpacity_ = std::clamp(opacity, 0.0, 1.0);
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setOpacity(cameraOverlayOpacity_);
		cameraOverlayItem_->update();
	}
	viewport()->update();
}

double SvgView::cameraOverlayOpacity() const { return cameraOverlayOpacity_; }

// ─── Named multi-camera overlay slots ────────────────────────────────────────

void SvgView::addCameraOverlaySlot(const QString &id) {
	if (namedCameraOverlayItems_.contains(id)) return;
	auto *item = new CameraOverlayItem(this);
	// Stagger z-values slightly so overlapping cameras stay deterministically ordered.
	item->setZValue(-1e8 + 1.0 + namedCameraOverlayItems_.size());
	item->setVisible(false);
	scene_.addItem(item);
	namedCameraOverlayItems_.insert(id, item);
}

void SvgView::removeCameraOverlaySlot(const QString &id) {
	auto it = namedCameraOverlayItems_.find(id);
	if (it == namedCameraOverlayItems_.end()) return;
	scene_.removeItem(it.value());
	delete it.value();
	namedCameraOverlayItems_.erase(it);
	viewport()->update();
}

void SvgView::setCameraOverlaySlotImage(const QString &id, const QImage &image) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setImage(image);
	viewport()->update();
}

void SvgView::setCameraOverlaySlotTransform(const QString &id, const QTransform &imageToScene) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setTransform(imageToScene);
}

void SvgView::setCameraOverlaySlotEnabled(const QString &id, bool enabled) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setEnabled(enabled);
	if (enabled) {
		// Disable background caching while any overlay is live.
		setCacheMode(QGraphicsView::CacheNone);
	} else {
		// Only re-enable cache if neither the legacy overlay nor any named overlay is active.
		bool anyActive = cameraOverlayEnabled_;
		if (!anyActive) {
			for (auto *it : namedCameraOverlayItems_) {
				if (it && it->isEnabled()) { anyActive = true; break; }
			}
		}
		if (!anyActive) setCacheMode(QGraphicsView::CacheBackground);
	}
	viewport()->update();
}

void SvgView::setCameraOverlaySlotOpacity(const QString &id, double opacity) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setOpacity(opacity);
	item->update();
}

void SvgView::setCameraOverlaySlotEditable(const QString &id, bool editable) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setEditable(editable);
}

bool SvgView::hasCameraOverlaySlot(const QString &id) const {
	return namedCameraOverlayItems_.contains(id);
}

QTransform SvgView::cameraOverlaySlotTransform(const QString &id) const {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	return item ? item->transform() : QTransform();
}

// ─── Height-map overlay ──────────────────────────────────────────────────────

void SvgView::setHeightMapOverlay(HeightMapOverlayItem *item) {
	if (heightMapOverlayItem_ == item) return;
	clearHeightMapOverlay();
	heightMapOverlayItem_ = item;
	if (heightMapOverlayItem_ && scene()) {
		scene()->addItem(heightMapOverlayItem_);
		heightMapOverlayItem_->setZValue(900); // Above shapes, below camera overlay
	}
}

HeightMapOverlayItem *SvgView::heightMapOverlay() const {
	return heightMapOverlayItem_;
}

void SvgView::clearHeightMapOverlay() {
	if (heightMapOverlayItem_ && scene()) {
		scene()->removeItem(heightMapOverlayItem_);
		delete heightMapOverlayItem_;
		heightMapOverlayItem_ = nullptr;
	}
}

// ─── Scene rect / overlay transform callback ────────────────────────────────

void SvgView::updateSceneRectForOverlay() {
	QRectF r = workAreaRect_;

	// Always add generous pan margins so the user can scroll past the work area
	// edges. This makes it easy to place objects near boundaries and inspect them.
	const qreal panMargin = std::max(r.width(), r.height()) * 0.5;
	r.adjust(-panMargin, -panMargin, panMargin, panMargin);

	if (cameraOverlayEnabled_ && cameraOverlayEditable_ && cameraOverlayItem_
		&& !cameraOverlayImage_.isNull()) {
		const QRectF overlayScene = cameraOverlayItem_->mapToScene(
			cameraOverlayItem_->boundingRect()).boundingRect();
		if (overlayScene.isValid() && !overlayScene.isEmpty()) {
			r = r.united(overlayScene);
			// Add margin so handles remain reachable.
			const qreal m = 50.0;
			r.adjust(-m, -m, m, m);
		}
	}
	if (!r.isValid() || r.isEmpty()) {
		r = QRectF(0, 0, 1, 1);
	}
	scene_.setSceneRect(r);
}

void SvgView::onCameraOverlayItemTransformChanged() {
	if (cameraOverlayItem_) {
		cameraOverlayImageToScene_ = cameraOverlayItem_->transform();
	}
	updateSceneRectForOverlay();
}
