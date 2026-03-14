// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_preview_view.h"
#include <QWheelEvent>
#include <QPainter>
#include <cmath>
#include <limits>

QString formatDurationHms(double seconds) {
	if (!(seconds >= 0.0) || std::isnan(seconds) || std::isinf(seconds)) {
		return QStringLiteral("—");
	}
	qint64 s = qint64(std::llround(seconds));
	const qint64 h = s / 3600;
	s %= 3600;
	const qint64 m = s / 60;
	s %= 60;
	if (h > 0) return QStringLiteral("%1h %2m %3s").arg(h).arg(m).arg(s);
	if (m > 0) return QStringLiteral("%1m %2s").arg(m).arg(s);
	return QStringLiteral("%1s").arg(s);
}

QString parseLayerNameFromMarker(const QString &lineTrimmed) {
	// Expected from exporter: "; --- Layer: NAME (cut|engrave|tool) ---"
	const QString s = lineTrimmed;
	if (!s.startsWith(';')) return QString();
	const int idx = s.indexOf(QStringLiteral("Layer:"));
	if (idx < 0) return QString();
	QString rest = s.mid(idx + QStringLiteral("Layer:").size()).trimmed();
	if (rest.isEmpty()) return QString();
	const int paren = rest.lastIndexOf(QStringLiteral(" ("));
	if (paren > 0) {
		rest = rest.left(paren).trimmed();
	}
	// Remove trailing dashes if present.
	while (rest.endsWith('-')) rest.chop(1);
	return rest.trimmed();
}

GcodeLayerOp parseLayerOpFromMarker(const QString &lineTrimmed) {
	// Expected from exporter: "; --- Layer: NAME (cut|engrave|tool) ---"
	const QString s = lineTrimmed.trimmed();
	if (!s.startsWith(';')) return GcodeLayerOp::Unknown;
	const int idx = s.indexOf(QStringLiteral("Layer:"));
	if (idx < 0) return GcodeLayerOp::Unknown;
	const int paren = s.lastIndexOf('(');
	const int closeParen = s.lastIndexOf(')');
	if (paren < 0 || closeParen <= paren) return GcodeLayerOp::Unknown;
	QString op = s.mid(paren + 1, closeParen - paren - 1).trimmed().toLower();
	if (op.contains(QStringLiteral("cut"))) return GcodeLayerOp::Cut;
	if (op.contains(QStringLiteral("engrave"))) return GcodeLayerOp::Engrave;
	if (op.contains(QStringLiteral("tool"))) return GcodeLayerOp::Tool;
	return GcodeLayerOp::Unknown;
}

GcodePreviewView::GcodePreviewView(QWidget *parent) : QGraphicsView(parent) {
	setRenderHint(QPainter::Antialiasing, true);
	setDragMode(QGraphicsView::ScrollHandDrag);
	setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
	setResizeAnchor(QGraphicsView::AnchorViewCenter);
	setInteractive(true);
	
	// Ensure scroll bars don't interfere with panning by hand
	setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
}

void GcodePreviewView::setCurrentPosition(double x, double y) {
	if (currentPosition_.x() != x || currentPosition_.y() != y) {
		currentPosition_.setX(x);
		currentPosition_.setY(y);
		viewport()->update(); // Trigger redraw
	}
}

QPointF GcodePreviewView::currentPosition() const {
	return currentPosition_;
}

void GcodePreviewView::wheelEvent(QWheelEvent *event) {
	// Zoom on wheel; keep it simple and predictable.
	constexpr double kZoomBase = 1.12;
	const double steps = event->angleDelta().y() / 120.0;
	if (std::abs(steps) < 1e-6) {
		event->accept();
		return;
	}
	const double accel = event->modifiers().testFlag(Qt::ControlModifier) ? 1.5 : 1.0;
	const double factor = std::pow(kZoomBase, steps * accel);
	scale(factor, factor);
	event->accept();
}

void GcodePreviewView::drawForeground(QPainter *painter, const QRectF &rect) {
	QGraphicsView::drawForeground(painter, rect);
	
	// Draw material/work area bounds overlay (subtle border showing machine limits)
	if (showMaterialBounds_ && workAreaW_ > 0 && workAreaH_ > 0) {
		const QRectF materialBounds(0, 0, workAreaW_, workAreaH_);
		const QRectF viewBounds = mapToScene(viewport()->rect()).boundingRect();
		
		// Only draw if material bounds overlap with visible area
		if (materialBounds.intersects(viewBounds)) {
			painter->save();
			
			// Subtle cyan/teal border to show work area limits
			const QColor borderColor(0, 180, 200, 180);
			
			painter->setBrush(Qt::NoBrush);
			painter->setPen(QPen(borderColor, 1.0 / transform().m11(), Qt::DashLine)); // Account for zoom
			painter->drawRect(materialBounds);
			
			painter->restore();
		}
	}
	
	// Draw job statistics overlay (top-left corner, in viewport coordinates)
	if (!jobStats_.estimatedTime.isEmpty()) {
		painter->save();
		painter->resetTransform(); // Draw HUD in screen/viewport coordinates
		
		const int marginX = 12;
		const int marginY = 12;
		const int lineHeight = 18;
		const int boxPadding = 8;
		
		QStringList statLines;
		statLines << QString("⏱ Time: %1").arg(jobStats_.estimatedTime);
		statLines << QString("⚡ Power: %1").arg(jobStats_.maxPower);
		statLines << QString("📏 Area: %1").arg(jobStats_.areaStatus);
		if (jobStats_.warningCount > 0) {
			statLines << QString("⚠ Warnings: %1").arg(jobStats_.warningCount);
		}
		
		// Measure text
		QFontMetrics fm(painter->font());
		int maxWidth = 0;
		for (const auto &line : statLines) {
			maxWidth = std::max(maxWidth, fm.horizontalAdvance(line));
		}
		
		// Draw semi-transparent background
		const int boxWidth = maxWidth + 2 * boxPadding;
		const int boxHeight = statLines.size() * lineHeight + 2 * boxPadding;
		const QRect bgRect(marginX, marginY, boxWidth, boxHeight);
		
		painter->setBrush(QColor(0, 0, 0, 180));  // Dark background
		painter->setPen(QColor(100, 200, 255, 255)); // Light blue border
		painter->drawRect(bgRect);
		
		// Draw text
		painter->setPen(QColor(255, 255, 255, 255)); // White text
		int y = marginY + boxPadding + fm.ascent();
		for (const auto &line : statLines) {
			painter->drawText(marginX + boxPadding, y, line);
			y += lineHeight;
		}
		
		painter->restore();
	}
	
	// Draw yellow dot at current position if valid (yellow to distinguish from red cuts)
	if (!currentPosition_.isNull()) {
		const QPointF scenePos = currentPosition_;
		const QPointF viewPos = mapFromScene(scenePos);
		
		// Only draw if the position is visible in the viewport
		const QRect viewRect = viewport()->rect();
		if (viewRect.contains(viewPos.toPoint())) {
			painter->save();
			painter->setPen(Qt::NoPen);
			painter->setBrush(QColor(255, 220, 0, 220)); // Bright yellow
			const double radius = 5.0; // slightly larger for visibility
			painter->drawEllipse(viewPos, radius, radius);
			
			// Add a dark border for better visibility on any background
			painter->setPen(QPen(QColor(80, 60, 0), 1.5));
			painter->setBrush(Qt::NoBrush);
			painter->drawEllipse(viewPos, radius, radius);
			painter->restore();
		}
	}
}
