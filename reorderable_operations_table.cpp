// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "reorderable_operations_table.h"
#include <QAbstractItemView>
#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QDrag>
#include <QMimeData>
#include <QModelIndex>
#include <QMouseEvent>

ReorderableOperationsTable::ReorderableOperationsTable(QWidget *parent) : QTableWidget(parent) {
	setSelectionBehavior(QAbstractItemView::SelectRows);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setDragEnabled(true);
	setAcceptDrops(true);
	setDropIndicatorShown(true);
	// Important: QTableWidget InternalMove does not reliably move cell widgets.
	// We handle drops ourselves and reorder the underlying document instead.
	setDragDropMode(QAbstractItemView::DragDrop);
	setDefaultDropAction(Qt::MoveAction);
	setDragDropOverwriteMode(false);
}

void ReorderableOperationsTable::mousePressEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton) {
		dragStartPos_ = event->pos();
	}
	QTableWidget::mousePressEvent(event);
}

void ReorderableOperationsTable::mouseMoveEvent(QMouseEvent *event) {
	if ((event->buttons() & Qt::LeftButton) &&
	    (event->pos() - dragStartPos_).manhattanLength() >= QApplication::startDragDistance()) {
		const int row = rowAt(dragStartPos_.y());
		if (row >= 0 && row < rowCount()) {
			startDrag(Qt::MoveAction);
			return;
		}
	}
	QTableWidget::mouseMoveEvent(event);
}

void ReorderableOperationsTable::dragEnterEvent(QDragEnterEvent *event) {
	if (event && event->source() == this && event->mimeData() && event->mimeData()->hasFormat(kMimeType)) {
		event->setDropAction(Qt::MoveAction);
		event->accept();
		return;
	}
	QTableWidget::dragEnterEvent(event);
}

void ReorderableOperationsTable::dragMoveEvent(QDragMoveEvent *event) {
	if (event && event->source() == this && event->mimeData() && event->mimeData()->hasFormat(kMimeType)) {
		event->setDropAction(Qt::MoveAction);
		event->accept();
		return;
	}
	QTableWidget::dragMoveEvent(event);
}

void ReorderableOperationsTable::startDrag(Qt::DropActions supportedActions) {
	Q_UNUSED(supportedActions);
	dragRow_ = currentRow();
	if (dragRow_ < 0 || dragRow_ >= rowCount()) {
		return;
	}
	// Do NOT call the base implementation: QAbstractItemView::startDrag can
	// remove the source items after a MoveAction, which visually "eats" a row.
	auto *drag = new QDrag(this);
	auto *mime = new QMimeData();
	mime->setData(kMimeType, QByteArray::number(dragRow_));
	drag->setMimeData(mime);
	if (QWidget *w = cellWidget(dragRow_, 0)) {
		drag->setPixmap(w->grab());
	} else {
		const QModelIndex idx = model()->index(dragRow_, 0);
		const QRect r = visualRect(idx);
		if (r.isValid()) {
			drag->setPixmap(viewport()->grab(r));
		}
	}
	drag->exec(Qt::MoveAction);
}

void ReorderableOperationsTable::dropEvent(QDropEvent *event) {
	if (!event) return;
	if (event->source() != this) {
		event->ignore();
		return;
	}
	if (!event->mimeData() || !event->mimeData()->hasFormat(kMimeType)) {
		event->ignore();
		return;
	}
	if (!onMove) {
		event->ignore();
		return;
	}
	int from = dragRow_;
	{
		bool ok = false;
		const int parsed = QString::fromLatin1(event->mimeData()->data(kMimeType)).toInt(&ok);
		if (ok) {
			from = parsed;
		}
	}
	if (from < 0 || from >= rowCount()) {
		event->ignore();
		return;
	}

	// Determine which row we're dropping at. indexAt() can return -1 when
	// hovering over cell widgets; rowAt(y) is more robust.
	// Note: we compute the position directly instead of using
	// dropIndicatorPosition(), because our dragMoveEvent override skips
	// the base class for internal drags, leaving the indicator stale.
	int baseRow = rowAt(event->position().toPoint().y());
	int insertPos;
	if (baseRow < 0) {
		// Dropped below all rows → append
		insertPos = rowCount();
	} else {
		// Determine above/below by comparing to the midpoint of the target row
		const QModelIndex idx = model()->index(baseRow, 0);
		const QRect r = visualRect(idx);
		const int midY = r.top() + r.height() / 2;
		if (event->position().toPoint().y() < midY) {
			insertPos = baseRow;       // above
		} else {
			insertPos = baseRow + 1;   // below
		}
	}
	if (insertPos < 0) insertPos = 0;
	if (insertPos > rowCount()) insertPos = rowCount();
	// Convert insertion position to the "after remove" coordinate space.
	if (insertPos > from) {
		insertPos -= 1;
	}
	if (insertPos < 0) insertPos = 0;
	if (insertPos >= rowCount()) insertPos = rowCount() - 1;

	dragRow_ = -1;
	event->setDropAction(Qt::MoveAction);
	event->accept();
	if (insertPos != from) {
		onMove(from, insertPos);
	}
}
