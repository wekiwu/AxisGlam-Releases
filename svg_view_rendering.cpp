// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include <QPainter>
#include <QPen>
#include <QBrush>
#include <QColor>
#include <QResizeEvent>
#include <QTouchEvent>
#include <QScrollBar>
#include <QGraphicsScene>
#include <QGraphicsItem>
#include <QGestureEvent>
#include <QPinchGesture>
#include <QNativeGestureEvent>
#include <cmath>

void SvgView::resizeEvent(QResizeEvent *event) {
	QGraphicsView::resizeEvent(event);
	if (pendingInitialFit_ && event->size().width() > 100 && event->size().height() > 100) {
		pendingInitialFit_ = false;
		fitToView();
	}

	// Position process button overlay in bottom-right corner
	if (processButton_) {
		const int margin = 28;  // Enough clearance above status bar
		// Use reasonable button size (don't let stylesheet make it too wide)
		const int buttonWidth = std::max(processButton_->minimumWidth(), 160);
		const int buttonHeight = std::max(processButton_->minimumHeight(), 36);

		// Set explicit size to prevent stylesheet from making it too large
		processButton_->setFixedSize(buttonWidth, buttonHeight);

		// Account for scrollbar width when positioning
		int scrollbarWidth = 0;
		if (verticalScrollBar() && verticalScrollBar()->isVisible()) {
			scrollbarWidth = verticalScrollBar()->width();
		}

		// Position at bottom-right with margin, accounting for scrollbar
		const int x = width() - buttonWidth - margin - scrollbarWidth;
		const int y = height() - buttonHeight - margin;
		processButton_->move(x, y);
	}

	if (workspaceMode2dButton_ && workspaceMode3dButton_ && workspaceModeManufactureButton_) {
		const bool showButtons = workspaceModeButtonsVisible_;
		workspaceMode2dButton_->setVisible(showButtons);
		workspaceMode3dButton_->setVisible(showButtons);
		workspaceModeManufactureButton_->setVisible(showButtons);
		if (!showButtons) {
			return;
		}

		const int topMargin = 18;
		const int leftMargin = 14;
		const int gap = 6;
		const int buttonHeight = 24;

		workspaceMode2dButton_->setFixedHeight(buttonHeight);
		workspaceMode3dButton_->setFixedHeight(buttonHeight);
		workspaceModeManufactureButton_->setFixedHeight(buttonHeight);

		workspaceMode2dButton_->adjustSize();
		workspaceMode3dButton_->adjustSize();
		workspaceModeManufactureButton_->adjustSize();

		const int w2d = qMax(74, workspaceMode2dButton_->sizeHint().width());
		const int w3d = qMax(84, workspaceMode3dButton_->sizeHint().width());
		// Shorten the runtime minimum to match the compact label used.
		const int wMan = qMax(56, workspaceModeManufactureButton_->sizeHint().width());

		workspaceMode2dButton_->setFixedWidth(w2d);
		workspaceMode3dButton_->setFixedWidth(w3d);
		workspaceModeManufactureButton_->setFixedWidth(wMan);

		const int y = topMargin;
		int x = leftMargin;
		workspaceMode2dButton_->move(x, y);
		x += w2d + gap;
		workspaceMode3dButton_->move(x, y);
		x += w3d + gap;
		workspaceModeManufactureButton_->move(x, y);

		workspaceMode2dButton_->raise();
		workspaceMode3dButton_->raise();
		workspaceModeManufactureButton_->raise();
	}
}

// ---------- viewportEvent: pass through to base (touch handled by eventFilter) ----------
bool SvgView::viewportEvent(QEvent *event) {
	return QGraphicsView::viewportEvent(event);
}

// ---------- eventFilter: intercepts touch events on the viewport widget ----------
// CRITICAL: We must accept (return true for) ALL touch events including single-finger
// TouchBegin, otherwise Qt considers the touch sequence "rejected" and will NOT
// deliver subsequent TouchUpdate events when a second finger joins.
bool SvgView::eventFilter(QObject *watched, QEvent *event) {
	if (watched != viewport() || !event)
		return QGraphicsView::eventFilter(watched, event);

	const auto evType = event->type();
	if (evType != QEvent::TouchBegin &&
	    evType != QEvent::TouchUpdate &&
	    evType != QEvent::TouchEnd &&
	    evType != QEvent::TouchCancel)
		return QGraphicsView::eventFilter(watched, event);

	QTouchEvent *te = static_cast<QTouchEvent *>(event);
	const auto &points = te->points();
	const int nPoints = points.size();

	// ---- TouchBegin ----
	if (evType == QEvent::TouchBegin) {
		touchPointCount_ = nPoints;
		if (nPoints >= 2) {
			// Two fingers down simultaneously (rare but possible)
			touchActive_ = true;
			touchPanning_ = true;
			touchSyntheticMouseDown_ = false;
			const QPointF p0 = points[0].position();
			const QPointF p1 = points[1].position();
			touchLastCenter_ = (p0 + p1) / 2.0;
			const QPointF d = p1 - p0;
			touchLastDistance_ = std::sqrt(d.x() * d.x() + d.y() * d.y());
		} else {
			// Single finger: we MUST accept, but synthesize mouse press so
			// QGraphicsView's item selection / rubber band still works.
			touchActive_ = false;
			touchSyntheticMouseDown_ = true;
			const QPointF pos = points[0].position();
			QMouseEvent synth(QEvent::MouseButtonPress, pos, viewport()->mapToGlobal(pos),
			                   Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			mousePressEvent(&synth);
		}
		return true; // ALWAYS consume TouchBegin
	}

	// ---- TouchUpdate ----
	if (evType == QEvent::TouchUpdate) {
		touchPointCount_ = nPoints;
		if (nPoints >= 2) {
			if (!touchActive_) {
				// Transition from single-finger to two-finger:
				// cancel any in-progress synthetic mouse drag
				if (touchSyntheticMouseDown_) {
					const QPointF pos = points[0].position();
					QMouseEvent synthRelease(QEvent::MouseButtonRelease, pos,
						viewport()->mapToGlobal(pos),
						Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
					mouseReleaseEvent(&synthRelease);
					touchSyntheticMouseDown_ = false;
				}
				touchActive_ = true;
				touchPanning_ = true;
				const QPointF p0 = points[0].position();
				const QPointF p1 = points[1].position();
				touchLastCenter_ = (p0 + p1) / 2.0;
				const QPointF d = p1 - p0;
				touchLastDistance_ = std::sqrt(d.x() * d.x() + d.y() * d.y());
				return true;
			}

			// ---- Two-finger zoom + pan ----
			const QPointF p0 = points[0].position();
			const QPointF p1 = points[1].position();
			const QPointF center = (p0 + p1) / 2.0;
			const QPointF d = p1 - p0;
			const qreal dist = std::sqrt(d.x() * d.x() + d.y() * d.y());

			// Build combined transform atomically (bypasses anchor behavior)
			QTransform xf = transform();

			// Pan: pixel delta → scene-space translation
			{
				const QPointF pixelDelta = center - touchLastCenter_;
				const qreal sx = xf.m11(); // horizontal scale
				const qreal sy = xf.m22(); // vertical scale
				if (std::abs(sx) > 1e-9 && std::abs(sy) > 1e-9) {
					xf.translate(pixelDelta.x() / sx, pixelDelta.y() / sy);
				}
			}

			// Pinch zoom (anchored to pinch center in scene coords)
			if (touchLastDistance_ > 10.0 && dist > 10.0) {
				qreal sf = dist / touchLastDistance_;
				// Dead zone: ignore micro-jitter from touch hardware
				if (std::abs(sf - 1.0) < 0.005)
					sf = 1.0;
				sf = std::clamp(sf, 0.8, 1.25);
				if (std::isfinite(sf) && std::abs(sf - 1.0) > 1e-4) {
					// Scene point under pinch center (using updated xf after pan)
					const QTransform inv = xf.inverted();
					const QPointF sceneCenter = inv.map(center);
					xf.translate(sceneCenter.x(), sceneCenter.y());
					xf.scale(sf, sf);
					xf.translate(-sceneCenter.x(), -sceneCenter.y());
				}
			}

			setTransform(xf);

			touchLastCenter_ = center;
			touchLastDistance_ = dist;

			if (onViewTransformChanged) onViewTransformChanged();
			if (tool_ == Tool::EditNodes && structuredMode_)
				updateNodeHandles();
			viewport()->update();
			return true;
		}

		// Still single finger: synthesize mouse move
		if (touchSyntheticMouseDown_ && nPoints >= 1) {
			const QPointF pos = points[0].position();
			QMouseEvent synth(QEvent::MouseMove, pos, viewport()->mapToGlobal(pos),
			                   Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			mouseMoveEvent(&synth);
		}
		return true;
	}

	// ---- TouchEnd / TouchCancel ----
	if (evType == QEvent::TouchEnd || evType == QEvent::TouchCancel) {
		if (touchSyntheticMouseDown_) {
			// Release the synthetic mouse
			const QPointF pos = nPoints > 0 ? points[0].position() : touchLastCenter_;
			QMouseEvent synth(QEvent::MouseButtonRelease, pos, viewport()->mapToGlobal(pos),
			                   Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
			mouseReleaseEvent(&synth);
			touchSyntheticMouseDown_ = false;
		}
		touchActive_ = false;
		touchPanning_ = false;
		touchPointCount_ = 0;
		touchLastDistance_ = 0;
		return true;
	}

	return true; // consume any other touch sub-type
}

bool SvgView::event(QEvent *event) {
	if (!event)
		return QGraphicsView::event(event);

	// Native gesture events (Linux libinput / Wayland trackpad pinch-to-zoom)
	if (event->type() == QEvent::NativeGesture) {
		// Skip if touch handler already owns the zoom
		if (touchActive_ && touchPanning_) {
			event->accept();
			return true;
		}
		QNativeGestureEvent *nge = static_cast<QNativeGestureEvent *>(event);
		if (nge->gestureType() == Qt::ZoomNativeGesture) {
			const qreal scaleDelta = nge->value(); // e.g. 0.1 = 10% zoom in
			// Dead zone: ignore trackpad noise
			if (std::abs(scaleDelta) < 0.005) {
				event->accept();
				return true;
			}
			const qreal factor = std::clamp(1.0 + scaleDelta, 0.8, 1.25);
			if (std::isfinite(factor) && factor > 0.01 && factor < 100.0) {
				const QPoint vp = nge->position().toPoint();
				const QPointF sceneBefore = mapToScene(vp);
				scale(factor, factor);
				const QPointF sceneAfter = mapToScene(vp);
				const QPointF delta = sceneAfter - sceneBefore;
				translate(delta.x(), delta.y());
				if (onViewTransformChanged) onViewTransformChanged();
				if (tool_ == Tool::EditNodes && structuredMode_) {
					updateNodeHandles();
				}
			}
			event->accept();
			return true;
		}
	}

	// Qt gesture fallback (works better on some desktop trackpads)
	if (event->type() == QEvent::Gesture) {
		// Skip if touch handler already owns the zoom
		if (touchActive_ && touchPanning_) {
			event->accept();
			return true;
		}
		QGestureEvent *ge = static_cast<QGestureEvent *>(event);
		if (QGesture *g = ge->gesture(Qt::PinchGesture)) {
			QPinchGesture *pg = static_cast<QPinchGesture *>(g);
			const Qt::GestureState st = pg->state();
			if (st == Qt::GestureStarted) {
				pinchActive_ = true;
				pinchLastScaleFactor_ = 1.0;
			}

			if (pinchActive_ && (st == Qt::GestureUpdated || st == Qt::GestureStarted)) {
				const qreal sf = pg->scaleFactor();
				qreal inc = 1.0;
				if (pinchLastScaleFactor_ > 1e-9) {
					inc = sf / pinchLastScaleFactor_;
				}
				pinchLastScaleFactor_ = sf;

				// Dead zone + clamp for smooth output
				if (std::abs(inc - 1.0) < 0.005)
					inc = 1.0;
				inc = std::clamp(inc, 0.8, 1.25);

				if (std::isfinite(inc) && std::abs(inc - 1.0) > 1e-4) {
					const QPointF centerWidget = pg->centerPoint();
					const QPoint vp = centerWidget.toPoint();
					const QPointF sceneBefore = mapToScene(vp);
					scale(inc, inc);
					const QPointF sceneAfter = mapToScene(vp);
					const QPointF delta = sceneAfter - sceneBefore;
					translate(delta.x(), delta.y());
				}

				if (onViewTransformChanged) onViewTransformChanged();
				if (tool_ == Tool::EditNodes && structuredMode_) {
					updateNodeHandles();
				}
				ge->accept(g);
				return true;
			}

			if (st == Qt::GestureFinished || st == Qt::GestureCanceled) {
				pinchActive_ = false;
				pinchLastScaleFactor_ = 1.0;
				ge->accept(g);
				return true;
			}
		}
	}
	return QGraphicsView::event(event);
}

void SvgView::drawBackground(QPainter *p, const QRectF &rect) {
	// Reuse the existing CAD grid look.
	p->save();
	p->setRenderHint(QPainter::Antialiasing, false);

	// Use either light or dark background based on user preference
	QBrush bg;
	if (canvasBackgroundLight_) {
		bg = QBrush(QColor(240, 242, 245));  // Light gray background
	} else {
		QColor base = palette().color(QPalette::Base);
		// In dark app theme, pure-black artwork can disappear on a very dark canvas.
		// Keep dark-mode canvas in a dark gray band that preserves contrast
		// against black artwork while remaining clearly distinct from light mode.
		if (base.lightness() < 95) {
			base = QColor(38, 44, 54);
		}
		bg = QBrush(base);
	}
	p->fillRect(rect, bg);

	if (gridEnabled_ && gridFadeAlpha_ > 0.001) {
		const qreal baseStep = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
		const qreal unitsPerPx = sceneUnitsPerPixel();
		const qreal desiredMinor = kGridTargetMinorPx * unitsPerPx;
		const qreal minor = pickNiceGridStep(baseStep, desiredMinor);
		const qreal major = 5.0 * minor;
		const bool lightCanvas = canvasBackgroundLight_;

		// Keep grid neutral and readable in both themes. Light mode is toned down
		// to avoid glare; dark mode avoids neon lines while staying visible.
		QColor effectiveGridColor = gridColor_;
		QColor effectiveAxisColor;
		if (lightCanvas) {
			effectiveGridColor = QColor(112, 148, 176);
			effectiveAxisColor = QColor(176, 110, 140);
		} else {
			effectiveGridColor = QColor(132, 154, 176);
			effectiveAxisColor = QColor(214, 132, 166);
		}

		// Apply fade animation alpha
		const int baseOpacity = std::clamp(gridOpacity_, 0, 100);
		const qreal minorFactor = lightCanvas ? 0.26 : 0.34;
		const qreal majorFactor = lightCanvas ? 0.44 : 0.62;
		const int minorAlpha = int(baseOpacity * minorFactor * gridFadeAlpha_);
		const int majorAlpha = int(baseOpacity * majorFactor * gridFadeAlpha_);
		const int axisAlpha = int((lightCanvas ? 70 : 92) * gridFadeAlpha_);
		const int glowIntensity = std::clamp(gridGlowIntensity_, 0, 100);

		QPen minorPen(QColor(effectiveGridColor.red(), effectiveGridColor.green(), effectiveGridColor.blue(), minorAlpha));
		minorPen.setCosmetic(true);
		minorPen.setWidthF(0);

		QPen majorPen(QColor(effectiveGridColor.red(), effectiveGridColor.green(), effectiveGridColor.blue(), majorAlpha));
		majorPen.setCosmetic(true);
		majorPen.setWidthF(0);

		QPen axisPen(QColor(effectiveAxisColor.red(), effectiveAxisColor.green(), effectiveAxisColor.blue(), axisAlpha));
		axisPen.setCosmetic(true);
		axisPen.setWidthF(0);

		const qreal left = std::floor(rect.left() / minor) * minor;
		const qreal right = std::ceil(rect.right() / minor) * minor;
		const qreal top = std::floor(rect.top() / minor) * minor;
		const qreal bottom = std::ceil(rect.bottom() / minor) * minor;

		// Draw glow layer if enabled
		if (glowIntensity > 0) {
			p->save();
			p->setRenderHint(QPainter::Antialiasing, true);
			const int glowAlpha = int(glowIntensity * (lightCanvas ? 0.14 : 0.20) * gridFadeAlpha_);
			QPen glowPen(QColor(effectiveGridColor.red(), effectiveGridColor.green(), effectiveGridColor.blue(), glowAlpha));
			glowPen.setCosmetic(true);
			glowPen.setWidthF(1.5);
			p->setPen(glowPen);

			for (qreal x = left; x <= right; x += minor) {
				const bool isMajor = (std::fmod(std::abs(x), major) < 1e-6);
				if (isMajor || gridStyle_ == 0) {
					p->drawLine(QPointF(x, top), QPointF(x, bottom));
				}
			}
			for (qreal y = top; y <= bottom; y += minor) {
				const bool isMajor = (std::fmod(std::abs(y), major) < 1e-6);
				if (isMajor || gridStyle_ == 0) {
					p->drawLine(QPointF(left, y), QPointF(right, y));
				}
			}
			p->restore();
		}

		// Draw main grid based on style
		p->setRenderHint(QPainter::Antialiasing, gridStyle_ > 0);

		if (gridStyle_ == 0) {
			// Lines (classic)
			for (qreal x = left; x <= right; x += minor) {
				const bool isMajor = (std::fmod(std::abs(x), major) < 1e-6);
				p->setPen(isMajor ? majorPen : minorPen);
				p->drawLine(QPointF(x, top), QPointF(x, bottom));
			}
			for (qreal y = top; y <= bottom; y += minor) {
				const bool isMajor = (std::fmod(std::abs(y), major) < 1e-6);
				p->setPen(isMajor ? majorPen : minorPen);
				p->drawLine(QPointF(left, y), QPointF(right, y));
			}
		} else if (gridStyle_ == 1) {
			// Dots
			for (qreal x = left; x <= right; x += minor) {
				for (qreal y = top; y <= bottom; y += minor) {
					const bool isMajorX = (std::fmod(std::abs(x), major) < 1e-6);
					const bool isMajorY = (std::fmod(std::abs(y), major) < 1e-6);
					const bool isMajor = isMajorX && isMajorY;
					p->setPen(Qt::NoPen);
					p->setBrush(isMajor ? majorPen.color() : minorPen.color());
					const qreal r = isMajor ? 1.5 : 0.8;
					p->drawEllipse(QPointF(x, y), r, r);
				}
			}
		} else if (gridStyle_ == 2) {
			// Crosses
			for (qreal x = left; x <= right; x += minor) {
				for (qreal y = top; y <= bottom; y += minor) {
					const bool isMajorX = (std::fmod(std::abs(x), major) < 1e-6);
					const bool isMajorY = (std::fmod(std::abs(y), major) < 1e-6);
					const bool isMajor = isMajorX && isMajorY;
					p->setPen(isMajor ? majorPen : minorPen);
					const qreal s = isMajor ? 2.0 : 1.0;
					p->drawLine(QPointF(x - s, y), QPointF(x + s, y));
					p->drawLine(QPointF(x, y - s), QPointF(x, y + s));
				}
			}
		}

		// Draw axes
		p->setRenderHint(QPainter::Antialiasing, false);
		p->setPen(axisPen);
		p->drawLine(QPointF(0, top), QPointF(0, bottom));
		p->drawLine(QPointF(left, 0), QPointF(right, 0));
	}

	p->restore();

	// Work-area border
	p->save();
	QPen border(QColor(0, 200, 220, 120));
	border.setCosmetic(true);
	border.setWidthF(1.0);
	p->setPen(border);
	p->setBrush(Qt::NoBrush);
	p->drawRect(workAreaRect_);
	p->restore();

	QGraphicsView::drawBackground(p, rect);
}
