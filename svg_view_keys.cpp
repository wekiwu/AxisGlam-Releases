// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>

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
				const uint64_t gen = structuredGeneration_;
				QTimer::singleShot(0, this, [this, cb, moves, gen]() {
					if (gen != structuredGeneration_) return;
					for (const auto &m : moves) {
						cb(std::get<0>(m), std::get<1>(m), std::get<2>(m));
					}
				});
			}
			if (tool_ == Tool::EditNodes) {
				updateNodeHandles();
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

