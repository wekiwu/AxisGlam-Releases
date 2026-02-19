#pragma once

#include "svg_structured.h"

#include <QtCore/QPointF>
#include <QtCore/QList>
#include <QtCore/QVector>
#include <QtCore/QtMath>
#include <QtGui/QBrush>
#include <QtGui/QPainter>
#include <QtGui/QImage>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtCore/QTimer>
#include <QtWidgets/QMenu>
#include <QtWidgets/QGraphicsSceneContextMenuEvent>
#include <QtWidgets/QGraphicsSceneHoverEvent>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QMessageBox>
#include <QtCore/QStringView>
#include <QtWidgets/QGraphicsObject>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtWidgets/QGraphicsLineItem>
#include <QtWidgets/QGraphicsView>
#include <QtWidgets/QGraphicsSceneMouseEvent>
#include <QtWidgets/QApplication>
#include <QtCore/QThread>
#include "raster_toolchain.h"
#include "image_split_preview.h"
#include "data_uri_utils.h"
#include <QtWidgets/QGraphicsPathItem>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <atomic>

// Helper defined in svg_view.cpp — provide a forward declaration so image items
// can call the same auto-clear algorithm without creating include cycles.
QImage autoClearBackground(QImage img);

namespace laserapp {

class ImageItem;

class IndexedItemBase : public QGraphicsObject {
public:
	explicit IndexedItemBase(int shapeIndex)
		: shapeIndex_(shapeIndex) {
		setFlags(QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
		setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
		setCacheMode(QGraphicsItem::NoCache);
	}

	~IndexedItemBase() override {
		// Clean up dynamically created snap guide lines to prevent scene item leaks
		if (snapGuideV_) {
			if (auto *sc = scene()) {
				sc->removeItem(snapGuideV_);
			}
			delete snapGuideV_;
			snapGuideV_ = nullptr;
		}
		if (snapGuideH_) {
			if (auto *sc = scene()) {
				sc->removeItem(snapGuideH_);
			}
			delete snapGuideH_;
			snapGuideH_ = nullptr;
		}
	}

	int shapeIndex() const { return shapeIndex_; }

	void setSnapEnabled(bool enabled) { snapGridEnabled_ = enabled; }
	void setSnapToObjectsEnabled(bool enabled) { snapToObjectsEnabled_ = enabled; }
	void setSnapDistance(qreal distSceneUnits) { snapDistance_ = distSceneUnits; }
	void setGridStep(qreal step) { gridStep_ = step; }
	void setSnapSuspended(bool suspended) {
		snapSuspended_ = suspended;
		if (suspended) {
			clearSnapGuideLines();
			if (snapDiagnosticsEnabled_) {
				snapDiagValid_ = false;
			}
		}
	}
	void setSnapDiagnosticsEnabled(bool enabled) {
		snapDiagnosticsEnabled_ = enabled;
		if (!enabled) {
			snapDiagValid_ = false;
		}
	}

	bool isDragging() const { return dragging_; }
	bool hasSnapDiagnostics() const { return snapDiagValid_; }
	QPointF snapDiagIn() const { return snapDiagIn_; }
	QPointF snapDiagOut() const { return snapDiagOut_; }
	bool snapDiagPointObj() const { return snapDiagPointObj_; }
	bool snapDiagXObj() const { return snapDiagXObj_; }
	bool snapDiagYObj() const { return snapDiagYObj_; }
	bool snapDiagXGrid() const { return snapDiagXGrid_; }
	bool snapDiagYGrid() const { return snapDiagYGrid_; }

	QVector<QPointF> snapPointsScene() const {
		QVector<QPointF> local;
		appendSnapPointsLocal(local);
		QVector<QPointF> out;
		out.reserve(local.size());
		for (const QPointF &p : local) {
			out.push_back(mapToScene(p));
		}
		return out;
	}

	std::function<void(int, QPointF, QPointF)> onMoved;

protected:
	void setSnapGuideLines(const std::optional<qreal> &xScene, const std::optional<qreal> &yScene) {
		QGraphicsScene *sc = scene();
		if (!sc) {
			return;
		}
		const QRectF r = sc->sceneRect();
		auto ensureLine = [&](QGraphicsLineItem *&line) {
			if (line) return;
			line = new QGraphicsLineItem();
			QPen pen(QColor(0, 200, 220, 180));
			pen.setCosmetic(true);
			pen.setWidthF(1.0);
			line->setPen(pen);
			line->setZValue(1e9);
			line->setAcceptedMouseButtons(Qt::NoButton);
			line->setFlag(QGraphicsItem::ItemIsSelectable, false);
			sc->addItem(line);
		};

		if (xScene.has_value()) {
			ensureLine(snapGuideV_);
			snapGuideV_->setLine(QLineF(QPointF(*xScene, r.top()), QPointF(*xScene, r.bottom())));
			snapGuideV_->setVisible(true);
		} else if (snapGuideV_) {
			snapGuideV_->setVisible(false);
		}

		if (yScene.has_value()) {
			ensureLine(snapGuideH_);
			snapGuideH_->setLine(QLineF(QPointF(r.left(), *yScene), QPointF(r.right(), *yScene)));
			snapGuideH_->setVisible(true);
		} else if (snapGuideH_) {
			snapGuideH_->setVisible(false);
		}
	}

	void clearSnapGuideLines() {
		if (snapGuideV_) snapGuideV_->setVisible(false);
		if (snapGuideH_) snapGuideH_->setVisible(false);
	}

	QVector<QPointF> snapPointsLocal() const {
		QVector<QPointF> local;
		appendSnapPointsLocal(local);
		return local;
	}

	virtual void appendSnapPointsLocal(QVector<QPointF> &outLocal) const {
		const QRectF r = shape().boundingRect();
		if (!r.isValid() || r.isEmpty()) {
			return;
		}
		outLocal.push_back(r.topLeft());
		outLocal.push_back(r.topRight());
		outLocal.push_back(r.bottomLeft());
		outLocal.push_back(r.bottomRight());
		outLocal.push_back(QPointF(r.center().x(), r.top()));
		outLocal.push_back(QPointF(r.center().x(), r.bottom()));
		outLocal.push_back(QPointF(r.left(), r.center().y()));
		outLocal.push_back(QPointF(r.right(), r.center().y()));
		outLocal.push_back(r.center());
	}

	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override {
		if (change == QGraphicsItem::ItemPositionChange && (snapGridEnabled_ || snapToObjectsEnabled_)) {
			if (snapSuspended_) {
				return value;
			}
			// Allow temporarily disabling snapping while dragging (common CAD behavior).
			const Qt::KeyboardModifiers mods = QGuiApplication::keyboardModifiers();
			if (mods.testFlag(Qt::AltModifier)) {
				clearSnapGuideLines();
				if (snapDiagnosticsEnabled_) {
					snapDiagValid_ = false;
				}
				return value;
			}
			const bool allowPointToPointSnap = !mods.testFlag(Qt::ShiftModifier);
			bool allowObjectSnap = !mods.testFlag(Qt::ControlModifier);
			const QPointF desired = value.toPointF();
			QPointF out = desired;
			const qreal dist = std::max(snapDistance_, 6.0 * sceneUnitsPerPixel());

			bool snappedPointObj = false;
			bool snappedXObj = false;
			bool snappedYObj = false;
			bool snappedXGrid = false;
			bool snappedYGrid = false;

			std::optional<qreal> guideX;
			std::optional<qreal> guideY;
			const QGraphicsScene *sc = scene();
			// Group move: object snapping can cause wobble since each item snaps independently.
			if (allowObjectSnap && dragging_ && isSelected() && sc && sc->selectedItems().size() > 1) {
				allowObjectSnap = false;
			}
			if (snapToObjectsEnabled_ && allowObjectSnap && dist > 0.0) {
				if (sc) {
					// Estimate our bounds at the proposed new position.
					const QRectF currentRect = sceneBoundingRect();
					const QPointF delta = desired - pos();
					const QRectF myRect = currentRect.translated(delta);
					const QRectF myInflated = myRect.adjusted(-dist, -dist, dist, dist);

					// 1) Point-to-point snapping (vertex/corner/center).
					QPointF bestPointDelta(0, 0);
					qreal bestAbsPoint = std::numeric_limits<qreal>::infinity();
					QPointF bestPointTarget(0, 0);

					QVector<QPointF> myPoints;
					if (dragging_ && hasDragSnapAnchor_) {
						myPoints.reserve(1);
						myPoints.push_back(mapToScene(dragSnapAnchorLocal_) + delta);
					} else {
						myPoints = snapPointsScene();
						for (QPointF &p : myPoints) {
							p += delta;
						}
					}

					qreal bestDx = 0.0;
					qreal bestDy = 0.0;
					qreal bestAbsDx = std::numeric_limits<qreal>::infinity();
					qreal bestAbsDy = std::numeric_limits<qreal>::infinity();
					qreal bestGuideX = 0.0;
					qreal bestGuideY = 0.0;

					const QList<QGraphicsItem *> items = sc->items(myInflated, Qt::IntersectsItemBoundingRect, Qt::AscendingOrder, QTransform());
					for (QGraphicsItem *it : items) {
						if (!it || it == this) {
							continue;
						}
						auto *other = dynamic_cast<const IndexedItemBase *>(it);
						if (!other) {
							continue;
						}
						// Avoid snapping to other moving/selected items.
						if (it->isSelected()) {
							continue;
						}
						const QRectF otherRect = it->sceneBoundingRect();
						if (!otherRect.isValid() || otherRect.isEmpty()) {
							continue;
						}
						if (!myInflated.intersects(otherRect.adjusted(-dist, -dist, dist, dist))) {
							continue;
						}

						if (allowPointToPointSnap) {
							const QVector<QPointF> otherPoints = other->snapPointsScene();
							for (const QPointF &mp : myPoints) {
								for (const QPointF &op : otherPoints) {
									const QPointF d = op - mp;
									const qreal ad = std::hypot(d.x(), d.y());
										if (ad <= dist && ad < bestAbsPoint) {
									bestAbsPoint = ad;
									bestPointDelta = d;
										bestPointTarget = op;
									}
								}
							}
						}

						const qreal myL = myRect.left();
						const qreal myR = myRect.right();
						const qreal myCX = myRect.center().x();
						const qreal oL = otherRect.left();
						const qreal oR = otherRect.right();
						const qreal oCX = otherRect.center().x();

						const struct DxCand { qreal dx; qreal guide; } dxCandidates[] = {
							{oL - myL, oL},
							{oR - myR, oR},
							{oCX - myCX, oCX},
						};
						for (const auto &cand : dxCandidates) {
							const qreal dx = cand.dx;
							const qreal adx = std::abs(dx);
							if (adx <= dist && adx < bestAbsDx) {
								bestAbsDx = adx;
								bestDx = dx;
								bestGuideX = cand.guide;
							}
						}

						const qreal myT = myRect.top();
						const qreal myB = myRect.bottom();
						const qreal myCY = myRect.center().y();
						const qreal oT = otherRect.top();
						const qreal oB = otherRect.bottom();
						const qreal oCY = otherRect.center().y();

						const struct DyCand { qreal dy; qreal guide; } dyCandidates[] = {
							{oT - myT, oT},
							{oB - myB, oB},
							{oCY - myCY, oCY},
						};
						for (const auto &cand : dyCandidates) {
							const qreal dy = cand.dy;
							const qreal ady = std::abs(dy);
							if (ady <= dist && ady < bestAbsDy) {
								bestAbsDy = ady;
								bestDy = dy;
								bestGuideY = cand.guide;
							}
						}
					}

					if (bestAbsPoint <= dist) {
						out += bestPointDelta;
						snappedPointObj = true;
						snappedXObj = true;
						snappedYObj = true;
						guideX = bestPointTarget.x();
						guideY = bestPointTarget.y();
					} else {
					if (bestAbsDx <= dist) {
						out.setX(out.x() + bestDx);
						snappedXObj = true;
						guideX = bestGuideX;
					}
					if (bestAbsDy <= dist) {
						out.setY(out.y() + bestDy);
						snappedYObj = true;
						guideY = bestGuideY;
					}
					}
				}
			}

			if (dragging_ && snapToObjectsEnabled_) {
				setSnapGuideLines(guideX, guideY);
			} else {
				clearSnapGuideLines();
			}

			if (snapGridEnabled_) {
				const qreal step = (gridStep_ > 0) ? gridStep_ : 1.0;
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
				snapDiagIn_ = desired;
				snapDiagOut_ = out;
				snapDiagPointObj_ = snappedPointObj;
				snapDiagXObj_ = snappedXObj;
				snapDiagYObj_ = snappedYObj;
				snapDiagXGrid_ = snappedXGrid;
				snapDiagYGrid_ = snappedYGrid;
				if (dragging_) {
					if (auto *sc = scene()) {
						const auto views = sc->views();
						for (QGraphicsView *v : views) {
							if (v && v->viewport()) {
								v->viewport()->update();
							}
						}
					}
				}
			}

			return out;
		}
		return QGraphicsObject::itemChange(change, value);
	}

	qreal sceneUnitsPerPixel() const {
		const QGraphicsScene *sc = scene();
		if (!sc) return 1.0;
		const auto views = sc->views();
		if (views.isEmpty() || !views.first()) return 1.0;
		const QGraphicsView *v = views.first();
		const QPointF s0 = v->mapToScene(QPoint(0, 0));
		const QPointF s1 = v->mapToScene(QPoint(1, 0));
		const qreal d = QLineF(s0, s1).length();
		return (d > 0.0) ? d : 1.0;
	}

	void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
		qDebug() << "[IndexedItemBase::mousePressEvent] START - index:" << shapeIndex_ << "this:" << (void*)this;
		dragging_ = false;
		pressScreenPos_ = event ? event->screenPos() : QPoint();
		hasDragSnapAnchor_ = false;
		const QVector<QPointF> pts = snapPointsLocal();
		if (!pts.isEmpty()) {
			const QPointF lp = event ? event->pos() : QPointF(0, 0);
			qreal bestD2 = std::numeric_limits<qreal>::infinity();
			QPointF best = pts.first();
			for (const QPointF &p : pts) {
				const QPointF d = p - lp;
				const qreal dd = d.x() * d.x() + d.y() * d.y();
				if (dd < bestD2) {
					bestD2 = dd;
					best = p;
				}
			}
			dragSnapAnchorLocal_ = best;
			hasDragSnapAnchor_ = true;
		}
		moveStartPos_ = pos();
		qDebug() << "[IndexedItemBase::mousePressEvent] About to call QGraphicsObject::mousePressEvent";
		QGraphicsObject::mousePressEvent(event);
		qDebug() << "[IndexedItemBase::mousePressEvent] END";
	}

	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override {
		// Check if we should start dragging
		if (!dragging_ && event && (event->buttons().testFlag(Qt::LeftButton))) {
			const int dist = (event->screenPos() - pressScreenPos_).manhattanLength();
			if (dist >= QApplication::startDragDistance()) {
				dragging_ = true;
			}
		}
		
		// For drag-to-move, just add the scene delta to pos.
		// Since transforms are now baked into path geometry (transform is identity),
		// no transform conversion is needed.
		if (dragging_ && event && (flags() & QGraphicsItem::ItemIsMovable)) {
			QPointF sceneDelta = event->scenePos() - event->lastScenePos();
			setPos(pos() + sceneDelta);
			event->accept();
			return;
		}
		
		QGraphicsObject::mouseMoveEvent(event);
	}

	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
		QGraphicsObject::mouseReleaseEvent(event);
		bool didDrag = dragging_;
		dragging_ = false;
		hasDragSnapAnchor_ = false;
		clearSnapGuideLines();
		const QPointF end = pos();
		if (!didDrag) {
			const qreal moved = std::hypot(end.x() - moveStartPos_.x(), end.y() - moveStartPos_.y());
			if (moved > 0.1) {
				didDrag = true;
			}
		}
		if (!didDrag) {
			// Treat as a click/selection: cancel any jitter-induced movement.
			if (end != moveStartPos_) {
				setPos(moveStartPos_);
			}
			return;
		}
		if (onMoved && (end != moveStartPos_)) {
			// Important: moving a shape pushes an undo command, which rebuilds the scene.
			// If we call onMoved inline, the current QGraphicsItem can be deleted while
			// we're still inside its mouseReleaseEvent, causing use-after-free crashes.
			const int idx = shapeIndex_;
			const QPointF before = moveStartPos_;
			const QPointF after = end;
			qDebug() << "[mouseReleaseEvent] idx:" << idx 
					 << "before(moveStartPos):" << before
					 << "after(pos):" << after
					 << "transform:" << transform()
					 << "sceneBR:" << sceneBoundingRect();
			auto cb = onMoved;
			QTimer::singleShot(0, [cb, idx, before, after]() {
				if (cb) {
					cb(idx, before, after);
				}
			});
		}
	}

	void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override {
		// Delegate to a virtual hook so derived classes (e.g. ImageItem)
		// may perform on-demand actions like creating a full pixmap.
		onDoubleClick();
		QGraphicsObject::mouseDoubleClickEvent(event);
	}

	// Hook for derived items to handle double-clicks.
	virtual void onDoubleClick() {}


	QGraphicsLineItem *snapGuideV_ = nullptr;
	QGraphicsLineItem *snapGuideH_ = nullptr;
private:
	int shapeIndex_;
	QPointF moveStartPos_{0, 0};
	QPoint pressScreenPos_{0, 0};
	bool dragging_ = false;
	bool hasDragSnapAnchor_ = false;
	QPointF dragSnapAnchorLocal_{0, 0};
	bool snapGridEnabled_ = false;
	bool snapToObjectsEnabled_ = false;
	bool snapSuspended_ = false;
	bool snapDiagnosticsEnabled_ = false;
	qreal snapDistance_ = 0.5;
	qreal gridStep_ = 1.0;
	bool snapDiagValid_ = false;
	QPointF snapDiagIn_{0, 0};
	QPointF snapDiagOut_{0, 0};
	bool snapDiagPointObj_ = false;
	bool snapDiagXObj_ = false;
	bool snapDiagYObj_ = false;
	bool snapDiagXGrid_ = false;
	bool snapDiagYGrid_ = false;
};

class ShapeItem final : public IndexedItemBase {
public:
	ShapeItem(int shapeIndex,
			 const QPainterPath &path,
			 const SvgStyle &style,
			 QPointF initialTranslate,
			 bool hasClipPath = false,
			 const QPainterPath &clipPath = QPainterPath())
		: IndexedItemBase(shapeIndex), path_(path), hasClipPath_(hasClipPath), clipPath_(clipPath) {
		pen_.setColor(style.stroke);
		// Many generators use very thin cosmetic strokes (e.g. 0.2) which can be
		// hard to see against the grid. Enforce a small minimum for on-screen
		// visibility while preserving thicker strokes.
		constexpr qreal kMinVisibleCosmeticStrokePx = 1.25;
		pen_.setWidthF(qMax<qreal>(style.strokeWidth, kMinVisibleCosmeticStrokePx));
		pen_.setStyle(style.strokeStyle);
		pen_.setCosmetic(true);

		if (!style.fillNone) {
			brush_ = QBrush(style.fill);
		} else {
			brush_ = Qt::NoBrush;
		}

		setPos(initialTranslate);
	}

	QRectF boundingRect() const override {
		QRectF r = path_.boundingRect();
		const qreal pad = qMax<qreal>(2.0, pen_.widthF());
		r.adjust(-pad, -pad, pad, pad);
		return r;
	}

	QPainterPath shape() const override { return path_; }

	void setPath(const QPainterPath &path) {
		prepareGeometryChange();
		path_ = path;
		update();
	}

	void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override {
		painter->save();
		if (hasClipPath_) {
			painter->setClipPath(clipPath_, Qt::IntersectClip);
		}
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setPen(pen_);
		painter->setBrush(brush_);
		painter->drawPath(path_);

		// Selection highlight is drawn by SvgView::drawForeground() to avoid duplicates
		painter->restore();
	}

protected:
	void appendSnapPointsLocal(QVector<QPointF> &outLocal) const override {
		IndexedItemBase::appendSnapPointsLocal(outLocal);
		const int n = path_.elementCount();
		if (n <= 0) {
			return;
		}
		const int step = qMax(1, n / 120);
		outLocal.reserve(outLocal.size() + (n / step) + 2);
		for (int i = 0; i < n; i += step) {
			const auto el = path_.elementAt(i);
			outLocal.push_back(QPointF(el.x, el.y));
		}
		// Always include last element for open paths.
		const auto last = path_.elementAt(n - 1);
		outLocal.push_back(QPointF(last.x, last.y));
	}

private:
	QPainterPath path_;
	QPen pen_;
	QBrush brush_;
	bool hasClipPath_ = false;
	QPainterPath clipPath_;
};

#include "data_uri_utils.h"

class ImageItem final : public IndexedItemBase {
public:
	// Called when the underlying image href should be updated (shapeIndex, newHref)
	std::function<void(int, const QString&)> onHrefEdited;

	ImageItem(int shapeIndex,
			  const QPixmap &pixmap,
			  const QRectF &rect,
			  const QPointF &initialTranslate,
			  bool hasClipPath = false,
			  const QPainterPath &clipPath = QPainterPath())
		: IndexedItemBase(shapeIndex), pixmap_(pixmap), rect_(rect.normalized()), hasClipPath_(hasClipPath), clipPath_(clipPath) {
		setCacheMode(QGraphicsItem::NoCache);
		setPos(initialTranslate);
		setAcceptHoverEvents(true);
		cropCommitTimer_.setSingleShot(true);
		QObject::connect(&cropCommitTimer_, &QTimer::timeout, this, [this]() {
			commitCropIfDirty();
		});

	badgeFlashTimer_.setInterval(80);
	QObject::connect(&badgeFlashTimer_, &QTimer::timeout, this, [this]() {
		badgeFlashStep_++;
		// Alternate alpha to create a quick flash effect, then stop after 6 steps.
		if (badgeFlashStep_ <= 6) {
			badgeAlpha_ = (badgeFlashStep_ % 2 == 0) ? 1.0 : 0.35;
			update();
		} else {
			badgeFlashTimer_.stop();
			badgeAlpha_ = 1.0;
			badgeFlashStep_ = 0;
			update();
		}
	});
	}

	void setCrop(bool enabled, const QRectF &cropRect01) {
		cropEnabled_ = enabled;
		cropRect01_ = cropRect01;
		update();
	}

	void setCropEditMode(bool enabled) {
		cropEditMode_ = enabled;
		update();
	}

	void setCropAspectLock(double aspectWOverH) {
		cropAspect_ = aspectWOverH;
		update();
	}

	QRectF rectLocal() const { return rect_; }
	void setRectLocal(const QRectF &r) {
		prepareGeometryChange();
		rect_ = r.normalized();
		update();
	}

	std::function<void(int, QRectF)> onCropChanged;

	void setPixmap(const QPixmap &pm) {
		qDebug() << "ImageItem::setPixmap: set for index" << shapeIndex() << "pixmap null?" << pm.isNull();
		pixmap_ = pm;
		// mark firstPaintPending so we log the first paint duration
		firstPaintPending_ = true;
		update();
		// Re-enable moving now that the displayed pixmap has been set
		setFlag(QGraphicsItem::ItemIsMovable, true);
	}

	// Set a quick preview pixmap and retain the full-resolution image for
	// on-demand full-pixmap creation. This avoids doing a large QPixmap
	// upload during import which can block the UI.
	// When skipAutoClear is true, skip automatic background clearing (for imported photos).
	void setPreviewAndFullImage(const QPixmap &preview, const QImage &fullImage, bool skipAutoClear = false) {
		qDebug() << "ImageItem::setPreviewAndFullImage: set preview for index" << shapeIndex() << "preview null?" << preview.isNull() << "fullImage null?" << fullImage.isNull() << "skipAutoClear:" << skipAutoClear;
		const int kMaxPreviewDim = 1024;
		// Attempt to make preview transparent for solid backgrounds (only for SVG-embedded images)
		QPixmap pm = preview;
		if (!pm.isNull()) {
			QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
			if (img.width() > kMaxPreviewDim || img.height() > kMaxPreviewDim) {
				img = img.scaled(kMaxPreviewDim, kMaxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
				pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
			}
			// Only auto-clear backgrounds for SVG-embedded images, not for directly imported photos
			if (!skipAutoClear && !img.hasAlphaChannel()) {
				const int w = img.width();
				const int h = img.height();
				if (w > 0 && h > 0) {
					auto sampleAvg = [&](int sx, int sy, int sw, int sh) {
						long long r=0,g=0,b=0,c=0;
						for (int yy=sy; yy<sy+sh && yy<h; ++yy) {
							const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(yy));
							for (int xx=sx; xx<sx+sw && xx<w; ++xx) {
								const QRgb px = row[xx]; r += qRed(px); g += qGreen(px); b += qBlue(px); ++c;
							}
						}
						if (c == 0) return QColor(0,0,0);
						return QColor(int(r/c), int(g/c), int(b/c));
					};
					const int samp = std::max(1, std::min(8, w/32));
					QColor c1 = sampleAvg(0,0,samp,samp);
					int brightness = (c1.red()+c1.green()+c1.blue())/3;
					// Only auto-clear very light (near-white) backgrounds here.
					// Clearing for very dark backgrounds is dangerous and should be
					// left to the explicit "allow dark" action in the context menu.
					if (brightness > 208) {
						QColor bg = c1; const int tol = 32;
						for (int yy=0; yy<h; ++yy) {
							QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(yy));
							for (int xx=0; xx<w; ++xx) {
								QColor px(row[xx]);
								int dr = std::abs(px.red() - bg.red());
								int dg = std::abs(px.green() - bg.green());
								int db = std::abs(px.blue() - bg.blue());
								if (dr <= tol && dg <= tol && db <= tol) {
									row[xx] = qRgba(px.red(), px.green(), px.blue(), 0);
								}
							}
						}
						pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied).convertToFormat(QImage::Format_ARGB32_Premultiplied));
					}
				}
			}
		}
		pixmap_ = pm;

		// Only retain full-resolution image when reasonably small to avoid memory & conversion storms.
		const int kKeepFullDim = 2048; // retain full image only if both dims <= this
		if (!fullImage.isNull() && (fullImage.width() > kKeepFullDim || fullImage.height() > kKeepFullDim)) {
			qDebug() << "ImageItem::setPreviewAndFullImage: full image too large, storing only preview (" << fullImage.size() << ")";
			// Keep a downscaled fullImage that is still useful for on-demand conversion,
			// but avoid storing the original enormous bitmap.
			const double scale = double(kKeepFullDim) / double(std::max(fullImage.width(), fullImage.height()));
			QImage scaled = fullImage.scaled(static_cast<int>(fullImage.width()*scale), static_cast<int>(fullImage.height()*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			fullImage_ = scaled.convertToFormat(QImage::Format_ARGB32);
			hasFullImage_ = !fullImage_.isNull();
		} else {
			fullImage_ = fullImage.convertToFormat(QImage::Format_ARGB32);
			hasFullImage_ = !fullImage_.isNull();
		}

		firstPaintPending_ = true;
		update();
		// Start badge flash to draw attention to the retained full image.
		if (hasFullImage_) {
			badgeFlashStep_ = 0;
			badgeAlpha_ = 1.0;
			badgeFlashTimer_.start();
		}
		// Keep item movable even while retaining full image to avoid blocking UI.
		setFlag(QGraphicsItem::ItemIsMovable, true);
	}

protected:
	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override {
		// Images are prone to snap jitter due to padding and crop overlays; bypass snapping.
		if (change == QGraphicsItem::ItemPositionChange) {
			return value;
		}
		return IndexedItemBase::itemChange(change, value);
	}

	void appendSnapPointsLocal(QVector<QPointF> &outLocal) const override {
		const QRectF r = rect_.normalized();
		if (!r.isValid() || r.isEmpty()) {
			return;
		}
		outLocal.push_back(r.topLeft());
		outLocal.push_back(r.topRight());
		outLocal.push_back(r.bottomLeft());
		outLocal.push_back(r.bottomRight());
		outLocal.push_back(QPointF(r.center().x(), r.top()));
		outLocal.push_back(QPointF(r.center().x(), r.bottom()));
		outLocal.push_back(QPointF(r.left(), r.center().y()));
		outLocal.push_back(QPointF(r.right(), r.center().y()));
		outLocal.push_back(r.center());
	}

public:

    // Query helpers for external callers to avoid races when enqueueing.
    bool hasStoredFullImage() const { return hasFullImage_; }
    bool isConvertingFullPixmap() const { return convertingFullPixmap_.load(); }

	// Create the full QPixmap from the retained QImage and apply it.
	// This must be called on the GUI thread.
	void requestFullPixmap() {
		// Prevent re-entrant / concurrent conversions which can race with
		// view-level deferred conversions or item deletion during transforms.
		if (!hasFullImage_ || fullImage_.isNull()) return;
		bool expected = false;
		if (!convertingFullPixmap_.compare_exchange_strong(expected, true)) {
			// already converting
			return;
		}
		qDebug() << "ImageItem::requestFullPixmap: scheduling full pixmap creation for index" << shapeIndex();
		// Move the full image out so other callers see it's been consumed.
		QImage img = std::move(fullImage_);
		fullImage_ = QImage();
		hasFullImage_ = false;
		// Defer heavy conversion until after the current UI event returns.
		// Capture a QPointer to the item and the image to ensure the lambda
		// is safe if the item is deleted before the timer fires.
		QPointer<ImageItem> self(this);
		// Perform conversion synchronously on the GUI thread. Previously
		// this was deferred via a queued timer which could race with thread
		// shutdown or object deletion leading to Qt internal postEvent
		// races. Requesting and converting on the GUI thread reduces that
		// surface (this method is already invoked on the GUI thread).
		if (QThread::currentThread() == qApp->thread()) {
			qDebug() << "ImageItem::requestFullPixmap: creating full pixmap now for index" << shapeIndex();
			// Cap the pixmap size to avoid OOM / driver crashes
			const int kMaxPixmapDim = 4096;
			int w = img.width();
			int h = img.height();
			if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
				double scale = double(kMaxPixmapDim) / double(std::max(w, h));
				img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
			QPixmap pm;
			try {
				pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied).convertToFormat(QImage::Format_ARGB32_Premultiplied));
			} catch (...) {
				qWarning() << "ImageItem::requestFullPixmap: QPixmap::fromImage threw an exception (captured)";
				convertingFullPixmap_.store(false);
				return;
			}
			if (pm.isNull()) {
				qWarning() << "ImageItem::requestFullPixmap: resulting QPixmap is null, aborting";
				convertingFullPixmap_.store(false);
				return;
			}
			setPixmap(pm);
			convertingFullPixmap_.store(false);
		} else {
			// If called from a non-GUI thread for some reason, post to the
			// application thread as a last resort.
			QObject *app = QCoreApplication::instance();
			if (app) {
				QPointer<ImageItem> s(self);
				QMetaObject::invokeMethod(app, [s, img = std::move(img)]() mutable {
					if (!s) return;
					qDebug() << "ImageItem::requestFullPixmap: creating full pixmap now for index" << s->shapeIndex();
					const int kMaxPixmapDim = 4096;
					int w = img.width();
					int h = img.height();
					if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
						double scale = double(kMaxPixmapDim) / double(std::max(w, h));
						img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					QPixmap pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
					if (s && !pm.isNull()) {
						s->setPixmap(pm);
					}
					if (s) s->convertingFullPixmap_.store(false);
				}, Qt::QueuedConnection);
			} else {
				// Fallback: convert on calling thread.
				const int kMaxPixmapDim = 4096;
				int w = img.width();
				int h = img.height();
				if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
					double scale = double(kMaxPixmapDim) / double(std::max(w, h));
					img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
				}
				QPixmap pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
				if (self && !pm.isNull()) self->setPixmap(pm);
				if (self) self->convertingFullPixmap_.store(false);
			}
		}
	}

QRectF boundingRect() const override {
		QRectF r;
		if (cropEnabled_ && !cropEditMode_) {
			// When crop is committed and not editing, bounding box matches cropped area
			r = cropBoxRectLocal();
		} else {
			r = rect_;
		}
		const qreal pad = 8.0; // restore visual padding for hit-testing/visual spacing
		r.adjust(-pad, -pad, pad, pad);
		return r;
	}

		// Return the item's content rect (without visual padding) in scene coordinates.
		QRectF sceneContentBoundingRect() const {
				if (cropEnabled_ && !cropEditMode_) {
					return mapToScene(cropBoxRectLocal()).boundingRect();
				}
				return mapToScene(rect_).boundingRect();
		}

protected:
	void onDoubleClick() override {
		requestFullPixmap();
	}

	void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override {
		if (!event) return;
		QMenu menu;
		if (hasFullImage_) {
			QAction *loadAct = menu.addAction("Load full image");
			// Disable the action while a conversion is already in progress.
			if (convertingFullPixmap_.load()) {
				loadAct->setEnabled(false);
			}
			QPointer<ImageItem> self(this);
			QObject::connect(loadAct, &QAction::triggered, this, [self]() {
				if (self) self->requestFullPixmap();
			});
		}

// Allow user to attempt auto-clearing uniform backgrounds.
		QAction *clearBgSafeAct = menu.addAction("Auto-clear image background (safe)");
		QAction *clearBgForceAct = menu.addAction("Auto-clear image background (allow dark)");
		QAction *inspectAct = menu.addAction("Inspect image...");
		// Quick one-off: clear exact black pixels (useful for test/quick-fix)
		QAction *clearBlackExactAct = menu.addAction("Clear exact color (black)");

		auto doAutoClear = [&](const QImage &inImg, bool allowDark) -> std::pair<QImage,int> {
			QImage work = inImg.convertToFormat(QImage::Format_ARGB32);
			int w = work.width();
			int h = work.height();
			if (w <= 0 || h <= 0) return {QImage(), 0};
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
			int clearedTotal = 0;
			bool clearedAny = false;
			if (total > 0 && double(bestCount) / double(total) >= 0.30) {
				QColor dominant((bestKey>>16)&0xff, (bestKey>>8)&0xff, bestKey&0xff);
				int brightness = (dominant.red()+dominant.green()+dominant.blue())/3;
				const int tol = 48;
				if (allowDark || (brightness < 220 && brightness > 30)) {
					QVector<int> stackX; stackX.reserve(w*h/10);
					QVector<int> stackY; stackY.reserve(w*h/10);
					auto pushIfMatch = [&](int sx, int sy){
						if (sx < 0 || sx >= w || sy < 0 || sy >= h) return;
						QRgb px = reinterpret_cast<const QRgb*>(work.constScanLine(sy))[sx];
						int dr = std::abs(int(qRed(px)) - dominant.red());
						int dg = std::abs(int(qGreen(px)) - dominant.green());
						int db = std::abs(int(qBlue(px)) - dominant.blue());
						if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(sx); stackY.push_back(sy); }
					};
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
						// neighbors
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
					if (cleared > 0) { clearedAny = true; clearedTotal += cleared; qDebug() << "Auto-cleared background color" << dominant << "count" << bestCount << "of" << total << "cleared" << cleared; }
				}
			}
			if (!clearedAny && allowDark) {
				// attempt large dark component fallback (only when allowDark)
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
						// BFS this component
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
							// neighbors 4-connected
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
						// Update best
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
						if (cleared2 > 0) { clearedTotal += cleared2; qDebug() << "Auto-cleared large dark component" << bestRect << "pixels" << cleared2 << "fillRatio" << fillRatio; }
					}
				}
			}
			return {work, clearedTotal};
		};

		QPointer<ImageItem> self(this);
		auto runClear = [self, doAutoClear](bool allowDark) {
			if (!self) return;
			QImage img;
			if (self->hasFullImage_ && !self->fullImage_.isNull()) img = self->fullImage_;
			else if (!self->pixmap_.isNull()) img = self->pixmap_.toImage();
			else return;
			auto res = doAutoClear(img, allowDark);
			QImage cleared = res.first; int clearedCount = res.second;
			if (clearedCount <= 0) {
				QMessageBox::information(nullptr, "Auto-clear", "No background pixels were cleared.");
				return;
			}
			if (!self->hasFullImage_) {
				self->setPixmap(QPixmap::fromImage(cleared));
			} else {
				QPixmap pmPreview = QPixmap::fromImage(cleared);
				self->setPreviewAndFullImage(pmPreview, cleared);
			}
			// Persist cleared image to cache and notify parent to update shape href
			{
				QString cached = cacheImageToFileUrl(cleared);
				if (!cached.isEmpty() && self->onHrefEdited) self->onHrefEdited(self->shapeIndex(), cached);
			}
			QMessageBox::information(nullptr, "Auto-clear", QString("Cleared %1 pixels.").arg(clearedCount));
		};

		QObject::connect(clearBgSafeAct, &QAction::triggered, this, [=]() { runClear(false); });
		QObject::connect(clearBgForceAct, &QAction::triggered, this, [=]() { runClear(true); });

		QObject::connect(inspectAct, &QAction::triggered, this, [this]() {
			QImage img;
			if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
			else if (!pixmap_.isNull()) img = pixmap_.toImage();
			else { QMessageBox::information(nullptr, "Inspect image", "No image available."); return; }
			QImage work = img.convertToFormat(QImage::Format_ARGB32);
			int w = work.width();
			int h = work.height();
			if (w <= 0 || h <= 0) { QMessageBox::information(nullptr, "Inspect image", "Invalid image size."); return; }
			long long total = (long long)w * (long long)h;
			long long fullyTransparent = 0, fullyOpaque = 0, partial = 0;
			for (int y=0;y<h;++y) {
				const QRgb *row = reinterpret_cast<const QRgb*>(work.constScanLine(y));
				for (int x=0;x<w;++x) {
					int a = qAlpha(row[x]);
					if (a == 0) ++fullyTransparent;
					else if (a == 255) ++fullyOpaque;
					else ++partial;
				}
			}
			auto fmt = [&](const QRgb &px){ return QString("rgba(%1,%2,%3,%4)").arg(qRed(px)).arg(qGreen(px)).arg(qBlue(px)).arg(qAlpha(px)); };
			QRgb tl = reinterpret_cast<const QRgb*>(work.constScanLine(0))[0];
			QRgb tr = reinterpret_cast<const QRgb*>(work.constScanLine(0))[w-1];
			QRgb bl = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[0];
			QRgb br = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[w-1];
			QString out;
			out += QString("Size: %1 x %2\n").arg(w).arg(h);
			out += QString("Has alpha channel: %1\n").arg(img.hasAlphaChannel() ? "yes" : "no");
			out += QString("Pixels total: %1\nFully transparent: %2\nPartial alpha: %3\nFully opaque: %4\n").arg(total).arg(fullyTransparent).arg(partial).arg(fullyOpaque);
			out += QString("Corners: TL %1, TR %2, BL %3, BR %4\n").arg(fmt(tl)).arg(fmt(tr)).arg(fmt(bl)).arg(fmt(br));
			qDebug() << "Inspect image:" << out;
			QMessageBox::information(nullptr, "Inspect image", out);
		});

		QObject::connect(clearBlackExactAct, &QAction::triggered, this, [this]() {
			QImage img;
			if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
			else if (!pixmap_.isNull()) img = pixmap_.toImage();
			else return;
			img = img.convertToFormat(QImage::Format_ARGB32);
			int w = img.width(); int h = img.height();
			if (w <= 0 || h <= 0) return;
			long long cleared = 0;
			for (int y=0;y<h;++y) {
				QRgb *row = reinterpret_cast<QRgb*>(img.scanLine(y));
				for (int x=0;x<w;++x) {
					QRgb px = row[x];
					if (qRed(px) == 0 && qGreen(px) == 0 && qBlue(px) == 0) { row[x] = qRgba(0,0,0,0); ++cleared; }
				}
			}
			if (!hasFullImage_) {
				setPixmap(QPixmap::fromImage(img));
			} else {
				const int maxPreviewDim = 1024;
				QImage previewImg = img;
				if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) {
					previewImg = img.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
				}
				QPixmap pmPreview = QPixmap::fromImage(previewImg);
				setPreviewAndFullImage(pmPreview, img);
			}
				// Persist cleared image to cache and notify parent to update shape href
				{
					QString cached = cacheImageToFileUrl(img);
					if (!cached.isEmpty() && onHrefEdited) onHrefEdited(shapeIndex(), cached);
				}
		});
		QAction *autoSplitAct = menu.addAction("Auto-split image (preview)");
		QObject::connect(autoSplitAct, &QAction::triggered, this, [this]() {
			QImage img;
			if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
			else if (!pixmap_.isNull()) img = pixmap_.toImage();
			else { QMessageBox::information(nullptr, "Auto-split", "No image available."); return; }
			QVector<SplitComponent> comps = autoSplitImage(img, 64, 24);
			if (comps.isEmpty()) { QMessageBox::information(nullptr, "Auto-split", "No components found."); return; }
		ImageSplitPreviewDialog dlg(comps, nullptr);
		if (dlg.exec() != QDialog::Accepted) return;
		QVector<int> sel = dlg.selectedIndices();
		if (sel.isEmpty()) { QMessageBox::information(nullptr, "Auto-split", "No components selected."); return; }

		// Build union mask of selected components
		int w = img.width(); int h = img.height();
		QByteArray keep(w*h, 0);
		for (int idx : sel) {
			if (idx < 0 || idx >= comps.size()) continue;
			const SplitComponent &c = comps[idx];
			for (int yy=0; yy<c.mask.height(); ++yy) {
				const QRgb *mrow = reinterpret_cast<const QRgb*>(c.mask.constScanLine(yy));
				for (int xx=0; xx<c.mask.width(); ++xx) {
					if (mrow[xx] != 0) {
						int gx = c.bbox.left() + xx;
						int gy = c.bbox.top() + yy;
						if (gx>=0 && gy>=0 && gx<w && gy<h) keep[gy*w + gx] = 1;
					}
				}
			}
		}

		QImage newImg = img.convertToFormat(QImage::Format_ARGB32);
		long long clearedPixels = 0;
		for (int y=0;y<h;++y) {
			QRgb *row = reinterpret_cast<QRgb*>(newImg.scanLine(y));
			for (int x=0;x<w;++x) {
				if (!keep[y*w + x]) { row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), 0); ++clearedPixels; }
			}
		}

		// Set preview/full image
		const int maxPreviewDim = 1024;
		QImage previewImg = newImg;
		if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) previewImg = newImg.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		QPixmap pmPreview = QPixmap::fromImage(previewImg.convertToFormat(QImage::Format_ARGB32_Premultiplied));
		// Keep the full image non-premultiplied for pixel operations but convert to premultiplied when
		// creating QPixmaps so the alpha channel is preserved correctly on compositing.
		setPreviewAndFullImage(pmPreview, newImg);
		QMessageBox::information(nullptr, "Auto-split", QString("Created %1 components; cleared %2 pixels").arg(sel.size()).arg(clearedPixels));

		// Add overlay paths to the scene for visual confirmation
		QGraphicsScene *sc = scene();
		if (sc) {
			const QRectF srcRect = pixmap_.rect();
			const double pw = srcRect.width(); const double ph = srcRect.height();
			const double rw = rect_.width(); const double rh = rect_.height();
			double scale = 1.0; if (pw>0 && ph>0) scale = std::min(rw/pw, rh/ph);
			const double dw = pw*scale; const double dh = ph*scale;
			const double dx = rect_.left() + (rw - dw) * 0.5; const double dy = rect_.top() + (rh - dh) * 0.5;
			for (int idx : sel) {
				if (idx < 0 || idx >= comps.size()) continue;
				QPainterPath p = comps[idx].path;
				QTransform t; t.translate(dx, dy); t.scale(scale, scale);
				p = t.map(p);
				QGraphicsPathItem *pi = new QGraphicsPathItem(p);
				QPen pen(QColor(200,0,80,200)); pen.setWidthF(1.0); pen.setCosmetic(true);
				pi->setPen(pen); pi->setBrush(Qt::NoBrush);
				pi->setData(0, QStringLiteral("auto-split"));
				sc->addItem(pi);
			}
		}
	});
		if (!menu.actions().isEmpty()) {
			menu.exec(event->screenPos());
		}
	}

	QRectF cropBoxRectLocal() const {
		QRectF r01 = cropRect01_.normalized();
		r01.setWidth(std::clamp(r01.width(), 1e-6, 1.0));
		r01.setHeight(std::clamp(r01.height(), 1e-6, 1.0));
		r01.setX(std::clamp(r01.x(), 0.0, 1.0 - r01.width()));
		r01.setY(std::clamp(r01.y(), 0.0, 1.0 - r01.height()));
		return QRectF(
			rect_.left() + r01.x() * rect_.width(),
			rect_.top() + r01.y() * rect_.height(),
			r01.width() * rect_.width(),
			r01.height() * rect_.height());
	}

	void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override {
		painter->save();
		if (hasClipPath_) {
			painter->setClipPath(clipPath_, Qt::IntersectClip);
		}
		painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
		static thread_local QElapsedTimer paintTimer;
		if (!pixmap_.isNull()) {
			if (firstPaintPending_) {
				paintTimer.start();
			}
			// Crop tool: treat cropRect01_ as a destination crop box (mask), not a source-UV crop.
			const bool showCropUi = cropEditMode_ && isSelected();
			const QRectF cropBox = cropBoxRectLocal();

			// Three cases:
			// 1. Actively editing crop: show full image faintly + cropped region at full opacity
			// 2. Crop committed (not editing): only show cropped region at full opacity
			// 3. No crop: show full image normally

			if (showCropUi) {
				// Case 1: Actively editing crop - show full image faint for context
				const QRectF srcRect = pixmap_.rect();
				const double pw = srcRect.width();
				const double ph = srcRect.height();
				const double rw = rect_.width();
				const double rh = rect_.height();
				double scale = 1.0;
				if (pw > 0 && ph > 0) scale = std::min(rw / pw, rh / ph);
				const double dw = pw * scale;
				const double dh = ph * scale;
				const QRectF fitDest(rect_.left() + (rw - dw) * 0.5, rect_.top() + (rh - dh) * 0.5, dw, dh);

				painter->save();
				painter->setOpacity(0.25);
				painter->drawPixmap(fitDest, pixmap_, srcRect);
				painter->restore();

				painter->save();
				painter->setClipRect(cropBox, Qt::IntersectClip);
				painter->setOpacity(1.0);
				painter->drawPixmap(fitDest, pixmap_, srcRect);
				painter->restore();
			} else if (cropEnabled_) {
				// Case 2: Crop committed - only show cropped region
				// rect_ is the original uncropped dimensions.
				// cropBox is the visual area where the cropped portion appears.
				// Source pixels come from the corresponding region of the pixmap.
				const QRectF fullSrc = pixmap_.rect();
				const QRectF cropSrc(
					fullSrc.x() + cropRect01_.x() * fullSrc.width(),
					fullSrc.y() + cropRect01_.y() * fullSrc.height(),
					cropRect01_.width() * fullSrc.width(),
					cropRect01_.height() * fullSrc.height());
				// Draw the cropped source into the crop box area
				painter->drawPixmap(cropBox, pixmap_, cropSrc);
			} else {
				// Case 3: No crop - draw full image normally
				const QRectF srcRect = pixmap_.rect();
				const double pw = srcRect.width();
				const double ph = srcRect.height();
				const double rw = rect_.width();
				const double rh = rect_.height();
				double scale = 1.0;
				if (pw > 0 && ph > 0) scale = std::min(rw / pw, rh / ph);
				const double dw = pw * scale;
				const double dh = ph * scale;
				const QRectF fitDest(rect_.left() + (rw - dw) * 0.5, rect_.top() + (rh - dh) * 0.5, dw, dh);
				painter->drawPixmap(fitDest, pixmap_, srcRect);
			}

			// Crop overlay + handles in crop edit mode.
			// Show even when crop isn't enabled yet, so the user can discover the tool.
			if (isSelected() && cropEditMode_) {
				QPen grid(QColor(255, 255, 255, 120));
				grid.setCosmetic(true);
				grid.setWidthF(1.0);
				painter->setPen(grid);
				painter->setBrush(Qt::NoBrush);
				const QRectF cb = cropBoxRectLocal();
				const qreal x0 = cb.left();
				const qreal x1 = cb.right();
				const qreal y0 = cb.top();
				const qreal y1 = cb.bottom();
				const qreal w = cb.width();
				const qreal h = cb.height();
				painter->drawLine(QLineF(x0 + w / 3.0, y0, x0 + w / 3.0, y1));
				painter->drawLine(QLineF(x0 + 2.0 * w / 3.0, y0, x0 + 2.0 * w / 3.0, y1));
				painter->drawLine(QLineF(x0, y0 + h / 3.0, x1, y0 + h / 3.0));
				painter->drawLine(QLineF(x0, y0 + 2.0 * h / 3.0, x1, y0 + 2.0 * h / 3.0));
				painter->drawRect(cb);

				// Handles (corners + edges).
				const qreal minDim = std::max<qreal>(1e-6, std::min(cb.width(), cb.height()));
				const qreal hs = std::clamp(minDim * 0.05, 0.8, 6.0);
				QBrush hb(QColor(0, 0, 0, 140));
				QPen hp(QColor(255, 255, 255, 200));
				hp.setCosmetic(true);
				hp.setWidthF(1.0);
				painter->setPen(hp);
				painter->setBrush(hb);
				auto drawHandle = [&](const QPointF &c) {
					painter->drawRect(QRectF(c.x() - hs * 0.5, c.y() - hs * 0.5, hs, hs));
				};
				drawHandle(cb.topLeft());
				drawHandle(cb.topRight());
				drawHandle(cb.bottomLeft());
				drawHandle(cb.bottomRight());
				drawHandle(QPointF(cb.center().x(), cb.top()));
				drawHandle(QPointF(cb.center().x(), cb.bottom()));
				drawHandle(QPointF(cb.left(), cb.center().y()));
				drawHandle(QPointF(cb.right(), cb.center().y()));

				// Draw retained-full-image indicator when we still hold the full QImage
				// (on-demand mode). Small badge in top-right corner of the rect.
				if (hasFullImage_) {
					painter->save();
					const qreal badgeSize = std::clamp(std::min(rect_.width(), rect_.height()) * 0.08, 10.0, 24.0);
					const QRectF badgeRect(rect_.right() - badgeSize - 6.0, rect_.top() + 6.0, badgeSize, badgeSize);
					QBrush bkg(QColor(0, 0, 0, 180));
					painter->setBrush(bkg);
					painter->setOpacity(badgeAlpha_);
					painter->setPen(Qt::NoPen);
					painter->drawRoundedRect(badgeRect, 3.0, 3.0);
					QFont f = painter->font();
					f.setPointSizeF(std::max<qreal>(8.0, badgeSize * 0.4));
					f.setBold(true);
					painter->setFont(f);
					painter->setPen(QColor(255,255,255,220));
					painter->drawText(badgeRect, Qt::AlignCenter, "HD");
					painter->restore();
				}
			}
		} else {
			QPen pen(QColor(0, 200, 220, 160));
			pen.setCosmetic(true);
			pen.setWidthF(1.0);
			painter->setPen(pen);
			painter->setBrush(Qt::NoBrush);
			painter->drawRect(rect_);
			painter->drawLine(rect_.topLeft(), rect_.bottomRight());
			painter->drawLine(rect_.bottomLeft(), rect_.topRight());
		}

		// Selection highlight is drawn by SvgView::drawForeground() to avoid duplicates
		painter->restore();
		if (!pixmap_.isNull() && firstPaintPending_) {
			firstPaintPending_ = false;
			qDebug() << "ImageItem::paint: first paint for index" << shapeIndex() << "ms since setPixmap:" << paintTimer.elapsed();
		}
	}

protected:
	void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
		qDebug() << "[ImageItem::mousePressEvent] START - index:" << shapeIndex() << "cropEditMode:" << cropEditMode_;
		cropDragging_ = false;
		cropResizing_ = false;
		activeHandle_ = Handle::None;
		cropStartLocal_ = QPointF();
		cropStartRect01_ = QRectF();
		cropDirty_ = false;
		if (event && cropEditMode_ && !pixmap_.isNull() && event->button() == Qt::LeftButton) {
			qDebug() << "[ImageItem::mousePressEvent] In crop mode, checking handles";
			const QPointF lp = event->pos();
			const QRectF cb = cropBoxRectLocal();
			const qreal minDim = std::max<qreal>(1e-6, std::min(cb.width(), cb.height()));
			const qreal hs = std::clamp(minDim * 0.05, 0.8, 6.0);
			auto hit = [&](const QPointF &c) -> bool {
				return QRectF(c.x() - hs * 0.7, c.y() - hs * 0.7, hs * 1.4, hs * 1.4).contains(lp);
			};
			if (hit(cb.topLeft())) activeHandle_ = Handle::TopLeft;
			else if (hit(cb.topRight())) activeHandle_ = Handle::TopRight;
			else if (hit(cb.bottomLeft())) activeHandle_ = Handle::BottomLeft;
			else if (hit(cb.bottomRight())) activeHandle_ = Handle::BottomRight;
			else if (hit(QPointF(cb.center().x(), cb.top()))) activeHandle_ = Handle::Top;
			else if (hit(QPointF(cb.center().x(), cb.bottom()))) activeHandle_ = Handle::Bottom;
			else if (hit(QPointF(cb.left(), cb.center().y()))) activeHandle_ = Handle::Left;
			else if (hit(QPointF(cb.right(), cb.center().y()))) activeHandle_ = Handle::Right;

			// Preserve normal selection behavior while in crop mode.
			if (scene()) {
				qDebug() << "[ImageItem::mousePressEvent] Handling selection in scene";
				if (!(event->modifiers().testFlag(Qt::ControlModifier))) {
					scene()->clearSelection();
					setSelected(true);
				} else {
					setSelected(!isSelected());
				}
			} else {
				qDebug() << "[ImageItem::mousePressEvent] No scene, setting selected";
				setSelected(true);
			}

			cropStartLocal_ = lp;
			cropStartRect01_ = cropRect01_;
			if (activeHandle_ != Handle::None) {
				cropEnabled_ = true;
				cropResizing_ = true;
				event->accept();
				qDebug() << "[ImageItem::mousePressEvent] END - handle hit, resizing";
				return;
			}
			if (cb.contains(lp) || rect_.contains(lp)) {
				cropEnabled_ = true;
				cropDragging_ = true;
				event->accept();
				qDebug() << "[ImageItem::mousePressEvent] END - inside crop box, dragging";
				return;
			}
		}
		qDebug() << "[ImageItem::mousePressEvent] Calling base class mousePressEvent";
		IndexedItemBase::mousePressEvent(event);
		qDebug() << "[ImageItem::mousePressEvent] END - base class returned";
	}

	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override {
		if ((cropDragging_ || cropResizing_) && event) {
			if (rect_.width() > 1e-9 && rect_.height() > 1e-9) {
				QRectF start = cropStartRect01_.normalized();
				start.setWidth(std::clamp(start.width(), 1e-6, 1.0));
				start.setHeight(std::clamp(start.height(), 1e-6, 1.0));
				start.setX(std::clamp(start.x(), 0.0, 1.0 - start.width()));
				start.setY(std::clamp(start.y(), 0.0, 1.0 - start.height()));

				const QPointF lp = event->pos();
				const double u = std::clamp(double((lp.x() - rect_.left()) / rect_.width()), 0.0, 1.0);
				const double v = std::clamp(double((lp.y() - rect_.top()) / rect_.height()), 0.0, 1.0);

				double x0 = start.x();
				double y0 = start.y();
				double x1 = start.x() + start.width();
				double y1 = start.y() + start.height();
				const double minW = 1e-4;
				const double minH = 1e-4;

				if (cropDragging_) {
					const QPointF d = lp - cropStartLocal_;
					QRectF r = start;
					r.setX(r.x() + (d.x() / rect_.width()));
					r.setY(r.y() + (d.y() / rect_.height()));
					r.setX(std::clamp(r.x(), 0.0, 1.0 - r.width()));
					r.setY(std::clamp(r.y(), 0.0, 1.0 - r.height()));
					if (r != cropRect01_) {
						cropRect01_ = r;
						cropDirty_ = true;
						update();
					}
					event->accept();
					return;
				}

				// Resize by moving edges of the crop box in normalized destination space.
				auto clampRect = [&](double &ax0, double &ay0, double &ax1, double &ay1) {
					ax0 = std::clamp(ax0, 0.0, 1.0 - minW);
					ay0 = std::clamp(ay0, 0.0, 1.0 - minH);
					ax1 = std::clamp(ax1, minW, 1.0);
					ay1 = std::clamp(ay1, minH, 1.0);
					if (ax1 < ax0 + minW) ax1 = ax0 + minW;
					if (ay1 < ay0 + minH) ay1 = ay0 + minH;
					ax0 = std::clamp(ax0, 0.0, 1.0 - (ax1 - ax0));
					ay0 = std::clamp(ay0, 0.0, 1.0 - (ay1 - ay0));
				};

				const bool lockAspect = (cropAspect_ > 1e-9);
				const double aspect = lockAspect ? cropAspect_ : 0.0;

				switch (activeHandle_) {
					case Handle::Left:
						x0 = std::clamp(u, 0.0, x1 - minW);
						break;
					case Handle::Right:
						x1 = std::clamp(u, x0 + minW, 1.0);
						break;
					case Handle::Top:
						y0 = std::clamp(v, 0.0, y1 - minH);
						break;
					case Handle::Bottom:
						y1 = std::clamp(v, y0 + minH, 1.0);
						break;
					case Handle::TopLeft:
						x0 = std::clamp(u, 0.0, x1 - minW);
						y0 = std::clamp(v, 0.0, y1 - minH);
						break;
					case Handle::TopRight:
						x1 = std::clamp(u, x0 + minW, 1.0);
						y0 = std::clamp(v, 0.0, y1 - minH);
						break;
					case Handle::BottomLeft:
						x0 = std::clamp(u, 0.0, x1 - minW);
						y1 = std::clamp(v, y0 + minH, 1.0);
						break;
					case Handle::BottomRight:
						x1 = std::clamp(u, x0 + minW, 1.0);
						y1 = std::clamp(v, y0 + minH, 1.0);
						break;
					default:
						break;
				}

				if (lockAspect) {
					// Maintain aspect ratio in normalized destination space.
					const double cx = (x0 + x1) * 0.5;
					const double cy = (y0 + y1) * 0.5;
					double w = std::max(minW, x1 - x0);
					double h = std::max(minH, y1 - y0);
					if (activeHandle_ == Handle::Left || activeHandle_ == Handle::Right) {
						h = w / aspect;
						y0 = cy - h * 0.5;
						y1 = cy + h * 0.5;
					} else if (activeHandle_ == Handle::Top || activeHandle_ == Handle::Bottom) {
						w = h * aspect;
						x0 = cx - w * 0.5;
						x1 = cx + w * 0.5;
					} else {
						// Corner: keep opposite corner fixed.
						switch (activeHandle_) {
							case Handle::TopLeft: {
								const double fx = x1;
								const double fy = y1;
								w = std::max(minW, fx - x0);
								h = w / aspect;
								y0 = fy - h;
								break;
							}
							case Handle::TopRight: {
								const double fx = x0;
								const double fy = y1;
								w = std::max(minW, x1 - fx);
								h = w / aspect;
								y0 = fy - h;
								break;
							}
							case Handle::BottomLeft: {
								const double fx = x1;
								const double fy = y0;
								w = std::max(minW, fx - x0);
								h = w / aspect;
								y1 = fy + h;
								break;
							}
							case Handle::BottomRight: {
								const double fx = x0;
								const double fy = y0;
								w = std::max(minW, x1 - fx);
								h = w / aspect;
								y1 = fy + h;
								break;
							}
							default:
								break;
						}
					}
				}

				clampRect(x0, y0, x1, y1);
				QRectF r(x0, y0, x1 - x0, y1 - y0);
				if (r != cropRect01_) {
					cropRect01_ = r;
					cropDirty_ = true;
					update();
				}
			}
			event->accept();
			return;
		}
		IndexedItemBase::mouseMoveEvent(event);
	}

	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
		if (cropDragging_ || cropResizing_) {
			cropDragging_ = false;
			cropResizing_ = false;
			activeHandle_ = Handle::None;
			if (event) event->accept();
			scheduleCropCommit(0);
			return;
		}
		IndexedItemBase::mouseReleaseEvent(event);
	}

	void wheelEvent(QGraphicsSceneWheelEvent *event) override {
		if (event && cropEditMode_ && rect_.isValid() && rect_.width() > 1e-9 && rect_.height() > 1e-9) {
			const int delta = event->delta();
			if (delta != 0) {
				cropEnabled_ = true;
				const double steps = double(delta) / 120.0;
				const double factor = std::pow(1.12, steps);
				const QPointF lp = event->pos();
				const double xr = std::clamp(double((lp.x() - rect_.left()) / rect_.width()), 0.0, 1.0);
				const double yr = std::clamp(double((lp.y() - rect_.top()) / rect_.height()), 0.0, 1.0);
				QRectF r = cropRect01_.normalized();
				r.setWidth(std::clamp(r.width(), 1e-6, 1.0));
				r.setHeight(std::clamp(r.height(), 1e-6, 1.0));
				const double cx = xr;
				const double cy = yr;
				double newW = std::clamp(r.width() / factor, 1e-4, 1.0);
				double newH = std::clamp(r.height() / factor, 1e-4, 1.0);
				if (cropAspect_ > 1e-9) {
					newH = std::clamp(newW / cropAspect_, 1e-4, 1.0);
				}
				double nx = cx - 0.5 * newW;
				double ny = cy - 0.5 * newH;
				nx = std::clamp(nx, 0.0, 1.0 - newW);
				ny = std::clamp(ny, 0.0, 1.0 - newH);
				QRectF nr(nx, ny, newW, newH);
				if (nr != cropRect01_) {
					cropRect01_ = nr;
					cropDirty_ = true;
					update();
					scheduleCropCommit(180);
				}
				event->accept();
				return;
			}
		}
		IndexedItemBase::wheelEvent(event);
	}

private:
	enum class Handle {
		None,
		Left,
		Right,
		Top,
		Bottom,
		TopLeft,
		TopRight,
		BottomLeft,
		BottomRight,
	};

	void scheduleCropCommit(int delayMs) {
		if (!cropEditMode_) return;
		if (!cropDirty_) return;
		cropCommitTimer_.start(std::max(0, delayMs));
	}

	void commitCropIfDirty() {
		if (!cropDirty_) {
			qDebug() << "[ImageItem::commitCropIfDirty] cropDirty_ is false, returning early";
			return;
		}
		qDebug() << "[ImageItem::commitCropIfDirty] Committing crop for index" << shapeIndex() << "cropRect01:" << cropRect01_;
		cropDirty_ = false;
		const int idx = shapeIndex();
		const QRectF cr = cropRect01_;
		auto cb = onCropChanged;
		if (!cb) {
			qDebug() << "[ImageItem::commitCropIfDirty] onCropChanged callback is null!";
			return;
		}
		qDebug() << "[ImageItem::commitCropIfDirty] Calling onCropChanged callback";
		QTimer::singleShot(0, [cb, idx, cr]() {
			qDebug() << "[ImageItem::commitCropIfDirty] Inside timer callback, calling onCropChanged(" << idx << "," << cr << ")";
			if (cb) cb(idx, cr);
		});
	}

	QPixmap pixmap_;
	QImage fullImage_;
	bool hasFullImage_ = false;
	QRectF rect_;
	bool hasClipPath_ = false;
	QPainterPath clipPath_;
	bool cropEnabled_ = false;
	QRectF cropRect01_ = QRectF(0.0, 0.0, 1.0, 1.0);
	bool cropEditMode_ = false;
	double cropAspect_ = 0.0; // w/h, 0 => free
	bool cropDragging_ = false;
	bool cropResizing_ = false;
	Handle activeHandle_ = Handle::None;
	bool cropDirty_ = false;
	QPointF cropStartLocal_{0, 0};
	QRectF cropStartRect01_;
	QTimer cropCommitTimer_;

	// Badge for indicating retained full-resolution image (on-demand mode)
	QTimer badgeFlashTimer_;
	double badgeAlpha_ = 1.0;
	int badgeFlashStep_ = 0;

	// Prevent concurrent full-pixmap conversions on the GUI thread.
	std::atomic<bool> convertingFullPixmap_ { false };
	// Used to track when the first paint after a pixmap change occurs (for diagnostics).
	mutable std::atomic<bool> firstPaintPending_ { false };
};

class TextItem final : public IndexedItemBase {
public:
	TextItem(int shapeIndex,
			QString text,
			QFont font,
			QColor color,
			laserapp::TextAlign align,
			double lineHeight,
			bool textVertical,
			double arcRadius,
			bool hasArcCenter,
			QPointF arcCenter,
			QPointF baseline,
			const QPointF &initialTranslate)
		: IndexedItemBase(shapeIndex),
		  text_(std::move(text)),
		  font_(std::move(font)),
		  color_(std::move(color)),
		  textAlign_(align),
		  lineHeight_(lineHeight),
		  textVertical_(textVertical),
		  arcRadius_(arcRadius),
		  hasArcCenter_(hasArcCenter),
		  arcCenter_(arcCenter),
		  baseline_(baseline) {
		setCacheMode(QGraphicsItem::NoCache);
		setPos(initialTranslate);
		updateBounds();
	}

	QRectF boundingRect() const override {
		QRectF r = bounds_;
		const qreal pad = 2.0;
		r.adjust(-pad, -pad, pad, pad);
		return r;
	}

	QPainterPath shape() const override {
		QPainterPath p;
		p.addRect(bounds_);
		return p;
	}

	void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override {
		painter->save();
		painter->setRenderHint(QPainter::TextAntialiasing, true);
		painter->setFont(font_);
		QPen pen(color_.isValid() ? color_ : Qt::white);
		pen.setCosmetic(true);
		pen.setWidthF(1.0);
		painter->setPen(pen);
		if (qFuzzyIsNull(arcRadius_)) {
			const QStringList lines = text_.split('\n');
			QFontMetricsF fm(font_);
			const double lh = (lineHeight_ > 1e-9) ? lineHeight_ : fm.height();
			int row = 0;
			for (const QString &line : lines) {
				if (textVertical_) {
					for (qsizetype ci = 0; ci < line.size(); ++ci) {
						const QString ch = line.mid(ci, 1);
						const QPointF base(baseline_.x(), baseline_.y() + row * lh);
						painter->drawText(base, ch);
						row++;
					}
					row++;
					continue;
				}
				double dx = 0.0;
				const double w = fm.horizontalAdvance(line);
				if (textAlign_ == laserapp::TextAlign::Center) {
					dx = -w * 0.5;
				} else if (textAlign_ == laserapp::TextAlign::Right) {
					dx = -w;
				}
				const QPointF base(baseline_.x() + dx, baseline_.y() + row * lh);
				painter->drawText(base, line);
				row++;
			}
		} else {
			const double R = arcRadius_;
			const QPointF center(baseline_.x(), baseline_.y() + R);
			QFontMetricsF fm(font_);
			double s = 0.0;
			// Start at the top of the circle so tangent points +X.
			const double startTheta = -M_PI_2;
			const QString arcText = text_.split('\n').join(" ");
			for (qsizetype i = 0; i < arcText.size(); ++i) {
				const QString ch = arcText.mid(i, 1);
				const double adv = fm.horizontalAdvance(ch);
				const double midS = s + adv * 0.5;
				const double theta = startTheta + (midS / R);
				const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
				const double rot = theta + M_PI_2;

				QPainterPath glyph;
				glyph.addText(0.0, 0.0, font_, ch);
				if (!glyph.isEmpty()) {
					QTransform tr;
					tr.translate(pt.x(), pt.y());
					tr.rotateRadians(rot);
					tr.translate(-adv * 0.5, 0.0);
					painter->drawPath(tr.map(glyph));
				}
				s += adv;
			}
		}

		// Selection highlight is drawn by SvgView::drawForeground() to avoid duplicates
		painter->restore();
	}

	void setText(QString t) {
		text_ = std::move(t);
		prepareGeometryChange();
		updateBounds();
		update();
	}

	QPointF baselineLocal() const { return baseline_; }
	double arcRadiusLocal() const { return arcRadius_; }
	bool hasArcCenterLocal() const { return hasArcCenter_; }
	QPointF arcCenterLocal() const { return arcCenter_; }

	void setBaseline(QPointF b) {
		if (QLineF(b, baseline_).length() < 1e-9) {
			return;
		}
		baseline_ = b;
		prepareGeometryChange();
		updateBounds();
		update();
	}

	void setArcCenter(bool hasCenter, QPointF c) {
		const bool same = (hasArcCenter_ == hasCenter) && (QLineF(c, arcCenter_).length() < 1e-9);
		if (same) {
			return;
		}
		hasArcCenter_ = hasCenter;
		arcCenter_ = c;
		prepareGeometryChange();
		updateBounds();
		update();
	}

	void setArcRadius(double r) {
		if (qFuzzyCompare(r + 1.0, arcRadius_ + 1.0)) {
			return;
		}
		arcRadius_ = r;
		prepareGeometryChange();
		updateBounds();
		update();
	}

protected:
	void appendSnapPointsLocal(QVector<QPointF> &outLocal) const override {
		IndexedItemBase::appendSnapPointsLocal(outLocal);
		outLocal.push_back(baseline_);
		if (!qFuzzyIsNull(arcRadius_)) {
			outLocal.push_back(effectiveArcCenter());
		}
	}

private:
	QPointF effectiveArcCenter() const {
		if (hasArcCenter_) {
			return arcCenter_;
		}
		return QPointF(baseline_.x(), baseline_.y() + arcRadius_);
	}

	QPainterPath buildArcPath() const {
		QPainterPath out;
		if (text_.isEmpty() || qFuzzyIsNull(arcRadius_)) {
			return out;
		}
		const double R = arcRadius_;
		const QPointF center = effectiveArcCenter();
		QFontMetricsF fm(font_);
		double s = 0.0;
		const double startTheta = -M_PI_2;
		const QString arcText = text_.split('\n').join(" ");
		for (qsizetype i = 0; i < arcText.size(); ++i) {
			const QString ch = arcText.mid(i, 1);
			const double adv = fm.horizontalAdvance(ch);
			const double midS = s + adv * 0.5;
			const double theta = startTheta + (midS / R);
			const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
			const double rot = theta + M_PI_2;
			QPainterPath glyph;
			glyph.addText(0.0, 0.0, font_, ch);
			if (!glyph.isEmpty()) {
				QTransform tr;
				tr.translate(pt.x(), pt.y());
				tr.rotateRadians(rot);
				tr.translate(-adv * 0.5, 0.0);
				out.addPath(tr.map(glyph));
			}
			s += adv;
		}
		return out;
	}

	void updateBounds() {
		QFontMetricsF fm(font_);
		if (qFuzzyIsNull(arcRadius_)) {
			QRectF total;
			const QStringList lines = text_.split('\n');
			const double lh = (lineHeight_ > 1e-9) ? lineHeight_ : fm.height();
			int row = 0;
			for (const QString &line : lines) {
				if (textVertical_) {
					for (qsizetype ci = 0; ci < line.size(); ++ci) {
						const QString ch = line.mid(ci, 1);
						QRectF r = fm.tightBoundingRect(ch);
						r.translate(baseline_.x(), baseline_.y() + row * lh);
						total = total.isNull() ? r : total.united(r);
						row++;
					}
					row++;
					continue;
				}
				QRectF r = fm.tightBoundingRect(line);
				double dx = 0.0;
				if (textAlign_ == laserapp::TextAlign::Center) {
					dx = -r.width() * 0.5;
				} else if (textAlign_ == laserapp::TextAlign::Right) {
					dx = -r.width();
				}
				r.translate(baseline_.x() + dx, baseline_.y() + row * lh);
				total = total.isNull() ? r : total.united(r);
				row++;
			}
			bounds_ = total;
		} else {
			const QPainterPath p = buildArcPath();
			if (!p.isEmpty()) {
				bounds_ = p.boundingRect();
			} else {
				QRectF r = fm.tightBoundingRect(text_);
				bounds_ = r.translated(baseline_);
			}
		}
	}

	QString text_;
	QFont font_;
	QColor color_;
	laserapp::TextAlign textAlign_ = laserapp::TextAlign::Left;
	double lineHeight_ = 0.0;
	bool textVertical_ = false;
	double arcRadius_ = 0.0;
	bool hasArcCenter_ = false;
	QPointF arcCenter_{0, 0};
	QPointF baseline_{0, 0};
	QRectF bounds_;
};

} // namespace laserapp
