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

	// If this is the first camera, make it active
	if (activeId_.isEmpty())
		setActiveCamera(id);
}

void MultiCameraOverlay::removeCamera(const QString &id) {
	overlays_.remove(id);

	if (activeId_ == id) {
		activeId_ = overlays_.isEmpty() ? QString() : overlays_.begin().key();
		if (!activeId_.isEmpty())
			pushToView(activeId_);
		else if (view_)
			view_->setCameraOverlayEnabled(false);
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
	if (id == activeId_ && it->enabled)
		pushToView(id);
}

void MultiCameraOverlay::setTransform(const QString &id, const QTransform &t) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->transform = t;
	if (id == activeId_ && it->enabled)
		pushToView(id);
}

void MultiCameraOverlay::setEnabled(const QString &id, bool enabled) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->enabled = enabled;
	if (id == activeId_) {
		if (view_) view_->setCameraOverlayEnabled(enabled);
		if (enabled) pushToView(id);
	}
}

void MultiCameraOverlay::setOpacity(const QString &id, double opacity) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->opacity = opacity;
	if (id == activeId_ && view_)
		view_->setCameraOverlayOpacity(opacity);
}

void MultiCameraOverlay::setEditable(const QString &id, bool editable) {
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	it->editable = editable;
	if (id == activeId_ && view_)
		view_->setCameraOverlayEditable(editable);
}

bool MultiCameraOverlay::hasCamera(const QString &id) const {
	return overlays_.contains(id);
}

// ─── Internal ─────────────────────────────────────────────────────────────────

void MultiCameraOverlay::pushToView(const QString &id) {
	if (!view_) return;
	auto it = overlays_.find(id);
	if (it == overlays_.end()) return;
	const auto &st = it.value();

	view_->setCameraOverlayEnabled(st.enabled);
	view_->setCameraOverlayOpacity(st.opacity);
	view_->setCameraOverlayEditable(st.editable);
	if (!st.image.isNull())
		view_->setCameraOverlayImage(st.image);
	if (!st.transform.isIdentity())
		view_->setCameraOverlayImageToSceneTransform(st.transform);
}
