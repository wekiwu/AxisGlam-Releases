// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QMap>
#include <QImage>
#include <QString>
#include <QTransform>

class SvgView;
class CameraOverlayItem;

/// Manages multiple camera overlays on the SvgView canvas.
///
/// Each registered camera source gets its own CameraOverlayItem with
/// independent image, transform, opacity, and z-order.
///
/// This class uses the existing single-overlay API on SvgView as a
/// fallback for the active (selected) camera. A full multi-overlay
/// implementation can extend SvgView later to support multiple items
/// natively.
class MultiCameraOverlay {
public:
	explicit MultiCameraOverlay(SvgView *view);
	~MultiCameraOverlay() = default;

	/// Add an overlay slot for a camera source.
	void addCamera(const QString &id);

	/// Remove the overlay for the given source.
	void removeCamera(const QString &id);

	/// Set the active camera (the one whose overlay is shown via SvgView).
	void setActiveCamera(const QString &id);
	QString activeCamera() const { return activeId_; }

	/// Update the frame for a camera.
	void setImage(const QString &id, const QImage &image);

	/// Update the image-to-scene transform for a camera.
	void setTransform(const QString &id, const QTransform &t);

	/// Set the overlay enabled state.
	void setEnabled(const QString &id, bool enabled);

	/// Set the overlay opacity (0.0 - 1.0).
	void setOpacity(const QString &id, double opacity);

	/// Set editability.
	void setEditable(const QString &id, bool editable);

	/// Returns true if the given camera has an overlay slot.
	bool hasCamera(const QString &id) const;

private:
	void pushToView(const QString &id);

	struct OverlayState {
		QImage image;
		QTransform transform;
		double opacity = 0.60;
		bool enabled = false;
		bool editable = false;
	};

	SvgView *view_ = nullptr;
	QMap<QString, OverlayState> overlays_;
	QString activeId_;
};
