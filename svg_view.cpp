// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "svg_view.h"
#include "raster_toolchain.h"
#include "gcode_export.h"
#include "thread_safe_delete.h"
#include "data_uri_utils.h"
#include "cairo_renderer.h"
#include <clipper2/clipper.h>

#include "svg_image_utils.h"
#include "misc_helpers.h"

#include <QtCore/QBuffer>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QSettings>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QXmlStreamReader>
#include <QtCore/QXmlStreamWriter>

#include <QtGui/QImageReader>
#include <QtGui/QImageWriter>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QtCore/QElapsedTimer>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPalette>
#include <QtGui/QFontMetricsF>
#include <QtGui/QTransform>
#include <QtGui/QWheelEvent>

#include <QtWidgets/QGestureEvent>
#include <QtWidgets/QPinchGesture>
#include <QTouchEvent>

#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFontComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QRubberBand>
#include <QtWidgets/QPushButton>

#include <QtWidgets/QGraphicsSceneMouseEvent>

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>

#include <QRegularExpression>

#include <cmath>


#include "svg_view_internal.h"

// Forward declaration - defined later in this file
static QPainterPath localPathForShape(const laserapp::SvgShape &shape);

qreal SvgView::sceneUnitsPerPixel() const {
	const QPointF s0 = mapToScene(QPoint(0, 0));
	const QPointF s1 = mapToScene(QPoint(1, 0));
	const qreal d = QLineF(s0, s1).length();
	return (d > 0.0) ? d : 1.0;
}

void SvgView::setTool(Tool tool) {
	try {
		tool_ = tool;
		cancelDrawing();

		// Notify listener of tool change (e.g. for toolbar button state)
		if (onToolChanged) onToolChanged(tool_);

		if (tool_ != Tool::EditNodes) {
			clearNodeHandles();
			clearExternalPreview();
			flushPendingNodeCommit();
		}
		setDragMode(QGraphicsView::NoDrag);

		// Crop tool: prevent accidental shape movement and enable image crop editing.
		const bool cropMode = (tool_ == Tool::Crop);
		for (auto *item : structuredItems_) {
			if (!item) continue;
			item->setFlag(QGraphicsItem::ItemIsMovable, !cropMode);
			if (auto *img = dynamic_cast<laserapp::ImageItem *>(item)) {
				img->setCropEditMode(cropMode);
				double aspect = 0.0;
				if (cropMode && hasStructuredDocCache_) {
					const int idx = img->shapeIndex();
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						const int preset = structuredDocCache_.shapes[idx].cropPreset;
						switch (preset) {
							case 1: aspect = 1.0; break;          // 1:1
							case 2: aspect = 4.0 / 3.0; break;    // 4:3
							case 3: aspect = 3.0 / 2.0; break;    // 3:2
							case 4: aspect = 16.0 / 9.0; break;   // 16:9
							default: aspect = 0.0; break;         // custom/free
						}
					}
				}
				img->setCropAspectLock(aspect);
			}
		}

		if (tool_ != Tool::Measure) {
			measuring_ = false;
			if (measureLine_) measureLine_->setVisible(false);
			if (measureText_) measureText_->setVisible(false);
			if (onMeasureDistanceChanged) onMeasureDistanceChanged(0.0);
		}

		if (tool_ == Tool::EditNodes) {
			setFocus(Qt::OtherFocusReason);
			updateNodeHandles();
		}
	} catch (const std::exception &e) {
		qCritical() << "SvgView::setTool EXCEPTION:" << e.what();
		// Reset to safe state
		tool_ = Tool::Select;
		clearNodeHandles();
		clearExternalPreview();
	} catch (...) {
		qCritical() << "SvgView::setTool UNKNOWN EXCEPTION";
		// Reset to safe state
		tool_ = Tool::Select;
		clearNodeHandles();
		clearExternalPreview();
	}
}

SvgView::Tool SvgView::tool() const { return tool_; }

bool SvgView::isStructuredMode() const { return structuredMode_; }

void SvgView::setResourceBaseDir(QString dir) { resourceBaseDir_ = std::move(dir); }

void SvgView::setDrawAspectLocked(bool enabled) {
	drawAspectLocked_ = enabled;
}

bool SvgView::drawAspectLocked() const {
	return drawAspectLocked_;
}

void SvgView::setRasterDpi(int dpi) {
	rasterDpi_ = qMax(1, dpi);
}

void SvgView::setWorkAreaRect(const QRectF &rectMm) {
	workAreaRect_ = rectMm;
	if (!workAreaRect_.isValid() || workAreaRect_.isEmpty()) {
		workAreaRect_ = QRectF(0, 0, 400.0, 400.0);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

QRectF SvgView::workAreaRect() const { return workAreaRect_; }

QVector<int> SvgView::selectedShapeIndices() const {
	QVector<int> out;
	out.reserve(structuredItems_.size());
	for (auto *item : structuredItems_) {
		if (item && item->isSelected()) {
			const int idx = item->shapeIndex();
			// Filter out invalid indices (e.g., fallback items created with index -1 or 0)
			if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
				out.push_back(idx);
			}
		}
	}
	return out;
}

void SvgView::setSelectedShapeIndices(const QVector<int> &indices) {
	QSet<int> set;
	for (int idx : indices) {
		set.insert(idx);
	}
	for (auto *item : structuredItems_) {
		if (!item) {
			continue;
		}
		const int itemIdx = item->shapeIndex();
		// Only select items with valid indices
		const bool shouldSelect = (itemIdx >= 0 && itemIdx < structuredDocCache_.shapes.size()) &&
								   set.contains(itemIdx);
		item->setSelected(shouldSelect);
	}
	viewport()->update();
}

void SvgView::loadSvg(const QByteArray &svg) {
	clearStructured();
	structuredMode_ = false;
	cancelDrawing();
	clearNodeHandles();
	clearExternalPreview();
	svgItem_.setVisible(true);
	{
		// Keep a copy of the original raw SVG bytes so we can rasterize
		// individual elements using the original defs/filters when needed.
		rawSvgBytes_ = svg;
		QElapsedTimer _t_renderer; _t_renderer.start();
		auto renderer = std::make_unique<QSvgRenderer>(svg);
#ifdef QT_DEBUG
		qDebug() << "SvgView::loadSvg: QSvgRenderer constructor ms:" << _t_renderer.elapsed();
#endif
		if (!renderer->isValid()) {
			renderer_.reset();
			svgItem_.setSharedRenderer(nullptr);
			scene_.setSceneRect(QRectF(0, 0, 1, 1));
			viewport()->update();
			return;
		}
		renderer_ = std::move(renderer);
		svgItem_.setSharedRenderer(renderer_.get());
#ifdef QT_DEBUG
		qDebug() << "SvgView::loadSvg: setSharedRenderer done";
#endif

		// For preview-only SVGs (no structured shapes), rasterize the full
		// document here and create an ImageItem cropped to the tight
		// non-transparent bounding box. This ensures the on-canvas placement
		// and transparent background matches the visual preview.
		QSize target = renderer_->defaultSize();
		if (target.isEmpty()) target = QSize(2048, 2048);
		target = svg_image_utils::clampRasterSize(target.width(), target.height());
		// Allow Cairo/librsvg rasterization when the user has enabled it.
		QSettings s("AxisGlam", "AxisGlam");
		const bool useCairo = s.value("Renderer/UseCairo", false).toBool();
		QImage fullImg;
		if (useCairo) {
			QImage cairoImg;
			if (laserapp::renderSvgBytesWithCairo(svg, cairoImg, target)) {
				fullImg = cairoImg.convertToFormat(QImage::Format_ARGB32);
			}
		}
		if (fullImg.isNull()) {
			fullImg = QImage(target, QImage::Format_ARGB32);
			fullImg.fill(Qt::transparent);
			{
				QPainter p(&fullImg);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setRenderHint(QPainter::SmoothPixmapTransform, true);
				renderer_->render(&p);
			}
		}
		int minx = fullImg.width(), miny = fullImg.height(), maxx = -1, maxy = -1;
		for (int y = 0; y < fullImg.height(); ++y) {
			const QRgb *row = reinterpret_cast<const QRgb*>(fullImg.constScanLine(y));
			for (int x = 0; x < fullImg.width(); ++x) {
				if (qAlpha(row[x]) != 0) {
					minx = std::min(minx, x);
					miny = std::min(miny, y);
					maxx = std::max(maxx, x);
					maxy = std::max(maxy, y);
				}
			}
		}
		if (maxx >= 0 && maxy >= 0) {
			const QRect pixelRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
			QRectF docRect;
			const QRectF vb = renderer_->viewBoxF();
			if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
				const double sx = vb.width() / double(fullImg.width());
				const double sy = vb.height() / double(fullImg.height());
				docRect = QRectF(vb.left() + pixelRect.left() * sx,
						 vb.top() + pixelRect.top() * sy,
						 pixelRect.width() * sx,
						 pixelRect.height() * sy);
			} else {
				// No viewBox: fall back to pixel->document mapping using default size.
				docRect = QRectF(pixelRect.left(), pixelRect.top(), pixelRect.width(), pixelRect.height());
			}

			QImage cropped = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
			QPixmap pm = QPixmap::fromImage(cropped);

			QPointF initialTranslate(docRect.left(), docRect.top());
			QRectF rectForItem(0.0, 0.0, docRect.width(), docRect.height());
			auto *imgItem = new laserapp::ImageItem(-1, pm, rectForItem, initialTranslate, false, QPainterPath());
			scene_.addItem(imgItem);
			structuredItems_.push_back(imgItem);
			structuredTypes_.push_back(laserapp::SvgShapeType::Image);
			svgItem_.setVisible(false);
#ifdef QT_DEBUG
			qDebug() << "SvgView::loadSvg: added preview fallback ImageItem" << docRect << "pixelRect" << pixelRect;
#endif
		}
	}
    
	// Keep scene locked to work area; no automatic zoom.
}

void SvgView::setNewShapeStrokeWidthMm(qreal mm) {
	newShapeStrokeWidthMm_ = (mm >= 0.0) ? mm : 0.0;
}

qreal SvgView::newShapeStrokeWidthMm() const { return newShapeStrokeWidthMm_; }

void SvgView::setPencilPointSpacingMm(qreal mm) {
	pencilPointSpacingMm_ = (mm >= 0.0) ? mm : 0.0;
}

qreal SvgView::pencilPointSpacingMm() const { return pencilPointSpacingMm_; }

void SvgView::setPencilSimplifyMm(qreal mm) {
	pencilSimplifyMm_ = (mm >= 0.0) ? mm : 0.0;
}

qreal SvgView::pencilSimplifyMm() const { return pencilSimplifyMm_; }

void SvgView::setPencilAutoCloseDistanceMm(qreal mm) {
	pencilAutoCloseDistanceMm_ = (mm >= 0.0) ? mm : 0.0;
}

qreal SvgView::pencilAutoCloseDistanceMm() const { return pencilAutoCloseDistanceMm_; }

void SvgView::setDefaultTextSize(double size) {
	lastTextSize_ = (size > 0.0) ? size : 1.0;
}

double SvgView::defaultTextSize() const { return lastTextSize_; }

void SvgView::setShapeTranslate(int shapeIndex, const QPointF &t) {
	if (shapeIndex < 0 || shapeIndex >= structuredItems_.size()) {
		return;
	}
	structuredItems_[shapeIndex]->setPos(t);
}

void SvgView::setShapePositionAndTransform(int shapeIndex, const QPointF &translate, const QTransform &transform) {
	if (shapeIndex < 0 || shapeIndex >= structuredItems_.size()) {
		return;
	}
	auto *item = structuredItems_[shapeIndex];
	if (!item) {
		return;
	}
	// Apply only the affine (rotation/scale/shear) portion of the transform.
	// Translation is handled separately via setPos to match showStructured behavior.
	QTransform affine = transform;
	affine.setMatrix(affine.m11(), affine.m12(), affine.m13(),
					 affine.m21(), affine.m22(), affine.m23(),
					 0.0, 0.0, affine.m33());
	item->setTransform(affine);
	item->setPos(translate);
	item->update();
}

void SvgView::setImageShapePixmap(int shapeIndex, const QPixmap &pm) {
	if (shapeIndex < 0 || shapeIndex >= structuredItems_.size()) {
		return;
	}
	auto *item = structuredItems_[shapeIndex];
	if (!item) {
		return;
	}
	if (auto *imgItem = dynamic_cast<laserapp::ImageItem *>(item)) {
		imgItem->setPixmap(pm);
	}
}

bool SvgView::hasValidSvg() const { return renderer_ != nullptr && renderer_->isValid(); }

// Zoom anchored to selection center, or mouse position, or view center (fallback).
static void anchoredZoom(SvgView *view, double factor)
{
	// 1. Try anchoring to selected objects' center
	QRectF selBounds;
	if (view->selectionShapeBounds(selBounds) && selBounds.isValid()) {
		const QPointF anchor = selBounds.center();
		const QPointF vp = view->mapFromScene(anchor);
		const QPointF sceneBefore = view->mapToScene(vp.toPoint());
		view->scale(factor, factor);
		const QPointF sceneAfter = view->mapToScene(vp.toPoint());
		const QPointF delta = sceneAfter - sceneBefore;
		view->translate(delta.x(), delta.y());
		return;
	}

	// 2. If mouse is over the viewport, anchor to cursor position
	const QPoint globalCursor = QCursor::pos();
	const QPoint localCursor = view->viewport()->mapFromGlobal(globalCursor);
	if (view->viewport()->rect().contains(localCursor)) {
		const QPointF sceneBefore = view->mapToScene(localCursor);
		view->scale(factor, factor);
		const QPointF sceneAfter = view->mapToScene(localCursor);
		const QPointF delta = sceneAfter - sceneBefore;
		view->translate(delta.x(), delta.y());
		return;
	}

	// 3. Fallback: zoom around view center
	view->scale(factor, factor);
}

void SvgView::zoomIn() {
	anchoredZoom(this, 1.2);
	if (onViewTransformChanged) onViewTransformChanged();
}

void SvgView::zoomOut() {
	anchoredZoom(this, 1.0 / 1.2);
	if (onViewTransformChanged) onViewTransformChanged();
}

void SvgView::resetZoom() {
	resetTransform();
	if (onViewTransformChanged) onViewTransformChanged();
}

void SvgView::zoomToPercent(double percent) {
	resetTransform();
	const double s = percent / 100.0;
	scale(s, s);
	if (onViewTransformChanged) onViewTransformChanged();
}

void SvgView::fitToView() {
	const QRectF r = workAreaRect_;
	if (r.isValid()) {
		fitInView(r, Qt::KeepAspectRatio);
		if (onViewTransformChanged) onViewTransformChanged();
	}
}

