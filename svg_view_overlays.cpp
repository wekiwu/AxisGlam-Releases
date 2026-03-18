// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include "svg_image_utils.h"
#include <QPainter>
#include <QPen>
#include <QBrush>
#include <QColor>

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
	// During resize-handle transforms, show a dedicated label so it's clear this snap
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
