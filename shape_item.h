// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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
#include <QtWidgets/QGraphicsPathItem>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>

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

// ImageItem is defined in image_item.h/cpp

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
