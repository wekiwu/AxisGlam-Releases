#include "reorderable_operations_table.h"
#include <QAbstractItemView>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QDrag>
#include <QMimeData>
#include <QModelIndex>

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
	int baseRow = rowAt(event->position().toPoint().y());
	int insertPos = rowCount();
	switch (dropIndicatorPosition()) {
		case QAbstractItemView::AboveItem:
			insertPos = baseRow;
			break;
		case QAbstractItemView::BelowItem:
			insertPos = baseRow + 1;
			break;
		case QAbstractItemView::OnItem:
			insertPos = baseRow;
			break;
		case QAbstractItemView::OnViewport:
		default:
			insertPos = rowCount();
			break;
	}
	// If we couldn't resolve a base row, treat it as a drop at the end.
	if (baseRow < 0) {
		insertPos = rowCount();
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
