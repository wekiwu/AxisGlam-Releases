// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "canvas_compartment_manager.h"
#include <QEvent>
#include <QMouseEvent>
#include <QSettings>
#include <QTouchEvent>
#include <QWheelEvent>
#include <QWidget>
#include <algorithm>

CanvasCompartmentManager::CanvasCompartmentManager(QWidget *canvasContainer)
	: canvasContainer_(canvasContainer) {
	headerDragHeight_ = 36;
	if (canvasContainer_) {
		canvasContainer_->installEventFilter(this);
	}
}

void CanvasCompartmentManager::registerCompartment(const QString &id, QWidget *compartment, int zOrder) {
	if (!compartment) return;

	// Ensure the widget is a direct child of canvasContainer
	if (canvasContainer_ && compartment->parentWidget() != canvasContainer_) {
		compartment->setParent(canvasContainer_);
	}

	CompartmentInfo info;
	info.widget = compartment;
	info.zOrder = zOrder;
	info.wasVisible = false;
	info.defaultPos = compartment->pos();
	compartments_[id] = info;
	widgetIdMap_.insert(compartment, id);
	compartment->installEventFilter(this);
	applySavedState(id, compartments_[id]);

	if (compartment->isVisible()) {
		if (!visibleOrder_.contains(id)) {
			visibleOrder_.append(id);
		}
	}
	updateZOrder();
}

void CanvasCompartmentManager::unregisterCompartment(const QString &id) {
	auto it = compartments_.find(id);
	if (it != compartments_.end() && it->widget) {
		widgetIdMap_.remove(it->widget);
	}
	compartments_.remove(id);
	visibleOrder_.removeAll(id);
}

void CanvasCompartmentManager::setCompartmentVisible(const QString &id, bool visible) {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return;

	if (visible) {
		if (it->widget) {
			it->widget->setVisible(true);
			it->widget->raise();
		}
		if (!visibleOrder_.contains(id)) {
			visibleOrder_.append(id);
		}
	} else {
		if (it->widget) {
			it->widget->setVisible(false);
		}
		visibleOrder_.removeAll(id);
	}
	updateZOrder();
}

void CanvasCompartmentManager::raiseCompartment(const QString &id) {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return;

	visibleOrder_.removeAll(id);
	// Only track in visibleOrder_ if the widget is actually visible.
	// Appending a hidden widget here would make hideAllCompartments() see it
	// and dismiss it, even though it was never registered via setCompartmentVisible.
	if (it->widget && it->widget->isVisible()) {
		visibleOrder_.append(id);
	}
	updateZOrder();
}

void CanvasCompartmentManager::lowerCompartment(const QString &id) {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return;

	visibleOrder_.removeAll(id);
	visibleOrder_.prepend(id);
	updateZOrder();
}

void CanvasCompartmentManager::setCompartmentZOrder(const QString &id, int zOrder) {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return;

	it->zOrder = zOrder;
	updateZOrder();
}

void CanvasCompartmentManager::setCompartmentDefaultPosition(const QString &id, const QPointF &pos) {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return;

	it->defaultPos = pos;
	if (!it->hasUserTransform && it->widget) {
		it->widget->move(pos.toPoint());
		clampWidget(id);
	}
}

void CanvasCompartmentManager::setCompartmentPosition(const QString &id, const QPointF &pos, bool force) {
	auto it = compartments_.find(id);
	if (it == compartments_.end() || !it->widget) return;
	if (!force && it->hasUserTransform) return;

	it->widget->move(pos.toPoint());
	clampWidget(id);
}

void CanvasCompartmentManager::resetAllCompartments() {
	QSettings s("AxisGlam", "AxisGlam");
	s.beginGroup("ui/compartments");
	s.remove("");
	s.endGroup();

	for (auto it = compartments_.begin(); it != compartments_.end(); ++it) {
		CompartmentInfo &info = it.value();
		info.hasUserTransform = false;
		if (info.widget) {
			info.widget->move(info.defaultPos.toPoint());
			clampWidget(it.key());
		}
	}
}

bool CanvasCompartmentManager::isCompartmentVisible(const QString &id) const {
	auto it = compartments_.find(id);
	if (it == compartments_.end()) return false;
	return it->widget ? it->widget->isVisible() : false;
}

bool CanvasCompartmentManager::hasVisibleCompartments() const {
	return !visibleOrder_.isEmpty();
}

void CanvasCompartmentManager::hideAllCompartments() {
	QVector<QString> dismissed;
	QVector<QString> retained;
	for (const auto &id : visibleOrder_) {
		auto it = compartments_.find(id);
		if (it != compartments_.end()) {
			// Skip compartments that are marked to ignore dismiss (e.g., project tabs)
			if (it->widget && it->widget->property("compartmentIgnoreDismiss").toBool()) {
				retained.append(id);
				continue;
			}
			it->wasVisible = (it->widget && it->widget->isVisible());
			if (it->widget && it->widget->isVisible()) {
				it->widget->setVisible(false);
				dismissed.append(id);
			}
		}
	}
	visibleOrder_ = retained;
	for (const auto &id : dismissed) {
		emit compartmentDismissed(id);
	}
}

void CanvasCompartmentManager::showAllCompartments() {
	for (auto &info : compartments_) {
		if (info.wasVisible) {
			if (info.widget) {
				info.widget->setVisible(true);
				info.widget->raise();
			}
		}
	}
	updateZOrder();
}

QRectF CanvasCompartmentManager::compartmentSceneRect(const QString &id) const {
	auto it = compartments_.find(id);
	if (it == compartments_.end() || !it->widget) return {};
	return QRectF(it->widget->pos(), it->widget->size());
}

void CanvasCompartmentManager::updateCompartmentSize(const QString &id) {
	auto it = compartments_.find(id);
	if (it == compartments_.end() || !it->widget) return;
	it->widget->adjustSize();
	clampWidget(id);
}

void CanvasCompartmentManager::updateZOrder() {
	// Sort visible compartments by zOrder, then by visibleOrder index
	// Higher zOrder = raised later = on top
	struct ZEntry {
		QString id;
		int zOrder;
		int orderIdx;
	};
	QVector<ZEntry> entries;
	for (int i = 0; i < visibleOrder_.size(); ++i) {
		auto it = compartments_.find(visibleOrder_[i]);
		if (it == compartments_.end() || !it->widget) continue;
		entries.push_back({visibleOrder_[i], it->zOrder, i});
	}
	std::sort(entries.begin(), entries.end(), [](const ZEntry &a, const ZEntry &b) {
		if (a.zOrder != b.zOrder) return a.zOrder < b.zOrder;
		return a.orderIdx < b.orderIdx;
	});
	for (const auto &e : entries) {
		auto it = compartments_.find(e.id);
		if (it != compartments_.end() && it->widget) {
			it->widget->raise();
		}
	}
}

bool CanvasCompartmentManager::eventFilter(QObject *obj, QEvent *event) {
	// Handle container resize: re-clamp all compartments
	if (obj == canvasContainer_) {
		if (event->type() == QEvent::Resize) {
			for (const auto &id : visibleOrder_) {
				clampWidget(id);
			}
		}
		// Tap on canvas (not on a compartment) dismisses all visible compartments
		if (event->type() == QEvent::MouseButtonPress ||
		    event->type() == QEvent::TouchBegin) {
			QPoint pos;
			bool validClick = false;
			if (event->type() == QEvent::MouseButtonPress) {
				auto *me = static_cast<QMouseEvent *>(event);
				if (me->button() == Qt::LeftButton) {
					pos = me->pos();
					validClick = true;
				}
			} else {
				auto *te = static_cast<QTouchEvent *>(event);
				if (!te->points().isEmpty()) {
					pos = te->points().first().position().toPoint();
					validClick = true;
				}
			}
			if (validClick && hasVisibleCompartments()) {
				QWidget *child = canvasContainer_->childAt(pos);
				bool hitCompartment = false;
				for (QWidget *w = child; w && w != canvasContainer_; w = w->parentWidget()) {
					if (widgetIdMap_.contains(w)) { hitCompartment = true; break; }
					if (w->property("compartmentIgnoreDismiss").toBool()) { hitCompartment = true; break; }
				}
				if (!hitCompartment) {
					hideAllCompartments();
				}
			}
		}
		return QObject::eventFilter(obj, event);
	}

	QWidget *widget = qobject_cast<QWidget *>(obj);
	if (!widget) {
		return QObject::eventFilter(obj, event);
	}

	const QString id = widgetIdMap_.value(widget);
	if (id.isEmpty()) {
		return QObject::eventFilter(obj, event);
	}
	auto it = compartments_.find(id);
	if (it == compartments_.end() || !it->widget) {
		return QObject::eventFilter(obj, event);
	}

	if (event->type() == QEvent::MouseButtonPress) {
		auto *me = static_cast<QMouseEvent *>(event);
		const bool dragAll = widget->property("compartmentDragAll").toBool();
		if (me->button() == Qt::LeftButton && (dragAll || isHeaderZone(me->pos()))) {
			dragging_ = true;
			draggingId_ = id;
			dragStartGlobal_ = me->globalPosition().toPoint();
			widgetStartPos_ = widget->pos();
			raiseCompartment(id);
			return true;
		}
	}

	if (event->type() == QEvent::MouseMove) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (dragging_ && draggingId_ == id) {
			const QPoint delta = me->globalPosition().toPoint() - dragStartGlobal_;
			widget->move(widgetStartPos_ + delta);
			clampWidget(id);
			return true;
		}
	}

	if (event->type() == QEvent::MouseButtonRelease) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton && dragging_ && draggingId_ == id) {
			dragging_ = false;
			draggingId_.clear();
			it->hasUserTransform = true;
			saveState(id, *it);
			return true;
		}
	}

	return QObject::eventFilter(obj, event);
}

void CanvasCompartmentManager::applySavedState(const QString &id, CompartmentInfo &info) {
	QSettings s("AxisGlam", "AxisGlam");
	s.beginGroup(QStringLiteral("ui/compartments/%1").arg(id));
	const bool hasX = s.contains("x");
	if (hasX) {
		const int x = s.value("x").toInt();
		const int y = s.value("y").toInt();
		info.hasUserTransform = true;
		if (info.widget) {
			info.widget->move(x, y);
			clampWidget(id);
		}
	} else if (info.widget) {
		info.widget->move(info.defaultPos.toPoint());
	}
	s.endGroup();
}

void CanvasCompartmentManager::saveState(const QString &id, const CompartmentInfo &info) const {
	if (!info.widget) return;
	QSettings s("AxisGlam", "AxisGlam");
	s.beginGroup(QStringLiteral("ui/compartments/%1").arg(id));
	s.setValue("x", info.widget->x());
	s.setValue("y", info.widget->y());
	s.endGroup();
}

void CanvasCompartmentManager::clampWidget(const QString &id) {
	if (!canvasContainer_) return;
	auto it = compartments_.find(id);
	if (it == compartments_.end() || !it->widget) return;

	const QRect containerRect = canvasContainer_->rect();
	// Don't clamp if container hasn't been laid out yet
	if (containerRect.width() < 50 || containerRect.height() < 50) return;

	const QRect widgetRect = it->widget->geometry();
	const int margin = 6;
	int x = widgetRect.x();
	int y = widgetRect.y();

	if (x < margin) x = margin;
	if (y < margin) y = margin;
	if (x + widgetRect.width() > containerRect.width() - margin) {
		x = containerRect.width() - widgetRect.width() - margin;
	}
	if (y + widgetRect.height() > containerRect.height() - margin) {
		y = containerRect.height() - widgetRect.height() - margin;
	}
	// Keep at least margin from top-left even if widget is too large
	if (x < margin) x = margin;
	if (y < margin) y = margin;

	if (x != widgetRect.x() || y != widgetRect.y()) {
		it->widget->move(x, y);
	}
}

bool CanvasCompartmentManager::isHeaderZone(const QPoint &pos) const {
	return pos.y() >= 0 && pos.y() <= headerDragHeight_;
}
