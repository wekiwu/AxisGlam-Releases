// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "image_item.h"
#include <QGraphicsScene>
#include <QGraphicsItem>
#include <QPainterPath>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QToolButton>
#include <cmath>

void SvgView::ensureDrawPreview() {
	if (drawPreview_) {
		return;
	}
	drawPreview_ = scene_.addPath(QPainterPath());
	QPen p(QColor(0, 120, 215));
	p.setStyle(Qt::DashLine);
	p.setCosmetic(true);
	p.setWidthF(0);
	drawPreview_->setPen(p);
	drawPreview_->setBrush(Qt::NoBrush);
	drawPreview_->setAcceptedMouseButtons(Qt::NoButton);
	drawPreview_->setAcceptHoverEvents(false);
	drawPreview_->setZValue(1e9);
}

void SvgView::updateDrawPreview(const QPointF &scenePos, Qt::KeyboardModifiers modifiers) {
	if (!drawPreview_) {
		return;
	}
	QPainterPath p;
	switch (tool_) {
		case Tool::EditNodes:
			break;
		case Tool::Crop:
			break;
		case Tool::Rect: {
			const bool constrainAspect = (modifiers & Qt::ShiftModifier) || drawAspectLocked_;
			if (constrainAspect) {
				qreal dx = scenePos.x() - drawStartScene_.x();
				qreal dy = scenePos.y() - drawStartScene_.y();
				qreal size = qMax(qAbs(dx), qAbs(dy));
				qreal sx = (dx >= 0) ? 1 : -1;
				qreal sy = (dy >= 0) ? 1 : -1;
				QRectF r(drawStartScene_.x(), drawStartScene_.y(), size * sx, size * sy);
				r = r.normalized();
				p.addRect(r);
			} else {
				QRectF r(drawStartScene_, scenePos);
				r = r.normalized();
				p.addRect(r);
			}
			break;
		}
		case Tool::Circle: {
			const bool constrainAspect = (modifiers & Qt::ShiftModifier) || drawAspectLocked_;
			if (constrainAspect) {
				qreal dx = scenePos.x() - drawStartScene_.x();
				qreal dy = scenePos.y() - drawStartScene_.y();
				qreal radius = qMax(qAbs(dx), qAbs(dy));
				p.addEllipse(drawStartScene_, radius, radius);
			} else {
				const qreal dx = scenePos.x() - drawStartScene_.x();
				const qreal dy = scenePos.y() - drawStartScene_.y();
				const qreal radius = std::sqrt(dx * dx + dy * dy);
				p.addEllipse(drawStartScene_, radius, radius);
			}
			break;
		}
		case Tool::Line:
			p.moveTo(drawStartScene_);
			p.lineTo(scenePos);
			break;
		case Tool::Pencil: {
			if (!pencilHasLast_) {
				drawPath_ = QPainterPath();
				drawPath_.moveTo(drawStartScene_);
				pencilLastScene_ = drawStartScene_;
				pencilHasLast_ = true;
			}
			const qreal minDist = qMax<qreal>(0.01, pencilPointSpacingMm_);
			if (QLineF(pencilLastScene_, scenePos).length() >= minDist) {
				drawPath_.lineTo(scenePos);
				pencilLastScene_ = scenePos;
			}
			p = drawPath_;
			break;
		}
		case Tool::BezierPen:
			// Bezier pen uses its own preview system.
			break;
		case Tool::Select:
			break;
		case Tool::Text:
		case Tool::Measure:
			break;
	}
	drawPreview_->setPath(p);
}

void SvgView::finalizeShape(const QPointF &scenePos, Qt::KeyboardModifiers modifiers) {
	if (!onShapeCreated) {
		return;
	}

	laserapp::SvgShape shape;
	shape.translate = QPointF(0, 0);
	shape.style.stroke = Qt::white;
	shape.style.strokeWidth = newShapeStrokeWidthMm_;
	shape.style.fillNone = true;

	switch (tool_) {
		case Tool::EditNodes:
			return;
		case Tool::Crop:
			return;
		case Tool::Rect: {
			QRectF r;
			const bool constrainAspect = (modifiers & Qt::ShiftModifier) || drawAspectLocked_;
			if (constrainAspect) {
				// Shift held: create perfect square
				qreal dx = scenePos.x() - drawStartScene_.x();
				qreal dy = scenePos.y() - drawStartScene_.y();
				qreal size = qMax(qAbs(dx), qAbs(dy));
				qreal sx = (dx >= 0) ? 1 : -1;
				qreal sy = (dy >= 0) ? 1 : -1;
				r = QRectF(drawStartScene_.x(), drawStartScene_.y(), size * sx, size * sy);
			} else {
				r = QRectF(drawStartScene_, scenePos);
			}
			r = r.normalized();
			if (r.width() < 1e-3 || r.height() < 1e-3) {
				return;
			}
			shape.type = laserapp::SvgShapeType::Rect;
			shape.rect = r;
			break;
		}
		case Tool::Circle: {
			const qreal dx = scenePos.x() - drawStartScene_.x();
			const qreal dy = scenePos.y() - drawStartScene_.y();
			qreal r;
			const bool constrainAspect = (modifiers & Qt::ShiftModifier) || drawAspectLocked_;
			if (constrainAspect) {
				// Shift held: use max of dx/dy as radius (matches preview)
				r = qMax(qAbs(dx), qAbs(dy));
			} else {
				r = std::sqrt(dx * dx + dy * dy);
			}
			if (r < 1e-3) {
				return;
			}
			shape.type = laserapp::SvgShapeType::Circle;
			shape.p1 = drawStartScene_;
			shape.rect = QRectF(0, 0, r, 0);
			break;
		}
		case Tool::Line: {
			if (QLineF(drawStartScene_, scenePos).length() < 1e-3) {
				return;
			}
			shape.type = laserapp::SvgShapeType::Line;
			shape.p1 = drawStartScene_;
			shape.p2 = scenePos;
			break;
		}
		case Tool::Pencil: {
			if (drawPath_.isEmpty()) {
				return;
			}
			QVector<QPointF> pts;
			pts.reserve(drawPath_.elementCount());
			for (int i = 0; i < drawPath_.elementCount(); ++i) {
				const auto e = drawPath_.elementAt(i);
				const QPointF p(e.x, e.y);
				if (pts.isEmpty() || QLineF(pts.last(), p).length() > 1e-6) {
					pts.push_back(p);
				}
			}
			if (pts.size() < 2) {
				return;
			}
			const qreal closeDist = qMax<qreal>(0.0, pencilAutoCloseDistanceMm_);
			const bool shouldClose = (QLineF(pts.first(), pts.last()).length() <= closeDist);

			auto perpDist = [](const QPointF &p, const QPointF &a, const QPointF &b) -> double {
				const double dx = b.x() - a.x();
				const double dy = b.y() - a.y();
				const double denom = dx * dx + dy * dy;
				if (denom <= 1e-12) {
					return std::hypot(p.x() - a.x(), p.y() - a.y());
				}
				const double t = ((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / denom;
				const double px = a.x() + t * dx;
				const double py = a.y() + t * dy;
				return std::hypot(p.x() - px, p.y() - py);
			};

			auto rdp = [&](const QVector<QPointF> &in, double eps) -> QVector<QPointF> {
				if (in.size() <= 2 || eps <= 0.0) return in;
				QVector<char> keep(in.size(), 0);
				keep[0] = 1;
				keep[in.size() - 1] = 1;
				QVector<QPair<int, int>> stack;
				stack.reserve(64);
				stack.push_back({0, in.size() - 1});
				while (!stack.isEmpty()) {
					const auto seg = stack.takeLast();
					const int a = seg.first;
					const int b = seg.second;
					double bestD = 0.0;
					int bestI = -1;
					for (int i = a + 1; i < b; ++i) {
						const double d = perpDist(in[i], in[a], in[b]);
						if (d > bestD) {
							bestD = d;
							bestI = i;
						}
					}
					if (bestI >= 0 && bestD > eps) {
						keep[bestI] = 1;
						stack.push_back({a, bestI});
						stack.push_back({bestI, b});
					}
				}
				QVector<QPointF> out;
				out.reserve(in.size());
				for (int i = 0; i < in.size(); ++i) {
					if (keep[i]) out.push_back(in[i]);
				}
				return out;
			};

			const double eps = qMax<double>(0.0, double(pencilSimplifyMm_));
			QVector<QPointF> simp = rdp(pts, eps);
			if (simp.size() < 2) simp = pts;

			QPainterPath out;
			out.moveTo(simp.first());
			for (int i = 1; i < simp.size(); ++i) {
				out.lineTo(simp[i]);
			}
			if (shouldClose) {
				out.closeSubpath();
			}
			shape.type = laserapp::SvgShapeType::Path;
			shape.path = out;
			break;
		}
		case Tool::BezierPen:
			// Bezier pen has its own finalization.
			return;
		case Tool::Text:
		case Tool::Measure:
			return;
		case Tool::Select:
			return;
	}

	onShapeCreated(shape);
}

void SvgView::cancelDrawing() {
	drawing_ = false;
	drawPath_ = QPainterPath();
	if (drawPreview_) {
		scene_.removeItem(drawPreview_);
		delete drawPreview_;
		drawPreview_ = nullptr;
	}
	// Also cancel any bezier drawing in progress.
	clearBezierPreview();
	bezierAnchors_.clear();
	bezierDragging_ = false;
}

void SvgView::clearBezierPreview() {
	if (bezierPreview_) {
		scene_.removeItem(bezierPreview_);
		delete bezierPreview_;
		bezierPreview_ = nullptr;
	}
	for (auto *item : bezierHandleItems_) {
		scene_.removeItem(item);
		delete item;
	}
	bezierHandleItems_.clear();
	for (auto *item : bezierHandleLines_) {
		scene_.removeItem(item);
		delete item;
	}
	bezierHandleLines_.clear();
}

void SvgView::updateBezierPreview(const QPointF &currentPos) {
	// Build the path from anchors.
	QPainterPath path;
	if (bezierAnchors_.isEmpty()) {
		if (bezierPreview_) bezierPreview_->setPath(path);
		return;
	}

	path.moveTo(bezierAnchors_[0].pos);
	for (int i = 1; i < bezierAnchors_.size(); ++i) {
		const BezierAnchor &prev = bezierAnchors_[i - 1];
		const BezierAnchor &curr = bezierAnchors_[i];
		const QPointF c1 = prev.pos + prev.handleOut;
		const QPointF c2 = curr.pos + curr.handleIn;
		path.cubicTo(c1, c2, curr.pos);
	}

	// If we're currently dragging, show a preview segment to currentPos.
	if (bezierDragging_ && !bezierAnchors_.isEmpty()) {
		const BezierAnchor &last = bezierAnchors_.last();
		const QPointF c1 = last.pos + last.handleOut;
		// The incoming handle mirrors the drag direction.
		const QPointF dragDelta = currentPos - bezierDragStart_;
		const QPointF c2 = currentPos - dragDelta;
		path.cubicTo(c1, c2, currentPos);
	} else if (!bezierAnchors_.isEmpty()) {
		// Show a tentative straight line to current mouse position.
		const BezierAnchor &last = bezierAnchors_.last();
		path.lineTo(currentPos);
	}

	if (!bezierPreview_) {
		bezierPreview_ = new QGraphicsPathItem();
		QPen pen(Qt::cyan, 0);
		pen.setCosmetic(true);
		bezierPreview_->setPen(pen);
		bezierPreview_->setBrush(Qt::NoBrush);
		bezierPreview_->setZValue(100);
		scene_.addItem(bezierPreview_);
	}
	bezierPreview_->setPath(path);

	// Update handle visuals.
	for (auto *item : bezierHandleItems_) {
		scene_.removeItem(item);
		delete item;
	}
	bezierHandleItems_.clear();
	for (auto *item : bezierHandleLines_) {
		scene_.removeItem(item);
		delete item;
	}
	bezierHandleLines_.clear();

	const qreal handleRadius = 4.0 * sceneUnitsPerPixel();
	QPen handlePen(Qt::white, 0);
	handlePen.setCosmetic(true);
	QPen linePen(Qt::gray, 0);
	linePen.setCosmetic(true);

	for (int i = 0; i < bezierAnchors_.size(); ++i) {
		const BezierAnchor &a = bezierAnchors_[i];
		// Draw anchor point.
		auto *anchor = new QGraphicsEllipseItem(
			a.pos.x() - handleRadius, a.pos.y() - handleRadius,
			handleRadius * 2, handleRadius * 2);
		anchor->setPen(handlePen);
		anchor->setBrush(Qt::cyan);
		anchor->setZValue(101);
		scene_.addItem(anchor);
		bezierHandleItems_.push_back(anchor);

		// Draw control handles if they're non-zero.
		if (!a.handleIn.isNull()) {
			const QPointF hPos = a.pos + a.handleIn;
			auto *line = new QGraphicsLineItem(QLineF(a.pos, hPos));
			line->setPen(linePen);
			line->setZValue(100);
			scene_.addItem(line);
			bezierHandleLines_.push_back(line);

			auto *handle = new QGraphicsEllipseItem(
				hPos.x() - handleRadius * 0.7, hPos.y() - handleRadius * 0.7,
				handleRadius * 1.4, handleRadius * 1.4);
			handle->setPen(handlePen);
			handle->setBrush(Qt::white);
			handle->setZValue(101);
			scene_.addItem(handle);
			bezierHandleItems_.push_back(handle);
		}
		if (!a.handleOut.isNull()) {
			const QPointF hPos = a.pos + a.handleOut;
			auto *line = new QGraphicsLineItem(QLineF(a.pos, hPos));
			line->setPen(linePen);
			line->setZValue(100);
			scene_.addItem(line);
			bezierHandleLines_.push_back(line);

			auto *handle = new QGraphicsEllipseItem(
				hPos.x() - handleRadius * 0.7, hPos.y() - handleRadius * 0.7,
				handleRadius * 1.4, handleRadius * 1.4);
			handle->setPen(handlePen);
			handle->setBrush(Qt::white);
			handle->setZValue(101);
			scene_.addItem(handle);
			bezierHandleItems_.push_back(handle);
		}
	}
}

void SvgView::finalizeBezierPath(bool closePath) {
	if (bezierAnchors_.size() < 2) {
		clearBezierPreview();
		bezierAnchors_.clear();
		return;
	}

	// Build the final path.
	QPainterPath path;
	path.moveTo(bezierAnchors_[0].pos);
	for (int i = 1; i < bezierAnchors_.size(); ++i) {
		const BezierAnchor &prev = bezierAnchors_[i - 1];
		const BezierAnchor &curr = bezierAnchors_[i];
		const QPointF c1 = prev.pos + prev.handleOut;
		const QPointF c2 = curr.pos + curr.handleIn;
		path.cubicTo(c1, c2, curr.pos);
	}

	if (closePath && bezierAnchors_.size() >= 2) {
		// Close back to the first anchor.
		const BezierAnchor &last = bezierAnchors_.last();
		const BezierAnchor &first = bezierAnchors_.first();
		const QPointF c1 = last.pos + last.handleOut;
		const QPointF c2 = first.pos + first.handleIn;
		path.cubicTo(c1, c2, first.pos);
		path.closeSubpath();
	}

	clearBezierPreview();
	bezierAnchors_.clear();
	bezierDragging_ = false;

	if (onShapeCreated) {
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = path;
		shape.translate = QPointF(0, 0);
		shape.style.stroke = Qt::white;
		shape.style.strokeWidth = newShapeStrokeWidthMm_;
		shape.style.fillNone = true;
		onShapeCreated(shape);
	}
}

void SvgView::clearStructured() {
	// Cancel in-flight interactive operations that hold raw pointers to
	// structuredItems_ entries.  If these aren't cancelled before we delete
	// the items below, stale pointers cause use-after-free crashes.
	cancelGroupMove();
	if (marqueeSelecting_) {
		marqueeSelecting_ = false;
		if (marqueeRubberBand_) marqueeRubberBand_->hide();
	}
	marqueeInitialSelection_.clear();
	if (transforming_) endTransform(false);

	// Increment generation counter to invalidate any pending async callbacks
	++structuredGeneration_;

	// Clear the scene selection BEFORE blocking signals so Qt's internal
	// selected-items list is emptied cleanly.  If we skip this, removeItem()
	// under a QSignalBlocker can leave the internal list referencing items
	// that are about to be deleted, and the next clearSelection() or
	// selectionChanged emission will dereference a dangling pointer.
	scene_.clearSelection();

	// Removing items can trigger QGraphicsScene::selectionChanged repeatedly.
	// That signal ends up iterating structuredItems_ again, which can re-enter
	// while we are deleting items and cause use-after-free crashes.
	QSignalBlocker blocker(&scene_);

	// Clean up any stray "auto-split" overlay items that may have been added
	// during image auto-split operations. These are tagged with data(0) = "auto-split".
	QList<QGraphicsItem *> toRemove;
	for (QGraphicsItem *item : scene_.items()) {
		if (item && item->data(0).toString() == QStringLiteral("auto-split")) {
			toRemove.append(item);
		}
	}
	for (QGraphicsItem *item : toRemove) {
		scene_.removeItem(item);
		delete item;
	}

	for (auto *item : structuredItems_) {
		scene_.removeItem(item);
		delete item;
	}
	structuredItems_.clear();
	hasStructuredDocCache_ = false;
	structuredDocCache_ = laserapp::SvgDocument();
	clearNodeHandles();
}

void SvgView::dragEnterEvent(QDragEnterEvent *event) {
	if (!event) return;
	
	// Check if the drag contains file paths or image data
	const QMimeData *mimeData = event->mimeData();
	if (!mimeData) return;

	// Accept if files are being dragged
	if (mimeData->hasUrls()) {
		// Check if any of the URLs point to image or vector files
		const auto urls = mimeData->urls();
		for (const QUrl &url : urls) {
			const QString path = url.toLocalFile();
			if (!path.isEmpty()) {
				const QString suffix = QFileInfo(path).suffix().toLower();
				if (suffix == QLatin1String("png") || suffix == QLatin1String("jpg") ||
					suffix == QLatin1String("jpeg") || suffix == QLatin1String("bmp") ||
					suffix == QLatin1String("gif") || suffix == QLatin1String("tiff") ||
					suffix == QLatin1String("svg") || suffix == QLatin1String("dxf") ||
					suffix == QLatin1String("hpgl") || suffix == QLatin1String("plt") ||
					suffix == QLatin1String("gcode") || suffix == QLatin1String("nc")) {
					event->acceptProposedAction();
					return;
				}
			}
		}
	}

	// Also accept if image data is being pasted
	if (mimeData->hasImage()) {
		event->acceptProposedAction();
		return;
	}

	event->ignore();
}

void SvgView::dragMoveEvent(QDragMoveEvent *event) {
	if (!event) return;
	event->acceptProposedAction();
}

void SvgView::dropEvent(QDropEvent *event) {
	if (!event) return;
	
	const QMimeData *mimeData = event->mimeData();
	if (!mimeData) return;

	QStringList imagePaths;
	QStringList filePaths;  // SVG, DXF, G-code etc. — open as project files

	// Handle dropped files
	if (mimeData->hasUrls()) {
		const auto urls = mimeData->urls();
		for (const QUrl &url : urls) {
			const QString path = url.toLocalFile();
			if (!path.isEmpty()) {
				const QString suffix = QFileInfo(path).suffix().toLower();
				if (suffix == QLatin1String("png") || suffix == QLatin1String("jpg") ||
					suffix == QLatin1String("jpeg") || suffix == QLatin1String("bmp") ||
					suffix == QLatin1String("gif") || suffix == QLatin1String("tiff")) {
					imagePaths.append(path);
				} else if (suffix == QLatin1String("svg") || suffix == QLatin1String("dxf") ||
						   suffix == QLatin1String("hpgl") || suffix == QLatin1String("plt") ||
						   suffix == QLatin1String("gcode") || suffix == QLatin1String("nc")) {
					filePaths.append(path);
				}
			}
		}
	}

	// Handle pasted images from clipboard
	if (mimeData->hasImage()) {
		const QImage image = qvariant_cast<QImage>(mimeData->imageData());
		if (!image.isNull()) {
			// Save image to a temporary file
			const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
			const QString tempPath = QDir(tempDir).filePath(
				QString("LaserApp_paste_%1.png").arg(QDateTime::currentMSecsSinceEpoch()));
			if (image.save(tempPath, "PNG")) {
				imagePaths.append(tempPath);
			}
		}
	}

	bool accepted = false;

	if (!imagePaths.isEmpty() && onImagesDropped) {
		onImagesDropped(imagePaths);
		accepted = true;
	}

	if (!filePaths.isEmpty() && onFilesDropped) {
		onFilesDropped(filePaths);
		accepted = true;
	}

	if (accepted) {
		event->acceptProposedAction();
	} else {
		event->ignore();
	}
}

void SvgView::setProcessButtonVisible(bool visible) {
	if (processButton_) {
		processButton_->setVisible(visible);
	}
}

bool SvgView::isProcessButtonVisible() const {
	return processButton_ ? processButton_->isVisible() : false;
}

void SvgView::setWorkspaceModeIndex(int modeIndex) {
	workspaceModeIndex_ = qBound(0, modeIndex, 2);

	if (workspaceMode2dButton_) {
		workspaceMode2dButton_->setChecked(workspaceModeIndex_ == 0);
		workspaceMode2dButton_->setEnabled(workspaceModeIndex_ != 0);
	}
	if (workspaceMode3dButton_) {
		workspaceMode3dButton_->setChecked(workspaceModeIndex_ == 1);
		workspaceMode3dButton_->setEnabled(workspaceModeIndex_ != 1);
	}
	if (workspaceModeManufactureButton_) {
		workspaceModeManufactureButton_->setChecked(workspaceModeIndex_ == 2);
		workspaceModeManufactureButton_->setEnabled(workspaceModeIndex_ != 2);
	}
}

int SvgView::workspaceModeIndex() const {
	return workspaceModeIndex_;
}

void SvgView::setWorkspaceModeButtonsVisible(bool visible) {
	workspaceModeButtonsVisible_ = visible;
	viewport()->update();
}

bool SvgView::workspaceModeButtonsVisible() const {
	return workspaceModeButtonsVisible_;
}

void SvgView::setTextPreviewPath(const QPainterPath &path, const QPointF &scenePos) {
	if (!scene()) return;
	if (!textPreviewItem_) {
		textPreviewItem_ = new QGraphicsPathItem();
		textPreviewItem_->setZValue(9999);
		scene()->addItem(textPreviewItem_);
	}
	QPainterPath translated = path;
	translated.translate(scenePos);
	textPreviewItem_->setPath(translated);
	QPen pen(QColor(64, 180, 255, 180), 0.5, Qt::DashLine);
	textPreviewItem_->setPen(pen);
	textPreviewItem_->setBrush(QColor(64, 180, 255, 30));
	textPreviewItem_->setVisible(true);
}

void SvgView::clearTextPreview() {
	if (textPreviewItem_) {
		if (scene()) scene()->removeItem(textPreviewItem_);
		delete textPreviewItem_;
		textPreviewItem_ = nullptr;
	}
}
