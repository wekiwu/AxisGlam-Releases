// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "camera_overlay_item.h"
#include "svg_view_internal.h"

#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>

#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFontComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QRubberBand>
#include <QtWidgets/QScrollBar>

#include <cmath>
#include <limits>
void SvgView::mousePressEvent(QMouseEvent *event) {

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

	// Notify listeners of any left-button canvas press (e.g., to dismiss overlay panels)
	if (event->button() == Qt::LeftButton && onCanvasPressed)
		onCanvasPressed();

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
		// Click missed all handles â€” consume the event so the base class doesn't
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
		if (onTextPlacementClicked) {
			onTextPlacementClicked(scenePos);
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

	QGraphicsView::mousePressEvent(event);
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
#ifdef QT_DEBUG
			static bool gridSnapLogged = false;
			if (!gridSnapLogged) {
				qDebug() << "[GridSnap] ACTIVE step=" << step
						 << "snapDist=" << snapDist
						 << "gridStep_=" << gridStep_
						 << "bounds=" << groupMoveStartBounds_;
				gridSnapLogged = true;
			}
#endif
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
