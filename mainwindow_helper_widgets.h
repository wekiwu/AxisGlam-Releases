// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QLabel>
#include <QObject>
#include <QSpinBox>
#include <QEvent>
#include <QMouseEvent>
#include <functional>

/**
 * @brief Custom label widget that allows dragging to adjust a spinbox value.
 * 
 * Provides a more intuitive interface for adjusting numeric values by
 * dragging the label horizontally. Useful for power, speed, and other
 * numeric parameters in the UI.
 */
class DragAdjustLabel : public QLabel {
	Q_OBJECT

public:
	DragAdjustLabel(const QString &text, QSpinBox *spinBox, QWidget *parent = nullptr)
			: QLabel(text, parent), spinBox_(spinBox), dragging_(false), lastX_(0) {
		setCursor(Qt::SizeHorCursor);
		setStyleSheet("color: rgba(255,255,255,180); font-weight: 500;");
	}

protected:
	void mousePressEvent(QMouseEvent *e) override {
		dragging_ = true;
		lastX_ = static_cast<int>(e->globalPosition().x());
		e->accept();
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		if (dragging_ && spinBox_) {
			const int currentX = static_cast<int>(e->globalPosition().x());
			const int delta = currentX - lastX_;
			const int step = spinBox_->singleStep();
			const int change = (delta / 3) * step; // Drag 3 pixels per step
			spinBox_->setValue(spinBox_->value() + change);
			lastX_ = currentX;
		}
		e->accept();
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		dragging_ = false;
		e->accept();
	}

private:
	QSpinBox *spinBox_;
	bool dragging_;
	int lastX_;
};

/**
 * @brief Event filter to close layer properties compartment on canvas clicks.
 * 
 * Used to detect when the user clicks on the canvas and trigger
 * compartment closure automatically for a cleaner UX.
 */
class CanvasClickFilter : public QObject {
	Q_OBJECT
public:
	explicit CanvasClickFilter(std::function<void()> onCanvasClick, QObject *parent = nullptr)
		: QObject(parent), onCanvasClick_(onCanvasClick) {}

protected:
	bool eventFilter(QObject *obj, QEvent *event) override {
		if (event->type() == QEvent::MouseButtonPress ||
		    event->type() == QEvent::TouchBegin) {
			onCanvasClick_();
		}
		return QObject::eventFilter(obj, event);
	}

private:
	std::function<void()> onCanvasClick_;
};
