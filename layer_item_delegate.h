// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtWidgets/QStyledItemDelegate>
#include <functional>

// Custom delegate for rendering enhanced layer items with color swatches, operation type icons,
// and visibility/lock toggle buttons
class LayerItemDelegate final : public QStyledItemDelegate {
public:
	explicit LayerItemDelegate(QObject *parent = nullptr);

	void setCallbacks(std::function<void(int)> onVis, std::function<void(int)> onLock);
	void setShowLayerNames(bool show);

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
					 const QModelIndex &index) override;

private:
	mutable QRect cachedEyeButtonRect_;
	mutable QRect cachedLockButtonRect_;
	std::function<void(int)> onVisibilityToggle_;
	std::function<void(int)> onLockToggle_;
	bool showLayerNames_ = true;

	void drawOperationTypeIcon(QPainter *painter, const QRect &rect, int opType, const QColor &color) const;
	void drawEyeIcon(QPainter *painter, const QRect &rect, bool isVisible, const QColor &color) const;
	void drawLockIcon(QPainter *painter, const QRect &rect, bool isLocked, const QColor &color) const;
	void drawImageIcon(QPainter *painter, const QRect &rect, const QColor &bgColor, const QColor &fgColor) const;
};
