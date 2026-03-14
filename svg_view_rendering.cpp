// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include "svg_image_utils.h"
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
		const int wMan = qMax(98, workspaceModeManufactureButton_->sizeHint().width());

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
				if (std::isfinite(sf) && sf > 0.5 && sf < 2.0) {
					if (sf > 1.0) sf = 1.0 + (sf - 1.0) * 2.0;
					else           sf = 1.0 - (1.0 - sf) * 2.0;
					if (sf > 0.01 && sf < 100.0) {
						// Scene point under pinch center (using updated xf after pan)
						const QTransform inv = xf.inverted();
						const QPointF sceneCenter = inv.map(center);
						xf.translate(sceneCenter.x(), sceneCenter.y());
						xf.scale(sf, sf);
						xf.translate(-sceneCenter.x(), -sceneCenter.y());
					}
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
	// Qt gesture fallback (works better on desktop trackpads)
	if (event && event->type() == QEvent::Gesture) {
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

				if (std::isfinite(inc) && inc > 1e-6) {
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

void SvgView::drawForeground(QPainter *p, const QRectF &) {
	// Draw kerf preview if enabled
	if (kerfPreviewEnabled_ && kerfWidthMm_ > 0.0 && structuredMode_) {
		p->save();
		QPen kerfPen(QColor(255, 100, 0, 160));
		kerfPen.setCosmetic(true);
		kerfPen.setWidthF(1.5);
		p->setPen(kerfPen);
		p->setBrush(Qt::NoBrush);

		// Process each item in the scene
		for (auto *item : structuredItems_) {
			if (!item) continue;
			QPainterPath path = item->mapToScene(item->shape());
			
			// Only process closed paths
			if (path.isEmpty()) continue;
			
			// Extract closed subpaths
			QVector<QPolygonF> closedRings;
			int subpathCount = path.elementCount();
			if (subpathCount == 0) continue;
			
			QPolygonF currentPoly;
			for (int i = 0; i < subpathCount; ++i) {
				const QPainterPath::Element &e = path.elementAt(i);
				if (e.isMoveTo()) {
					if (!currentPoly.isEmpty()) {
						closedRings.push_back(currentPoly);
					}
					currentPoly.clear();
					currentPoly << QPointF(e.x, e.y);
				} else if (e.isLineTo()) {
					currentPoly << QPointF(e.x, e.y);
				}
			}
			if (!currentPoly.isEmpty()) {
				closedRings.push_back(currentPoly);
			}
			
			// Classify each ring as hole or outer based on nesting
			QVector<bool> isHole(closedRings.size(), false);
			for (int i = 0; i < closedRings.size(); ++i) {
				if (closedRings[i].size() < 3) continue;
				QPointF testPt = closedRings[i][0];
				int containCount = 0;
				for (int j = 0; j < closedRings.size(); ++j) {
					if (i == j) continue;
					QPolygonF poly = closedRings[j];
					if (poly.size() < 3) continue;
					if (poly.containsPoint(testPt, Qt::OddEvenFill)) {
						containCount++;
					}
				}
				isHole[i] = (containCount % 2) == 1;
			}
			
			// Apply kerf offset based on mode and whether it's a hole
			for (int i = 0; i < closedRings.size(); ++i) {
				if (closedRings[i].size() < 3) continue;
				
				double offset = kerfWidthMm_ / 2.0;
				bool flipSign = false;
				
				// Determine offset sign based on mode and hole status
				if (kerfMode_ == 2) { // Outside
					flipSign = isHole[i]; // holes get negative offset
				} else if (kerfMode_ == 1) { // Inside
					flipSign = !isHole[i]; // outer gets negative offset
				}
				
				if (flipSign) {
					offset = -offset;
				}
				
				// Use Clipper2-based offset for robust kerf preview.
				QPolygonF offsetPoly = svg_image_utils::offsetClosedPolygonMiter(closedRings[i], offset);
				
				if (!offsetPoly.isEmpty()) {
					p->drawPolyline(offsetPoly);
					p->drawLine(offsetPoly.last(), offsetPoly.first());
				}
			}
		}
		
		p->restore();
	}

	// Draw path order visualization if enabled
	if (pathOrderVisible_ && structuredMode_) {
		p->save();
		
		// Draw shape numbers and connections
		QPen orderPen(QColor(120, 220, 255, 200));
		orderPen.setCosmetic(true);
		orderPen.setWidthF(2.0);
		p->setPen(orderPen);
		
		QPen travelPen(QColor(255, 180, 0, 150));
		travelPen.setCosmetic(true);
		travelPen.setWidthF(1.5);
		travelPen.setStyle(Qt::DashLine);
		
		QFont numberFont = p->font();
		numberFont.setPixelSize(20);
		numberFont.setBold(true);
		p->setFont(numberFont);
		
		QPointF lastEnd(0, 0);
		for (int i = 0; i < structuredItems_.size(); ++i) {
			auto *item = structuredItems_[i];
			if (!item) continue;
			
			QPainterPath path = item->mapToScene(item->shape());
			if (path.isEmpty()) continue;
			
			// Get start/end points
			QPointF start = path.elementAt(0);
			QPointF end = path.elementAt(path.elementCount() - 1);
			
			// Draw travel line from last end to this start
			if (i > 0) {
				p->setPen(travelPen);
				p->drawLine(lastEnd, start);
			}
			
			// Draw order number at start point
			p->setPen(orderPen);
			QString numText = QString::number(i + 1);
			QFontMetricsF fm(numberFont);
			QRectF textRect = fm.boundingRect(numText);
			textRect.moveCenter(start);
			
			// Draw background circle
			qreal radius = std::max(textRect.width(), textRect.height()) * 0.7;
			p->setBrush(QColor(30, 30, 40, 220));
			p->drawEllipse(start, radius, radius);
			
			// Draw number
			p->setBrush(Qt::NoBrush);
			p->drawText(textRect, Qt::AlignCenter, numText);
			
			lastEnd = end;
		}
		
		p->restore();
	}

	if (guidesEnabled_) {
		p->save();
		QPen guidePen(QColor(0, 200, 220, 180));
		guidePen.setCosmetic(true);
		guidePen.setWidthF(1.0);
		p->setPen(guidePen);
		const QRectF r = mapToScene(viewport()->rect()).boundingRect();
		for (qreal x : vGuides_) {
			p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
		}
		for (qreal y : hGuides_) {
			p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
		}
		p->restore();
	}

	// Snap diagnostics overlay (debug aid for dragging/snapping issues).
	// During resize-handle transforms, show a dedicated label so it’s clear this snap
	// is coming from transform handle dragging rather than a drawing tool.
	if (snapDiagnosticsEnabled_ && snapDiagValid_ && !(transforming_ && transformMode_ == TransformMode::Resize)) {
		p->save();
		const qreal px = sceneUnitsPerPixel();
		const qreal r = 4.0 * px;
		const qreal cross = 10.0 * px;
		const QPointF a = snapDiagIn_;
		const QPointF b = snapDiagOut_;

		QPen inPen(QColor(255, 255, 255, 140));
		inPen.setCosmetic(true);
		inPen.setWidthF(1.0);
		QPen outPen(QColor(0, 200, 220, 220));
		outPen.setCosmetic(true);
		outPen.setWidthF(1.8);
		QPen linkPen(QColor(255, 180, 0, 180));
		linkPen.setCosmetic(true);
		linkPen.setWidthF(1.2);
		linkPen.setStyle(Qt::DashLine);

		// Input point.
		p->setPen(inPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(a, r, r);

		// Link if snapped.
		if (QLineF(a, b).length() > 1e-9) {
			p->setPen(linkPen);
			p->drawLine(a, b);
		}

		// Output point + crosshair.
		p->setPen(outPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(b, r, r);
		p->drawLine(QPointF(b.x() - cross, b.y()), QPointF(b.x() + cross, b.y()));
		p->drawLine(QPointF(b.x(), b.y() - cross), QPointF(b.x(), b.y() + cross));

		// Small label near the output point.
		QStringList tags;
		if (snapDiagPointObj_) tags << QStringLiteral("obj-point");
		else {
			if (snapDiagXObj_ || snapDiagYObj_) tags << QStringLiteral("obj-axis");
		}
		if (snapDiagXGrid_ || snapDiagYGrid_) tags << QStringLiteral("grid");
		if (tags.isEmpty()) tags << QStringLiteral("none");
		const QString msg = QStringLiteral("snap: %1  out=(%2, %3)")
			.arg(tags.join(QStringLiteral(", ")))
			.arg(b.x(), 0, 'f', 2)
			.arg(b.y(), 0, 'f', 2);

		QFont f = p->font();
		f.setPixelSize(12);
		p->setFont(f);
		QFontMetricsF fm(f);
		QRectF tr = fm.boundingRect(msg);
		const QPointF tp = b + QPointF(12.0 * px, 12.0 * px);
		tr.moveTopLeft(tp);
		tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
		p->setPen(Qt::NoPen);
		p->setBrush(QColor(0, 0, 0, 180));
		p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
		p->setPen(QColor(255, 255, 255, 230));
		p->setBrush(Qt::NoBrush);
		p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
		p->restore();
	}

	// Resize transform diagnostics: re-use the generic snap decision, but label it clearly.
	if (snapDiagnosticsEnabled_ && snapDiagValid_ && transforming_ && transformMode_ == TransformMode::Resize) {
		p->save();
		const qreal px = sceneUnitsPerPixel();
		const qreal r = 4.0 * px;
		const qreal cross = 10.0 * px;
		const QPointF a = snapDiagIn_;
		const QPointF b = snapDiagOut_;

		QPen inPen(QColor(255, 255, 255, 140));
		inPen.setCosmetic(true);
		inPen.setWidthF(1.0);
		QPen outPen(QColor(255, 140, 0, 230));
		outPen.setCosmetic(true);
		outPen.setWidthF(1.8);
		QPen linkPen(QColor(255, 140, 0, 160));
		linkPen.setCosmetic(true);
		linkPen.setWidthF(1.2);
		linkPen.setStyle(Qt::DashLine);

		// Input point.
		p->setPen(inPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(a, r, r);

		// Link if snapped.
		if (QLineF(a, b).length() > 1e-9) {
			p->setPen(linkPen);
			p->drawLine(a, b);
		}

		// Output point + crosshair.
		p->setPen(outPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(b, r, r);
		p->drawLine(QPointF(b.x() - cross, b.y()), QPointF(b.x() + cross, b.y()));
		p->drawLine(QPointF(b.x(), b.y() - cross), QPointF(b.x(), b.y() + cross));

		QStringList tags;
		if (snapDiagPointObj_) tags << QStringLiteral("obj-point");
		else {
			if (snapDiagXObj_ || snapDiagYObj_) tags << QStringLiteral("obj-axis");
		}
		if (snapDiagXGrid_ || snapDiagYGrid_) tags << QStringLiteral("grid");
		if (tags.isEmpty()) tags << QStringLiteral("none");
		const QString msg = QStringLiteral("resize-snap: %1  out=(%2, %3)")
			.arg(tags.join(QStringLiteral(", ")))
			.arg(b.x(), 0, 'f', 2)
			.arg(b.y(), 0, 'f', 2);

		QFont f = p->font();
		f.setPixelSize(12);
		p->setFont(f);
		QFontMetricsF fm(f);
		QRectF tr = fm.boundingRect(msg);
		const QPointF tp = b + QPointF(12.0 * px, 12.0 * px);
		tr.moveTopLeft(tp);
		tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
		p->setPen(Qt::NoPen);
		p->setBrush(QColor(0, 0, 0, 180));
		p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
		p->setPen(QColor(255, 255, 255, 230));
		p->setBrush(Qt::NoBrush);
		p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
		p->restore();
	}

	// Node editing diagnostics: show whether we used object/grid snap and/or weld snap.
	if (snapDiagnosticsEnabled_ && nodeDragging_ && nodeSnapDiagValid_) {
		p->save();
		const qreal px = sceneUnitsPerPixel();
		const qreal r = 4.0 * px;
		const qreal cross = 10.0 * px;
		const QPointF a = nodeSnapDiagIn_;
		const QPointF b = nodeSnapDiagOut_;

		QPen inPen(QColor(255, 255, 255, 110));
		inPen.setCosmetic(true);
		inPen.setWidthF(1.0);
		QPen outPen(QColor(0, 255, 120, 220));
		outPen.setCosmetic(true);
		outPen.setWidthF(1.8);
		QPen linkPen(QColor(0, 255, 120, 140));
		linkPen.setCosmetic(true);
		linkPen.setWidthF(1.2);
		linkPen.setStyle(Qt::DashLine);

		p->setPen(inPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(a, r, r);
		if (QLineF(a, b).length() > 1e-9) {
			p->setPen(linkPen);
			p->drawLine(a, b);
		}
		p->setPen(outPen);
		p->setBrush(Qt::NoBrush);
		p->drawEllipse(b, r, r);
		p->drawLine(QPointF(b.x() - cross, b.y()), QPointF(b.x() + cross, b.y()));
		p->drawLine(QPointF(b.x(), b.y() - cross), QPointF(b.x(), b.y() + cross));

		QStringList tags;
		if (nodeSnapDiagUsedWeld_) tags << QStringLiteral("weld");
		if (nodeSnapDiagPointObj_) tags << QStringLiteral("obj-point");
		else {
			if (nodeSnapDiagXObj_ || nodeSnapDiagYObj_) tags << QStringLiteral("obj-axis");
		}
		if (nodeSnapDiagXGrid_ || nodeSnapDiagYGrid_) tags << QStringLiteral("grid");
		if (tags.isEmpty()) tags << QStringLiteral("none");
		const QString msg = QStringLiteral("node-snap: %1  out=(%2, %3)")
			.arg(tags.join(QStringLiteral(", ")))
			.arg(b.x(), 0, 'f', 2)
			.arg(b.y(), 0, 'f', 2);

		QFont f = p->font();
		f.setPixelSize(12);
		p->setFont(f);
		QFontMetricsF fm(f);
		QRectF tr = fm.boundingRect(msg);
		const QPointF tp = b + QPointF(12.0 * px, 12.0 * px);
		tr.moveTopLeft(tp);
		tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
		p->setPen(Qt::NoPen);
		p->setBrush(QColor(0, 0, 0, 180));
		p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
		p->setPen(QColor(255, 255, 255, 230));
		p->setBrush(Qt::NoBrush);
		p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
		p->restore();
	}

	// Rotate transform diagnostics: show current delta angle and whether it was snapped.
	if (snapDiagnosticsEnabled_ && transforming_ && transformMode_ == TransformMode::Rotate && rotateDiagValid_) {
		p->save();
		const qreal px = sceneUnitsPerPixel();
		const QPointF at = rotateDiagCursor_;
		const QString msg = rotateDiagSnapped_
			? QStringLiteral("rotate: snapped  raw=%1 deg  out=%2 deg")
				.arg(rotateDiagDegRaw_, 0, 'f', 1)
				.arg(rotateDiagDegUsed_, 0, 'f', 1)
			: QStringLiteral("rotate: raw=%1 deg")
				.arg(rotateDiagDegUsed_, 0, 'f', 1);

		QFont f = p->font();
		f.setPixelSize(12);
		p->setFont(f);
		QFontMetricsF fm(f);
		QRectF tr = fm.boundingRect(msg);
		const QPointF tp = at + QPointF(12.0 * px, 12.0 * px);
		tr.moveTopLeft(tp);
		tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
		p->setPen(Qt::NoPen);
		p->setBrush(QColor(0, 0, 0, 180));
		p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
		p->setPen(QColor(255, 255, 255, 230));
		p->setBrush(Qt::NoBrush);
		p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
		p->restore();
	}

	// Text bend diagnostics: show whether we're snapping to a selected circle/ellipse and the current radius.
	if (snapDiagnosticsEnabled_ && transforming_ && transformMode_ == TransformMode::TextBend) {
		const int idx = textBendShapeIndex_;
		if (idx >= 0 && idx < structuredItems_.size()) {
			auto *txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[idx]);
			if (txt) {
				p->save();
				const qreal px = sceneUnitsPerPixel();
				const QPointF at = textBendHandleScenePoint(txt);
				const bool circleSnap = (textBendCircleIndex_ >= 0);
				const QString msg = circleSnap
					? QStringLiteral("textbend: circle  r=%1 mm")
						.arg(textBendPreviewRadius_, 0, 'f', 2)
					: QStringLiteral("textbend: free  r=%1 mm")
						.arg(textBendPreviewRadius_, 0, 'f', 2);

				QFont f = p->font();
				f.setPixelSize(12);
				p->setFont(f);
				QFontMetricsF fm(f);
				QRectF tr = fm.boundingRect(msg);
				const QPointF tp = at + QPointF(12.0 * px, 12.0 * px);
				tr.moveTopLeft(tp);
				tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
				p->setPen(Qt::NoPen);
				p->setBrush(QColor(0, 0, 0, 180));
				p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
				p->setPen(QColor(255, 255, 255, 230));
				p->setBrush(Qt::NoBrush);
				p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
				p->restore();
			}
		}
	}

	// Snap diagnostics for object dragging (move snapping happens in IndexedItemBase::itemChange).
	if (snapDiagnosticsEnabled_) {
		const laserapp::IndexedItemBase *best = nullptr;
		for (const auto *it : structuredItems_) {
			if (!it) continue;
			if (it->isDragging() && it->hasSnapDiagnostics()) {
				best = it;
				break;
			}
		}
		if (!best) {
			for (const auto *it : structuredItems_) {
				if (!it) continue;
				if (it->isSelected() && it->hasSnapDiagnostics()) {
					best = it;
					break;
				}
			}
		}

		if (best) {
			p->save();
			const qreal px = sceneUnitsPerPixel();
			const qreal r = 4.0 * px;
			const qreal cross = 10.0 * px;
			const QPointF a = best->snapDiagIn();
			const QPointF b = best->snapDiagOut();

			QPen inPen(QColor(255, 255, 255, 110));
			inPen.setCosmetic(true);
			inPen.setWidthF(1.0);
			QPen outPen(QColor(220, 0, 220, 220));
			outPen.setCosmetic(true);
			outPen.setWidthF(1.8);
			QPen linkPen(QColor(220, 0, 220, 140));
			linkPen.setCosmetic(true);
			linkPen.setWidthF(1.2);
			linkPen.setStyle(Qt::DashLine);

			p->setPen(inPen);
			p->setBrush(Qt::NoBrush);
			p->drawEllipse(a, r, r);

			if (QLineF(a, b).length() > 1e-9) {
				p->setPen(linkPen);
				p->drawLine(a, b);
			}

			p->setPen(outPen);
			p->setBrush(Qt::NoBrush);
			p->drawEllipse(b, r, r);
			p->drawLine(QPointF(b.x() - cross, b.y()), QPointF(b.x() + cross, b.y()));
			p->drawLine(QPointF(b.x(), b.y() - cross), QPointF(b.x(), b.y() + cross));

			QStringList tags;
			if (best->snapDiagPointObj()) tags << QStringLiteral("obj-point");
			else {
				if (best->snapDiagXObj() || best->snapDiagYObj()) tags << QStringLiteral("obj-axis");
			}
			if (best->snapDiagXGrid() || best->snapDiagYGrid()) tags << QStringLiteral("grid");
			if (tags.isEmpty()) tags << QStringLiteral("none");
			const QString msg = QStringLiteral("move-snap: %1  out=(%2, %3)")
				.arg(tags.join(QStringLiteral(", ")))
				.arg(b.x(), 0, 'f', 2)
				.arg(b.y(), 0, 'f', 2);

			QFont f = p->font();
			f.setPixelSize(12);
			p->setFont(f);
			QFontMetricsF fm(f);
			QRectF tr = fm.boundingRect(msg);
			const QPointF tp = b + QPointF(12.0 * px, -18.0 * px);
			tr.moveTopLeft(tp);
			tr.adjust(-4.0 * px, -2.0 * px, 4.0 * px, 2.0 * px);
			p->setPen(Qt::NoPen);
			p->setBrush(QColor(0, 0, 0, 180));
			p->drawRoundedRect(tr, 3.0 * px, 3.0 * px);
			p->setPen(QColor(255, 255, 255, 230));
			p->setBrush(Qt::NoBrush);
			p->drawText(tr.adjusted(4.0 * px, 0, -4.0 * px, 0), Qt::AlignVCenter | Qt::AlignLeft, msg);
			p->restore();
		}
	}

	if (!structuredMode_ || tool_ != Tool::Select) {
		return;
	}
	QRectF bounds;
	if (!selectionShapeBounds(bounds)) {
		return;
	}
	const qreal px = sceneUnitsPerPixel();
	const qreal handleSizeScene = 10.0 * px;
	const qreal rotRadius = 5.0 * px;

	p->save();
	QPen box(QColor(0, 120, 215));
	box.setCosmetic(true);
	box.setWidthF(1.0);
	box.setStyle(Qt::DashLine);
	p->setPen(box);
	p->setBrush(Qt::NoBrush);
	QPainterPath selectionOutline;
	for (auto *item : structuredItems_) {
		if (!item || !item->isSelected()) {
			continue;
		}
		selectionOutline.addPath(item->mapToScene(item->shape()));
	}
	if (!selectionOutline.isEmpty()) {
		p->drawPath(selectionOutline);
	}

	QPen solid(QColor(0, 120, 215));
	solid.setCosmetic(true);
	solid.setWidthF(1.0);
	p->setPen(solid);
	p->setBrush(Qt::white);
	const auto pts = handlePointsForBounds(bounds);
	for (const auto &hp : pts) {
		const TransformHandle h = hp.first;
		const QPointF pt = hp.second;
		if (h == TransformHandle::Rotate) {
			p->setBrush(Qt::NoBrush);
			const QPointF tc(bounds.center().x(), bounds.top());
			p->drawLine(tc, pt);
			p->setBrush(Qt::white);
			p->drawEllipse(pt, rotRadius, rotRadius);
		} else {
			p->drawRect(handleRectAt(pt, handleSizeScene));
		}
	}

	// Text bend handle (single text OR text+circle selection)
	int textIdx = -1;
	int circleIdx = -1;
	laserapp::TextItem *txt = selectedSingleTextItem(textIdx);
	if (!txt) {
		if (selectedTextAndCircle(textIdx, circleIdx) && textIdx >= 0 && textIdx < structuredItems_.size()) {
			txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[textIdx]);
		}
	}
	if (txt) {
		const QPointF baselineScene = txt->mapToScene(txt->baselineLocal());
		const QPointF bendPt = textBendHandleScenePoint(txt);
		p->setBrush(Qt::NoBrush);
		p->drawLine(baselineScene, bendPt);
		p->setBrush(Qt::white);
		p->drawEllipse(bendPt, rotRadius, rotRadius);
	}
	p->restore();
}

