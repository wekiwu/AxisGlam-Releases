// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include <QClipboard>
#include <QMimeData>
#include <QApplication>
#include <QDataStream>
#include <QDialog>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QComboBox>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QSettings>
#include <QCheckBox>
#include "svg_structured.h"
#include "commands.h"
#include "main_helpers.h"
#include "clipboard_helpers.h"

static QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p) {
	return main_helpers::pathPolygonsPreferFill(p);
}

// Clipboard constants (must match values in main.cpp)
constexpr quint32 kClipboardMagic = 0x4C41534; // "LAS" in hex + version marker
constexpr quint16 kClipboardVersion = 1;
constexpr const char *kClipboardMimeShapes = "application/x-axisglam-shapes";

// Deserialize shapes from clipboard data
bool MainWindow::deserializeShapesFromClipboard(const QByteArray &bytes, QVector<laserapp::SvgShape> &outShapes) {

	outShapes.clear();

	QDataStream ds(bytes);

	ds.setVersion(QDataStream::Qt_6_0);

	quint32 magic = 0;

	quint16 ver = 0;

	ds >> magic;

	ds >> ver;

	if (ds.status() != QDataStream::Ok || magic != kClipboardMagic || ver != kClipboardVersion) {

		return false;

	}

	quint32 n = 0;

	ds >> n;

	if (ds.status() != QDataStream::Ok || n > 100000) {

		return false;

	}

	outShapes.reserve(static_cast<int>(n));

	for (quint32 i = 0; i < n; ++i) {

		laserapp::SvgShape s;

		qint32 type = 0;

		qint32 strokeStyle = 0;

		qint32 fillRule = 0;

		qint32 layerIndex = 0;

		ds >> type;

		ds >> s.id;

		ds >> s.style.stroke;

		ds >> s.style.strokeWidth;

		ds >> strokeStyle;

		ds >> s.style.fill;

		ds >> s.style.fillNone;

		ds >> fillRule;

		ds >> s.translate;

		ds >> s.transform;

		ds >> layerIndex;

		ds >> s.hasClipPath;

		ds >> s.clipPath;

		ds >> s.rect;

		ds >> s.p1;

		ds >> s.p2;

		ds >> s.points;

		ds >> s.path;

		ds >> s.text;

		ds >> s.fontSize;

		ds >> s.fontFamily;

		ds >> s.textArcRadius;

		ds >> s.hasTextArcCenter;

		ds >> s.textArcCenter;

		ds >> s.href;

		// Crop parameters (for images) - added for crop support
		qint32 cropPreset = 0;
		ds >> s.cropEnabled;
		ds >> cropPreset;
		ds >> s.cropRect01;

		if (ds.status() != QDataStream::Ok) {

			outShapes.clear();

			return false;

		}

		s.type = static_cast<laserapp::SvgShapeType>(type);
		s.cropPreset = static_cast<int>(cropPreset);

		s.style.strokeStyle = static_cast<Qt::PenStyle>(strokeStyle);

		s.style.fillRule = static_cast<Qt::FillRule>(fillRule);

		s.layerIndex = static_cast<int>(layerIndex);

		outShapes.push_back(std::move(s));

	}

	return true;

}



void MainWindow::updateClipboardActionEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const bool hasSelection = canEdit && !preview_->selectedShapeIndices().isEmpty();

	if (copyAction_) copyAction_->setEnabled(hasSelection);

	if (arrayCopyAction_) arrayCopyAction_->setEnabled(hasSelection);

	if (deleteSelectionAction_) deleteSelectionAction_->setEnabled(hasSelection);

	if (pasteAction_) {

		bool canPaste = canEdit;

		const QClipboard *cb = QApplication::clipboard();

		const QMimeData *md = cb ? cb->mimeData() : nullptr;

		if (!md || (!md->hasFormat(kClipboardMimeShapes) && !md->hasImage())) {

			canPaste = false;

		}

		pasteAction_->setEnabled(canPaste);

	}

	if (pasteInPlaceAction_) {
		pasteInPlaceAction_->setEnabled(pasteAction_ ? pasteAction_->isEnabled() : false);
	}

}



void MainWindow::copySelectionToClipboard() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Copy requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.isEmpty()) {

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	QVector<laserapp::SvgShape> shapes;

	shapes.reserve(indices.size());

	laserapp::SvgDocument tmp = *structuredDoc_;

	tmp.shapes.clear();

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			continue;

		}

		shapes.push_back(structuredDoc_->shapes[idx]);

		tmp.shapes.push_back(structuredDoc_->shapes[idx]);

	}

	if (shapes.isEmpty()) {

		return;

	}



	QClipboard *cb = QApplication::clipboard();

	if (!cb) {

		return;

	}

	auto *md = new QMimeData();

	const QByteArray payload = serializeShapesToClipboard(shapes);

	md->setData(kClipboardMimeShapes, payload);

	md->setText(laserapp::documentToSvg(tmp));

	cb->setMimeData(md);

	lastClipboardPayload_ = payload;

	pasteSerial_ = 0;

	statusBar()->showMessage(QString("Copied %1 object(s).").arg(shapes.size()), 1500);

	updateClipboardActionEnabled();

}



void MainWindow::pasteFromClipboard(bool inPlace) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Paste requires structured edit (simple SVG).", 5000);

		return;

	}

	const QClipboard *cb = QApplication::clipboard();

	const QMimeData *md = cb ? cb->mimeData() : nullptr;

	if (!md) return;

	// Handle clipboard image data (e.g. from Print Screen, image editors)
	if (!md->hasFormat(kClipboardMimeShapes) && md->hasImage()) {
		const QImage img = qvariant_cast<QImage>(md->imageData());
		if (!img.isNull() && preview_ && preview_->onImagesDropped) {
			const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
			const QString tempPath = QDir(tempDir).filePath(
				QString("LaserApp_paste_%1.png").arg(QDateTime::currentMSecsSinceEpoch()));
			if (img.save(tempPath, "PNG")) {
				preview_->onImagesDropped(QStringList{tempPath});
				statusBar()->showMessage("Pasted image from clipboard.", 5000);
			}
		}
		return;
	}

	if (!md->hasFormat(kClipboardMimeShapes)) return;

	const QByteArray payload = md->data(kClipboardMimeShapes);

	QVector<laserapp::SvgShape> shapes;

	if (!deserializeShapesFromClipboard(payload, shapes) || shapes.isEmpty()) {

		return;

	}

	if (payload != lastClipboardPayload_) {

		lastClipboardPayload_ = payload;

		pasteSerial_ = 0;

	}

	const int step = inPlace ? 0 : ++pasteSerial_;

	const QPointF offset(inPlace ? 0.0 : 5.0 * step, inPlace ? 0.0 : 5.0 * step);



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (after.layers.isEmpty()) {

		laserapp::SvgLayer layer;

		layer.name = "Layer 1";

		layer.color = Qt::white;

		after.layers.push_back(layer);

	}

	int fallbackLayer = activeLayerIndex_;

	if (fallbackLayer < 0 || fallbackLayer >= after.layers.size()) {

		fallbackLayer = 0;

	}



	const int startIndex = after.shapes.size();

	QVector<int> newSelection;

	newSelection.reserve(shapes.size());

	for (int i = 0; i < shapes.size(); ++i) {

		laserapp::SvgShape s = shapes[i];

		s.translate += offset;

		if (s.layerIndex < 0 || s.layerIndex >= after.layers.size()) {

			s.layerIndex = fallbackLayer;

		}

		after.shapes.push_back(std::move(s));

		newSelection.push_back(startIndex + i);

	}



	pendingReselectIndices_ = newSelection;

	undoStack_.push(new ReplaceDocumentCommand(this, "Paste", before, after));

	statusBar()->showMessage(QString("Pasted %1 object(s).").arg(shapes.size()), 1500);

}



void MainWindow::autoArrangeSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Auto-arrange requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.isEmpty()) {

		statusBar()->showMessage("Select shapes to auto-arrange.", 5000);

		return;

	}

	std::sort(indices.begin(), indices.end());

	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Auto-Arrange"));

	auto *layout = new QVBoxLayout(&dlg);

	layout->setContentsMargins(10, 10, 10, 10);

	layout->setSpacing(8);

	auto *form = new QFormLayout();

	layout->addLayout(form);



	auto *spacingSpin = new QDoubleSpinBox(&dlg);

	spacingSpin->setRange(0.0, 100.0);

	spacingSpin->setDecimals(2);

	spacingSpin->setValue(2.0);

	spacingSpin->setSuffix(" mm");

	form->addRow(QStringLiteral("Spacing"), spacingSpin);



	auto *orderCombo = new QComboBox(&dlg);

	orderCombo->addItem(QStringLiteral("Largest first (NFDH)"), 0);

	orderCombo->addItem(QStringLiteral("Smallest first"), 1);

	form->addRow(QStringLiteral("Order"), orderCombo);



	auto *rotateCb = new QCheckBox(QStringLiteral("Allow 90° rotation"), &dlg);

	rotateCb->setToolTip(QStringLiteral("Rotate shapes 90° if it helps them fit better on each shelf row."));

	rotateCb->setChecked(false);

	form->addRow(QString(), rotateCb);



	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	layout->addWidget(buttons);

	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) return;



	const double spacing = spacingSpin->value();

	const bool allowRotate = rotateCb->isChecked();

	const QRectF wa = preview_->workAreaRect();

	if (!wa.isValid() || wa.isEmpty()) {

		statusBar()->showMessage("Work area not available.", 5000);

		return;

	}



	struct Item {

		int idx = -1;

		QRectF bounds;

	};

	QVector<Item> items;

	items.reserve(indices.size());

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		const QRectF b = shapeToScenePath(structuredDoc_->shapes[idx]).boundingRect();

		if (!b.isValid() || b.isEmpty()) continue;

		items.push_back(Item{idx, b});

	}

	if (items.isEmpty()) {

		statusBar()->showMessage("No valid shapes to arrange.", 5000);

		return;

	}



	// NFDH (Next-Fit Decreasing Height) bin-pack:
	// Sort by the larger dimension descending so tall/wide items anchor each shelf row.
	// This consistently outperforms an area-sort for heterogeneous piece collections.
	const bool largestFirst = (orderCombo->currentData().toInt() == 0);

	std::sort(items.begin(), items.end(), [&](const Item &a, const Item &b) {
		const double dimA = std::max(a.bounds.width(), a.bounds.height());
		const double dimB = std::max(b.bounds.width(), b.bounds.height());
		return largestFirst ? (dimA > dimB) : (dimA < dimB);
	});



	auto before = *structuredDoc_;

	auto after = *structuredDoc_;

	// Shelf-packing state
	double shelfY   = wa.top();   // top-left Y of the current shelf
	double shelfH   = 0.0;        // maximum item height seen on this shelf
	double cursorX  = wa.left();  // current X cursor within the shelf
	int placed = 0;

	for (const auto &it : items) {

		const double origW = it.bounds.width();

		const double origH = it.bounds.height();

		// Determine best orientation for this item on the current shelf.
		// Prefer the orientation that fits width-wise and minimises shelf height growth.
		double itemW = origW;

		double itemH = origH;

		bool rotate = false;

		// Try fitting without rotation first; if it doesn't fit, try rotated.
		if (allowRotate) {

			const bool fitsNormal  = (cursorX + origW <= wa.right() + 1e-6);

			const bool fitsRotated = (cursorX + origH <= wa.right() + 1e-6);

			if (!fitsNormal && fitsRotated) {

				rotate = true;

				itemW = origH;

				itemH = origW;

			} else if (fitsNormal && fitsRotated) {

				// Both fit: choose the orientation with smaller height to save shelf space.
				if (origH > origW) {

					// Rotating turns the tall item on its side → shorter shelf impact.
					rotate = true;

					itemW = origH;

					itemH = origW;

				}

			}

		}

		// If the item still doesn't fit horizontally, start a new shelf.
		if (cursorX + itemW > wa.right() + 1e-6) {

			shelfY += shelfH + spacing;

			shelfH  = 0.0;

			cursorX = wa.left();

			// Re-evaluate rotation for the new (empty) shelf start.
			if (allowRotate) {

				const bool fits0 = (cursorX + origW <= wa.right() + 1e-6);

				const bool fits90 = (cursorX + origH <= wa.right() + 1e-6);

				rotate = false;

				itemW  = origW;

				itemH  = origH;

				if (!fits0 && fits90) {

					rotate = true;

					itemW = origH;

					itemH = origW;

				} else if (fits0 && fits90 && origH > origW) {

					rotate = true;

					itemW = origH;

					itemH = origW;

				}

			} else {

				itemW = origW;

				itemH = origH;

				rotate = false;

			}

		}

		// If the item is still too wide for the work area entirely, skip it.
		if (cursorX + itemW > wa.right() + 1e-6) continue;

		// If vertical overflow, stop packing.
		if (shelfY + itemH > wa.bottom() + 1e-6) break;

		// Build the transform: translate (and optionally rotate 90° CW) to (cursorX, shelfY).
		if (rotate) {

			// 90° CW rotation about the original bounding-box centre, then translate
			// the new top-left (origH × origW) to (cursorX, shelfY).
			const QPointF origCenter = it.bounds.center();

			// After 90° CW rotation about origCenter:
			//   new half-extents: (origH/2, origW/2)
			//   new top-left:     (origCenter.x - origH/2, origCenter.y - origW/2)
			const QPointF newTopLeft(origCenter.x() - origH / 2.0,
									 origCenter.y() - origW / 2.0);

			QTransform rot;

			rot.translate(origCenter.x(), origCenter.y());

			rot.rotate(90.0);          // CW in Qt (Y-down) scene space

			rot.translate(-origCenter.x(), -origCenter.y());

			const QPointF trans(cursorX - newTopLeft.x(), shelfY - newTopLeft.y());

			const QTransform combined = rot * QTransform::fromTranslate(trans.x(), trans.y());

			applyTransformToShape(after.shapes[it.idx], combined);

		} else {

			const QPointF delta(cursorX - it.bounds.left(), shelfY - it.bounds.top());

			applyTransformToShape(after.shapes[it.idx], QTransform::fromTranslate(delta.x(), delta.y()));

		}

		cursorX += itemW + spacing;

		shelfH  = std::max(shelfH, itemH);

		++placed;

	}

	if (placed == 0) {

		statusBar()->showMessage("No shapes fit in the work area.", 5000);

		return;

	}

	pendingReselectIndices_ = indices;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Auto-Arrange"), before, after));

	statusBar()->showMessage(QString("Auto-arranged %1 shape(s).").arg(placed), 5000);

}



void MainWindow::groupSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Group requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.size() < 2) return;

	std::sort(sel.begin(), sel.end());

	sel.erase(std::unique(sel.begin(), sel.end()), sel.end());

	if (sel.size() < 2) return;



	int maxGid = 0;

	for (const auto &s : structuredDoc_->shapes) {

		maxGid = qMax(maxGid, s.groupId);

	}

	const int newGid = maxGid + 1;



	const laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	for (int idx : sel) {

		if (idx < 0 || idx >= after.shapes.size()) continue;

		after.shapes[idx].groupId = newGid;

	}

	pendingReselectIndices_ = sel;

	undoStack_.push(new ReplaceDocumentCommand(this, "Group", before, after));

}



void MainWindow::ungroupSelection() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Ungroup requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.isEmpty()) return;

	std::sort(sel.begin(), sel.end());

	sel.erase(std::unique(sel.begin(), sel.end()), sel.end());



	QSet<int> groupIds;

	for (int idx : sel) {

		if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

			const int gid = structuredDoc_->shapes[idx].groupId;

			if (gid > 0) groupIds.insert(gid);

		}

	}

	if (groupIds.isEmpty()) return;



	const laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	for (auto &shape : after.shapes) {

		if (shape.groupId > 0 && groupIds.contains(shape.groupId)) {

			shape.groupId = 0;

		}

	}

	pendingReselectIndices_ = sel;

	undoStack_.push(new ReplaceDocumentCommand(this, "Ungroup", before, after));

}



void MainWindow::arrangeSelection(ArrangeOp op) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Arrange requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());



	const laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;



	QSet<int> selectedSet;

	selectedSet.reserve(selected.size());

	for (int idx : selected) selectedSet.insert(idx);

	QSet<int> selectedGroupIds;
	for (int idx : selected) {
		if (idx >= 0 && idx < after.shapes.size()) {
			const int gid = after.shapes[idx].groupId;
			if (gid > 0) {
				selectedGroupIds.insert(gid);
			}
		}
	}



	struct Item {

		laserapp::SvgShape shape;

		bool selected = false;

		int origGlobalIndex = -1;

		int unitKey = 0;

	};

	struct ArrangeUnit {
		QVector<Item> items;
		bool selected = false;
	};



	QHash<int, QVector<int>> layerToPositions;

	layerToPositions.reserve(after.layers.size());

	for (int i = 0; i < after.shapes.size(); ++i) {

		const int li = after.shapes[i].layerIndex;

		layerToPositions[li].push_back(i);

	}



	QVector<int> newSelection;

	newSelection.reserve(selected.size());

	bool changed = false;



	auto reorderUnits = [&](QVector<ArrangeUnit> &units) {

		switch (op) {

			case ArrangeOp::BringForward: {

				for (int i = units.size() - 2; i >= 0; --i) {

					if (units[i].selected && !units[i + 1].selected) {

						std::swap(units[i], units[i + 1]);

						changed = true;

					}

				}

				break;

			}

			case ArrangeOp::SendBackward: {

				for (int i = 1; i < units.size(); ++i) {

					if (units[i].selected && !units[i - 1].selected) {

						std::swap(units[i], units[i - 1]);

						changed = true;

					}

				}

				break;

			}

			case ArrangeOp::BringToFront: {

				// If any selected item has a non-selected after it, we'll change ordering.

				for (int i = 0; i + 1 < units.size(); ++i) {

					if (units[i].selected && !units[i + 1].selected) {

						changed = true;

						break;

					}

				}

				QVector<ArrangeUnit> out;

				out.reserve(units.size());

				for (const auto &it : units) {

					if (!it.selected) out.push_back(it);

				}

				for (const auto &it : units) {

					if (it.selected) out.push_back(it);

				}

				units = std::move(out);

				break;

			}

			case ArrangeOp::SendToBack: {

				for (int i = 0; i + 1 < units.size(); ++i) {

					if (!units[i].selected && units[i + 1].selected) {

						changed = true;

						break;

					}

				}

				QVector<ArrangeUnit> out;

				out.reserve(units.size());

				for (const auto &it : units) {

					if (it.selected) out.push_back(it);

				}

				for (const auto &it : units) {

					if (!it.selected) out.push_back(it);

				}

				units = std::move(out);

				break;

			}

		}

	};



	for (auto it = layerToPositions.begin(); it != layerToPositions.end(); ++it) {

		const QVector<int> &positions = it.value();

		if (positions.isEmpty()) {

			continue;

		}

		QVector<Item> items;

		items.reserve(positions.size());

		bool anySelected = false;

		for (int pos : positions) {

			Item item;

			item.shape = after.shapes[pos];

			item.origGlobalIndex = pos;
			const int gid = item.shape.groupId;
			if (gid > 0 && selectedGroupIds.contains(gid)) {
				item.selected = true;
				item.unitKey = gid;
			} else {
				item.selected = selectedSet.contains(pos);
				item.unitKey = -(pos + 1);
			}

			anySelected = anySelected || item.selected;

			items.push_back(std::move(item));

		}

		if (!anySelected || items.size() < 2) {

			continue;

		}

		QVector<int> origIds;

		origIds.reserve(items.size());

		for (const auto &it2 : items) origIds.push_back(it2.origGlobalIndex);

		QVector<ArrangeUnit> units;
		QHash<int, int> unitIndexByKey;
		for (const auto &item : items) {
			auto existing = unitIndexByKey.find(item.unitKey);
			if (existing == unitIndexByKey.end()) {
				ArrangeUnit unit;
				unit.selected = item.selected;
				unit.items.push_back(item);
				const int newIndex = units.size();
				units.push_back(std::move(unit));
				unitIndexByKey.insert(item.unitKey, newIndex);
			} else {
				ArrangeUnit &unit = units[existing.value()];
				unit.selected = unit.selected || item.selected;
				unit.items.push_back(item);
			}
		}

		reorderUnits(units);

		QVector<Item> reorderedItems;
		reorderedItems.reserve(items.size());
		for (const auto &unit : units) {
			for (const auto &item : unit.items) {
				reorderedItems.push_back(item);
			}
		}



		if (!changed) {

			// If our quick heuristic didn't mark a change, compare IDs.

			QVector<int> newIds;

			newIds.reserve(reorderedItems.size());

			for (const auto &it2 : reorderedItems) newIds.push_back(it2.origGlobalIndex);

			if (newIds != origIds) {

				changed = true;

			}

		}



		for (int i = 0; i < reorderedItems.size(); ++i) {

			const int pos = positions[i];

			after.shapes[pos] = reorderedItems[i].shape;

			if (reorderedItems[i].selected) {

				newSelection.push_back(pos);

			}

		}

	}



	if (!changed) {

		return;

	}

	pendingReselectIndices_ = newSelection;



	QString label;

	switch (op) {

		case ArrangeOp::BringForward:

			label = "Bring Forward";

			break;

		case ArrangeOp::SendBackward:

			label = "Send Backward";

			break;

		case ArrangeOp::BringToFront:

			label = "Bring To Front";

			break;

		case ArrangeOp::SendToBack:

			label = "Send To Back";

			break;

	}

	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));

	statusBar()->showMessage(label, 1500);

}



void MainWindow::deleteSelection() {

	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Delete requires structured edit (simple SVG).", 5000);

		return;

	}

	// Avoid hijacking Delete while typing in spinboxes/line edits.

	if (auto *fw = QApplication::focusWidget(); fw && fw->inherits("QLineEdit")) {

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select one or more shapes first.", 2000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	// Remove from back to front to preserve indices.

	for (int i = selected.size() - 1; i >= 0; --i) {

		const int idx = selected[i];

		if (idx < 0 || idx >= after.shapes.size()) {

			continue;

		}

		after.shapes.removeAt(idx);

	}

	pendingReselectIndices_.clear();

	// Clear selection before applying the delete command, so the selection change
	// callback triggers with an empty selection (same as deselecting).
	if (preview_) {

		preview_->setSelectedShapeIndices(QVector<int>());

	}

	undoStack_.push(new ReplaceDocumentCommand(this, "Delete", before, after));

	statusBar()->showMessage("Deleted selection.", 2000);

}



bool MainWindow::selectionBounds(const QVector<int> &selected, QRectF &outBounds) const {

	if (!structuredDoc_.has_value()) {

		return false;

	}

	QRectF bounds;

	bool any = false;

	for (int idx : selected) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			continue;

		}

		const QRectF b = shapeToScenePath(structuredDoc_->shapes[idx]).boundingRect();

		if (!b.isValid() || b.isEmpty()) {

			continue;

		}

		bounds = any ? (bounds | b) : b;

		any = true;

	}

	if (!any || bounds.width() <= 0.0 || bounds.height() <= 0.0) {

		return false;

	}

	outBounds = bounds;

	return true;

}
void MainWindow::commitTextBend(int shapeIndex, QPointF baseline, bool hasCenter, QPointF center, double arcRadius, const QString &label) {

		if (!structuredDoc_.has_value()) {

			return;

		}

		if (shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {

			return;

		}

		if (structuredDoc_->shapes[shapeIndex].type != laserapp::SvgShapeType::Text) {

			return;

		}

		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		after.shapes[shapeIndex].p1 = baseline;

		after.shapes[shapeIndex].textArcRadius = arcRadius;

		after.shapes[shapeIndex].hasTextArcCenter = hasCenter;

		after.shapes[shapeIndex].textArcCenter = center;

		pendingReselectIndices_.clear();

		pendingReselectIndices_.push_back(shapeIndex);

		undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	}

void MainWindow::createMaskForSelection() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Mask requires structured edit (simple SVG).", 5000);

			return;

		}

		QVector<int> selected = preview_->selectedShapeIndices();

		if (selected.isEmpty()) {

			statusBar()->showMessage("Select one or more shapes first.", 2000);

			return;

		}

		std::sort(selected.begin(), selected.end());

		selected.erase(std::unique(selected.begin(), selected.end()), selected.end());



		QRectF bounds;

		if (!selectionBounds(selected, bounds)) {

			statusBar()->showMessage("Cannot determine selection bounds.", 5000);

			return;

		}



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Create Mask"));

		auto *outer = new QVBoxLayout(&dlg);

		auto *form = new QFormLayout();

		outer->addLayout(form);



		auto *marginSpin = new QDoubleSpinBox(&dlg);

		marginSpin->setRange(0.0, 200.0);

		marginSpin->setDecimals(2);

		marginSpin->setSuffix(" mm");

		marginSpin->setValue(0.5);

		form->addRow("Margin:", marginSpin);



		auto *newLayerCheck = new QCheckBox("Put mask on a new layer behind selection", &dlg);

		newLayerCheck->setChecked(true);

		form->addRow(newLayerCheck);



		auto *outputCheck = new QCheckBox("Output enabled", &dlg);

		outputCheck->setChecked(false);

		form->addRow(outputCheck);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted) {

			return;

		}



		const double m = marginSpin->value();

		QRectF maskRect = bounds.adjusted(-m, -m, m, m);

		if (maskRect.width() <= 0.0 || maskRect.height() <= 0.0) {

			statusBar()->showMessage("Mask rect has invalid size.", 2000);

			return;

		}



		const laserapp::SvgDocument before = *structuredDoc_;

		auto after = *structuredDoc_;



		int targetLayer = qBound(0, activeLayerIndex_, after.layers.size() - 1);

		if (newLayerCheck->isChecked()) {

			// Place the new mask layer *behind* the deepest selected layer.

			int maxLi = 0;

			for (int idx : selected) {

				if (idx < 0 || idx >= before.shapes.size()) continue;

				maxLi = qMax(maxLi, qBound(0, before.shapes[idx].layerIndex, before.layers.size() - 1));

			}

			const int insertPos = qBound(0, maxLi + 1, after.layers.size());

			laserapp::SvgLayer layer;

			layer.name = QStringLiteral("Mask");

			layer.color = generatorNeutral(0.82);

			layer.opType = laserapp::LayerOperationType::Label;

			layer.engraveMode = laserapp::EngraveMode::Line;

			after.layers.insert(insertPos, layer);

			for (auto &s : after.shapes) {

				if (s.layerIndex >= insertPos) {

					s.layerIndex += 1;

				}

			}

			targetLayer = insertPos;

			activeLayerIndex_ = targetLayer;

		}



		laserapp::SvgShape s;

		s.type = laserapp::SvgShapeType::Rect;

		s.layerIndex = targetLayer;

		s.rect = maskRect;

		s.outputEnabled = outputCheck->isChecked();

		s.style.fillNone = false;

		s.style.fill = QColor(255, 255, 255);

		s.style.stroke = after.layers[targetLayer].color;

		s.style.strokeWidth = 0.0;

		after.shapes.push_back(s);



		pendingReselectIndices_.clear();

		pendingReselectIndices_.push_back(after.shapes.size() - 1);

		undoStack_.push(new ReplaceDocumentCommand(this, "Create Mask", before, after));

		statusBar()->showMessage("Mask created.", 1500);

	}


// ===== END OF FUNCTION =====

void MainWindow::addTabsToSelection() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Add Tabs requires structured edit (simple SVG).", 5000);

			return;

		}

		QVector<int> indices = preview_->selectedShapeIndices();

		if (indices.isEmpty()) {

			statusBar()->showMessage("Select one or more closed shapes first.", 5000);

			return;

		}

		std::sort(indices.begin(), indices.end());

		indices.erase(std::unique(indices.begin(), indices.end()), indices.end());



		QSettings s;

		const int lastCount = std::clamp(s.value(QStringLiteral("Tabs/count"), 4).toInt(), 1, 200);

		const double lastWidth = std::clamp(s.value(QStringLiteral("Tabs/widthMm"), 3.0).toDouble(), 0.05, 200.0);

		const double lastStart = std::clamp(s.value(QStringLiteral("Tabs/startOffsetMm"), 0.0).toDouble(), 0.0, 1e9);

		const bool lastOuterOnly = s.value(QStringLiteral("Tabs/outerOnly"), true).toBool();

		const double lastMinPerim = std::clamp(s.value(QStringLiteral("Tabs/minPerimeterMm"), 0.0).toDouble(), 0.0, 1e9);



		QDialog dlg(this);

		dlg.setWindowTitle("Add Tabs");

		auto *form = new QFormLayout(&dlg);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *countSpin = new QSpinBox(&dlg);

		countSpin->setRange(1, 200);

		countSpin->setValue(lastCount);

		form->addRow("Tabs", countSpin);



		auto *widthSpin = new QDoubleSpinBox(&dlg);

		widthSpin->setDecimals(3);

		widthSpin->setRange(0.05, 200.0);

		widthSpin->setSingleStep(0.25);

		widthSpin->setSuffix(" mm");

		widthSpin->setValue(lastWidth);

		form->addRow("Tab width", widthSpin);



		auto *startSpin = new QDoubleSpinBox(&dlg);

		startSpin->setDecimals(3);

		startSpin->setRange(0.0, 1e9);

		startSpin->setSingleStep(1.0);

		startSpin->setSuffix(" mm");

		startSpin->setValue(lastStart);

		startSpin->setToolTip("Distance along the perimeter to the center of the first tab (wraps).\nTip: leave at 0 to place a tab at the shape start seam.");

		form->addRow("Start offset", startSpin);



		auto *outerOnlyCheck = new QCheckBox(QStringLiteral("Outer perimeters only"), &dlg);

		outerOnlyCheck->setChecked(lastOuterOnly);

		outerOnlyCheck->setToolTip(QStringLiteral("When enabled, tabs are only placed on outer rings (holes are skipped)."));

		form->addRow(outerOnlyCheck);



		auto *minPerimSpin = new QDoubleSpinBox(&dlg);

		minPerimSpin->setDecimals(3);

		minPerimSpin->setRange(0.0, 1e9);

		minPerimSpin->setSingleStep(1.0);

		minPerimSpin->setSuffix(QStringLiteral(" mm"));

		minPerimSpin->setValue(lastMinPerim);

		minPerimSpin->setToolTip(QStringLiteral("Skip tabbing on perimeters shorter than this.\nSet to 0 to disable."));

		form->addRow(QStringLiteral("Skip tabbing on perimeters <"), minPerimSpin);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		form->addRow(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		if (dlg.exec() != QDialog::Accepted) return;



		const int tabCount = std::clamp(countSpin->value(), 1, 200);

		const double tabWidthMm = std::max(0.0, widthSpin->value());

		const double startOffsetMm = std::max(0.0, startSpin->value());

		const bool outerOnly = outerOnlyCheck->isChecked();

		const double minPerimeterMm = std::max(0.0, minPerimSpin->value());

		if (!(tabWidthMm > 0.0)) {

			statusBar()->showMessage("Add Tabs: tab width must be > 0.", 5000);

			return;

		}



		s.setValue(QStringLiteral("Tabs/count"), tabCount);

		s.setValue(QStringLiteral("Tabs/widthMm"), tabWidthMm);

		s.setValue(QStringLiteral("Tabs/startOffsetMm"), startOffsetMm);

		s.setValue(QStringLiteral("Tabs/outerOnly"), outerOnly);

		s.setValue(QStringLiteral("Tabs/minPerimeterMm"), minPerimeterMm);



		auto dist = [](const QPointF &a, const QPointF &b) { return QLineF(a, b).length(); };

		auto lerpOnSeg = [](const QPointF &a, const QPointF &b, double t) {

			return a + (b - a) * t;

		};

		auto wrap01 = [](double x, double mod) {

			if (mod <= 0.0) return 0.0;

			x = std::fmod(x, mod);

			if (x < 0.0) x += mod;

			return x;

		};



		auto buildExcludeIntervals = [&](double totalL) {

			QVector<QPair<double, double>> intervals;

			if (totalL <= 1e-9) return intervals;

			const double half = 0.5 * tabWidthMm;

			for (int i = 0; i < tabCount; ++i) {

				const double c = wrap01(startOffsetMm + (double(i) * (totalL / double(tabCount))), totalL);

				double a = c - half;

				double b = c + half;

				if (a < 0.0) {

					intervals.push_back({0.0, b});

					intervals.push_back({totalL + a, totalL});

				} else if (b > totalL) {

					intervals.push_back({a, totalL});

					intervals.push_back({0.0, b - totalL});

				} else {

					intervals.push_back({a, b});

				}

			}

			std::sort(intervals.begin(), intervals.end(), [](const auto &x, const auto &y) {

				return x.first < y.first;

			});

			// Merge overlaps.

			QVector<QPair<double, double>> merged;

			for (const auto &iv : intervals) {

				const double a = std::clamp(iv.first, 0.0, totalL);

				const double b = std::clamp(iv.second, 0.0, totalL);

				if (!(b > a + 1e-9)) continue;

				if (merged.isEmpty() || a > merged.last().second + 1e-9) {

					merged.push_back({a, b});

				} else {

					merged.last().second = std::max(merged.last().second, b);

				}

			}

			return merged;

		};



		auto tabbedOpenSubpathsFromClosedPoly = [&](const QVector<QPointF> &ptsIn) {

			QVector<QVector<QPointF>> outSegs;

			QVector<QPointF> pts = ptsIn;

			if (pts.size() >= 2 && pts.first() == pts.last()) pts.removeLast();

			if (pts.size() < 3) return outSegs;

			// Total length.

			double totalL = 0.0;

			for (int i = 0; i < pts.size(); ++i) {

				const QPointF a = pts[i];

				const QPointF b = pts[(i + 1) % pts.size()];

				totalL += dist(a, b);

			}

			if (totalL <= 1e-9) return outSegs;

			if (tabWidthMm * double(tabCount) >= totalL - 1e-6) {

				return outSegs;

			}

			const QVector<QPair<double, double>> exclude = buildExcludeIntervals(totalL);

			if (exclude.isEmpty()) return outSegs;



			auto isInInterval = [&](double p, qsizetype &idx) {

				for (qsizetype i = 0; i < exclude.size(); ++i) {

					if (p >= exclude[i].first - 1e-9 && p < exclude[i].second - 1e-9) {

						idx = i;

						return true;

					}

				}

				idx = 0;

				return false;

			};



			qsizetype intervalIdx = 0;

			bool inExcluded = isInInterval(0.0, intervalIdx);

			double nextBoundary = std::numeric_limits<double>::infinity();

			if (!exclude.isEmpty()) {

				if (inExcluded) nextBoundary = exclude[intervalIdx].second;

				else nextBoundary = exclude[0].first;

			}

			QVector<QPointF> cur;

			auto flush = [&]() {

				if (cur.size() >= 2) {

					// Drop consecutive duplicates.

					QVector<QPointF> cleaned;

					cleaned.reserve(cur.size());

					for (const auto &p : cur) {

						if (cleaned.isEmpty() || cleaned.last() != p) cleaned.push_back(p);

					}

					if (cleaned.size() >= 2) outSegs.push_back(std::move(cleaned));

				}

				cur.clear();

			};



		double pos = 0.0;

		// Determine the first non-excluded interval boundary to aim for if starting outside.

		if (!inExcluded) {

			// Find first interval that starts after 0.

			for (qsizetype i = 0; i < exclude.size(); ++i) {

				if (exclude[i].first > 1e-9) {

					nextBoundary = exclude[i].first;

					intervalIdx = i;

					break;

				}

			}

		}



		for (int ei = 0; ei < pts.size(); ++ei) {

			const QPointF p0 = pts[ei];

			const QPointF p1 = pts[(ei + 1) % pts.size()];

			const double segL = dist(p0, p1);

			if (segL <= 1e-12) continue;

			double segPos = 0.0;

			while (segPos < segL - 1e-12) {

				const double boundaryPos = nextBoundary - pos;

				if (std::isfinite(nextBoundary) && boundaryPos <= 1e-9) {

					// Toggle state at boundary.

					if (inExcluded) {

						// Move to next interval start.

						inExcluded = false;

						intervalIdx = std::min(intervalIdx + 1, exclude.size());

						if (intervalIdx < exclude.size()) nextBoundary = exclude[intervalIdx].first;

						else nextBoundary = std::numeric_limits<double>::infinity();

					} else {

						// Enter excluded region.

						flush();

						inExcluded = true;

						if (intervalIdx < exclude.size()) nextBoundary = exclude[intervalIdx].second;

						else nextBoundary = std::numeric_limits<double>::infinity();

					}

					continue;

				}



				double step = segL - segPos;

				if (std::isfinite(nextBoundary)) {

					step = std::min(step, std::max(0.0, boundaryPos));

				}

				if (step <= 1e-12) {

					// Nothing to do; advance slightly.

					break;

				}



				if (!inExcluded) {

					const double t0 = segPos / segL;

					const double t1 = (segPos + step) / segL;

					const QPointF a = (segPos <= 1e-12) ? p0 : lerpOnSeg(p0, p1, t0);

					const QPointF b = lerpOnSeg(p0, p1, t1);

					if (cur.isEmpty()) cur.push_back(a);

					cur.push_back(b);

				}



				segPos += step;

				pos += step;

				if (pos > totalL - 1e-9) {

					pos = totalL;

					break;

				}

			}

		}

		if (!inExcluded) flush();

		return outSegs;

		};



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		int changed = 0;

		int totalSegments = 0;

		for (int idx : indices) {

			if (idx < 0 || idx >= before.shapes.size() || idx >= after.shapes.size()) continue;

			const auto &sh = before.shapes[idx];

			if (sh.type == laserapp::SvgShapeType::Image || sh.type == laserapp::SvgShapeType::Text) continue;



			QPainterPath scene = shapeToScenePath(sh);

			const QList<QPolygonF> polys = pathPolygonsPreferFill(scene);

			if (polys.isEmpty()) continue;



			QPainterPath out;

			out.setFillRule(Qt::WindingFill);

			int segsForShape = 0;

			bool shapeChanged = false;

			for (const QPolygonF &polyIn : polys) {

				if (polyIn.size() < 3) continue;

				// Measure perimeter so we can optionally skip tabbing for tiny rings.

				double perim = 0.0;

				for (int k = 0; k < polyIn.size() - 1; ++k) perim += dist(polyIn[k], polyIn[k + 1]);

				if (polyIn.size() >= 3 && polyIn.first() != polyIn.last()) perim += dist(polyIn.last(), polyIn.first());

				if (minPerimeterMm > 1e-9 && perim > 1e-9 && perim < minPerimeterMm) {

					// Keep ring unchanged (no tabs).

					QPolygonF closed = polyIn;

					if (closed.size() >= 2 && closed.first() != closed.last()) closed.push_back(closed.first());

					out.addPolygon(closed);

					continue;

				}

				QVector<QPointF> pts;

				pts.reserve(polyIn.size());

				for (const auto &p : polyIn) pts.push_back(p);

				if (pts.size() >= 2 && pts.first() == pts.last()) pts.removeLast();

				if (pts.size() < 3) continue;

				// If tabs can't fit, keep ring unchanged.

				if (tabWidthMm * double(tabCount) >= perim - 1e-6) {

					QPolygonF closed = polyIn;

					if (closed.size() >= 2 && closed.first() != closed.last()) closed.push_back(closed.first());

					out.addPolygon(closed);

					continue;

				}

				const auto segs = tabbedOpenSubpathsFromClosedPoly(pts);

				for (const auto &seg : segs) {

					if (seg.size() < 2) continue;

					QPainterPath p;

					p.moveTo(seg.first());

					for (int i = 1; i < seg.size(); ++i) p.lineTo(seg[i]);

					out.addPath(p);

					++segsForShape;

				}

				if (!segs.isEmpty()) shapeChanged = true;

			}

			if (out.isEmpty() || !shapeChanged) continue;



			laserapp::SvgShape outShape = sh;

			outShape.type = laserapp::SvgShapeType::Path;

			outShape.translate = QPointF(0, 0);

			outShape.transform = QTransform();

			outShape.path = out;

			// Tabs produce open cut segments; ensure fill is disabled to avoid implicit closure.

			outShape.style.fillNone = true;

			outShape.style.fill = Qt::transparent;

			after.shapes[idx] = outShape;

			++changed;

			totalSegments += segsForShape;

		}



		if (changed == 0) {

			statusBar()->showMessage("Add Tabs: no usable closed shapes (or tabs too wide).", 3000);

			return;

		}

		pendingReselectIndices_ = indices;

		undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Add Tabs"), before, after));

		statusBar()->showMessage(QStringLiteral("Added tabs: %1 shape(s) modified (%2 cut segments).").arg(changed).arg(totalSegments), 3500);

	}

void MainWindow::addPolygon() {

		if (!ensureStructuredForGenerator(QStringLiteral("Add Polygon"))) {

			return;

		}

		showPolygonOverlay();
	}
