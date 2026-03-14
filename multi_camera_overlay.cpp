// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "multi_camera_overlay.h"
#include "svg_view.h"

// ─── Construction ─────────────────────────────────────────────────────────────

MultiCameraOverlay::MultiCameraOverlay(SvgView *view)
	: view_(view)
{
}

// ─── Camera management ────────────────────────────────────────────────────────

void MultiCameraOverlay::addCamera(const QString &id) {
	if (overlays_.contains(id)) return;
	overlays_.insert(id, OverlayState{});

	if (view_)
		view_->addCameraOverlaySlot(id);

	// If this is the first camera, make it active
	if (activeId_.isEmpty())
		setActiveCamera(id);
}

void MultiCameraOverlay::removeCamera(const QString &id) {
	overlays_.remove(id);

	if (view_)
		view_->removeCameraOverlaySlot(id);

	if (activeId_ == id) {
		activeId_ = overlays_.isEmpty() ? QString() : overlays_.begin().key();
	}
}

void MultiCameraOverlay::setActiveCamera(const QString &id) {
	if (!overlays_.contains(id)) return;
	activeId_ = id;
	pushToView(id);
}

// ─── Per-camera state ─────────────────────────────────────────────────────────

void MultiCameraOverlay::setImage(const QString &id, const QImage &image) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->image = image;
	if (it->enabled && view_)
		view_->setCameraOverlaySlotImage(id, image);
}

void MultiCameraOverlay::setTransform(const QString &id, const QTransform &t) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->transform = t;
	if (it->enabled && view_)
		view_->setCameraOverlaySlotTransform(id, t);
}

void MultiCameraOverlay::setEnabled(const QString &id, bool enabled) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->enabled = enabled;
	if (view_) {
		view_->setCameraOverlaySlotEnabled(id, enabled);
		if (enabled && !it->image.isNull())
			view_->setCameraOverlaySlotImage(id, it->image);
	}
}

void MultiCameraOverlay::setOpacity(const QString &id, double opacity) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->opacity = opacity;
	if (view_)
		view_->setCameraOverlaySlotOpacity(id, opacity);
}

void MultiCameraOverlay::setEditable(const QString &id, bool editable) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->editable = editable;
	if (view_)
		view_->setCameraOverlaySlotEditable(id, editable);
}

bool MultiCameraOverlay::hasCamera(const QString &id) const {
	return overlays_.contains(id);
}

// ─── Internal ─────────────────────────────────────────────────────────────────

void MultiCameraOverlay::pushToView(const QString &id) {
	// pushToView is kept for setActiveCamera() backward-compat callers.
	// The named-slot API handles per-camera updates directly in the setXxx methods.
	if (!view_) return;
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	const auto &st = it.value();

	view_->setCameraOverlaySlotEnabled(id, st.enabled);
	view_->setCameraOverlaySlotOpacity(id, st.opacity);
	view_->setCameraOverlaySlotEditable(id, st.editable);
	if (!st.image.isNull())
		view_->setCameraOverlaySlotImage(id, st.image);
	if (!st.transform.isIdentity())
		view_->setCameraOverlaySlotTransform(id, st.transform);
}
