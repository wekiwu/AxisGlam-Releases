// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "tool_icon_for.h"

#include <QtGui/QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QPen>
#include <QFont>

#include <cmath>

// Futuristic color palette
static QColor neonCyan() { return QColor(0, 255, 255); }
static QColor neonPurple() { return QColor(160, 32, 240); }
static QColor neonBlue() { return QColor(30, 144, 255); }
static QColor neonPink() { return QColor(255, 20, 147); }
static QColor neonGreen() { return QColor(57, 255, 20); }
static QColor neonOrange() { return QColor(255, 140, 0); }
static QColor electricBlue() { return QColor(125, 249, 255); }

// Helper function to add glow effect
static void addGlowEffect(QPainter &p, const QPainterPath &path, const QColor &glowColor, qreal radius = 6) {
    for (int i = 3; i >= 1; --i) {
        QColor glow = glowColor;
        glow.setAlpha(40 / i);
        QPen glowPen(glow, i * 2.0);
        glowPen.setCapStyle(Qt::RoundCap);
        glowPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(glowPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

QIcon toolIconFor(const QString &tool, const QPalette &pal) {
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    
    // Use vibrant futuristic colors based on tool type
    QColor primaryColor = neonBlue();
    QPen pen(primaryColor);
    pen.setWidthF(3.5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    const QString t = tool.trimmed().toLower();
    if (t == "rect") {
        QColor rectColor = neonCyan();
        // Add glow effect first
        QPainterPath rectPath;
        rectPath.addRoundedRect(QRectF(16, 18, 32, 28), 6, 6);
        addGlowEffect(p, rectPath, rectColor);
        
        // Vibrant gradient fill
        QLinearGradient grad(16, 18, 48, 46);
        grad.setColorAt(0, QColor(0, 255, 255, 200));  // Cyan
        grad.setColorAt(0.5, QColor(30, 144, 255, 180)); // Blue
        grad.setColorAt(1, QColor(0, 191, 255, 160));    // Deep Sky Blue
        p.setBrush(grad);
        
        QPen rectPen(rectColor, 3.0);
        rectPen.setCapStyle(Qt::RoundCap);
        rectPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(rectPen);
        p.drawRoundedRect(QRectF(16, 18, 32, 28), 6, 6);
    } else if (t == "circle") {
        QColor circleColor = neonPurple();
        // Add glow effect
        QPainterPath circlePath;
        circlePath.addEllipse(QPointF(32, 32), 16, 16);
        addGlowEffect(p, circlePath, circleColor);
        
        // Vibrant radial gradient
        QRadialGradient grad(32, 32, 16);
        grad.setColorAt(0, QColor(200, 100, 255, 200)); // Light purple
        grad.setColorAt(0.6, QColor(160, 32, 240, 180)); // Purple
        grad.setColorAt(1, QColor(138, 43, 226, 140));   // Blue Violet
        p.setBrush(grad);
        
        QPen circlePen(circleColor, 3.0);
        circlePen.setCapStyle(Qt::RoundCap);
        p.setPen(circlePen);
        p.drawEllipse(QPointF(32, 32), 16, 16);
    } else if (t == "line") {
        QColor lineColor = neonPink();
        // Add glow effect
        QPainterPath linePath;
        linePath.moveTo(16, 46);
        linePath.lineTo(48, 18);
        addGlowEffect(p, linePath, lineColor, 5);
        
        // Vibrant gradient stroke
        QLinearGradient lineGrad(16, 46, 48, 18);
        lineGrad.setColorAt(0, QColor(255, 105, 180, 255)); // Hot Pink
        lineGrad.setColorAt(0.5, QColor(255, 20, 147, 255)); // Deep Pink
        lineGrad.setColorAt(1, QColor(255, 140, 0, 255));   // Orange
        QPen linePen;
        linePen.setBrush(lineGrad);
        linePen.setWidthF(4.0);
        linePen.setCapStyle(Qt::RoundCap);
        p.setPen(linePen);
        p.drawLine(QPointF(16, 46), QPointF(48, 18));
    } else if (t == "pencil") {
        QColor pencilColor = neonGreen();
        
        // Pencil body with glow
        QPainterPath body;
        body.moveTo(18, 44);
        body.lineTo(42, 20);
        addGlowEffect(p, body, pencilColor, 4);
        
        QLinearGradient bodyGrad(18, 44, 42, 20);
        bodyGrad.setColorAt(0, QColor(57, 255, 20, 255));   // Neon Green
        bodyGrad.setColorAt(1, QColor(124, 252, 0, 255));   // Lawn Green
        QPen bodyPen;
        bodyPen.setBrush(bodyGrad);
        bodyPen.setWidthF(4.0);
        bodyPen.setCapStyle(Qt::RoundCap);
        p.setPen(bodyPen);
        p.drawPath(body);
        
        // Pencil tip with vibrant gradient
        QPainterPath tip;
        tip.moveTo(42, 20);
        tip.lineTo(50, 28);
        tip.lineTo(46, 32);
        tip.closeSubpath();
        
        QLinearGradient tipGrad(42, 20, 48, 30);
        tipGrad.setColorAt(0, QColor(255, 255, 0, 240));  // Yellow
        tipGrad.setColorAt(1, QColor(255, 215, 0, 220));  // Gold
        p.setBrush(tipGrad);
        p.setPen(QPen(QColor(200, 200, 0), 2.0));
        p.drawPath(tip);
    } else if (t == "pen" || t == "bezier") {
        QColor penColor = electricBlue();
        
        // Main bezier curve with glow
        QPainterPath curve;
        curve.moveTo(16, 40);
        curve.cubicTo(24, 20, 40, 44, 48, 24);
        addGlowEffect(p, curve, penColor, 5);
        
        QLinearGradient curveGrad(16, 40, 48, 24);
        curveGrad.setColorAt(0, QColor(125, 249, 255, 255)); // Electric Blue
        curveGrad.setColorAt(0.5, QColor(0, 191, 255, 255)); // Deep Sky Blue
        curveGrad.setColorAt(1, QColor(30, 144, 255, 255));  // Dodger Blue
        QPen curvePen;
        curvePen.setBrush(curveGrad);
        curvePen.setWidthF(4.0);
        curvePen.setCapStyle(Qt::RoundCap);
        p.setPen(curvePen);
        p.drawPath(curve);
        
        // Control lines with subtle glow
        QPen dotPen(QColor(100, 200, 255, 180), 2.0);
        dotPen.setStyle(Qt::DashLine);
        p.setPen(dotPen);
        p.drawLine(QPointF(16, 40), QPointF(24, 20));
        p.drawLine(QPointF(48, 24), QPointF(40, 44));
        
        // Vibrant control points with radial gradients
        QRadialGradient mainGrad(32, 32, 8);
        mainGrad.setColorAt(0, QColor(125, 249, 255, 240));
        mainGrad.setColorAt(1, QColor(30, 144, 255, 200));
        p.setBrush(mainGrad);
        p.setPen(QPen(QColor(255, 255, 255, 200), 2.0));
        p.drawEllipse(QPointF(16, 40), 5, 5);
        p.drawEllipse(QPointF(48, 24), 5, 5);
        
        // Neon yellow control handles
        QRadialGradient ctrlGrad(32, 32, 4);
        ctrlGrad.setColorAt(0, QColor(255, 255, 100, 255));
        ctrlGrad.setColorAt(1, QColor(255, 215, 0, 220));
        p.setBrush(ctrlGrad);
        p.setPen(QPen(QColor(255, 255, 255, 180), 2.0));
        p.drawEllipse(QPointF(24, 20), 4, 4);
        p.drawEllipse(QPointF(40, 44), 4, 4);
    } else if (t == "text") {
        QFont font;
        font.setBold(true);
        font.setPointSize(36);
        p.setFont(font);
        
        QPainterPath textPath;
        textPath.addText(QPointF(0, 0), font, "T");
        QRectF bounds = textPath.boundingRect();
        textPath.translate(32 - bounds.center().x(), 32 - bounds.center().y());
        
        // Add colorful glow
        addGlowEffect(p, textPath, neonOrange(), 6);
        
        // Vibrant gradient fill
        QLinearGradient textGrad(32, 12, 32, 52);
        textGrad.setColorAt(0, QColor(255, 140, 0, 255));   // Orange
        textGrad.setColorAt(0.5, QColor(255, 69, 0, 255));  // Orange Red
        textGrad.setColorAt(1, QColor(255, 20, 147, 255));  // Deep Pink
        p.setBrush(textGrad);
        p.setPen(QPen(QColor(255, 255, 255, 200), 2.0));
        p.drawPath(textPath);
    } else if (t == "offset") {
        QColor offsetColor = neonCyan();
        
        // Inner rectangle with glow
        QPainterPath innerPath;
        innerPath.addRoundedRect(QRectF(16, 18, 28, 24), 5, 5);
        addGlowEffect(p, innerPath, offsetColor, 4);
        
        QLinearGradient grad1(16, 18, 44, 42);
        grad1.setColorAt(0, QColor(0, 255, 255, 180));     // Cyan
        grad1.setColorAt(1, QColor(0, 191, 255, 140));     // Deep Sky Blue
        p.setBrush(grad1);
        p.setPen(QPen(offsetColor, 2.5));
        p.drawRoundedRect(QRectF(16, 18, 28, 24), 5, 5);
        
        // Outer rectangle with glow (offset)
        QPainterPath outerPath;
        outerPath.addRoundedRect(QRectF(22, 24, 28, 24), 5, 5);
        addGlowEffect(p, outerPath, neonPink(), 4);
        
        QLinearGradient grad2(22, 24, 50, 48);
        grad2.setColorAt(0, QColor(255, 105, 180, 180));   // Hot Pink
        grad2.setColorAt(1, QColor(255, 20, 147, 140));    // Deep Pink
        p.setBrush(grad2);
        p.setPen(QPen(neonPink(), 2.5));
        p.drawRoundedRect(QRectF(22, 24, 28, 24), 5, 5);
    } else if (t == "hex" || t == "hexagon" || t == "polygon") {
        QColor hexColor = neonPurple();
        
        QPolygonF poly;
        poly.reserve(6);
        const QPointF c(32.0, 32.0);
        const double r = 18.0;
        for (int i = 0; i < 6; ++i) {
            const double a = (M_PI / 3.0) * double(i) - (M_PI / 2.0);
            poly.push_back(QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a)));
        }
        
        // Add glow
        QPainterPath hexPath;
        hexPath.addPolygon(poly);
        addGlowEffect(p, hexPath, hexColor, 5);
        
        // Vibrant gradient fill
        QLinearGradient polyGrad(32, 14, 32, 50);
        polyGrad.setColorAt(0, QColor(200, 100, 255, 200)); // Light Purple
        polyGrad.setColorAt(0.5, QColor(160, 32, 240, 180)); // Purple
        polyGrad.setColorAt(1, QColor(138, 43, 226, 160));  // Blue Violet
        p.setBrush(polyGrad);
        p.setPen(QPen(hexColor, 3.0));
        p.drawPolygon(poly);
    } else if (t == "array" || t == "grid" || t == "array-grid") {
        QColor gridColor = neonCyan();
        QColor accent = neonPurple();

        // Grid of dots
        QPainterPath dots;
        const QList<QPointF> centers = {
            QPointF(20, 22), QPointF(32, 22), QPointF(44, 22),
            QPointF(20, 34), QPointF(32, 34), QPointF(44, 34),
            QPointF(20, 46), QPointF(32, 46), QPointF(44, 46)
        };
        for (const QPointF &c : centers) {
            dots.addEllipse(c, 3.2, 3.2);
        }
        addGlowEffect(p, dots, gridColor, 4);
        QLinearGradient dotGrad(16, 18, 48, 50);
        dotGrad.setColorAt(0, QColor(0, 255, 255, 220));
        dotGrad.setColorAt(1, QColor(160, 32, 240, 200));
        p.setBrush(dotGrad);
        p.setPen(QPen(QColor(255, 255, 255, 200), 1.2));
        p.drawPath(dots);

        // Duplication arrow
        QPainterPath arrow;
        arrow.moveTo(46, 16);
        arrow.lineTo(54, 24);
        arrow.lineTo(50, 24);
        arrow.lineTo(50, 32);
        arrow.moveTo(54, 24);
        arrow.lineTo(54, 20);
        addGlowEffect(p, arrow, accent, 4);
        p.setPen(QPen(accent, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(arrow);
    } else if (t == "trace") {
        QColor traceColor = neonGreen();
        
        // Background rectangle with glow
        QPainterPath bgPath;
        bgPath.addRoundedRect(QRectF(16, 16, 32, 32), 6, 6);
        addGlowEffect(p, bgPath, traceColor, 5);
        
        QLinearGradient rectGrad(16, 16, 48, 48);
        rectGrad.setColorAt(0, QColor(57, 255, 20, 160));   // Neon Green
        rectGrad.setColorAt(1, QColor(0, 206, 209, 140));   // Dark Turquoise
        p.setBrush(rectGrad);
        p.setPen(QPen(traceColor, 3.0));
        p.drawRoundedRect(QRectF(16, 16, 32, 32), 6, 6);
        
        // Wave pattern with colorful gradient
        p.setBrush(Qt::NoBrush);
        QPainterPath wave;
        wave.moveTo(20, 38);
        wave.cubicTo(26, 24, 34, 48, 44, 26);
        
        QLinearGradient waveGrad(20, 38, 44, 26);
        waveGrad.setColorAt(0, QColor(255, 255, 0, 255));   // Yellow
        waveGrad.setColorAt(1, QColor(255, 140, 0, 255));   // Orange
        QPen wavePen;
        wavePen.setBrush(waveGrad);
        wavePen.setWidthF(3.0);
        wavePen.setCapStyle(Qt::RoundCap);
        p.setPen(wavePen);
        p.drawPath(wave);
    } else if (t == "nodes" || t == "editnodes") {
        QColor nodesColor = electricBlue();
        
        // Path with glow
        QPainterPath pl;
        pl.moveTo(16, 42);
        pl.lineTo(28, 26);
        pl.lineTo(40, 36);
        pl.lineTo(48, 20);
        addGlowEffect(p, pl, nodesColor, 4);
        
        QLinearGradient pathGrad(16, 42, 48, 20);
        pathGrad.setColorAt(0, QColor(125, 249, 255, 255));
        pathGrad.setColorAt(1, QColor(30, 144, 255, 255));
        QPen pathPen;
        pathPen.setBrush(pathGrad);
        pathPen.setWidthF(3.0);
        pathPen.setCapStyle(Qt::RoundCap);
        p.setPen(pathPen);
        p.drawPath(pl);
        
        // Vibrant nodes with different colors
        QRadialGradient node1Grad(16, 42, 6);
        node1Grad.setColorAt(0, QColor(255, 105, 180, 255)); // Hot Pink
        node1Grad.setColorAt(1, QColor(255, 20, 147, 200));
        p.setBrush(node1Grad);
        p.setPen(QPen(QColor(255, 255, 255, 200), 2.0));
        p.drawEllipse(QPointF(16, 42), 5, 5);
        
        QRadialGradient node2Grad(28, 26, 6);
        node2Grad.setColorAt(0, QColor(57, 255, 20, 255));  // Neon Green
        node2Grad.setColorAt(1, QColor(124, 252, 0, 200));
        p.setBrush(node2Grad);
        p.drawEllipse(QPointF(28, 26), 5, 5);
        
        QRadialGradient node3Grad(40, 36, 6);
        node3Grad.setColorAt(0, QColor(255, 140, 0, 255));  // Orange
        node3Grad.setColorAt(1, QColor(255, 69, 0, 200));
        p.setBrush(node3Grad);
        p.drawEllipse(QPointF(40, 36), 5, 5);
        
        QRadialGradient node4Grad(48, 20, 6);
        node4Grad.setColorAt(0, QColor(0, 255, 255, 255));  // Cyan
        node4Grad.setColorAt(1, QColor(0, 191, 255, 200));
        p.setBrush(node4Grad);
        p.drawEllipse(QPointF(48, 20), 5, 5);
    } else if (t == "crop") {
        QColor cropColor = neonPurple();
        
        // Crop corners with glow
        QPainterPath corners;
        corners.moveTo(18, 26);
        corners.lineTo(18, 18);
        corners.lineTo(26, 18);
        corners.moveTo(46, 38);
        corners.lineTo(46, 46);
        corners.lineTo(38, 46);
        addGlowEffect(p, corners, cropColor, 4);
        
        QPen cornerPen(cropColor, 3.5);
        cornerPen.setCapStyle(Qt::RoundCap);
        p.setPen(cornerPen);
        p.drawPath(corners);
        
        // Center area with gradient
        QPainterPath centerPath;
        centerPath.addRoundedRect(QRectF(22, 22, 24, 24), 4, 4);
        addGlowEffect(p, centerPath, neonCyan(), 3);
        
        QLinearGradient cropGrad(22, 22, 46, 46);
        cropGrad.setColorAt(0, QColor(0, 255, 255, 140));   // Cyan
        cropGrad.setColorAt(1, QColor(160, 32, 240, 100));  // Purple
        p.setBrush(cropGrad);
        p.setPen(QPen(neonCyan(), 2.5));
        p.drawRoundedRect(QRectF(22, 22, 24, 24), 4, 4);
    } else if (t == "measure" || t == "ruler") {
        QColor measureColor = neonOrange();
        
        // Main line with glow
        QPainterPath mainLine;
        mainLine.moveTo(16, 46);
        mainLine.lineTo(48, 18);
        addGlowEffect(p, mainLine, measureColor, 5);
        
        QLinearGradient lineGrad(16, 46, 48, 18);
        lineGrad.setColorAt(0, QColor(255, 140, 0, 255));   // Orange
        lineGrad.setColorAt(0.5, QColor(255, 69, 0, 255));  // Orange Red
        lineGrad.setColorAt(1, QColor(255, 215, 0, 255));   // Gold
        QPen linePen;
        linePen.setBrush(lineGrad);
        linePen.setWidthF(4.0);
        linePen.setCapStyle(Qt::RoundCap);
        p.setPen(linePen);
        p.drawLine(QPointF(16, 46), QPointF(48, 18));
        
        // Tick marks with gradient
        QLinearGradient tickGrad(12, 42, 52, 22);
        tickGrad.setColorAt(0, QColor(255, 255, 100, 255));
        tickGrad.setColorAt(1, QColor(255, 255, 255, 255));
        QPen tickPen;
        tickPen.setBrush(tickGrad);
        tickPen.setWidthF(3.0);
        tickPen.setCapStyle(Qt::RoundCap);
        p.setPen(tickPen);
        p.drawLine(QPointF(12, 42), QPointF(20, 50));
        p.drawLine(QPointF(44, 14), QPointF(52, 22));
        p.drawLine(QPointF(28, 28), QPointF(24, 24));
        p.drawLine(QPointF(36, 36), QPointF(40, 40));
    } else if (t == "import" || t == "import-image") {
        // Import image icon with folder and image glow
        QColor importColor = neonCyan();
        
        // Folder outline
        QPainterPath folder;
        folder.moveTo(14, 26);
        folder.lineTo(14, 48);
        folder.lineTo(50, 48);
        folder.lineTo(50, 22);
        folder.lineTo(32, 22);
        folder.lineTo(28, 18);
        folder.lineTo(14, 18);
        folder.lineTo(14, 26);
        addGlowEffect(p, folder, importColor, 4);
        
        p.setPen(QPen(importColor, 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(folder);
        
        // Image/photo icon inside with gradient
        QPainterPath imageRect;
        imageRect.addRoundedRect(QRectF(22, 30, 20, 14), 2, 2);
        
        QLinearGradient imgGrad(22, 30, 42, 44);
        imgGrad.setColorAt(0, QColor(255, 100, 180, 200)); // Hot Pink
        imgGrad.setColorAt(1, QColor(138, 43, 226, 180));  // Blue Violet
        p.setBrush(imgGrad);
        p.setPen(QPen(QColor(255, 255, 255, 180), 1.5));
        p.drawPath(imageRect);
        
        // Arrow pointing into folder (import arrow)
        QPainterPath arrow;
        arrow.moveTo(32, 16);
        arrow.lineTo(32, 28);
        arrow.lineTo(28, 24);
        arrow.moveTo(32, 28);
        arrow.lineTo(36, 24);
        p.setPen(QPen(QColor(100, 255, 100, 240), 2.5));
        p.drawPath(arrow);
    } else if (t == "select") {
        // Futuristic selection cursor with glow
        QColor selectColor = electricBlue();
        
        QPainterPath arrow;
        arrow.moveTo(20, 14);
        arrow.lineTo(20, 48);
        arrow.lineTo(30, 40);
        arrow.lineTo(38, 56);
        arrow.closeSubpath();
        
        addGlowEffect(p, arrow, selectColor, 5);
        
        QLinearGradient arrowGrad(20, 14, 38, 56);
        arrowGrad.setColorAt(0, QColor(125, 249, 255, 240)); // Electric Blue
        arrowGrad.setColorAt(0.5, QColor(30, 144, 255, 220)); // Dodger Blue
        arrowGrad.setColorAt(1, QColor(0, 191, 255, 200));   // Deep Sky Blue
        p.setBrush(arrowGrad);
        p.setPen(QPen(QColor(255, 255, 255, 220), 2.0));
        p.drawPath(arrow);
    } else if (t == "faceselect") {
        QColor c = neonCyan();
        QPainterPath face;
        face.moveTo(14, 44);
        face.lineTo(24, 20);
        face.lineTo(50, 20);
        face.lineTo(40, 44);
        face.closeSubpath();
        addGlowEffect(p, face, c, 4);
        p.setPen(QPen(c, 2.4));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 55));
        p.drawPath(face);
    } else if (t == "move") {
        QColor c = neonGreen();
        QPainterPath cross;
        cross.moveTo(32, 10); cross.lineTo(32, 54);
        cross.moveTo(10, 32); cross.lineTo(54, 32);
        addGlowEffect(p, cross, c, 4);
        p.setPen(QPen(c, 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(cross);
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF() << QPointF(32, 8) << QPointF(28, 14) << QPointF(36, 14));
        p.drawPolygon(QPolygonF() << QPointF(32, 56) << QPointF(28, 50) << QPointF(36, 50));
        p.drawPolygon(QPolygonF() << QPointF(8, 32) << QPointF(14, 28) << QPointF(14, 36));
        p.drawPolygon(QPolygonF() << QPointF(56, 32) << QPointF(50, 28) << QPointF(50, 36));
    } else if (t == "rotate") {
        QColor c = neonPurple();
        QPainterPath ring;
        ring.arcMoveTo(QRectF(12, 12, 40, 40), 35);
        ring.arcTo(QRectF(12, 12, 40, 40), 35, 290);
        addGlowEffect(p, ring, c, 4);
        p.setPen(QPen(c, 3.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(ring);
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF() << QPointF(45, 12) << QPointF(52, 12) << QPointF(48, 18));
    } else if (t == "scale") {
        QColor c = neonOrange();
        QPainterPath b;
        b.addRect(QRectF(16, 16, 24, 24));
        addGlowEffect(p, b, c, 4);
        p.setPen(QPen(c, 2.6));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(16, 16, 24, 24));
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(13, 13, 6, 6));
        p.drawRect(QRectF(37, 13, 6, 6));
        p.drawRect(QRectF(13, 37, 6, 6));
        p.drawRect(QRectF(37, 37, 6, 6));
    } else if (t == "extrude") {
        QColor c = neonPink();
        QPainterPath base;
        base.moveTo(14, 46); base.lineTo(26, 38); base.lineTo(50, 38); base.lineTo(38, 46); base.closeSubpath();
        addGlowEffect(p, base, c, 4);
        p.setPen(QPen(c, 2.2));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 40));
        p.drawPath(base);
        p.drawLine(QPointF(14, 46), QPointF(14, 24));
        p.drawLine(QPointF(38, 46), QPointF(38, 24));
        p.drawLine(QPointF(26, 38), QPointF(26, 16));
        p.drawLine(QPointF(50, 38), QPointF(50, 16));
        QPolygonF top; top << QPointF(14, 24) << QPointF(26, 16) << QPointF(50, 16) << QPointF(38, 24);
        p.drawPolygon(top);
        p.setPen(QPen(QColor(235, 245, 255), 2.4));
        p.drawLine(QPointF(32, 14), QPointF(32, 4));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(235, 245, 255));
        p.drawPolygon(QPolygonF() << QPointF(32, 2) << QPointF(28, 8) << QPointF(36, 8));
    } else if (t == "inset") {
        QColor c = QColor(255, 215, 90);
        QPainterPath outer; outer.addRect(QRectF(10, 14, 44, 36));
        QPainterPath inner; inner.addRect(QRectF(20, 22, 24, 20));
        addGlowEffect(p, outer, c, 4);
        p.setPen(QPen(c, 2.0));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 30));
        p.drawPath(outer);
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 75));
        p.drawPath(inner);
    } else if (t == "loopcut") {
        QColor c = electricBlue();
        p.setPen(QPen(c, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(14, 18, 30, 30));
        p.drawLine(QPointF(14, 18), QPointF(26, 10));
        p.drawLine(QPointF(44, 18), QPointF(54, 10));
        p.drawLine(QPointF(26, 10), QPointF(54, 10));
        p.drawLine(QPointF(44, 48), QPointF(54, 40));
        p.drawLine(QPointF(54, 10), QPointF(54, 40));
        p.setPen(QPen(QColor(255, 230, 100), 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(14, 33), QPointF(44, 33));
        p.drawLine(QPointF(44, 33), QPointF(54, 25));
    } else if (t == "knife") {
        QColor c = QColor(220, 230, 245);
        QPainterPath blade;
        blade.moveTo(18, 52); blade.lineTo(46, 14); blade.lineTo(52, 20); blade.lineTo(24, 56); blade.closeSubpath();
        addGlowEffect(p, blade, electricBlue(), 3);
        p.setPen(QPen(c, 1.8));
        p.setBrush(QColor(190, 205, 230, 180));
        p.drawPath(blade);
        p.setPen(QPen(QColor(150, 90, 50), 1.6));
        p.setBrush(QColor(160, 100, 60));
        p.drawRoundedRect(QRectF(14, 48, 12, 7), 2, 2);
    } else if (t == "smooth") {
        // Smooth brush: Three wavy lines converging (smoothing effect)
        QColor c = QColor(100, 220, 255);
        QPainterPath wave1;
        wave1.moveTo(12, 20);
        wave1.cubicTo(22, 14, 30, 26, 40, 18);
        wave1.cubicTo(46, 14, 50, 20, 52, 18);
        QPainterPath wave2;
        wave2.moveTo(12, 32);
        wave2.cubicTo(22, 30, 30, 34, 40, 32);
        wave2.cubicTo(46, 30, 50, 34, 52, 32);
        QPainterPath wave3;
        wave3.moveTo(12, 44);
        wave3.cubicTo(22, 50, 30, 38, 40, 46);
        wave3.cubicTo(46, 50, 50, 44, 52, 46);
        addGlowEffect(p, wave2, c, 4);
        p.setPen(QPen(c.darker(130), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(wave1);
        p.setPen(QPen(c, 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(wave2);
        p.setPen(QPen(c.darker(130), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(wave3);
    } else if (t == "inflate") {
        // Inflate brush: Circle with outward arrows
        QColor c = QColor(255, 160, 60);
        QPainterPath sphere;
        sphere.addEllipse(QRectF(16, 16, 32, 32));
        addGlowEffect(p, sphere, c, 4);
        p.setPen(QPen(c, 2.2));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 50));
        p.drawEllipse(QRectF(16, 16, 32, 32));
        // Outward arrows
        p.setPen(QPen(QColor(255, 220, 180), 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(32, 16), QPointF(32, 8));
        p.drawLine(QPointF(32, 48), QPointF(32, 56));
        p.drawLine(QPointF(16, 32), QPointF(8, 32));
        p.drawLine(QPointF(48, 32), QPointF(56, 32));
        // Arrow tips
        p.setBrush(QColor(255, 220, 180));
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF() << QPointF(32, 6) << QPointF(29, 11) << QPointF(35, 11));
        p.drawPolygon(QPolygonF() << QPointF(32, 58) << QPointF(29, 53) << QPointF(35, 53));
    } else if (t == "flatten") {
        // Flatten brush: Horizontal bar pressing down on bumpy surface
        QColor c = QColor(120, 200, 255);
        // Bumpy surface below
        QPainterPath bumps;
        bumps.moveTo(10, 40);
        bumps.cubicTo(18, 30, 24, 44, 32, 34);
        bumps.cubicTo(40, 28, 46, 42, 54, 38);
        addGlowEffect(p, bumps, c, 3);
        p.setPen(QPen(c.darker(120), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bumps);
        // Flat bar on top
        QPainterPath bar;
        bar.addRect(QRectF(8, 18, 48, 6));
        addGlowEffect(p, bar, c, 4);
        p.setPen(QPen(c, 2.0));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 80));
        p.drawRect(QRectF(8, 18, 48, 6));
        // Down arrows
        p.setPen(QPen(QColor(200, 235, 255), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(22, 26), QPointF(22, 32));
        p.drawLine(QPointF(42, 26), QPointF(42, 32));
    } else if (t == "crease") {
        // Crease brush: V-shaped valley/crease
        QColor c = neonPurple();
        QPainterPath crease;
        crease.moveTo(10, 18);
        crease.lineTo(32, 50);
        crease.lineTo(54, 18);
        addGlowEffect(p, crease, c, 4);
        p.setPen(QPen(c, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(crease);
        // Side ridges
        p.setPen(QPen(c.lighter(140), 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(10, 18), QPointF(6, 12));
        p.drawLine(QPointF(54, 18), QPointF(58, 12));
    } else if (t == "pinch") {
        // Pinch brush: Converging arrows toward center
        QColor c = neonPink();
        // Center point
        QPainterPath center;
        center.addEllipse(QRectF(28, 28, 8, 8));
        addGlowEffect(p, center, c, 5);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QRectF(29, 29, 6, 6));
        // Inward arrows from four corners
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(10, 10), QPointF(24, 24));
        p.drawLine(QPointF(54, 10), QPointF(40, 24));
        p.drawLine(QPointF(10, 54), QPointF(24, 40));
        p.drawLine(QPointF(54, 54), QPointF(40, 40));
        // Arrow tips
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF() << QPointF(24, 24) << QPointF(18, 20) << QPointF(20, 26));
        p.drawPolygon(QPolygonF() << QPointF(40, 24) << QPointF(44, 20) << QPointF(44, 26));
    } else if (t == "clay") {
        // Clay brush: Rounded mound being built up
        QColor c = QColor(200, 140, 80);
        // Mound shape
        QPainterPath mound;
        mound.moveTo(8, 48);
        mound.cubicTo(16, 48, 20, 20, 32, 16);
        mound.cubicTo(44, 20, 48, 48, 56, 48);
        mound.lineTo(8, 48);
        addGlowEffect(p, mound, c, 4);
        p.setPen(QPen(c, 2.2));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 70));
        p.drawPath(mound);
        // Plus sign on top
        p.setPen(QPen(QColor(255, 230, 200), 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(32, 8), QPointF(32, 16));
        p.drawLine(QPointF(28, 12), QPointF(36, 12));
    } else if (t == "scrape") {
        // Scrape brush: Blade scraping off top of surface
        QColor c = QColor(180, 200, 220);
        // Surface with bump being scraped
        QPainterPath surface;
        surface.moveTo(8, 40);
        surface.cubicTo(20, 40, 26, 24, 38, 24);
        surface.cubicTo(44, 24, 50, 40, 56, 40);
        surface.lineTo(56, 52);
        surface.lineTo(8, 52);
        surface.closeSubpath();
        addGlowEffect(p, surface, c, 3);
        p.setPen(QPen(c.darker(120), 1.6));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 50));
        p.drawPath(surface);
        // Scraping blade (angled line on top)
        QPainterPath blade;
        blade.moveTo(14, 28);
        blade.lineTo(50, 22);
        blade.lineTo(52, 26);
        blade.lineTo(16, 32);
        blade.closeSubpath();
        p.setPen(QPen(electricBlue(), 1.8));
        p.setBrush(QColor(125, 249, 255, 120));
        p.drawPath(blade);
    } else if (t == "generate") {
        // Generate: sparkle/magic wand icon
        QColor sparkleColor = QColor(160, 32, 240); // Purple
        QColor accentColor = QColor(255, 180, 60);   // Gold sparkle

        // Magic wand diagonal
        QPen wandPen(QColor(200, 200, 255, 220), 2.5);
        wandPen.setCapStyle(Qt::RoundCap);
        p.setPen(wandPen);
        p.drawLine(QPointF(14, 50), QPointF(40, 18));

        // Wand tip glow
        QRadialGradient tipGlow(40, 18, 10);
        tipGlow.setColorAt(0, QColor(160, 32, 240, 180));
        tipGlow.setColorAt(0.6, QColor(160, 32, 240, 60));
        tipGlow.setColorAt(1, Qt::transparent);
        p.setPen(Qt::NoPen);
        p.setBrush(tipGlow);
        p.drawEllipse(QPointF(40, 18), 10, 10);

        // Large sparkle at wand tip (4-pointed star)
        auto drawSparkle = [&](double cx, double cy, double sz, const QColor &col) {
            QPainterPath star;
            star.moveTo(cx, cy - sz);
            star.lineTo(cx + sz * 0.25, cy - sz * 0.25);
            star.lineTo(cx + sz, cy);
            star.lineTo(cx + sz * 0.25, cy + sz * 0.25);
            star.lineTo(cx, cy + sz);
            star.lineTo(cx - sz * 0.25, cy + sz * 0.25);
            star.lineTo(cx - sz, cy);
            star.lineTo(cx - sz * 0.25, cy - sz * 0.25);
            star.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawPath(star);
        };

        drawSparkle(40, 16, 7, QColor(255, 255, 255, 220));
        drawSparkle(26, 12, 4, accentColor);
        drawSparkle(48, 30, 3.5, accentColor);
        drawSparkle(34, 34, 3, QColor(125, 249, 255, 180));
    } else {
        // Default: futuristic cursor arrow
        QColor defaultColor = neonBlue();
        
        QPainterPath arrow;
        arrow.moveTo(20, 14);
        arrow.lineTo(20, 48);
        arrow.lineTo(30, 40);
        arrow.lineTo(38, 56);
        arrow.closeSubpath();
        
        addGlowEffect(p, arrow, defaultColor, 5);
        
        QLinearGradient arrowGrad(20, 14, 38, 56);
        arrowGrad.setColorAt(0, QColor(30, 144, 255, 240));
        arrowGrad.setColorAt(0.5, QColor(0, 191, 255, 220));
        arrowGrad.setColorAt(1, QColor(125, 249, 255, 200));
        p.setBrush(arrowGrad);
        p.setPen(QPen(QColor(255, 255, 255, 200), 2.0));
        p.drawPath(arrow);
    }

    return QIcon(pix);
}
