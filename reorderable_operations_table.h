// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QTableWidget>
#include <functional>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QMouseEvent;

class ReorderableOperationsTable : public QTableWidget {
public:
	using MoveCallback = std::function<void(int fromRow, int toRow)>;
	static constexpr const char *kMimeType = "application/x-laserapp-ops-row";

	explicit ReorderableOperationsTable(QWidget *parent = nullptr);

	MoveCallback onMove;

protected:
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void startDrag(Qt::DropActions supportedActions) override;
	void dropEvent(QDropEvent *event) override;

private:
	int dragRow_ = -1;
	QPoint dragStartPos_;
};
