// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef CANVAS_COMPARTMENT_MANAGER_H
#define CANVAS_COMPARTMENT_MANAGER_H

#include <QWidget>
#include <QMap>
#include <QString>
#include <QVector>

/**
 * @brief Manages z-ordering, drag-move, and lifecycle of floating overlay compartments on the canvas.
 *
 * Uses direct widget positioning (no QGraphicsProxy) to avoid rendering/clipping issues
 * with nested layouts and toolbars.
 */
class CanvasCompartmentManager : public QObject {
	Q_OBJECT
public:
	explicit CanvasCompartmentManager(QWidget *canvasContainer);
	~CanvasCompartmentManager() = default;

	/// Register a compartment widget for management
	void registerCompartment(const QString &id, QWidget *compartment, int zOrder = 50);

	/// Unregister a compartment
	void unregisterCompartment(const QString &id);

	/// Toggle visibility of a compartment
	void setCompartmentVisible(const QString &id, bool visible);

	/// Bring a compartment to front
	void raiseCompartment(const QString &id);

	/// Lower a compartment
	void lowerCompartment(const QString &id);

	/// Set z-order value (higher = on top)
	void setCompartmentZOrder(const QString &id, int zOrder);

	/// Set a default position (used for reset and initial placement)
	void setCompartmentDefaultPosition(const QString &id, const QPointF &pos);

	/// Move a compartment (skips if user has moved it unless forced)
	void setCompartmentPosition(const QString &id, const QPointF &pos, bool force = false);

	/// Reset all compartments to defaults
	void resetAllCompartments();

	/// Get visibility state of a compartment
	bool isCompartmentVisible(const QString &id) const;

	/// Check if ANY compartment is visible
	bool hasVisibleCompartments() const;

	/// Hide all compartments at once
	void hideAllCompartments();

	/// Restore previously hidden compartments
	void showAllCompartments();

	/// Get the compartment rect in parent coordinates
	QRectF compartmentSceneRect(const QString &id) const;

	/// Notify the manager that a compartment's content changed size
	void updateCompartmentSize(const QString &id);

signals:
	/// Emitted when a compartment is hidden by click-outside dismissal
	void compartmentDismissed(const QString &id);

private:
	struct CompartmentInfo {
		QWidget *widget = nullptr;
		int zOrder = 50;
		bool wasVisible = false;
		QPointF defaultPos;
		bool hasUserTransform = false;
	};

	QWidget *canvasContainer_;
	QMap<QString, CompartmentInfo> compartments_;
	QVector<QString> visibleOrder_;
	QHash<QWidget *, QString> widgetIdMap_;
	QString draggingId_;
	QPoint dragStartGlobal_;
	QPoint widgetStartPos_;
	bool dragging_ = false;
	int headerDragHeight_ = 36;

	bool eventFilter(QObject *obj, QEvent *event) override;
	void updateZOrder();
	void applySavedState(const QString &id, CompartmentInfo &info);
	void saveState(const QString &id, const CompartmentInfo &info) const;
	void clampWidget(const QString &id);
	bool isHeaderZone(const QPoint &pos) const;
};

#endif // CANVAS_COMPARTMENT_MANAGER_H
