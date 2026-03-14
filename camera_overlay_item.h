// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QGraphicsItem>
#include <QImage>
#include <QTransform>
#include <QPointF>

class SvgView;

class CameraOverlayItem final : public QGraphicsItem {
public:
	explicit CameraOverlayItem(SvgView *owner);

	void setEnabled(bool enabled);
	bool isEnabled() const;

	void setEditable(bool editable);
	bool isEditable() const;

	void setOpacity(double opacity);
	double opacity() const;

	void setImage(const QImage &img);
	const QImage &image() const;

	QRectF boundingRect() const override;
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

	void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;

private:
	enum class Mode { None, Move, ResizeTL, ResizeTR, ResizeBR, ResizeBL };

	static qreal handleSizeLocalPx(qreal scale);
	Mode hitTest(const QPointF &posLocal) const;
	void initResizeAnchors();

	SvgView *owner_ = nullptr;
	bool enabled_ = false;
	bool editable_ = false;
	double opacity_ = 0.60;
	QImage image_;

	Mode mode_ = Mode::None;
	QPointF pressScenePos_;
	QTransform pressTransform_;
	qreal pressScale_ = 1.0;
	QPointF anchorLocal_;
	QPointF dragLocal_;
	QPointF anchorScene_;
};