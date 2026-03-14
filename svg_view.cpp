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
#include "camera_overlay_item.h"
#include "height_map_overlay.h"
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
#include <limits>

#include "svg_view_internal.h"

// Forward declaration - defined later in this file
static QPainterPath localPathForShape(const laserapp::SvgShape &shape);

qreal SvgView::sceneUnitsPerPixel() const {
	const QPointF s0 = mapToScene(QPoint(0, 0));
	const QPointF s1 = mapToScene(QPoint(1, 0));
	const qreal d = QLineF(s0, s1).length();
	return (d > 0.0) ? d : 1.0;
}

bool SvgView::selectionShapeBounds(QRectF &outBounds) const {
	QRectF bounds;
	bool any = false;
	for (auto *item : structuredItems_) {
		if (!item || !item->isSelected()) {
			continue;
		}
		QRectF b;
		// For images, prefer the content rect (no visual padding).
		if (auto *img = dynamic_cast<laserapp::ImageItem *>(item)) {
			b = img->sceneContentBoundingRect();
		} else {
			b = item->mapToScene(item->shape()).boundingRect();
			// Fallback for items whose shape() may be empty.
			if (!b.isValid() || b.isEmpty()) {
				b = item->sceneBoundingRect();
			}
		}
		if (!b.isValid() || b.isEmpty()) continue;
		bounds = any ? (bounds | b) : b;
		any = true;
	}
	if (!any || !bounds.isValid() || bounds.isEmpty()) {
		return false;
	}
	outBounds = bounds;
	return true;
}

QVector<QPair<SvgView::TransformHandle, QPointF>> SvgView::handlePointsForBounds(const QRectF &bounds) const {
	const QPointF tl = bounds.topLeft();
	const QPointF tr = bounds.topRight();
	const QPointF bl = bounds.bottomLeft();
	const QPointF br = bounds.bottomRight();
	const QPointF tc(bounds.center().x(), bounds.top());
	const QPointF bc(bounds.center().x(), bounds.bottom());
	const QPointF lc(bounds.left(), bounds.center().y());
	const QPointF rc(bounds.right(), bounds.center().y());
	const qreal rotOffsetPx = 24.0;
	const QPointF rot = tc + QPointF(0, -rotOffsetPx * sceneUnitsPerPixel());
	return {
		{TransformHandle::TopLeft, tl},
		{TransformHandle::Top, tc},
		{TransformHandle::TopRight, tr},
		{TransformHandle::Right, rc},
		{TransformHandle::BottomRight, br},
		{TransformHandle::Bottom, bc},
		{TransformHandle::BottomLeft, bl},
		{TransformHandle::Left, lc},
		{TransformHandle::Rotate, rot},
	};
}

laserapp::TextItem *SvgView::selectedSingleTextItem(int &outShapeIndex) const {
	outShapeIndex = -1;
	laserapp::TextItem *txt = nullptr;
	int selectedCount = 0;
	for (auto *item : structuredItems_) {
		if (!item || !item->isSelected()) {
			continue;
		}
		selectedCount++;
		if (selectedCount > 1) {
			return nullptr;
		}
		txt = dynamic_cast<laserapp::TextItem *>(item);
		if (!txt) {
			return nullptr;
		}
		outShapeIndex = item->shapeIndex();
	}
	return (selectedCount == 1) ? txt : nullptr;
}

bool SvgView::selectedTextAndCircle(int &outTextIndex, int &outCircleIndex) const {
	outTextIndex = -1;
	outCircleIndex = -1;
	QVector<int> sel = selectedShapeIndices();
	if (sel.size() != 2) {
		return false;
	}
	const int a = sel[0];
	const int b = sel[1];
	if (a < 0 || b < 0 || a >= structuredTypes_.size() || b >= structuredTypes_.size()) {
		return false;
	}
	auto isCircleLike = [](laserapp::SvgShapeType t) {
		return t == laserapp::SvgShapeType::Circle || t == laserapp::SvgShapeType::Ellipse;
	};
	const auto ta = structuredTypes_[a];
	const auto tb = structuredTypes_[b];
	if (ta == laserapp::SvgShapeType::Text && isCircleLike(tb)) {
		outTextIndex = a;
		outCircleIndex = b;
		return true;
	}
	if (tb == laserapp::SvgShapeType::Text && isCircleLike(ta)) {
		outTextIndex = b;
		outCircleIndex = a;
		return true;
	}
	return false;
}

QPointF SvgView::textBendHandleScenePoint(const laserapp::TextItem *item) const {
	if (!item) {
		return QPointF();
	}
	int textIdx = -1;
	int circleIdx = -1;
	if (selectedTextAndCircle(textIdx, circleIdx) && textIdx == item->shapeIndex()) {
		if (circleIdx >= 0 && circleIdx < structuredItems_.size() && structuredItems_[circleIdx]) {
			const QRectF b = structuredItems_[circleIdx]->mapToScene(structuredItems_[circleIdx]->shape()).boundingRect();
			return b.center();
		}
	}
	const qreal px = sceneUnitsPerPixel();
	const QPointF baselineLocal = item->baselineLocal();
	const QPointF baselineScene = item->mapToScene(baselineLocal);
	if (item->hasArcCenterLocal()) {
		return item->mapToScene(item->arcCenterLocal());
	}
	const double r = item->arcRadiusLocal();
	if (!qFuzzyIsNull(r)) {
		return item->mapToScene(baselineLocal + QPointF(0.0, r));
	}
	// Default handle position when unbent: below baseline so dragging can introduce curvature.
	return baselineScene + QPointF(0.0, 30.0 * px);
}

bool SvgView::selectedBounds(QRectF &outBounds) const {
	return selectionShapeBounds(outBounds);
}

void SvgView::setExternalPreviewPath(const QPainterPath &path, const QColor &color) {
	if (path.isEmpty()) {
		setExternalPreviewPaths(QVector<QPainterPath>(), QVector<QColor>());
		return;
	}
	setExternalPreviewPaths(QVector<QPainterPath>{path}, QVector<QColor>{color});
}

void SvgView::setExternalPreviewPaths(const QVector<QPainterPath> &paths, const QVector<QColor> &colors) {
	// Backwards-compatible: create a global (owner==nullptr) filled preview.
	setExternalPreview(nullptr, QString(), paths, colors, true);
}

void SvgView::clearExternalPreview() {
	clearExternalPreview(nullptr, QString());
}

// Ensure we are connected to the owner's destroyed() signal once so we auto-clear.
static void ensureOwnerConnectionHelper(SvgView *view, QObject *owner) {
	if (!owner) return;
	// Use a property on the owner to avoid duplicates of the same connection.
	const char *prop = "_svg_view_preview_connected";
	if (owner->property(prop).toBool()) return;
	QObject::connect(owner, &QObject::destroyed, view, [view, owner]() {
		view->clearExternalPreview(owner, QString());
	});
	owner->setProperty(prop, true);
}

void SvgView::setExternalPreview(QObject *owner, const QString &id, const QVector<QPainterPath> &paths, const QVector<QColor> &colors, bool fill) {
	// Replace existing preview for owner/id.
	clearExternalPreview(owner, id);
	if (paths.isEmpty()) return;

	ensureOwnerConnectionHelper(this, owner);

	QVector<QGraphicsPathItem*> items;
	const int n = paths.size();
	for (int i = 0; i < n; ++i) {
		if (paths[i].isEmpty()) continue;
		auto *it = new QGraphicsPathItem();
		QColor c = (i < colors.size()) ? colors[i] : QColor(0, 200, 220);
		if (c.alpha() == 255) c.setAlpha(200);
		QPen pen(c, 0.0, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
		pen.setCosmetic(true);
		it->setPen(pen);
		if (fill) {
			QColor fillCol = c;
			fillCol.setAlpha(qMin(80, c.alpha()));
			it->setBrush(QBrush(fillCol));
		} else {
			it->setBrush(Qt::NoBrush);
		}
		it->setPath(paths[i]);
		it->setZValue(1e9 - 2);
		it->setVisible(externalPreviewsVisible_);
		scene_.addItem(it);
		items.push_back(it);
	}
	externalPreviewsByOwner_[owner][id] = items;
	viewport()->update();
}

void SvgView::clearExternalPreview(QObject *owner, const QString &id) {
	if (!owner) {
		// clear across all owners if id is empty; otherwise clear matching id for all owners
		if (id.isEmpty()) {
			// clear everything
			for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
				for (auto &vec : itOwner.value()) {
					for (QGraphicsPathItem *it : vec) {
						if (it) {
							scene_.removeItem(it);
							delete it;
						}
					}
				}
			}
			externalPreviewsByOwner_.clear();
		} else {
			// clear id across all owners
			for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
				if (itOwner.value().contains(id)) {
					for (QGraphicsPathItem *it : itOwner.value()[id]) {
						if (it) { scene_.removeItem(it); delete it; }
					}
					itOwner.value().remove(id);
				}
			}
		}
		viewport()->update();
		return;
	}

	if (!externalPreviewsByOwner_.contains(owner)) return;
	if (id.isEmpty()) {
		// clear all ids for this owner
		auto &m = externalPreviewsByOwner_[owner];
		for (auto &vec : m) {
			for (QGraphicsPathItem *it : vec) {
				if (it) { scene_.removeItem(it); delete it; }
			}
		}
		externalPreviewsByOwner_.remove(owner);
		viewport()->update();
		return;
	}

	if (!externalPreviewsByOwner_[owner].contains(id)) return;
	for (QGraphicsPathItem *it : externalPreviewsByOwner_[owner][id]) {
		if (it) { scene_.removeItem(it); delete it; }
	}
	externalPreviewsByOwner_[owner].remove(id);
	if (externalPreviewsByOwner_[owner].isEmpty()) externalPreviewsByOwner_.remove(owner);
	viewport()->update();
}

void SvgView::clearAllExternalPreviews() {
	clearExternalPreview(nullptr, QString());
}

void SvgView::setExternalPreviewsVisible(bool visible) {
	if (externalPreviewsVisible_ == visible) return;
	externalPreviewsVisible_ = visible;
	if (externalPreview_) externalPreview_->setVisible(visible);
	for (QGraphicsPathItem *it : externalPreviewItems_) if (it) it->setVisible(visible);
	for (auto itOwner = externalPreviewsByOwner_.begin(); itOwner != externalPreviewsByOwner_.end(); ++itOwner) {
		for (auto itId = itOwner->begin(); itId != itOwner->end(); ++itId) {
			for (QGraphicsPathItem *item : itId.value()) if (item) item->setVisible(visible);
		}
	}
	viewport()->update();
}

bool SvgView::externalPreviewsVisible() const { return externalPreviewsVisible_; }

void SvgView::setImportDebugOverlayRects(const QVector<QRectF> &rects, const QVector<QString> &messages) {
	// Disabled: debug visualization no longer needed
	// importDebugRects_ = rects;
	// importDebugMessages_ = messages;
	// viewport()->update();
}

void SvgView::clearImportDebugOverlay() {
	// Disabled: debug visualization no longer needed
	// importDebugRects_.clear();
	// importDebugMessages_.clear();
	// viewport()->update();
}

void SvgView::enqueueFullImageForConversion(QObject *item) {
	// Disabled: automatic full-pixmap conversion has been unstable for some images.
	// Keep preview-only unless explicitly requested by the user.
	return;
	if (!item) return;
	auto *it = dynamic_cast<laserapp::ImageItem *>(item);
	if (!it) return;
	// Avoid enqueueing the same item multiple times which can cause
	// redundant work and race conditions when the item is deleted/modified.
	for (const QPointer<laserapp::ImageItem> &qp : pendingFullImageQueue_) {
		if (qp.data() == it) {
			return;
		}
	}
	// If there's no stored full image or a conversion is already in
	// progress, don't enqueue.
	if (!it->hasStoredFullImage() || it->isConvertingFullPixmap()) {
		return;
	}
	pendingFullImageQueue_.enqueue(it);
	if (!pendingFullImageTimer_.isActive()) pendingFullImageTimer_.start();
}

void SvgView::setJobBoundsRect(const QRectF &rectMm) {
	if (!jobBoundsOverlay_) {
		return;
	}
	if (!rectMm.isValid() || rectMm.isEmpty()) {
		jobBoundsOverlay_->setVisible(false);
		return;
	}
	jobBoundsOverlay_->setRect(rectMm.normalized());
	{
		QColor c = palette().color(QPalette::Highlight);
		c.setAlpha(200);
		QPen p(c);
		p.setCosmetic(true);
		p.setWidthF(1.0);
		p.setStyle(Qt::DashLine);
		jobBoundsOverlay_->setPen(p);
	}
	jobBoundsOverlay_->setVisible(true);
}

void SvgView::clearJobBoundsRect() {
	if (!jobBoundsOverlay_) {
		return;
	}
	jobBoundsOverlay_->setVisible(false);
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

void SvgView::setSnapEnabled(bool enabled) {
	snapEnabled_ = enabled;
	for (auto *item : structuredItems_) {
		item->setSnapEnabled(enabled);
	}
}

QPointF SvgView::snapScenePoint(const QPointF &scenePos, int ignoreShapeIndex) const {
	QPointF out = scenePos;
	const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
	// Allow temporarily disabling snapping while dragging/placing.
	if (mods.testFlag(Qt::AltModifier)) {
		return out;
	}
	if (!snapEnabled_ && !snapToObjectsEnabled_) {
		return out;
	}
	// Shift: avoid point-to-point (reduces jumpiness).
	const bool allowPointToPointSnap = !mods.testFlag(Qt::ShiftModifier);
	// Ctrl: grid-only snapping (ignore objects).
	const bool allowObjectSnap = !mods.testFlag(Qt::ControlModifier);

	const qreal unitsPerPx = sceneUnitsPerPixel();
	const qreal minDist = 6.0 * unitsPerPx;
	const qreal dist = std::max(snapDistanceMm_, minDist);
	const qreal step = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
	bool snappedPointObj = false;

	bool snappedXObj = false;
	bool snappedYObj = false;
	bool snappedXGrid = false;
	bool snappedYGrid = false;

	if (snapToObjectsEnabled_ && allowObjectSnap && dist > 0.0) {
		auto forEachSnapItem = [&](const std::function<void(laserapp::IndexedItemBase *)> &fn) {
			if (!structuredItems_.isEmpty()) {
				for (auto *it : structuredItems_) {
					if (it) fn(it);
				}
				return;
			}
			const QList<QGraphicsItem *> items = scene() ? scene()->items() : QList<QGraphicsItem *>();
			for (QGraphicsItem *gi : items) {
				auto *it = dynamic_cast<laserapp::IndexedItemBase *>(gi);
				if (it) fn(it);
			}
		};
		// 1) Point-to-point snapping (snap cursor/handle to object points).
		qreal bestAbsPoint = std::numeric_limits<qreal>::infinity();
		QPointF bestPoint;
		if (allowPointToPointSnap) {
			forEachSnapItem([&](laserapp::IndexedItemBase *it) {
				if (!it) return;
				if (ignoreShapeIndex >= 0 && it->shapeIndex() == ignoreShapeIndex) return;
				if (it->isSelected()) return;
				const QRectF r = it->sceneBoundingRect();
				if (!r.isValid() || r.isEmpty()) return;
				if (!r.adjusted(-dist, -dist, dist, dist).contains(out)) return;
				const QVector<QPointF> pts = it->snapPointsScene();
				for (const QPointF &p : pts) {
					const qreal d = QLineF(out, p).length();
					if (d <= dist && d < bestAbsPoint) {
						bestAbsPoint = d;
						bestPoint = p;
					}
				}
			});
		}
		if (bestAbsPoint <= dist) {
			out = bestPoint;
			snappedPointObj = true;
			snappedXObj = true;
			snappedYObj = true;
		} else {
			qreal bestAbsDx = std::numeric_limits<qreal>::infinity();
			qreal bestAbsDy = std::numeric_limits<qreal>::infinity();
			qreal bestDx = 0.0;
			qreal bestDy = 0.0;

			forEachSnapItem([&](laserapp::IndexedItemBase *it) {
				if (!it) return;
				if (ignoreShapeIndex >= 0 && it->shapeIndex() == ignoreShapeIndex) return;
				if (it->isSelected()) return;
				const QRectF r = it->sceneBoundingRect();
				if (!r.isValid() || r.isEmpty()) return;

				const qreal xs[] = {r.left(), r.center().x(), r.right()};
				for (qreal x : xs) {
					const qreal dx = x - out.x();
					const qreal adx = std::abs(dx);
					if (adx <= dist && adx < bestAbsDx) {
						bestAbsDx = adx;
						bestDx = dx;
					}
				}

				const qreal ys[] = {r.top(), r.center().y(), r.bottom()};
				for (qreal y : ys) {
					const qreal dy = y - out.y();
					const qreal ady = std::abs(dy);
					if (ady <= dist && ady < bestAbsDy) {
						bestAbsDy = ady;
						bestDy = dy;
					}
				}
			});

			if (bestAbsDx <= dist) {
				out.setX(out.x() + bestDx);
				snappedXObj = true;
			}
			if (bestAbsDy <= dist) {
				out.setY(out.y() + bestDy);
				snappedYObj = true;
			}
		}
	}

	if (snapEnabled_) {
		if (!snappedXObj) {
			const qreal gx = qRound(out.x() / step) * step;
			snappedXGrid = (gx != out.x());
			out.setX(gx);
		}
		if (!snappedYObj) {
			const qreal gy = qRound(out.y() / step) * step;
			snappedYGrid = (gy != out.y());
			out.setY(gy);
		}
	}

	if (snapDiagnosticsEnabled_) {
		snapDiagValid_ = true;
		snapDiagIn_ = scenePos;
		snapDiagOut_ = out;
		snapDiagPointObj_ = snappedPointObj;
		snapDiagXObj_ = snappedXObj;
		snapDiagYObj_ = snappedYObj;
		snapDiagXGrid_ = snappedXGrid;
		snapDiagYGrid_ = snappedYGrid;
		// Request a repaint so the overlay stays current.
		if (viewport()) {
			viewport()->update();
		}
	}

	return out;
}

void SvgView::setSnapToObjectsEnabled(bool enabled) {
	snapToObjectsEnabled_ = enabled;
	for (auto *item : structuredItems_) {
		item->setSnapToObjectsEnabled(enabled);
	}
}

bool SvgView::isSnapToObjectsEnabled() const { return snapToObjectsEnabled_; }

void SvgView::setSnapDistanceMm(qreal distanceMm) {
	snapDistanceMm_ = (distanceMm >= 0.0) ? distanceMm : 0.0;
	for (auto *item : structuredItems_) {
		item->setSnapDistance(snapDistanceMm_);
	}
}

qreal SvgView::snapDistanceMm() const { return snapDistanceMm_; }

void SvgView::setSnapDiagnosticsEnabled(bool enabled) {
	snapDiagnosticsEnabled_ = enabled;
	snapDiagValid_ = false;
	nodeSnapDiagValid_ = false;
	rotateDiagValid_ = false;
	for (auto *item : structuredItems_) {
		if (item) {
			item->setSnapDiagnosticsEnabled(enabled);
		}
	}
	if (viewport()) {
		viewport()->update();
	}
}

bool SvgView::isSnapDiagnosticsEnabled() const { return snapDiagnosticsEnabled_; }

void SvgView::setGridEnabled(bool enabled) {
	gridEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isGridEnabled() const { return gridEnabled_; }

void SvgView::setGridStep(qreal stepMm) {
	gridStep_ = (stepMm > 0.0) ? stepMm : kDefaultGridStep;
	for (auto *item : structuredItems_) {
		item->setGridStep(gridStep_);
	}
	viewport()->update();
}

qreal SvgView::gridStep() const { return gridStep_; }

void SvgView::setGridColor(const QColor &color) {
	gridColor_ = color;
	viewport()->update();
}

QColor SvgView::gridColor() const { return gridColor_; }

void SvgView::setGridOpacity(int opacity) {
	gridOpacity_ = std::clamp(opacity, 0, 100);
	viewport()->update();
}

int SvgView::gridOpacity() const { return gridOpacity_; }

void SvgView::setGridGlowIntensity(int intensity) {
	gridGlowIntensity_ = std::clamp(intensity, 0, 100);
	viewport()->update();
}

int SvgView::gridGlowIntensity() const { return gridGlowIntensity_; }

void SvgView::setGridStyle(int style) {
	gridStyle_ = std::clamp(style, 0, 2);
	viewport()->update();
}

int SvgView::gridStyle() const { return gridStyle_; }

void SvgView::setCanvasBackgroundLight(bool light) {
	canvasBackgroundLight_ = light;
	viewport()->update();
}

bool SvgView::isCanvasBackgroundLight() const { return canvasBackgroundLight_; }

void SvgView::setKerfPreviewEnabled(bool enabled) {
	kerfPreviewEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isKerfPreviewEnabled() const { return kerfPreviewEnabled_; }

void SvgView::setKerfSettings(double kerfWidthMm, int kerfMode) {
	kerfWidthMm_ = kerfWidthMm;
	kerfMode_ = kerfMode;
	if (kerfPreviewEnabled_) {
		viewport()->update();
	}
}

void SvgView::setPathOrderVisible(bool visible) {
	pathOrderVisible_ = visible;
	viewport()->update();
}

bool SvgView::isPathOrderVisible() const { return pathOrderVisible_; }

void SvgView::setGuidesEnabled(bool enabled) {
	guidesEnabled_ = enabled;
	viewport()->update();
}

bool SvgView::isGuidesEnabled() const { return guidesEnabled_; }

void SvgView::clearGuides() {
	hGuides_.clear();
	vGuides_.clear();
	viewport()->update();
}

void SvgView::addHorizontalGuide(qreal yScene) {
	hGuides_.push_back(yScene);
	viewport()->update();
}

void SvgView::addVerticalGuide(qreal xScene) {
	vGuides_.push_back(xScene);
	viewport()->update();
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

void SvgView::setCameraOverlayEnabled(bool enabled) {
	cameraOverlayEnabled_ = enabled;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setEnabled(cameraOverlayEnabled_);
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_);
	}
	updateSceneRectForOverlay();
	// Camera overlay is drawn in drawBackground(). With CacheBackground enabled, QGraphicsView
	// may reuse a cached background pixmap and never repaint the overlay as new frames arrive.
	// Disable background caching while the live overlay is enabled.
	setCacheMode(cameraOverlayEnabled_ ? QGraphicsView::CacheNone : QGraphicsView::CacheBackground);
	viewport()->update();
}

bool SvgView::isCameraOverlayEnabled() const { return cameraOverlayEnabled_; }

void SvgView::setCameraOverlayEditable(bool editable) {
	cameraOverlayEditable_ = editable;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_);
	}
	updateSceneRectForOverlay();
}

void SvgView::setCameraOverlayImage(const QImage &image) {
	cameraOverlayImage_ = image;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setImage(cameraOverlayImage_);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

void SvgView::clearCameraOverlayImage() {
	cameraOverlayImage_ = QImage();
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setImage(cameraOverlayImage_);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

void SvgView::setCameraOverlayImageToSceneTransform(const QTransform &imageToScene) {
	cameraOverlayImageToScene_ = imageToScene;
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setTransform(cameraOverlayImageToScene_);
		// Only allow drag/resize for simple unregistered transforms.
		qreal s = 1.0;
		const bool simple = svg_image_utils::isUniformScaleTranslateOnly(cameraOverlayImageToScene_, &s);
		cameraOverlayItem_->setEditable(cameraOverlayEnabled_ && cameraOverlayEditable_ && simple);
	}
	updateSceneRectForOverlay();
	viewport()->update();
}

QTransform SvgView::cameraOverlayImageToSceneTransform() const { return cameraOverlayImageToScene_; }

void SvgView::setCameraOverlayOpacity(double opacity) {
	cameraOverlayOpacity_ = std::clamp(opacity, 0.0, 1.0);
	if (cameraOverlayItem_) {
		cameraOverlayItem_->setOpacity(cameraOverlayOpacity_);
		cameraOverlayItem_->update();
	}
	viewport()->update();
}

double SvgView::cameraOverlayOpacity() const { return cameraOverlayOpacity_; }

// ─── Named multi-camera overlay slots ────────────────────────────────────────

void SvgView::addCameraOverlaySlot(const QString &id) {
	if (namedCameraOverlayItems_.contains(id)) return;
	auto *item = new CameraOverlayItem(this);
	// Stagger z-values slightly so overlapping cameras stay deterministically ordered.
	item->setZValue(-1e8 + 1.0 + namedCameraOverlayItems_.size());
	item->setVisible(false);
	scene_.addItem(item);
	namedCameraOverlayItems_.insert(id, item);
}

void SvgView::removeCameraOverlaySlot(const QString &id) {
	auto it = namedCameraOverlayItems_.find(id);
	if (it == namedCameraOverlayItems_.end()) return;
	scene_.removeItem(it.value());
	delete it.value();
	namedCameraOverlayItems_.erase(it);
	viewport()->update();
}

void SvgView::setCameraOverlaySlotImage(const QString &id, const QImage &image) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setImage(image);
	viewport()->update();
}

void SvgView::setCameraOverlaySlotTransform(const QString &id, const QTransform &imageToScene) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setTransform(imageToScene);
}

void SvgView::setCameraOverlaySlotEnabled(const QString &id, bool enabled) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setEnabled(enabled);
	if (enabled) {
		// Disable background caching while any overlay is live.
		setCacheMode(QGraphicsView::CacheNone);
	} else {
		// Only re-enable cache if neither the legacy overlay nor any named overlay is active.
		bool anyActive = cameraOverlayEnabled_;
		if (!anyActive) {
			for (auto *it : namedCameraOverlayItems_) {
				if (it && it->isEnabled()) { anyActive = true; break; }
			}
		}
		if (!anyActive) setCacheMode(QGraphicsView::CacheBackground);
	}
	viewport()->update();
}

void SvgView::setCameraOverlaySlotOpacity(const QString &id, double opacity) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setOpacity(opacity);
	item->update();
}

void SvgView::setCameraOverlaySlotEditable(const QString &id, bool editable) {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	if (!item) return;
	item->setEditable(editable);
}

bool SvgView::hasCameraOverlaySlot(const QString &id) const {
	return namedCameraOverlayItems_.contains(id);
}

QTransform SvgView::cameraOverlaySlotTransform(const QString &id) const {
	auto *item = namedCameraOverlayItems_.value(id, nullptr);
	return item ? item->transform() : QTransform();
}

// ─── Height-map overlay ──────────────────────────────────────────────────────

void SvgView::setHeightMapOverlay(HeightMapOverlayItem *item) {
	if (heightMapOverlayItem_ == item) return;
	clearHeightMapOverlay();
	heightMapOverlayItem_ = item;
	if (heightMapOverlayItem_ && scene()) {
		scene()->addItem(heightMapOverlayItem_);
		heightMapOverlayItem_->setZValue(900); // Above shapes, below camera overlay
	}
}

HeightMapOverlayItem *SvgView::heightMapOverlay() const {
	return heightMapOverlayItem_;
}

void SvgView::clearHeightMapOverlay() {
	if (heightMapOverlayItem_ && scene()) {
		scene()->removeItem(heightMapOverlayItem_);
		delete heightMapOverlayItem_;
		heightMapOverlayItem_ = nullptr;
	}
}

// ---------- resizeEvent: handle deferred fitToView on first real layout ----------
void SvgView::fitToView() {
	const QRectF r = workAreaRect_;
	if (r.isValid()) {
		fitInView(r, Qt::KeepAspectRatio);
		if (onViewTransformChanged) onViewTransformChanged();
	}
}

void SvgView::updateSceneRectForOverlay() {
	QRectF r = workAreaRect_;

	// Always add generous pan margins so the user can scroll past the work area
	// edges. This makes it easy to place objects near boundaries and inspect them.
	const qreal panMargin = std::max(r.width(), r.height()) * 0.5;
	r.adjust(-panMargin, -panMargin, panMargin, panMargin);

	if (cameraOverlayEnabled_ && cameraOverlayEditable_ && cameraOverlayItem_ && !cameraOverlayImage_.isNull()) {
		const QRectF overlayScene = cameraOverlayItem_->mapToScene(cameraOverlayItem_->boundingRect()).boundingRect();
		if (overlayScene.isValid() && !overlayScene.isEmpty()) {
			r = r.united(overlayScene);
			// Add margin so handles remain reachable.
			const qreal m = 50.0;
			r.adjust(-m, -m, m, m);
		}
	}
	if (!r.isValid() || r.isEmpty()) {
		r = QRectF(0, 0, 1, 1);
	}
	scene_.setSceneRect(r);
}

void SvgView::onCameraOverlayItemTransformChanged() {
	if (cameraOverlayItem_) {
		cameraOverlayImageToScene_ = cameraOverlayItem_->transform();
	}
	updateSceneRectForOverlay();
}

