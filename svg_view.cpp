#include "svg_view.h"
#include "raster_toolchain.h"
#include "gcode_export.h"
#include "thread_safe_delete.h"
#include "data_uri_utils.h"
#include "cairo_renderer.h"
#include <clipper2/clipper.h>

#include "svg_image_utils.h"
#include "camera_overlay_item.h"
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

constexpr qreal kDefaultGridStep = 1.0;
constexpr qreal kGridTargetMinorPx = 18.0;

static qreal pickNiceGridStep(qreal baseStep, qreal desiredStep) {
	if (!(baseStep > 0.0)) {
		baseStep = kDefaultGridStep;
	}
	if (!(desiredStep > 0.0)) {
		return baseStep;
	}
	const qreal scale = desiredStep / baseStep;
	if (!std::isfinite(scale) || scale <= 0.0) {
		return baseStep;
	}
	const qreal pow10 = std::pow(10.0, std::floor(std::log10(scale)));
	const qreal candidates[] = {1.0, 2.0, 5.0, 10.0};
	qreal best = candidates[0] * pow10;
	qreal bestDist = std::abs(best - scale);
	for (const qreal c : candidates) {
		const qreal cand = c * pow10;
		const qreal dist = std::abs(cand - scale);
		if (dist < bestDist) {
			bestDist = dist;
			best = cand;
		}
	}
	return baseStep * best;
}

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
		qDebug() << "scene selectionChanged signal - START";
		qDebug() << "  syncingGroupSelection_=" << syncingGroupSelection_ << "structuredMode_=" << structuredMode_ << "hasStructuredDocCache_=" << hasStructuredDocCache_;
		if (!syncingGroupSelection_ && structuredMode_ && hasStructuredDocCache_) {
			qDebug() << "  getting selectedShapeIndices...";
			QVector<int> indices = selectedShapeIndices();
			qDebug() << "  indices count=" << indices.size();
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
			qDebug() << "  checking group expansion...";
			if (!groupIds.isEmpty()) {
				for (int i = 0; i < structuredDocCache_.shapes.size(); ++i) {
					const int gid = structuredDocCache_.shapes[i].groupId;
					if (gid > 0 && groupIds.contains(gid)) {
						expanded.insert(i);
					}
				}
			}
			if (expanded.size() != indices.size()) {
				qDebug() << "  expanding selection from" << indices.size() << "to" << expanded.size();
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
		qDebug() <<" getting selection bounds...";
		QRectF b;
		const bool ok = selectionShapeBounds(b);
		qDebug() << "  calling onSelectionChanged callback...";
		if (onSelectionChanged) {
			onSelectionChanged(selectedShapeIndices(), ok ? b : QRectF());
		}
		qDebug() << "  checking if EditNodes tool...";
		if (tool_ == Tool::EditNodes) {
			qDebug() << "  calling updateNodeHandles...";
			updateNodeHandles();
		}
		qDebug() << "scene selectionChanged signal - END";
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
			qDebug() << "pendingFullImageTimer: dequeued" << it.data() << "itemThread=" << (it ? it->thread() : nullptr) << "currentThread=" << QThread::currentThread();
			// Ensure requestFullPixmap runs on the item's thread. If the
			// item has been moved to another thread (rare), invoke the
			// call via queued connection so Qt will deliver it to the
			// correct thread's event loop. Capture a QPointer and check
			// it inside the queued functor to avoid use-after-free.
				if (it->thread() == QThread::currentThread()) {
					qDebug() << "pendingFullImageTimer: calling requestFullPixmap() directly for" << it.data();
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
							qDebug() << "pendingFullImageTimer: posting requestFullPixmap to app thread for" << ip.data();
							QObject *app = QCoreApplication::instance();
							if (app) {
								QMetaObject::invokeMethod(app, [ip]() {
									if (ip) ip->requestFullPixmap();
								}, Qt::QueuedConnection);
							} else {
								if (ip) ip->requestFullPixmap();
							}
						} else {
							qDebug() << "pendingFullImageTimer: item's thread not running; calling requestFullPixmap() directly for" << ip.data();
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
	processButton_->setMinimumHeight(40);
	processButton_->setMinimumWidth(140);
	processButton_->setCursor(Qt::PointingHandCursor);
	processButton_->setStyleSheet(
		"QPushButton {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(56,189,248,0.90), stop:1 rgba(14,165,233,0.90));"
		"  color: white;"
		"  border: 1px solid rgba(56,189,248,0.8);"
		"  border-radius: 20px;"
		"  font-size: 14px;"
		"  font-weight: bold;"
		"  padding: 8px 20px;"
		"  box-shadow: 0 4px 12px rgba(0,0,0,0.25);"
		"}"
		"QPushButton:hover {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(56,189,248,1.0), stop:1 rgba(14,165,233,1.0));"
		"  border: 1px solid rgba(56,189,248,1.0);"
		"}"
		"QPushButton:pressed {"
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(14,165,233,1.0), stop:1 rgba(2,132,199,1.0));"
		"}"
	);
	processButton_->raise();
	processButton_->show();
	connect(processButton_, &QPushButton::clicked, this, [this]() {
		if (onProcessButtonClicked) {
			onProcessButtonClicked();
		}
	});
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
		QElapsedTimer _t_rwh; _t_rwh.start();
		const QByteArray patched = svg; // TODO: implement rewriteSvgImageHrefs
		qDebug() << "SvgView::loadSvg: rewriteSvgImageHrefs ms:" << _t_rwh.elapsed();
		QElapsedTimer _t_renderer; _t_renderer.start();
		// Keep a copy of the original raw SVG bytes so we can rasterize
		// individual elements using the original defs/filters when needed.
		rawSvgBytes_ = svg;
		auto renderer = std::make_unique<QSvgRenderer>(patched);
		qDebug() << "SvgView::loadSvg: QSvgRenderer constructor ms:" << _t_renderer.elapsed();
		if (!renderer->isValid()) {
			renderer_.reset();
			svgItem_.setSharedRenderer(nullptr);
			scene_.setSceneRect(QRectF(0, 0, 1, 1));
			viewport()->update();
			return;
		}
		renderer_ = std::move(renderer);
		svgItem_.setSharedRenderer(renderer_.get());
		qDebug() << "SvgView::loadSvg: setSharedRenderer done";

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
			if (laserapp::renderSvgBytesWithCairo(patched, cairoImg, target)) {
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
			qDebug() << "SvgView::loadSvg: added preview fallback ImageItem" << docRect << "pixelRect" << pixelRect;
		}
	}
    
	// Keep scene locked to work area; no automatic zoom.
}

static QPointF shapeLocalToScenePoint(const laserapp::SvgShape &shape, const QPointF &pLocal) {
	QPointF p = shape.transform.map(pLocal);
	p += shape.translate;
	return p;
}

QRect SvgView::selectionOverlayViewportRect() const {
	if (!structuredMode_ || tool_ != Tool::Select) {
		return QRect();
	}
	QRectF bounds;
	if (!selectionShapeBounds(bounds)) {
		return QRect();
	}

	const qreal px = sceneUnitsPerPixel();
	const qreal handleSizeScene = 14.0 * px;
	const qreal rotRadius = 6.5 * px;

	QRectF overlay = bounds;
	const auto pts = handlePointsForBounds(bounds);
	for (const auto &hp : pts) {
		const TransformHandle h = hp.first;
		const QPointF pt = hp.second;
		if (h == TransformHandle::Rotate) {
			overlay |= QRectF(pt.x() - rotRadius, pt.y() - rotRadius, 2.0 * rotRadius, 2.0 * rotRadius);
		} else {
			overlay |= handleRectAt(pt, handleSizeScene);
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
		const QPointF bendPt = textBendHandleScenePoint(txt);
		overlay |= QRectF(bendPt.x() - rotRadius, bendPt.y() - rotRadius, 2.0 * rotRadius, 2.0 * rotRadius);
	}

	// Add a small safety margin (AA, pen width).
	overlay = overlay.adjusted(-2.0 * px, -2.0 * px, 2.0 * px, 2.0 * px);
	QRect vp = mapFromScene(overlay).boundingRect();
	return vp.adjusted(-2, -2, 2, 2);
}

static bool shapeSceneToLocalPoint(const laserapp::SvgShape &shape, const QPointF &pScene, QPointF &outLocal) {
	QTransform inv;
	bool ok = false;
	inv = shape.transform.inverted(&ok);
	if (!ok) {
		return false;
	}
	outLocal = inv.map(pScene - shape.translate);
	return true;
}

static QPainterPath localPathForShape(const laserapp::SvgShape &shape) {
	QPainterPath local;
	switch (shape.type) {
		case laserapp::SvgShapeType::Path:
			local = shape.path;
			break;
		case laserapp::SvgShapeType::Polyline:
		case laserapp::SvgShapeType::Polygon: {
			if (!shape.points.isEmpty()) {
				local.moveTo(shape.points[0]);
				for (int i = 1; i < shape.points.size(); ++i) {
					local.lineTo(shape.points[i]);
				}
				if (shape.type == laserapp::SvgShapeType::Polygon) {
					local.closeSubpath();
				}
			}
			break;
		}
		case laserapp::SvgShapeType::Line:
			local.moveTo(shape.p1);
			local.lineTo(shape.p2);
			break;
		default:
			break;
	}
	return local;
}

static bool pointToSegmentDistance(const QPointF &p, const QPointF &a, const QPointF &b, double &outDist, double &outT) {
	const QPointF ab = b - a;
	const double denom = (ab.x() * ab.x() + ab.y() * ab.y());
	if (denom <= 1e-12) {
		outT = 0.0;
		outDist = QLineF(p, a).length();
		return false;
	}
	const QPointF ap = p - a;
	double t = (ap.x() * ab.x() + ap.y() * ab.y()) / denom;
	if (t < 0.0) t = 0.0;
	if (t > 1.0) t = 1.0;
	const QPointF proj = a + ab * t;
	outT = t;
	outDist = QLineF(p, proj).length();
	return true;
}

static QPointF lerpPoint(const QPointF &a, const QPointF &b, double t) {
	return a + (b - a) * t;
}

static void splitCubic(const QPointF &p0,
	const QPointF &p1,
	const QPointF &p2,
	const QPointF &p3,
	double t,
	QPointF &outLeftC1,
	QPointF &outLeftC2,
	QPointF &outMid,
	QPointF &outRightC1,
	QPointF &outRightC2) {
	const QPointF a = lerpPoint(p0, p1, t);
	const QPointF b = lerpPoint(p1, p2, t);
	const QPointF c = lerpPoint(p2, p3, t);
	const QPointF d = lerpPoint(a, b, t);
	const QPointF e = lerpPoint(b, c, t);
	const QPointF f = lerpPoint(d, e, t);
	outLeftC1 = a;
	outLeftC2 = d;
	outMid = f;
	outRightC1 = e;
	outRightC2 = c;
}

// Forward declaration (defined below, needed by fillet helpers)
static bool pathPrevPointBeforeElement(const QVector<QPainterPath::Element> &elems, int elementIndex, QPointF &outPrev);

// ---- Fillet (corner rounding) helpers ----

static double cross2(const QPointF &a, const QPointF &b) {
	return a.x() * b.y() - a.y() * b.x();
}

static double vecLen(const QPointF &v) {
	return std::sqrt(v.x() * v.x() + v.y() * v.y());
}

static QPointF vecNorm(const QPointF &v) {
	const double len = vecLen(v);
	if (len < 1e-12) return QPointF(0, 0);
	return v / len;
}

static QPointF cubicPoint(const QPointF &p0, const QPointF &c1, const QPointF &c2, const QPointF &p3, double t) {
	const double u = 1.0 - t;
	return u * u * u * p0 + 3.0 * u * u * t * c1 + 3.0 * u * t * t * c2 + t * t * t * p3;
}

struct FilletSegInfo {
	QPointF anchor;
	// Incoming segment
	QPointF inPrev;           // start of incoming segment
	bool inIsCubic = false;
	QPointF inC1, inC2;       // cubic control points (incoming CurveToElement triplet)
	int inCubicStart = -1;    // element index of CurveToElement for incoming cubic
	double inLength = 0.0;
	// Outgoing segment
	QPointF outNext;          // end of outgoing segment
	bool outIsCubic = false;
	QPointF outC1, outC2;     // cubic control points (outgoing CurveToElement triplet)
	int outStart = -1;        // element index where outgoing segment begins
	double outLength = 0.0;
	// Tangent directions (unit vectors)
	QPointF tanIn;            // points toward anchor along incoming segment
	QPointF tanOut;           // points away from anchor along outgoing segment
	bool valid = false;
	// Closed-path wrap-around: outgoing wraps to first segment after MoveTo
	bool outgoingWraps = false;
	int wrapMoveToIdx = -1;
};

static FilletSegInfo classifyFilletAnchor(const QVector<QPainterPath::Element> &elems, int ei) {
	FilletSegInfo info;
	if (ei < 0 || ei >= elems.size()) return info;

	const auto &e = elems[ei];
	info.anchor = QPointF(e.x, e.y);

	// Determine if this element is a valid anchor (LineTo endpoint or cubic endpoint)
	bool isLineAnchor = (e.type == QPainterPath::LineToElement);
	bool isCubicAnchor = false;
	if (e.type == QPainterPath::CurveToDataElement && ei >= 2 &&
		elems[ei - 2].type == QPainterPath::CurveToElement) {
		isCubicAnchor = true;
	}
	if (!isLineAnchor && !isCubicAnchor) return info;

	// Find incoming segment info
	if (isCubicAnchor) {
		// Incoming is the cubic [ei-2, ei-1, ei]
		info.inCubicStart = ei - 2;
		info.inC1 = QPointF(elems[ei - 2].x, elems[ei - 2].y);
		info.inC2 = QPointF(elems[ei - 1].x, elems[ei - 1].y);
		info.inIsCubic = true;
		QPointF prev;
		if (!pathPrevPointBeforeElement(elems, ei - 2, prev)) return info;
		info.inPrev = prev;
		info.inLength = QLineF(prev, info.anchor).length(); // chord length approx
		// Tangent at t=1: direction from ctrl2 to endpoint
		QPointF tanDir = info.anchor - info.inC2;
		if (vecLen(tanDir) < 1e-9) tanDir = info.anchor - info.inC1;
		if (vecLen(tanDir) < 1e-9) tanDir = info.anchor - prev;
		info.tanIn = vecNorm(tanDir);
	} else {
		// Incoming is whatever ends at this LineTo
		QPointF prev;
		if (!pathPrevPointBeforeElement(elems, ei, prev)) return info;
		info.inPrev = prev;
		info.inIsCubic = false;
		info.inLength = QLineF(prev, info.anchor).length();
		info.tanIn = vecNorm(info.anchor - prev);
	}

	// Find outgoing segment info
	int nextEi = ei + 1;

	// Check for closed-path wrap-around: if we're at the last element (or next is a new MoveTo),
	// see if this subpath is closed (anchor position matches its MoveTo position).
	if (nextEi >= elems.size() || elems[nextEi].type == QPainterPath::MoveToElement) {
		// Find the MoveTo that starts this subpath
		int moveToIdx = -1;
		for (int k = ei; k >= 0; --k) {
			if (elems[k].type == QPainterPath::MoveToElement) {
				moveToIdx = k;
				break;
			}
		}
		if (moveToIdx < 0) return info;

		QPointF moveToPos(elems[moveToIdx].x, elems[moveToIdx].y);
		if (QLineF(info.anchor, moveToPos).length() > 0.5) return info; // not closed

		nextEi = moveToIdx + 1;
		if (nextEi >= elems.size() || elems[nextEi].type == QPainterPath::MoveToElement) return info;

		info.outgoingWraps = true;
		info.wrapMoveToIdx = moveToIdx;
	}

	const auto &ne = elems[nextEi];
	if (ne.type == QPainterPath::MoveToElement) return info; // new subpath, can't fillet

	if (ne.type == QPainterPath::LineToElement) {
		info.outStart = nextEi;
		info.outNext = QPointF(ne.x, ne.y);
		info.outIsCubic = false;
		info.outLength = QLineF(info.anchor, info.outNext).length();
		info.tanOut = vecNorm(info.outNext - info.anchor);
	} else if (ne.type == QPainterPath::CurveToElement && nextEi + 2 < elems.size()) {
		info.outStart = nextEi;
		info.outC1 = QPointF(ne.x, ne.y);
		info.outC2 = QPointF(elems[nextEi + 1].x, elems[nextEi + 1].y);
		info.outNext = QPointF(elems[nextEi + 2].x, elems[nextEi + 2].y);
		info.outIsCubic = true;
		info.outLength = QLineF(info.anchor, info.outNext).length(); // chord
		// Tangent at t=0: direction from anchor to ctrl1
		QPointF tanDir = info.outC1 - info.anchor;
		if (vecLen(tanDir) < 1e-9) tanDir = info.outC2 - info.anchor;
		if (vecLen(tanDir) < 1e-9) tanDir = info.outNext - info.anchor;
		info.tanOut = vecNorm(tanDir);
	} else {
		return info; // unsupported element type
	}

	// Validate tangent directions
	if (vecLen(info.tanIn) < 0.5 || vecLen(info.tanOut) < 0.5) return info;
	if (info.inLength < 1e-6 || info.outLength < 1e-6) return info;

	info.valid = true;
	return info;
}

struct FilletGeometry {
	QPointF T1, T2;  // tangent points
	QPointF C1, C2;  // cubic control points for the arc
	double usedRadius = 0.0;
	double trimDistIn = 0.0;
	double trimDistOut = 0.0;
};

static bool computeFilletGeometry(const FilletSegInfo &seg, double requestedRadius, FilletGeometry &out) {
	// Angle between incoming and outgoing
	const QPointF dirAway1 = -seg.tanIn; // direction away from anchor along incoming
	const QPointF dirAway2 = seg.tanOut; // direction away from anchor along outgoing
	const double dotVal = std::clamp(dirAway1.x() * dirAway2.x() + dirAway1.y() * dirAway2.y(), -1.0, 1.0);
	const double fullAngle = std::acos(dotVal);
	const double halfAngle = fullAngle / 2.0;

	// Reject collinear or nearly collinear segments
	if (halfAngle < 0.01 || halfAngle > M_PI - 0.01) return false;

	// Distance from anchor to tangent points
	double d = requestedRadius / std::tan(halfAngle);

	// Clamp to avoid exceeding segment lengths
	const double maxD = 0.95 * std::min(seg.inLength, seg.outLength);
	if (d > maxD) d = maxD;
	if (d < 1e-6) return false;

	const double R = d * std::tan(halfAngle);
	out.usedRadius = R;
	out.trimDistIn = d;
	out.trimDistOut = d;

	// Tangent points
	out.T1 = seg.anchor - seg.tanIn * d;  // back along incoming
	out.T2 = seg.anchor + seg.tanOut * d;  // forward along outgoing

	// Determine arc center side via cross product
	const double crossVal = cross2(seg.tanIn, seg.tanOut);
	QPointF perpIn;
	if (crossVal > 0) {
		perpIn = QPointF(-seg.tanIn.y(), seg.tanIn.x());
	} else {
		perpIn = QPointF(seg.tanIn.y(), -seg.tanIn.x());
	}
	const QPointF center = out.T1 + R * perpIn;

	// Arc sweep angle
	const double arcAngle = M_PI - fullAngle;

	// Cubic Bezier control points for circular arc approximation
	const double kappa = (4.0 / 3.0) * std::tan(arcAngle / 4.0);
	const double handleLen = kappa * R;

	// Tangent to arc at T1: perpendicular to radius, directed toward T2
	QPointF radial1 = out.T1 - center;
	QPointF arcTan1 = QPointF(-radial1.y(), radial1.x());
	if (arcTan1.x() * (out.T2.x() - out.T1.x()) + arcTan1.y() * (out.T2.y() - out.T1.y()) < 0)
		arcTan1 = -arcTan1;
	arcTan1 = vecNorm(arcTan1);

	// Tangent to arc at T2: perpendicular to radius, directed toward T1
	QPointF radial2 = out.T2 - center;
	QPointF arcTan2 = QPointF(-radial2.y(), radial2.x());
	if (arcTan2.x() * (out.T1.x() - out.T2.x()) + arcTan2.y() * (out.T1.y() - out.T2.y()) < 0)
		arcTan2 = -arcTan2;
	arcTan2 = vecNorm(arcTan2);

	out.C1 = out.T1 + handleLen * arcTan1;
	out.C2 = out.T2 + handleLen * arcTan2;

	return true;
}

static bool applyFilletToElements(
	QVector<QPainterPath::Element> &elems,
	QSet<int> &smoothAnchors,
	int anchorEi,
	double radius,
	int &outNewSelectedHandle)
{
	const FilletSegInfo seg = classifyFilletAnchor(elems, anchorEi);
	if (!seg.valid) return false;

	FilletGeometry geo;
	if (!computeFilletGeometry(seg, radius, geo)) return false;

	// Build the fillet cubic elements
	QPainterPath::Element eC1;
	eC1.type = QPainterPath::CurveToElement;
	eC1.x = geo.C1.x(); eC1.y = geo.C1.y();
	QPainterPath::Element eC2;
	eC2.type = QPainterPath::CurveToDataElement;
	eC2.x = geo.C2.x(); eC2.y = geo.C2.y();
	QPainterPath::Element eEnd;
	eEnd.type = QPainterPath::CurveToDataElement;
	eEnd.x = geo.T2.x(); eEnd.y = geo.T2.y();

	// Determine element indices for incoming and outgoing segments
	int anchorIdx = anchorEi;

	if (!seg.inIsCubic && !seg.outIsCubic) {
		// Line-Line: anchor is a LineToElement
		// Change anchor endpoint to T1
		elems[anchorIdx].x = geo.T1.x();
		elems[anchorIdx].y = geo.T1.y();
		// Insert fillet cubic after anchor
		elems.insert(anchorIdx + 1, eC1);
		elems.insert(anchorIdx + 2, eC2);
		elems.insert(anchorIdx + 3, eEnd);
		// T1 anchor = anchorIdx (LineTo), T2 anchor = anchorIdx + 3
		smoothAnchors.clear();
		smoothAnchors.insert(anchorIdx);
		smoothAnchors.insert(anchorIdx + 3);
		outNewSelectedHandle = anchorIdx + 3;
	} else if (!seg.inIsCubic && seg.outIsCubic) {
		// Line-Curve: trim incoming line to T1, trim outgoing cubic
		elems[anchorIdx].x = geo.T1.x();
		elems[anchorIdx].y = geo.T1.y();
		// Trim outgoing cubic: find t where it's close to T2
		int outCi = seg.outStart; // CurveToElement index
		QPointF p0 = seg.anchor;
		QPointF p1 = seg.outC1;
		QPointF p2 = seg.outC2;
		QPointF p3 = seg.outNext;
		double tTrim = std::clamp(geo.trimDistOut / std::max(seg.outLength, 1e-6), 0.01, 0.99);
		// Refine with Newton iterations
		for (int iter = 0; iter < 4; ++iter) {
			QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
			QPointF diff = pt - geo.T2;
			double u = 1.0 - tTrim;
			QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
			double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
			if (denom < 1e-12) break;
			double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
			tTrim = std::clamp(tTrim - step, 0.01, 0.99);
		}
		QPointF lc1, lc2, mid, rc1, rc2;
		splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
		// Replace outgoing cubic with right half (starts at T2)
		elems[outCi].x = rc1.x(); elems[outCi].y = rc1.y();
		elems[outCi + 1].x = rc2.x(); elems[outCi + 1].y = rc2.y();
		// endpoint stays the same (p3)
		// Insert fillet cubic between T1 and T2
		elems.insert(anchorIdx + 1, eC1);
		elems.insert(anchorIdx + 2, eC2);
		elems.insert(anchorIdx + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorIdx);
		smoothAnchors.insert(anchorIdx + 3);
		outNewSelectedHandle = anchorIdx + 3;
	} else if (seg.inIsCubic && !seg.outIsCubic) {
		// Curve-Line: trim incoming cubic, insert fillet
		int inCi = seg.inCubicStart; // CurveToElement index
		QPointF p0 = seg.inPrev;
		QPointF p1 = seg.inC1;
		QPointF p2 = seg.inC2;
		QPointF p3 = seg.anchor;
		double tTrim = std::clamp(1.0 - geo.trimDistIn / std::max(seg.inLength, 1e-6), 0.01, 0.99);
		for (int iter = 0; iter < 4; ++iter) {
			QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
			QPointF diff = pt - geo.T1;
			double u = 1.0 - tTrim;
			QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
			double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
			if (denom < 1e-12) break;
			double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
			tTrim = std::clamp(tTrim - step, 0.01, 0.99);
		}
		QPointF lc1, lc2, mid, rc1, rc2;
		splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
		// Replace incoming cubic with left half (ends at T1)
		elems[inCi].x = lc1.x(); elems[inCi].y = lc1.y();         // ctrl1
		elems[inCi + 1].x = lc2.x(); elems[inCi + 1].y = lc2.y(); // ctrl2
		elems[inCi + 2].x = mid.x(); elems[inCi + 2].y = mid.y(); // endpoint = T1
		// The anchor (inCi + 2) is the new T1 endpoint
		// Insert fillet cubic after it, remove old outgoing start point (the original LineTo anchor)
		// Actually the original anchor is at anchorEi which is inCi + 2
		// Outgoing LineTo is at anchorEi + 1
		// Insert fillet cubic between T1 (at anchorEi) and T2 (before outgoing LineTo)
		elems.insert(anchorEi + 1, eC1);
		elems.insert(anchorEi + 2, eC2);
		elems.insert(anchorEi + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorEi);     // T1
		smoothAnchors.insert(anchorEi + 3); // T2
		outNewSelectedHandle = anchorEi + 3;
	} else {
		// Curve-Curve: trim both cubics, insert fillet
		// Trim incoming cubic
		int inCi = seg.inCubicStart;
		{
			QPointF p0 = seg.inPrev, p1 = seg.inC1, p2 = seg.inC2, p3 = seg.anchor;
			double tTrim = std::clamp(1.0 - geo.trimDistIn / std::max(seg.inLength, 1e-6), 0.01, 0.99);
			for (int iter = 0; iter < 4; ++iter) {
				QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
				QPointF diff = pt - geo.T1;
				double u = 1.0 - tTrim;
				QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
				double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
				if (denom < 1e-12) break;
				double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
				tTrim = std::clamp(tTrim - step, 0.01, 0.99);
			}
			QPointF lc1, lc2, mid, rc1, rc2;
			splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
			elems[inCi].x = lc1.x(); elems[inCi].y = lc1.y();
			elems[inCi + 1].x = lc2.x(); elems[inCi + 1].y = lc2.y();
			elems[inCi + 2].x = mid.x(); elems[inCi + 2].y = mid.y();
		}
		// Trim outgoing cubic
		int outCi = seg.outStart;
		{
			QPointF p0 = seg.anchor, p1 = seg.outC1, p2 = seg.outC2, p3 = seg.outNext;
			double tTrim = std::clamp(geo.trimDistOut / std::max(seg.outLength, 1e-6), 0.01, 0.99);
			for (int iter = 0; iter < 4; ++iter) {
				QPointF pt = cubicPoint(p0, p1, p2, p3, tTrim);
				QPointF diff = pt - geo.T2;
				double u = 1.0 - tTrim;
				QPointF deriv = 3.0 * u * u * (p1 - p0) + 6.0 * u * tTrim * (p2 - p1) + 3.0 * tTrim * tTrim * (p3 - p2);
				double denom = deriv.x() * deriv.x() + deriv.y() * deriv.y();
				if (denom < 1e-12) break;
				double step = (diff.x() * deriv.x() + diff.y() * deriv.y()) / denom;
				tTrim = std::clamp(tTrim - step, 0.01, 0.99);
			}
			QPointF lc1, lc2, mid, rc1, rc2;
			splitCubic(p0, p1, p2, p3, tTrim, lc1, lc2, mid, rc1, rc2);
			elems[outCi].x = rc1.x(); elems[outCi].y = rc1.y();
			elems[outCi + 1].x = rc2.x(); elems[outCi + 1].y = rc2.y();
		}
		// Insert fillet between anchorEi (now T1) and outgoing cubic (still at same indices)
		elems.insert(anchorEi + 1, eC1);
		elems.insert(anchorEi + 2, eC2);
		elems.insert(anchorEi + 3, eEnd);
		smoothAnchors.clear();
		smoothAnchors.insert(anchorEi);
		smoothAnchors.insert(anchorEi + 3);
		outNewSelectedHandle = anchorEi + 3;
	}

	// If the outgoing wraps around to the start of the subpath (closed-path last corner),
	// update the MoveTo to T2 so the path correctly closes through the fillet arc.
	if (seg.outgoingWraps && seg.wrapMoveToIdx >= 0) {
		elems[seg.wrapMoveToIdx].x = geo.T2.x();
		elems[seg.wrapMoveToIdx].y = geo.T2.y();
	}

	return true;
}

static bool pathPrevPointBeforeElement(const QVector<QPainterPath::Element> &elems, int elementIndex, QPointF &outPrev) {
	if (elementIndex <= 0 || elementIndex >= elems.size()) {
		return false;
	}
	QPointF cur(0, 0);
	bool hasCur = false;
	int i = 0;
	while (i < elems.size()) {
		if (i == elementIndex) {
			if (!hasCur) return false;
			outPrev = cur;
			return true;
		}
		const auto e = elems[i];
		if (e.type == QPainterPath::MoveToElement) {
			cur = QPointF(e.x, e.y);
			hasCur = true;
			++i;
			continue;
		}
		if (!hasCur) {
			cur = QPointF(e.x, e.y);
			hasCur = true;
		}
		if (e.type == QPainterPath::LineToElement) {
			cur = QPointF(e.x, e.y);
			++i;
			continue;
		}
		if (e.type == QPainterPath::CurveToElement) {
			if (i + 2 >= elems.size()) {
				++i;
				continue;
			}
			cur = QPointF(elems[i + 2].x, elems[i + 2].y);
			i += 3;
			continue;
		}
		// CurveToDataElement is consumed by CurveToElement parsing.
		++i;
	}
	return false;
}

void SvgView::applyNodeEditedShapeToItem(const laserapp::SvgShape &shape) {
	if (nodeShapeIndex_ < 0 || nodeShapeIndex_ >= structuredItems_.size()) {
		qWarning() << "applyNodeEditedShapeToItem: invalid nodeShapeIndex_" << nodeShapeIndex_;
		return;
	}
	auto *base = structuredItems_[nodeShapeIndex_];
	if (!base) {
		qWarning() << "applyNodeEditedShapeToItem: null item at index" << nodeShapeIndex_;
		return;
	}
	auto *sh = dynamic_cast<laserapp::ShapeItem *>(base);
	if (!sh) {
		return;
	}
	QPainterPath local = localPathForShape(shape);
	if (local.isEmpty()) {
		qWarning() << "applyNodeEditedShapeToItem: localPathForShape returned empty path";
		return;
	}
	sh->setPath(local);
	sh->setTransform(shape.transform);
	sh->setPos(shape.translate);
}

void SvgView::clearNodeHandles() {
	for (QGraphicsItem *it : nodeHandleItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	for (QGraphicsItem *it : nodeHelperItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	nodeHandleItems_.clear();
	nodeHelperItems_.clear();
	nodeHandleIndex_.clear();
	nodeSegmentHandleIndex_.clear();
	nodePathElements_.clear();
	nodeSmoothAnchorElements_.clear();
	nodeShapeIndex_ = -1;
	nodeActiveHandle_ = -1;
	nodeSelectedHandle_ = -1;
	nodeActiveSegmentElement_ = -1;
	nodeDraggingSegment_ = false;
	nodeDragging_ = false;
	nodeDirty_ = false;
	nodeEditPendingCommit_ = false;
}

static bool shapeSupportsNodeEdit(const laserapp::SvgShape &shape) {
	switch (shape.type) {
		case laserapp::SvgShapeType::Path:
		case laserapp::SvgShapeType::Polyline:
		case laserapp::SvgShapeType::Polygon:
		case laserapp::SvgShapeType::Line:
			return true;
		default:
			return false;
	}
}

static bool shapeConvertibleToPathForNodeEdit(const laserapp::SvgShape &shape) {
	// Everything except images should be node-editable; for non-path primitives we convert to Path.
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
		case laserapp::SvgShapeType::Circle:
		case laserapp::SvgShapeType::Ellipse:
		case laserapp::SvgShapeType::Text:
			return true;
		default:
			return false;
	}
}

static QPainterPath textShapeToPath(const laserapp::SvgShape &shape) {
	QPainterPath out;
	if (shape.text.trimmed().isEmpty()) {
		return out;
	}
	QFont font;
	if (!shape.fontFamily.trimmed().isEmpty()) {
		font.setFamily(shape.fontFamily.trimmed());
	}
	font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);
	font.setBold(shape.fontBold);
	font.setItalic(shape.fontItalic);
	if (std::abs(shape.letterSpacing) > 1e-9) {
		font.setLetterSpacing(QFont::AbsoluteSpacing, shape.letterSpacing);
	}

	const double R = shape.textArcRadius;
	if (qFuzzyIsNull(R)) {
		const QStringList lines = shape.text.split('\n');
		QFontMetricsF fm(font);
		const double lh = (shape.lineHeight > 1e-9) ? shape.lineHeight : fm.height();
		int row = 0;
		for (const QString &line : lines) {
			if (shape.textVertical) {
				for (qsizetype ci = 0; ci < line.size(); ++ci) {
					const QString ch = line.mid(ci, 1);
					out.addText(shape.p1.x(), shape.p1.y() + (row * lh), font, ch);
					row++;
				}
				row++;
				continue;
			}
			double dx = 0.0;
			const double w = fm.horizontalAdvance(line);
			if (shape.textAlign == laserapp::TextAlign::Center) {
				dx = -w * 0.5;
			} else if (shape.textAlign == laserapp::TextAlign::Right) {
				dx = -w;
			}
			out.addText(shape.p1.x() + dx, shape.p1.y() + row * lh, font, line);
			row++;
		}
		if (shape.textWeldEnabled) {
			out = out.simplified();
		}
		return out;
	}

	QPointF center;
	if (shape.hasTextArcCenter) {
		center = shape.textArcCenter;
	} else {
		center = QPointF(shape.p1.x(), shape.p1.y() + R);
	}

	QFontMetricsF fm(font);
	double s = 0.0;
	const double startTheta = -M_PI_2;
	const QString arcText = shape.text.split('\n').join(" ");
	for (qsizetype i = 0; i < arcText.size(); ++i) {
		const QString ch = arcText.mid(i, 1);
		const double adv = fm.horizontalAdvance(ch);
		const double midS = s + adv * 0.5;
		const double theta = startTheta + (midS / R);
		const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
		const double rot = theta + M_PI_2;
		QPainterPath glyph;
		glyph.addText(0.0, 0.0, font, ch);
		if (!glyph.isEmpty()) {
			QTransform tr;
			tr.translate(pt.x(), pt.y());
			tr.rotateRadians(rot);
			tr.translate(-adv * 0.5, 0.0);
			out.addPath(tr.map(glyph));
		}
		s += adv;
	}
	if (shape.textWeldEnabled) {
		out = out.simplified();
	}
	return out;
}

static bool convertShapeToPathForNodeEdit(laserapp::SvgShape &shape) {
	if (shape.type == laserapp::SvgShapeType::Image) {
		return false;
	}
	if (shape.type == laserapp::SvgShapeType::Path) {
		return true;
	}
	QPainterPath p;
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
			// Guard against invalid rect
			if (!shape.rect.isValid() || shape.rect.isEmpty()) {
				return false;
			}
			p.addRect(shape.rect);
			break;
		case laserapp::SvgShapeType::Circle: {
			const qreal r = shape.rect.width();
			// Guard against invalid radius
			if (r <= 0.0 || !std::isfinite(r)) {
				return false;
			}
			p.addEllipse(shape.p1, r, r);
			break;
		}
		case laserapp::SvgShapeType::Ellipse:
			// Guard against invalid dimensions
			if (shape.rect.width() <= 0.0 || shape.rect.height() <= 0.0
				|| !std::isfinite(shape.rect.width()) || !std::isfinite(shape.rect.height())) {
				return false;
			}
			p.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case laserapp::SvgShapeType::Text:
			p = textShapeToPath(shape);
			break;
		default:
			return false;
	}
	if (p.isEmpty()) {
		return false;
	}
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = p;
	shape.points.clear();
	// Clear text-specific fields after conversion.
	shape.text.clear();
	shape.fontFamily.clear();
	shape.fontSize = 0.0;
	shape.textArcRadius = 0.0;
	shape.hasTextArcCenter = false;
	shape.textArcCenter = QPointF(0, 0);
	return true;
}

static QPainterPath buildPathFromElements(const QVector<QPainterPath::Element> &elems) {
	QPainterPath out;
	int i = 0;
	while (i < elems.size()) {
		const QPainterPath::Element e = elems[i];
		switch (e.type) {
			case QPainterPath::MoveToElement:
				out.moveTo(e.x, e.y);
				++i;
				break;
			case QPainterPath::LineToElement:
				out.lineTo(e.x, e.y);
				++i;
				break;
			case QPainterPath::CurveToElement: {
				if (i + 2 >= elems.size()) {
					++i;
					break;
				}
				const QPainterPath::Element c1 = elems[i];
				const QPainterPath::Element c2 = elems[i + 1];
				const QPainterPath::Element end = elems[i + 2];
				out.cubicTo(QPointF(c1.x, c1.y), QPointF(c2.x, c2.y), QPointF(end.x, end.y));
				i += 3;
				break;
			}
			case QPainterPath::CurveToDataElement:
				// Data elements are consumed by CurveToElement parsing.
				++i;
				break;
		}
	}
	return out;
}

void SvgView::rebuildNodePreview() {
	// v2 behavior updates the actual shape item live; no separate preview.
	clearExternalPreview();
}

void SvgView::updateNodeHandles() {
	if (nodeDragging_) {
		return;
	}
	if (!structuredMode_ || tool_ != Tool::EditNodes) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}
	if (!hasStructuredDocCache_ || structuredDocCache_.shapes.isEmpty()) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}

	const QVector<int> sel = selectedShapeIndices();

	if (sel.size() != 1) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}
	const int idx = sel[0];

	if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
		clearNodeHandles();
		clearExternalPreview();
		return;
	}

	laserapp::SvgShape shape = structuredDocCache_.shapes[idx];

	if (!shapeSupportsNodeEdit(shape)) {
		if (shapeConvertibleToPathForNodeEdit(shape)) {
			// Try to convert to path - if it fails, just exit cleanly
			if (!convertShapeToPathForNodeEdit(shape)) {
				qWarning() << "updateNodeHandles: convertShapeToPathForNodeEdit failed for shape type" << (int)shape.type;
				clearNodeHandles();
				clearExternalPreview();
				return;
			}
			// Update cache immediately so handles can appear right away.
			structuredDocCache_.shapes[idx] = shape;

			// Set nodeShapeIndex_ and related state BEFORE calling applyNodeEditedShapeToItem
			// so that the validation checks pass
			nodeShapeIndex_ = idx;
			nodeShapeStart_ = shape;
			nodeShapeEdited_ = shape;
			nodeDirty_ = false;
			nodeSmoothAnchorElements_.clear();

			// If this is already a ShapeItem (rect/circle/ellipse), update it live. Text will rebuild on commit.
			applyNodeEditedShapeToItem(shape);

			// Mark the conversion as needing to be committed when node editing is done.
			// Don't commit immediately because it triggers a full document rebuild which
			// would invalidate the scene while we're still setting up node editing.
			nodeEditPendingCommit_ = true;
		} else {
			clearNodeHandles();
			clearExternalPreview();
			return;
		}
	}


	if (nodeShapeIndex_ != idx) {
		flushPendingNodeCommit();
		clearNodeHandles();
		nodeShapeIndex_ = idx;
		// Double-check the index is still valid after conversion
		if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
			qWarning() << "updateNodeHandles: index out of range after conversion" << idx;
			nodeShapeIndex_ = -1;
			return;
		}
		nodeShapeStart_ = structuredDocCache_.shapes[idx];
		nodeShapeEdited_ = structuredDocCache_.shapes[idx];
		nodeDirty_ = false;
		nodeSmoothAnchorElements_.clear();
	}

	// Preserve pending commit flag if it was set during conversion above
	const bool hadPendingCommit = nodeEditPendingCommit_;

	// (Re)build handle graphics, but preserve selection state.
	const int prevSelected = nodeSelectedHandle_;
	for (QGraphicsItem *it : nodeHandleItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	for (QGraphicsItem *it : nodeHelperItems_) {
		if (!it) continue;
		scene_.removeItem(it);
		delete it;
	}
	nodeHandleItems_.clear();
	nodeHelperItems_.clear();
	nodeHandleIndex_.clear();
	nodeSegmentHandleIndex_.clear();
	nodePathElements_.clear();
	nodeActiveHandle_ = -1;
	nodeDirty_ = false;
	nodeSelectedHandle_ = prevSelected;

	// Final bounds check before accessing shape data
	if (idx < 0 || idx >= structuredDocCache_.shapes.size()) {
		qWarning() << "updateNodeHandles: index out of range before accessing shapeForHandles" << idx;
		clearNodeHandles();
		return;
	}

	const laserapp::SvgShape shapeForHandles = structuredDocCache_.shapes[idx];
	nodeShapeIndex_ = idx;
	nodeShapeStart_ = shapeForHandles;
	nodeShapeEdited_ = shapeForHandles;

	// Restore pending commit flag if it was set during conversion
	if (hadPendingCommit) {
		nodeEditPendingCommit_ = true;
	}

	const qreal px = sceneUnitsPerPixel();
	const qreal rAnchor = 5.0 * px;
	const qreal rCtrl = 4.0 * px;
	const qreal rSeg = 3.5 * px;
	QPen helperPen(QColor(0, 120, 215, 190), 0.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	helperPen.setCosmetic(true);
	auto lerp = [](const QPointF &a, const QPointF &b, double t) {
		return QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t);
	};
	auto cubicPoint = [&](const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3, double t) {
		const QPointF p01 = lerp(p0, p1, t);
		const QPointF p12 = lerp(p1, p2, t);
		const QPointF p23 = lerp(p2, p3, t);
		const QPointF p012 = lerp(p01, p12, t);
		const QPointF p123 = lerp(p12, p23, t);
		return lerp(p012, p123, t);
	};

	auto makeAnchor = [&](const QPointF &scenePos, int handleIdx) {
		const bool selected = (handleIdx == nodeSelectedHandle_);
		const bool smooth = nodeSmoothAnchorElements_.contains(handleIdx);
		auto *e = new QGraphicsEllipseItem(QRectF(-rAnchor, -rAnchor, 2 * rAnchor, 2 * rAnchor));
		e->setBrush(QBrush(selected ? QColor(0, 200, 220) : (smooth ? QColor(225, 255, 255) : QColor(255, 255, 255))));
		e->setPen(QPen(QColor(0, 120, 215), selected ? (1.5 * px) : 0.0));
		e->setPos(scenePos);
		e->setZValue(1e9 + 10);
		e->setFlag(QGraphicsItem::ItemIsSelectable, false);
		e->setFlag(QGraphicsItem::ItemIsMovable, false);
		e->setAcceptedMouseButtons(Qt::LeftButton);
		scene_.addItem(e);
		nodeHandleItems_.push_back(e);
		nodeHandleIndex_.insert(e, handleIdx);
	};
	
	auto makeControl = [&](const QPointF &scenePos, int handleIdx) {
		const bool selected = (handleIdx == nodeSelectedHandle_);
		auto *r = new QGraphicsRectItem(QRectF(-rCtrl, -rCtrl, 2 * rCtrl, 2 * rCtrl));
		r->setBrush(QBrush(selected ? QColor(255, 255, 255) : QColor(0, 200, 220)));
		r->setPen(QPen(QColor(0, 120, 215), selected ? (1.5 * px) : 0.0));
		r->setPos(scenePos);
		r->setZValue(1e9 + 10);
		r->setFlag(QGraphicsItem::ItemIsSelectable, false);
		r->setFlag(QGraphicsItem::ItemIsMovable, false);
		r->setAcceptedMouseButtons(Qt::LeftButton);
		scene_.addItem(r);
		nodeHandleItems_.push_back(r);
		nodeHandleIndex_.insert(r, handleIdx);
	};

	int handleCounter = 0;
	if (shapeForHandles.type == laserapp::SvgShapeType::Path) {
		// Guard against empty or invalid paths
		if (shapeForHandles.path.elementCount() == 0) {
			clearNodeHandles();
			clearExternalPreview();
			return;
		}

		nodePathElements_.clear();
		nodePathElements_.reserve(shapeForHandles.path.elementCount());
		for (int i = 0; i < shapeForHandles.path.elementCount(); ++i) {
			nodePathElements_.push_back(shapeForHandles.path.elementAt(i));
		}

		// Helper visuals (tangent lines + segment mid handles).
		for (int i = 0; i < nodePathElements_.size(); ++i) {
			const QPainterPath::Element e = nodePathElements_[i];
			if (e.type == QPainterPath::CurveToElement) {
				if (i + 2 < nodePathElements_.size()
					&& nodePathElements_[i + 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[i + 2].type == QPainterPath::CurveToDataElement
					&& i - 1 >= 0) {
					const QPointF startLocal(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
					const QPointF c1Local(nodePathElements_[i].x, nodePathElements_[i].y);
					const QPointF c2Local(nodePathElements_[i + 1].x, nodePathElements_[i + 1].y);
					const QPointF endLocal(nodePathElements_[i + 2].x, nodePathElements_[i + 2].y);
					const QPointF startScene = shapeLocalToScenePoint(shapeForHandles, startLocal);
					const QPointF c1Scene = shapeLocalToScenePoint(shapeForHandles, c1Local);
					const QPointF c2Scene = shapeLocalToScenePoint(shapeForHandles, c2Local);
					const QPointF endScene = shapeLocalToScenePoint(shapeForHandles, endLocal);

					auto *l1 = new QGraphicsLineItem(QLineF(startScene, c1Scene));
					l1->setPen(helperPen);
					l1->setZValue(1e9 + 5);
					l1->setAcceptedMouseButtons(Qt::NoButton);
					scene_.addItem(l1);
					nodeHelperItems_.push_back(l1);

					auto *l2 = new QGraphicsLineItem(QLineF(endScene, c2Scene));
					l2->setPen(helperPen);
					l2->setZValue(1e9 + 5);
					l2->setAcceptedMouseButtons(Qt::NoButton);
					scene_.addItem(l2);
					nodeHelperItems_.push_back(l2);
				}
			}
			if (e.type == QPainterPath::CurveToElement) {
				if (i + 2 < nodePathElements_.size()
					&& nodePathElements_[i + 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[i + 2].type == QPainterPath::CurveToDataElement
					&& i - 1 >= 0) {
					const QPointF p0(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
					const QPointF p1(nodePathElements_[i].x, nodePathElements_[i].y);
					const QPointF p2(nodePathElements_[i + 1].x, nodePathElements_[i + 1].y);
					const QPointF p3(nodePathElements_[i + 2].x, nodePathElements_[i + 2].y);
					const QPointF midLocal = cubicPoint(p0, p1, p2, p3, 0.5);
					const QPointF midScene = shapeLocalToScenePoint(shapeForHandles, midLocal);
					auto *seg = new QGraphicsEllipseItem(QRectF(-rSeg, -rSeg, 2 * rSeg, 2 * rSeg));
					seg->setBrush(QBrush(QColor(220, 220, 220)));
					seg->setPen(QPen(QColor(0, 120, 215), 0.0));
					seg->setPos(midScene);
					seg->setZValue(1e9 + 8);
					seg->setFlag(QGraphicsItem::ItemIsSelectable, false);
					seg->setFlag(QGraphicsItem::ItemIsMovable, false);
					seg->setAcceptedMouseButtons(Qt::LeftButton);
					scene_.addItem(seg);
					nodeHelperItems_.push_back(seg);
					nodeSegmentHandleIndex_.insert(seg, i);
				}
			}
			if (e.type == QPainterPath::LineToElement && i - 1 >= 0) {
				const QPointF aLocal(nodePathElements_[i - 1].x, nodePathElements_[i - 1].y);
				const QPointF bLocal(nodePathElements_[i].x, nodePathElements_[i].y);
				const QPointF midLocal = (aLocal + bLocal) * 0.5;
				const QPointF midScene = shapeLocalToScenePoint(shapeForHandles, midLocal);
				auto *seg = new QGraphicsEllipseItem(QRectF(-rSeg, -rSeg, 2 * rSeg, 2 * rSeg));
				seg->setBrush(QBrush(QColor(220, 220, 220)));
				seg->setPen(QPen(QColor(0, 120, 215), 0.0));
				seg->setPos(midScene);
				seg->setZValue(1e9 + 8);
				seg->setFlag(QGraphicsItem::ItemIsSelectable, false);
				seg->setFlag(QGraphicsItem::ItemIsMovable, false);
				seg->setAcceptedMouseButtons(Qt::LeftButton);
				scene_.addItem(seg);
				nodeHelperItems_.push_back(seg);
				nodeSegmentHandleIndex_.insert(seg, i);
			}
		}

		for (int i = 0; i < nodePathElements_.size(); ++i) {
			const QPainterPath::Element e = nodePathElements_[i];
			const QPointF localPos(e.x, e.y);
			const QPointF scenePos = shapeLocalToScenePoint(shapeForHandles, localPos);
			if (e.type == QPainterPath::CurveToElement || e.type == QPainterPath::CurveToDataElement) {
				// Distinguish control handles vs end anchors by position in the cubic triplet.
				// For CurveToElement: control1
				// For CurveToDataElement: control2 (i-? ) and end (i)
				// We treat the last element in a cubic triplet (i%3==2 relative) as an anchor.
				bool isAnchor = false;
				if (e.type == QPainterPath::CurveToDataElement) {
					// If previous element is CurveToDataElement and two back is CurveToElement, this is the end anchor.
					if (i >= 2 && nodePathElements_[i - 2].type == QPainterPath::CurveToElement) {
						isAnchor = true;
					}
				}
				if (isAnchor) {
					makeAnchor(scenePos, handleCounter++);
				} else {
					makeControl(scenePos, handleCounter++);
				}
			} else {
				// MoveTo/LineTo anchors.
				makeAnchor(scenePos, handleCounter++);
			}
		}
	} else if (shapeForHandles.type == laserapp::SvgShapeType::Polyline || shapeForHandles.type == laserapp::SvgShapeType::Polygon) {
		for (int i = 0; i < shapeForHandles.points.size(); ++i) {
			const QPointF scenePos = shapeLocalToScenePoint(shapeForHandles, shapeForHandles.points[i]);
			makeAnchor(scenePos, handleCounter++);
		}
	} else if (shapeForHandles.type == laserapp::SvgShapeType::Line) {
		makeAnchor(shapeLocalToScenePoint(shapeForHandles, shapeForHandles.p1), handleCounter++);
		makeAnchor(shapeLocalToScenePoint(shapeForHandles, shapeForHandles.p2), handleCounter++);
	}

	clearExternalPreview();
	if (!nodeHandleItems_.isEmpty()) {
		const int maxIdx = nodeHandleItems_.size() - 1;
		if (nodeSelectedHandle_ > maxIdx) nodeSelectedHandle_ = maxIdx;
	} else {
		nodeSelectedHandle_ = -1;
	}
}

bool SvgView::beginNodeDrag(const QPointF &scenePos) {
	if (!structuredMode_ || tool_ != Tool::EditNodes || !hasStructuredDocCache_) {
		return false;
	}
	QGraphicsItem *hit = scene_.itemAt(scenePos, viewportTransform());
	if (!hit) {
		const qreal tol = 6.0 * sceneUnitsPerPixel();
		QGraphicsItem *best = nullptr;
		qreal bestDist = 1e18;
		for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
			QGraphicsItem *h = it.key();
			if (!h) continue;
			const qreal d = QLineF(scenePos, h->scenePos()).length();
			if (d <= tol && d < bestDist) {
				bestDist = d;
				best = h;
			}
		}
		for (auto it = nodeSegmentHandleIndex_.constBegin(); it != nodeSegmentHandleIndex_.constEnd(); ++it) {
			QGraphicsItem *h = it.key();
			if (!h) continue;
			const qreal d = QLineF(scenePos, h->scenePos()).length();
			if (d <= tol && d < bestDist) {
				bestDist = d;
				best = h;
			}
		}
		hit = best;
	}
	if (!hit) {
		return false;
	}
	if (nodeHandleIndex_.contains(hit)) {
		nodeActiveHandle_ = nodeHandleIndex_.value(hit);
		nodeSelectedHandle_ = nodeActiveHandle_;
		nodeDraggingSegment_ = false;
		nodeActiveSegmentElement_ = -1;
		nodeDragging_ = true;
		nodeDirty_ = false;
	} else if (nodeSegmentHandleIndex_.contains(hit)) {
		nodeActiveHandle_ = -1;
		nodeActiveSegmentElement_ = nodeSegmentHandleIndex_.value(hit);
		nodeSelectedHandle_ = nodeActiveSegmentElement_;
		nodeDraggingSegment_ = true;
		nodeDragging_ = true;
		nodeDirty_ = false;
	} else {
		return false;
	}
	// Start from current cached shape.
	if (nodeShapeIndex_ >= 0 && nodeShapeIndex_ < structuredDocCache_.shapes.size()) {
		nodeShapeStart_ = structuredDocCache_.shapes[nodeShapeIndex_];
		nodeShapeEdited_ = nodeShapeStart_;
	} else {
		// Shape index is stale — abort drag.
		nodeDragging_ = false;
		return false;
	}
	nodeSnapDiagValid_ = false;
	clearExternalPreview();
	return true;
}

void SvgView::updateNodeDrag(const QPointF &scenePosIn) {
	if (!nodeDragging_ || nodeShapeIndex_ < 0 || !hasStructuredDocCache_) {
		return;
	}
	if (nodeShapeIndex_ >= structuredDocCache_.shapes.size()) {
		return;
	}
	laserapp::SvgShape shape = nodeShapeEdited_;
	QPointF scenePos = scenePosIn;
	if (snapDiagnosticsEnabled_) {
		nodeSnapDiagValid_ = true;
		nodeSnapDiagIn_ = scenePosIn;
		nodeSnapDiagOut_ = scenePosIn;
		nodeSnapDiagUsedWeld_ = false;
		nodeSnapDiagPointObj_ = false;
		nodeSnapDiagXObj_ = false;
		nodeSnapDiagYObj_ = false;
		nodeSnapDiagXGrid_ = false;
		nodeSnapDiagYGrid_ = false;
	}
	// NOTE: Grid visibility (gridEnabled_) is not the same as snapping.
	// Snap-to-grid is controlled by snapEnabled_ and respects Alt/Shift/Ctrl modifiers.
	if (snapEnabled_) {
		const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
		if (!mods.testFlag(Qt::AltModifier)) {
			const qreal step = (gridStep_ > 0) ? gridStep_ : 1.0;
			scenePos.setX(qRound(scenePos.x() / step) * step);
			scenePos.setY(qRound(scenePos.y() / step) * step);
		}
	}

	// Welding (node snap): when dragging an anchor, snap to nearby anchors.
	auto isPathAnchorElementIndex = [&](int elementIndex) -> bool {
		if (elementIndex < 0 || elementIndex >= nodePathElements_.size()) return false;
		const auto t = nodePathElements_[elementIndex].type;
		if (t == QPainterPath::MoveToElement || t == QPainterPath::LineToElement) return true;
		if (t == QPainterPath::CurveToDataElement) {
			// End anchor of a cubic is the 2nd data element (i-2 is CurveToElement).
			return (elementIndex >= 2 && nodePathElements_[elementIndex - 2].type == QPainterPath::CurveToElement);
		}
		return false;
	};

	auto tryWeldSnapScenePos = [&](const QPointF &currentScenePos) -> QPointF {
		const qreal tol = 6.0 * sceneUnitsPerPixel();
		QPointF best = currentScenePos;
		qreal bestDist = tol;
		if (shape.type == laserapp::SvgShapeType::Path) {
			for (int i = 0; i < nodePathElements_.size(); ++i) {
				if (i == nodeActiveHandle_) continue;
				if (!isPathAnchorElementIndex(i)) continue;
				const QPointF local(nodePathElements_[i].x, nodePathElements_[i].y);
				const QPointF cand = shapeLocalToScenePoint(shape, local);
				const qreal d = QLineF(currentScenePos, cand).length();
				if (d < bestDist) {
					bestDist = d;
					best = cand;
				}
			}
		} else if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon) {
			for (int i = 0; i < shape.points.size(); ++i) {
				if (i == nodeActiveHandle_) continue;
				const QPointF cand = shapeLocalToScenePoint(shape, shape.points[i]);
				const qreal d = QLineF(currentScenePos, cand).length();
				if (d < bestDist) {
					bestDist = d;
					best = cand;
				}
			}
		} else if (shape.type == laserapp::SvgShapeType::Line) {
			const QPointF p1s = shapeLocalToScenePoint(shape, shape.p1);
			const QPointF p2s = shapeLocalToScenePoint(shape, shape.p2);
			if (nodeActiveHandle_ == 0) {
				const qreal d = QLineF(currentScenePos, p2s).length();
				if (d < bestDist) best = p2s;
			} else if (nodeActiveHandle_ == 1) {
				const qreal d = QLineF(currentScenePos, p1s).length();
				if (d < bestDist) best = p1s;
			}
		}
		return best;
	};
	// Apply weld snap only for anchor drags (not control handles or segment bending).
	if (!nodeDraggingSegment_) {
		bool isAnchorDrag = false;
		if (shape.type == laserapp::SvgShapeType::Path) {
			isAnchorDrag = isPathAnchorElementIndex(nodeActiveHandle_);
		} else if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon || shape.type == laserapp::SvgShapeType::Line) {
			isAnchorDrag = (nodeActiveHandle_ >= 0);
		}
		if (isAnchorDrag) {
			// Allow snapping to other shapes + snap-to-grid using the same rules as other tools.
			// Ignore our own shape while object-snapping.
			const QPointF beforeSnap = scenePos;
			const QPointF afterSnap = snapScenePoint(scenePos, nodeShapeIndex_);
			const QPointF afterWeld = tryWeldSnapScenePos(afterSnap);
			scenePos = afterWeld;
			if (snapDiagnosticsEnabled_) {
				nodeSnapDiagOut_ = scenePos;
				nodeSnapDiagUsedWeld_ = (afterWeld != afterSnap);
				// Capture the most recent snapScenePoint() decision flags.
				nodeSnapDiagPointObj_ = snapDiagPointObj_;
				nodeSnapDiagXObj_ = snapDiagXObj_;
				nodeSnapDiagYObj_ = snapDiagYObj_;
				nodeSnapDiagXGrid_ = snapDiagXGrid_;
				nodeSnapDiagYGrid_ = snapDiagYGrid_;
				// If snapping did nothing, keep these false.
				if (afterSnap == beforeSnap) {
					nodeSnapDiagPointObj_ = false;
					nodeSnapDiagXObj_ = false;
					nodeSnapDiagYObj_ = false;
					nodeSnapDiagXGrid_ = false;
					nodeSnapDiagYGrid_ = false;
				}
				if (viewport()) viewport()->update();
			}
		}
	}

	QPointF local;
	if (!shapeSceneToLocalPoint(shape, scenePos, local)) {
		return;
	}

	// Segment drag: bend a straight segment into a Bezier by creating/adjusting control points.
	if (nodeDraggingSegment_ && shape.type == laserapp::SvgShapeType::Path) {
		const int ei = nodeActiveSegmentElement_;
		if (ei <= 0 || ei >= nodePathElements_.size()) {
			return;
		}
		if (nodePathElements_[ei].type != QPainterPath::LineToElement && nodePathElements_[ei].type != QPainterPath::CurveToElement) {
			return;
		}
		const QPointF a(nodePathElements_[ei - 1].x, nodePathElements_[ei - 1].y);
		QPointF b;
		if (nodePathElements_[ei].type == QPainterPath::LineToElement) {
			b = QPointF(nodePathElements_[ei].x, nodePathElements_[ei].y);
		} else {
			// Already a curve: end point is (ei+2).
			if (ei + 2 >= nodePathElements_.size()) return;
			b = QPointF(nodePathElements_[ei + 2].x, nodePathElements_[ei + 2].y);
		}
		auto lerp = [](const QPointF &a, const QPointF &b, double t) {
			return QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t);
		};
		auto cubicPoint = [&](const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3, double t) {
			const QPointF p01 = lerp(p0, p1, t);
			const QPointF p12 = lerp(p1, p2, t);
			const QPointF p23 = lerp(p2, p3, t);
			const QPointF p012 = lerp(p01, p12, t);
			const QPointF p123 = lerp(p12, p23, t);
			return lerp(p012, p123, t);
		};
		QPointF mid;
		if (nodePathElements_[ei].type == QPainterPath::CurveToElement) {
			const QPointF p0 = a;
			const QPointF p1(nodePathElements_[ei].x, nodePathElements_[ei].y);
			const QPointF p2(nodePathElements_[ei + 1].x, nodePathElements_[ei + 1].y);
			const QPointF p3 = b;
			mid = cubicPoint(p0, p1, p2, p3, 0.5);
		} else {
			mid = (a + b) * 0.5;
		}
		const QPointF delta = (local - mid);
		const QPointF c1 = a + (b - a) * (1.0 / 3.0) + delta;
		const QPointF c2 = a + (b - a) * (2.0 / 3.0) + delta;

		if (nodePathElements_[ei].type == QPainterPath::LineToElement) {
			// Replace LineTo with CurveTo + 2 data elements.
			QPainterPath::Element endEl = nodePathElements_[ei];
			endEl.type = QPainterPath::CurveToDataElement;
			QPainterPath::Element c2El;
			c2El.type = QPainterPath::CurveToDataElement;
			c2El.x = c2.x();
			c2El.y = c2.y();
			nodePathElements_[ei].type = QPainterPath::CurveToElement;
			nodePathElements_[ei].x = c1.x();
			nodePathElements_[ei].y = c1.y();
			nodePathElements_.insert(ei + 1, c2El);
			nodePathElements_.insert(ei + 2, endEl);

			// Indices shifted — reset smooth set and mark new curve anchors.
			nodeSmoothAnchorElements_.clear();
			const int startAnchor = ei - 1;
			const int endAnchor = ei + 2;
			if (startAnchor >= 0) nodeSmoothAnchorElements_.insert(startAnchor);
			if (endAnchor >= 0 && endAnchor < nodePathElements_.size()) nodeSmoothAnchorElements_.insert(endAnchor);
		} else {
			// Update existing cubic's control points.
			if (ei + 1 >= nodePathElements_.size()) return;
			// “Pull” curve by moving both control points.
			nodePathElements_[ei].x += delta.x();
			nodePathElements_[ei].y += delta.y();
			nodePathElements_[ei + 1].x += delta.x();
			nodePathElements_[ei + 1].y += delta.y();
		}

		// Move the segment handle item with the cursor for immediate feedback.
		for (auto it = nodeSegmentHandleIndex_.constBegin(); it != nodeSegmentHandleIndex_.constEnd(); ++it) {
			if (it.value() == nodeActiveSegmentElement_ && it.key()) {
				it.key()->setPos(scenePos);
				break;
			}
		}

		shape.path = buildPathFromElements(nodePathElements_);
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}

	// Move the active handle item with the cursor for immediate feedback.
	for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
		if (it.value() == nodeActiveHandle_ && it.key()) {
			it.key()->setPos(scenePos);
			break;
		}
	}

	// Update geometry based on shape type.
	if (shape.type == laserapp::SvgShapeType::Path) {
		// Map handle index -> element index (1:1 with our handle creation order).
		if (nodeActiveHandle_ < 0 || nodeActiveHandle_ >= nodePathElements_.size()) {
			return;
		}
		// Update our cached elements and rebuild the painter path.
		nodePathElements_[nodeActiveHandle_].x = local.x();
		nodePathElements_[nodeActiveHandle_].y = local.y();

		// Smooth node behavior: mirror the opposite handle across the anchor.
		const int moved = nodeActiveHandle_;
		const auto movedType = nodePathElements_[moved].type;
		if (movedType == QPainterPath::CurveToElement) {
			// Moving control1 of a cubic: mirror the previous segment's control2 about the shared start anchor.
			const int anchorIdx = moved - 1;
			if (anchorIdx >= 0 && nodeSmoothAnchorElements_.contains(anchorIdx)) {
				// Previous segment is cubic if this anchor is a cubic end (CurveToDataElement with CurveToElement two back).
				if (anchorIdx >= 2
					&& nodePathElements_[anchorIdx].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[anchorIdx - 1].type == QPainterPath::CurveToDataElement
					&& nodePathElements_[anchorIdx - 2].type == QPainterPath::CurveToElement) {
					const QPointF anchor(nodePathElements_[anchorIdx].x, nodePathElements_[anchorIdx].y);
					const QPointF movedPt(local.x(), local.y());
					const QPointF mirrored = anchor * 2.0 - movedPt;
					const int otherHandle = anchorIdx - 1; // previous control2
					nodePathElements_[otherHandle].x = mirrored.x();
					nodePathElements_[otherHandle].y = mirrored.y();
					// Move the other handle item for immediate feedback.
					for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
						if (it.value() == otherHandle && it.key()) {
							it.key()->setPos(shapeLocalToScenePoint(shape, mirrored));
							break;
						}
					}
				}
			}
		} else if (movedType == QPainterPath::CurveToDataElement) {
			// Could be control2 of a cubic; if so, mirror the next segment's control1 about the shared end anchor.
			if (moved - 1 >= 0
				&& nodePathElements_[moved - 1].type == QPainterPath::CurveToElement
				&& moved + 1 < nodePathElements_.size()
				&& nodePathElements_[moved + 1].type == QPainterPath::CurveToDataElement) {
				const int anchorIdx = moved + 1; // end anchor
				if (nodeSmoothAnchorElements_.contains(anchorIdx)) {
					const int nextStart = anchorIdx + 1;
					if (nextStart < nodePathElements_.size() && nodePathElements_[nextStart].type == QPainterPath::CurveToElement) {
						const QPointF anchor(nodePathElements_[anchorIdx].x, nodePathElements_[anchorIdx].y);
						const QPointF movedPt(local.x(), local.y());
						const QPointF mirrored = anchor * 2.0 - movedPt;
						const int otherHandle = nextStart; // next control1
						nodePathElements_[otherHandle].x = mirrored.x();
						nodePathElements_[otherHandle].y = mirrored.y();
						for (auto it = nodeHandleIndex_.constBegin(); it != nodeHandleIndex_.constEnd(); ++it) {
							if (it.value() == otherHandle && it.key()) {
								it.key()->setPos(shapeLocalToScenePoint(shape, mirrored));
								break;
							}
						}
					}
				}
			}
		}

		shape.path = buildPathFromElements(nodePathElements_);
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
	if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon) {
		if (nodeActiveHandle_ < 0 || nodeActiveHandle_ >= shape.points.size()) {
			return;
		}
		shape.points[nodeActiveHandle_] = local;
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
	if (shape.type == laserapp::SvgShapeType::Line) {
		if (nodeActiveHandle_ == 0) {
			shape.p1 = local;
		} else if (nodeActiveHandle_ == 1) {
			shape.p2 = local;
		} else {
			return;
		}
		nodeShapeEdited_ = shape;
		nodeDirty_ = true;
		applyNodeEditedShapeToItem(nodeShapeEdited_);
		return;
	}
}

void SvgView::endNodeDrag(bool commit) {
	if (!nodeDragging_) {
		return;
	}
	const int idx = nodeShapeIndex_;
	const bool dirty = nodeDirty_;
	const laserapp::SvgShape edited = nodeShapeEdited_;
	nodeDragging_ = false;
	nodeSnapDiagValid_ = false;
	nodeActiveHandle_ = -1;
	nodeDirty_ = false;
	clearExternalPreview();
	if (!commit && dirty) {
		// Revert the live-edited item.
		applyNodeEditedShapeToItem(nodeShapeStart_);
		updateNodeHandles();
		return;
	}
	if (commit && dirty && idx >= 0 && hasStructuredDocCache_ && idx < structuredDocCache_.shapes.size()) {
		// Update cache and scene item in-place — no full scene rebuild.
		structuredDocCache_.shapes[idx] = edited;
		applyNodeEditedShapeToItem(edited);
		nodeEditPendingCommit_ = true;
		// Defer handle rebuild so it happens after the mouse release event returns.
		// Rebuilding handles synchronously inside endNodeDrag has never been done
		// and causes crashes (scene items deleted during event processing).
		if (tool_ == Tool::EditNodes) {
			QTimer::singleShot(0, this, &SvgView::updateNodeHandles);
		}
		return;
	}
	if (tool_ == Tool::EditNodes) {
		updateNodeHandles();
	}
}

void SvgView::flushPendingNodeCommit() {
	if (!nodeEditPendingCommit_) {
		return;
	}
	nodeEditPendingCommit_ = false;
	const int idx = nodeShapeIndex_;
	if (idx < 0 || !hasStructuredDocCache_ || idx >= structuredDocCache_.shapes.size()) {
		return;
	}
	auto cb = onShapeEdited;
	if (!cb) {
		return;
	}
	const laserapp::SvgShape edited = structuredDocCache_.shapes[idx];
	cb(idx, edited, QString("Edit Nodes"));
}

void SvgView::showStructured(const laserapp::SvgDocument &doc,
							  const std::function<void(int, QPointF, QPointF)> &onMoved,
							  bool snapEnabled,
							  const QByteArray &svgBytes) {
	QElapsedTimer _t_showStructured; _t_showStructured.start();
    qDebug() << "SvgView::showStructured: start shapes:" << doc.shapes.size();
	const QByteArray callerSvgBytes = svgBytes;
	clearStructured();
	snapEnabled_ = snapEnabled;
	structuredDocCache_ = doc;
	hasStructuredDocCache_ = true;
	// Pre-rasterize full document to PNG crops for image shapes when possible.
	// This helps preserve masks/filters/ancestor-applied effects for image previews
	// when element-level isolation is impossible (no element id).
	if (!callerSvgBytes.isEmpty()) {
		std::unique_ptr<QSvgRenderer> tempFullR;
		QImage fullImg;
		QSize fullTarget;
		// Try to create a temporary renderer to obtain viewBox/default size
		tempFullR = std::make_unique<QSvgRenderer>(callerSvgBytes);
		if (tempFullR->isValid()) {
			fullTarget = tempFullR->defaultSize();
		}
		if (fullTarget.isEmpty()) fullTarget = QSize(2048, 2048);
		fullTarget = svg_image_utils::clampRasterSize(fullTarget.width(), fullTarget.height());
		bool cairoOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, fullImg, fullTarget);
		if (!cairoOk || fullImg.isNull()) {
			// fallback to QSvgRenderer render
			if (tempFullR && tempFullR->isValid()) {
				fullImg = QImage(fullTarget, QImage::Format_ARGB32);
				fullImg.fill(Qt::transparent);
				QPainter p(&fullImg);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setRenderHint(QPainter::SmoothPixmapTransform, true);
				tempFullR->render(&p);
			}
		}
		if (!fullImg.isNull()) {
			const QRectF vb = (tempFullR && tempFullR->isValid()) ? tempFullR->viewBoxF() : QRectF();
			QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
			dtmp.cdUp(); dtmp.mkpath("AxisGlamDiagnostics");
			for (int si = 0; si < structuredDocCache_.shapes.size(); ++si) {
				auto &s = structuredDocCache_.shapes[si];
				if (s.type != laserapp::SvgShapeType::Image) continue;
				// Skip pre-rasterization for images with data URIs - they already contain
				// the actual image data and should be loaded directly. This is especially
				// important for AI-processed images where the data URI contains the result.
				if (s.href.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) continue;
				// Skip pre-rasterization for file:// URLs - these are external images
				// that should be loaded directly from the file, not from a document crop.
				// Pre-rasterizing these would capture other shapes underneath the image area.
				if (s.href.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) continue;
				QRect pixelRect;
				if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
					const double sx = double(fullImg.width()) / vb.width();
					const double sy = double(fullImg.height()) / vb.height();
					int lx = qBound(0, int(std::floor((s.rect.left() - vb.left()) * sx)), fullImg.width()-1);
					int ty = qBound(0, int(std::floor((s.rect.top() - vb.top()) * sy)), fullImg.height()-1);
					int rx = qBound(0, int(std::ceil((s.rect.right() - vb.left()) * sx)), fullImg.width());
					int by = qBound(0, int(std::ceil((s.rect.bottom() - vb.top()) * sy)), fullImg.height());
					if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
				} else {
					int lx = qBound(0, int(std::floor(s.rect.left())), fullImg.width()-1);
					int ty = qBound(0, int(std::floor(s.rect.top())), fullImg.height()-1);
					int rx = qBound(0, int(std::ceil(s.rect.right())), fullImg.width());
					int by = qBound(0, int(std::ceil(s.rect.bottom())), fullImg.height());
					if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
				}
				if (pixelRect.isValid() && !pixelRect.isEmpty()) {
					const int margin = qMax(16, int(std::min(fullImg.width(), fullImg.height()) * 0.02));
					pixelRect.adjust(-margin, -margin, margin, margin);
					pixelRect = pixelRect.intersected(fullImg.rect());
					if (!pixelRect.isNull() && pixelRect.isValid()) {
						QImage crop = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32);
						// if crop contains any non-transparent pixels, write it to temp and replace href
						bool found = false;
						for (int yy = 0; yy < crop.height() && !found; ++yy) {
							const QRgb *row = reinterpret_cast<const QRgb*>(crop.constScanLine(yy));
							for (int xx = 0; xx < crop.width(); ++xx) { if (qAlpha(row[xx]) != 0) { found = true; break; } }
						}
						if (found) {
							const QString outPath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/full_shape_%1.png").arg(si));
							crop.save(outPath, "PNG");
							qDebug() << "Wrote full-document crop for shape" << si << "->" << outPath << "pixelRect" << pixelRect;
							// Replace shape href with local file path so loader will load the pre-rasterized PNG.
							s.href = outPath;
						}
					}
				}
			}
		}
	}
	structuredTypes_.clear();
	structuredMode_ = true;
	cancelDrawing();
	svgItem_.setVisible(false);

	auto rasterizeSvgToPixmap = [](const QByteArray &svgBytes, const QSize &targetPx) -> QPixmap {
		if (svgBytes.isEmpty()) return QPixmap();
		QSvgRenderer r(svgBytes);
		if (!r.isValid()) return QPixmap();
		QSize sz = targetPx;
		if (sz.isEmpty()) sz = r.defaultSize();
		if (sz.isEmpty()) sz = QSize(512, 512);
		sz = svg_image_utils::clampRasterSize(sz.width(), sz.height());
		QImage img(sz, QImage::Format_ARGB32_Premultiplied);
		img.fill(Qt::transparent);
		{
			QPainter p(&img);
			p.setRenderHint(QPainter::Antialiasing, true);
			p.setRenderHint(QPainter::SmoothPixmapTransform, true);
			r.render(&p, QRectF(QPointF(0, 0), QSizeF(sz)));
		}
		return QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
	};

	auto loadPixmapFromHref = [this, &rasterizeSvgToPixmap](const QString &hrefRaw, const QSizeF &sizeHintSceneUnits) -> QPixmap {
		QString href = hrefRaw.trimmed();
		if (href.isEmpty()) {
			return QPixmap();
		}
		QSize targetPx;
		if (sizeHintSceneUnits.isValid() && sizeHintSceneUnits.width() > 0.0 && sizeHintSceneUnits.height() > 0.0) {
			// Scene/document units are mm. Rasterize using dpi -> px for crisp display.
			const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
			const int wPx = qCeil(sizeHintSceneUnits.width() * pxPerMm);
			const int hPx = qCeil(sizeHintSceneUnits.height() * pxPerMm);
			targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
		}
		if (href.startsWith("data:", Qt::CaseInsensitive)) {
			const int comma = href.indexOf(',');
			if (comma > 0) {
				const QString meta = href.left(comma);
				QString payload = href.mid(comma + 1);
				payload = QUrl::fromPercentEncoding(payload.toUtf8());
				payload.remove(QRegularExpression("\\s+"));
				QByteArray bytes;
				if (meta.contains("base64", Qt::CaseInsensitive)) {
					bytes = QByteArray::fromBase64(payload.toUtf8());
				} else {
					bytes = payload.toUtf8();
				}

				// If the data URL contains embedded SVG, rasterize it to a pixmap.
				if (meta.contains("image/svg", Qt::CaseInsensitive) || bytes.startsWith("<svg") || bytes.contains("<svg")) {
					const QPixmap pm = rasterizeSvgToPixmap(bytes, targetPx);
					if (!pm.isNull()) {
						return pm;
					}
				}

				// Decode raster image bytes using the utility which guarantees ARGB32 output.
			QImage img = svg_image_utils::decodeImageFromDataBytes(bytes);
			if (!img.isNull()) {
				}

				// Fallback to QPixmap::loadFromData if needed.
				QPixmap pm;
				pm.loadFromData(bytes);
				return pm;
			}
			return QPixmap();
		}

		// Decode %xx for local paths.
		href = QUrl::fromPercentEncoding(href.toUtf8());

		QUrl url(href);
		const QString scheme = url.scheme().toLower();
		if (scheme == "http" || scheme == "https") {
			const QString cached = svg_image_utils::downloadRemoteToCache(url);
			if (!cached.isEmpty()) {
				if (QFileInfo(cached).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
					QFile f(cached);
					if (f.open(QIODevice::ReadOnly)) {
						const QPixmap pm = rasterizeSvgToPixmap(f.readAll(), targetPx);
						if (!pm.isNull()) {
							return pm;
						}
					}
				}
				QImageReader reader(cached);
				reader.setAutoTransform(true);
				const QSize imgSize = reader.size();
				const int kMaxPreviewDim = 2048;
				if (imgSize.isValid()) {
					const int maxDim = std::max(imgSize.width(), imgSize.height());
					if (maxDim > kMaxPreviewDim) {
						return QPixmap();
					}
				}
				if (targetPx.isValid() && targetPx.width() > 0 && targetPx.height() > 0) {
					reader.setScaledSize(targetPx);
				}
				QImage img = reader.read();
				if (!img.isNull()) {
					img = img.convertToFormat(QImage::Format_ARGB32);
					return QPixmap::fromImage(img);
				}
				return QPixmap(cached);
			}
			return QPixmap();
		}
		QString localPath;
		if (url.isValid() && url.isLocalFile()) {
			localPath = url.toLocalFile();
		} else {
			localPath = href;
		}
		if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
			localPath = QDir(resourceBaseDir_).filePath(localPath);
		}
		if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
			if (QFileInfo(localPath).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
				QFile f(localPath);
				if (f.open(QIODevice::ReadOnly)) {
					const QPixmap pm = rasterizeSvgToPixmap(f.readAll(), targetPx);
					if (!pm.isNull()) {
						return pm;
					}
				}
			}
			const QString ext = QFileInfo(localPath).suffix().trimmed().toLower();
			const bool isRaster = (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp");
			// Always allow raster preview - safe-mode was causing blank canvas issues
			qDebug() << "loadPixmapFromHref: loading raster" << localPath;
			QImageReader reader(localPath);
			reader.setAutoTransform(true);
			const QSize imgSize = reader.size();
			const int kMaxPreviewDim = 2048;
			if (imgSize.isValid()) {
				const int maxDim = std::max(imgSize.width(), imgSize.height());
				if (maxDim > kMaxPreviewDim) {
					return QPixmap();
				}
			}
			if (targetPx.isValid() && targetPx.width() > 0 && targetPx.height() > 0) {
				reader.setScaledSize(targetPx);
			}
			QElapsedTimer _t_img; _t_img.start();
			QImage img = reader.read();
			qDebug() << "loadPixmapFromHref: read image ms:" << _t_img.elapsed() << "path:" << localPath << "null?" << img.isNull();
			if (!img.isNull()) {
				img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
				return QPixmap::fromImage(img);
			}
			return QPixmap(localPath);
		}
		return QPixmap();
	};

	structuredItems_.reserve(doc.shapes.size());
	structuredTypes_.reserve(doc.shapes.size());

	qDebug() << "SvgView::showStructured: after reserve, about to build items";

	// If structured import produced no shapes (preview-only SVG), rasterize
	// the full document and create a single ImageItem positioned using the
	// tight non-transparent bbox. This helps match full-SVG previews (e.g.
	// VSCode) when structured parsing yields nothing useful.
	if (doc.shapes.empty()) {
		qDebug() << "SvgView::showStructured: shapes empty — attempting full-document raster fallback";
		// Prefer the shared renderer if available, otherwise rasterize from
		// the structured document's serialized SVG text.
		bool usedRenderer = false;
		QSize target;
		std::unique_ptr<QSvgRenderer> tempR;
		QSvgRenderer *useR = nullptr;
		if (renderer_ && renderer_->isValid()) {
			useR = renderer_.get();
			usedRenderer = true;
		} else {
			// Prefer using svgBytes passed from the caller (original input bytes).
			if (!svgBytes.isEmpty()) {
				tempR = std::make_unique<QSvgRenderer>(svgBytes);
				if (tempR->isValid()) {
					useR = tempR.get();
					qDebug() << "SvgView::showStructured: created temporary QSvgRenderer from caller-provided svgBytes";
				} else {
					qDebug() << "SvgView::showStructured: temporary QSvgRenderer from svgBytes invalid";
				}
			} else {
				// Fall back to serializing the structured document if caller didn't provide bytes.
				const QString svgText = laserapp::documentToSvg(doc);
				const QByteArray serialized = svgText.toUtf8();
				if (!serialized.isEmpty()) {
					tempR = std::make_unique<QSvgRenderer>(serialized);
					if (tempR->isValid()) {
						useR = tempR.get();
						qDebug() << "SvgView::showStructured: created temporary QSvgRenderer from structured doc";
					} else {
						qDebug() << "SvgView::showStructured: temporary QSvgRenderer invalid";
					}
				} else {
					qDebug() << "SvgView::showStructured: documentToSvg returned empty text and no svgBytes provided";
				}
			}
		}
		if (!useR || !useR->isValid()) {
			qDebug() << "SvgView::showStructured: no valid renderer available for fallback";
		} else {
			target = useR->defaultSize();
			if (target.isEmpty()) target = QSize(2048, 2048);
			target = svg_image_utils::clampRasterSize(target.width(), target.height());
			QImage fullImg(target, QImage::Format_ARGB32);
			fullImg.fill(Qt::transparent);
			bool renderedOk = false;
			// Prefer Cairo/librsvg rasterization when available (more accurate for filters/masks).
			if (!callerSvgBytes.isEmpty()) {
				renderedOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, fullImg, target);
			}
			if (!renderedOk) {
				QPainter p(&fullImg);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setRenderHint(QPainter::SmoothPixmapTransform, true);
				useR->render(&p);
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
				const QRectF vb = useR->viewBoxF();
				if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
					const double sx = vb.width() / double(fullImg.width());
					const double sy = vb.height() / double(fullImg.height());
					docRect = QRectF(vb.left() + pixelRect.left() * sx,
									 vb.top() + pixelRect.top() * sy,
									 pixelRect.width() * sx,
									 pixelRect.height() * sy);
				} else {
					docRect = QRectF(pixelRect.left(), pixelRect.top(), pixelRect.width(), pixelRect.height());
				}

					// Convert docRect from SVG user units to scene millimeters when possible.
					// Many exporters emit coordinates in px; convert using root width/height and viewBox heuristics.
					auto parseLengthWithUnitsLocal = [&](const QString &s) -> std::optional<std::pair<double,double>> {
						QString t = s.trimmed();
						if (t.isEmpty()) return std::nullopt;
						static const QRegularExpression re("^\\s*([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)([a-zA-Z%]*)\\s*$");
						auto m = re.match(t);
						if (!m.hasMatch()) return std::nullopt;
						bool ok = false;
						const double val = m.captured(1).toDouble(&ok);
						if (!ok) return std::nullopt;
						QString unit = m.captured(2).toLower();
						if (unit.isEmpty()) unit = "px";
						double mm = 0.0;
						if (unit == "mm") mm = val;
						else if (unit == "cm") mm = val * 10.0;
						else if (unit == "in") mm = val * 25.4;
						else if (unit == "pt") mm = val * 25.4 / 72.0;
						else if (unit == "pc") mm = val * 25.4 / 6.0;
						else if (unit == "px") mm = val * 25.4 / 96.0;
						else return std::nullopt;
						return std::make_pair(val, mm);
					};

					double userUnitToMmLocal = 25.4 / 96.0;
					// Try to parse caller SVG header for width/height
					QString rootWidth, rootHeight, rootViewBox;
					if (!callerSvgBytes.isEmpty()) {
						const QString s = QString::fromUtf8(callerSvgBytes);
						// crude extraction of attributes from <svg ...>
						QRegularExpression reSvg("<svg[^>]*>", QRegularExpression::CaseInsensitiveOption);
						auto m = reSvg.match(s);
						QString svgTag = m.hasMatch() ? m.captured(0) : QString();
						if (!svgTag.isEmpty()) {
							QRegularExpression reW("\\bwidth=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							QRegularExpression reH("\\bheight=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							QRegularExpression reVB("\\bviewBox=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							auto mw = reW.match(svgTag);
							if (mw.hasMatch()) rootWidth = mw.captured(1);
							auto mh = reH.match(svgTag);
							if (mh.hasMatch()) rootHeight = mh.captured(1);
							auto mv = reVB.match(svgTag);
							if (mv.hasMatch()) rootViewBox = mv.captured(1);
						}
					}
					// parse viewBox numbers (e.g. "minx miny width height")
					QStringList vbParts = rootViewBox.split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts);
					QVector<double> vbnumsLocal;
					for (const QString &p : vbParts) {
						bool ok = false; double v = p.toDouble(&ok); if (ok) vbnumsLocal.push_back(v);
					}
					const bool vbValidLocal = (vbnumsLocal.size() >= 4 && vbnumsLocal[2] > 0.0 && vbnumsLocal[3] > 0.0);
					std::optional<std::pair<double,double>> wParsedLocal, hParsedLocal;
					if (!rootWidth.isEmpty()) wParsedLocal = parseLengthWithUnitsLocal(rootWidth);
					if (!rootHeight.isEmpty()) hParsedLocal = parseLengthWithUnitsLocal(rootHeight);
					if (wParsedLocal.has_value() && vbValidLocal) {
						userUnitToMmLocal = wParsedLocal->second / vbnumsLocal[2];
					} else if (hParsedLocal.has_value() && vbValidLocal) {
						userUnitToMmLocal = hParsedLocal->second / vbnumsLocal[3];
					} else if (wParsedLocal.has_value()) {
						userUnitToMmLocal = wParsedLocal->second / wParsedLocal->first;
					} else if (hParsedLocal.has_value()) {
						userUnitToMmLocal = hParsedLocal->second / hParsedLocal->first;
					}

					if (userUnitToMmLocal > 0.0 && !qFuzzyCompare(userUnitToMmLocal, 25.4/96.0)) {
						docRect = QRectF(docRect.left() * userUnitToMmLocal, docRect.top() * userUnitToMmLocal,
										 docRect.width() * userUnitToMmLocal, docRect.height() * userUnitToMmLocal);
						qDebug() << "Applied SVG->mm scale to full-doc fallback:" << userUnitToMmLocal;
					}

				QImage cropped = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
				QPixmap pm = QPixmap::fromImage(cropped);

				QPointF initialTranslate(docRect.left(), docRect.top());
				QRectF rectForItem(0.0, 0.0, docRect.width(), docRect.height());
				auto *imgItem = new laserapp::ImageItem(0, pm, rectForItem, initialTranslate, false, QPainterPath());
				scene_.addItem(imgItem);
				structuredItems_.push_back(imgItem);
				structuredTypes_.push_back(laserapp::SvgShapeType::Image);
				qDebug() << "SvgView::showStructured: created full-document raster fallback item" << docRect << "pixelRect" << pixelRect << "usedRenderer" << usedRenderer;
			} else {
				qDebug() << "SvgView::showStructured: full-document raster had no non-transparent pixels; skipping fallback";
			}
		}
	}

	// Note: hueInRange and circularDistanceDeg are now static lambdas to avoid capture issues
	static auto hueInRange = [](int h, int start, int end) -> bool {
		start = (start % 360 + 360) % 360;
		end = (end % 360 + 360) % 360;
		h = (h % 360 + 360) % 360;
		if (start <= end) {
			return h >= start && h <= end;
		}
		// Wrapping range (e.g. 330..20)
		return h >= start || h <= end;
	};

	static auto circularDistanceDeg = [](int a, int b) -> int {
		a = (a % 360 + 360) % 360;
		b = (b % 360 + 360) % 360;
		const int d = std::abs(a - b);
		return std::min(d, 360 - d);
	};

	// Use value capture [=] so the lambda can be safely used in async callbacks
	auto applyHueBandFilter = [=](const QPixmap &pm, const laserapp::SvgShape &shape) -> QPixmap {
		if (pm.isNull() || shape.type != laserapp::SvgShapeType::Image || !shape.hueBandEnabled) {
			return pm;
		}
		QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
		const int w = img.width();
		const int h = img.height();
		if (w <= 0 || h <= 0) {
			return pm;
		}
		const int start = std::clamp(shape.hueStartDeg, 0, 359);
		const int end = std::clamp(shape.hueEndDeg, 0, 359);
		const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
		const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;

		for (int y = 0; y < h; ++y) {
			QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = line[x];
				const int a = qAlpha(px);
				if (a == 0) continue;
				QColor c = QColor::fromRgba(px);
				int hh = -1, ss = 0, vv = 0, aa = 0;
				c.getHsv(&hh, &ss, &vv, &aa);
				double wgt = 0.0;
				// Treat very low saturation as "neutral" (no defined hue).
				if (hh < 0 || ss < 16) {
					wgt = neutralW;
				} else if (hueInRange(hh, start, end)) {
					wgt = 1.0;
				} else if (overlap > 0) {
					const int d = std::min(circularDistanceDeg(hh, start), circularDistanceDeg(hh, end));
					if (d <= overlap) {
						wgt = 1.0 - (double(d) / double(overlap));
					}
				}
				const int na = int(std::round(a * std::clamp(wgt, 0.0, 1.0)));
				line[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
			}
		}
		return QPixmap::fromImage(img);
	};

		// Use value capture [=] so the lambda can be safely used in async callbacks
		auto applyRasterOverridesLivePreview = [=](QImage img, const laserapp::SvgShape &shape) -> QImage {
			if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
				return img;
			}
			if (shape.type != laserapp::SvgShapeType::Image) {
				return img;
			}
			// Always apply raster mode if one is set (no longer require rasterOverridesEnabled flag)
			if (shape.rasterModeOverride < 0) {
				return img; // Mode negative means "None" - no processing
			}
			if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {
				img = img.convertToFormat(QImage::Format_ARGB32);
			}

			// Preprocess (brightness/sharpen/tone/levels + autolevel/contrast/despeckle), then optional threshold.
			laserapp::RasterToneSettings tone;
			tone.enabled = shape.rasterToneEnabled;
			tone.black = std::clamp(shape.rasterToneBlack, 0, 255);
			tone.white = std::clamp(shape.rasterToneWhite, 0, 255);
			tone.gamma100 = std::clamp(shape.rasterToneGamma100, 10, 500);
			img = laserapp::applyRasterPreprocess(std::move(img),
											shape.rasterAutoLevelOverride,
											shape.rasterBrightnessOverride,
											shape.rasterContrastOverride,
											shape.rasterSharpenOverride,
											shape.rasterDespeckleOverride,
											tone);
			if (shape.rasterThresholdEnabled) {
				laserapp::RasterThresholdSettings ts;
				ts.enabled = true;
				ts.autoThreshold = shape.rasterThresholdAuto;
				ts.threshold = std::clamp(shape.rasterThresholdValue, 0, 255);
				img = laserapp::applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/shape.rasterInvertOverride, nullptr);
			}

			const laserapp::RasterMode mode = laserapp::RasterMode(shape.rasterModeOverride);
			const bool invertFlag = (mode == laserapp::RasterMode::InvertDither) ? !shape.rasterInvertOverride : shape.rasterInvertOverride;
			// Map into a display grayscale where darker means "more burn".
			auto displayGrayFromPixel = [&](QRgb px, bool invert) -> int {
				const int g = qGray(px);
				const int burn = invert ? g : (255 - g);
				return std::clamp(255 - burn, 0, 255);
			};

			if (mode == laserapp::RasterMode::GrayscalePower) {
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int out = displayGrayFromPixel(px, invertFlag);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::GrayscaleFixedPower) {
				const int thr = shape.rasterThresholdEnabled ? std::clamp(shape.rasterThresholdValue, 0, 255) : 128;
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int lum = displayGrayFromPixel(px, invertFlag);
						const int out = (lum >= thr) ? 255 : 0;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::Bayer4x4Halftone || mode == laserapp::RasterMode::Bayer8x8Halftone || mode == laserapp::RasterMode::DotScreenHalftone) {
				static const int bayer4[4][4] = {
					{0, 8, 2, 10},
					{12, 4, 14, 6},
					{3, 11, 1, 9},
					{15, 7, 13, 5},
				};
				static const int bayer8[8][8] = {
					{0, 48, 12, 60, 3, 51, 15, 63},
					{32, 16, 44, 28, 35, 19, 47, 31},
					{8, 56, 4, 52, 11, 59, 7, 55},
					{40, 24, 36, 20, 43, 27, 39, 23},
					{2, 50, 14, 62, 1, 49, 13, 61},
					{34, 18, 46, 30, 33, 17, 45, 29},
					{10, 58, 6, 54, 9, 57, 5, 53},
					{42, 26, 38, 22, 41, 25, 37, 21},
				};
				const double dotMax = std::sqrt(2.0) * 3.5;
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						double t = 0.0;
						if (mode == laserapp::RasterMode::Bayer8x8Halftone) {
							t = (double(bayer8[y & 7][x & 7]) + 0.5) / 64.0;
						} else if (mode == laserapp::RasterMode::DotScreenHalftone) {
							const double dx = double((x & 7)) - 3.5;
							const double dy = double((y & 7)) - 3.5;
							const double dist = std::sqrt(dx * dx + dy * dy);
							t = std::clamp(dist / dotMax, 0.0, 1.0);
						} else {
							t = (double(bayer4[y & 3][x & 3]) + 0.5) / 16.0;
						}
						const int out = (lum >= t) ? 255 : 0;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::HeightMapRelief) {
				// True bas-relief effect: simulate directional lighting on a height map
				// Grayscale values represent height, we compute surface normals and apply lighting
				const int w = img.width();
				const int h = img.height();
				if (w < 2 || h < 2) return img;
				
				// Build height map from grayscale
				QVector<double> heightMap(w * h);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						const QRgb px = img.pixel(x, y);
						const double g = double(qGray(px)) / 255.0;
						// Treat lighter pixels as higher (raised) in the relief
						heightMap[y * w + x] = shape.rasterInvertOverride ? (1.0 - g) : g;
					}
				}
				
				// Light direction (normalized) - from upper-left at 45 degrees
				const double lightX = -0.707; // light coming from left
				const double lightY = -0.707; // light coming from top
				const double lightZ = 0.5;    // light angle above surface
				const double lightLen = std::sqrt(lightX*lightX + lightY*lightY + lightZ*lightZ);
				const double lx = lightX / lightLen;
				const double ly = lightY / lightLen;
				const double lz = lightZ / lightLen;
				
				// Relief strength (how much the height differences affect lighting)
				const double reliefStrength = 2.0;
				
				// Apply emboss effect using Sobel-like gradient computation
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						
						// Compute gradient using Sobel operators
						double gx = 0.0, gy = 0.0;
						
						// Get neighboring heights with boundary handling
						auto getHeight = [&](int px, int py) -> double {
							px = std::clamp(px, 0, w - 1);
							py = std::clamp(py, 0, h - 1);
							return heightMap[py * w + px];
						};
						
						// Sobel X gradient (horizontal edges)
						gx = -getHeight(x-1, y-1) - 2.0*getHeight(x-1, y) - getHeight(x-1, y+1)
						   + getHeight(x+1, y-1) + 2.0*getHeight(x+1, y) + getHeight(x+1, y+1);
						
						// Sobel Y gradient (vertical edges)  
						gy = -getHeight(x-1, y-1) - 2.0*getHeight(x, y-1) - getHeight(x+1, y-1)
						   + getHeight(x-1, y+1) + 2.0*getHeight(x, y+1) + getHeight(x+1, y+1);
						
						// Scale gradients for relief effect
						gx *= reliefStrength;
						gy *= reliefStrength;
						
						// Compute surface normal (unnormalized is fine for dot product direction)
						// Normal = (-dz/dx, -dz/dy, 1) for a height field
						const double nx = -gx;
						const double ny = -gy;
						const double nz = 1.0;
						const double nLen = std::sqrt(nx*nx + ny*ny + nz*nz);
						
						// Compute lighting (dot product of normal and light direction)
						double lighting = (nx*lx + ny*ly + nz*lz) / nLen;
						
						// Add ambient light and clamp
						const double ambient = 0.3;
						lighting = ambient + (1.0 - ambient) * std::max(0.0, lighting);
						lighting = std::clamp(lighting, 0.0, 1.0);
						
						// Apply lighting to create embossed appearance
						const int out = int(std::lround(lighting * 255.0));
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::AdaptiveThreshold) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(img.pixel(x, y), invertFlag);
					}
				}
				QVector<qint64> integral((w + 1) * (h + 1), 0);
				for (int y = 1; y <= h; ++y) {
					qint64 rowSum = 0;
					for (int x = 1; x <= w; ++x) {
						rowSum += lum[(y - 1) * w + (x - 1)];
						integral[y * (w + 1) + x] = integral[(y - 1) * (w + 1) + x] + rowSum;
					}
				}
				const int radius = 7;
				const double bias = (double(std::clamp(shape.rasterThresholdValue, 0, 255)) - 128.0) / 2.0;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int x0 = std::max(0, x - radius);
						const int y0 = std::max(0, y - radius);
						const int x1 = std::min(w - 1, x + radius);
						const int y1 = std::min(h - 1, y + radius);
						const int ia = (y0) * (w + 1) + (x0);
						const int ib = (y0) * (w + 1) + (x1 + 1);
						const int ic = (y1 + 1) * (w + 1) + (x0);
						const int id = (y1 + 1) * (w + 1) + (x1 + 1);
						const qint64 sum = integral[id] - integral[ib] - integral[ic] + integral[ia];
						const int area = (x1 - x0 + 1) * (y1 - y0 + 1);
						const double mean = (area > 0) ? double(sum) / double(area) : 255.0;
						const double thr = std::clamp(mean + bias, 0.0, 255.0);
						const int out = (double(lum[y * w + x]) >= thr) ? 255 : 0;
						const int a = qAlpha(row[x]);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::EdgeDetect) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(img.pixel(x, y), invertFlag);
					}
				}
				const int thr = std::clamp(shape.rasterThresholdValue, 0, 255);
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, qAlpha(row[x]));
							continue;
						}
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = std::clamp(int(std::hypot(double(gx), double(gy)) / 4.0), 0, 255);
						const int out = (mag >= thr) ? 0 : 255;
						row[x] = qRgba(out, out, out, qAlpha(row[x]));
					}
				}
				return img;
			}

			// Error diffusion dithering (1-bit)
			struct DitherTap { int dx; int dy; double w; };
			auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div) {
				int maxDy = 0;
				for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
				QVector<QVector<double>> err(maxDy + 1, QVector<double>(img.width(), 0.0));
				auto addErr = [&](int dy, int x, double e, double w) {
					if (dy < 0 || dy >= err.size()) return;
					if (x < 0 || x >= err[dy].size()) return;
					err[dy][x] += e * w;
				};
				for (int y = 0; y < img.height(); ++y) {
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = img.pixel(x, y);
						const int a = qAlpha(px);
						if (a <= 0) continue;
						double lum = double(displayGrayFromPixel(px, invertFlag)) + err[0][x];
						lum = std::clamp(lum, 0.0, 255.0);
						const int outGray = (lum >= 128.0) ? 255 : 0;
						img.setPixel(x, y, qRgba(outGray, outGray, outGray, a));
						const double e = lum - double(outGray);
						for (const auto &t : taps) {
							addErr(t.dy, x + t.dx, e, t.w / div);
						}
					}
					if (!err.isEmpty()) {
						err[0].fill(0.0);
						for (int i = 0; i + 1 < err.size(); ++i) {
							err[i].swap(err[i + 1]);
						}
						if (!err.isEmpty()) err.last().fill(0.0);
					}
				}
			};

			if (mode == laserapp::RasterMode::JarvisDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7}, {2, 0, 5},
					{-2, 1, 3}, {-1, 1, 5}, {0, 1, 7}, {1, 1, 5}, {2, 1, 3},
					{-2, 2, 1}, {-1, 2, 3}, {0, 2, 5}, {1, 2, 3}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 48.0);
				return img;
			}
			if (mode == laserapp::RasterMode::FloydSteinbergDither || mode == laserapp::RasterMode::InvertDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7},
					{-1, 1, 3}, {0, 1, 5}, {1, 1, 1},
				};
				runErrorDiffusion(taps, 16.0);
				return img;
			}
			if (mode == laserapp::RasterMode::AtkinsonDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 1}, {2, 0, 1},
					{-1, 1, 1}, {0, 1, 1}, {1, 1, 1},
					{0, 2, 1},
				};
				runErrorDiffusion(taps, 8.0);
				return img;
			}
			if (mode == laserapp::RasterMode::SierraDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 5}, {2, 0, 3},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 5}, {1, 1, 4}, {2, 1, 2},
					{-1, 2, 2}, {0, 2, 3}, {1, 2, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}
			if (mode == laserapp::RasterMode::StuckiDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
					{-2, 2, 1}, {-1, 2, 2}, {0, 2, 4}, {1, 2, 2}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 42.0);
				return img;
			}
			if (mode == laserapp::RasterMode::BurkesDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}

			// Newsprint halftone - circular dot pattern
			if (mode == laserapp::RasterMode::NewsprintHalftone) {
				const int cellSize = 6; // dot cell size
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						// Calculate position within cell
						const int cx = x % cellSize;
						const int cy = y % cellSize;
						const double dx = double(cx) - double(cellSize - 1) / 2.0;
						const double dy = double(cy) - double(cellSize - 1) / 2.0;
						const double dist = std::sqrt(dx * dx + dy * dy);
						const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
						// Dot radius based on intensity
						const double dotRadius = (1.0 - lum) * maxDist;
						const int out = (dist <= dotRadius) ? 0 : 255;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			// Cross-hatch pattern
			if (mode == laserapp::RasterMode::CrossHatch) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(img.pixel(x, y), invertFlag);
					}
				}
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int gray = lum[y * w + x];
						const int a = qAlpha(row[x]);
						// Multiple hatch densities based on darkness
						bool hatch = false;
						// Primary diagonal (darkest areas)
						if (gray < 64 && ((x + y) % 3 == 0)) hatch = true;
						// Secondary diagonal
						if (gray < 128 && ((x - y + 1000) % 4 == 0)) hatch = true;
						// Horizontal lines for mid-tones
						if (gray < 192 && (y % 5 == 0)) hatch = true;
						// Vertical lines for lighter areas
						if (gray < 224 && (x % 6 == 0)) hatch = true;
						row[x] = qRgba(hatch ? 0 : 255, hatch ? 0 : 255, hatch ? 0 : 255, a);
					}
				}
				return img;
			}

			// Posterize - reduce to N discrete levels
			if (mode == laserapp::RasterMode::Posterize) {
				const int levels = std::clamp(shape.rasterPowerLevelsOverride, 2, 16);
				const double step = 255.0 / double(levels - 1);
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int gray = displayGrayFromPixel(px, invertFlag);
						const int level = int(std::round(double(gray) / 255.0 * double(levels - 1)));
						const int out = std::clamp(int(std::round(double(level) * step)), 0, 255);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			// Sketch / Pencil effect - classic Photoshop technique
			if (mode == laserapp::RasterMode::Sketch) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				
				// Step 1: Convert to grayscale
				QVector<int> gray(w * h);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						gray[y * w + x] = qGray(img.pixel(x, y));
					}
				}
				
				// Step 2: Create inverted copy
				QVector<int> inverted(w * h);
				for (int i = 0; i < w * h; ++i) {
					inverted[i] = 255 - gray[i];
				}
				
				// Step 3: Apply strong Gaussian blur to inverted image
				QVector<int> blurred = inverted;
				const int blurRadius = std::max(3, std::min(w, h) / 40);
				for (int pass = 0; pass < 2; ++pass) {
					QVector<int> temp(w * h, 0);
					// Horizontal pass
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							int sum = 0, count = 0;
							for (int dx = -blurRadius; dx <= blurRadius; ++dx) {
								const int nx = std::clamp(x + dx, 0, w - 1);
								sum += blurred[y * w + nx];
								++count;
							}
							temp[y * w + x] = sum / count;
						}
					}
					// Vertical pass
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							int sum = 0, count = 0;
							for (int dy = -blurRadius; dy <= blurRadius; ++dy) {
								const int ny = std::clamp(y + dy, 0, h - 1);
								sum += temp[ny * w + x];
								++count;
							}
							blurred[y * w + x] = sum / count;
						}
					}
				}
				
				// Step 4: Color Dodge blend: result = base * 255 / (255 - blend)
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (a <= 0) continue;
						
						const int g = gray[y * w + x];
						const int b = blurred[y * w + x];
						
						int result;
						if (b >= 255) {
							result = 255;
						} else {
							result = std::clamp((g * 255) / (255 - b + 1), 0, 255);
						}
						
						// Increase contrast for more pencil-like strokes
						result = std::clamp((result - 128) * 2 + 128, 0, 255);
						
						// Invert if needed for proper laser engraving (dark = burn)
						if (invertFlag) {
							result = 255 - result;
						}
						
						row[x] = qRgba(result, result, result, a);
					}
				}
				return img;
			}

			// Line Art - pure black outlines on white (coloring book style)
			if (mode == laserapp::RasterMode::LineArt) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(img.pixel(x, y), invertFlag);
					}
				}
				// Use Canny-like edge detection with hysteresis
				const int lowThreshold = 20;
				const int highThreshold = 50;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, a);
							continue;
						}
						// Sobel edge detection
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
						// Strong edges are black, everything else is white
						const int out = (mag >= highThreshold) ? 0 : 
						               ((mag >= lowThreshold) ? 128 : 255);
						// Final binary decision
						const int final = (out < 192) ? 0 : 255;
						row[x] = qRgba(final, final, final, a);
					}
				}
				return img;
			}

			// Cartoon - bold outlines with flat posterized fills
			if (mode == laserapp::RasterMode::Cartoon) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(img.pixel(x, y), invertFlag);
					}
				}
				// Posterize to 4 levels for flat cartoon fills
				const int levels = 4;
				const double step = 255.0 / double(levels - 1);
				QVector<int> poster(w * h, 255);
				for (int i = 0; i < w * h; ++i) {
					const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
					poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
				}
				// Edge detection for bold outlines
				const int edgeThreshold = 30;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(poster[y * w + x], poster[y * w + x], poster[y * w + x], a);
							continue;
						}
						// Sobel for edge detection
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
						// Bold black outline where edges are strong
						const int out = (mag >= edgeThreshold) ? 0 : poster[y * w + x];
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			return img;
		};

	// Layer/stacking order: higher zValue draws on top.
	// We map layerIndex such that layer 0 (top row in UI) is on top.
	// Within each layer, later shapes (in layer-local order) draw on top.
	//
	// Note: we must NOT sort shapes here because indices are stable IDs.
	// zValue gives us correct stacking while preserving shapeIndex mapping.
	constexpr double kMinZStride = 1024.0;
	const int zLayerCount = doc.layers.size();
	const double zStride = std::max(kMinZStride, double(doc.shapes.size()) + 1.0);
	QVector<int> zLayerCounters(zLayerCount, 0);

	for (int i = 0; i < structuredDocCache_.shapes.size(); ++i) {
		const auto &shape = structuredDocCache_.shapes[i];
		structuredTypes_.push_back(shape.type);
		QPainterPath path;
		switch (shape.type) {
			case laserapp::SvgShapeType::Rect:
				path.addRect(shape.rect);
				break;
			case laserapp::SvgShapeType::Circle: {
				const qreal r = shape.rect.width();
				path.addEllipse(shape.p1, r, r);
				break;
			}
			case laserapp::SvgShapeType::Ellipse:
				path.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
				break;
			case laserapp::SvgShapeType::Line:
				path.moveTo(shape.p1);
				path.lineTo(shape.p2);
				break;
			case laserapp::SvgShapeType::Polyline:
			case laserapp::SvgShapeType::Polygon: {
				if (!shape.points.isEmpty()) {
					path.moveTo(shape.points[0]);
					for (int p = 1; p < shape.points.size(); ++p) {
						path.lineTo(shape.points[p]);
					}
					if (shape.type == laserapp::SvgShapeType::Polygon) {
						path.closeSubpath();
					}
				}
				break;
			}
			case laserapp::SvgShapeType::Path:
				path = shape.path;
				break;
			case laserapp::SvgShapeType::Text:
			case laserapp::SvgShapeType::Image:
				break;
		}

		laserapp::IndexedItemBase *item = nullptr;
		if (shape.type == laserapp::SvgShapeType::Image) {
			// Create item with an empty pixmap first to avoid blocking the UI while loading.
			QPixmap pmEmpty;
			// If this image corresponds to an SVG element that the renderer knows about,
			// prefer to position it using the renderer's bounds (better match to full-SVG preview).
			QPointF initialTranslate = shape.translate;
			QRectF rectForItem = shape.rect;
			const bool hasTranslate = !(qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y()));
			const bool hasLocalOffset = !(qFuzzyIsNull(shape.rect.x()) && qFuzzyIsNull(shape.rect.y()));
			const bool allowRendererBounds = !hasTranslate && !hasLocalOffset;
			if (allowRendererBounds && !shape.id.isEmpty() && renderer_ && renderer_->isValid()) {
				QRectF b = renderer_->boundsOnElement(shape.id);
				if (b.isValid()) {
					// Try to rasterize the element and compute a tight non-transparent
					// bounding box to better match full-SVG rendering (avoids
					// placement differences due to strokes, masks, or filters).
					const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
					int wPx = qCeil(std::max(1.0, b.width()) * pxPerMm);
					int hPx = qCeil(std::max(1.0, b.height()) * pxPerMm);
					QSize targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					// Prefer rendering using the original loaded SVG bytes so that
					// element-level rendering sees original <defs> (masks/filters).
					QSvgRenderer *elementR = nullptr;
					QSvgRenderer localFromRaw(callerSvgBytes);
					if (!callerSvgBytes.isEmpty() && localFromRaw.isValid()) {
						elementR = &localFromRaw;
					}
					if (!elementR && renderer_ && renderer_->isValid()) elementR = renderer_.get();
					if (targetPx.isEmpty() && elementR) targetPx = elementR->defaultSize();
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage bootImg(targetPx, QImage::Format_ARGB32);
					bootImg.fill(Qt::transparent);
					if (elementR) {
						QPainter p(&bootImg);
						p.setRenderHint(QPainter::Antialiasing, true);
						p.setRenderHint(QPainter::SmoothPixmapTransform, true);
						p.translate(-b.left(), -b.top());
						double sx = double(targetPx.width()) / b.width();
						double sy = double(targetPx.height()) / b.height();
						p.scale(sx, sy);
						elementR->render(&p, shape.id);
					}
					// compute non-transparent bbox in pixel coords
					int minx = targetPx.width(), miny = targetPx.height(), maxx = -1, maxy = -1;
					for (int yy = 0; yy < bootImg.height(); ++yy) {
						const QRgb *row = reinterpret_cast<const QRgb*>(bootImg.constScanLine(yy));
						for (int xx = 0; xx < bootImg.width(); ++xx) {
							if (qAlpha(row[xx]) != 0) {
								minx = std::min(minx, xx);
								miny = std::min(miny, yy);
								maxx = std::max(maxx, xx);
								maxy = std::max(maxy, yy);
							}
						}
					}
					if (maxx >= 0 && maxy >= 0) {
						double sx = double(targetPx.width()) / b.width();
						double sy = double(targetPx.height()) / b.height();
						QRectF docRect(
							b.left() + double(minx) / sx,
							b.top() + double(miny) / sy,
							double(maxx - minx + 1) / sx,
							double(maxy - miny + 1) / sy);
						qDebug() << "Computed tight renderer bbox for element" << shape.id << docRect;
						initialTranslate = QPointF(docRect.left(), docRect.top());
						rectForItem = QRectF(0.0, 0.0, docRect.width(), docRect.height());
					} else {
						qDebug() << "Using renderer bounds for initial image placement:" << b;
						initialTranslate = QPointF(b.left(), b.top());
						rectForItem = QRectF(0.0, 0.0, b.width(), b.height());
					}
				}
			}
			auto *img = new laserapp::ImageItem(i, pmEmpty, rectForItem, initialTranslate, shape.hasClipPath, shape.clipPath);
			// If a non-identity transform was preserved on the shape (rotation/scale), apply it to the
			// QGraphicsItem so the visual placement matches the original SVG transform semantics.
			// Strip any translation component before applying the transform to avoid double-applying
			// position (translation is handled via `shape.translate` / setPos).
			if (!shape.transform.isIdentity()) {
				QTransform affine = shape.transform;
				affine.setMatrix(affine.m11(), affine.m12(), affine.m13(),
							affine.m21(), affine.m22(), affine.m23(),
							0.0, 0.0, affine.m33());
				img->setTransform(affine);
				qDebug() << "Applied transform (translation removed) to ImageItem index" << i << affine;
			}
			// Start background load of the real image (QImage) to avoid creating QPixmap on worker thread.
			// Implement a worker-friendly image loader that returns QImage (no QPixmap creation on worker thread).
			auto loaderImage = [this](const QString &hrefRaw, const QSizeF &sizeHint, const QString &elementId) -> QImage {
				QString href = hrefRaw.trimmed();
				if (href.isEmpty()) return QImage();

				// If this image corresponds to an element in the currently-loaded SVG, rasterize
				// the element via the shared renderer so masks/clip-paths/filters are honored.
				if (!elementId.isEmpty() && renderer_ && renderer_->isValid()) {
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						const int wPx = qCeil(sizeHint.width() * pxPerMm);
						const int hPx = qCeil(sizeHint.height() * pxPerMm);
						targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					}
					if (targetPx.isEmpty()) targetPx = renderer_->defaultSize();
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage img(targetPx, QImage::Format_ARGB32);
					img.fill(Qt::transparent);
					QPainter p(&img);
					p.setRenderHint(QPainter::Antialiasing, true);
					p.setRenderHint(QPainter::SmoothPixmapTransform, true);
					QRectF bounds = renderer_->boundsOnElement(elementId);
					if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
						p.translate(-bounds.left(), -bounds.top());
						double sx = double(targetPx.width()) / bounds.width();
						double sy = double(targetPx.height()) / bounds.height();
						p.scale(sx, sy);
					}
					// Render element in-place (fallback):
					renderer_->render(&p, elementId);
					// NOTE: consider using full-document render-and-crop if masks/clipPaths are expected here.
					return img;
				}

				// data: URI
				if (href.startsWith("data:", Qt::CaseInsensitive)) {
					const int comma = href.indexOf(',');
					if (comma > 0) {
						const QString meta = href.left(comma);
						QString payload = href.mid(comma + 1);
						payload = QUrl::fromPercentEncoding(payload.toUtf8());
						payload.remove(QRegularExpression("\\s+"));
						QByteArray bytes;
						if (meta.contains("base64", Qt::CaseInsensitive)) bytes = QByteArray::fromBase64(payload.toUtf8());
						else bytes = payload.toUtf8();
						QBuffer buf(&bytes);
						buf.open(QIODevice::ReadOnly);
						QImageReader r;
						r.setDevice(&buf);
						r.setAutoTransform(true);
						QImage img = r.read();
						if (!img.isNull()) return img.convertToFormat(QImage::Format_ARGB32);
						return QImage();
					}
					return QImage();
				}

				QUrl url(href);
				QString localPath;
				const QString scheme = url.scheme().toLower();
				if (scheme == "http" || scheme == "https") {
					const QString cached = svg_image_utils::downloadRemoteToCache(url);
					if (!cached.isEmpty()) localPath = cached;
					else return QImage();
				} else if (url.isValid() && url.isLocalFile()) {
					localPath = url.toLocalFile();
				} else {
					localPath = href;
				}

				if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
					localPath = QDir(resourceBaseDir_).filePath(localPath);
				}

				if (localPath.isEmpty() || !QFileInfo::exists(localPath)) return QImage();

				// If SVG, rasterize
				if (QFileInfo(localPath).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
					QFile f(localPath);
					if (!f.open(QIODevice::ReadOnly)) return QImage();
					const QByteArray bytes = f.readAll();
					QSvgRenderer r(bytes);
					if (!r.isValid()) return QImage();
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						const int wPx = qCeil(sizeHint.width() * pxPerMm);
						const int hPx = qCeil(sizeHint.height() * pxPerMm);
						targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					}
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage img(targetPx, QImage::Format_ARGB32);
					img.fill(Qt::transparent);
					QPainter p(&img);
					p.setRenderHint(QPainter::Antialiasing, true);
					p.setRenderHint(QPainter::SmoothPixmapTransform, true);
					r.render(&p, QRectF(QPointF(0, 0), QSizeF(targetPx)));
					return img;
				}

				// Regular raster image
				QImageReader reader(localPath);
				reader.setAutoTransform(true);
				QImage img = reader.read();
				if (!img.isNull()) return img.convertToFormat(QImage::Format_ARGB32);
				return QImage();
			};
			img->onHrefEdited = [this](int shapeIndex, const QString &newHref) {
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (shapeIndex < 0 || shapeIndex >= structuredDocCache_.shapes.size()) return;
				laserapp::SvgShape s = structuredDocCache_.shapes[shapeIndex];
				if (s.type != laserapp::SvgShapeType::Image) return;
				s.href = newHref;
				// Keep cache consistent until main window rebuilds structured view.
				structuredDocCache_.shapes[shapeIndex] = s;
				auto cb = onShapeEdited;
				QTimer::singleShot(0, [cb, shapeIndex, s]() {
					if (cb) cb(shapeIndex, s, QStringLiteral("Image href updated"));
				});
			};



			const QString hrefCopy = shape.href;
			const QSizeF sizeHint = shape.rect.size();
			const QString hrefPath = QUrl::fromPercentEncoding(hrefCopy.toUtf8());
			const QString hrefExt = QFileInfo(hrefPath).suffix().trimmed().toLower();
			const bool isRaster = (hrefExt == "png" || hrefExt == "jpg" || hrefExt == "jpeg" || hrefExt == "bmp");
			
			// Always allow raster preview for now - the safe-mode was causing blank canvas issues.
			// TODO: Reintroduce safe-mode only for very large external images if needed.
			bool allowRasterPreview = true;
			qDebug() << "Image shape" << i << "href:" << hrefCopy << "isRaster:" << isRaster << "allowPreview:" << allowRasterPreview;
			if (isRaster && !allowRasterPreview) {
				const int kPlaceholder = 256;
				QPixmap pm(kPlaceholder, kPlaceholder);
				pm.fill(QColor(20, 22, 28, 255));
				QPainter p(&pm);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setPen(QColor(0, 200, 220, 180));
				p.drawRect(QRectF(8, 8, kPlaceholder - 16, kPlaceholder - 16));
				p.setPen(QColor(220, 220, 220, 200));
				p.drawText(QRectF(16, 16, kPlaceholder - 32, kPlaceholder - 32), Qt::AlignCenter | Qt::TextWordWrap,
					"Image preview disabled\n(safe mode)\nSet LASERAPP_ENABLE_RASTER_PREVIEW=1 to enable");
				img->setPreviewAndFullImage(pm, QImage());
				item = img;
				continue;
			}
			if (isRaster && allowRasterPreview) {
				// Safe path: load cached preview synchronously (allowed for cached files)
				QImage syncImg;
				QUrl hrefUrl(hrefCopy);
				QString localPath;
				if (hrefUrl.isValid() && hrefUrl.isLocalFile()) {
					localPath = hrefUrl.toLocalFile();
				} else {
					localPath = hrefCopy;
				}
				if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
					localPath = QDir(resourceBaseDir_).filePath(localPath);
				}
				if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
					QImageReader reader(localPath);
					reader.setAutoTransform(true);
					const int kMaxPreviewDim = 2048;
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						int wPx = qCeil(sizeHint.width() * pxPerMm);
						int hPx = qCeil(sizeHint.height() * pxPerMm);
						const int maxDim = std::max(wPx, hPx);
						if (maxDim > kMaxPreviewDim) {
							const double s = double(kMaxPreviewDim) / double(maxDim);
							wPx = std::max(1, int(std::lround(wPx * s)));
							hPx = std::max(1, int(std::lround(hPx * s)));
						}
						targetPx = QSize(qBound(1, wPx, kMaxPreviewDim), qBound(1, hPx, kMaxPreviewDim));
					} else {
						const QSize imgSize = reader.size();
						if (imgSize.isValid()) {
							const int maxDim = std::max(imgSize.width(), imgSize.height());
							if (maxDim > kMaxPreviewDim) {
								const double s = double(kMaxPreviewDim) / double(maxDim);
								targetPx = QSize(std::max(1, int(std::lround(imgSize.width() * s))),
											std::max(1, int(std::lround(imgSize.height() * s))));
							}
						}
					}
					if (targetPx.isValid()) reader.setScaledSize(targetPx);
					syncImg = reader.read();
					qDebug() << "Sync loaded cached preview:" << localPath << "size:" << syncImg.size() << "null?" << syncImg.isNull();
				}
				if (!syncImg.isNull()) {
					QImage preview = syncImg.convertToFormat(QImage::Format_ARGB32);
					// Apply raster overrides (dithering, threshold, etc.) if a mode is set
					preview = applyRasterOverridesLivePreview(std::move(preview), shape);
					QPixmap pm = QPixmap::fromImage(preview.convertToFormat(QImage::Format_ARGB32_Premultiplied));
					// Apply hue-band filtering to the preview if enabled for this shape
					pm = applyHueBandFilter(pm, shape);
					qDebug() << "Setting preview pixmap for shape" << i << "size:" << pm.size();
					// Skip auto-clear for file:// URLs since they're imported photos
					img->setPreviewAndFullImage(pm, syncImg, true /* skipAutoClear */);
					item = img;
					// Don't continue - fall through to add item to scene
				}
			}
			// If we didn't load a sync image, try async loading
			if (item == nullptr) {
			QFuture<QImage> futureImg = QtConcurrent::run(loaderImage, hrefCopy, sizeHint, shape.id);
			QFutureWatcher<QImage> *fwImg = new QFutureWatcher<QImage>(this);
			QPointer<QFutureWatcher<QImage>> fwPtr(fwImg);
			QPointer<laserapp::ImageItem> imgPtr(img);  // Wrap raw pointer for safety
			const uint64_t callbackGeneration = structuredGeneration_;  // Capture current generation
			connect(fwImg, &QFutureWatcher<QImage>::finished, this, [this, fwPtr, imgPtr, shape, i, callerSvgBytes, applyRasterOverridesLivePreview, applyHueBandFilter, callbackGeneration]() mutable {
				if (!fwPtr || !imgPtr) return;  // Check if watcher or image still exists
				// Check if the document has been reloaded since this callback was scheduled
				if (callbackGeneration != structuredGeneration_) {
					qDebug() << "Async image callback skipped: generation mismatch (expected" << callbackGeneration << "got" << structuredGeneration_ << ")";
					return;
				}
				// Safety check: ensure the image item is still in the structured items list and valid
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (i < 0 || i >= structuredItems_.size() || structuredItems_[i] != imgPtr.data()) return;
				// Additional safety: check the index is valid in the cache
				if (i >= structuredDocCache_.shapes.size()) return;
				const QImage imgRes = fwPtr->future().result();
			// Determine if this is a file:// URL import (should skip auto-clear)
			const bool isFileUrl = shape.href.startsWith("file://", Qt::CaseInsensitive) ||
								   shape.href.startsWith("file:///", Qt::CaseInsensitive);
			QImage work = imgRes.convertToFormat(QImage::Format_ARGB32);
			// Diagnostic: save pre-processed work image to help trace alpha changes
			{
				QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("work_before_%1.png").arg(i)); QImage dbg = work.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } bool wrote = dbg.save(out, "PNG"); qDebug() << "Diag saved:" << out << "transparent:" << trans << "of" << tot << "wrote:" << wrote;
			}
			int w = work.width();
			int h = work.height();
			QImage imgResProcessed = work;
			// If the parsed shape included a clip-path, apply it to the raster so
			// that document-level clipping/masks are respected (matches browser behavior).
			if (shape.hasClipPath && w > 0 && h > 0) {
				imgResProcessed = laserapp::applyClipPathMask(work, shape.clipPath, shape.rect);
				// Recompute dimensions in case mask changed the bitmap.
				w = imgResProcessed.width(); h = imgResProcessed.height();
			}
			if (w > 0 && h > 0) {
				const int band = std::max(4, std::min(16, std::min(w,h)/32));
				QHash<uint32_t,int> counts;
				auto addPixel = [&](int x, int y){ QRgb px = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x]; uint32_t key = (qRed(px)<<16) | (qGreen(px)<<8) | (qBlue(px)); counts[key]++; };
				for (int y=0;y<h;++y) {
					if (y < band || y >= h-band) {
						for (int x = 0; x < w; ++x) addPixel(x,y);
					} else {
						for (int x = 0; x < band; ++x) addPixel(x,y);
						for (int x = w-band; x < w; ++x) addPixel(x,y);
					}
				}
				uint32_t bestKey = 0; int bestCount = 0; int total = 0;
				for (auto it = counts.begin(); it != counts.end(); ++it) { total += it.value(); if (it.value() > bestCount) { bestCount = it.value(); bestKey = it.key(); } }
				bool clearedAny = false;
				if (total > 0 && double(bestCount) / double(total) >= 0.30) {
					QColor dominant((bestKey>>16)&0xff, (bestKey>>8)&0xff, bestKey&0xff);
					const int tol = 48;
					QVector<int> stackX; stackX.reserve(w*h/10);
					QVector<int> stackY; stackY.reserve(w*h/10);
					QByteArray visited(w*h, 0);
					for (int x=0;x<w;++x) {
						QRgb pxTop = reinterpret_cast<const QRgb*>(work.constScanLine(0))[x];
						int drTop = std::abs(int(qRed(pxTop)) - dominant.red());
						int dgTop = std::abs(int(qGreen(pxTop)) - dominant.green());
						int dbTop = std::abs(int(qBlue(pxTop)) - dominant.blue());
						if (drTop <= tol && dgTop <= tol && dbTop <= tol) { stackX.push_back(x); stackY.push_back(0); }
						QRgb pxBot = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[x];
						int drBot = std::abs(int(qRed(pxBot)) - dominant.red());
						int dgBot = std::abs(int(qGreen(pxBot)) - dominant.green());
						int dbBot = std::abs(int(qBlue(pxBot)) - dominant.blue());
						if (drBot <= tol && dgBot <= tol && dbBot <= tol) { stackX.push_back(x); stackY.push_back(h-1); }
					}
					for (int y=0; y<h; ++y) {
						QRgb pxL = reinterpret_cast<const QRgb*>(work.constScanLine(y))[0];
						int drL = std::abs(int(qRed(pxL)) - dominant.red());
						int dgL = std::abs(int(qGreen(pxL)) - dominant.green());
						int dbL = std::abs(int(qBlue(pxL)) - dominant.blue());
						if (drL <= tol && dgL <= tol && dbL <= tol) { stackX.push_back(0); stackY.push_back(y); }
						QRgb pxR = reinterpret_cast<const QRgb*>(work.constScanLine(y))[w-1];
						int drR = std::abs(int(qRed(pxR)) - dominant.red());
						int dgR = std::abs(int(qGreen(pxR)) - dominant.green());
						int dbR = std::abs(int(qBlue(pxR)) - dominant.blue());
						if (drR <= tol && dgR <= tol && dbR <= tol) { stackX.push_back(w-1); stackY.push_back(y); }
					}
					int cleared = 0;
					while (!stackX.isEmpty()) {
						int x = stackX.back(); stackX.pop_back();
						int y = stackY.back(); stackY.pop_back();
						int idx = y*w + x;
						if (visited[idx]) continue;
						visited[idx] = 1;
						QRgb &rw = reinterpret_cast<QRgb*>(work.scanLine(y))[x];
						cleared++;
						rw = qRgba(qRed(rw), qGreen(rw), qBlue(rw), 0);
						if (x+1 < w) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x+1];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x+1); stackY.push_back(y); }
						}
						if (x-1 >= 0) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x-1];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x-1); stackY.push_back(y); }
						}
						if (y+1 < h) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y+1))[x];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x); stackY.push_back(y+1); }
						}
						if (y-1 >= 0) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y-1))[x];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x); stackY.push_back(y-1); }
						}
					}
					if (cleared > 0) { clearedAny = true; qDebug() << "Auto-cleared background color" << dominant << "count" << bestCount << "of" << total << "cleared" << cleared; }
				}
				if (!clearedAny) {
					// Try large dark components like before
					QByteArray visited2(w*h, 0);
					int bestCompSize = 0;
					QRect bestRect;
					auto isDarkPixel = [&](int px)->bool{
						int b = (qRed(px) + qGreen(px) + qBlue(px)) / 3;
						return b < 96;
					};
					QVector<int> sx; sx.reserve(1024);
					QVector<int> sy; sy.reserve(1024);
					for (int yy = 0; yy < h; ++yy) {
						const QRgb *row = reinterpret_cast<const QRgb*>(work.constScanLine(yy));
						for (int xx = 0; xx < w; ++xx) {
							int idx = yy*w + xx;
							if (visited2[idx]) continue;
							if (!isDarkPixel(row[xx])) continue;
							sx.clear(); sy.clear(); sx.push_back(xx); sy.push_back(yy);
							int compCount = 0;
							int minx = xx, miny = yy, maxx = xx, maxy = yy;
							while (!sx.isEmpty()) {
								int cx = sx.back(); sx.pop_back();
								int cy = sy.back(); sy.pop_back();
								int cidx = cy*w + cx;
								if (visited2[cidx]) continue;
								visited2[cidx] = 1;
								++compCount;
								minx = std::min(minx, cx); miny = std::min(miny, cy); maxx = std::max(maxx, cx); maxy = std::max(maxy, cy);
								if (cx+1 < w) {
									int nidx = cy*w + (cx+1);
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy))[cx+1];
										if (isDarkPixel(np)) { sx.push_back(cx+1); sy.push_back(cy); }
									}
								}
								if (cx-1 >= 0) {
									int nidx = cy*w + (cx-1);
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy))[cx-1];
										if (isDarkPixel(np)) { sx.push_back(cx-1); sy.push_back(cy); }
									}
								}
								if (cy+1 < h) {
									int nidx = (cy+1)*w + cx;
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy+1))[cx];
										if (isDarkPixel(np)) { sx.push_back(cx); sy.push_back(cy+1); }
									}
								}
								if (cy-1 >= 0) {
									int nidx = (cy-1)*w + cx;
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy-1))[cx];
										if (isDarkPixel(np)) { sx.push_back(cx); sy.push_back(cy-1); }
									}
								}
							}
							if (compCount > bestCompSize) {
								bestCompSize = compCount;
								bestRect = QRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
							}
						}
					}
					const int imgArea = w * h;
					if (bestCompSize > 0 && double(bestCompSize) / double(imgArea) >= 0.01) {
						double rectArea = double(bestRect.width()) * double(bestRect.height());
						double fillRatio = double(bestCompSize) / std::max(1.0, rectArea);
						if (fillRatio >= 0.60) {
							int cleared2 = 0;
							for (int ry = bestRect.top(); ry <= bestRect.bottom(); ++ry) {
								QRgb *row = reinterpret_cast<QRgb*>(work.scanLine(ry));
								for (int rx = bestRect.left(); rx <= bestRect.right(); ++rx) {
									int idx = ry*w + rx;
									if (visited2[idx]) {
										row[rx] = qRgba(qRed(row[rx]), qGreen(row[rx]), qBlue(row[rx]), 0);
										++cleared2;
									}
								}
							}
							if (cleared2 > 0) qDebug() << "Auto-cleared large dark component" << bestRect << "pixels" << cleared2 << "fillRatio" << fillRatio;
						}
					}
				}
			}
				if (imgPtr && !imgResProcessed.isNull()) {
					// Create a smaller preview pixmap immediately so the UI can display
					// something quickly without blocking on a large GPU upload.
					const int maxPreviewDim = 1024;
					QImage previewImg = imgResProcessed;
					if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) {
						previewImg = imgResProcessed.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					// Try to remove opaque uniform background by flood-filling corners (if they agree).
					auto removeBg = [&](QImage &img)->bool {
					if (img.isNull()) return false;
					QImage work = img.convertToFormat(QImage::Format_ARGB32);
					int w = work.width(); int h = work.height(); if (w<=0||h<=0) return false;
					int samp = std::max(1, std::min(16, w/64));
					auto sampleAvg = [&](int sx,int sy,int sw,int sh){ long long r=0,g=0,b=0,c=0; for (int yy=sy; yy<sy+sh && yy<h; ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(work.constScanLine(yy)); for (int xx=sx; xx<sx+sw && xx<w; ++xx){ QRgb px=row[xx]; r+=qRed(px); g+=qGreen(px); b+=qBlue(px); ++c; } } if (c==0) return QColor(0,0,0); return QColor(int(r/c),int(g/c),int(b/c)); };
					QColor tl = sampleAvg(0,0,samp,samp), tr = sampleAvg(std::max(0,w-samp),0,samp,samp), bl = sampleAvg(0,std::max(0,h-samp),samp,samp), br = sampleAvg(std::max(0,w-samp),std::max(0,h-samp),samp,samp);
					auto similar=[&](const QColor &a,const QColor &b){ return (qAbs(a.red()-b.red())+qAbs(a.green()-b.green())+qAbs(a.blue()-b.blue()))<48; };
					QColor bg = tl; int agree=1; if (similar(tr,bg)) ++agree; if (similar(bl,bg)) ++agree; if (similar(br,bg)) ++agree; if (agree<2) return false;
					// Only attempt flood-fill removal for light backgrounds. Avoid clearing
					// when the corner color is dark: that risks removing legitimate dark content.
					int bgBrightness = (bg.red() + bg.green() + bg.blue()) / 3;
					if (bgBrightness < 200) return false;
					const int tol=48; QVector<int> sxv; sxv.reserve(w*h/8); QVector<int> syv; syv.reserve(w*h/8); auto pushIf=[&](int xx,int yy){ if (xx<0||xx>=w||yy<0||yy>=h) return; QRgb px=reinterpret_cast<const QRgb*>(work.constScanLine(yy))[xx]; int dr=std::abs(int(qRed(px))-bg.red()); int dg=std::abs(int(qGreen(px))-bg.green()); int db=std::abs(int(qBlue(px))-bg.blue()); if (dr<=tol && dg<=tol && db<=tol) { sxv.push_back(xx); syv.push_back(yy); } };
					pushIf(0,0); pushIf(w-1,0); pushIf(0,h-1); pushIf(w-1,h-1);
						QByteArray vis(w*h,0);
						int cleared=0;
						while(!sxv.isEmpty()){
							int x=sxv.back(); sxv.pop_back();
							int y=syv.back(); syv.pop_back();
							int idx=y*w+x; if (vis[idx]) continue; vis[idx]=1;
							QRgb &rw=reinterpret_cast<QRgb*>(work.scanLine(y))[x];
							int dr=std::abs(int(qRed(rw))-bg.red());
							int dg=std::abs(int(qGreen(rw))-bg.green());
							int db=std::abs(int(qBlue(rw))-bg.blue());
							if (dr<=tol && dg<=tol && db<=tol) {
								rw = qRgba(qRed(rw), qGreen(rw), qBlue(rw), 0);
								++cleared;
								if (x+1<w) pushIf(x+1,y);
								if (x-1>=0) pushIf(x-1,y);
								if (y+1<h) pushIf(x,y+1);
								if (y-1>=0) pushIf(x,y-1);
							}
						}
						if (cleared>0) {
							double frac=double(cleared)/(double(w)*double(h));
							qDebug() << "Flood cleared" << cleared << "pixels (frac" << frac << ")";
							// Safety: if we cleared almost everything, revert. This prevents blank canvases.
							if (frac >= 0.98) {
								qDebug() << "Flood clear removed nearly all pixels; reverting";
								return false;
							}
							img = work;
							return true;
						}
					return false;
				};
				// Diagnostic: save preview before background removal
				{
					QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("preview_before_removebg_%1.png").arg(i)); QImage dbg = previewImg.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } bool wrote = dbg.save(out, "PNG"); qDebug() << "Diag saved:" << out << "transparent:" << trans << "of" << tot << "wrote:" << wrote;
				}
				bool bgRemoved = removeBg(previewImg);
				// Diagnostic: save preview after background removal
				{
					QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("preview_after_removebg_%1.png").arg(i)); QImage dbg = previewImg.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } bool wrote = dbg.save(out, "PNG"); qDebug() << "Diag saved:" << out << "transparent:" << trans << "of" << tot << "wrote:" << wrote;
				}
				if (bgRemoved) qDebug() << "Preview background removed by flood-fill";
				QPixmap pmPreview = QPixmap::fromImage(previewImg.convertToFormat(QImage::Format_ARGB32_Premultiplied));
				// Apply hue-band filtering to preview if enabled for this shape
				pmPreview = applyHueBandFilter(pmPreview, shape);
					// Store the preview pixmap and retain the full-resolution QImage
					// inside the item for on-demand conversion to QPixmap.
					// If a renderer is available and this shape had an element id, log renderer bounds to help
				// understand placement differences versus structured translate.
				if (!shape.id.isEmpty() && renderer_ && renderer_->isValid()) {
					QRectF b = renderer_->boundsOnElement(shape.id);
					qDebug() << "Renderer bounds for element id" << shape.id << b;
				}
				// Diagnostic: save processed preview to temp and log transparency stats.
				{
					QString diagDir = QDir::tempPath();
					QDir d(diagDir);
					if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics");
					d.cd("AxisGlamDiagnostics");
						QString outFile = d.filePath(QStringLiteral("preview_img_%1.png").arg(i));
						QImage diagImg = previewImg.convertToFormat(QImage::Format_ARGB32);
						int trans = 0; int tot = 0;
						for (int yy=0; yy<diagImg.height(); ++yy) { const QRgb *row = reinterpret_cast<const QRgb*>(diagImg.constScanLine(yy)); for (int xx=0; xx<diagImg.width(); ++xx) { ++tot; if (qAlpha(row[xx]) == 0) ++trans; } }
						bool wrote = diagImg.save(outFile, "PNG");
						qDebug() << "Diagnostic preview saved:" << outFile << "size:" << diagImg.size() << "transparent pixels:" << trans << "of" << tot << "wrote:" << wrote;
						// If the preview image is fully opaque, try fallbacks to reproduce
						// masks/filters that may make the element transparent when rendered
						// in-document. First prefer element-level rasterization when an
						// element id exists; otherwise fall back to a full-document
						// render-and-crop which can reproduce ancestor-applied effects.
						if (trans == 0) {
							// Determine element bounds (prefer renderer-calculated bounds when an id exists)
							QRectF bounds = shape.rect;
							QSize targetPx;
							if (!shape.id.isEmpty() && renderer_ && renderer_->isValid()) {
								bounds = renderer_->boundsOnElement(shape.id);
							}
							// Compute a reasonable raster target size when bounds are available
							if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
								const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
								int wPx = qCeil(std::max(1.0, bounds.width()) * pxPerMm);
								int hPx = qCeil(std::max(1.0, bounds.height()) * pxPerMm);
								targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
							}
							if (targetPx.isEmpty() && renderer_ && renderer_->isValid()) targetPx = renderer_->defaultSize();
							if (targetPx.isEmpty()) targetPx = QSize(512,512);

							// First try rasterizing an isolated element SVG that includes <defs>
							// from the original loaded bytes. This preserves masks/filters
							// that are referenced from defs but applied at ancestor/group level.
							QImage elImg;
								if (!callerSvgBytes.isEmpty()) {
									QByteArray iso = svg_image_utils::buildIsolatedElementSvgBytes(callerSvgBytes, shape.id, bounds);
									qDebug() << "Isolated SVG bytes length for id" << shape.id << "->" << iso.size();
									if (!iso.isEmpty()) {
										// Save isolated SVG bytes for inspection
										QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
										dtmp.cdUp(); // ensure base
										dtmp.mkpath("AxisGlamDiagnostics");
										const QString isoPath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/iso_%1.svg").arg(shape.id));
										QFile fout(isoPath);
										if (fout.open(QIODevice::WriteOnly)) {
											fout.write(iso);
											fout.close();
											qDebug() << "Wrote isolated SVG to" << isoPath;
										} else {
											qDebug() << "Failed to write isolated SVG" << isoPath;
										}
									} else {
										// Write a diagnostic note indicating isolated builder returned empty.
										QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
										dtmp.cdUp(); dtmp.mkpath("AxisGlamDiagnostics");
										const QString notePath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/iso_failed_%1.txt").arg(shape.id));
										QFile fout2(notePath);
										if (fout2.open(QIODevice::WriteOnly)) {
											QTextStream ts(&fout2);
											ts << "isolated SVG builder returned empty for element id: " << shape.id << "\n";
											if (renderer_ && renderer_->isValid()) {
												QRectF rb = renderer_->boundsOnElement(shape.id);
												ts << "renderer bounds: " << rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "\n";
											}
											ts << "callerSvgBytes length: " << callerSvgBytes.size() << "\n";
											fout2.close();
											qDebug() << "Wrote isolated-failed note to" << notePath;
										}
									}
								if (!iso.isEmpty()) {
									// Try in-process Cairo/librsvg rasterization first (more accurate for masks/filters).
									QImage cairoImg;
									bool cairoOk = laserapp::renderSvgBytesWithCairo(iso, cairoImg, targetPx);
									qDebug() << "Isolated element cairo rasterized?" << cairoOk << "imgNull" << cairoImg.isNull() << "targetPx" << targetPx;
									if (cairoOk && !cairoImg.isNull()) {
										elImg = cairoImg.convertToFormat(QImage::Format_ARGB32);
										qDebug() << "Isolated element cairo produced image size" << elImg.size();
									} else {
										QString pngUrl = svg_image_utils::rasterizeSvgBytesToCachedPngUrl(iso, targetPx);
										qDebug() << "Cairo failed; fallback cached pngUrl:" << pngUrl;
										if (!pngUrl.isEmpty()) {
											// pngUrl is file:// or local path; try to load it.
											QUrl u(pngUrl);
											QString path = (u.isLocalFile() ? u.toLocalFile() : pngUrl);
											QImage tmp; tmp.load(path);
											if (!tmp.isNull()) {
												elImg = tmp.convertToFormat(QImage::Format_ARGB32);
											}
										}
									}
								}
							}
							// Fallback: render element using the QSvgRenderer if isolated raster failed.
							if (elImg.isNull() && renderer_ && renderer_->isValid()) {
								elImg = QImage(targetPx, QImage::Format_ARGB32);
								elImg.fill(Qt::transparent);
								QPainter p(&elImg);
								p.setRenderHint(QPainter::Antialiasing, true);
								p.setRenderHint(QPainter::SmoothPixmapTransform, true);
								if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
									p.translate(-bounds.left(), -bounds.top());
									double sx = double(targetPx.width()) / bounds.width();
									double sy = double(targetPx.height()) / bounds.height();
									p.scale(sx, sy);
								}
								renderer_->render(&p, shape.id);
							}
							// If the isolated/element render produced a fully-opaque image,
							// try a full-document render-and-crop (using original bytes)
							// which can sometimes reproduce mask/filter composition.
							bool hasTransparent = false;
							for (int yy = 0; yy < elImg.height() && !hasTransparent; ++yy) {
								const QRgb *row = reinterpret_cast<const QRgb*>(elImg.constScanLine(yy));
								for (int xx = 0; xx < elImg.width(); ++xx) {
									if (qAlpha(row[xx]) == 0) { hasTransparent = true; break; }
								}
							}
							if (!hasTransparent) {
								// Choose a renderer: prefer raw bytes so defs are preserved.
								std::unique_ptr<QSvgRenderer> tempFullR;
								QSvgRenderer *useR = nullptr;
								if (!callerSvgBytes.isEmpty()) {
									tempFullR = std::make_unique<QSvgRenderer>(callerSvgBytes);
									if (tempFullR->isValid()) useR = tempFullR.get();
								}
								if (!useR && renderer_ && renderer_->isValid()) useR = renderer_.get();
								if (useR && useR->isValid()) {
									QSize fullTarget = useR->defaultSize();
									if (fullTarget.isEmpty()) fullTarget = QSize(2048, 2048);
									fullTarget = svg_image_utils::clampRasterSize(fullTarget.width(), fullTarget.height());
									QImage fullImg(fullTarget, QImage::Format_ARGB32);
									fullImg.fill(Qt::transparent);
									// Prefer a full-document Cairo/librsvg rasterization when available
									// as it often reproduces masks/filters that QSvgRenderer misses.
									bool fullCairoOk = false;
									if (!callerSvgBytes.isEmpty()) {
										QImage cairoFull;
										fullCairoOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, cairoFull, fullTarget);
										qDebug() << "Full-document cairo rasterized?" << fullCairoOk << "imgNull" << cairoFull.isNull() << "fullTarget" << fullTarget;
										if (fullCairoOk && !cairoFull.isNull()) {
											fullImg = cairoFull.convertToFormat(QImage::Format_ARGB32);
										}
									}
									if (!fullCairoOk) {
										QPainter p(&fullImg);
										p.setRenderHint(QPainter::Antialiasing, true);
										p.setRenderHint(QPainter::SmoothPixmapTransform, true);
										useR->render(&p);
									}
									// Map element bounds (document coords) into pixel rect on fullImg
									const QRectF vb = useR->viewBoxF();
									QRect pixelRect;
									if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
										const double sx = double(fullImg.width()) / vb.width();
										const double sy = double(fullImg.height()) / vb.height();
										int lx = qBound(0, int(std::floor((bounds.left() - vb.left()) * sx)), fullImg.width()-1);
										int ty = qBound(0, int(std::floor((bounds.top() - vb.top()) * sy)), fullImg.height()-1);
										int rx = qBound(0, int(std::ceil((bounds.right() - vb.left()) * sx)), fullImg.width());
										int by = qBound(0, int(std::ceil((bounds.bottom() - vb.top()) * sy)), fullImg.height());
										if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
									} else {
										// No viewBox: assume 1:1 mapping
										int lx = qBound(0, int(std::floor(bounds.left())), fullImg.width()-1);
										int ty = qBound(0, int(std::floor(bounds.top())), fullImg.height()-1);
										int rx = qBound(0, int(std::ceil(bounds.right())), fullImg.width());
										int by = qBound(0, int(std::ceil(bounds.bottom())), fullImg.height());
										if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
									}
									if (pixelRect.isValid() && !pixelRect.isEmpty()) {
										QImage crop = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32);
										// Check if crop contains any non-transparent pixels
										bool found = false;
										for (int yy = 0; yy < crop.height() && !found; ++yy) {
											const QRgb *row = reinterpret_cast<const QRgb*>(crop.constScanLine(yy));
											for (int xx = 0; xx < crop.width(); ++xx) {
												if (qAlpha(row[xx]) != 0) { found = true; break; }
											}
										}
										if (found) {
											// Use this crop as the element image
											elImg = crop;
										}
									}
								}
							}

							// compute non-transparent bbox
							int minx = elImg.width(), miny = elImg.height(), maxx = -1, maxy = -1;
							for (int yy = 0; yy < elImg.height(); ++yy) {
								const QRgb *row = reinterpret_cast<const QRgb*>(elImg.constScanLine(yy));
								for (int xx = 0; xx < elImg.width(); ++xx) {
									if (qAlpha(row[xx]) != 0) {
										minx = std::min(minx, xx);
										miny = std::min(miny, yy);
										maxx = std::max(maxx, xx);
										maxy = std::max(maxy, yy);
									}
								}
							}
							if (maxx >= 0 && maxy >= 0) {
								QRect pixelRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
								QImage cropped = elImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
								QPixmap pm2 = QPixmap::fromImage(cropped);
								qDebug() << "Renderer element fallback: replacing preview for shape" << i << "with element crop pixelRect" << pixelRect;
								pmPreview = pm2;
								imgResProcessed = elImg; // keep full element raster as full image
							}
						}
				}
				// Always-live raster preview: apply per-image raster overrides to the displayed bitmap.
				// Keep this responsive by capping the processed full image size.
				// Note: rasterModeOverride > 0 means a valid dither/halftone mode is selected
				// rasterModeOverride <= 0 means "None" or GrayscalePower (which should show original)
				if (shape.type == laserapp::SvgShapeType::Image && shape.rasterModeOverride > 0 && !imgResProcessed.isNull()) {
					QImage fullForItem = imgResProcessed.convertToFormat(QImage::Format_ARGB32);
					const int maxFullDim = 2048;
					if (fullForItem.width() > maxFullDim || fullForItem.height() > maxFullDim) {
						fullForItem = fullForItem.scaled(maxFullDim, maxFullDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					// Reuse the preview background remover to keep the processed full image consistent.
					removeBg(fullForItem);
					fullForItem = applyRasterOverridesLivePreview(std::move(fullForItem), shape);

					QImage previewForItem = fullForItem;
					const int maxPreviewDim2 = 1024;
					if (previewForItem.width() > maxPreviewDim2 || previewForItem.height() > maxPreviewDim2) {
						previewForItem = previewForItem.scaled(maxPreviewDim2, maxPreviewDim2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					pmPreview = QPixmap::fromImage(previewForItem.convertToFormat(QImage::Format_ARGB32_Premultiplied));
					pmPreview = applyHueBandFilter(pmPreview, shape);
					imgResProcessed = fullForItem;
				}

				// If hue-band is enabled for this shape, apply the same filter to the stored full image
				if (shape.hueBandEnabled && !imgResProcessed.isNull()) {
					QPixmap fullPm = QPixmap::fromImage(imgResProcessed.convertToFormat(QImage::Format_ARGB32));
					QPixmap filteredFullPm = applyHueBandFilter(fullPm, shape);
					imgResProcessed = filteredFullPm.toImage().convertToFormat(QImage::Format_ARGB32);
				}
				// Skip auto-clear for file:// URL imports (photos should keep their backgrounds)
				// Final safety check before accessing the image item
				if (!imgPtr) {
					qDebug() << "Image item was deleted during async processing, aborting callback for shape" << i;
					return;
				}
				imgPtr.data()->setPreviewAndFullImage(pmPreview, imgResProcessed, isFileUrl /* skipAutoClear */);
					// Previously we enqueued deferred conversions here which
					// could race with thread shutdown or event posting internals
					// and cause crashes. To be safe, keep the full QImage stored
					// inside the item and perform conversion only on-demand
					// (double-click / explicit request).
				}
				// Intentionally do NOT delete the watcher here. It is parented to
				// `this` and will be cleaned up when the view is destroyed. Deleting
				// or posting delete events here previously correlated with crashes
				// inside Qt's event-post handling; avoid that surface for now and
				// rely on the parent to free the watcher.
				qDebug() << "Image loader finished: fwPtr=" << fwPtr.data() << "(retaining watcher; parented)" << "currentThread=" << QThread::currentThread();
			});
			fwImg->setFuture(futureImg);
			// For async loading, don't set item = img here - the async callback will handle it
			// item = img;  // removed - async loading is fire-and-forget
			} // close if (item == nullptr) for async loading
			// If we did sync loading, item is already set; otherwise it stays nullptr
			// and the image will appear when the async callback fires
			if (item == nullptr) {
				item = img; // Set item so it gets added to scene
			}
			// Set crop state and callback for BOTH sync and async loaded images
			img->setCrop(shape.cropEnabled, shape.cropRect01);
			img->onCropChanged = [this](int shapeIndex, QRectF crop01) {
				qDebug() << "[svg_view onCropChanged] Called with shapeIndex:" << shapeIndex << "crop01:" << crop01;
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (shapeIndex < 0 || shapeIndex >= structuredDocCache_.shapes.size()) return;
				laserapp::SvgShape s = structuredDocCache_.shapes[shapeIndex];
				if (s.type != laserapp::SvgShapeType::Image) return;

				s.cropEnabled = true;
				s.cropPreset = 99;
				s.cropRect01 = crop01.normalized();
				// Note: shape.rect is NOT modified here. It always stores the original
				// uncropped dimensions. The crop is applied visually via cropRect01
				// and for G-code via the processing pipeline.

				structuredDocCache_.shapes[shapeIndex] = s;
				auto cb = onShapeEdited;
				QTimer::singleShot(0, [cb, shapeIndex, s]() {
					if (cb) cb(shapeIndex, s, QStringLiteral("Adjust Crop"));
				});
			};
		} else if (shape.type == laserapp::SvgShapeType::Text) {
			auto resolveTextForDisplay = [&](const laserapp::SvgShape &s) -> QString {
				const QString templ = s.varTextEnabled
					? (s.varTextTemplate.trimmed().isEmpty() ? s.text : s.varTextTemplate)
					: s.text;
				if (!s.varTextEnabled) {
					return templ;
				}
				QString out = templ;
				const QDateTime now = QDateTime::currentDateTime();
				out.replace(QStringLiteral("{date}"), now.date().toString(Qt::ISODate));
				out.replace(QStringLiteral("{time}"), now.time().toString(QStringLiteral("HH:mm")));
				out.replace(QStringLiteral("{datetime}"), now.toString(Qt::ISODate));
				if (s.varTextSerialEnabled) {
					const int n = std::max(0, s.varTextSerialStart);
					QString ns = QString::number(n);
					const int digits = std::clamp(s.varTextSerialDigits, 1, 12);
					if (ns.size() < digits) ns = QString(digits - ns.size(), QChar('0')) + ns;
					out.replace(QStringLiteral("{serial}"), ns);
					out.replace(QStringLiteral("{n}"), ns);
				}
				return out;
			};

			QFont font;
			if (!shape.fontFamily.trimmed().isEmpty()) {
				font.setFamily(shape.fontFamily.trimmed());
			}
			font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);
			font.setBold(shape.fontBold);
			font.setItalic(shape.fontItalic);
			if (std::abs(shape.letterSpacing) > 1e-9) {
				font.setLetterSpacing(QFont::AbsoluteSpacing, shape.letterSpacing);
			}
			QColor c;
			if (!shape.style.fillNone && shape.style.fill.isValid()) {
				c = shape.style.fill;
			} else if (shape.style.stroke.isValid()) {
				c = shape.style.stroke;
			} else if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {
				c = doc.layers[shape.layerIndex].color;
			}
			auto *txt = new laserapp::TextItem(
				i,
				resolveTextForDisplay(shape),
				font,
				c,
				shape.textAlign,
				shape.lineHeight,
				shape.textVertical,
				shape.textArcRadius,
				shape.hasTextArcCenter,
				shape.textArcCenter,
				shape.p1,
				shape.translate);
			item = txt;
		} else {
			laserapp::SvgStyle displayStyle = shape.style;
			if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {
				const auto &layer = doc.layers[shape.layerIndex];
				if (layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill) {
					QColor c = layer.color;
					if (!c.isValid()) {
						// Best-effort fallback if layer color is missing.
						c = displayStyle.fillNone ? displayStyle.stroke : displayStyle.fill;
					}
					if (!c.isValid()) {
						c = Qt::black;
					}
					c.setAlpha(60);
					displayStyle.fill = c;
					displayStyle.fillNone = false;
				}
			}
			auto *sh = new laserapp::ShapeItem(i, path, displayStyle, shape.translate, shape.hasClipPath, shape.clipPath);
			item = sh;
			// Debug logging for transform troubleshooting
			qDebug() << "[showStructured] ShapeItem" << i
					 << "path.bounds:" << path.boundingRect()
					 << "shape.translate:" << shape.translate
					 << "shape.transform:" << shape.transform;
		}

		// Apply the affine part of transform (rotation/scale/shear).
		// Translation is handled via shape.translate / item pos.
		if (!shape.transform.isIdentity()) {
			// Strip any translation from the transform - it goes in pos()
			QTransform affine = shape.transform;
			affine.setMatrix(affine.m11(), affine.m12(), affine.m13(),
						affine.m21(), affine.m22(), affine.m23(),
						0.0, 0.0, affine.m33());
			item->setTransform(affine);
			qDebug() << "[showStructured] Affine applied for" << i << ":" << affine;
		} else {
			item->setTransform(shape.transform);
		}
		// Visually indicate shapes that are excluded from processing/output.
		item->setOpacity(shape.outputEnabled ? 1.0 : 0.35);
		// Apply stacking order now that the item exists.
		{
			int li = shape.layerIndex;
			if (zLayerCount > 0) {
				if (li < 0 || li >= zLayerCount) {
					// Put invalid layer indices at the bottom.
					li = zLayerCount - 1;
				}
				const int orderInLayer = zLayerCounters[li]++;
				const int layerRankFromTop = li;
				const int layerRankFromBottom = (zLayerCount - 1 - layerRankFromTop);
				const double z = double(layerRankFromBottom) * zStride + double(orderInLayer);
				item->setZValue(z);
			} else {
				item->setZValue(0.0);
			}
		}

		item->onMoved = onMoved;
		item->setSnapEnabled(snapEnabled);
		item->setSnapToObjectsEnabled(snapToObjectsEnabled_);
		item->setSnapDistance(snapDistanceMm_);
		item->setSnapDiagnosticsEnabled(snapDiagnosticsEnabled_);
		item->setGridStep((gridStep_ > 0) ? gridStep_ : kDefaultGridStep);
		scene_.addItem(item);
		structuredItems_.push_back(item);
		// Debug: log image item transforms/positions to help diagnose placement issues.
		if (shape.type == laserapp::SvgShapeType::Image) {
			qDebug() << "Image debug: index" << item->shapeIndex() <<
				"shape.translate" << shape.translate << "shape.transform" << shape.transform;
			qDebug() << "Image debug: item pos" << item->pos() << "item transform" << item->transform() << "sceneBR" << item->sceneBoundingRect();

				// Append placement comparison CSV to diagnostics for later analysis.
				for (const QString &baseDir : { QDir::tempPath(), QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) }) {
					QDir d(baseDir);
					if (!d.exists("AxisGlamDiagnostics")) d.mkpath("AxisGlamDiagnostics");
					d.cd("AxisGlamDiagnostics");
					const QString csvPath = d.filePath("placement.csv");
					QFile f(csvPath);
					const bool fileExists = f.exists();
					if (f.open(QIODevice::WriteOnly | QIODevice::Append)) {
						QTextStream ts(&f);
						if (!fileExists) {
							ts << "index,id,shape_translate_x,shape_translate_y,shape_rect_x,shape_rect_y,shape_rect_w,shape_rect_h,renderer_bounds_x,renderer_bounds_y,renderer_bounds_w,renderer_bounds_h,item_pos_x,item_pos_y,scene_br_x,scene_br_y,scene_br_w,scene_br_h\n";
						}
						QString id = shape.id;
						QRectF rb;
						if (!id.isEmpty() && renderer_ && renderer_->isValid()) rb = renderer_->boundsOnElement(id);
						QRectF sr = shape.rect;
						QRectF sbr;
						// For ImageItem prefer the content rect (no visual padding)
						if (auto *imgItem = dynamic_cast<laserapp::ImageItem*>(item)) {
							sbr = imgItem->sceneContentBoundingRect();
						} else {
							sbr = item->sceneBoundingRect();
						}
						ts << item->shapeIndex() << "," << id << "," \
						<< shape.translate.x() << "," << shape.translate.y() << "," \
						<< sr.x() << "," << sr.y() << "," << sr.width() << "," << sr.height() << "," \
						<< rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "," \
						<< item->pos().x() << "," << item->pos().y() << "," \
						<< sbr.x() << "," << sbr.y() << "," << sbr.width() << "," << sbr.height() << "\n";
						f.close();
						qDebug() << "Wrote placement CSV row to" << csvPath;
						// Also emit a compact CSV line to stdout for easy capture/parsing.
						qDebug() << "PLACEMENT_CSV," << item->shapeIndex() << "," << id << "," \
							<< shape.translate.x() << "," << shape.translate.y() << "," \
							<< sr.x() << "," << sr.y() << "," << sr.width() << "," << sr.height() << "," \
							<< rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "," \
							<< item->pos().x() << "," << item->pos().y() << "," \
							<< sbr.x() << "," << sbr.y() << "," << sbr.width() << "," << sbr.height();
					} else {
						qDebug() << "Failed to open placement CSV" << csvPath;
					}
				}
		}
	}

	qDebug() << "SvgView::showStructured: finished building items ms:" << _t_showStructured.elapsed();

	// (Removed aggressive raster-forcing fallback — keep structured items by default.)

	// Keep scene locked to work area; no automatic zoom.
	if (tool_ == Tool::EditNodes) {
		updateNodeHandles();
	}

	// Re-apply crop edit mode after rebuild so crop tool stays active
	if (tool_ == Tool::Crop) {
		for (auto *item : structuredItems_) {
			if (!item) continue;
			item->setFlag(QGraphicsItem::ItemIsMovable, false);
			if (auto *img = dynamic_cast<laserapp::ImageItem *>(item)) {
				img->setCropEditMode(true);
				double aspect = 0.0;
				if (hasStructuredDocCache_) {
					const int idx = img->shapeIndex();
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						const int preset = structuredDocCache_.shapes[idx].cropPreset;
						switch (preset) {
							case 1: aspect = 1.0; break;
							case 2: aspect = 4.0 / 3.0; break;
							case 3: aspect = 3.0 / 2.0; break;
							case 4: aspect = 16.0 / 9.0; break;
							default: aspect = 0.0; break;
						}
					}
				}
				img->setCropAspectLock(aspect);
			}
		}
	}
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

void SvgView::zoomIn() {
	scale(1.2, 1.2);
	if (onViewTransformChanged) onViewTransformChanged();
}

void SvgView::zoomOut() {
	scale(1.0 / 1.2, 1.0 / 1.2);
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

// ---------- resizeEvent: handle deferred fitToView on first real layout ----------
void SvgView::resizeEvent(QResizeEvent *event) {
	QGraphicsView::resizeEvent(event);
	if (pendingInitialFit_ && event->size().width() > 100 && event->size().height() > 100) {
		pendingInitialFit_ = false;
		fitToView();
	}

	// Position process button overlay in bottom-right corner
	if (processButton_) {
		const int margin = 10;  // Tighter spacing to feel integrated with status bar
		// Use reasonable button size (don't let stylesheet make it too wide)
		const int buttonWidth = std::max(processButton_->minimumWidth(), 180);  // Cap at reasonable width
		const int buttonHeight = std::max(processButton_->minimumHeight(), 50);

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
		bg = palette().brush(QPalette::Base);  // Dark background from theme
	}
	p->fillRect(rect, bg);

	if (gridEnabled_ && gridFadeAlpha_ > 0.001) {
		const qreal baseStep = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
		const qreal unitsPerPx = sceneUnitsPerPixel();
		const qreal desiredMinor = kGridTargetMinorPx * unitsPerPx;
		const qreal minor = pickNiceGridStep(baseStep, desiredMinor);
		const qreal major = 5.0 * minor;

		// Apply fade animation alpha
		const int baseOpacity = std::clamp(gridOpacity_, 0, 100);
		const int minorAlpha = int(baseOpacity * 0.45 * gridFadeAlpha_);
		const int majorAlpha = int(baseOpacity * 0.85 * gridFadeAlpha_);
		const int axisAlpha = int(110 * gridFadeAlpha_);
		const int glowIntensity = std::clamp(gridGlowIntensity_, 0, 100);

		QPen minorPen(QColor(gridColor_.red(), gridColor_.green(), gridColor_.blue(), minorAlpha));
		minorPen.setCosmetic(true);
		minorPen.setWidthF(0);

		QPen majorPen(QColor(gridColor_.red(), gridColor_.green(), gridColor_.blue(), majorAlpha));
		majorPen.setCosmetic(true);
		majorPen.setWidthF(0);

		QPen axisPen(QColor(255, 90, 140, axisAlpha));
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
			const int glowAlpha = int(glowIntensity * 0.3 * gridFadeAlpha_);
			QPen glowPen(QColor(gridColor_.red(), gridColor_.green(), gridColor_.blue(), glowAlpha));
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

void SvgView::mousePressEvent(QMouseEvent *event) {
	qDebug() << "mousePressEvent: button=" << (int)event->button() << "tool=" << (int)tool_;

	// Ignore synthesized mouse events during active touch gesture
	if (touchActive_ || (event && event->source() == Qt::MouseEventSynthesizedBySystem && touchPointCount_ >= 2)) {
		event->accept();
		return;
	}
	QGraphicsItem *hitSelectable = nullptr;
	// Hand-pan: Middle mouse drag, or Space+Left drag.
	if (event && ((event->button() == Qt::MiddleButton) || (event->button() == Qt::LeftButton && spaceDown_))) {
		setFocus(Qt::MouseFocusReason);
		panning_ = true;
		panningFromSpace_ = (event->button() == Qt::LeftButton);
		panLastViewportPos_ = event->position().toPoint();
		viewport()->setCursor(Qt::ClosedHandCursor);
		event->accept();
		return;
	}

	// Check for camera overlay click-to-position callback
	if (event->button() == Qt::LeftButton && cameraOverlayEnabled_ && !cameraOverlayImage_.isNull() && onCameraOverlayClicked) {
		const QPointF scenePos = mapToScene(event->position().toPoint());
		// Check if click is within the camera overlay bounds
		if (cameraOverlayItem_ && cameraOverlayItem_->isVisible()) {
			const QPointF localPos = cameraOverlayItem_->mapFromScene(scenePos);
			if (cameraOverlayItem_->boundingRect().contains(localPos)) {
				onCameraOverlayClicked(scenePos);
				event->accept();
				return;
			}
		}
	}
	
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::EditNodes) {
		setFocus(Qt::MouseFocusReason);
		const QPointF scenePos = mapToScene(event->position().toPoint());
		if (beginNodeDrag(scenePos)) {
			event->accept();
			return;
		}
		// Click missed all handles — consume the event so the base class doesn't
		// start a shape drag or change selection while we're in node editing mode.
		event->accept();
		return;
	}
	// Guide dragging (Select tool only).
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::Select && guidesEnabled_) {
		const QPointF scenePos = mapToScene(event->position().toPoint());
		const qreal tol = 6.0 * sceneUnitsPerPixel();
		int bestIdx = -1;
		bool bestVertical = false;
		qreal bestDist = 1e9;
		for (int i = 0; i < vGuides_.size(); ++i) {
			const qreal d = std::abs(scenePos.x() - vGuides_[i]);
			if (d <= tol && d < bestDist) {
				bestDist = d;
				bestIdx = i;
				bestVertical = true;
			}
		}
		for (int i = 0; i < hGuides_.size(); ++i) {
			const qreal d = std::abs(scenePos.y() - hGuides_[i]);
			if (d <= tol && d < bestDist) {
				bestDist = d;
				bestIdx = i;
				bestVertical = false;
			}
		}
		if (bestIdx >= 0) {
			draggingGuide_ = true;
			dragGuideVertical_ = bestVertical;
			dragGuideIndex_ = bestIdx;
			event->accept();
			return;
		}
	}

	// Marquee selection: drag from empty space.
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::Select) {
		auto opFromMods = [](Qt::KeyboardModifiers mods) -> MarqueeOp {
			// Common UX:
			// - Alt subtracts
			// - Ctrl adds (Windows conventions)
			// - Shift also adds
			if (mods & Qt::AltModifier) return MarqueeOp::Subtract;
			if (mods & Qt::ControlModifier) return MarqueeOp::Add;
			if (mods & Qt::ShiftModifier) return MarqueeOp::Add;
			return MarqueeOp::Replace;
		};

		const QPointF scenePos = mapToScene(event->position().toPoint());
		QRectF bounds;
		if (selectionShapeBounds(bounds)) {
			const TransformHandle h = hitTestHandle(scenePos, bounds);
			if (h != TransformHandle::None) {
				// Start handle-based transform (resize, rotate, etc.)
				TransformMode m = TransformMode::Resize;
				if (h == TransformHandle::Rotate) {
					m = TransformMode::Rotate;
				} else if (h == TransformHandle::TextBend) {
					m = TransformMode::TextBend;
				}
				if (false /* debugTransformLog removed */) {
					qDebug() << "[TransformDebug] BeginTransform" << "mode" << static_cast<int>(m)
							 << "handle" << static_cast<int>(h)
							 << "bounds" << bounds
							 << "pressScene" << scenePos;
				}
				beginTransform(m, h, scenePos, bounds);
				event->accept();
				return;
			}
		}
		// Only start marquee if no selectable item is under cursor.
		QGraphicsItem *hit = itemAt(event->position().toPoint());
		for (QGraphicsItem *cur = hit; cur; cur = cur->parentItem()) {
			if (cur->flags() & QGraphicsItem::ItemIsSelectable) {
				hitSelectable = cur;
				break;
			}
		}
		if (!hitSelectable) {
			marqueeSelecting_ = true;
			marqueeStartViewportPos_ = event->position().toPoint();
			marqueeInitialSelection_.clear();
			for (QGraphicsItem *it : scene_.selectedItems()) {
				if (it && (it->flags() & QGraphicsItem::ItemIsSelectable)) {
					marqueeInitialSelection_.insert(it);
				}
			}
			marqueeOp_ = opFromMods(event->modifiers());
			if (marqueeOp_ == MarqueeOp::Replace) scene_.clearSelection();
			if (marqueeRubberBand_) {
				marqueeRubberBand_->setGeometry(QRect(marqueeStartViewportPos_, QSize(1, 1)).normalized());
				marqueeRubberBand_->show();
			}
			event->accept();
			return;
		}
	}

	// Handle selection for Select tool
	if (event->button() == Qt::LeftButton && tool_ == Tool::Select && hitSelectable) {
		if (event->modifiers() & Qt::ControlModifier) {
			hitSelectable->setSelected(!hitSelectable->isSelected());
		} else if (event->modifiers() & Qt::ShiftModifier) {
			hitSelectable->setSelected(true);
		} else {
			if (!hitSelectable->isSelected()) {
				scene_.clearSelection();
			}
			hitSelectable->setSelected(true);
			// Set up for potential move
			groupMovePending_ = true;
			groupMovePressViewportPos_ = event->position().toPoint();
			groupMovePressScene_ = mapToScene(groupMovePressViewportPos_);
			groupMoveItems_.clear();
			for (auto *item : structuredItems_) {
				if (item && item->isSelected()) {
					GroupMoveItem gm;
					gm.item = item;
					gm.startPos = item->pos();
					gm.shapeIndex = item->shapeIndex();
					gm.onMoved = item->onMoved;
					groupMoveItems_.append(gm);
				}
			}
			// Capture combined bounds and all snap points for full-edge snapping.
			{
				QRectF bounds;
				bool first = true;
				groupMoveStartSnapPoints_.clear();
				for (const auto &gm : groupMoveItems_) {
					if (!gm.item) continue;
					const QRectF b = gm.item->sceneBoundingRect();
					if (first) { bounds = b; first = false; }
					else bounds = bounds.united(b);
					groupMoveStartSnapPoints_.append(gm.item->snapPointsScene());
				}
				groupMoveStartBounds_ = bounds;
			}
		}
		event->accept();
		return;
	}

	// Measure tool.
	if (event->button() == Qt::LeftButton && tool_ == Tool::Measure) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);
		measuring_ = true;
		measureStartScene_ = scenePos;
		if (measureLine_) {
			measureLine_->setLine(QLineF(scenePos, scenePos));
			measureLine_->setVisible(true);
		}
		if (measureText_) {
			measureText_->setText("0.000 mm  dx 0.000  dy 0.000  a 0.0 deg");
			measureText_->setPos(scenePos);
			measureText_->setVisible(true);
		}
		if (onMeasureDistanceChanged) onMeasureDistanceChanged(0.0);
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::Text) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);

		QDialog dlg(this);
		dlg.setWindowTitle("Add Text");
		QFormLayout *form = new QFormLayout(&dlg);

		QLineEdit *textEdit = new QLineEdit(lastText_, &dlg);
		textEdit->selectAll();
		textEdit->setFocus();
		form->addRow("Text:", textEdit);

		QFontComboBox *fontBox = new QFontComboBox(&dlg);
		if (!lastTextFamily_.trimmed().isEmpty()) {
			fontBox->setCurrentFont(QFont(lastTextFamily_.trimmed()));
		}
		form->addRow("Font:", fontBox);

		QDoubleSpinBox *sizeSpin = new QDoubleSpinBox(&dlg);
		sizeSpin->setRange(1.0, 1000.0);
		sizeSpin->setDecimals(1);
		sizeSpin->setValue(lastTextSize_);
		form->addRow("Font size:", sizeSpin);

		auto *boldCheck = new QCheckBox("Bold", &dlg);
		boldCheck->setChecked(lastTextBold_);
		form->addRow("", boldCheck);

		auto *italicCheck = new QCheckBox("Italic", &dlg);
		italicCheck->setChecked(lastTextItalic_);
		form->addRow("", italicCheck);

		auto *alignCombo = new QComboBox(&dlg);
		alignCombo->addItem("Left", int(laserapp::TextAlign::Left));
		alignCombo->addItem("Center", int(laserapp::TextAlign::Center));
		alignCombo->addItem("Right", int(laserapp::TextAlign::Right));
		alignCombo->setCurrentIndex(alignCombo->findData(int(lastTextAlign_)));
		form->addRow("Align:", alignCombo);

		auto *letterSpin = new QDoubleSpinBox(&dlg);
		letterSpin->setRange(-50.0, 200.0);
		letterSpin->setDecimals(2);
		letterSpin->setValue(lastTextLetterSpacing_);
		letterSpin->setSuffix(" units");
		form->addRow("Letter spacing:", letterSpin);

		auto *lineHeightSpin = new QDoubleSpinBox(&dlg);
		lineHeightSpin->setRange(0.0, 2000.0);
		lineHeightSpin->setDecimals(2);
		lineHeightSpin->setValue(lastTextLineHeight_);
		lineHeightSpin->setSuffix(" units");
		lineHeightSpin->setToolTip("0 = auto line height");
		form->addRow("Line height:", lineHeightSpin);

		auto *verticalCheck = new QCheckBox("Vertical text", &dlg);
		verticalCheck->setChecked(lastTextVertical_);
		form->addRow("", verticalCheck);

		auto *weldCheck = new QCheckBox("Weld text", &dlg);
		weldCheck->setChecked(lastTextWeld_);
		form->addRow("", weldCheck);

		QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		form->addRow(buttons);

		if (dlg.exec() != QDialog::Accepted) {
			event->accept();
			return;
		}

		const QString t = textEdit->text();
		if (t.trimmed().isEmpty()) {
			event->accept();
			return;
		}
		lastText_ = t;
		lastTextSize_ = sizeSpin->value();
		lastTextFamily_ = fontBox->currentFont().family();
		lastTextBold_ = boldCheck->isChecked();
		lastTextItalic_ = italicCheck->isChecked();
		lastTextAlign_ = laserapp::TextAlign(alignCombo->currentData().toInt());
		lastTextLetterSpacing_ = letterSpin->value();
		lastTextLineHeight_ = lineHeightSpin->value();
		lastTextVertical_ = verticalCheck->isChecked();
		lastTextWeld_ = weldCheck->isChecked();

		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Text;
		shape.p1 = scenePos;
		shape.text = t;
		shape.fontSize = lastTextSize_;
		shape.fontFamily = lastTextFamily_;
		shape.fontBold = lastTextBold_;
		shape.fontItalic = lastTextItalic_;
		shape.textAlign = lastTextAlign_;
		shape.letterSpacing = lastTextLetterSpacing_;
		shape.lineHeight = lastTextLineHeight_;
		shape.textVertical = lastTextVertical_;
		shape.textWeldEnabled = lastTextWeld_;
		shape.translate = QPointF(0, 0);
		shape.transform = QTransform();
		if (onShapeCreated) {
			onShapeCreated(shape);
		}
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::Select) {
		// Handle-based transform check already done earlier in this function.
		// Rigid multi-selection move: if user clicks on an already-selected item in a group,
		// handle dragging ourselves so snapping is stable (single anchor drives the whole group).
		{
			// Preserve standard selection-modifier behavior (Ctrl/Shift toggles/adds selection).
			const Qt::KeyboardModifiers mods = event->modifiers();
			if (mods.testFlag(Qt::ControlModifier) || mods.testFlag(Qt::ShiftModifier)) {
				QGraphicsView::mousePressEvent(event);
				return;
			}
			QGraphicsItem *hit = itemAt(event->position().toPoint());
			QGraphicsItem *hitSelectable = nullptr;
			for (QGraphicsItem *cur = hit; cur; cur = cur->parentItem()) {
				if (cur->flags() & QGraphicsItem::ItemIsSelectable) {
					hitSelectable = cur;
					break;
				}
			}
			const QList<QGraphicsItem *> sel = scene_.selectedItems();
			if (hitSelectable && hitSelectable->isSelected() && sel.size() > 1) {
				groupMovePending_ = true;
				groupMoving_ = false;
				groupMovePressViewportPos_ = event->position().toPoint();
				groupMovePressScene_ = mapToScene(groupMovePressViewportPos_);
				groupMoveItems_.clear();
				groupMoveItems_.reserve(sel.size());
				for (QGraphicsItem *it : sel) {
					auto *ii = dynamic_cast<laserapp::IndexedItemBase *>(it);
					if (!ii) continue;
					groupMoveItems_.push_back(GroupMoveItem{ii, ii->shapeIndex(), ii->pos()});
				}
				// Capture combined bounds and all snap points for full-edge snapping.
				{
					QRectF bounds;
					bool first = true;
					groupMoveStartSnapPoints_.clear();
					for (const auto &gm : groupMoveItems_) {
						if (!gm.item) continue;
						const QRectF b = gm.item->sceneBoundingRect();
						if (first) { bounds = b; first = false; }
						else bounds = bounds.united(b);
						groupMoveStartSnapPoints_.append(gm.item->snapPointsScene());
					}
					groupMoveStartBounds_ = bounds;
				}
				setFocus(Qt::MouseFocusReason);
				event->accept();
				return;
			}
		}
	}
	// For drawing tools, start a drawing preview. Crop is not a drawing tool; it should let items handle drags.
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ != Tool::Select && tool_ != Tool::Measure && tool_ != Tool::Crop) {
		if (tool_ == Tool::EditNodes) {
			QGraphicsView::mousePressEvent(event);
			return;
		}
		// Bezier Pen tool: click to add anchor points, drag to set control handles.
		if (tool_ == Tool::BezierPen) {
			QPointF scenePos = mapToScene(event->position().toPoint());
			scenePos = snapScenePoint(scenePos);
			bezierDragging_ = true;
			bezierDragStart_ = scenePos;
			// Add new anchor at this position.
			BezierAnchor anchor;
			anchor.pos = scenePos;
			anchor.handleIn = QPointF(0, 0);
			anchor.handleOut = QPointF(0, 0);
			anchor.smooth = true;
			bezierAnchors_.push_back(anchor);
			updateBezierPreview(scenePos);
			event->accept();
			return;
		}
		drawing_ = true;
		drawStartScene_ = mapToScene(event->position().toPoint());
		// Snap the initial anchor for drawn shapes.
		if (tool_ != Tool::Pencil) {
			drawStartScene_ = snapScenePoint(drawStartScene_);
		}
		lastScene_ = drawStartScene_;
		drawPath_ = QPainterPath();
		pencilHasLast_ = false;
		ensureDrawPreview();
		updateDrawPreview(drawStartScene_, event->modifiers());
		event->accept();
		return;
	}

	// Crop tool: clicking empty canvas exits crop mode
	if (tool_ == Tool::Crop && event->button() == Qt::LeftButton) {
		QGraphicsItem *hit = itemAt(event->position().toPoint());
		QGraphicsItem *hitSelectable = nullptr;
		for (QGraphicsItem *cur = hit; cur; cur = cur->parentItem()) {
			if (cur->flags() & QGraphicsItem::ItemIsSelectable) {
				hitSelectable = cur;
				break;
			}
		}
		if (!hitSelectable) {
			// Clicked empty area - exit crop mode
			setTool(Tool::Select);
			event->accept();
			return;
		}
	}

	qDebug() << "mousePressEvent: calling QGraphicsView::mousePressEvent (handles selection)";
	QGraphicsView::mousePressEvent(event);
	qDebug() << "mousePressEvent: QGraphicsView::mousePressEvent returned";
}

void SvgView::cancelGroupMove() {
	if (!groupMovePending_) return;
	for (auto &gm : groupMoveItems_) {
		if (gm.item) gm.item->setSnapSuspended(false);
	}
	groupMovePending_ = false;
	groupMoving_ = false;
	groupMoveItems_.clear();
}

void SvgView::contextMenuEvent(QContextMenuEvent *event) {
	if (!event) return;

	auto findSelectableItem = [](QGraphicsItem *item) -> QGraphicsItem * {
		for (QGraphicsItem *cur = item; cur; cur = cur->parentItem()) {
			if (cur->flags() & QGraphicsItem::ItemIsSelectable) {
				return cur;
			}
		}
		return nullptr;
	};

	// Common UX: right-click selects the object under the cursor.
	QGraphicsItem *hitRaw = itemAt(event->pos());
	QGraphicsItem *hitSelectable = findSelectableItem(hitRaw);
	if (scene()) {
		const bool ctrl = (event->modifiers() & Qt::ControlModifier);
		if (hitSelectable) {
			if (!hitSelectable->isSelected()) {
				if (!ctrl) scene()->clearSelection();
				hitSelectable->setSelected(true);
			}
		} else {
			// Right-click on empty space clears selection unless user is extending selection.
			if (!ctrl) scene()->clearSelection();
		}
	}

	// Preserve specialized item menus (currently ImageItem).
	if (QGraphicsItem *hit = hitRaw) {
		if (dynamic_cast<laserapp::ImageItem *>(hit) || dynamic_cast<laserapp::ImageItem *>(hit->parentItem())) {
			QGraphicsView::contextMenuEvent(event);
			return;
		}
	}

	if (onPopulateContextMenu) {
		QMenu menu;
		const QPoint globalPos = event->globalPos();
		const QPointF scenePos = mapToScene(event->pos());
		onPopulateContextMenu(menu, globalPos, scenePos);
		if (!menu.actions().isEmpty()) {
			event->accept();
			menu.exec(globalPos);
			return;
		}
	}

	QGraphicsView::contextMenuEvent(event);
}

void SvgView::mouseDoubleClickEvent(QMouseEvent *event) {
	// Bezier Pen: double-click to close the path.
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::BezierPen && !bezierAnchors_.isEmpty()) {
		finalizeBezierPath(true); // Close the path.
		event->accept();
		return;
	}
	// Text editing: double-click a text item (or a single selected text shape) in Select tool.
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::Select && hasStructuredDocCache_) {
		const QPointF scenePos = mapToScene(event->position().toPoint());
		int idx = -1;
		if (QGraphicsItem *hit = scene_.itemAt(scenePos, viewportTransform())) {
			if (auto *txtItem = dynamic_cast<laserapp::TextItem *>(hit)) {
				idx = txtItem->shapeIndex();
			}
		}
		if (idx < 0) {
			const QVector<int> sel = selectedShapeIndices();
			if (sel.size() == 1) {
				idx = sel[0];
			}
		}
		if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
			laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
			if (shape.type == laserapp::SvgShapeType::Text) {
				QDialog dlg(this);
				dlg.setWindowTitle("Edit Text");
				QFormLayout *form = new QFormLayout(&dlg);

				QLineEdit *textEdit = new QLineEdit(shape.text, &dlg);
				textEdit->selectAll();
				textEdit->setFocus();
				form->addRow("Text:", textEdit);

				QFontComboBox *fontBox = new QFontComboBox(&dlg);
				if (!shape.fontFamily.trimmed().isEmpty()) {
					fontBox->setCurrentFont(QFont(shape.fontFamily.trimmed()));
				} else if (!lastTextFamily_.trimmed().isEmpty()) {
					fontBox->setCurrentFont(QFont(lastTextFamily_.trimmed()));
				}
				form->addRow("Font:", fontBox);

				QDoubleSpinBox *sizeSpin = new QDoubleSpinBox(&dlg);
				sizeSpin->setRange(1.0, 1000.0);
				sizeSpin->setDecimals(1);
				sizeSpin->setValue((shape.fontSize > 0.0) ? shape.fontSize : lastTextSize_);
				form->addRow("Font size:", sizeSpin);

				auto *boldCheck = new QCheckBox("Bold", &dlg);
				boldCheck->setChecked(shape.fontBold);
				form->addRow("", boldCheck);

				auto *italicCheck = new QCheckBox("Italic", &dlg);
				italicCheck->setChecked(shape.fontItalic);
				form->addRow("", italicCheck);

				auto *alignCombo = new QComboBox(&dlg);
				alignCombo->addItem("Left", int(laserapp::TextAlign::Left));
				alignCombo->addItem("Center", int(laserapp::TextAlign::Center));
				alignCombo->addItem("Right", int(laserapp::TextAlign::Right));
				alignCombo->setCurrentIndex(alignCombo->findData(int(shape.textAlign)));
				form->addRow("Align:", alignCombo);

				auto *letterSpin = new QDoubleSpinBox(&dlg);
				letterSpin->setRange(-50.0, 200.0);
				letterSpin->setDecimals(2);
				letterSpin->setValue(shape.letterSpacing);
				letterSpin->setSuffix(" units");
				form->addRow("Letter spacing:", letterSpin);

				auto *lineHeightSpin = new QDoubleSpinBox(&dlg);
				lineHeightSpin->setRange(0.0, 2000.0);
				lineHeightSpin->setDecimals(2);
				lineHeightSpin->setValue(shape.lineHeight);
				lineHeightSpin->setSuffix(" units");
				lineHeightSpin->setToolTip("0 = auto line height");
				form->addRow("Line height:", lineHeightSpin);

				auto *verticalCheck = new QCheckBox("Vertical text", &dlg);
				verticalCheck->setChecked(shape.textVertical);
				form->addRow("", verticalCheck);

				auto *weldCheck = new QCheckBox("Weld text", &dlg);
				weldCheck->setChecked(shape.textWeldEnabled);
				form->addRow("", weldCheck);

				QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
				QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
				QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
				form->addRow(buttons);

				if (dlg.exec() == QDialog::Accepted) {
					const QString t = textEdit->text();
					if (!t.trimmed().isEmpty()) {
						shape.text = t;
						shape.fontSize = sizeSpin->value();
						shape.fontFamily = fontBox->currentFont().family();
						shape.fontBold = boldCheck->isChecked();
						shape.fontItalic = italicCheck->isChecked();
						shape.textAlign = laserapp::TextAlign(alignCombo->currentData().toInt());
						shape.letterSpacing = letterSpin->value();
						shape.lineHeight = lineHeightSpin->value();
						shape.textVertical = verticalCheck->isChecked();
						shape.textWeldEnabled = weldCheck->isChecked();
						structuredDocCache_.shapes[idx] = shape;
						lastText_ = shape.text;
						lastTextSize_ = shape.fontSize;
						lastTextFamily_ = shape.fontFamily;
						lastTextBold_ = shape.fontBold;
						lastTextItalic_ = shape.fontItalic;
						lastTextAlign_ = shape.textAlign;
						lastTextLetterSpacing_ = shape.letterSpacing;
						lastTextLineHeight_ = shape.lineHeight;
						lastTextVertical_ = shape.textVertical;
						lastTextWeld_ = shape.textWeldEnabled;
						auto cb = onShapeEdited;
						QTimer::singleShot(0, [cb, idx, shape]() {
							if (cb) cb(idx, shape, QString("Edit Text"));
						});
					}
				}
				event->accept();
				return;
			}
		}
	}
	if (event->button() == Qt::LeftButton && structuredMode_ && tool_ == Tool::EditNodes && hasStructuredDocCache_) {
		const QVector<int> sel = selectedShapeIndices();
		if (sel.size() == 1) {
			const int idx = sel[0];
			if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
				laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
				if (shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon) {
					if (shape.points.size() >= 2) {
						const QPointF pScene = mapToScene(event->position().toPoint());
						int bestSeg = -1;
						double bestDist = 1e100;
						double bestT = 0.0;
						const int n = shape.points.size();
						const int segCount = (shape.type == laserapp::SvgShapeType::Polygon) ? n : (n - 1);
						for (int i = 0; i < segCount; ++i) {
							const int j = (i + 1) % n;
							const QPointF aScene = shapeLocalToScenePoint(shape, shape.points[i]);
							const QPointF bScene = shapeLocalToScenePoint(shape, shape.points[j]);
							double d = 0.0, t = 0.0;
							pointToSegmentDistance(pScene, aScene, bScene, d, t);
							if (d < bestDist) {
								bestDist = d;
								bestSeg = i;
								bestT = t;
							}
						}
						if (bestSeg >= 0) {
							const int i = bestSeg;
							const int j = (i + 1) % n;
							const QPointF localNew = shape.points[i] + (shape.points[j] - shape.points[i]) * bestT;
							int insertAt = i + 1;
							if (shape.type == laserapp::SvgShapeType::Polygon && i == n - 1) {
								// Inserting on the closing segment: append.
								insertAt = n;
							}
							shape.points.insert(insertAt, localNew);
							nodeShapeIndex_ = idx;
							nodeShapeStart_ = structuredDocCache_.shapes[idx];
							nodeShapeEdited_ = shape;
							nodeSelectedHandle_ = insertAt;
							applyNodeEditedShapeToItem(shape);
							updateNodeHandles();
							nodeEditPendingCommit_ = false;
							auto cb = onShapeEdited;
							QTimer::singleShot(0, [cb, idx, shape]() {
								if (cb) cb(idx, shape, QString("Add Node"));
							});
							event->accept();
							return;
						}
					}
				}
				if (shape.type == laserapp::SvgShapeType::Path) {
					// Insert a node by splitting the nearest segment (line or cubic).
					const QPointF pScene = mapToScene(event->position().toPoint());
					QPointF pLocal;
					if (!shapeSceneToLocalPoint(shape, pScene, pLocal)) {
						QGraphicsView::mouseDoubleClickEvent(event);
						return;
					}

					QVector<QPainterPath::Element> elems;
					elems.reserve(shape.path.elementCount());
					for (int i = 0; i < shape.path.elementCount(); ++i) {
						elems.push_back(shape.path.elementAt(i));
					}
					if (elems.size() < 2) {
						QGraphicsView::mouseDoubleClickEvent(event);
						return;
					}

					enum class SegKind { None, Line, Cubic };
					SegKind bestKind = SegKind::None;
					int bestInsertIndex = -1; // element index to insert before (for line), or curve start index (for cubic)
					double bestT = 0.0;
					double bestDist = 1e100;
					QPointF bestP0, bestP3;

					QPointF cur(0, 0);
					bool hasCur = false;
					int i = 0;
					while (i < elems.size()) {
						const auto e = elems[i];
						if (e.type == QPainterPath::MoveToElement) {
							cur = QPointF(e.x, e.y);
							hasCur = true;
							++i;
							continue;
						}
						if (!hasCur) {
							cur = QPointF(e.x, e.y);
							hasCur = true;
						}
						if (e.type == QPainterPath::LineToElement) {
							const QPointF next(e.x, e.y);
							double d = 0.0, t = 0.0;
							pointToSegmentDistance(pLocal, cur, next, d, t);
							if (d < bestDist) {
								bestDist = d;
								bestKind = SegKind::Line;
								bestInsertIndex = i;
								bestT = t;
								bestP0 = cur;
								bestP3 = next;
							}
							cur = next;
							++i;
							continue;
						}
						if (e.type == QPainterPath::CurveToElement) {
							if (i + 2 >= elems.size()) {
								++i;
								continue;
							}
							const QPointF c1(elems[i].x, elems[i].y);
							const QPointF c2(elems[i + 1].x, elems[i + 1].y);
							const QPointF end(elems[i + 2].x, elems[i + 2].y);

							// Approximate closest point by sampling.
							const int steps = 24;
							QPointF prev = cur;
							for (int s = 1; s <= steps; ++s) {
								const double tt = double(s) / double(steps);
								const double u = 1.0 - tt;
								const QPointF pt =
									(cur * (u * u * u)) +
									(c1 * (3.0 * u * u * tt)) +
									(c2 * (3.0 * u * tt * tt)) +
									(end * (tt * tt * tt));
								double d = 0.0, segT = 0.0;
								pointToSegmentDistance(pLocal, prev, pt, d, segT);
								if (d < bestDist) {
									bestDist = d;
									bestKind = SegKind::Cubic;
									bestInsertIndex = i;
									bestT = (double(s - 1) + segT) / double(steps);
									bestP0 = cur;
									bestP3 = end;
								}
								prev = pt;
							}

							cur = end;
							i += 3;
							continue;
						}
						// CurveToDataElement should be consumed by CurveToElement parsing.
						++i;
					}

					if (bestKind == SegKind::None || bestInsertIndex < 0) {
						QGraphicsView::mouseDoubleClickEvent(event);
						return;
					}

					if (bestKind == SegKind::Line) {
						QPainterPath::Element ne;
						ne.x = lerpPoint(bestP0, bestP3, bestT).x();
						ne.y = lerpPoint(bestP0, bestP3, bestT).y();
						ne.type = QPainterPath::LineToElement;
						elems.insert(bestInsertIndex, ne);
						shape.path = buildPathFromElements(elems);
						structuredDocCache_.shapes[idx] = shape;
						nodeShapeIndex_ = idx;
						nodeShapeStart_ = structuredDocCache_.shapes[idx];
						nodeShapeEdited_ = shape;
						nodeSelectedHandle_ = bestInsertIndex;
						nodeSmoothAnchorElements_.clear();
						applyNodeEditedShapeToItem(shape);
						updateNodeHandles();
						nodeEditPendingCommit_ = false;
						auto cb = onShapeEdited;
						QTimer::singleShot(0, [cb, idx, shape]() {
							if (cb) cb(idx, shape, QString("Add Node"));
						});
						event->accept();
						return;
					}

					if (bestKind == SegKind::Cubic) {
						const int ci = bestInsertIndex;
						if (ci + 2 >= elems.size()) {
							QGraphicsView::mouseDoubleClickEvent(event);
							return;
						}
						const QPointF p0 = bestP0;
						const QPointF p1(elems[ci].x, elems[ci].y);
						const QPointF p2(elems[ci + 1].x, elems[ci + 1].y);
						const QPointF p3(elems[ci + 2].x, elems[ci + 2].y);
						QPointF lc1, lc2, mid, rc1, rc2;
						splitCubic(p0, p1, p2, p3, bestT, lc1, lc2, mid, rc1, rc2);

						// Update left cubic in-place.
						elems[ci].x = lc1.x();
						elems[ci].y = lc1.y();
						elems[ci + 1].x = lc2.x();
						elems[ci + 1].y = lc2.y();
						elems[ci + 2].x = mid.x();
						elems[ci + 2].y = mid.y();

						// Insert right cubic.
						QPainterPath::Element eC1;
						eC1.type = QPainterPath::CurveToElement;
						eC1.x = rc1.x();
						eC1.y = rc1.y();
						QPainterPath::Element eC2;
						eC2.type = QPainterPath::CurveToDataElement;
						eC2.x = rc2.x();
						eC2.y = rc2.y();
						QPainterPath::Element eEnd;
						eEnd.type = QPainterPath::CurveToDataElement;
						eEnd.x = p3.x();
						eEnd.y = p3.y();
						elems.insert(ci + 3, eC1);
						elems.insert(ci + 4, eC2);
						elems.insert(ci + 5, eEnd);

						shape.path = buildPathFromElements(elems);
						structuredDocCache_.shapes[idx] = shape;
						nodeShapeIndex_ = idx;
						nodeShapeStart_ = structuredDocCache_.shapes[idx];
						nodeShapeEdited_ = shape;
						nodeSelectedHandle_ = ci + 2; // new anchor at split point
						nodeSmoothAnchorElements_.clear();
						applyNodeEditedShapeToItem(shape);
						updateNodeHandles();
						nodeEditPendingCommit_ = false;
						auto cb = onShapeEdited;
						QTimer::singleShot(0, [cb, idx, shape]() {
							if (cb) cb(idx, shape, QString("Add Node"));
						});
						event->accept();
						return;
					}
				}
			}
		}
	}
	QGraphicsView::mouseDoubleClickEvent(event);
}

void SvgView::keyPressEvent(QKeyEvent *event) {
	// Rigid group move cancel: Esc restores original positions.
	if (event && event->key() == Qt::Key_Escape && groupMovePending_) {
		if (groupMoving_) {
			for (auto &gm : groupMoveItems_) {
				if (gm.item) gm.item->setPos(gm.startPos);
			}
		}
		cancelGroupMove();
		if (viewport()) viewport()->update();
		event->accept();
		return;
	}
	if (event && event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
		spaceDown_ = true;
		if (!panning_ && !transforming_ && !drawing_ && !measuring_ && !draggingGuide_ && !(tool_ == Tool::EditNodes && nodeDragging_)) {
			viewport()->setCursor(Qt::OpenHandCursor);
		}
		event->accept();
		return;
	}

	// Arrow-key nudge for selected shapes.
	if (structuredMode_ && tool_ == Tool::Select) {
		const int key = event->key();
		if (key == Qt::Key_Left || key == Qt::Key_Right ||
			key == Qt::Key_Up || key == Qt::Key_Down) {

			double step = 1.0; // mm
			if (event->modifiers() & Qt::ShiftModifier) step = 10.0;
			else if (event->modifiers() & Qt::ControlModifier) step = 0.1;

			QPointF delta;
			if (key == Qt::Key_Left)  delta = QPointF(-step, 0);
			if (key == Qt::Key_Right) delta = QPointF(step, 0);
			if (key == Qt::Key_Up)    delta = QPointF(0, -step);
			if (key == Qt::Key_Down)  delta = QPointF(0, step);

			// Collect moves (same pattern as mouseReleaseEvent group move commit).
			QVector<std::tuple<int, QPointF, QPointF>> moves;
			std::function<void(int, QPointF, QPointF)> cb;
			for (auto *item : structuredItems_) {
				if (!item || !item->isSelected()) continue;
				if (!cb) cb = item->onMoved;
				const QPointF before = item->pos();
				const QPointF after = before + delta;
				item->setPos(after);
				moves.push_back({item->shapeIndex(), before, after});
			}
			if (cb && !moves.isEmpty()) {
				QTimer::singleShot(0, [cb, moves]() {
					for (const auto &m : moves) {
						cb(std::get<0>(m), std::get<1>(m), std::get<2>(m));
					}
				});
			}
			event->accept();
			return;
		}
	}

	// Bezier Pen: Enter to finalize (open path), Escape to cancel.
	if (structuredMode_ && tool_ == Tool::BezierPen && !bezierAnchors_.isEmpty()) {
		if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
			finalizeBezierPath(false); // Open path.
			event->accept();
			return;
		}
		if (event->key() == Qt::Key_Escape) {
			clearBezierPreview();
			bezierAnchors_.clear();
			bezierDragging_ = false;
			event->accept();
			return;
		}
		// Backspace to remove last anchor.
		if (event->key() == Qt::Key_Backspace && bezierAnchors_.size() > 0) {
			bezierAnchors_.removeLast();
			QPointF scenePos = mapToScene(mapFromGlobal(QCursor::pos()));
			updateBezierPreview(scenePos);
			event->accept();
			return;
		}
	}
	if (structuredMode_ && tool_ == Tool::EditNodes) {
		if (event->key() == Qt::Key_C) {
			// Toggle smooth/cusp for the selected anchor (Path only).
			if (hasStructuredDocCache_) {
				const QVector<int> sel = selectedShapeIndices();
				if (sel.size() == 1) {
					const int idx = sel[0];
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						const laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
						if (shape.type == laserapp::SvgShapeType::Path && nodeSelectedHandle_ >= 0 && nodeSelectedHandle_ < nodePathElements_.size()) {
							const int ei = nodeSelectedHandle_;
							const auto et = nodePathElements_[ei].type;
							bool isAnchor = (et == QPainterPath::MoveToElement || et == QPainterPath::LineToElement);
							if (!isAnchor && et == QPainterPath::CurveToDataElement) {
								// End anchor of a cubic triplet.
								if (ei >= 2 && nodePathElements_[ei - 2].type == QPainterPath::CurveToElement) {
									isAnchor = true;
								}
							}
							if (isAnchor) {
								if (nodeSmoothAnchorElements_.contains(ei)) {
									nodeSmoothAnchorElements_.remove(ei);
								} else {
									nodeSmoothAnchorElements_.insert(ei);
								}
								updateNodeHandles();
								event->accept();
								return;
							}
						}
					}
				}
			}
		}
		if (event->key() == Qt::Key_B || event->key() == Qt::Key_S) {
			// Convert selected straight segment to cubic Bezier (default handles).
			if (hasStructuredDocCache_) {
				const QVector<int> sel = selectedShapeIndices();
				if (sel.size() == 1) {
					const int idx = sel[0];
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
						if (shape.type == laserapp::SvgShapeType::Path && nodeSelectedHandle_ >= 0) {
							QVector<QPainterPath::Element> elems;
							elems.reserve(shape.path.elementCount());
							for (int i = 0; i < shape.path.elementCount(); ++i) {
								elems.push_back(shape.path.elementAt(i));
							}
							const int ei = nodeSelectedHandle_;
							if (ei >= 0 && ei < elems.size() && elems[ei].type == QPainterPath::LineToElement) {
								QPointF p0;
								if (pathPrevPointBeforeElement(elems, ei, p0)) {
									const QPointF p3(elems[ei].x, elems[ei].y);
									const QPointF c1 = lerpPoint(p0, p3, 1.0 / 3.0);
									const QPointF c2 = lerpPoint(p0, p3, 2.0 / 3.0);

									QPainterPath::Element eC1;
									eC1.type = QPainterPath::CurveToElement;
									eC1.x = c1.x();
									eC1.y = c1.y();
									QPainterPath::Element eC2;
									eC2.type = QPainterPath::CurveToDataElement;
									eC2.x = c2.x();
									eC2.y = c2.y();
									QPainterPath::Element eEnd;
									eEnd.type = QPainterPath::CurveToDataElement;
									eEnd.x = p3.x();
									eEnd.y = p3.y();

									elems[ei] = eC1;
									elems.insert(ei + 1, eC2);
									elems.insert(ei + 2, eEnd);
									shape.path = buildPathFromElements(elems);
									structuredDocCache_.shapes[idx] = shape;
									nodeShapeIndex_ = idx;
									nodeShapeStart_ = structuredDocCache_.shapes[idx];
									nodeShapeEdited_ = shape;
									// Indices shifted by inserting 2 elements — reset smooth set
									// and mark the new curve's anchors as smooth.
									nodeSmoothAnchorElements_.clear();
									const int startAnchor = ei - 1;
									const int endAnchor = ei + 2;
									if (startAnchor >= 0) nodeSmoothAnchorElements_.insert(startAnchor);
									if (endAnchor >= 0) nodeSmoothAnchorElements_.insert(endAnchor);
									nodeSelectedHandle_ = ei + 2; // end anchor of the new cubic
									applyNodeEditedShapeToItem(shape);
									updateNodeHandles();
									nodeEditPendingCommit_ = false;
									auto cb = onShapeEdited;
									QTimer::singleShot(0, [cb, idx, shape]() {
										if (cb) cb(idx, shape, QString("Convert to Curve"));
									});
									event->accept();
									return;
								}
							}
						}
					}
				}
			}
		}
		if (event->key() == Qt::Key_L) {
			// Convert selected cubic segment to straight line.
			if (hasStructuredDocCache_) {
				const QVector<int> sel = selectedShapeIndices();
				if (sel.size() == 1) {
					const int idx = sel[0];
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
						if (shape.type == laserapp::SvgShapeType::Path && nodeSelectedHandle_ >= 0) {
							QVector<QPainterPath::Element> elems;
							elems.reserve(shape.path.elementCount());
							for (int i = 0; i < shape.path.elementCount(); ++i) {
								elems.push_back(shape.path.elementAt(i));
							}
							const int ei = nodeSelectedHandle_;
							if (ei >= 0 && ei < elems.size()) {
								int ci = -1;
								const auto et = elems[ei].type;
								if (et == QPainterPath::CurveToElement) {
									ci = ei;
								} else if (et == QPainterPath::CurveToDataElement) {
									if (ei >= 1 && elems[ei - 1].type == QPainterPath::CurveToElement) {
										ci = ei - 1;
									} else if (ei >= 2 && elems[ei - 2].type == QPainterPath::CurveToElement) {
										ci = ei - 2;
									}
								}
								if (ci >= 0 && ci + 2 < elems.size()) {
									const QPointF p3(elems[ci + 2].x, elems[ci + 2].y);
									elems.removeAt(ci + 2);
									elems.removeAt(ci + 1);
									elems.removeAt(ci);
								QPainterPath::Element line;
								line.type = QPainterPath::LineToElement;
								line.x = p3.x();
								line.y = p3.y();
								elems.insert(ci, line);
								shape.path = buildPathFromElements(elems);
								structuredDocCache_.shapes[idx] = shape;
								nodeShapeIndex_ = idx;
								nodeShapeStart_ = structuredDocCache_.shapes[idx];
								nodeShapeEdited_ = shape;
								nodeSelectedHandle_ = ci;
								nodeSmoothAnchorElements_.clear();
								applyNodeEditedShapeToItem(shape);
								updateNodeHandles();
								nodeEditPendingCommit_ = false;
								auto cb = onShapeEdited;
								QTimer::singleShot(0, [cb, idx, shape]() {
									if (cb) cb(idx, shape, QString("Convert to Line"));
								});
								event->accept();
								return;
							}
							}
						}
					}
				}
			}
		}
		if (event->key() == Qt::Key_F) {
			// Fillet (round) corner nodes with a circular arc.
			if (hasStructuredDocCache_) {
				const QVector<int> sel = selectedShapeIndices();
				if (sel.size() == 1) {
					const int idx = sel[0];
					if (idx >= 0 && idx < static_cast<int>(structuredDocCache_.shapes.size())) {
						laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
						if (shape.type == laserapp::SvgShapeType::Path) {
							QVector<QPainterPath::Element> elems;
							elems.reserve(shape.path.elementCount());
							for (int i = 0; i < shape.path.elementCount(); ++i) {
								elems.push_back(shape.path.elementAt(i));
							}

							if (event->modifiers() & Qt::ControlModifier) {
								// Ctrl+F: fillet ALL sharp corners at once
								QVector<int> sharpAnchors;
								for (int i = 0; i < elems.size(); ++i) {
									const auto &e = elems[i];
									if (e.type == QPainterPath::MoveToElement) continue;
									bool isAnchor = (e.type == QPainterPath::LineToElement) ||
										(e.type == QPainterPath::CurveToDataElement && i >= 2 &&
										 elems[i - 2].type == QPainterPath::CurveToElement);
									if (isAnchor && !nodeSmoothAnchorElements_.contains(i))
										sharpAnchors.append(i);
								}

								int filletCount = 0;
								QSet<int> newSmooth;
								for (int j = sharpAnchors.size() - 1; j >= 0; --j) {
									int anchorEi = sharpAnchors[j];
									QSet<int> tempSmooth;
									int newHandle = -1;
									if (applyFilletToElements(elems, tempSmooth, anchorEi,
										filletRadiusMm_, newHandle)) {
										QSet<int> shifted;
										for (int s : newSmooth)
											shifted.insert(s > anchorEi ? s + 3 : s);
										newSmooth = shifted;
										newSmooth.unite(tempSmooth);
										++filletCount;
									}
								}

								if (filletCount > 0) {
									nodeSmoothAnchorElements_ = newSmooth;
									shape.path = buildPathFromElements(elems);
									structuredDocCache_.shapes[idx] = shape;
									nodeShapeIndex_ = idx;
									nodeShapeStart_ = structuredDocCache_.shapes[idx];
									nodeShapeEdited_ = shape;
									nodeSelectedHandle_ = -1;
									applyNodeEditedShapeToItem(shape);
									updateNodeHandles();
									nodeEditPendingCommit_ = false;
									auto cb = onShapeEdited;
									QTimer::singleShot(0, [cb, idx, shape]() {
										if (cb) cb(idx, shape, QString("Fillet All Corners"));
									});
									event->accept();
									return;
								}
							} else if (nodeSelectedHandle_ >= 0) {
								// If Shift held, enter interactive drag mode instead
								if (event->modifiers() & Qt::ShiftModifier) {
									filletDragging_ = true;
									filletAnchorElement_ = nodeSelectedHandle_;
									// Store anchor scene position for distance calc
									const auto &anch = elems[nodeSelectedHandle_];
									QPointF localPt(anch.x, anch.y);
									QTransform toScene = shape.transform;
									toScene.translate(shape.translate.x(), shape.translate.y());
									filletAnchorScene_ = toScene.map(localPt);
									nodeShapeStart_ = shape;
									nodeShapeEdited_ = shape;
									nodeShapeIndex_ = idx;
									viewport()->setCursor(Qt::CrossCursor);
									event->accept();
									return;
								}
								// Apply fillet immediately at current radius
								int newHandle = -1;
								if (applyFilletToElements(elems, nodeSmoothAnchorElements_,
									nodeSelectedHandle_, filletRadiusMm_, newHandle)) {
									shape.path = buildPathFromElements(elems);
									structuredDocCache_.shapes[idx] = shape;
									nodeShapeIndex_ = idx;
									nodeShapeStart_ = structuredDocCache_.shapes[idx];
									nodeShapeEdited_ = shape;
									nodeSelectedHandle_ = newHandle;
									applyNodeEditedShapeToItem(shape);
									updateNodeHandles();
									nodeEditPendingCommit_ = false;
									auto cb = onShapeEdited;
									QTimer::singleShot(0, [cb, idx, shape]() {
										if (cb) cb(idx, shape, QString("Fillet Corner"));
									});
									event->accept();
									return;
								}
							}
						}
					}
				}
			}
		}
		if (event->key() == Qt::Key_Escape) {
			if (filletDragging_) {
				filletDragging_ = false;
				clearExternalPreview();
				viewport()->unsetCursor();
				event->accept();
				return;
			}
			if (nodeDragging_) {
				endNodeDrag(false);
				event->accept();
				return;
			}
		}
		if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
			if (hasStructuredDocCache_) {
				const QVector<int> sel = selectedShapeIndices();
				if (sel.size() == 1) {
					const int idx = sel[0];
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						laserapp::SvgShape shape = structuredDocCache_.shapes[idx];
						if ((shape.type == laserapp::SvgShapeType::Polyline || shape.type == laserapp::SvgShapeType::Polygon)
							&& nodeSelectedHandle_ >= 0 && nodeSelectedHandle_ < shape.points.size()) {
							const int minPts = (shape.type == laserapp::SvgShapeType::Polygon) ? 3 : 2;
							if (shape.points.size() > minPts) {
								shape.points.removeAt(nodeSelectedHandle_);
								nodeShapeIndex_ = idx;
								nodeShapeStart_ = structuredDocCache_.shapes[idx];
								nodeShapeEdited_ = shape;
								nodeSelectedHandle_ = qMin(nodeSelectedHandle_, shape.points.size() - 1);
								applyNodeEditedShapeToItem(shape);
								updateNodeHandles();
								nodeEditPendingCommit_ = false;
								auto cb = onShapeEdited;
								QTimer::singleShot(0, [cb, idx, shape]() {
									if (cb) cb(idx, shape, QString("Delete Node"));
								});
								event->accept();
								return;
							}
						}
						if (shape.type == laserapp::SvgShapeType::Path && nodeSelectedHandle_ >= 0) {
							QVector<QPainterPath::Element> elems;
							elems.reserve(shape.path.elementCount());
							for (int i = 0; i < shape.path.elementCount(); ++i) {
								elems.push_back(shape.path.elementAt(i));
							}
							if (nodeSelectedHandle_ >= elems.size()) {
								QGraphicsView::keyPressEvent(event);
								return;
							}
							const int ei = nodeSelectedHandle_;
							const auto et = elems[ei].type;
							bool changed = false;
							QString label = QString("Delete Node");
							if (et == QPainterPath::LineToElement) {
								// Heal deletion: if the next segment is a cubic, remove the anchor + that cubic
								// and replace them with a single straight line to the cubic end.
								if (ei + 1 < elems.size() && elems[ei + 1].type == QPainterPath::CurveToElement) {
									if (ei + 3 < elems.size()) {
										const QPointF end(elems[ei + 3].x, elems[ei + 3].y);
										// Remove: current LineTo (ei) + cubic triplet starting at ei+1.
										elems.removeAt(ei + 3);
										elems.removeAt(ei + 2);
										elems.removeAt(ei + 1);
										elems.removeAt(ei);
										QPainterPath::Element line;
										line.type = QPainterPath::LineToElement;
										line.x = end.x();
										line.y = end.y();
										elems.insert(ei, line);
										changed = true;
										label = QString("Heal Node");
									}
								} else {
									elems.removeAt(ei);
									changed = true;
									label = QString("Heal Node");
								}
							} else if (et == QPainterPath::CurveToElement || et == QPainterPath::CurveToDataElement) {
								// v2 refinement: Delete on any cubic handle (control or anchor) "straightens" that cubic.
								int ci = -1;
								if (et == QPainterPath::CurveToElement) {
									ci = ei;
								} else {
									// CurveToDataElement: could be control2 (ci+1) or end anchor (ci+2).
									if (ei >= 1 && elems[ei - 1].type == QPainterPath::CurveToElement) {
										ci = ei - 1;
									} else if (ei >= 2 && elems[ei - 2].type == QPainterPath::CurveToElement) {
										ci = ei - 2;
									}
								}
								if (ci >= 0 && ci + 2 < elems.size()) {
									const QPointF p3(elems[ci + 2].x, elems[ci + 2].y);
									// Remove cubic triplet and replace with a straight line to the same end point.
									elems.removeAt(ci + 2);
									elems.removeAt(ci + 1);
									elems.removeAt(ci);
								QPainterPath::Element line;
								line.type = QPainterPath::LineToElement;
								line.x = p3.x();
								line.y = p3.y();
								elems.insert(ci, line);
								changed = true;
								label = QString("Straighten Curve");
								nodeSelectedHandle_ = ci;
							}
							}
							if (changed) {
								if (elems.isEmpty()) {
									// Path reduced to nothing — remove handles.
									clearNodeHandles();
									QGraphicsView::keyPressEvent(event);
									return;
								}
								shape.path = buildPathFromElements(elems);
								structuredDocCache_.shapes[idx] = shape;
								nodeShapeIndex_ = idx;
								nodeShapeStart_ = structuredDocCache_.shapes[idx];
								nodeShapeEdited_ = shape;
								nodeSelectedHandle_ = qBound(0, nodeSelectedHandle_, elems.size() - 1);
								nodeSmoothAnchorElements_.clear();
								applyNodeEditedShapeToItem(shape);
								updateNodeHandles();
								nodeEditPendingCommit_ = false;
								auto cb = onShapeEdited;
								QTimer::singleShot(0, [cb, idx, shape, label]() {
									if (cb) cb(idx, shape, label);
								});
								event->accept();
								return;
							}
						}
					}
				}
			}
		}
	}
	QGraphicsView::keyPressEvent(event);
}

void SvgView::keyReleaseEvent(QKeyEvent *event) {
	if (event && event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
		spaceDown_ = false;
		if (!panning_) {
			viewport()->unsetCursor();
		}
		event->accept();
		return;
	}
	QGraphicsView::keyReleaseEvent(event);
}

void SvgView::mouseMoveEvent(QMouseEvent *event) {
	// Ignore synthesized mouse events during active touch gesture
	if (touchActive_) {
		event->accept();
		return;
	}
	if (event && panning_) {
		const QPoint now = event->position().toPoint();
		const QPoint delta = now - panLastViewportPos_;
		panLastViewportPos_ = now;
		if (horizontalScrollBar()) horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
		if (verticalScrollBar()) verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
		event->accept();
		return;
	}
	if (event && marqueeSelecting_) {
		const QPoint now = event->position().toPoint();
		const QRect r = QRect(marqueeStartViewportPos_, now).normalized();
		if (marqueeRubberBand_) {
			marqueeRubberBand_->setGeometry(r);
		}
		event->accept();
		return;
	}
	if (event && groupMovePending_) {
		if (!(event->buttons().testFlag(Qt::LeftButton))) {
			cancelGroupMove();
			return;
		}
		const QPoint nowVp = event->position().toPoint();
		const int dist = (nowVp - groupMovePressViewportPos_).manhattanLength();
		if (!groupMoving_) {
			if (dist < QApplication::startDragDistance()) {
				event->accept();
				return;
			}
			groupMoving_ = true;
			for (auto &gm : groupMoveItems_) {
				if (gm.item) gm.item->setSnapSuspended(true);
			}
		}
		const QPointF scenePos = mapToScene(nowVp);
		const QPointF desiredDelta = scenePos - groupMovePressScene_;

		// Check modifier keys for snap behaviour.
		const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
		if (mods.testFlag(Qt::AltModifier)) {
			// Alt disables all snapping.
			for (auto &gm : groupMoveItems_) {
				if (gm.item) gm.item->setPos(gm.startPos + desiredDelta);
			}
			viewport()->update();
			event->accept();
			return;
		}

		const qreal unitsPerPx = sceneUnitsPerPixel();
		const qreal snapDist = std::max(snapDistanceMm_, 6.0 * unitsPerPx);
		const qreal step = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
		const bool allowPointToPoint = !mods.testFlag(Qt::ShiftModifier);
		const bool allowObjectSnap = !mods.testFlag(Qt::ControlModifier);

		QPointF finalDelta = desiredDelta;
		bool snappedXObj = false;
		bool snappedYObj = false;

		// Proposed bounding rect of all moving items.
		const QRectF proposed = groupMoveStartBounds_.translated(desiredDelta);

		// --- Object snapping (full edge + point-to-point) ---
		if (snapToObjectsEnabled_ && allowObjectSnap && snapDist > 0.0) {
			// 1) Point-to-point: every snap-point of the moving group vs every snap-point of targets.
			qreal bestPtDist = std::numeric_limits<qreal>::infinity();
			QPointF bestPtDelta(0, 0);
			if (allowPointToPoint) {
				for (const QPointF &sp : groupMoveStartSnapPoints_) {
					const QPointF pp = sp + desiredDelta;
					for (const auto *it : structuredItems_) {
						if (!it || it->isSelected()) continue;
						const QRectF r = it->sceneBoundingRect();
						if (!r.isValid() || r.isEmpty()) continue;
						if (!r.adjusted(-snapDist, -snapDist, snapDist, snapDist).contains(pp)) continue;
						const QVector<QPointF> tpts = it->snapPointsScene();
						for (const QPointF &tp : tpts) {
							const qreal d = QLineF(pp, tp).length();
							if (d <= snapDist && d < bestPtDist) {
								bestPtDist = d;
								bestPtDelta = tp - pp;
							}
						}
					}
				}
			}
			if (bestPtDist <= snapDist) {
				finalDelta += bestPtDelta;
				snappedXObj = true;
				snappedYObj = true;
			} else {
				// 2) Edge/axis alignment: check all edges of moving group vs all edges of targets.
				qreal bestDx = 0, bestAbsDx = std::numeric_limits<qreal>::infinity();
				qreal bestDy = 0, bestAbsDy = std::numeric_limits<qreal>::infinity();
				const qreal myXs[] = { proposed.left(), proposed.center().x(), proposed.right() };
				const qreal myYs[] = { proposed.top(), proposed.center().y(), proposed.bottom() };
				for (const auto *it : structuredItems_) {
					if (!it || it->isSelected()) continue;
					const QRectF r = it->sceneBoundingRect();
					if (!r.isValid() || r.isEmpty()) continue;
					const qreal oXs[] = { r.left(), r.center().x(), r.right() };
					const qreal oYs[] = { r.top(), r.center().y(), r.bottom() };
					for (qreal mx : myXs) {
						for (qreal ox : oXs) {
							const qreal dx = ox - mx;
							const qreal adx = std::abs(dx);
							if (adx <= snapDist && adx < bestAbsDx) {
								bestAbsDx = adx;
								bestDx = dx;
							}
						}
					}
					for (qreal my : myYs) {
						for (qreal oy : oYs) {
							const qreal dy = oy - my;
							const qreal ady = std::abs(dy);
							if (ady <= snapDist && ady < bestAbsDy) {
								bestAbsDy = ady;
								bestDy = dy;
							}
						}
					}
				}
				if (bestAbsDx <= snapDist) { finalDelta.rx() += bestDx; snappedXObj = true; }
				if (bestAbsDy <= snapDist) { finalDelta.ry() += bestDy; snappedYObj = true; }
			}
		}

		// --- Grid snapping (check all edges/center, pick closest) ---
		if (snapEnabled_) {
			static bool gridSnapLogged = false;
			if (!gridSnapLogged) {
				qDebug() << "[GridSnap] ACTIVE step=" << step
						 << "snapDist=" << snapDist
						 << "gridStep_=" << gridStep_
						 << "bounds=" << groupMoveStartBounds_;
				gridSnapLogged = true;
			}
			const QRectF gridProposed = groupMoveStartBounds_.translated(finalDelta);
			if (!snappedXObj) {
				const qreal xs[] = { gridProposed.left(), gridProposed.center().x(), gridProposed.right() };
				qreal bestGDx = 0, bestGAbsDx = std::numeric_limits<qreal>::infinity();
				for (qreal x : xs) {
					const qreal gx = qRound(x / step) * step;
					const qreal dx = gx - x;
					const qreal adx = std::abs(dx);
					if (adx < bestGAbsDx) { bestGAbsDx = adx; bestGDx = dx; }
				}
				// Always snap to grid when grid snap is enabled (no distance threshold).
				finalDelta.rx() += bestGDx;
			}
			if (!snappedYObj) {
				const qreal ys[] = { gridProposed.top(), gridProposed.center().y(), gridProposed.bottom() };
				qreal bestGDy = 0, bestGAbsDy = std::numeric_limits<qreal>::infinity();
				for (qreal y : ys) {
					const qreal gy = qRound(y / step) * step;
					const qreal dy = gy - y;
					const qreal ady = std::abs(dy);
					if (ady < bestGAbsDy) { bestGAbsDy = ady; bestGDy = dy; }
				}
				// Always snap to grid when grid snap is enabled (no distance threshold).
				finalDelta.ry() += bestGDy;
			}
		}

		for (auto &gm : groupMoveItems_) {
			if (gm.item) gm.item->setPos(gm.startPos + finalDelta);
		}
		viewport()->update();
		event->accept();
		return;
	}

	const bool isLeftDrag = (event->buttons().testFlag(Qt::LeftButton));
	const bool shouldInvalidateOverlay = structuredMode_
		&& tool_ == Tool::Select
		&& isLeftDrag
		&& !transforming_
		&& !drawing_
		&& !measuring_
		&& !draggingGuide_
		&& !(tool_ == Tool::EditNodes && nodeDragging_);
	const QRect overlayBefore = shouldInvalidateOverlay ? selectionOverlayViewportRect() : QRect();

	if (tool_ == Tool::EditNodes && filletDragging_) {
		const QPointF scenePos = mapToScene(event->position().toPoint());
		const double dist = QLineF(filletAnchorScene_, scenePos).length();
		filletRadiusMm_ = qMax(0.1, dist);
		if (onFilletRadiusPreview) onFilletRadiusPreview(filletRadiusMm_);

		// Live preview: apply fillet to a copy and show via external preview
		if (nodeShapeIndex_ >= 0 && nodeShapeIndex_ < static_cast<int>(structuredDocCache_.shapes.size())) {
			const auto &shape = nodeShapeStart_;
			QVector<QPainterPath::Element> previewElems;
			previewElems.reserve(shape.path.elementCount());
			for (int i = 0; i < shape.path.elementCount(); ++i)
				previewElems.push_back(shape.path.elementAt(i));
			QSet<int> previewSmooth = nodeSmoothAnchorElements_;
			int dummy = -1;
			if (applyFilletToElements(previewElems, previewSmooth, filletAnchorElement_, filletRadiusMm_, dummy)) {
				QPainterPath previewPath = buildPathFromElements(previewElems);
				QTransform toScene = shape.transform;
				toScene.translate(shape.translate.x(), shape.translate.y());
				setExternalPreviewPath(toScene.map(previewPath), QColor(0, 200, 220, 180));
			}
		}
		event->accept();
		return;
	}
	if (tool_ == Tool::EditNodes && nodeDragging_) {
		updateNodeDrag(mapToScene(event->position().toPoint()));
		event->accept();
		return;
	}
	if (draggingGuide_) {
		const QPointF scenePos = mapToScene(event->position().toPoint());
		qreal v = dragGuideVertical_ ? scenePos.x() : scenePos.y();
		if (gridEnabled_) {
			const qreal step = (gridStep_ > 0) ? gridStep_ : kDefaultGridStep;
			v = qRound(v / step) * step;
		}
		if (dragGuideVertical_) {
			if (dragGuideIndex_ >= 0 && dragGuideIndex_ < vGuides_.size()) {
				vGuides_[dragGuideIndex_] = v;
			}
		} else {
			if (dragGuideIndex_ >= 0 && dragGuideIndex_ < hGuides_.size()) {
				hGuides_[dragGuideIndex_] = v;
			}
		}
		viewport()->update();
		event->accept();
		return;
	}
	if (tool_ == Tool::Measure && measuring_) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);
		const QLineF ln(measureStartScene_, scenePos);
		if (measureLine_) {
			measureLine_->setLine(ln);
		}
		const double dx = ln.dx();
		const double dy = ln.dy();
		const double d = std::hypot(dx, dy);
		constexpr double kRadToDeg = 57.29577951308232;
		const double ang = std::atan2(dy, dx) * kRadToDeg;
		if (measureText_) {
			measureText_->setText(
				QString::number(d, 'f', 3) + " mm  dx " + QString::number(dx, 'f', 3) +
				"  dy " + QString::number(dy, 'f', 3) + "  a " + QString::number(ang, 'f', 1) + " deg");
			const qreal off = 10.0 * sceneUnitsPerPixel();
			const QPointF mid = (measureStartScene_ + scenePos) * 0.5;
			measureText_->setPos(mid + QPointF(off, off));
		}
		if (onMeasureDistanceChanged) onMeasureDistanceChanged(d);
		event->accept();
		return;
	}
	if (transforming_) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		// Don't snap during resize/rotate - it causes jumping. Snapping should only apply to final result.
		if (false /* debugTransformLog removed */) {
			qDebug() << "[TransformDebug] MouseMove" << "vp" << event->position().toPoint()
					 << "scene" << scenePos
					 << "mode" << static_cast<int>(transformMode_)
					 << "handle" << static_cast<int>(activeHandle_)
					 << "anchor" << transformAnchorScene_;
		}
		updateTransformPreview(scenePos, event->modifiers());
		event->accept();
		return;
	}
	if (drawing_) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		// Apply snapping during drawing for shape tools. (Leave Pencil unsnapped for smoother freehand.)
		if (tool_ != Tool::Pencil) {
			scenePos = snapScenePoint(scenePos);
		}
		lastScene_ = scenePos;
		updateDrawPreview(scenePos, event->modifiers());
		event->accept();
		return;
	}
	// Bezier Pen: update control handles while dragging.
	if (tool_ == Tool::BezierPen && bezierDragging_ && !bezierAnchors_.isEmpty()) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);
		// Update the last anchor's control handles based on drag distance.
		BezierAnchor &last = bezierAnchors_.last();
		const QPointF delta = scenePos - bezierDragStart_;
		last.handleOut = delta;
		last.handleIn = -delta; // Symmetric for smooth curves.
		updateBezierPreview(scenePos);
		event->accept();
		return;
	}
	// Bezier Pen: show preview line when not dragging.
	if (tool_ == Tool::BezierPen && !bezierAnchors_.isEmpty()) {
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);
		updateBezierPreview(scenePos);
	}
	if (structuredMode_ && tool_ == Tool::Select) {
		QRectF bounds;
		if (selectionShapeBounds(bounds)) {
			const QPointF scenePos = mapToScene(event->position().toPoint());
			const TransformHandle h = hitTestHandle(scenePos, bounds);
			viewport()->setCursor(cursorForHandle(h));
		} else {
			viewport()->unsetCursor();
		}
	}
	QGraphicsView::mouseMoveEvent(event);

	if (shouldInvalidateOverlay) {
		const QRect overlayAfter = selectionOverlayViewportRect();
		const QRect dirty = overlayBefore.isNull() ? overlayAfter : (overlayAfter.isNull() ? overlayBefore : overlayBefore.united(overlayAfter));
		if (!dirty.isNull()) {
			viewport()->update(dirty);
		}
	}
}

void SvgView::mouseReleaseEvent(QMouseEvent *event) {
	// Ignore synthesized mouse events during active touch gesture
	if (touchActive_) {
		event->accept();
		return;
	}
	if (event && groupMovePending_ && event->button() == Qt::LeftButton) {
		QVector<std::tuple<int, QPointF, QPointF>> moves;
		moves.reserve(groupMoveItems_.size());
		std::function<void(int, QPointF, QPointF)> cb;
		for (auto &gm : groupMoveItems_) {
			if (!gm.item) continue;
			gm.item->setSnapSuspended(false);
			if (!cb) cb = gm.item->onMoved;
			const QPointF after = gm.item->pos();
			if (after != gm.startPos) {
				moves.push_back({gm.shapeIndex, gm.startPos, after});
			}
		}
		const bool didMove = groupMoving_;
		groupMovePending_ = false;
		groupMoving_ = false;
		groupMoveItems_.clear();
		if (didMove && cb && !moves.isEmpty()) {
			QTimer::singleShot(0, [cb, moves]() {
				for (const auto &m : moves) {
					cb(std::get<0>(m), std::get<1>(m), std::get<2>(m));
				}
			});
		}
		event->accept();
		return;
	}
	if (event && panning_ && (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && panningFromSpace_))) {
		panning_ = false;
		panningFromSpace_ = false;
		if (spaceDown_) {
			viewport()->setCursor(Qt::OpenHandCursor);
		} else {
			viewport()->unsetCursor();
		}
		event->accept();
		return;
	}
	if (event && marqueeSelecting_ && event->button() == Qt::LeftButton) {
		marqueeSelecting_ = false;
		if (marqueeRubberBand_) {
			marqueeRubberBand_->hide();
		}
		const QPoint endPos = event->position().toPoint();
		const QRect vpRect = QRect(marqueeStartViewportPos_, endPos).normalized();
		const int kClickThresholdPx = 3;
		if (vpRect.width() < kClickThresholdPx && vpRect.height() < kClickThresholdPx) {
			// Treat as click on empty space: Replace clears (already cleared on press), add/subtract does nothing.
			event->accept();
			return;
		}

		auto opFromMods = [](Qt::KeyboardModifiers mods) -> MarqueeOp {
			if (mods & Qt::AltModifier) return MarqueeOp::Subtract;
			if (mods & Qt::ControlModifier) return MarqueeOp::Add;
			if (mods & Qt::ShiftModifier) return MarqueeOp::Add;
			return MarqueeOp::Replace;
		};
		const MarqueeOp op = opFromMods(event->modifiers());

		// Convert viewport rect to scene polygon, then select items intersecting that area.
		QPolygonF poly;
		poly << mapToScene(vpRect.topLeft())
			 << mapToScene(vpRect.topRight())
			 << mapToScene(vpRect.bottomRight())
			 << mapToScene(vpRect.bottomLeft());
		QPainterPath area;
		area.addPolygon(poly);

		QSet<QGraphicsItem *> hitSet;
		const QList<QGraphicsItem *> hits = scene_.items(area, Qt::IntersectsItemShape, Qt::DescendingOrder, QTransform());
		for (QGraphicsItem *it : hits) {
			if (!it) continue;
			if (!(it->flags() & QGraphicsItem::ItemIsSelectable)) continue;
			hitSet.insert(it);
		}

		QSet<QGraphicsItem *> result = marqueeInitialSelection_;
		switch (op) {
			case MarqueeOp::Replace:
				result = hitSet;
				break;
			case MarqueeOp::Add:
				result.unite(hitSet);
				break;
			case MarqueeOp::Subtract:
				result.subtract(hitSet);
				break;
		}
		scene_.clearSelection();
		for (QGraphicsItem *it : result) {
			if (it) it->setSelected(true);
		}

		event->accept();
		return;
	}

	if (tool_ == Tool::EditNodes && filletDragging_ && event->button() == Qt::LeftButton) {
		filletDragging_ = false;
		clearExternalPreview();
		viewport()->unsetCursor();
		// Commit the fillet at the current radius
		if (nodeShapeIndex_ >= 0 && nodeShapeIndex_ < static_cast<int>(structuredDocCache_.shapes.size())) {
			laserapp::SvgShape shape = nodeShapeStart_;
			QVector<QPainterPath::Element> elems;
			elems.reserve(shape.path.elementCount());
			for (int i = 0; i < shape.path.elementCount(); ++i)
				elems.push_back(shape.path.elementAt(i));
			int newHandle = -1;
			if (applyFilletToElements(elems, nodeSmoothAnchorElements_,
				filletAnchorElement_, filletRadiusMm_, newHandle)) {
				shape.path = buildPathFromElements(elems);
				const int idx = nodeShapeIndex_;
				structuredDocCache_.shapes[idx] = shape;
				nodeShapeStart_ = structuredDocCache_.shapes[idx];
				nodeShapeEdited_ = shape;
				nodeSelectedHandle_ = newHandle;
				applyNodeEditedShapeToItem(shape);
				updateNodeHandles();
				nodeEditPendingCommit_ = false;
				auto cb = onShapeEdited;
				QTimer::singleShot(0, [cb, idx, shape]() {
					if (cb) cb(idx, shape, QString("Fillet Corner"));
				});
			}
		}
		event->accept();
		return;
	}
	if (tool_ == Tool::EditNodes && nodeDragging_ && event->button() == Qt::LeftButton) {
		endNodeDrag(true);
		event->accept();
		return;
	}
	if (draggingGuide_ && event->button() == Qt::LeftButton) {
		draggingGuide_ = false;
		dragGuideIndex_ = -1;
		event->accept();
		return;
	}
	if (tool_ == Tool::Measure && measuring_ && event->button() == Qt::LeftButton) {
		measuring_ = false;
		event->accept();
		return;
	}
	if (transforming_ && event->button() == Qt::LeftButton) {
		if (false /* debugTransformLog removed */) {
			qDebug() << "[TransformDebug] MouseRelease" << "vp" << event->position().toPoint()
					 << "scene" << mapToScene(event->position().toPoint())
					 << "mode" << static_cast<int>(transformMode_)
					 << "handle" << static_cast<int>(activeHandle_)
					 << "delta" << transformDelta_;
		}
		endTransform(true);
		event->accept();
		return;
	}
	if (drawing_ && event->button() == Qt::LeftButton) {
		drawing_ = false;
		finalizeShape(lastScene_, event->modifiers());
		cancelDrawing();
		event->accept();
		return;
	}
	// Bezier Pen: release ends the current drag (control handle adjustment) but doesn't finalize the path.
	if (tool_ == Tool::BezierPen && bezierDragging_ && event->button() == Qt::LeftButton) {
		bezierDragging_ = false;
		// Update preview to show tentative line to cursor.
		QPointF scenePos = mapToScene(event->position().toPoint());
		scenePos = snapScenePoint(scenePos);
		updateBezierPreview(scenePos);
		event->accept();
		return;
	}
	QGraphicsView::mouseReleaseEvent(event);
}

void SvgView::wheelEvent(QWheelEvent *event) {
	// In Crop tool, let items handle the wheel first (crop zoom). If nothing handles it, fall back to view zoom.
	if (tool_ == Tool::Crop && structuredMode_) {
		QGraphicsView::wheelEvent(event);
		if (event->isAccepted()) {
			return;
		}
	}
	const QPoint angleDelta = event->angleDelta();
	if (angleDelta.y() != 0) {
		const double factor = angleDelta.y() > 0 ? 1.15 : (1.0 / 1.15);
		// Zoom to cursor (keep scene point under mouse stable).
		const QPoint vp = event->position().toPoint();
		const QPointF sceneBefore = mapToScene(vp);
		scale(factor, factor);
		const QPointF sceneAfter = mapToScene(vp);
		const QPointF delta = sceneAfter - sceneBefore;
		translate(delta.x(), delta.y());
		if (onViewTransformChanged) onViewTransformChanged();
		if (tool_ == Tool::EditNodes && structuredMode_) {
			updateNodeHandles();
		}
		event->accept();
		return;
	}
	QGraphicsView::wheelEvent(event);
}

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
