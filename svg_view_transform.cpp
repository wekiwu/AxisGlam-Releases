// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include "camera_overlay_item.h"
#include "misc_helpers.h"
#include <QGraphicsItem>
#include <QPainterPath>
#include <QToolButton>
#include <QTransform>
#include <QRubberBand>
#include <cmath>

QRectF SvgView::handleRectAt(const QPointF &scenePoint, qreal sizeScene) const {
	const qreal h = sizeScene * 0.5;
	return QRectF(scenePoint.x() - h, scenePoint.y() - h, sizeScene, sizeScene);
}

SvgView::TransformHandle SvgView::hitTestHandle(const QPointF &scenePos, const QRectF &bounds) const {
	const qreal sizeScene = 14.0 * sceneUnitsPerPixel();
	const auto pts = handlePointsForBounds(bounds);
	for (const auto &hp : pts) {
		const TransformHandle h = hp.first;
		const QPointF p = hp.second;
		if (h == TransformHandle::Rotate) {
			const qreal r = sizeScene * 0.7;
			if (QLineF(scenePos, p).length() <= r) {
				return h;
			}
		} else {
			if (handleRectAt(p, sizeScene).contains(scenePos)) {
				return h;
			}
		}
	}
	int textIdx = -1;
	int circleIdx = -1;
	laserapp::TextItem *txt = selectedSingleTextItem(textIdx);
	if (!txt) {
		if (selectedTextAndCircle(textIdx, circleIdx) && textIdx >= 0 && textIdx < structuredItems_.size()) {
			txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[textIdx]);
		}
	}
	if (txt) {
		const QPointF p = textBendHandleScenePoint(txt);
		const qreal r = sizeScene * 0.6;
		if (QLineF(scenePos, p).length() <= r) {
			return TransformHandle::TextBend;
		}
	}
	return TransformHandle::None;
}

Qt::CursorShape SvgView::cursorForHandle(TransformHandle h) const {
	switch (h) {
		case TransformHandle::TopLeft:
		case TransformHandle::BottomRight:
			return Qt::SizeFDiagCursor;
		case TransformHandle::TopRight:
		case TransformHandle::BottomLeft:
			return Qt::SizeBDiagCursor;
		case TransformHandle::Left:
		case TransformHandle::Right:
			return Qt::SizeHorCursor;
		case TransformHandle::Top:
		case TransformHandle::Bottom:
			return Qt::SizeVerCursor;
		case TransformHandle::Rotate:
			return Qt::CrossCursor;
		case TransformHandle::TextBend:
			return Qt::SizeVerCursor;
		default:
			return Qt::ArrowCursor;
	}
}

void SvgView::beginTransform(TransformMode mode, TransformHandle handle, const QPointF &pressScene, const QRectF &bounds) {
	if (mode == TransformMode::TextBend) {
			int textIdx = -1;
			int circleIdx = -1;
			auto *txt = selectedSingleTextItem(textIdx);
			if (!txt) {
				if (selectedTextAndCircle(textIdx, circleIdx) && textIdx >= 0 && textIdx < structuredItems_.size()) {
					txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[textIdx]);
				}
			}
			if (!txt || textIdx < 0 || textIdx >= structuredItems_.size()) {
				return;
			}
			transforming_ = true;
			transformMode_ = mode;
			activeHandle_ = handle;
			transformPressScene_ = pressScene;
			transformBoundsStart_ = bounds;
			textBendShapeIndex_ = textIdx;
			textBendCircleIndex_ = circleIdx;
			textBendStartRadius_ = txt->arcRadiusLocal();
			textBendPreviewRadius_ = textBendStartRadius_;
			textBendStartBaseline_ = txt->baselineLocal();
			textBendStartHasCenter_ = txt->hasArcCenterLocal();
			textBendStartCenter_ = txt->arcCenterLocal();
			textBendPreviewBaseline_ = textBendStartBaseline_;
			textBendPreviewHasCenter_ = false;
			textBendPreviewCenter_ = QPointF(0, 0);
			// If we're not snapping to a selected circle, force "free bend" mode to use implicit center.
			if (textBendCircleIndex_ < 0) {
				txt->setArcCenter(false, QPointF(0, 0));
				textBendPreviewHasCenter_ = false;
			}
			setDragMode(QGraphicsView::NoDrag);
			viewport()->setCursor(cursorForHandle(handle));
			viewport()->update();
			return;
		}

	transforming_ = true;
	transformMode_ = mode;
	activeHandle_ = handle;
	transformPressScene_ = pressScene;
	transformBoundsStart_ = bounds;
	transformCenterScene_ = bounds.center();
	transformDelta_ = QTransform();
	transformSelection_ = selectedShapeIndices();
	transformStart_.clear();
	transformStart_.reserve(transformSelection_.size());
	for (int idx : transformSelection_) {
		if (idx < 0 || idx >= structuredItems_.size()) {
			continue;
		}
		auto *item = structuredItems_[idx];
		if (!item) {
			continue;
		}
		TransformStartState st;
		st.shapeIndex = idx;
		st.pos = item->pos();
		st.affine = item->transform();
		if (hasStructuredDocCache_ && idx < static_cast<int>(structuredDocCache_.shapes.size()))
			st.rotationDeg = structuredDocCache_.shapes[idx].rotationDeg;
		if (auto *imgItem = dynamic_cast<laserapp::ImageItem *>(item)) {
			st.isImage = true;
			st.imageRect = imgItem->rectLocal();
		}
		
		// Cache the current scene path for preview
		// Map the item's shape (path) through its transform and position to get scene coordinates
		QPainterPath localPath = item->shape();
		QTransform sceneTransform;
		sceneTransform.translate(st.pos.x(), st.pos.y());
		sceneTransform = sceneTransform * st.affine;
		st.scenePath = sceneTransform.map(localPath);
		
		transformStart_.push_back(st);
	}

	const QRectF b = bounds;
	switch (handle) {
		case TransformHandle::TopLeft:
			transformAnchorScene_ = b.bottomRight();
			break;
		case TransformHandle::Top:
			transformAnchorScene_ = QPointF(b.center().x(), b.bottom());
			break;
		case TransformHandle::TopRight:
			transformAnchorScene_ = b.bottomLeft();
			break;
		case TransformHandle::Right:
			transformAnchorScene_ = QPointF(b.left(), b.center().y());
			break;
		case TransformHandle::BottomRight:
			transformAnchorScene_ = b.topLeft();
			break;
		case TransformHandle::Bottom:
			transformAnchorScene_ = QPointF(b.center().x(), b.top());
			break;
		case TransformHandle::BottomLeft:
			transformAnchorScene_ = b.topRight();
			break;
		case TransformHandle::Left:
			transformAnchorScene_ = QPointF(b.right(), b.center().y());
			break;
		case TransformHandle::Rotate:
			transformAnchorScene_ = b.center();
			break;
		default:
			transformAnchorScene_ = b.center();
			break;
	}
	if (transformMode_ == TransformMode::Rotate) {
		transformStartAngleRad_ = std::atan2(pressScene.y() - transformCenterScene_.y(), pressScene.x() - transformCenterScene_.x());
	}
	setDragMode(QGraphicsView::NoDrag);
	viewport()->setCursor(cursorForHandle(handle));
}

void SvgView::updateTransformPreview(const QPointF &scenePos, Qt::KeyboardModifiers mods) {
	if (!transforming_) {
		return;
	}
	if (transformMode_ == TransformMode::TextBend) {
		if (textBendShapeIndex_ < 0 || textBendShapeIndex_ >= structuredItems_.size()) {
			return;
		}
		auto *txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[textBendShapeIndex_]);
		if (!txt) {
			return;
		}

		if (textBendCircleIndex_ >= 0 && textBendCircleIndex_ < structuredItems_.size() && structuredItems_[textBendCircleIndex_]) {
			// Snap: arc center/radius from the selected circle/ellipse (in scene), and baseline set to the top of that circle.
			const QRectF circleScene = structuredItems_[textBendCircleIndex_]->mapToScene(structuredItems_[textBendCircleIndex_]->shape()).boundingRect();
			const QPointF centerScene = circleScene.center();
			const double radiusScene = 0.5 * qMin(circleScene.width(), circleScene.height());
			const QPointF baselineScene = centerScene + QPointF(0.0, -radiusScene);

			const QPointF baselineLocal = txt->mapFromScene(baselineScene);
			const QPointF centerLocal = txt->mapFromScene(centerScene);
			const double rLocal = centerLocal.y() - baselineLocal.y();

			textBendPreviewBaseline_ = baselineLocal;
			textBendPreviewHasCenter_ = true;
			textBendPreviewCenter_ = centerLocal;
			textBendPreviewRadius_ = rLocal;

			txt->setBaseline(baselineLocal);
			txt->setArcCenter(true, centerLocal);
			txt->setArcRadius(rLocal);
		} else {
			// Free bend: radius from pointer delta in local space; implicit center (baseline + radius).
			const QPointF local = txt->mapFromScene(scenePos);
			const QPointF baseline = txt->baselineLocal();
			double r = local.y() - baseline.y();
			if (std::abs(r) < 2.0) {
				r = 0.0;
			}
			textBendPreviewBaseline_ = baseline;
			textBendPreviewHasCenter_ = false;
			textBendPreviewCenter_ = QPointF(0, 0);
			textBendPreviewRadius_ = r;
			txt->setArcCenter(false, QPointF(0, 0));
			txt->setArcRadius(r);
		}
		viewport()->update();
		return;
	}

	QTransform delta;
	if (transformMode_ == TransformMode::Resize) {
		const QPointF a = transformAnchorScene_;
		QPointF start = transformPressScene_;
		// Use the handle center from the starting bounds to avoid exaggerated scaling
		// when the mouse press is offset within the handle.
		const auto handlePts = handlePointsForBounds(transformBoundsStart_);
		for (const auto &hp : handlePts) {
			if (hp.first == activeHandle_) {
				start = hp.second;
				break;
			}
		}
		const QPointF cur = scenePos;
		const qreal eps = 1e-6;
		qreal sx = 1.0;
		qreal sy = 1.0;
		const qreal denomX = (start.x() - a.x());
		const qreal denomY = (start.y() - a.y());
		if (std::abs(denomX) > eps) {
			sx = (cur.x() - a.x()) / denomX;
		}
		if (std::abs(denomY) > eps) {
			sy = (cur.y() - a.y()) / denomY;
		}
		if (activeHandle_ == TransformHandle::Left || activeHandle_ == TransformHandle::Right) {
			sy = 1.0;
		} else if (activeHandle_ == TransformHandle::Top || activeHandle_ == TransformHandle::Bottom) {
			sx = 1.0;
		}
		if (mods.testFlag(Qt::ShiftModifier) || drawAspectLocked_) {
			const qreal u = (std::abs(sx) > std::abs(sy)) ? sx : sy;
			if (activeHandle_ == TransformHandle::Left || activeHandle_ == TransformHandle::Right) {
				sx = u;
			} else if (activeHandle_ == TransformHandle::Top || activeHandle_ == TransformHandle::Bottom) {
				sy = u;
			} else {
				sx = u;
				sy = u;
			}
		}
		delta.translate(a.x(), a.y());
		delta.scale(sx, sy);
		delta.translate(-a.x(), -a.y());
	} else if (transformMode_ == TransformMode::Rotate) {
		const QPointF c = transformCenterScene_;
		const qreal ang = std::atan2(scenePos.y() - c.y(), scenePos.x() - c.x());
		const qreal d = ang - transformStartAngleRad_;
		const qreal degRaw = d * 180.0 / M_PI;
		qreal deg = degRaw;

		// Rotate angle snap: hold Shift to snap to 15-degree increments.
		// (Alt always disables snapping globally.)
		bool snapped = false;
		if (snapEnabled_ && mods.testFlag(Qt::ShiftModifier) && !mods.testFlag(Qt::AltModifier)) {
			constexpr qreal kStepDeg = 15.0;
			const qreal snappedDeg = qRound(deg / kStepDeg) * kStepDeg;
			snapped = (std::abs(snappedDeg - deg) > 1e-6);
			deg = snappedDeg;
		}
		if (snapDiagnosticsEnabled_) {
			rotateDiagValid_ = true;
			rotateDiagCursor_ = scenePos;
			rotateDiagDegRaw_ = degRaw;
			rotateDiagDegUsed_ = deg;
			rotateDiagSnapped_ = snapped;
			if (viewport()) viewport()->update();
		}
		delta.translate(c.x(), c.y());
		delta.rotate(deg);
		delta.translate(-c.x(), -c.y());
		if (onRotationAnglePreview && !transformStart_.isEmpty()) {
			onRotationAnglePreview(transformStart_.first().rotationDeg + deg);
		}
	}

	transformDelta_ = delta;
	for (const auto &st : transformStart_) {
		if (st.shapeIndex < 0 || st.shapeIndex >= structuredItems_.size()) {
			continue;
		}
		auto *item = structuredItems_[st.shapeIndex];
		if (!item) {
			continue;
		}
		
		// For preview: transform the path geometry directly.
		// This avoids all the complex coordinate math with item transform/pos.
		//
		// The delta is in scene coordinates. The path is in local coordinates.
		// The item displays the path at: sceneP = affine.map(localP) + pos
		//
		// For the PREVIEW, we want to show what the delta would do to the scene appearance.
		// Simplest approach: transform the path to scene coords, apply delta, display with identity transform.
		
		auto *shapeItem = dynamic_cast<laserapp::ShapeItem *>(item);
		if (shapeItem) {
			// Use the cached scene path from beginTransform
			// Apply delta to get the new scene path
			QPainterPath newScenePath = delta.map(st.scenePath);
			
			// Display with identity transform and zero position
			shapeItem->setPath(newScenePath);
			shapeItem->setTransform(QTransform());
			shapeItem->setPos(QPointF(0, 0));
			shapeItem->update();
		} else if (auto *imgItem = dynamic_cast<laserapp::ImageItem *>(item)) {
			// For images, mimic applyTransformToShape to keep preview aligned with commit.
			laserapp::SvgShape tmp;
			tmp.type = laserapp::SvgShapeType::Image;
			tmp.rect = st.imageRect;
			tmp.translate = st.pos;
			tmp.transform = st.affine;
			applyTransformToShape(tmp, delta);
			imgItem->setRectLocal(tmp.rect);
			imgItem->setPos(tmp.translate);
			imgItem->setTransform(tmp.transform);
			imgItem->update();
		} else {
			// For other item types (text), use the transform approach
			QTransform oldCombined;
			oldCombined.translate(st.pos.x(), st.pos.y());
			oldCombined = oldCombined * st.affine;
			
			QTransform newCombined = delta * oldCombined;
			
			QPointF newPos(newCombined.dx(), newCombined.dy());
			QTransform newTransform = newCombined;
			newTransform.setMatrix(
				newTransform.m11(), newTransform.m12(), newTransform.m13(),
				newTransform.m21(), newTransform.m22(), newTransform.m23(),
				0.0, 0.0, newTransform.m33());
			
			item->setPos(newPos);
			item->setTransform(newTransform);
			item->update();
		}
	}
	scene_.invalidate(QRectF(), QGraphicsScene::AllLayers);
	viewport()->update();
}

void SvgView::endTransform(bool commit) {
	if (!transforming_) {
		return;
	}
	if (transformMode_ == TransformMode::TextBend) {
		const int idx = textBendShapeIndex_;
		const int circleIdx = textBendCircleIndex_;
		const double startR = textBendStartRadius_;
		const double endR = textBendPreviewRadius_;
		const QPointF startBaseline = textBendStartBaseline_;
		const bool startHasCenter = textBendStartHasCenter_;
		const QPointF startCenter = textBendStartCenter_;
		const QPointF endBaseline = textBendPreviewBaseline_;
		const bool endHasCenter = textBendPreviewHasCenter_;
		const QPointF endCenter = textBendPreviewCenter_;

		transforming_ = false;
		transformMode_ = TransformMode::None;
		activeHandle_ = TransformHandle::None;
		textBendShapeIndex_ = -1;
		textBendCircleIndex_ = -1;
		textBendStartRadius_ = 0.0;
		textBendPreviewRadius_ = 0.0;
		textBendStartBaseline_ = QPointF(0, 0);
		textBendStartHasCenter_ = false;
		textBendStartCenter_ = QPointF(0, 0);
		textBendPreviewBaseline_ = QPointF(0, 0);
		textBendPreviewHasCenter_ = false;
		textBendPreviewCenter_ = QPointF(0, 0);

		setDragMode(QGraphicsView::NoDrag);
		viewport()->unsetCursor();
		viewport()->update();

		if (idx >= 0 && idx < structuredItems_.size()) {
			if (!commit) {
				if (auto *txt = dynamic_cast<laserapp::TextItem *>(structuredItems_[idx])) {
					txt->setBaseline(startBaseline);
					txt->setArcCenter(startHasCenter, startCenter);
					txt->setArcRadius(startR);
				}
				return;
			}
			if (onTextBendCommitted) {
				onTextBendCommitted(idx, endBaseline, endHasCenter, endCenter, endR, QString("Bend Text"));
			}
		}
		return;
	}

	const QVector<int> indices = transformSelection_;
	const QTransform delta = transformDelta_;
	const TransformMode mode = transformMode_;
	const QVector<TransformStartState> startStates = transformStart_;

	transforming_ = false;
	transformMode_ = TransformMode::None;
	activeHandle_ = TransformHandle::None;
	transformSelection_.clear();
	transformStart_.clear();
	transformDelta_ = QTransform();
	rotateDiagValid_ = false;

	setDragMode(QGraphicsView::NoDrag);
	viewport()->unsetCursor();
	viewport()->update();


	if (!commit) {
		// Restore items to their original state
		for (const auto &st : startStates) {
			if (st.shapeIndex < 0 || st.shapeIndex >= structuredItems_.size()) {
				continue;
			}
			auto *item = structuredItems_[st.shapeIndex];
			if (!item) {
				continue;
			}
			item->setPos(st.pos);
			item->setTransform(st.affine);
			if (st.isImage) {
				if (auto *imgItem = dynamic_cast<laserapp::ImageItem *>(item)) {
					imgItem->setRectLocal(st.imageRect);
				}
			}
			item->update();
		}
		scene_.invalidate(QRectF(), QGraphicsScene::AllLayers);
		viewport()->update();
		return;
	}
	
	if (onSelectionTransformCommitted && !indices.isEmpty() && !delta.isIdentity()) {
		const QString label = (mode == TransformMode::Rotate) ? QString("Rotate") : QString("Resize");
		onSelectionTransformCommitted(indices, delta, label);
	}
}

SvgView::SvgView(QWidget *parent)
	: QGraphicsView(parent) {
	setScene(&scene_);
	// Disable BSP tree indexing.  The default BspTreeIndex can leave stale
	// entries after rapid remove-all / rebuild-all cycles (clearStructured →
	// showStructured), causing scene queries like itemAt() to return dangling
	// pointers.  NoIndex is slightly slower for very large scenes but avoids
	// this class of crashes entirely.
	scene_.setItemIndexMethod(QGraphicsScene::NoIndex);
	setFocusPolicy(Qt::StrongFocus);
	setAcceptDrops(true);  // Enable drag & drop for images
#ifdef Q_OS_ANDROID
	// On Android, handle touches directly via event filter on viewport
	viewport()->setAttribute(Qt::WA_AcceptTouchEvents, true);
	setAttribute(Qt::WA_AcceptTouchEvents, true);
	viewport()->installEventFilter(this);
#else
	grabGesture(Qt::PinchGesture);
	viewport()->setAttribute(Qt::WA_AcceptTouchEvents, true);
	setAttribute(Qt::WA_AcceptTouchEvents, true);
#endif
	marqueeRubberBand_ = new QRubberBand(QRubberBand::Rectangle, viewport());
	marqueeRubberBand_->hide();
	connect(&scene_, &QGraphicsScene::selectionChanged, this, [this] {
		if (!syncingGroupSelection_ && structuredMode_ && hasStructuredDocCache_) {
			QVector<int> indices = selectedShapeIndices();
			QSet<int> expanded;
			expanded.reserve(indices.size());
			QSet<int> groupIds;
			for (int idx : indices) {
				expanded.insert(idx);
				if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
					const int gid = structuredDocCache_.shapes[idx].groupId;
					if (gid > 0) groupIds.insert(gid);
				}
			}
			if (!groupIds.isEmpty()) {
				for (int i = 0; i < structuredDocCache_.shapes.size(); ++i) {
					const int gid = structuredDocCache_.shapes[i].groupId;
					if (gid > 0 && groupIds.contains(gid)) {
						expanded.insert(i);
					}
				}
			}
			if (expanded.size() != indices.size()) {
				QVector<int> expandedVec;
				expandedVec.reserve(expanded.size());
				for (int v : expanded) expandedVec.push_back(v);
				std::sort(expandedVec.begin(), expandedVec.end());
				syncingGroupSelection_ = true;
				setSelectedShapeIndices(expandedVec);
				syncingGroupSelection_ = false;
				return;
			}
		}
		QRectF b;
		const bool ok = selectionShapeBounds(b);
		if (onSelectionChanged) {
			onSelectionChanged(selectedShapeIndices(), ok ? b : QRectF());
		}
		if (tool_ == Tool::EditNodes) {
			updateNodeHandles();
		}
	});
	scene_.addItem(&svgItem_);

	cameraOverlayItem_ = new CameraOverlayItem(this);
	cameraOverlayItem_->setZValue(-1e8);
	cameraOverlayItem_->setVisible(false);
	scene_.addItem(cameraOverlayItem_);

	externalPreview_ = new QGraphicsPathItem();
	externalPreview_->setBrush(Qt::NoBrush);
	externalPreview_->setPen(QPen(QColor(0, 200, 220, 200), 0.0, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
	externalPreview_->setAcceptedMouseButtons(Qt::NoButton);
	externalPreview_->setAcceptHoverEvents(false);
	externalPreview_->setZValue(1e9 - 2);
	externalPreview_->setVisible(false);
	scene_.addItem(externalPreview_);
	externalPreviewItems_.clear();
	externalPreviewItems_.push_back(externalPreview_);

	jobBoundsOverlay_ = new QGraphicsRectItem();
	jobBoundsOverlay_->setBrush(Qt::NoBrush);
	jobBoundsOverlay_->setAcceptedMouseButtons(Qt::NoButton);
	jobBoundsOverlay_->setAcceptHoverEvents(false);
	{
		QColor c = palette().color(QPalette::Highlight);
		c.setAlpha(200);
		QPen p(c);
		p.setWidthF(0.0);
		p.setStyle(Qt::DashLine);
		jobBoundsOverlay_->setPen(p);
	}

	// Process pending full-image conversions one-at-a-time to avoid large
	// synchronous GPU uploads that can freeze the UI. We convert at most one
	// image per timer tick (100ms).
	pendingFullImageTimer_.setInterval(100);
	connect(&pendingFullImageTimer_, &QTimer::timeout, this, [this]() {
		if (pendingFullImageQueue_.isEmpty()) {
			pendingFullImageTimer_.stop();
			return;
		}
		QPointer<laserapp::ImageItem> it = pendingFullImageQueue_.dequeue();
		if (it) {
#ifdef QT_DEBUG
			qDebug() << "pendingFullImageTimer: dequeued" << it.data() << "itemThread=" << (it ? it->thread() : nullptr) << "currentThread=" << QThread::currentThread();
#endif
			// Ensure requestFullPixmap runs on the item's thread. If the
			// item has been moved to another thread (rare), invoke the
			// call via queued connection so Qt will deliver it to the
			// correct thread's event loop. Capture a QPointer and check
			// it inside the queued functor to avoid use-after-free.
				if (it->thread() == QThread::currentThread()) {
#ifdef QT_DEBUG
					qDebug() << "pendingFullImageTimer: calling requestFullPixmap() directly for" << it.data();
#endif
					it->requestFullPixmap();
				} else {
				QPointer<laserapp::ImageItem> ip = it;
				if (ip) {
					QObject *ctx = ip.data();
					QThread *t = ctx ? ctx->thread() : nullptr;
					// If the item's thread is still running, post the request
					// as a queued call to ensure it runs in the correct thread.
					// If the thread is not running (or context is invalid),
					// call directly to avoid posting to a dead thread which
					// can trigger access violations inside Qt internals.
						if (t && t->isRunning()) {
#ifdef QT_DEBUG
							qDebug() << "pendingFullImageTimer: posting requestFullPixmap to app thread for" << ip.data();
#endif
							QObject *app = QCoreApplication::instance();
							if (app) {
								QMetaObject::invokeMethod(app, [ip]() {
									if (ip) ip->requestFullPixmap();
								}, Qt::QueuedConnection);
							} else {
								if (ip) ip->requestFullPixmap();
							}
						} else {
#ifdef QT_DEBUG
							qDebug() << "pendingFullImageTimer: item's thread not running; calling requestFullPixmap() directly for" << ip.data();
#endif
							if (ip) ip->requestFullPixmap();
						}
				}
			}
		}
	});

	jobBoundsOverlay_->setZValue(1e9 - 3);
	jobBoundsOverlay_->setVisible(false);
	scene_.addItem(jobBoundsOverlay_);

	measureLine_ = new QGraphicsLineItem();
	measureLine_->setZValue(1e9 - 1);
	measureLine_->setAcceptedMouseButtons(Qt::NoButton);
	measureLine_->setAcceptHoverEvents(false);
	QPen mp(QColor(255, 180, 0, 220));
	mp.setCosmetic(true);
	mp.setWidthF(1.0);
	measureLine_->setPen(mp);
	measureLine_->setVisible(false);
	scene_.addItem(measureLine_);

	measureText_ = new QGraphicsSimpleTextItem();
	measureText_->setZValue(1e9);
	measureText_->setAcceptedMouseButtons(Qt::NoButton);
	measureText_->setAcceptHoverEvents(false);
	measureText_->setBrush(QBrush(QColor(255, 180, 0)));
	measureText_->setVisible(false);
	scene_.addItem(measureText_);

	gridStep_ = kDefaultGridStep;
	// Use updateSceneRectForOverlay() to set an expanded scene rect that
	// allows panning beyond the work area edges.
	updateSceneRectForOverlay();
	setViewportUpdateMode(QGraphicsView::SmartViewportUpdate);

	// Performance optimizations: only enable antialiasing when needed
	// Antialiasing will be enabled on individual items as needed
	setRenderHint(QPainter::Antialiasing, false);
	setRenderHint(QPainter::TextAntialiasing, false);
	setRenderHint(QPainter::SmoothPixmapTransform, false);
	setOptimizationFlag(QGraphicsView::DontSavePainterState, true);
	setOptimizationFlag(QGraphicsView::DontAdjustForAntialiasing, true);
	setFrameShape(QFrame::NoFrame);
	// Rubber-band selection still allows dragging movable items.
	setDragMode(QGraphicsView::RubberBandDrag);
#ifdef Q_OS_ANDROID
	// On Android: NoAnchor because our touch eventFilter does its own anchoring
	setTransformationAnchor(QGraphicsView::NoAnchor);
#else
	setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
#endif
	setResizeAnchor(QGraphicsView::AnchorViewCenter);

	// Create process button overlay
	processButton_ = new QPushButton(QStringLiteral("Process Job…"), this);
	processButton_->setMinimumHeight(32);
	processButton_->setMinimumWidth(130);
	processButton_->setCursor(Qt::PointingHandCursor);
	processButton_->setStyleSheet(
		"QPushButton {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(56,189,248,0.72), stop:1 rgba(14,165,233,0.72));"
		"  color: rgba(255,255,255,0.92);"
		"  border: 1px solid rgba(56,189,248,0.50);"
		"  border-radius: 16px;"
		"  font-size: 12px;"
		"  font-weight: 600;"
		"  padding: 6px 16px;"
		"}"
		"QPushButton:hover {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(56,189,248,0.90), stop:1 rgba(14,165,233,0.90));"
		"  border: 1px solid rgba(56,189,248,0.80);"
		"  color: white;"
		"}"
		"QPushButton:pressed {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(14,165,233,0.90), stop:1 rgba(2,132,199,0.90));"
		"}"
	);
	processButton_->raise();
	processButton_->show();
	connect(processButton_, &QPushButton::clicked, this, [this]() {
		if (onProcessButtonClicked) {
			onProcessButtonClicked();
		}
	});

	auto makeWorkspaceModeButton = [this](const QString &text, const QString &toolTip) {
		auto *btn = new QToolButton(this);
		btn->setText(text);
		btn->setToolTip(toolTip);
		btn->setCheckable(true);
		btn->setAutoExclusive(true);
		btn->setCursor(Qt::PointingHandCursor);
		btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
		btn->setStyleSheet(
			"QToolButton {"
			"  color: rgba(176, 196, 228, 0.95);"
			"  background: rgba(18, 24, 36, 0.70);"
			"  border: 1px solid rgba(88, 170, 255, 0.30);"
			"  border-radius: 6px;"
			"  padding: 4px 10px;"
			"  font-size: 10px;"
			"  font-weight: 600;"
			"}"
			"QToolButton:hover {"
			"  background: rgba(34, 52, 82, 0.84);"
			"  border: 1px solid rgba(112, 202, 255, 0.48);"
			"}"
			"QToolButton:checked {"
			"  color: rgba(220, 240, 255, 0.98);"
			"  background: rgba(40, 86, 132, 0.80);"
			"  border: 1px solid rgba(124, 214, 255, 0.72);"
			"}"
			"QToolButton:disabled {"
			"  color: rgba(132, 148, 172, 0.76);"
			"  background: rgba(14, 18, 28, 0.50);"
			"  border: 1px solid rgba(72, 94, 120, 0.22);"
			"}");
		btn->show();
		btn->raise();
		return btn;
	};

	workspaceMode2dButton_ = makeWorkspaceModeButton(QStringLiteral("Cut 2D"), QStringLiteral("2D editing workspace (laser/cutter)"));
	workspaceMode3dButton_ = makeWorkspaceModeButton(QStringLiteral("Design 3D"), QStringLiteral("3D modeling workspace"));
	workspaceModeManufactureButton_ = makeWorkspaceModeButton(QStringLiteral("Mfg"), QStringLiteral("Manufacturing workspace (print/CNC/laser output)"));
	workspaceModeManufactureButton_->setMinimumWidth(56);

	connect(workspaceMode2dButton_, &QToolButton::clicked, this, [this]() {
		setWorkspaceModeIndex(0);
		if (onWorkspaceCut2dRequested) {
			onWorkspaceCut2dRequested();
		}
	});
	connect(workspaceMode3dButton_, &QToolButton::clicked, this, [this]() {
		setWorkspaceModeIndex(1);
		if (onWorkspaceDesign3dRequested) {
			onWorkspaceDesign3dRequested();
		}
	});
	connect(workspaceModeManufactureButton_, &QToolButton::clicked, this, [this]() {
		setWorkspaceModeIndex(2);
		if (onWorkspaceManufactureRequested) {
			onWorkspaceManufactureRequested();
		}
	});

	setWorkspaceModeIndex(0);
}

