// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "camera_overlay_item.h"
#include "svg_image_utils.h"

#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QCursor>
#include <algorithm>

CameraOverlayItem::CameraOverlayItem(SvgView *owner) : owner_(owner) {}

void CameraOverlayItem::setEnabled(bool enabled) {
	enabled_ = enabled;
	setVisible(enabled_);
	update();
}

bool CameraOverlayItem::isEnabled() const { return enabled_; }

void CameraOverlayItem::setEditable(bool editable) {
	editable_ = editable;
	setAcceptedMouseButtons(editable_ ? Qt::LeftButton : Qt::NoButton);
	setAcceptHoverEvents(editable_);
	update();
}

bool CameraOverlayItem::isEditable() const { return editable_; }

void CameraOverlayItem::setOpacity(double opacity) {
	opacity_ = std::clamp(opacity, 0.0, 1.0);
	update();
}

double CameraOverlayItem::opacity() const { return opacity_; }

void CameraOverlayItem::setImage(const QImage &img) {
	prepareGeometryChange();
	image_ = img;
	update();
}

const QImage &CameraOverlayItem::image() const { return image_; }

QRectF CameraOverlayItem::boundingRect() const {
	if (image_.isNull()) return QRectF();
	return QRectF(0.0, 0.0, image_.width(), image_.height());
}

void CameraOverlayItem::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) {
	if (!enabled_ || image_.isNull()) return;
	p->save();
	p->setOpacity(opacity_);
	p->drawImage(QPointF(0, 0), image_);
	if (editable_) {
		QPen pen(QColor(255, 255, 0, 200));
		pen.setWidthF(0.0);
		p->setPen(pen);
		p->setBrush(Qt::NoBrush);
		p->drawRect(boundingRect());
	}
	p->restore();
}

void CameraOverlayItem::mousePressEvent(QGraphicsSceneMouseEvent *e) {
	if (!editable_ || image_.isNull()) {
		e->ignore();
		return;
	}
	qreal s = 1.0;
	if (!svg_image_utils::isUniformScaleTranslateOnly(transform(), &s)) {
		e->ignore();
		return;
	}
	mode_ = hitTest(e->pos());
	if (mode_ == Mode::None) {
		e->ignore();
		return;
	}
	pressScenePos_ = e->scenePos();
	pressTransform_ = transform();
	pressScale_ = s;
	if (mode_ != Mode::Move) {
		initResizeAnchors();
	}
	e->accept();
}

void CameraOverlayItem::mouseMoveEvent(QGraphicsSceneMouseEvent *e) {
	if (!editable_ || mode_ == Mode::None || image_.isNull()) {
		e->ignore();
		return;
	}
	if (mode_ == Mode::Move) {
		const QPointF delta = e->scenePos() - pressScenePos_;
		QTransform t = pressTransform_;
		t.translate(delta.x(), delta.y());
		setTransform(t);
		update();
		e->accept();
		return;
	}

	const QPointF mouse = e->scenePos();
	const QPointF v = mouse - anchorScene_;
	const qreal lx = dragLocal_.x() - anchorLocal_.x();
	const qreal ly = dragLocal_.y() - anchorLocal_.y();
	if (std::abs(lx) < 1e-9 || std::abs(ly) < 1e-9) {
		e->ignore();
		return;
	}
	const qreal sx = v.x() / lx;
	const qreal sy = v.y() / ly;
	qreal newScale = (std::abs(sx) > std::abs(sy)) ? sx : sy;
	const qreal minScale = 0.001;
	if (newScale < minScale) newScale = minScale;

	QTransform t;
	t.translate(anchorScene_.x() - newScale * anchorLocal_.x(), anchorScene_.y() - newScale * anchorLocal_.y());
	t.scale(newScale, newScale);
	setTransform(t);
	update();
	e->accept();
}

void CameraOverlayItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *e) {
	mode_ = Mode::None;
	unsetCursor();
	e->accept();
}

qreal CameraOverlayItem::handleSizeLocalPx(qreal scale) {
	const qreal handleScreenPx = 10.0;
	return handleScreenPx / std::max<qreal>(scale, 1e-6);
}

CameraOverlayItem::Mode CameraOverlayItem::hitTest(const QPointF &posLocal) const {
	if (image_.isNull()) return Mode::None;
	qreal s = 1.0;
	if (!svg_image_utils::isUniformScaleTranslateOnly(transform(), &s)) return Mode::None;
	const QRectF r = boundingRect();
	const qreal hs = handleSizeLocalPx(s);
	const QRectF tl(r.left() - hs, r.top() - hs, 2 * hs, 2 * hs);
	const QRectF tr(r.right() - hs, r.top() - hs, 2 * hs, 2 * hs);
	const QRectF br(r.right() - hs, r.bottom() - hs, 2 * hs, 2 * hs);
	const QRectF bl(r.left() - hs, r.bottom() - hs, 2 * hs, 2 * hs);
	if (tl.contains(posLocal)) return Mode::ResizeTL;
	if (tr.contains(posLocal)) return Mode::ResizeTR;
	if (br.contains(posLocal)) return Mode::ResizeBR;
	if (bl.contains(posLocal)) return Mode::ResizeBL;
	if (r.contains(posLocal)) return Mode::Move;
	return Mode::None;
}

void CameraOverlayItem::initResizeAnchors() {
	const QRectF r = boundingRect();
	const QPointF tl(r.left(), r.top());
	const QPointF tr(r.right(), r.top());
	const QPointF br(r.right(), r.bottom());
	const QPointF bl(r.left(), r.bottom());
	switch (mode_) {
		case Mode::ResizeTL:
			anchorLocal_ = br;
			dragLocal_ = tl;
			break;
		case Mode::ResizeTR:
			anchorLocal_ = bl;
			dragLocal_ = tr;
			break;
		case Mode::ResizeBR:
			anchorLocal_ = tl;
			dragLocal_ = br;
			break;
		case Mode::ResizeBL:
			anchorLocal_ = tr;
			dragLocal_ = bl;
			break;
		default:
			anchorLocal_ = tl;
			dragLocal_ = br;
			break;
	}
	anchorScene_ = mapToScene(anchorLocal_);
}