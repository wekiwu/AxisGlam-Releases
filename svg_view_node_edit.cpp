// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "main_helpers.h"
#include "svg_view_internal.h"
#include <QGraphicsItem>
#include <QPainterPath>
#include <QTransform>
#include <cmath>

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

bool pointToSegmentDistance(const QPointF &p, const QPointF &a, const QPointF &b, double &outDist, double &outT) {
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

void splitCubic(const QPointF &p0,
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

// Fillet helpers, shape conversion, and buildPathFromElements are in svg_view_fillet.cpp.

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

void SvgView::rebuildNodePreview() {
	// v2 behavior updates the actual shape item live; no separate preview.
	clearExternalPreview();
}

void SvgView::updateNodeHandles() {
	// Guard against re-entry.  flushPendingNodeCommit() can fire
	// onShapeEdited synchronously → undo push → showStructured →
	// clearStructured → selectionChanged → updateNodeHandles (re-entry).
	// Without this guard the inner call would operate on partially-cleared
	// state, causing stale pointer dereferences.
	if (updatingNodeHandles_ || nodeDragging_) {
		return;
	}
	struct ReentryGuard {
		bool &flag;
		ReentryGuard(bool &f) : flag(f) { flag = true; }
		~ReentryGuard() { flag = false; }
	};
	ReentryGuard guard(updatingNodeHandles_);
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
				   // Explicit status bar error feedback
				   if (parentWidget()) {
					   QWidget *pw = parentWidget();
					   QMainWindow *mw = qobject_cast<QMainWindow *>(pw);
					   if (mw && mw->statusBar()) {
						   mw->statusBar()->showMessage(QStringLiteral("Cannot convert shape to editable path. Node editing unavailable for this object."), 5000);
					   }
				   }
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

	// Notify about the current selected handle type for status bar feedback.
	if (onNodeHandleSelected) {
		if (nodeSelectedHandle_ < 0) {
			onNodeHandleSelected(-1, false, false);
		} else {
			bool isAnchor = true;
			bool isSmooth = false;
			if (!nodePathElements_.isEmpty() && nodeSelectedHandle_ < nodePathElements_.size()) {
				const auto &e = nodePathElements_[nodeSelectedHandle_];
				if (e.type == QPainterPath::CurveToElement) {
					isAnchor = false; // First bezier control point.
				} else if (e.type == QPainterPath::CurveToDataElement) {
					// End anchor of cubic triplet iff [idx-2] is CurveToElement.
					if (nodeSelectedHandle_ >= 2
						&& nodePathElements_[nodeSelectedHandle_ - 2].type == QPainterPath::CurveToElement) {
						isAnchor = true; // End anchor.
					} else {
						isAnchor = false; // Second control point.
					}
				}
				if (isAnchor)
					isSmooth = nodeSmoothAnchorElements_.contains(nodeSelectedHandle_);
			}
			onNodeHandleSelected(nodeSelectedHandle_, isAnchor, isSmooth);
		}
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

