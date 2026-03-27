// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"

#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFontComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLineEdit>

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

	// Suppress context menu during/after right-click drag-to-layer
	if (layerDragPending_ || layerDragging_) {
		event->accept();
		return;
	}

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
