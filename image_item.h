// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "shape_item.h"     // IndexedItemBase base class
#include "data_uri_utils.h"  // cacheImageToFileUrl

#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtGui/QImage>
#include <QtGui/QPixmap>
#include <QtGui/QPainterPath>
#include <QtWidgets/QGraphicsSceneContextMenuEvent>
#include <QtWidgets/QGraphicsSceneMouseEvent>

#include <atomic>
#include <functional>

// Helper defined in svg_view.cpp — provide a forward declaration so image items
// can call the same auto-clear algorithm without creating include cycles.
QImage autoClearBackground(QImage img);

namespace laserapp {

class ImageItem final : public IndexedItemBase {
public:
	// Called when the underlying image href should be updated (shapeIndex, newHref)
	std::function<void(int, const QString&)> onHrefEdited;

	ImageItem(int shapeIndex,
			  const QPixmap &pixmap,
			  const QRectF &rect,
			  const QPointF &initialTranslate,
			  bool hasClipPath = false,
			  const QPainterPath &clipPath = QPainterPath());

	void setCrop(bool enabled, const QRectF &cropRect01) {
		cropEnabled_ = enabled;
		cropRect01_ = cropRect01;
		update();
	}

	void setCropEditMode(bool enabled) {
		cropEditMode_ = enabled;
		update();
	}

	void setCropAspectLock(double aspectWOverH) {
		cropAspect_ = aspectWOverH;
		update();
	}

	QRectF rectLocal() const { return rect_; }
	void setRectLocal(const QRectF &r) {
		prepareGeometryChange();
		rect_ = r.normalized();
		update();
	}

	std::function<void(int, QRectF)> onCropChanged;

	void setPixmap(const QPixmap &pm);

	// Set a quick preview pixmap and retain the full-resolution image for
	// on-demand full-pixmap creation. This avoids doing a large QPixmap
	// upload during import which can block the UI.
	// When skipAutoClear is true, skip automatic background clearing (for imported photos).
	void setPreviewAndFullImage(const QPixmap &preview, const QImage &fullImage, bool skipAutoClear = false);

	// Query helpers for external callers to avoid races when enqueueing.
	bool hasStoredFullImage() const { return hasFullImage_; }
	bool isConvertingFullPixmap() const { return convertingFullPixmap_.load(); }

	// Create the full QPixmap from the retained QImage and apply it.
	// This must be called on the GUI thread.
	void requestFullPixmap();

	QRectF boundingRect() const override {
		QRectF r;
		if (cropEnabled_ && !cropEditMode_) {
			r = cropBoxRectLocal();
		} else {
			r = rect_;
		}
		const qreal pad = 8.0;
		r.adjust(-pad, -pad, pad, pad);
		return r;
	}

	// Return the item's content rect (without visual padding) in scene coordinates.
	QRectF sceneContentBoundingRect() const {
		if (cropEnabled_ && !cropEditMode_) {
			return mapToScene(cropBoxRectLocal()).boundingRect();
		}
		return mapToScene(rect_).boundingRect();
	}

protected:
	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override {
		if (change == QGraphicsItem::ItemPositionChange) {
			return value;
		}
		return IndexedItemBase::itemChange(change, value);
	}

	void appendSnapPointsLocal(QVector<QPointF> &outLocal) const override {
		const QRectF r = rect_.normalized();
		if (!r.isValid() || r.isEmpty()) {
			return;
		}
		outLocal.push_back(r.topLeft());
		outLocal.push_back(r.topRight());
		outLocal.push_back(r.bottomLeft());
		outLocal.push_back(r.bottomRight());
		outLocal.push_back(QPointF(r.center().x(), r.top()));
		outLocal.push_back(QPointF(r.center().x(), r.bottom()));
		outLocal.push_back(QPointF(r.left(), r.center().y()));
		outLocal.push_back(QPointF(r.right(), r.center().y()));
		outLocal.push_back(r.center());
	}

	void onDoubleClick() override {
		requestFullPixmap();
	}

	void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
	void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
	void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
	void wheelEvent(QGraphicsSceneWheelEvent *event) override;

private:
	enum class Handle {
		None,
		Left,
		Right,
		Top,
		Bottom,
		TopLeft,
		TopRight,
		BottomLeft,
		BottomRight,
	};

	QRectF cropBoxRectLocal() const {
		QRectF r01 = cropRect01_.normalized();
		r01.setWidth(std::clamp(r01.width(), 1e-6, 1.0));
		r01.setHeight(std::clamp(r01.height(), 1e-6, 1.0));
		r01.setX(std::clamp(r01.x(), 0.0, 1.0 - r01.width()));
		r01.setY(std::clamp(r01.y(), 0.0, 1.0 - r01.height()));
		return QRectF(
			rect_.left() + r01.x() * rect_.width(),
			rect_.top() + r01.y() * rect_.height(),
			r01.width() * rect_.width(),
			r01.height() * rect_.height());
	}

	void scheduleCropCommit(int delayMs) {
		if (!cropEditMode_) return;
		if (!cropDirty_) return;
		cropCommitTimer_.start(std::max(0, delayMs));
	}

	void commitCropIfDirty();

	QPixmap pixmap_;
	QImage fullImage_;
	bool hasFullImage_ = false;
	QRectF rect_;
	bool hasClipPath_ = false;
	QPainterPath clipPath_;
	bool cropEnabled_ = false;
	QRectF cropRect01_ = QRectF(0.0, 0.0, 1.0, 1.0);
	bool cropEditMode_ = false;
	double cropAspect_ = 0.0; // w/h, 0 => free
	bool cropDragging_ = false;
	bool cropResizing_ = false;
	Handle activeHandle_ = Handle::None;
	bool cropDirty_ = false;
	QPointF cropStartLocal_{0, 0};
	QRectF cropStartRect01_;
	QTimer cropCommitTimer_;

	// Badge for indicating retained full-resolution image (on-demand mode)
	QTimer badgeFlashTimer_;
	double badgeAlpha_ = 1.0;
	int badgeFlashStep_ = 0;

	// Prevent concurrent full-pixmap conversions on the GUI thread.
	std::atomic<bool> convertingFullPixmap_ { false };
	// Used to track when the first paint after a pixmap change occurs (for diagnostics).
	mutable std::atomic<bool> firstPaintPending_ { false };
};

} // namespace laserapp
