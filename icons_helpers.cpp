// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "icons_helpers.h"
#include "main_helpers.h"
#include <QPainter>
#include <QPixmap>
#include <QPainterPath>
#include <QImage>

namespace icons_helpers {

// Futuristic color palette for action icons
static QColor neonCyan() { return QColor(0, 255, 255); }
static QColor neonPurple() { return QColor(160, 32, 240); }
static QColor neonBlue() { return QColor(30, 144, 255); }
static QColor neonPink() { return QColor(255, 20, 147); }
static QColor neonGreen() { return QColor(57, 255, 20); }
static QColor neonOrange() { return QColor(255, 140, 0); }
static QColor electricBlue() { return QColor(125, 249, 255); }

// Add a 1px contrast outline around opaque icon pixels so glyphs remain
// readable on both light and dark toolbars.
static QIcon makeOutlinedIcon(const QPixmap &source)
{
    if (source.isNull()) {
        return QIcon(source);
    }

    QImage img = source.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = img.width();
    const int h = img.height();

    // Estimate icon brightness from opaque pixels to choose opposite outline.
    qint64 lumSum = 0;
    int opaqueCount = 0;
    for (int y = 0; y < h; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int a = qAlpha(row[x]);
            if (a < 40) continue;
            const int lum = (qRed(row[x]) * 299 + qGreen(row[x]) * 587 + qBlue(row[x]) * 114) / 1000;
            lumSum += lum;
            ++opaqueCount;
        }
    }

    const int avgLum = (opaqueCount > 0) ? int(lumSum / opaqueCount) : 255;
    const QColor outline = (avgLum < 132) ? QColor(255, 255, 255, 220) : QColor(0, 0, 0, 215);

    QImage outlined(w, h, QImage::Format_ARGB32_Premultiplied);
    outlined.fill(Qt::transparent);

    auto alphaAt = [&](int x, int y) -> int {
        if (x < 0 || y < 0 || x >= w || y >= h) return 0;
        return qAlpha(reinterpret_cast<const QRgb *>(img.constScanLine(y))[x]);
    };

    // Draw outline where a transparent pixel is adjacent to an opaque one.
    for (int y = 0; y < h; ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(outlined.scanLine(y));
        for (int x = 0; x < w; ++x) {
            if (alphaAt(x, y) > 0) continue;
            bool nearOpaque = false;
            for (int dy = -1; dy <= 1 && !nearOpaque; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    if (alphaAt(x + dx, y + dy) > 48) {
                        nearOpaque = true;
                        break;
                    }
                }
            }
            if (nearOpaque) {
                dst[x] = qRgba(outline.red(), outline.green(), outline.blue(), outline.alpha());
            }
        }
    }

    QPainter p(&outlined);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.drawImage(0, 0, img);
    p.end();

    return QIcon(QPixmap::fromImage(outlined));
}

// Helper to add glow effect
static void addMiniGlow(QPainter &p, const QPainterPath &path, const QColor &glowColor, qreal radius = 3) {
    for (int i = 2; i >= 1; --i) {
        QColor glow = glowColor;
        glow.setAlpha(50 / i);
        QPen glowPen(glow, i * 1.5);
        glowPen.setCapStyle(Qt::RoundCap);
        glowPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(glowPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

static void drawEyeIcon(QPainter *painter, const QRect &rect, bool isVisible, const QColor &color) {
    painter->save();
    QPen pen(color);
    pen.setWidthF(1.2);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->setRenderHint(QPainter::Antialiasing, true);

    const int cx = rect.center().x();
    const int cy = rect.center().y();
    const int w = rect.width() / 3;

    if (isVisible) {
        painter->drawEllipse(QPointF(cx, cy), w, rect.height() / 3);
        painter->setBrush(color);
        painter->drawEllipse(QPointF(cx, cy), w / 3, w / 3);
    } else {
        painter->drawLine(rect.topLeft(), rect.bottomRight());
        painter->drawEllipse(QPointF(cx, cy), w, rect.height() / 3);
    }

    painter->restore();
}

static void drawLockIcon(QPainter *painter, const QRect &rect, bool isLocked, const QColor &color) {
    painter->save();
    QPen pen(color);
    pen.setWidthF(1.2);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->setRenderHint(QPainter::Antialiasing, true);

    const int x = rect.left() + 2;
    const int y = rect.top() + 3;
    const int w = rect.width() - 4;
    const int h = rect.height() - 6;

    if (isLocked) {
        painter->drawRect(x, y + h / 2, w, h / 2);
        painter->drawArc(x + 2, y, w - 4, h / 2 + 2, 0, 180 * 16);
    } else {
        painter->drawRect(x, y + h / 2, w, h / 2);
        painter->drawLine(x + 2, y + h / 2 + 2, x + 2, y);
        painter->drawLine(x + w - 2, y + h / 2 + 2, x + w - 2, y);
    }

    painter->restore();
}

QIcon makeVisibilityToggleIcon(bool isVisible, const QColor &color) {
    const int size = 18;
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawEyeIcon(&p, QRect(0, 0, size, size), isVisible, color);
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeLockToggleIcon(bool isLocked, const QColor &color) {
    const int size = 18;
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawLockIcon(&p, QRect(0, 0, size, size), isLocked, color);
    p.end();
    return makeOutlinedIcon(pm);
}

// Arrange icons - show layer z-order operations
QIcon makeArrangeIcon(int op, const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // ArrangeOp enum: BringForward=0, SendBackward=1, BringToFront=2, SendToBack=3
    if (op == 0) { // Bring Forward - one step up
        // Show three layers with top one highlighted and arrow pointing up slightly
        QRectF layer1(8, 6, 16, 5);
        QRectF layer2(6, 14, 16, 5);
        QRectF layer3(4, 22, 16, 5);
        
        // Draw layers
        QLinearGradient grad1(8, 6, 24, 11);
        grad1.setColorAt(0, neonGreen());
        grad1.setColorAt(1, electricBlue());
        p.setBrush(grad1);
        p.setPen(QPen(QColor(255, 255, 255, 220), 2));
        p.drawRoundedRect(layer1, 1.5, 1.5);
        
        // Other layers dimmed
        p.setBrush(QColor(125, 249, 255, 100));
        p.drawRoundedRect(layer2, 1.5, 1.5);
        p.drawRoundedRect(layer3, 1.5, 1.5);
        
        // Arrow up with glow
        QPainterPath arrow;
        arrow.moveTo(QPointF(16, 28));
        arrow.lineTo(QPointF(16, 14));
        addMiniGlow(p, arrow, neonGreen(), 3);
        
        QPen arrowPen(neonGreen());
        arrowPen.setWidthF(2.5);
        arrowPen.setCapStyle(Qt::RoundCap);
        p.setPen(arrowPen);
        p.drawLine(QPointF(16, 28), QPointF(16, 14));
        p.drawLine(QPointF(12, 18), QPointF(16, 14));
        p.drawLine(QPointF(20, 18), QPointF(16, 14));
    } else if (op == 1) { // Send Backward - one step down
        // Show three layers with bottom one highlighted and arrow pointing down slightly
        QRectF layer1(8, 6, 16, 5);
        QRectF layer2(6, 14, 16, 5);
        QRectF layer3(4, 22, 16, 5);
        
        // Other layers dimmed
        p.setPen(QPen(QColor(255, 255, 255, 220), 2));
        p.setBrush(QColor(255, 140, 0, 100));
        p.drawRoundedRect(layer1, 1.5, 1.5);
        p.drawRoundedRect(layer2, 1.5, 1.5);
        
        // Draw bottom layer highlighted
        QLinearGradient grad3(4, 22, 20, 27);
        grad3.setColorAt(0, neonOrange());
        grad3.setColorAt(1, neonPink());
        p.setBrush(grad3);
        p.drawRoundedRect(layer3, 1.5, 1.5);
        
        // Arrow down with glow
        QPainterPath arrow;
        arrow.moveTo(QPointF(16, 4));
        arrow.lineTo(QPointF(16, 18));
        addMiniGlow(p, arrow, neonOrange(), 3);
        
        QPen arrowPen(neonOrange());
        arrowPen.setWidthF(2.5);
        arrowPen.setCapStyle(Qt::RoundCap);
        p.setPen(arrowPen);
        p.drawLine(QPointF(16, 4), QPointF(16, 18));
        p.drawLine(QPointF(12, 14), QPointF(16, 18));
        p.drawLine(QPointF(20, 14), QPointF(16, 18));
    } else if (op == 2) { // Bring To Front - all the way up
        // Show three layers with top one highlighted and big up arrow
        QRectF layer1(8, 4, 16, 5);
        QRectF layer2(6, 14, 16, 5);
        QRectF layer3(4, 24, 16, 5);
        
        // Draw top layer highlighted with strong color
        QLinearGradient grad1(8, 4, 24, 9);
        grad1.setColorAt(0, neonGreen());
        grad1.setColorAt(1, neonCyan());
        p.setBrush(grad1);
        p.setPen(QPen(QColor(255, 255, 255, 220), 2.5));
        p.drawRoundedRect(layer1, 1.5, 1.5);
        
        // Other layers
        p.setBrush(QColor(125, 249, 255, 80));
        p.drawRoundedRect(layer2, 1.5, 1.5);
        p.drawRoundedRect(layer3, 1.5, 1.5);
        
        // Large arrow from bottom to top
        QPainterPath arrow;
        arrow.moveTo(QPointF(16, 28));
        arrow.lineTo(QPointF(16, 10));
        addMiniGlow(p, arrow, neonGreen(), 4);
        
        QPen arrowPen(neonGreen());
        arrowPen.setWidthF(3.0);
        arrowPen.setCapStyle(Qt::RoundCap);
        p.setPen(arrowPen);
        p.drawLine(QPointF(16, 28), QPointF(16, 10));
        p.drawLine(QPointF(11, 15), QPointF(16, 10));
        p.drawLine(QPointF(21, 15), QPointF(16, 10));
    } else { // Send To Back (op == 3) - all the way down
        // Show three layers with bottom one highlighted and big down arrow
        QRectF layer1(8, 4, 16, 5);
        QRectF layer2(6, 14, 16, 5);
        QRectF layer3(4, 24, 16, 5);
        
        // Other layers
        p.setBrush(QColor(255, 140, 0, 80));
        p.setPen(QPen(QColor(255, 255, 255, 220), 2.5));
        p.drawRoundedRect(layer1, 1.5, 1.5);
        p.drawRoundedRect(layer2, 1.5, 1.5);
        
        // Draw bottom layer highlighted with strong color
        QLinearGradient grad3(4, 24, 20, 29);
        grad3.setColorAt(0, neonOrange());
        grad3.setColorAt(1, neonPink());
        p.setBrush(grad3);
        p.drawRoundedRect(layer3, 1.5, 1.5);
        
        // Large arrow from top to bottom
        QPainterPath arrow;
        arrow.moveTo(QPointF(16, 4));
        arrow.lineTo(QPointF(16, 22));
        addMiniGlow(p, arrow, neonOrange(), 4);
        
        QPen arrowPen(neonOrange());
        arrowPen.setWidthF(3.0);
        arrowPen.setCapStyle(Qt::RoundCap);
        p.setPen(arrowPen);
        p.drawLine(QPointF(16, 4), QPointF(16, 22));
        p.drawLine(QPointF(11, 17), QPointF(16, 22));
        p.drawLine(QPointF(21, 17), QPointF(16, 22));
    }
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeAlignIcon(int op, const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    QPen pen(QColor(255, 255, 255, 220));
    pen.setWidthF(2.5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // AlignOp enum: Left=0, HCenter=1, Right=2, Top=3, VCenter=4, Bottom=5
    if (op == 0) { // Align Left
        // Left-aligned boxes with left line
        QLinearGradient leftGrad(5, 6, 5, 28);
        leftGrad.setColorAt(0, neonCyan());
        leftGrad.setColorAt(1, electricBlue());
        p.setBrush(leftGrad);
        p.drawRect(QRectF(4, 6, 3, 22));  // alignment line
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(8, 8, 8, 5), 1.5, 1.5);
        box2.addRoundedRect(QRectF(8, 18, 6, 6), 1.5, 1.5);
        addMiniGlow(p, box1, neonPurple(), 2);
        addMiniGlow(p, box2, neonPurple(), 2);
        
        QLinearGradient boxGrad(8, 8, 16, 13);
        boxGrad.setColorAt(0, neonPurple());
        boxGrad.setColorAt(1, electricBlue());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    } else if (op == 1) { // Align Horizontal Center
        // Center-aligned boxes with center line
        QLinearGradient centerGrad(16, 6, 16, 28);
        centerGrad.setColorAt(0, neonGreen());
        centerGrad.setColorAt(1, neonCyan());
        p.setBrush(centerGrad);
        p.drawRect(QRectF(15, 6, 3, 22));
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(12, 8, 8, 5), 1.5, 1.5);
        box2.addRoundedRect(QRectF(10, 18, 12, 5), 1.5, 1.5);
        addMiniGlow(p, box1, neonGreen(), 2);
        addMiniGlow(p, box2, neonGreen(), 2);
        
        QLinearGradient boxGrad(12, 8, 20, 23);
        boxGrad.setColorAt(0, neonGreen());
        boxGrad.setColorAt(1, neonCyan());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    } else if (op == 2) { // Align Right
        // Right-aligned boxes with right line
        QLinearGradient rightGrad(27, 6, 27, 28);
        rightGrad.setColorAt(0, neonPink());
        rightGrad.setColorAt(1, neonPurple());
        p.setBrush(rightGrad);
        p.drawRect(QRectF(26, 6, 3, 22));
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(16, 8, 8, 5), 1.5, 1.5);
        box2.addRoundedRect(QRectF(18, 18, 6, 6), 1.5, 1.5);
        addMiniGlow(p, box1, neonPink(), 2);
        addMiniGlow(p, box2, neonPink(), 2);
        
        QLinearGradient boxGrad(16, 8, 24, 24);
        boxGrad.setColorAt(0, neonPink());
        boxGrad.setColorAt(1, neonPurple());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    } else if (op == 3) { // Align Top
        // Top-aligned boxes with top line
        QLinearGradient topGrad(6, 4, 28, 4);
        topGrad.setColorAt(0, electricBlue());
        topGrad.setColorAt(1, neonCyan());
        p.setBrush(topGrad);
        p.drawRect(QRectF(6, 3, 22, 3));
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(8, 8, 6, 8), 1.5, 1.5);
        box2.addRoundedRect(QRectF(18, 8, 8, 6), 1.5, 1.5);
        addMiniGlow(p, box1, electricBlue(), 2);
        addMiniGlow(p, box2, electricBlue(), 2);
        
        QLinearGradient boxGrad(8, 8, 26, 14);
        boxGrad.setColorAt(0, electricBlue());
        boxGrad.setColorAt(1, neonCyan());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    } else if (op == 4) { // Align Vertical Center
        // Vertically centered boxes with center line
        QLinearGradient vcenterGrad(6, 16, 28, 16);
        vcenterGrad.setColorAt(0, neonOrange());
        vcenterGrad.setColorAt(1, neonPink());
        p.setBrush(vcenterGrad);
        p.drawRect(QRectF(6, 15, 22, 3));
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(8, 6, 6, 8), 1.5, 1.5);
        box2.addRoundedRect(QRectF(18, 10, 8, 10), 1.5, 1.5);
        addMiniGlow(p, box1, neonOrange(), 2);
        addMiniGlow(p, box2, neonOrange(), 2);
        
        QLinearGradient boxGrad(8, 6, 26, 20);
        boxGrad.setColorAt(0, neonOrange());
        boxGrad.setColorAt(1, neonPink());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    } else { // Align Bottom (op == 5)
        // Bottom-aligned boxes with bottom line
        QLinearGradient bottomGrad(6, 28, 28, 28);
        bottomGrad.setColorAt(0, neonGreen());
        bottomGrad.setColorAt(1, neonCyan());
        p.setBrush(bottomGrad);
        p.drawRect(QRectF(6, 26, 22, 3));
        
        QPainterPath box1, box2;
        box1.addRoundedRect(QRectF(8, 8, 6, 8), 1.5, 1.5);
        box2.addRoundedRect(QRectF(18, 10, 8, 12), 1.5, 1.5);
        addMiniGlow(p, box1, neonGreen(), 2);
        addMiniGlow(p, box2, neonGreen(), 2);
        
        QLinearGradient boxGrad(8, 8, 26, 22);
        boxGrad.setColorAt(0, neonGreen());
        boxGrad.setColorAt(1, neonCyan());
        p.setBrush(boxGrad);
        p.drawPath(box1);
        p.drawPath(box2);
    }
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeDistributeIcon(int op, const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // DistributeOp enum: HCenters=0, VCenters=1, HGaps=2, VGaps=3, HGapsAll=4, VGapsAll=5
    if (op == 0 || op == 2 || op == 4) { // Horizontal distributions
        // Three boxes horizontally distributed
        QRectF box1(5, 12, 5, 8);
        QRectF box2(13, 12, 5, 8);
        QRectF box3(21, 12, 5, 8);
        
        QPainterPath p1, p2, p3;
        p1.addRoundedRect(box1, 1.5, 1.5);
        p2.addRoundedRect(box2, 1.5, 1.5);
        p3.addRoundedRect(box3, 1.5, 1.5);
        
        addMiniGlow(p, p1, neonCyan(), 2);
        addMiniGlow(p, p2, neonCyan(), 2);
        addMiniGlow(p, p3, neonCyan(), 2);
        
        QLinearGradient boxGrad(5, 12, 26, 20);
        boxGrad.setColorAt(0, neonCyan());
        boxGrad.setColorAt(1, electricBlue());
        p.setBrush(boxGrad);
        p.drawPath(p1);
        p.drawPath(p2);
        p.drawPath(p3);
        
        // Draw distribution guide lines
        if (op == 0) { // HCenters - show center alignment lines
            QPen guidePen(QColor(57, 255, 20, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DotLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(7.5, 8), QPointF(7.5, 24));
            p.drawLine(QPointF(15.5, 8), QPointF(15.5, 24));
            p.drawLine(QPointF(23.5, 8), QPointF(23.5, 24));
        } else if (op == 2) { // HGaps - show gap distribution
            QPen guidePen(QColor(255, 140, 0, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DashLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(10, 5), QPointF(10, 28));
            p.drawLine(QPointF(18, 5), QPointF(18, 28));
        } else { // HGapsAll - show equal gap distribution with center
            QPen guidePen(QColor(255, 105, 180, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DashLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(10, 5), QPointF(10, 28));
            p.drawLine(QPointF(16, 5), QPointF(16, 28));
            p.drawLine(QPointF(22, 5), QPointF(22, 28));
        }
    } else { // Vertical distributions
        // Three boxes vertically distributed
        QRectF box1(12, 5, 8, 5);
        QRectF box2(12, 13, 8, 5);
        QRectF box3(12, 21, 8, 5);
        
        QPainterPath p1, p2, p3;
        p1.addRoundedRect(box1, 1.5, 1.5);
        p2.addRoundedRect(box2, 1.5, 1.5);
        p3.addRoundedRect(box3, 1.5, 1.5);
        
        addMiniGlow(p, p1, neonPurple(), 2);
        addMiniGlow(p, p2, neonPurple(), 2);
        addMiniGlow(p, p3, neonPurple(), 2);
        
        QLinearGradient boxGrad(12, 5, 20, 26);
        boxGrad.setColorAt(0, neonPurple());
        boxGrad.setColorAt(1, neonPink());
        p.setBrush(boxGrad);
        p.drawPath(p1);
        p.drawPath(p2);
        p.drawPath(p3);
        
        // Draw distribution guide lines
        if (op == 1) { // VCenters - show center alignment lines
            QPen guidePen(QColor(57, 255, 20, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DotLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(8, 7.5), QPointF(24, 7.5));
            p.drawLine(QPointF(8, 15.5), QPointF(24, 15.5));
            p.drawLine(QPointF(8, 23.5), QPointF(24, 23.5));
        } else if (op == 3) { // VGaps - show gap distribution
            QPen guidePen(QColor(255, 140, 0, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DashLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(5, 10), QPointF(28, 10));
            p.drawLine(QPointF(5, 18), QPointF(28, 18));
        } else { // VGapsAll - show equal gap distribution with center
            QPen guidePen(QColor(255, 105, 180, 180));
            guidePen.setWidthF(1.5);
            guidePen.setStyle(Qt::DashLine);
            p.setPen(guidePen);
            p.drawLine(QPointF(5, 10), QPointF(28, 10));
            p.drawLine(QPointF(5, 16), QPointF(28, 16));
            p.drawLine(QPointF(5, 22), QPointF(28, 22));
        }
    }
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeCenterIcon(int axis, const QColor &accent, const QColor &stroke) {
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPen pen(stroke);
    pen.setWidthF(1.5);
    pen.setCosmetic(true);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Draw center circle with gradient
    QRadialGradient radGrad(9.0, 9.0, 2.5);
    QColor centerLight = accent.lighter(140);
    centerLight.setAlpha(220);
    QColor centerDark = accent;
    centerDark.setAlpha(160);
    radGrad.setColorAt(0, centerLight);
    radGrad.setColorAt(1, centerDark);
    p.setBrush(radGrad);
    p.drawEllipse(QPointF(9.0, 9.0), 2.0, 2.0);
    p.setBrush(Qt::NoBrush);

    auto drawArrow = [&](const QPointF &from, const QPointF &to) {
        p.drawLine(from, to);
        const QLineF l(from, to);
        if (l.length() < 1e-6) return;
        const double ang = std::atan2(l.dy(), l.dx());
        const double ah = 3.5;
        QPointF a(to.x() - ah * std::cos(ang - 0.45), to.y() - ah * std::sin(ang - 0.45));
        QPointF b(to.x() - ah * std::cos(ang + 0.45), to.y() - ah * std::sin(ang + 0.45));
        QPainterPath tri;
        tri.moveTo(to);
        tri.lineTo(a);
        tri.lineTo(b);
        tri.closeSubpath();
        
        // Arrow gradient
        QLinearGradient arrowGrad(from, to);
        QColor arrowLight = accent.lighter(130);
        arrowLight.setAlpha(220);
        QColor arrowDark = accent;
        arrowDark.setAlpha(180);
        arrowGrad.setColorAt(0, arrowLight);
        arrowGrad.setColorAt(1, arrowDark);
        p.fillPath(tri, arrowGrad);
        p.drawPath(tri);
    };

    // CenterAxis enum values: X=0, Y=1, Both=2 (defined in main.cpp)
    if (axis == 0 || axis == 2) {
        drawArrow(QPointF(9.0, 9.0), QPointF(2.5, 9.0));
        drawArrow(QPointF(9.0, 9.0), QPointF(15.5, 9.0));
    }
    if (axis == 1 || axis == 2) {
        drawArrow(QPointF(9.0, 9.0), QPointF(9.0, 2.5));
        drawArrow(QPointF(9.0, 9.0), QPointF(9.0, 15.5));
    }

    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeGroupIcon(bool ungroup, const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Vibrant group icon with glow
    QRectF a(5.0, 9.0, 8.0, 8.0);
    QRectF b(16.0, 9.0, 8.0, 8.0);
    
    // Glow effect for first box
    QPainterPath boxA;
    boxA.addRoundedRect(a, 2.0, 2.0);
    addMiniGlow(p, boxA, neonPurple(), 4);
    
    // Glow effect for second box
    QPainterPath boxB;
    boxB.addRoundedRect(b, 2.0, 2.0);
    addMiniGlow(p, boxB, electricBlue(), 4);
    
    // Gradient for first box - Vibrant Purple to Magenta
    QLinearGradient gradA(a.topLeft(), a.bottomRight());
    gradA.setColorAt(0, QColor(255, 0, 255, 255)); // Magenta
    gradA.setColorAt(0.5, QColor(160, 32, 240, 240)); // Purple
    gradA.setColorAt(1, QColor(138, 43, 226, 220)); // Blue Violet
    p.setBrush(gradA);
    
    QPen pen(QColor(255, 255, 255, 220));
    pen.setWidthF(2.2);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    p.drawRoundedRect(a, 2.0, 2.0);
    
    // Gradient for second box - Vibrant Blue to Cyan
    QLinearGradient gradB(b.topLeft(), b.bottomRight());
    gradB.setColorAt(0, QColor(125, 249, 255, 255)); // Electric Blue
    gradB.setColorAt(0.5, QColor(30, 144, 255, 240)); // Dodger Blue
    gradB.setColorAt(1, QColor(0, 255, 255, 220)); // Cyan
    p.setBrush(gradB);
    p.drawRoundedRect(b, 2.0, 2.0);
    
    // Draw connection lines with vibrant neon green gradient
    QLinearGradient linkGrad(13.0, 13.0, 16.0, 13.0);
    linkGrad.setColorAt(0, QColor(57, 255, 20, 255)); // Neon Green
    linkGrad.setColorAt(1, QColor(124, 252, 0, 240)); // Lawn Green
    
    // Add glow to connection lines
    QPainterPath linkPath;
    linkPath.moveTo(QPointF(13.0, 13.0));
    linkPath.lineTo(QPointF(16.0, 13.0));
    linkPath.moveTo(QPointF(13.0, 15.0));
    linkPath.lineTo(QPointF(16.0, 15.0));
    addMiniGlow(p, linkPath, neonGreen(), 3);
    
    QPen linkPen;
    linkPen.setBrush(linkGrad);
    linkPen.setWidthF(3.0);
    linkPen.setCapStyle(Qt::RoundCap);
    linkPen.setStyle(ungroup ? Qt::DashLine : Qt::SolidLine);
    p.setPen(linkPen);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(13.0, 13.0), QPointF(16.0, 13.0));
    p.drawLine(QPointF(13.0, 15.0), QPointF(16.0, 15.0));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QPointF pivotPointForRect(const QRectF &r, int pivotEnumValue) {
    switch (pivotEnumValue) {
        case 0: return r.topLeft();
        case 1: return QPointF(r.center().x(), r.top());
        case 2: return r.topRight();
        case 3: return QPointF(r.left(), r.center().y());
        case 4: return r.center();
        case 5: return QPointF(r.right(), r.center().y());
        case 6: return r.bottomLeft();
        case 7: return QPointF(r.center().x(), r.bottom());
        case 8: return r.bottomRight();
    }
    return r.center();
}

QIcon makeFlipIcon(bool horizontal, const QColor &accent, const QColor &stroke) {
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(stroke);
    pen.setWidthF(1.5);
    pen.setCosmetic(true);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Draw axis lines
    p.setBrush(Qt::NoBrush);
    QPen axisPen(stroke);
    axisPen.setWidthF(1.2);
    axisPen.setStyle(Qt::DashLine);
    axisPen.setCapStyle(Qt::RoundCap);
    p.setPen(axisPen);
    p.drawLine(QPointF(9.0, 2.0), QPointF(9.0, 16.0));
    p.drawLine(QPointF(2.0, 9.0), QPointF(16.0, 9.0));
    
    // Create arrows with gradient
    p.setPen(pen);
    QPainterPath a; QPainterPath b;
    if (horizontal) {
        a.moveTo(3.0, 4.0);
        a.lineTo(8.0, 9.0);
        a.lineTo(3.0, 14.0);
        a.closeSubpath();
        b.moveTo(15.0, 4.0);
        b.lineTo(10.0, 9.0);
        b.lineTo(15.0, 14.0);
        b.closeSubpath();
    } else {
        a.moveTo(4.0, 3.0);
        a.lineTo(9.0, 8.0);
        a.lineTo(14.0, 3.0);
        a.closeSubpath();
        b.moveTo(4.0, 15.0);
        b.lineTo(9.0, 10.0);
        b.lineTo(14.0, 15.0);
        b.closeSubpath();
    }
    
    // Gradient for arrows
    QLinearGradient arrowGrad = horizontal 
        ? QLinearGradient(3.0, 9.0, 15.0, 9.0)
        : QLinearGradient(9.0, 3.0, 9.0, 15.0);
    QColor fillLight = accent.lighter(130);
    fillLight.setAlpha(220);
    QColor fillDark = accent;
    fillDark.setAlpha(170);
    arrowGrad.setColorAt(0, fillLight);
    arrowGrad.setColorAt(1, fillDark);
    p.fillPath(a, arrowGrad);
    p.fillPath(b, arrowGrad);
    p.drawPath(a);
    p.drawPath(b);
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon makeBooleanIcon(int op, const QColor &accent, const QColor &stroke) {
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Two overlapping circles as base geometry
    QPainterPath circA, circB;
    circA.addEllipse(QPointF(7, 9), 4.5, 4.5);
    circB.addEllipse(QPointF(11, 9), 4.5, 4.5);

    QColor fill = accent;
    fill.setAlpha(200);
    QColor dimFill = stroke;
    dimFill.setAlpha(50);

    QPen outlinePen(stroke);
    outlinePen.setWidthF(1.2);
    outlinePen.setCosmetic(true);

    if (op == 0) {
        // Union: entire combined area filled
        p.setPen(outlinePen);
        p.setBrush(fill);
        p.drawPath(main_helpers::safeUnite(circA, circB));
    } else if (op == 1) {
        // Subtract: left circle minus overlap; show dimmed right circle for context
        p.setPen(Qt::NoPen);
        p.setBrush(dimFill);
        p.drawPath(circB);
        p.setPen(outlinePen);
        p.setBrush(fill);
        p.drawPath(main_helpers::safeDiff(circA, circB));
    } else {
        // Intersect: only overlap filled; show dimmed outlines for context
        p.setPen(Qt::NoPen);
        p.setBrush(dimFill);
        p.drawPath(circA);
        p.drawPath(circB);
        p.setPen(outlinePen);
        p.setBrush(fill);
        p.drawPath(main_helpers::safeIntersect(circA, circB));
    }

    p.end();
    return makeOutlinedIcon(pm);
}

} // namespace icons_helpers

QIcon icons_helpers::createStartScreenIcon(const QString &iconType) {
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (iconType == "create") {
        // Plus icon with gradient
        QPen pen(Qt::white, 7);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.drawLine(32, 12, 32, 52);
        p.drawLine(12, 32, 52, 32);
        
        // Add subtle glow effect
        pen.setWidthF(5);
        QColor glowColor(255, 255, 255, 100);
        pen.setColor(glowColor);
        p.setPen(pen);
        p.drawLine(32, 12, 32, 52);
        p.drawLine(12, 32, 52, 32);
    } else if (iconType == "open") {
        // Folder icon with rounded corners
        QPen pen(Qt::white, 4);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        
        QLinearGradient grad(12, 16, 52, 48);
        grad.setColorAt(0, QColor(255, 255, 255, 100));
        grad.setColorAt(1, QColor(255, 255, 255, 50));
        p.setBrush(grad);
        p.drawRoundedRect(QRectF(12, 20, 40, 28), 4, 4);
        
        // Tab
        p.setBrush(QColor(255, 255, 255, 120));
        p.drawRoundedRect(QRectF(12, 16, 20, 8), 3, 3);
    } else if (iconType == "box") {
        // 3D box with perspective
        QPen pen(Qt::white, 3);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        
        QLinearGradient grad(16, 28, 48, 48);
        grad.setColorAt(0, QColor(255, 255, 255, 120));
        grad.setColorAt(1, QColor(255, 255, 255, 60));
        p.setBrush(grad);
        p.drawRect(QRectF(16, 28, 32, 20));
        
        // Add 3D effect lines
        p.drawLine(20, 24, 16, 28);
        p.drawLine(44, 24, 48, 28);
        p.drawLine(20, 24, 44, 24);
    } else if (iconType == "gear") {
        // Gear with gradient
        QPen pen(Qt::white, 3);
        p.setPen(pen);
        
        QRadialGradient grad(32, 32, 18);
        grad.setColorAt(0, QColor(255, 255, 255, 140));
        grad.setColorAt(1, QColor(255, 255, 255, 80));
        p.setBrush(grad);
        p.drawEllipse(QPointF(32, 32), 16, 16);
        
        // Center hole
        p.setBrush(Qt::transparent);
        p.drawEllipse(QPointF(32, 32), 6, 6);
    } else {
        // Text with better font
        QFont font;
        font.setPointSize(28);
        font.setBold(true);
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(pix.rect(), Qt::AlignCenter, iconType.left(1).toUpper());
    }

    p.end();
    return QIcon(pix);
}

QIcon icons_helpers::makeAddLayerIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Vibrant folder/layer with glow
    QPainterPath folderPath;
    folderPath.addRoundedRect(QRectF(5, 12, 22, 12), 3, 3);
    folderPath.addRoundedRect(QRectF(5, 7, 11, 6), 2, 2);
    addMiniGlow(p, folderPath, electricBlue(), 4);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(2.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant gradient fill
    QLinearGradient folderGrad(5, 7, 27, 24);
    folderGrad.setColorAt(0, QColor(125, 249, 255, 220)); // Electric Blue
    folderGrad.setColorAt(0.5, QColor(30, 144, 255, 200)); // Dodger Blue
    folderGrad.setColorAt(1, QColor(0, 191, 255, 180));   // Deep Sky Blue
    p.setBrush(folderGrad);
    
    // Folder body
    p.drawRoundedRect(QRectF(5, 12, 22, 12), 3, 3);
    
    // Folder tab
    p.drawRoundedRect(QRectF(5, 7, 11, 6), 2, 2);
    
    // Vibrant plus sign with glow
    QPainterPath plusPath;
    plusPath.moveTo(16, 15);
    plusPath.lineTo(16, 21);
    plusPath.moveTo(13, 18);
    plusPath.lineTo(19, 18);
    addMiniGlow(p, plusPath, neonGreen(), 3);
    
    QPen plusPen(QColor(57, 255, 20, 255)); // Neon Green
    plusPen.setWidthF(3.0);
    plusPen.setCapStyle(Qt::RoundCap);
    p.setPen(plusPen);
    p.drawLine(QPointF(16, 15), QPointF(16, 21));
    p.drawLine(QPointF(13, 18), QPointF(19, 18));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeDeleteIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // Clean, high-contrast trash can with subtle gradient (less neon)
    QPainterPath body;
    body.addRoundedRect(QRectF(9.5, 12.5, 13, 13), 2.5, 2.5);

    QPen outline(QColor(240, 240, 245, 210));
    outline.setWidthF(2.0);
    outline.setCapStyle(Qt::RoundCap);
    outline.setJoinStyle(Qt::RoundJoin);
    p.setPen(outline);

    QLinearGradient bodyGrad(9.5, 12.5, 22.5, 25.5);
    bodyGrad.setColorAt(0, QColor(220, 80, 100, 220));   // Soft crimson
    bodyGrad.setColorAt(1, QColor(160, 40, 60, 220));    // Deep red
    p.setBrush(bodyGrad);
    p.drawPath(body);

    // Lid
    QLinearGradient lidGrad(8.5, 9.5, 23.5, 12.5);
    lidGrad.setColorAt(0, QColor(255, 160, 60, 230));
    lidGrad.setColorAt(1, QColor(220, 90, 40, 220));
    p.setBrush(lidGrad);
    p.drawRoundedRect(QRectF(8.5, 9.5, 15, 3), 1.5, 1.5);

    // Handle
    p.setBrush(Qt::NoBrush);
    QPainterPath handle;
    handle.moveTo(12.5, 9.5);
    handle.lineTo(12.5, 7);
    handle.lineTo(19.5, 7);
    handle.lineTo(19.5, 9.5);
    p.drawPath(handle);

    // Simple X inside to emphasize delete
    QPen xPen(QColor(255, 245, 245, 220));
    xPen.setWidthF(2.2);
    xPen.setCapStyle(Qt::RoundCap);
    p.setPen(xPen);
    p.drawLine(QPointF(12.5, 15.5), QPointF(19.5, 22.5));
    p.drawLine(QPointF(19.5, 15.5), QPointF(12.5, 22.5));

    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeArrowRightIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Arrow with glow
    QPainterPath arrowPath;
    arrowPath.moveTo(6, 16);
    arrowPath.lineTo(22, 16);
    addMiniGlow(p, arrowPath, neonCyan(), 4);
    
    // Vibrant shaft gradient
    QLinearGradient shaftGrad(6, 16, 22, 16);
    shaftGrad.setColorAt(0, QColor(0, 255, 255, 255));    // Cyan
    shaftGrad.setColorAt(1, QColor(125, 249, 255, 255));  // Electric Blue
    QPen shaftPen;
    shaftPen.setBrush(shaftGrad);
    shaftPen.setWidthF(3.5);
    shaftPen.setCapStyle(Qt::RoundCap);
    p.setPen(shaftPen);
    p.drawLine(QPointF(6, 16), QPointF(22, 16));
    
    // Arrow head with gradient and glow
    QPainterPath head;
    head.moveTo(22, 16);
    head.lineTo(16, 10);
    head.lineTo(16, 13);
    head.lineTo(22, 16);
    head.lineTo(16, 19);
    head.lineTo(16, 22);
    head.closeSubpath();
    addMiniGlow(p, head, neonGreen(), 3);
    
    QLinearGradient arrowGrad(16, 10, 22, 22);
    arrowGrad.setColorAt(0, QColor(57, 255, 20, 240));   // Neon Green
    arrowGrad.setColorAt(1, QColor(124, 252, 0, 220));   // Lawn Green
    p.fillPath(head, arrowGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 2.0));
    p.drawPath(head);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeArrowDownIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Arrow shaft with glow
    QPainterPath shaftPath;
    shaftPath.moveTo(10, 4);
    shaftPath.lineTo(10, 14);
    addMiniGlow(p, shaftPath, neonPurple(), 3);
    
    // Vibrant shaft gradient
    QLinearGradient shaftGrad(10, 4, 10, 14);
    shaftGrad.setColorAt(0, QColor(200, 100, 255, 255)); // Light Purple
    shaftGrad.setColorAt(1, QColor(160, 32, 240, 255));  // Purple
    QPen shaftPen;
    shaftPen.setBrush(shaftGrad);
    shaftPen.setWidthF(2.4);
    shaftPen.setCapStyle(Qt::RoundCap);
    p.setPen(shaftPen);
    p.drawLine(QPointF(10, 4), QPointF(10, 14));
    
    // Arrow head with gradient and glow
    QPainterPath head;
    head.moveTo(10, 14);
    head.lineTo(6, 10);
    head.lineTo(8.5, 10);
    head.lineTo(10, 14);
    head.lineTo(11.5, 10);
    head.lineTo(14, 10);
    head.closeSubpath();
    addMiniGlow(p, head, neonPink(), 2);
    
    QLinearGradient arrowGrad(10, 10, 10, 14);
    arrowGrad.setColorAt(0, QColor(255, 105, 180, 240)); // Hot Pink
    arrowGrad.setColorAt(1, QColor(255, 20, 147, 220));  // Deep Pink
    p.fillPath(head, arrowGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawPath(head);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeArrowUpIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Arrow shaft with glow (pointing up)
    QPainterPath shaftPath;
    shaftPath.moveTo(10, 14);
    shaftPath.lineTo(10, 4);
    addMiniGlow(p, shaftPath, neonCyan(), 3);
    
    // Vibrant shaft gradient (Electric Blue)
    QLinearGradient shaftGrad(10, 14, 10, 4);
    shaftGrad.setColorAt(0, QColor(0, 191, 255, 255));   // Deep Sky Blue
    shaftGrad.setColorAt(1, QColor(125, 249, 255, 255)); // Electric Blue
    QPen shaftPen;
    shaftPen.setBrush(shaftGrad);
    shaftPen.setWidthF(2.4);
    shaftPen.setCapStyle(Qt::RoundCap);
    p.setPen(shaftPen);
    p.drawLine(QPointF(10, 14), QPointF(10, 4));
    
    // Arrow head with gradient and glow (pointing up)
    QPainterPath head;
    head.moveTo(10, 4);
    head.lineTo(6, 8);
    head.lineTo(8.5, 8);
    head.lineTo(10, 4);
    head.lineTo(11.5, 8);
    head.lineTo(14, 8);
    head.closeSubpath();
    addMiniGlow(p, head, neonGreen(), 2);
    
    QLinearGradient arrowGrad(10, 4, 10, 8);
    arrowGrad.setColorAt(0, QColor(57, 255, 20, 240));   // Neon Green
    arrowGrad.setColorAt(1, QColor(124, 252, 0, 220));   // Lawn Green
    p.fillPath(head, arrowGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawPath(head);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeDetailsIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.5);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Three rows with different vibrant colors
    // Top row - Cyan
    QPainterPath row1;
    row1.addRoundedRect(QRectF(4, 4, 12, 3), 1.5, 1.5);
    addMiniGlow(p, row1, neonCyan(), 2);
    QLinearGradient grad1(4, 4, 16, 7);
    grad1.setColorAt(0, QColor(0, 255, 255, 220));
    grad1.setColorAt(1, QColor(0, 191, 255, 180));
    p.setBrush(grad1);
    p.drawRoundedRect(QRectF(4, 4, 12, 3), 1.5, 1.5);
    
    // Middle row - Purple
    QPainterPath row2;
    row2.addRoundedRect(QRectF(4, 8.5, 12, 3), 1.5, 1.5);
    addMiniGlow(p, row2, neonPurple(), 2);
    QLinearGradient grad2(4, 8.5, 16, 11.5);
    grad2.setColorAt(0, QColor(200, 100, 255, 220));
    grad2.setColorAt(1, QColor(160, 32, 240, 180));
    p.setBrush(grad2);
    p.drawRoundedRect(QRectF(4, 8.5, 12, 3), 1.5, 1.5);
    
    // Bottom row - Pink
    QPainterPath row3;
    row3.addRoundedRect(QRectF(4, 13, 12, 3), 1.5, 1.5);
    addMiniGlow(p, row3, neonPink(), 2);
    QLinearGradient grad3(4, 13, 16, 16);
    grad3.setColorAt(0, QColor(255, 105, 180, 220));
    grad3.setColorAt(1, QColor(255, 20, 147, 180));
    p.setBrush(grad3);
    p.drawRoundedRect(QRectF(4, 13, 12, 3), 1.5, 1.5);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeSnapGridIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Draw vibrant grid dots with glow
    QPen dotPen(QColor(125, 249, 255, 200)); // Electric Blue
    dotPen.setWidthF(2.0);
    dotPen.setCapStyle(Qt::RoundCap);
    p.setPen(dotPen);
    
    for (int x = 5; x <= 15; x += 5) {
        for (int y = 5; y <= 15; y += 5) {
            // Add small glow to each dot
            QPen glowPen(QColor(125, 249, 255, 100));
            glowPen.setWidthF(4.0);
            glowPen.setCapStyle(Qt::RoundCap);
            p.setPen(glowPen);
            p.drawPoint(QPointF(x, y));
            p.setPen(dotPen);
            p.drawPoint(QPointF(x, y));
        }
    }
    
    // Snap indicator with glow
    QPainterPath snapPath;
    snapPath.addRoundedRect(QRectF(7.5, 7.5, 5, 5), 1.5, 1.5);
    addMiniGlow(p, snapPath, neonGreen(), 3);
    
    QPen snapPen(QColor(255, 255, 255, 200));
    snapPen.setWidthF(2.0);
    p.setPen(snapPen);
    
    // Vibrant gradient square
    QRadialGradient snapGrad(10, 10, 4);
    snapGrad.setColorAt(0, QColor(57, 255, 20, 240));   // Neon Green
    snapGrad.setColorAt(1, QColor(124, 252, 0, 200));   // Lawn Green
    p.setBrush(snapGrad);
    p.drawRoundedRect(QRectF(7.5, 7.5, 5, 5), 1.5, 1.5);
    
    // Bright center point
    QPen centerPen(QColor(255, 255, 100, 255)); // Yellow
    centerPen.setWidthF(2.5);
    centerPen.setCapStyle(Qt::RoundCap);
    p.setPen(centerPen);
    p.drawPoint(QPointF(10, 10));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeOpenFileIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Vibrant folder with glow
    QPainterPath folderPath;
    folderPath.addRoundedRect(QRectF(3, 8, 14, 8), 2, 2);
    folderPath.addRoundedRect(QRectF(3, 5, 7, 4), 1.5, 1.5);
    addMiniGlow(p, folderPath, neonOrange(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant gradient folder
    QLinearGradient folderGrad(3, 5, 17, 16);
    folderGrad.setColorAt(0, QColor(255, 140, 0, 220));   // Orange
    folderGrad.setColorAt(0.5, QColor(255, 69, 0, 200));  // Orange Red
    folderGrad.setColorAt(1, QColor(255, 215, 0, 180));   // Gold
    p.setBrush(folderGrad);
    
    p.drawRoundedRect(QRectF(3, 8, 14, 8), 2, 2);
    p.drawRoundedRect(QRectF(3, 5, 7, 4), 1.5, 1.5);
    
    // Vibrant arrow with glow
    QPainterPath arrowPath;
    arrowPath.moveTo(10, 12);
    arrowPath.lineTo(13, 9);
    arrowPath.moveTo(11, 9);
    arrowPath.lineTo(13, 9);
    arrowPath.moveTo(13, 9);
    arrowPath.lineTo(13, 11);
    addMiniGlow(p, arrowPath, neonCyan(), 2);
    
    QPen arrowPen(QColor(0, 255, 255, 255)); // Cyan
    arrowPen.setWidthF(2.0);
    arrowPen.setCapStyle(Qt::RoundCap);
    p.setPen(arrowPen);
    p.drawLine(QPointF(10, 12), QPointF(13, 9));
    p.drawLine(QPointF(11, 9), QPointF(13, 9));
    p.drawLine(QPointF(13, 9), QPointF(13, 11));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeNewFileIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Document body with folded corner
    QPainterPath doc;
    doc.moveTo(5, 4);
    doc.lineTo(12, 4);
    doc.lineTo(15, 7);
    doc.lineTo(15, 16);
    doc.lineTo(5, 16);
    doc.closeSubpath();

    QPen pen(QColor(245, 245, 255, 210));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);

    QLinearGradient docGrad(5, 4, 15, 16);
    docGrad.setColorAt(0, QColor(80, 180, 255, 230));  // Sky blue
    docGrad.setColorAt(1, QColor(40, 120, 220, 210));  // Blue
    p.setBrush(docGrad);
    p.drawPath(doc);

    // Folded corner highlight
    QPainterPath fold;
    fold.moveTo(12, 4);
    fold.lineTo(15, 7);
    fold.lineTo(12, 7);
    fold.closeSubpath();
    p.setBrush(QColor(170, 230, 255, 230));
    p.drawPath(fold);

    // Plus sign
    QPen plusPen(QColor(80, 255, 120, 255));
    plusPen.setWidthF(2.0);
    plusPen.setCapStyle(Qt::RoundCap);
    p.setPen(plusPen);
    p.drawLine(QPointF(10, 9), QPointF(10, 13));
    p.drawLine(QPointF(8, 11), QPointF(12, 11));

    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeSaveFileIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Diskette body with glow
    QPainterPath body;
    body.moveTo(5, 4);
    body.lineTo(13, 4);
    body.lineTo(16, 7);
    body.lineTo(16, 16);
    body.lineTo(4, 16);
    body.lineTo(4, 4);
    body.closeSubpath();
    addMiniGlow(p, body, neonPurple(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant gradient fill
    QLinearGradient diskGrad(5, 4, 16, 16);
    diskGrad.setColorAt(0, QColor(200, 100, 255, 220)); // Light Purple
    diskGrad.setColorAt(0.5, QColor(160, 32, 240, 200)); // Purple
    diskGrad.setColorAt(1, QColor(138, 43, 226, 180));  // Blue Violet
    p.setBrush(diskGrad);
    p.drawPath(body);
    
    // Bright label area
    QLinearGradient labelGrad(6, 6, 14, 12);
    labelGrad.setColorAt(0, QColor(255, 255, 100, 240));
    labelGrad.setColorAt(1, QColor(255, 215, 0, 220));
    p.setBrush(labelGrad);
    p.drawRoundedRect(QRectF(6, 6, 8, 6), 1, 1);
    
    // Write slot with gradient
    p.setBrush(Qt::NoBrush);
    QPen slotPen(QColor(0, 255, 255, 200)); // Cyan
    slotPen.setWidthF(1.4);
    p.setPen(slotPen);
    p.drawRect(QRectF(6, 4, 8, 3));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeImportIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Document with glow
    QPainterPath doc;
    doc.moveTo(6, 4);
    doc.lineTo(12, 4);
    doc.lineTo(14, 6);
    doc.lineTo(14, 16);
    doc.lineTo(6, 16);
    doc.closeSubpath();
    addMiniGlow(p, doc, neonPurple(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant purple gradient document
    QLinearGradient docGrad(6, 4, 14, 16);
    docGrad.setColorAt(0, QColor(200, 100, 255, 220)); // Light Purple
    docGrad.setColorAt(0.5, QColor(160, 32, 240, 200)); // Purple
    docGrad.setColorAt(1, QColor(138, 43, 226, 180));  // Blue Violet
    p.setBrush(docGrad);
    p.drawPath(doc);
    
    // Folded corner with orange accent
    QPainterPath corner;
    corner.moveTo(12, 4);
    corner.lineTo(12, 6);
    corner.lineTo(14, 6);
    QLinearGradient cornerGrad(12, 4, 14, 6);
    cornerGrad.setColorAt(0, QColor(255, 140, 0, 200));
    cornerGrad.setColorAt(1, QColor(255, 69, 0, 180));
    p.setBrush(cornerGrad);
    p.drawPath(corner);
    
    // Arrow pointing in with glow
    QPainterPath arrowPath;
    arrowPath.moveTo(3, 10);
    arrowPath.lineTo(8, 10);
    arrowPath.moveTo(6, 8);
    arrowPath.lineTo(8, 10);
    arrowPath.moveTo(6, 12);
    arrowPath.lineTo(8, 10);
    addMiniGlow(p, arrowPath, electricBlue(), 2);
    
    QPen arrowPen(QColor(125, 249, 255, 255)); // Electric Blue
    arrowPen.setWidthF(2.2);
    arrowPen.setCapStyle(Qt::RoundCap);
    p.setPen(arrowPen);
    p.drawLine(QPointF(3, 10), QPointF(8, 10));
    p.drawLine(QPointF(6, 8), QPointF(8, 10));
    p.drawLine(QPointF(6, 12), QPointF(8, 10));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeImageIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Frame with glow
    QPainterPath framePath;
    framePath.addRoundedRect(QRectF(4, 4, 12, 12), 2, 2);
    addMiniGlow(p, framePath, neonPink(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant pink frame gradient
    QLinearGradient frameGrad(4, 4, 16, 16);
    frameGrad.setColorAt(0, QColor(255, 105, 180, 220)); // Hot Pink
    frameGrad.setColorAt(0.5, QColor(255, 20, 147, 200)); // Deep Pink
    frameGrad.setColorAt(1, QColor(220, 20, 60, 180));   // Crimson
    p.setBrush(frameGrad);
    p.drawRoundedRect(QRectF(4, 4, 12, 12), 2, 2);
    
    // Vibrant sun with yellow-orange gradient
    QRadialGradient sunGrad(8, 7, 2);
    sunGrad.setColorAt(0, QColor(255, 255, 100, 255)); // Bright Yellow
    sunGrad.setColorAt(1, QColor(255, 215, 0, 240));   // Gold
    p.setBrush(sunGrad);
    p.setPen(QPen(QColor(255, 140, 0, 200), 1.0)); // Orange outline
    p.drawEllipse(QPointF(8, 7), 1.8, 1.8);
    
    // Mountain with green-blue gradient
    QPainterPath mountain;
    mountain.moveTo(4, 16);
    mountain.lineTo(9, 10);
    mountain.lineTo(13, 13);
    mountain.lineTo(16, 16);
    mountain.closeSubpath();
    
    QLinearGradient mountainGrad(9, 10, 13, 16);
    mountainGrad.setColorAt(0, QColor(57, 255, 20, 200));   // Neon Green
    mountainGrad.setColorAt(1, QColor(0, 206, 209, 180));   // Dark Turquoise
    p.setBrush(mountainGrad);
    p.setPen(QPen(QColor(255, 255, 255, 180), 1.2));
    p.drawPath(mountain);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeMaskIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Base frame
    QPainterPath frame;
    frame.addRoundedRect(QRectF(3, 3, 14, 14), 2, 2);
    addMiniGlow(p, frame, accent, 2);

    QLinearGradient frameGrad(3, 3, 17, 17);
    frameGrad.setColorAt(0, QColor(accent.red(), accent.green(), accent.blue(), 210));
    frameGrad.setColorAt(1, QColor(stroke.red(), stroke.green(), stroke.blue(), 180));
    p.setBrush(frameGrad);

    QPen framePen(QColor(255, 255, 255, 200));
    framePen.setWidthF(1.6);
    framePen.setCapStyle(Qt::RoundCap);
    framePen.setJoinStyle(Qt::RoundJoin);
    p.setPen(framePen);
    p.drawPath(frame);

    // Mask circle cutout
    QPen maskPen(QColor(10, 12, 18, 220));
    maskPen.setWidthF(1.6);
    p.setPen(maskPen);
    p.setBrush(QColor(10, 12, 18, 200));
    p.drawEllipse(QPointF(8, 8), 3.2, 3.2);

    // Mask block overlay
    QPainterPath block;
    block.addRoundedRect(QRectF(10.5, 10.5, 5.5, 5.5), 1.2, 1.2);
    QLinearGradient blockGrad(10.5, 10.5, 16, 16);
    blockGrad.setColorAt(0, QColor(255, 255, 255, 220));
    blockGrad.setColorAt(1, QColor(220, 230, 255, 200));
    p.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
    p.setBrush(blockGrad);
    p.drawPath(block);

    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeExportIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Document with glow
    QPainterPath docPath;
    docPath.addRoundedRect(QRectF(4, 4, 10, 12), 1.5, 1.5);
    addMiniGlow(p, docPath, neonGreen(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant gradient document
    QLinearGradient docGrad(4, 4, 14, 16);
    docGrad.setColorAt(0, QColor(57, 255, 20, 220));    // Neon Green
    docGrad.setColorAt(0.5, QColor(124, 252, 0, 200));  // Lawn Green
    docGrad.setColorAt(1, QColor(0, 206, 209, 180));    // Dark Turquoise
    p.setBrush(docGrad);
    p.drawRoundedRect(QRectF(4, 4, 10, 12), 1.5, 1.5);
    
    // Arrow pointing out with glow
    QPainterPath arrowPath;
    arrowPath.moveTo(9, 10);
    arrowPath.lineTo(16, 10);
    arrowPath.moveTo(14, 8);
    arrowPath.lineTo(16, 10);
    arrowPath.moveTo(14, 12);
    arrowPath.lineTo(16, 10);
    addMiniGlow(p, arrowPath, neonOrange(), 2);
    
    QPen arrowPen(QColor(255, 140, 0, 255)); // Orange
    arrowPen.setWidthF(2.2);
    arrowPen.setCapStyle(Qt::RoundCap);
    p.setPen(arrowPen);
    p.drawLine(QPointF(9, 10), QPointF(16, 10));
    p.drawLine(QPointF(14, 8), QPointF(16, 10));
    p.drawLine(QPointF(14, 12), QPointF(16, 10));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makePlayIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Play triangle with glow
    QPainterPath play;
    play.moveTo(7, 5);
    play.lineTo(16, 10);
    play.lineTo(7, 15);
    play.closeSubpath();
    addMiniGlow(p, play, neonPink(), 4);
    
    QPen pen(QColor(255, 255, 255, 220));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant gradient fill
    QLinearGradient playGrad(7, 5, 16, 15);
    playGrad.setColorAt(0, QColor(255, 105, 180, 240)); // Hot Pink
    playGrad.setColorAt(0.5, QColor(255, 20, 147, 220)); // Deep Pink
    playGrad.setColorAt(1, QColor(255, 140, 0, 200));   // Orange
    p.setBrush(playGrad);
    p.drawPath(play);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeComputerIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Screen with glow
    QPainterPath screenPath;
    screenPath.addRoundedRect(QRectF(4, 4, 12, 9), 1.5, 1.5);
    addMiniGlow(p, screenPath, electricBlue(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    
    // Vibrant monitor gradient
    QLinearGradient monitorGrad(4, 4, 16, 13);
    monitorGrad.setColorAt(0, QColor(125, 249, 255, 220)); // Electric Blue
    monitorGrad.setColorAt(0.5, QColor(30, 144, 255, 200)); // Dodger Blue
    monitorGrad.setColorAt(1, QColor(0, 191, 255, 180));   // Deep Sky Blue
    p.setBrush(monitorGrad);
    p.drawRoundedRect(QRectF(4, 4, 12, 9), 1.5, 1.5);
    
    // Stand with gradient
    QLinearGradient standGrad(10, 13, 10, 15);
    standGrad.setColorAt(0, QColor(200, 100, 255, 255));
    standGrad.setColorAt(1, QColor(160, 32, 240, 255));
    QPen standPen;
    standPen.setBrush(standGrad);
    standPen.setWidthF(2.0);
    standPen.setCapStyle(Qt::RoundCap);
    p.setPen(standPen);
    p.drawLine(QPointF(10, 13), QPointF(10, 15));
    p.drawLine(QPointF(7, 15), QPointF(13, 15));
    
    // Screen content - bright indicator
    QRadialGradient dotGrad(10, 8.5, 2);
    dotGrad.setColorAt(0, QColor(255, 255, 100, 255)); // Yellow
    dotGrad.setColorAt(1, QColor(255, 215, 0, 220));   // Gold
    p.setBrush(dotGrad);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(10, 8.5), 2, 2);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeZoomInIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Magnifying glass with glow
    QPainterPath glassPath;
    glassPath.addEllipse(QPointF(9, 9), 5, 5);
    addMiniGlow(p, glassPath, electricBlue(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.8);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Vibrant glass gradient
    QRadialGradient glassGrad(9, 9, 5);
    glassGrad.setColorAt(0, QColor(125, 249, 255, 200)); // Electric Blue
    glassGrad.setColorAt(0.6, QColor(30, 144, 255, 160));
    glassGrad.setColorAt(1, QColor(0, 191, 255, 120));
    p.setBrush(glassGrad);
    p.drawEllipse(QPointF(9, 9), 5, 5);
    
    // Vibrant handle with glow
    QPainterPath handlePath;
    handlePath.moveTo(13, 13);
    handlePath.lineTo(16, 16);
    addMiniGlow(p, handlePath, neonOrange(), 2);
    
    QPen handlePen(QColor(255, 140, 0, 255)); // Orange
    handlePen.setWidthF(2.4);
    handlePen.setCapStyle(Qt::RoundCap);
    p.setPen(handlePen);
    p.drawLine(QPointF(13, 13), QPointF(16, 16));
    
    // Plus sign with glow
    QPen plusPen(QColor(57, 255, 20, 255)); // Neon Green
    plusPen.setWidthF(2.2);
    plusPen.setCapStyle(Qt::RoundCap);
    p.setPen(plusPen);
    p.drawLine(QPointF(9, 7), QPointF(9, 11));
    p.drawLine(QPointF(7, 9), QPointF(11, 9));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeZoomOutIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Magnifying glass with glow
    QPainterPath glassPath;
    glassPath.addEllipse(QPointF(9, 9), 5, 5);
    addMiniGlow(p, glassPath, neonPurple(), 3);
    
    QPen pen(QColor(255, 255, 255, 200));
    pen.setWidthF(1.8);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Vibrant purple gradient
    QRadialGradient glassGrad(9, 9, 5);
    glassGrad.setColorAt(0, QColor(200, 100, 255, 200)); // Light Purple
    glassGrad.setColorAt(0.6, QColor(160, 32, 240, 160));
    glassGrad.setColorAt(1, QColor(138, 43, 226, 120));
    p.setBrush(glassGrad);
    p.drawEllipse(QPointF(9, 9), 5, 5);
    
    // Vibrant handle
    QPainterPath handlePath;
    handlePath.moveTo(13, 13);
    handlePath.lineTo(16, 16);
    addMiniGlow(p, handlePath, neonOrange(), 2);
    
    QPen handlePen(QColor(255, 140, 0, 255)); // Orange
    handlePen.setWidthF(2.4);
    handlePen.setCapStyle(Qt::RoundCap);
    p.setPen(handlePen);
    p.drawLine(QPointF(13, 13), QPointF(16, 16));
    
    // Minus sign with glow
    QPen minusPen(QColor(255, 20, 147, 255)); // Deep Pink
    minusPen.setWidthF(2.2);
    minusPen.setCapStyle(Qt::RoundCap);
    p.setPen(minusPen);
    p.drawLine(QPointF(7, 9), QPointF(11, 9));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeZoomFitIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    QPen pen(stroke);
    pen.setWidthF(1.8);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    
    // Expand arrows in corners
    QLinearGradient arrowGrad(5, 5, 15, 15);
    QColor fillLight = accent.lighter(130);
    fillLight.setAlpha(220);
    QColor fillDark = accent;
    fillDark.setAlpha(170);
    arrowGrad.setColorAt(0, fillLight);
    arrowGrad.setColorAt(1, fillDark);
    
    // Four corner arrows
    p.drawLine(QPointF(5, 8), QPointF(5, 5));
    p.drawLine(QPointF(5, 5), QPointF(8, 5));
    
    p.drawLine(QPointF(15, 8), QPointF(15, 5));
    p.drawLine(QPointF(15, 5), QPointF(12, 5));
    
    p.drawLine(QPointF(5, 12), QPointF(5, 15));
    p.drawLine(QPointF(5, 15), QPointF(8, 15));
    
    p.drawLine(QPointF(15, 12), QPointF(15, 15));
    p.drawLine(QPointF(15, 15), QPointF(12, 15));
    
    // Center rectangle
    p.setBrush(arrowGrad);
    p.drawRoundedRect(QRectF(8, 8, 4, 4), 1, 1);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeUndoIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Curved arrow with glow
    QPainterPath curve;
    curve.moveTo(14, 12);
    curve.arcTo(QRectF(6, 6, 8, 8), 0, 180);
    addMiniGlow(p, curve, neonOrange(), 3);
    
    QLinearGradient curveGrad(14, 12, 6, 10);
    curveGrad.setColorAt(0, QColor(255, 140, 0, 255));  // Orange
    curveGrad.setColorAt(0.5, QColor(255, 215, 0, 255)); // Gold
    curveGrad.setColorAt(1, QColor(255, 255, 100, 255)); // Yellow
    QPen pen;
    pen.setBrush(curveGrad);
    pen.setWidthF(2.4);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.drawPath(curve);
    
    // Arrow head with gradient and glow
    QPainterPath head;
    head.moveTo(6, 10);
    head.lineTo(4, 7);
    head.lineTo(8, 8);
    head.closeSubpath();
    addMiniGlow(p, head, neonGreen(), 2);
    
    QLinearGradient arrowGrad(4, 7, 8, 10);
    arrowGrad.setColorAt(0, QColor(57, 255, 20, 240));  // Neon Green
    arrowGrad.setColorAt(1, QColor(124, 252, 0, 220));  // Lawn Green
    p.fillPath(head, arrowGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawPath(head);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeRedoIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Curved arrow with glow (mirrored)
    QPainterPath curve;
    curve.moveTo(6, 12);
    curve.arcTo(QRectF(6, 6, 8, 8), 180, 180);
    addMiniGlow(p, curve, electricBlue(), 3);
    
    QLinearGradient curveGrad(6, 12, 14, 10);
    curveGrad.setColorAt(0, QColor(125, 249, 255, 255)); // Electric Blue
    curveGrad.setColorAt(0.5, QColor(30, 144, 255, 255)); // Dodger Blue
    curveGrad.setColorAt(1, QColor(0, 191, 255, 255));   // Deep Sky Blue
    QPen pen;
    pen.setBrush(curveGrad);
    pen.setWidthF(2.4);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.drawPath(curve);
    
    // Arrow head with gradient and glow
    QPainterPath head;
    head.moveTo(14, 10);
    head.lineTo(16, 7);
    head.lineTo(12, 8);
    head.closeSubpath();
    addMiniGlow(p, head, neonPurple(), 2);
    
    QLinearGradient arrowGrad(12, 7, 16, 10);
    arrowGrad.setColorAt(0, QColor(200, 100, 255, 240)); // Light Purple
    arrowGrad.setColorAt(1, QColor(160, 32, 240, 220));  // Purple
    p.fillPath(head, arrowGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawPath(head);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::make3DViewIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // 3D Cube with vibrant electric blue
    QPainterPath cube;
    
    // Front face
    cube.moveTo(5, 8);
    cube.lineTo(10, 5);
    cube.lineTo(15, 8);
    cube.lineTo(10, 11);
    cube.closeSubpath();
    
    // Side face
    cube.moveTo(15, 8);
    cube.lineTo(16, 10);
    cube.lineTo(16, 16);
    cube.lineTo(15, 14);
    cube.closeSubpath();
    
    // Bottom face
    cube.moveTo(10, 11);
    cube.lineTo(15, 14);
    cube.lineTo(10, 17);
    cube.lineTo(5, 14);
    cube.closeSubpath();
    
    // Add glow
    addMiniGlow(p, cube, electricBlue(), 3);
    
    // Fill with gradient
    QLinearGradient grad(5, 5, 16, 17);
    grad.setColorAt(0, QColor(125, 249, 255, 240)); // Electric Blue
    grad.setColorAt(0.5, QColor(30, 144, 255, 220)); // Dodger Blue
    grad.setColorAt(1, QColor(0, 191, 255, 200));   // Deep Sky Blue
    
    p.fillPath(cube, grad);
    p.setPen(QPen(QColor(255, 255, 255, 180), 1.5));
    p.drawPath(cube);
    
    // Edge highlights
    p.setPen(QPen(QColor(255, 255, 255, 120), 1.0));
    p.drawLine(QPointF(10, 11), QPointF(15, 14));
    p.drawLine(QPointF(10, 11), QPointF(10, 17));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makePanelsIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Two stacked panels with vibrant colors
    // Main panel (outer)
    QPainterPath mainPanel;
    mainPanel.addRoundedRect(QRectF(3, 3, 14, 14), 2, 2);
    addMiniGlow(p, mainPanel, neonPurple(), 3);
    
    // Main panel gradient fill
    QLinearGradient mainGrad(3, 3, 17, 17);
    mainGrad.setColorAt(0, QColor(160, 32, 240, 240)); // Purple
    mainGrad.setColorAt(1, QColor(138, 43, 226, 220)); // Blue Violet
    p.fillPath(mainPanel, mainGrad);
    
    // Inner panel divider (accent)
    p.fillRect(QRectF(3, 9, 14, 1), QColor(0, 255, 255, 180)); // Cyan divider
    
    // Top section panel
    QPainterPath topPanel;
    topPanel.addRect(QRectF(4, 4, 12, 4));
    p.fillPath(topPanel, QColor(200, 100, 255, 80)); // Light Purple fill
    
    // Bottom section panel  
    QPainterPath bottomPanel;
    bottomPanel.addRect(QRectF(4, 10, 12, 6));
    p.fillPath(bottomPanel, QColor(100, 200, 255, 80)); // Light Cyan fill
    
    // Border
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawRoundedRect(QRectF(3, 3, 14, 14), 2, 2);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeZoomMenuIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Magnifying glass with zoom controls
    // Glass circle
    QPainterPath glass;
    glass.addEllipse(QRectF(3, 3, 10, 10));
    addMiniGlow(p, glass, electricBlue(), 3);
    
    // Glass gradient fill
    QRadialGradient glassGrad(8, 8, 5);
    glassGrad.setColorAt(0, QColor(125, 249, 255, 220)); // Electric Blue center
    glassGrad.setColorAt(1, QColor(30, 144, 255, 200)); // Dodger Blue edge
    p.fillPath(glass, glassGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.8));
    p.drawPath(glass);
    
    // Handle with gradient
    p.setPen(QPen(QColor(255, 140, 0, 255), 2.0)); // Orange handle
    p.drawLine(QPointF(12, 12), QPointF(17, 17));
    
    // Plus sign in center (zoom in indicator)
    p.setPen(QPen(QColor(57, 255, 20, 240), 1.8)); // Neon Green
    p.drawLine(QPointF(8, 6), QPointF(8, 10)); // Vertical
    p.drawLine(QPointF(6, 8), QPointF(10, 8)); // Horizontal
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeMaterialIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Material swatch / palette icon with vibrant colors
    // Main square
    QPainterPath square;
    square.addRoundedRect(QRectF(4, 4, 12, 12), 2, 2);
    addMiniGlow(p, square, neonOrange(), 3);
    
    // Gradient from orange to warm colors
    QLinearGradient materialGrad(4, 4, 16, 16);
    materialGrad.setColorAt(0, QColor(255, 140, 0, 240));   // Orange
    materialGrad.setColorAt(0.5, QColor(255, 165, 0, 220)); // Light Orange
    materialGrad.setColorAt(1, QColor(255, 69, 0, 200));    // Orange Red
    p.fillPath(square, materialGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawRoundedRect(QRectF(4, 4, 12, 12), 2, 2);
    
    // Small colored samples inside
    p.fillRect(QRectF(5, 5, 4, 4), QColor(255, 215, 0, 200)); // Gold dot
    p.fillRect(QRectF(11, 5, 4, 4), QColor(255, 20, 147, 180)); // Pink dot
    p.fillRect(QRectF(5, 11, 4, 4), QColor(0, 255, 255, 180)); // Cyan dot
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeMachineIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Laser cutter icon - simplified machine representation
    // Main body box
    QPainterPath body;
    body.addRoundedRect(QRectF(3, 6, 14, 8), 1.5, 1.5);
    addMiniGlow(p, body, neonBlue(), 3);
    
    // Body gradient (electric blue)
    QLinearGradient bodyGrad(3, 6, 17, 14);
    bodyGrad.setColorAt(0, QColor(30, 144, 255, 240));    // Dodger Blue
    bodyGrad.setColorAt(1, QColor(0, 191, 255, 200));     // Deep Sky Blue
    p.fillPath(body, bodyGrad);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
    p.drawRoundedRect(QRectF(3, 6, 14, 8), 1.5, 1.5);
    
    // Top indicator - laser ready
    QRadialGradient laserGrad(10, 4, 2);
    laserGrad.setColorAt(0, QColor(255, 100, 100, 255)); // Red laser
    laserGrad.setColorAt(1, QColor(255, 50, 50, 200));
    p.setBrush(laserGrad);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(10, 4), 2, 2);
    
    // Status indicator light
    p.setBrush(QColor(57, 255, 20, 240)); // Neon Green
    p.drawEllipse(QPointF(15, 10), 1.5, 1.5);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeSmooshLayersIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Merge/collapse icon - multiple layers merging into one
    // Top layer - Purple
    QPainterPath layer1;
    layer1.addRoundedRect(QRectF(3, 3, 14, 4), 1.5, 1.5);
    addMiniGlow(p, layer1, neonPurple(), 2);
    QLinearGradient grad1(3, 3, 17, 7);
    grad1.setColorAt(0, QColor(160, 32, 240, 240));
    grad1.setColorAt(1, QColor(138, 43, 226, 200));
    p.fillPath(layer1, grad1);
    p.setPen(QPen(QColor(255, 255, 255, 200), 1.2));
    p.drawRoundedRect(QRectF(3, 3, 14, 4), 1.5, 1.5);
    
    // Middle layer - Cyan (transitioning)
    QPainterPath layer2;
    layer2.addRoundedRect(QRectF(4, 8, 12, 3), 1.5, 1.5);
    QLinearGradient grad2(4, 8, 16, 11);
    grad2.setColorAt(0, QColor(0, 255, 255, 200));
    grad2.setColorAt(1, QColor(0, 191, 255, 160));
    p.fillPath(layer2, grad2);
    p.drawRoundedRect(QRectF(4, 8, 12, 3), 1.5, 1.5);
    
    // Bottom layer - merged result (Orange/Green merge indicator)
    QPainterPath result;
    result.addRoundedRect(QRectF(3, 13, 14, 4), 1.5, 1.5);
    addMiniGlow(p, result, neonGreen(), 2);
    QLinearGradient gradResult(3, 13, 17, 17);
    gradResult.setColorAt(0, QColor(57, 255, 20, 240));
    gradResult.setColorAt(1, QColor(124, 252, 0, 220));
    p.fillPath(result, gradResult);
    p.drawRoundedRect(QRectF(3, 13, 14, 4), 1.5, 1.5);
    
    // Merge arrows pointing down
    p.setPen(QPen(QColor(255, 255, 255, 150), 1.0));
    p.drawLine(QPointF(10, 7), QPointF(10, 8));
    p.drawLine(QPointF(10, 12), QPointF(10, 13));
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeRasterSettingsIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Raster settings icon: Image/photo with adjustment sliders overlay
    // Base image rectangle with gradient (photo symbol)
    QPainterPath imgRect;
    imgRect.addRoundedRect(QRectF(2, 2, 16, 11), 1.5, 1.5);
    
    // Image background gradient (cyan to blue - representing photo)
    QLinearGradient imgGrad(2, 2, 18, 13);
    imgGrad.setColorAt(0, QColor(0, 255, 255, 200));
    imgGrad.setColorAt(0.5, QColor(30, 144, 255, 200));
    imgGrad.setColorAt(1, QColor(0, 191, 255, 180));
    p.fillPath(imgRect, imgGrad);
    
    // Image border with glow
    addMiniGlow(p, imgRect, electricBlue(), 2);
    p.setPen(QPen(electricBlue(), 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(2, 2, 16, 11), 1.5, 1.5);
    
    // Small mountain/image icon inside
    QPainterPath mountain;
    mountain.moveTo(5, 10);
    mountain.lineTo(8, 6);
    mountain.lineTo(11, 10);
    mountain.lineTo(5, 10);
    p.setPen(QPen(QColor(255, 255, 255, 150), 1.0));
    p.setBrush(QColor(255, 255, 255, 100));
    p.drawPath(mountain);
    
    // Small sun/circle
    p.setBrush(QColor(255, 200, 0, 180));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(14, 5), 1.5, 1.5);
    
    // Settings/adjustment sliders overlay at bottom (orange gradient)
    QPainterPath slider1;
    slider1.addRoundedRect(QRectF(3, 14, 6, 1.5), 0.5, 0.5);
    QPainterPath slider2;
    slider2.addRoundedRect(QRectF(3, 17, 9, 1.5), 0.5, 0.5);
    
    QLinearGradient sliderGrad(3, 14, 12, 18);
    sliderGrad.setColorAt(0, neonOrange());
    sliderGrad.setColorAt(1, QColor(255, 100, 0, 220));
    
    addMiniGlow(p, slider1, neonOrange(), 2);
    addMiniGlow(p, slider2, neonOrange(), 2);
    p.fillPath(slider1, sliderGrad);
    p.fillPath(slider2, sliderGrad);
    
    // Slider handles (bright dots)
    p.setBrush(QColor(255, 255, 255, 240));
    p.drawEllipse(QPointF(7, 14.75), 1.2, 1.2);
    p.drawEllipse(QPointF(9, 17.75), 1.2, 1.2);
    
    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeAiToolsIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // AI Tools icon: Neural network / brain chip with circuit pattern
    // Central processor/chip outline
    QPainterPath chip;
    chip.addRoundedRect(QRectF(6, 6, 8, 8), 1.5, 1.5);
    
    // Chip gradient (Purple to Pink - AI/intelligence)
    QLinearGradient chipGrad(6, 6, 14, 14);
    chipGrad.setColorAt(0, QColor(160, 32, 240, 240)); // Neon Purple
    chipGrad.setColorAt(0.5, QColor(138, 43, 226, 220));
    chipGrad.setColorAt(1, QColor(255, 20, 147, 200)); // Neon Pink
    
    addMiniGlow(p, chip, neonPurple(), 3);
    p.fillPath(chip, chipGrad);
    p.setPen(QPen(electricBlue(), 1.5));
    p.drawRoundedRect(QRectF(6, 6, 8, 8), 1.5, 1.5);
    
    // Neural network nodes (small circles inside)
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(125, 249, 255, 220)); // Electric Blue
    p.drawEllipse(QPointF(8, 8), 1.0, 1.0);
    p.drawEllipse(QPointF(12, 8), 1.0, 1.0);
    p.drawEllipse(QPointF(8, 12), 1.0, 1.0);
    p.drawEllipse(QPointF(12, 12), 1.0, 1.0);
    
    // Connection lines (neural paths)
    QPen connPen(QColor(0, 255, 255, 150), 0.8);
    p.setPen(connPen);
    p.drawLine(QPointF(8, 8), QPointF(12, 8));
    p.drawLine(QPointF(8, 12), QPointF(12, 12));
    p.drawLine(QPointF(8, 8), QPointF(8, 12));
    p.drawLine(QPointF(12, 8), QPointF(12, 12));
    p.drawLine(QPointF(8, 8), QPointF(12, 12));
    p.drawLine(QPointF(12, 8), QPointF(8, 12));
    
    // External circuit connections (pins radiating out)
    QPen pinPen(neonOrange(), 1.5);
    pinPen.setCapStyle(Qt::RoundCap);
    p.setPen(pinPen);
    
    // Top pins
    p.drawLine(QPointF(8, 6), QPointF(8, 3));
    p.drawLine(QPointF(12, 6), QPointF(12, 3));
    // Bottom pins
    p.drawLine(QPointF(8, 14), QPointF(8, 17));
    p.drawLine(QPointF(12, 14), QPointF(12, 17));
    // Left pins
    p.drawLine(QPointF(6, 8), QPointF(3, 8));
    p.drawLine(QPointF(6, 12), QPointF(3, 12));
    // Right pins
    p.drawLine(QPointF(14, 8), QPointF(17, 8));
    p.drawLine(QPointF(14, 12), QPointF(17, 12));
    
    // Pin end dots (connection points)
    p.setBrush(neonGreen());
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(8, 3), 0.8, 0.8);
    p.drawEllipse(QPointF(12, 3), 0.8, 0.8);
    p.drawEllipse(QPointF(8, 17), 0.8, 0.8);
    p.drawEllipse(QPointF(12, 17), 0.8, 0.8);
    p.drawEllipse(QPointF(3, 8), 0.8, 0.8);
    p.drawEllipse(QPointF(3, 12), 0.8, 0.8);
    p.drawEllipse(QPointF(17, 8), 0.8, 0.8);
    p.drawEllipse(QPointF(17, 12), 0.8, 0.8);

    p.end();
    return makeOutlinedIcon(pm);
}

QIcon icons_helpers::makeHamburgerIcon(const QColor &accent, const QColor &stroke) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(QColor(245, 245, 255, 220));
    pen.setWidthF(2.0);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);

    // Three horizontal lines
    p.drawLine(QPointF(4, 6), QPointF(16, 6));
    p.drawLine(QPointF(4, 10), QPointF(16, 10));
    p.drawLine(QPointF(4, 14), QPointF(16, 14));

    // Subtle glow
    QPen glowPen(accent);
    glowPen.setWidthF(2.0);
    glowPen.setCapStyle(Qt::RoundCap);
    glowPen.setColor(QColor(accent.red(), accent.green(), accent.blue(), 40));
    p.setPen(glowPen);
    p.drawLine(QPointF(4, 6), QPointF(16, 6));
    p.drawLine(QPointF(4, 10), QPointF(16, 10));
    p.drawLine(QPointF(4, 14), QPointF(16, 14));

    p.end();
    return makeOutlinedIcon(pm);
}

