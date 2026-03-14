// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include <QRectF>
#include <QPointF>
#include <QPainterPath>
#include <QLineF>
#include <QString>
#include <QTransform>
#include <QFont>
#include <QFontMetricsF>
#include <QVector>
#include <QStatusBar>
#include <algorithm>
#include <cmath>
#include "svg_structured.h"
#include "commands.h"

// Helper function to get workspace area rectangle
QRectF MainWindow::workAreaRect() const {
	return QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm);
}

// Clamp shape translation to stay within workspace bounds
QPointF MainWindow::clampTranslateToWorkspace(int shapeIndex, const QPointF &desired) const {
	if (!structuredDoc_.has_value() || shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
		return desired;
	}
	if (!structuredDoc_->shapes[shapeIndex].outputEnabled) {
		return desired;
	}
	laserapp::SvgShape s = structuredDoc_->shapes[shapeIndex];
	s.translate = desired;
	const QRectF b = shapeToScenePath(s).boundingRect();
	if (!b.isValid() || b.isEmpty()) {
		return desired;
	}

	const QRectF target = workAreaRect();
	qreal dx = 0.0;
	qreal dy = 0.0;
	if (b.left() < target.left()) {
		dx = target.left() - b.left();
	} else if (b.right() > target.right()) {
		dx = target.right() - b.right();
	}
	if (b.top() < target.top()) {
		dy = target.top() - b.top();
	} else if (b.bottom() > target.bottom()) {
		dy = target.bottom() - b.bottom();
	}
	return desired + QPointF(dx, dy);
}

// Update center panel visibility based on selection
void MainWindow::updateCenterPanelVisibility(const QVector<int> &indices) {
	bool show = false;
	if (structuredDoc_.has_value() && preview_ && preview_->isStructuredMode() && indices.size() == 2) {
		const int a = indices[0];
		const int b = indices[1];
		if (a >= 0 && a < structuredDoc_->shapes.size() && b >= 0 && b < structuredDoc_->shapes.size()) {
			const QRectF ba = shapeToScenePath(structuredDoc_->shapes[a]).boundingRect();
			const QRectF bb = shapeToScenePath(structuredDoc_->shapes[b]).boundingRect();
			show = ba.isValid() && !ba.isEmpty() && bb.isValid() && !bb.isEmpty();
		}
	}
	if (centerXAction_) centerXAction_->setEnabled(show);
	if (centerYAction_) centerYAction_->setEnabled(show);
	if (centerBothAction_) centerBothAction_->setEnabled(show);
}

// Center two selected shapes (moves smaller onto larger)
void MainWindow::centerTwoSelected(CenterAxis axis) {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Center requires structured edit (simple SVG).", 5000);
		return;
	}

	QVector<int> indices = preview_->selectedShapeIndices();
	if (indices.size() != 2) {
		return;
	}

	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
	if (indices.size() != 2) {
		return;
	}

	const int i0 = indices[0];
	const int i1 = indices[1];
	if (i0 < 0 || i0 >= structuredDoc_->shapes.size() || i1 < 0 || i1 >= structuredDoc_->shapes.size()) {
		return;
	}

	const QRectF b0 = shapeToScenePath(structuredDoc_->shapes[i0]).boundingRect();
	const QRectF b1 = shapeToScenePath(structuredDoc_->shapes[i1]).boundingRect();
	if (!b0.isValid() || b0.isEmpty() || !b1.isValid() || b1.isEmpty()) {
		return;
	}

	const double a0 = std::abs(b0.width() * b0.height());
	const double a1 = std::abs(b1.width() * b1.height());
	const int anchorIdx = (a0 >= a1) ? i0 : i1;
	const int moveIdx = (anchorIdx == i0) ? i1 : i0;
	const QRectF anchorB = (anchorIdx == i0) ? b0 : b1;
	const QRectF moveB = (moveIdx == i0) ? b0 : b1;

	QPointF delta(0, 0);
	if (axis == CenterAxis::X || axis == CenterAxis::Both) {
		delta.setX(anchorB.center().x() - moveB.center().x());
	}
	if (axis == CenterAxis::Y || axis == CenterAxis::Both) {
		delta.setY(anchorB.center().y() - moveB.center().y());
	}
	if (qFuzzyIsNull(delta.x()) && qFuzzyIsNull(delta.y())) {
		return;
	}

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	const QPointF desired = after.shapes[moveIdx].translate + delta;
	const QPointF clamped = clampTranslateToWorkspace(moveIdx, desired);
	if (QLineF(after.shapes[moveIdx].translate, clamped).length() < 1e-9) {
		return;
	}
	after.shapes[moveIdx].translate = clamped;

	pendingReselectIndices_ = indices;
	QString label;
	switch (axis) {
		case CenterAxis::X:
			label = "Center X";
			break;
		case CenterAxis::Y:
			label = "Center Y";
			break;
		case CenterAxis::Both:
			label = "Center";
			break;
	}
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	statusBar()->showMessage(QString("Centered (moved %1 onto %2).").arg(moveIdx).arg(anchorIdx), 1500);
}

// Align selected shapes (left, right, top, bottom, horizontal center, vertical center)
void MainWindow::alignSelection(AlignOp op) {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Align requires structured edit (simple SVG).", 5000);
		return;
	}

	QVector<int> indices = preview_->selectedShapeIndices();
	if (indices.size() < 2) {
		return;
	}

	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
	if (indices.size() < 2) {
		return;
	}

	struct AlignUnit {
		QVector<int> memberIndices;
		QRectF bounds;
	};
	QVector<AlignUnit> units;
	QRectF selectionBounds;
	bool any = false;

	QSet<int> selectedGroupIds;
	for (int idx : indices) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}
		const int gid = structuredDoc_->shapes[idx].groupId;
		if (gid > 0) {
			selectedGroupIds.insert(gid);
		}
	}

	QHash<int, QVector<int>> groupMembers;
	if (!selectedGroupIds.isEmpty()) {
		for (int i = 0; i < structuredDoc_->shapes.size(); ++i) {
			const int gid = structuredDoc_->shapes[i].groupId;
			if (gid > 0 && selectedGroupIds.contains(gid)) {
				groupMembers[gid].push_back(i);
			}
		}
	}

	QSet<int> consumedGroups;
	for (int idx : indices) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}

		const int gid = structuredDoc_->shapes[idx].groupId;
		QVector<int> members;
		if (gid > 0) {
			if (consumedGroups.contains(gid)) {
				continue;
			}
			consumedGroups.insert(gid);
			members = groupMembers.value(gid);
		} else {
			members.push_back(idx);
		}

		QRectF unitBounds;
		bool unitAny = false;
		for (int memberIdx : members) {
			if (memberIdx < 0 || memberIdx >= structuredDoc_->shapes.size()) {
				continue;
			}
			const QRectF b = shapeToScenePath(structuredDoc_->shapes[memberIdx]).boundingRect();
			if (!b.isValid() || b.isEmpty()) {
				continue;
			}
			unitBounds = unitAny ? unitBounds.united(b) : b;
			unitAny = true;
		}
		if (!unitAny || !unitBounds.isValid() || unitBounds.isEmpty()) {
			continue;
		}

		units.push_back({members, unitBounds});
		selectionBounds = any ? selectionBounds.united(unitBounds) : unitBounds;
		any = true;
	}
	if (!any || units.size() < 2 || !selectionBounds.isValid() || selectionBounds.isEmpty()) {
		return;
	}

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	bool movedAny = false;
	for (const AlignUnit &unit : units) {
		QPointF delta(0, 0);
		switch (op) {
			case AlignOp::Left:
				delta.setX(selectionBounds.left() - unit.bounds.left());
				break;
			case AlignOp::HCenter:
				delta.setX(selectionBounds.center().x() - unit.bounds.center().x());
				break;
			case AlignOp::Right:
				delta.setX(selectionBounds.right() - unit.bounds.right());
				break;
			case AlignOp::Top:
				delta.setY(selectionBounds.top() - unit.bounds.top());
				break;
			case AlignOp::VCenter:
				delta.setY(selectionBounds.center().y() - unit.bounds.center().y());
				break;
			case AlignOp::Bottom:
				delta.setY(selectionBounds.bottom() - unit.bounds.bottom());
				break;
		}
		if (qFuzzyIsNull(delta.x()) && qFuzzyIsNull(delta.y())) {
			continue;
		}

		QPointF adjustedDelta = delta;
		const QRectF target = workAreaRect();
		const QRectF movedBounds = unit.bounds.translated(delta);
		if (movedBounds.isValid() && !movedBounds.isEmpty()) {
			if (movedBounds.left() < target.left()) {
				adjustedDelta.rx() += (target.left() - movedBounds.left());
			} else if (movedBounds.right() > target.right()) {
				adjustedDelta.rx() += (target.right() - movedBounds.right());
			}
			if (movedBounds.top() < target.top()) {
				adjustedDelta.ry() += (target.top() - movedBounds.top());
			} else if (movedBounds.bottom() > target.bottom()) {
				adjustedDelta.ry() += (target.bottom() - movedBounds.bottom());
			}
		}

		if (qFuzzyIsNull(adjustedDelta.x()) && qFuzzyIsNull(adjustedDelta.y())) {
			continue;
		}

		bool movedUnit = false;
		for (int memberIdx : unit.memberIndices) {
			if (memberIdx < 0 || memberIdx >= after.shapes.size()) {
				continue;
			}
			const QPointF nextTranslate = after.shapes[memberIdx].translate + adjustedDelta;
			if (QLineF(after.shapes[memberIdx].translate, nextTranslate).length() < 1e-9) {
				continue;
			}
			after.shapes[memberIdx].translate = nextTranslate;
			movedUnit = true;
		}
		if (!movedUnit) {
			continue;
		}
		movedAny = true;
	}
	if (!movedAny) {
		return;
	}

	pendingReselectIndices_ = indices;
	QString label;
	switch (op) {
		case AlignOp::Left:
			label = "Align Left";
			break;
		case AlignOp::HCenter:
			label = "Align Horizontal Center";
			break;
		case AlignOp::Right:
			label = "Align Right";
			break;
		case AlignOp::Top:
			label = "Align Top";
			break;
		case AlignOp::VCenter:
			label = "Align Vertical Center";
			break;
		case AlignOp::Bottom:
			label = "Align Bottom";
			break;
	}
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	statusBar()->showMessage(label + ".", 1500);
}

// Distribute selected shapes evenly (horizontal/vertical centers or gaps)
void MainWindow::distributeSelection(DistributeOp op) {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Distribute requires structured edit (simple SVG).", 5000);
		return;
	}

	QVector<int> indices = preview_->selectedShapeIndices();
	if (indices.size() < 3) {
		return;
	}

	std::sort(indices.begin(), indices.end());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
	if (indices.size() < 3) {
		return;
	}

	struct DistributeUnit {
		QVector<int> memberIndices;
		QRectF bounds;
	};
	QVector<DistributeUnit> units;

	QSet<int> selectedGroupIds;
	for (int idx : indices) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}
		const int gid = structuredDoc_->shapes[idx].groupId;
		if (gid > 0) {
			selectedGroupIds.insert(gid);
		}
	}

	QHash<int, QVector<int>> groupMembers;
	if (!selectedGroupIds.isEmpty()) {
		for (int i = 0; i < structuredDoc_->shapes.size(); ++i) {
			const int gid = structuredDoc_->shapes[i].groupId;
			if (gid > 0 && selectedGroupIds.contains(gid)) {
				groupMembers[gid].push_back(i);
			}
		}
	}

	QSet<int> consumedGroups;
	for (int idx : indices) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}

		const int gid = structuredDoc_->shapes[idx].groupId;
		QVector<int> members;
		if (gid > 0) {
			if (consumedGroups.contains(gid)) {
				continue;
			}
			consumedGroups.insert(gid);
			members = groupMembers.value(gid);
		} else {
			members.push_back(idx);
		}

		QRectF unitBounds;
		bool unitAny = false;
		for (int memberIdx : members) {
			if (memberIdx < 0 || memberIdx >= structuredDoc_->shapes.size()) {
				continue;
			}
			const QRectF b = shapeToScenePath(structuredDoc_->shapes[memberIdx]).boundingRect();
			if (!b.isValid() || b.isEmpty()) {
				continue;
			}
			unitBounds = unitAny ? unitBounds.united(b) : b;
			unitAny = true;
		}

		if (!unitAny || !unitBounds.isValid() || unitBounds.isEmpty()) {
			continue;
		}

		units.push_back({members, unitBounds});
	}

	if (units.size() < 3) {
		return;
	}

	const bool isHorizontal = (op == DistributeOp::HCenters) || (op == DistributeOp::HGaps) || (op == DistributeOp::HGapsAll);
	const bool byGaps = (op == DistributeOp::HGaps) || (op == DistributeOp::VGaps) || (op == DistributeOp::HGapsAll) || (op == DistributeOp::VGapsAll);
	const bool moveAll = (op == DistributeOp::HGapsAll) || (op == DistributeOp::VGapsAll);

	auto orderCoordFor = [&](const DistributeUnit &u) -> double {
		// Sort by leading edge for gap distribution, or center for center distribution.
		if (byGaps) {
			return isHorizontal ? u.bounds.left() : u.bounds.top();
		}
		return isHorizontal ? u.bounds.center().x() : u.bounds.center().y();
	};

	std::sort(units.begin(), units.end(), [&](const DistributeUnit &a, const DistributeUnit &b) {
		const double ca = orderCoordFor(a);
		const double cb = orderCoordFor(b);
		const int aIdx = a.memberIndices.isEmpty() ? -1 : a.memberIndices.front();
		const int bIdx = b.memberIndices.isEmpty() ? -1 : b.memberIndices.front();
		if (ca == cb) return aIdx < bIdx;
		return ca < cb;
	});

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	bool movedAny = false;
	const int n = units.size();

	auto applyDeltaToUnit = [&](const DistributeUnit &unit, const QPointF &delta) -> bool {
		QPointF adjustedDelta = delta;
		const QRectF target = workAreaRect();
		const QRectF movedBounds = unit.bounds.translated(delta);
		if (movedBounds.isValid() && !movedBounds.isEmpty()) {
			if (movedBounds.left() < target.left()) {
				adjustedDelta.rx() += (target.left() - movedBounds.left());
			} else if (movedBounds.right() > target.right()) {
				adjustedDelta.rx() += (target.right() - movedBounds.right());
			}
			if (movedBounds.top() < target.top()) {
				adjustedDelta.ry() += (target.top() - movedBounds.top());
			} else if (movedBounds.bottom() > target.bottom()) {
				adjustedDelta.ry() += (target.bottom() - movedBounds.bottom());
			}
		}
		if (qFuzzyIsNull(adjustedDelta.x()) && qFuzzyIsNull(adjustedDelta.y())) {
			return false;
		}

		bool moved = false;
		for (int idx : unit.memberIndices) {
			if (idx < 0 || idx >= after.shapes.size()) {
				continue;
			}
			const QPointF nextTranslate = after.shapes[idx].translate + adjustedDelta;
			if (QLineF(after.shapes[idx].translate, nextTranslate).length() < 1e-9) {
				continue;
			}
			after.shapes[idx].translate = nextTranslate;
			moved = true;
		}
		return moved;
	};

	if (!byGaps) {
		auto centerCoordFor = [&](const DistributeUnit &u) -> double {
			return isHorizontal ? u.bounds.center().x() : u.bounds.center().y();
		};
		const double first = centerCoordFor(units.front());
		const double last = centerCoordFor(units.back());
		const double span = last - first;
		if (std::abs(span) < 1e-9) {
			return;
		}
		for (int k = 1; k < n - 1; ++k) {
			const double t = double(k) / double(n - 1);
			const double target = first + span * t;
			const double current = centerCoordFor(units[k]);
			double d = target - current;
			if (std::abs(d) < 1e-9) continue;
			QPointF delta(0, 0);
			if (isHorizontal) {
				delta.setX(d);
			} else {
				delta.setY(d);
			}
			if (applyDeltaToUnit(units[k], delta)) {
				movedAny = true;
			}
		}
	} else {
		// Equalize edge-to-edge gaps.
		const double firstStart = isHorizontal ? units.front().bounds.left() : units.front().bounds.top();
		const double lastEnd = isHorizontal ? units.back().bounds.right() : units.back().bounds.bottom();
		const double span = lastEnd - firstStart;
		if (std::abs(span) < 1e-9) {
			return;
		}
		double totalSize = 0.0;
		for (const auto &unit : units) {
			totalSize += isHorizontal ? unit.bounds.width() : unit.bounds.height();
		}
		const double gap = (span - totalSize) / double(n - 1);

		const double oldCenter = isHorizontal ? (units.front().bounds.left() + units.back().bounds.right()) * 0.5
			: (units.front().bounds.top() + units.back().bounds.bottom()) * 0.5;
		const double totalSpan = totalSize + gap * double(n - 1);
		// If moving all items, anchor by overall center; otherwise keep first and last fixed (legacy behavior).
		double start = firstStart;
		if (moveAll) {
			start = oldCenter - totalSpan * 0.5;
		}

		double cursor = start;
		for (int k = 0; k < n; ++k) {
			const DistributeUnit &unit = units[k];
			const double currentStart = isHorizontal ? unit.bounds.left() : unit.bounds.top();
			double d = cursor - currentStart;
			// For keep-ends mode, skip first+last so they stay fixed.
			const bool movable = moveAll || (k != 0 && k != n - 1);
			if (movable && std::abs(d) >= 1e-9) {
				QPointF delta(0, 0);
				if (isHorizontal) {
					delta.setX(d);
				} else {
					delta.setY(d);
				}
				if (applyDeltaToUnit(unit, delta)) {
					movedAny = true;
				}
			}
			cursor += (isHorizontal ? unit.bounds.width() : unit.bounds.height()) + gap;
		}
	}
	if (!movedAny) {
		return;
	}

	pendingReselectIndices_ = indices;
	QString label;
	switch (op) {
		case DistributeOp::HCenters:
			label = QStringLiteral("Distribute Horizontal Centers");
			break;
		case DistributeOp::VCenters:
			label = QStringLiteral("Distribute Vertical Centers");
			break;
		case DistributeOp::HGaps:
			label = QStringLiteral("Distribute Horizontal Gaps (Keep Ends)");
			break;
		case DistributeOp::VGaps:
			label = QStringLiteral("Distribute Vertical Gaps (Keep Ends)");
			break;
		case DistributeOp::HGapsAll:
			label = QStringLiteral("Distribute Horizontal Gaps (Keep Center)");
			break;
		case DistributeOp::VGapsAll:
			label = QStringLiteral("Distribute Vertical Gaps (Keep Center)");
			break;
	}
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	statusBar()->showMessage(label + ".", 1500);
}
