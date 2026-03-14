// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "layer_item_delegate.h"
#include <QPainter>
#include <QMouseEvent>
#include <QtMath>

LayerItemDelegate::LayerItemDelegate(QObject *parent) : QStyledItemDelegate(parent) {}

void LayerItemDelegate::setCallbacks(std::function<void(int)> onVis, std::function<void(int)> onLock) {
	onVisibilityToggle_ = onVis;
	onLockToggle_ = onLock;
}

void LayerItemDelegate::setShowLayerNames(bool show) {
	showLayerNames_ = show;
}

void LayerItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
	if (!painter || !index.isValid()) {
		QStyledItemDelegate::paint(painter, option, index);
		return;
	}

	// Check which column we're in
	int column = index.column();

	// Column 0: Layer name with color swatch or image icon (custom rendering)
	if (column == 0) {
		painter->save();
		
		// Draw background
		if (option.state & QStyle::State_Selected) {
			painter->fillRect(option.rect, option.palette.highlight());
		} else if (option.state & QStyle::State_MouseOver) {
			painter->fillRect(option.rect, option.palette.midlight());
		} else {
			painter->fillRect(option.rect, option.palette.base());
		}

		const int padding = 4;
		const int swatchWidth = 40;
		const int swatchHeight = 24;
		const int spacing = 4;

		int x = option.rect.left() + padding;
		int y = option.rect.top() + (option.rect.height() - swatchHeight) / 2;
		if (!showLayerNames_) {
			x = option.rect.left() + (option.rect.width() - swatchWidth) / 2;
		}

		// Draw color swatch or image icon
		QRect swatchRect(x, y, swatchWidth, swatchHeight);
		QColor layerColor = Qt::white;
		bool hasImages = false;
		
		// Try to get color from item data
		QVariant colorData = index.data(Qt::UserRole + 1);
		if (colorData.canConvert<QColor>()) {
			layerColor = colorData.value<QColor>();
		}
		
		// Check if layer contains images
		QVariant imageData = index.data(Qt::UserRole + 5);
		if (imageData.canConvert<bool>()) {
			hasImages = imageData.toBool();
		}

		// Subtle tinted background for image layers
		if (hasImages) {
			painter->fillRect(option.rect, QColor(40, 80, 120, 40));
		}

		auto highContrastFgForBg = [](const QColor &bg, const QColor &fallback) -> QColor {
			if (!bg.isValid()) {
				return fallback;
			}
			// lightnessF() is 0..1 in HSL space; good enough for contrast decisions here.
			return (bg.lightnessF() > 0.60) ? QColor(Qt::black) : QColor(Qt::white);
		};
		const QColor iconFg = highContrastFgForBg(layerColor, option.palette.color(QPalette::Text));
		
		if (hasImages) {
			// Draw image icon instead of color swatch
			drawImageIcon(painter, swatchRect, layerColor, iconFg);
		} else {
			// Draw regular color swatch
			painter->fillRect(swatchRect, layerColor);
			painter->setPen(iconFg);
			painter->drawRect(swatchRect);
		}
		
		if (showLayerNames_) {
			// Draw layer name text
			x += swatchWidth + spacing;
			QString layerName = index.data(Qt::DisplayRole).toString();
			if (layerName.isEmpty()) {
				layerName = QString("Layer %1").arg(index.row() + 1);
			}
			
			painter->setPen(option.palette.color(QPalette::Text));
			painter->setFont(option.font);
			
			int nameWidth = option.rect.right() - x - padding;
			if (nameWidth > 30) {
				QRect nameRect(x, option.rect.top(), nameWidth, option.rect.height());
				painter->drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft, layerName);
			}
		}
		
		painter->restore();
	} else if (column == 6) {
		// Column 6: visibility / lock icons area
		painter->save();
		// draw background
		if (option.state & QStyle::State_Selected) {
			painter->fillRect(option.rect, option.palette.highlight());
		} else if (option.state & QStyle::State_MouseOver) {
			painter->fillRect(option.rect, option.palette.midlight());
		} else {
			painter->fillRect(option.rect, option.palette.base());
		}

		// icon layout
		const int padding = 6;
		const int btnW = 20;
		const int btnH = 20;
		const int spacing = 6;
		// place lock at right, eye to its left
		const int lockX = option.rect.right() - padding - btnW;
		const int lockY = option.rect.top() + (option.rect.height() - btnH) / 2;
		const int eyeX = lockX - spacing - btnW;
		const int eyeY = lockY;

		// Read visibility/lock flags from item data
		bool isVisible = true;
		bool isLocked = false;
		QVariant visData = index.data(Qt::UserRole + 2);
		if (visData.isValid()) isVisible = visData.toBool();
		QVariant lockData = index.data(Qt::UserRole + 3);
		if (lockData.isValid()) isLocked = lockData.toBool();

		// draw icons
		QRect eyeRect(eyeX, eyeY, btnW, btnH);
		QRect lockRect(lockX, lockY, btnW, btnH);
		// cache rects in viewport coordinates so editorEvent can match clicks
		cachedEyeButtonRect_ = eyeRect;
		cachedLockButtonRect_ = lockRect;

		drawEyeIcon(painter, eyeRect, isVisible, option.palette.color(QPalette::Text));
		drawLockIcon(painter, lockRect, isLocked, option.palette.color(QPalette::Text));

		painter->restore();
	} else {
		// For other columns, use default delegate rendering
		QStyledItemDelegate::paint(painter, option, index);
	}
}

QSize LayerItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
	Q_UNUSED(index);
	// Avoid relying on option.rect.width() (may be zero during layout/measurement).
	const int height = 32;
	const int width = std::max(120, option.fontMetrics.horizontalAdvance("Layer") + 120);
	return QSize(width, height);
}

bool LayerItemDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
				 const QModelIndex &index) {
	if (event->type() != QEvent::MouseButtonPress) {
		return QStyledItemDelegate::editorEvent(event, model, option, index);
	}

	QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
	if (mouseEvent->button() != Qt::LeftButton) {
		return false;
	}

	QPointF clickPos = mouseEvent->position();

	// Only respond to clicks in the icon column
	if (index.column() == 6) {
		// If cached rects are empty, compute fallback rects from option.rect
		if (!cachedEyeButtonRect_.isValid() || !cachedLockButtonRect_.isValid()) {
			const int padding = 6;
			const int btnW = 20;
			const int btnH = 20;
			const int spacing = 6;
			const int lockX = option.rect.right() - padding - btnW;
			const int lockY = option.rect.top() + (option.rect.height() - btnH) / 2;
			const int eyeX = lockX - spacing - btnW;
			const int eyeY = lockY;
			cachedEyeButtonRect_ = QRect(eyeX, eyeY, btnW, btnH);
			cachedLockButtonRect_ = QRect(lockX, lockY, btnW, btnH);
		}

		const QPoint pt = clickPos.toPoint();
		if (cachedEyeButtonRect_.contains(pt)) {
			if (onVisibilityToggle_) onVisibilityToggle_(index.row());
			return true;
		}
		if (cachedLockButtonRect_.contains(pt)) {
			if (onLockToggle_) onLockToggle_(index.row());
			return true;
		}
	}

	return QStyledItemDelegate::editorEvent(event, model, option, index);
}

void LayerItemDelegate::drawImageIcon(QPainter *painter, const QRect &rect, const QColor &bgColor, const QColor &fgColor) const {
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	// Fill background with layer color
	painter->fillRect(rect, bgColor);

	// Draw border (slightly thicker for readability)
	QPen borderPen(fgColor);
	borderPen.setWidthF(1.5);
	painter->setPen(borderPen);
	painter->setBrush(Qt::NoBrush);
	painter->drawRect(rect.adjusted(0, 0, -1, -1));

	// Draw simple picture frame icon
	const int left = rect.left() + 2;
	const int top = rect.top() + 2;
	const int right = rect.right() - 2;
	const int bottom = rect.bottom() - 2;

	// Draw inner frame
	QPen innerPen(fgColor);
	innerPen.setWidthF(1.0);
	painter->setPen(innerPen);
	painter->setBrush(Qt::NoBrush);
	painter->drawRect(left, top, right - left, bottom - top);

	// Draw mountain silhouette (two triangles)
	QPolygonF mountain;
	const int midX = left + (right - left) / 2;
	const int midY = top + (bottom - top) * 2 / 3;
	
	mountain << QPointF(left + 1, bottom - 1)
	         << QPointF(midX - 6, midY - 2)
	         << QPointF(midX - 2, midY + 3)
	         << QPointF(midX + 4, top + 2)
	         << QPointF(right - 2, midY + 2)
	         << QPointF(right - 1, bottom - 1);

	painter->setBrush(fgColor);
	painter->setPen(Qt::NoPen);
	painter->drawPolygon(mountain);

	// Draw sun circle
	painter->setBrush(Qt::NoBrush);
	QPen sunPen(fgColor);
	sunPen.setWidthF(1.2);
	painter->setPen(sunPen);
	painter->drawEllipse(QPointF(right - 5, top + 5), 2.6, 2.6);

	painter->restore();
}

void LayerItemDelegate::drawOperationTypeIcon(QPainter *painter, const QRect &rect, int opType, const QColor &color) const {
	painter->save();
	QPen pen(color);
	pen.setWidthF(1.5);
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->setRenderHint(QPainter::Antialiasing, true);

	const int cx = rect.center().x();
	const int cy = rect.center().y();
	const int r = rect.width() / 2 - 1;

	if (opType == 1) {
		// Engrave: draw hatching pattern
		// Draw a circle with diagonal hatching
		painter->drawEllipse(QPointF(cx, cy), r, r);
		// Draw hatching lines
		for (int i = -r; i <= r; i += 2) {
			int y1 = cy + i;
			int len = static_cast<int>(std::sqrt(r * r - i * i));
			painter->drawLine(cx - len, y1, cx + len, y1);
		}
	} else if (opType == 2) {
		// Tool: draw a wrench/gear icon
		// Simple gear shape: circle with notches
		painter->drawEllipse(QPointF(cx, cy), r - 2, r - 2);
		// Draw notches around the gear
		for (int angle = 0; angle < 360; angle += 45) {
			double rad = angle * M_PI / 180.0;
			int x1 = cx + static_cast<int>((r - 3) * std::cos(rad));
			int y1 = cy + static_cast<int>((r - 3) * std::sin(rad));
			int x2 = cx + static_cast<int>((r + 1) * std::cos(rad));
			int y2 = cy + static_cast<int>((r + 1) * std::sin(rad));
			painter->drawLine(x1, y1, x2, y2);
		}
	} else if (opType == 3) {
		// Label: draw a tag/label icon
		// Simple tag shape: rounded rectangle with a small hole
		QRectF tagRect(cx - r + 1, cy - r / 2, 2 * r - 2, r);
		painter->drawRoundedRect(tagRect, 2, 2);
		// Draw small circle (hole) on the left
		painter->setBrush(color);
		painter->drawEllipse(QPointF(cx - r + 4, cy), 1.5, 1.5);
	} else {
		// Cut (opType == 0): draw scissors
		// Simplified scissors: two circles with a line
		painter->drawEllipse(QPointF(cx - 2, cy - 2), 2, 2);
		painter->drawEllipse(QPointF(cx + 2, cy + 2), 2, 2);
		painter->drawLine(cx - 2, cy - 2, cx + 2, cy + 2);
	}

	painter->restore();
}

void LayerItemDelegate::drawEyeIcon(QPainter *painter, const QRect &rect, bool isVisible, const QColor &color) const {
	painter->save();
	QPen pen(color);
	pen.setWidthF(1.2);
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->setRenderHint(QPainter::Antialiasing, true);

	const int cx = rect.center().x();
	const int cy = rect.center().y();
	const int w = rect.width() / 3;

	if (isVisible) {
		// Open eye: draw ellipse and pupil
		painter->drawEllipse(QPointF(cx, cy), w, rect.height() / 3);
		painter->setBrush(color);
		painter->drawEllipse(QPointF(cx, cy), w / 3, w / 3);
	} else {
		// Crossed eye: draw slash through simple eye shape
		painter->drawLine(rect.topLeft(), rect.bottomRight());
		painter->drawEllipse(QPointF(cx, cy), w, rect.height() / 3);
	}

	painter->restore();
}

void LayerItemDelegate::drawLockIcon(QPainter *painter, const QRect &rect, bool isLocked, const QColor &color) const {
	painter->save();
	QPen pen(color);
	pen.setWidthF(1.2);
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->setRenderHint(QPainter::Antialiasing, true);

	const int x = rect.left() + 2;
	const int y = rect.top() + 3;
	const int w = rect.width() - 4;
	const int h = rect.height() - 6;

	if (isLocked) {
		// Locked: draw closed padlock
		painter->drawRect(x, y + h / 2, w, h / 2);
		// Shackle (arc)
		painter->drawArc(x + 2, y, w - 4, h / 2 + 2, 0, 180 * 16);
	} else {
		// Unlocked: draw open padlock
		painter->drawRect(x, y + h / 2, w, h / 2);
		// Open shackle (just lines)
		painter->drawLine(x + 2, y + h / 2 + 2, x + 2, y);
		painter->drawLine(x + w - 2, y + h / 2 + 2, x + w - 2, y);
	}

	painter->restore();
}
