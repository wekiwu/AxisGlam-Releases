#pragma once

#include <QTableWidget>
#include <functional>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;

class ReorderableOperationsTable final : public QTableWidget {
public:
	using MoveCallback = std::function<void(int fromRow, int toRow)>;
	static constexpr const char *kMimeType = "application/x-laserapp-ops-row";

	explicit ReorderableOperationsTable(QWidget *parent = nullptr);

	MoveCallback onMove;

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void startDrag(Qt::DropActions supportedActions) override;
	void dropEvent(QDropEvent *event) override;

private:
	int dragRow_ = -1;
};
