// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_3d_widget.h"

#include <QPainter>
#include <QFontMetrics>
#include <QCursor>
#include <QtMath>


namespace laserapp {

// ============================================================================
// Gradient Background — vertical gradient from dark bottom to lighter top
// ============================================================================

void Canvas3dWidget::drawGradientBackground() {
    if (!lineShader_) return;

    // Top: cool steel blue-gray.  Bottom: near-black blue
    const float tR = 0.17f, tG = 0.18f, tB = 0.22f;
    const float bR = 0.055f, bG = 0.06f, bB = 0.075f;

    if (!gradientVbo_.isCreated()) {
        float bg[] = {
            -1, -1, 0,  bR, bG, bB, 1.0f,
             1, -1, 0,  bR, bG, bB, 1.0f,
             1,  1, 0,  tR, tG, tB, 1.0f,
            -1, -1, 0,  bR, bG, bB, 1.0f,
             1,  1, 0,  tR, tG, tB, 1.0f,
            -1,  1, 0,  tR, tG, tB, 1.0f,
        };
        gradientVbo_.create();
        gradientVbo_.bind();
        gradientVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
        gradientVbo_.allocate(bg, sizeof(bg));
        gradientVbo_.release();
    }

    QMatrix4x4 identity;
    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", identity);
    lineShader_->setUniformValue("uPointSize", 1.0f);

    gradientVbo_.bind();

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glDrawArrays(GL_TRIANGLES, 0, 6);

    gradientVbo_.release();
    lineShader_->release();
}

// ============================================================================
// Wireframe Overlay — subtle dark edge lines on all meshes
// ============================================================================

void Canvas3dWidget::drawWireframeOverlay(const QMatrix4x4 &vp) {
    if (!lineShader_ || !scene_) return;

    glDepthFunc(GL_LEQUAL);
    lineShader_->bind();

    for (int i = 0; i < scene_->objectCount(); ++i) {
        if (i >= objectGpu_.size() || !objectGpu_[i].valid) continue;
        if (objectGpu_[i].wireVertexCount <= 0) continue;
        const auto &obj = scene_->object(i);
        if (!obj.visible) continue;

        QMatrix4x4 model;
        model.translate(obj.position);
        model.rotate(obj.rotation.x(), 1, 0, 0);
        model.rotate(obj.rotation.y(), 0, 1, 0);
        model.rotate(obj.rotation.z(), 0, 0, 1);
        model.scale(obj.scaleFactors);

        lineShader_->setUniformValue("uMVP", vp * model);

        auto &gpu = objectGpu_[i];
        gpu.wireVbo.bind();
        lineShader_->enableAttributeArray("aPos");
        lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
        lineShader_->enableAttributeArray("aColor");
        lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

        glLineWidth(1.0f);
        glDrawArrays(GL_LINES, 0, gpu.wireVertexCount);
        gpu.wireVbo.release();
    }

    lineShader_->release();
    glDepthFunc(GL_LESS);
}

// ============================================================================
// Orientation Gizmo — small colored XYZ axes in top-right corner
// ============================================================================

void Canvas3dWidget::drawOrientationGizmo() {
    if (!lineShader_) return;

    int gSize = qMin(80, qMin(width(), height()) / 4);
    if (gSize < 30) return;

    // Save current viewport
    GLint savedVP[4];
    glGetIntegerv(GL_VIEWPORT, savedVP);

    // Position gizmo at top-right while respecting reserved HUD margins
    // and the top-center viewport compartment.
    const int margin = 14;
    const int gSizePx = static_cast<int>(gSize * devicePixelRatioF());
    int gizmoRightReserve = hudReservedRight_;
    if (sceneOverlayButton_ && sceneOverlayButton_->isVisible()) {
        gizmoRightReserve = qMax(gizmoRightReserve, sceneOverlayButton_->width() + margin + 8);
    }
    if (sketchOverlayButton_ && sketchOverlayButton_->isVisible()) {
        gizmoRightReserve = qMax(gizmoRightReserve, sketchOverlayButton_->width() + margin + 8);
    }
    const int reservedRightPx = static_cast<int>(gizmoRightReserve * devicePixelRatioF());
    int topClearance = qMax(36, hudReservedTop_);
    if (viewportCompartment_ && viewportCompartment_->isVisible()) {
        topClearance = qMax(topClearance, viewportCompartment_->geometry().bottom() + 16);
    }

    // Axis labels are drawn outside the gizmo body in the HUD pass.
    // Keep additional headroom so both labels and gizmo remain unobstructed.
    const int labelHeadroom = 18;
    const int reservedTopPx = static_cast<int>(topClearance * devicePixelRatioF());
    const int labelHeadroomPx = static_cast<int>(labelHeadroom * devicePixelRatioF());
    const int availableRight = savedVP[2] - reservedRightPx;

    int gxPx = availableRight - gSizePx - margin;
    int gyPx = savedVP[3] - gSizePx - margin - reservedTopPx - labelHeadroomPx;
    gxPx = qMax(margin, gxPx);
    gyPx = qMax(margin, gyPx);

    if (availableRight - margin < gSizePx || savedVP[3] - reservedTopPx - labelHeadroomPx - margin < gSizePx) {
        return;
    }

    glViewport(gxPx, gyPx, gSizePx, gSizePx);
    glClear(GL_DEPTH_BUFFER_BIT);

    // Rotation-only view (no pan/zoom, just rotation)
    float yawRad = qDegreesToRadians(cameraYaw_);
    float pitchRad = qDegreesToRadians(cameraPitch_);
    QVector3D eye(
        qCos(pitchRad) * qCos(yawRad),
        qCos(pitchRad) * qSin(yawRad),
        qSin(pitchRad)
    );
    QMatrix4x4 gView;
    gView.lookAt(eye * 3.5f, QVector3D(0, 0, 0), QVector3D(0, 0, 1));

    QMatrix4x4 gProj;
    gProj.ortho(-1.8f, 1.8f, -1.8f, 1.8f, 0.1f, 10.0f);
    QMatrix4x4 gVP = gProj * gView;

    // Draw thick colored axis lines
    float L = 1.0f;
    float axes[] = {
        // X axis (red)
        0, 0, 0,  0.92f, 0.22f, 0.22f, 1.0f,   L, 0, 0,  0.92f, 0.22f, 0.22f, 1.0f,
        // Y axis (green)
        0, 0, 0,  0.22f, 0.85f, 0.22f, 1.0f,   0, L, 0,  0.22f, 0.85f, 0.22f, 1.0f,
        // Z axis (blue)
        0, 0, 0,  0.30f, 0.45f, 0.95f, 1.0f,   0, 0, L,  0.30f, 0.45f, 0.95f, 1.0f,
    };

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", gVP);

    QOpenGLBuffer tmpBuf(QOpenGLBuffer::VertexBuffer);
    tmpBuf.create();
    tmpBuf.bind();
    tmpBuf.allocate(axes, sizeof(axes));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(3.0f);
    glDrawArrays(GL_LINES, 0, 6);

    // Draw small axis tip dots (thicker short segments for bulge effect)
    float tS = 0.06f; // tip size
    float tips[] = {
        L - tS, 0, 0,  0.92f, 0.22f, 0.22f, 1.0f,   L + tS, 0, 0,  0.92f, 0.22f, 0.22f, 1.0f,
        0, L - tS, 0,  0.22f, 0.85f, 0.22f, 1.0f,   0, L + tS, 0,  0.22f, 0.85f, 0.22f, 1.0f,
        0, 0, L - tS,  0.30f, 0.45f, 0.95f, 1.0f,   0, 0, L + tS,  0.30f, 0.45f, 0.95f, 1.0f,
    };

    tmpBuf.bind();
    tmpBuf.allocate(tips, sizeof(tips));
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(8.0f);
    glDrawArrays(GL_LINES, 0, 6);

    // Origin sphere (small bright dot)
    float oS = 0.08f;
    float origin[] = {
        -oS, 0, 0,  0.75f, 0.80f, 0.88f, 1.0f,   oS, 0, 0,  0.75f, 0.80f, 0.88f, 1.0f,
    };
    tmpBuf.allocate(origin, sizeof(origin));
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));
    glLineWidth(10.0f);
    glDrawArrays(GL_LINES, 0, 2);

    tmpBuf.release();
    tmpBuf.destroy();
    lineShader_->release();

    // Restore viewport
    glViewport(savedVP[0], savedVP[1], savedVP[2], savedVP[3]);
    glLineWidth(1.0f);
}

// ============================================================================
// Viewport HUD — mode header, shading pills, stats, context hints, gizmo labels
// ============================================================================

void Canvas3dWidget::drawViewportHud() {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const int W = width();
    const int H = height();
    sketchDimEntityId_ = -1;
    sketchLengthBadgeRect_ = QRectF();
    sketchAngleBadgeRect_ = QRectF();
    axisLabelXRect_ = QRectF();
    axisLabelYRect_ = QRectF();
    axisLabelZRect_ = QRectF();

    // ── Header bar background (top, behind tools) ──
    {
        QLinearGradient headerGrad(0, 0, 0, 36);
        headerGrad.setColorAt(0, QColor(10, 12, 18, 180));
        headerGrad.setColorAt(1, QColor(10, 12, 18, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(headerGrad);
        p.drawRect(0, 0, W, 36);
    }

    // ── Mode pill (top-left, after tool compartment) ──
    {
        QString modeText;
        QColor modeColor;
        QColor modeBg;
        if (sculptMode_) {
            modeText = QStringLiteral("SCULPT MODE");
            modeColor = QColor(180, 130, 255);
            modeBg = QColor(180, 130, 255, 30);
        } else if (faceMode_) {
            modeText = QStringLiteral("EDIT MODE");
            modeColor = QColor(255, 150, 58);
            modeBg = QColor(255, 150, 58, 34);
        } else {
            modeText = QStringLiteral("OBJECT MODE");
            modeColor = QColor(112, 186, 255);
            modeBg = QColor(112, 186, 255, 30);
        }

        QFont modeFont(QStringLiteral("Segoe UI"), 9, QFont::DemiBold);
        p.setFont(modeFont);
        QFontMetrics fm(modeFont);

        int pillX = 72;
        if (toolCompartment_ && toolCompartment_->isVisible()) {
            pillX = qMax(pillX, toolCompartment_->geometry().right() + 8);
        }
        // Push mode pill below the tab overlay (hudReservedTop_ tracks its bottom edge)
        int pillY = qMax(7, hudReservedTop_ + 6);
        if (viewportCompartment_ && viewportCompartment_->isVisible()) {
            pillY = qMax(pillY, viewportCompartment_->geometry().bottom() + 6);
        }
        int pillW = fm.horizontalAdvance(modeText) + 20;
        int pillH = fm.height() + 8;

        // Pill background
        p.setPen(Qt::NoPen);
        p.setBrush(modeBg);
        p.drawRoundedRect(pillX, pillY, pillW, pillH, pillH / 2, pillH / 2);

        // Pill border
        p.setPen(QPen(QColor(modeColor.red(), modeColor.green(), modeColor.blue(), 145), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(pillX, pillY, pillW, pillH, pillH / 2, pillH / 2);

        // Colored dot indicator
        p.setPen(Qt::NoPen);
        p.setBrush(modeColor);
        p.drawEllipse(QPointF(pillX + 10, pillY + pillH / 2.0), 3, 3);

        // Store pill rect for click hit-testing
        modePillRect_ = QRect(pillX, pillY, pillW, pillH);

        // Pill text
        p.setPen(modeColor);
        p.drawText(pillX + 18, pillY + fm.ascent() + 4, modeText);

        // Active brush name sub-label (sculpt mode only)
        if (sculptMode_) {
            auto brushName = [](Tool3d tool) -> QString {
                switch (tool) {
                case Tool3d::SculptGrab:    return QStringLiteral("Grab");
                case Tool3d::SculptSmooth:  return QStringLiteral("Smooth");
                case Tool3d::SculptInflate: return QStringLiteral("Inflate");
                case Tool3d::SculptFlatten: return QStringLiteral("Flatten");
                case Tool3d::SculptCrease:  return QStringLiteral("Crease");
                case Tool3d::SculptPinch:   return QStringLiteral("Pinch");
                case Tool3d::SculptClay:    return QStringLiteral("Clay");
                case Tool3d::SculptScrape:  return QStringLiteral("Scrape");
                default:                     return QStringLiteral("Brush");
                }
            };
            QFont brushFont(QStringLiteral("Segoe UI"), 7);
            p.setFont(brushFont);
            QFontMetrics bfm(brushFont);
            const QString bname = brushName(activeTool_);
            p.setPen(QColor(modeColor.red(), modeColor.green(), modeColor.blue(), 170));
            p.drawText(pillX + pillW + 8, pillY + bfm.ascent() + 4, bname);
        }

        // ── Snap indicator badge (next to mode pill) ──
        int badgeEndX = pillX + pillW;
        if (snap3dModes_ != 0) {
            QStringList activeSnaps;
            if (snap3dModes_ & int(Snap3dMode::Vertex)) activeSnaps << QStringLiteral("Vtx");
            if (snap3dModes_ & int(Snap3dMode::Edge))   activeSnaps << QStringLiteral("Edge");
            if (snap3dModes_ & int(Snap3dMode::Grid))   activeSnaps << QStringLiteral("Grid");
            const QString snapText = QStringLiteral("\u2A2F SNAP: ") + activeSnaps.join(QStringLiteral("+"));
            QFont snapFont(QStringLiteral("Segoe UI"), 7, QFont::DemiBold);
            p.setFont(snapFont);
            QFontMetrics snapFm(snapFont);
            const int snapX = badgeEndX + 8;
            const int snapY = pillY + (pillH - snapFm.height() - 6) / 2;
            const int snapW = snapFm.horizontalAdvance(snapText) + 14;
            const int snapH = snapFm.height() + 6;

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(60, 200, 120, 35));
            p.drawRoundedRect(snapX, snapY, snapW, snapH, snapH / 2, snapH / 2);
            p.setPen(QPen(QColor(60, 200, 120, 160), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(snapX, snapY, snapW, snapH, snapH / 2, snapH / 2);
            p.setPen(QColor(100, 230, 150));
            p.drawText(snapX + 7, snapY + snapFm.ascent() + 3, snapText);
            badgeEndX = snapX + snapW;
        }



        if (sketchCanvasTool_ != SketchCanvasTool::None) {
            const QString sketchToolText = (sketchCanvasTool_ == SketchCanvasTool::Point)
                ? QStringLiteral("• Sketch Tool: Point")
                : QStringLiteral("／ Sketch Tool: Line");
            const bool pointTool = (sketchCanvasTool_ == SketchCanvasTool::Point);
            const QColor strokeColor = pointTool ? QColor(255, 186, 96, 190) : QColor(100, 190, 255, 170);
            const QColor fillColor = pointTool ? QColor(74, 50, 25, 182) : QColor(22, 42, 66, 180);
            const QColor textColor = pointTool ? QColor(255, 224, 184) : QColor(174, 220, 255);
            QFont sketchFont(QStringLiteral("Segoe UI"), 7, QFont::DemiBold);
            p.setFont(sketchFont);
            QFontMetrics sketchFm(sketchFont);

            const int x = pillX;
            const int y = pillY + pillH + 5;
            const int w = sketchFm.horizontalAdvance(sketchToolText) + 12;
            const int h = sketchFm.height() + 5;

            p.setPen(QPen(strokeColor, 1));
            p.setBrush(fillColor);
            p.drawRoundedRect(x, y, w, h, 3, 3);
            p.setPen(textColor);
            p.drawText(x + 6, y + sketchFm.ascent() + 2, sketchToolText);
        }
    }

    // ── Mode-change toast (fading center notification) ──
    if (modeToastOpacity_ > 0.01f) {
        QFont toastFont(QStringLiteral("Segoe UI"), 16, QFont::Bold);
        p.setFont(toastFont);
        QFontMetrics tfm(toastFont);

        const int tw = tfm.horizontalAdvance(modeToastText_) + 40;
        const int th = tfm.height() + 20;
        const int tx = (W - tw) / 2;
        const int ty = H / 3 - th / 2;
        const int alpha = int(modeToastOpacity_ * 200);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(10, 14, 22, int(modeToastOpacity_ * 180)));
        p.drawRoundedRect(tx, ty, tw, th, th / 2, th / 2);
        p.setPen(QPen(QColor(modeToastColor_.red(), modeToastColor_.green(), modeToastColor_.blue(),
                             int(modeToastOpacity_ * 120)), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(tx, ty, tw, th, th / 2, th / 2);

        p.setPen(QColor(modeToastColor_.red(), modeToastColor_.green(), modeToastColor_.blue(), alpha));
        p.drawText(QRect(tx, ty, tw, th), Qt::AlignCenter, modeToastText_);
    }

    // ── Stats bar (bottom-left) ──
    if (scene_) {
        int objCount = scene_->objectCount();
        int triCount = 0;
        int selCount = scene_->selectedIndices().size();
        for (int i = 0; i < objCount; ++i)
            triCount += scene_->object(i).originalMesh.triangleCount();

        const auto &sketchPlanes = scene_->sketches().planes();
        QString activeSketchLabel = QStringLiteral("None");
        int activeSketchEntityCount = 0;
        const int activeSketchPlaneId = scene_->activeSketchPlaneId();
        for (const auto &plane : sketchPlanes) {
            if (plane.id != activeSketchPlaneId) continue;
            activeSketchLabel = plane.name.isEmpty() ? QStringLiteral("Plane %1").arg(plane.id) : plane.name;
            activeSketchEntityCount = plane.entities.size();
            break;
        }

        // Face mode stats
        QString stats;
        if (faceMode_) {
            int faceCount = editMesh_.faceCount();
            int selFaces = editMesh_.selectedFaces().size();
            stats = QStringLiteral("  Faces: %1  |  Selected: %2  |  Tris: %3  |  Sketch: %4  |  Entities: %5  |  Snap: %6  ")
                        .arg(faceCount).arg(selFaces).arg(triCount).arg(activeSketchLabel).arg(activeSketchEntityCount)
                        .arg(sketchAxisSnapEnabled_ ? QStringLiteral("On") : QStringLiteral("Off"));
        } else if (selCount > 0) {
            stats = QStringLiteral("  Objects: %1  |  Triangles: %2  |  Selected: %3  |  Sketch: %4  |  Entities: %5  |  Snap: %6  ")
                        .arg(objCount).arg(triCount).arg(selCount).arg(activeSketchLabel).arg(activeSketchEntityCount)
                        .arg(sketchAxisSnapEnabled_ ? QStringLiteral("On") : QStringLiteral("Off"));
        } else {
            stats = QStringLiteral("  Objects: %1  |  Triangles: %2  |  Sketch: %3  |  Entities: %4  |  Snap: %5  ")
                        .arg(objCount).arg(triCount).arg(activeSketchLabel).arg(activeSketchEntityCount)
                        .arg(sketchAxisSnapEnabled_ ? QStringLiteral("On") : QStringLiteral("Off"));
        }

        QFont statFont(QStringLiteral("Segoe UI"), 8);
        statFont.setWeight(QFont::Medium);
        p.setFont(statFont);
        QFontMetrics sfm(statFont);
        int sW = sfm.horizontalAdvance(stats) + 10;
        int sH = sfm.height() + 7;
        int sX = 8, sY = H - sH - 24; // leave room for shortcut hints below

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 102));
        p.drawRoundedRect(sX, sY, sW, sH, 5, 5);

        p.setPen(QColor(156, 170, 198));
        const int statsTextY = sY + ((sH - sfm.height()) / 2) + sfm.ascent();
        p.drawText(sX + 5, statsTextY, stats);

        if (stressOverlayEnabled_) {
            float stressMin = 1.0f;
            float stressMax = 0.0f;
            bool hasVisible = false;
            for (int i = 0; i < scene_->objectCount(); ++i) {
                const auto &obj = scene_->object(i);
                if (!obj.visible) continue;
                hasVisible = true;
                const float s = computeObjectStressNormalized(i);
                stressMin = qMin(stressMin, s);
                stressMax = qMax(stressMax, s);
            }
            if (!hasVisible) {
                stressMin = 0.0f;
                stressMax = 0.0f;
            }

            QString presetLabel = QStringLiteral("Aluminum");
            switch (stressMaterialPreset_) {
            case StressMaterialPreset::Acrylic: presetLabel = QStringLiteral("Acrylic"); break;
            case StressMaterialPreset::Aluminum: presetLabel = QStringLiteral("Aluminum"); break;
            case StressMaterialPreset::Steel: presetLabel = QStringLiteral("Steel"); break;
            }

            const int legendX = sX;
            const int legendY = qMax(40, sY - 19);
            const int legendW = 160;
            const int legendH = 9;

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 116));
            p.drawRoundedRect(legendX - 2, legendY - 13, legendW + 4, legendH + 18, 4, 4);

            QLinearGradient lg(legendX, legendY, legendX + legendW, legendY);
            lg.setColorAt(0.0, QColor(20, 90, 250));
            lg.setColorAt(0.33, QColor(20, 205, 230));
            lg.setColorAt(0.66, QColor(236, 220, 64));
            lg.setColorAt(1.0, QColor(222, 58, 40));
            p.setBrush(lg);
            p.drawRoundedRect(legendX, legendY, legendW, legendH, 3, 3);

            QFont legendFont(QStringLiteral("Segoe UI"), 8);
            p.setFont(legendFont);
            p.setPen(QColor(176, 188, 210));
            p.drawText(legendX, legendY - 4,
                QStringLiteral("Stress  %1→%2  %3")
                    .arg(stressMin, 0, 'f', 2)
                    .arg(stressMax, 0, 'f', 2)
                    .arg(presetLabel));
        }
    }

    // ── Interactive operation readout (extrude/inset/bevel distance) ──
    if (extruding_ || insetting_ || beveling_) {
        const float value = extruding_ ? extrudeAccum_ : (insetting_ ? insetAccum_ : bevelAccum_);
        const QString opName = extruding_
            ? QStringLiteral("Extrude")
            : (insetting_ ? QStringLiteral("Inset") : QStringLiteral("Bevel"));

        // Show typed numeric input if active, otherwise show drag value
        QString label;
        if (!numericInputBuffer_.isEmpty()) {
            label = QStringLiteral("%1: %2_ mm  (Enter to confirm)").arg(opName, numericInputBuffer_);
        } else {
            label = QStringLiteral("%1: %2 mm").arg(opName).arg(value, 0, 'f', 2);
        }

        QFont readoutFont(QStringLiteral("Segoe UI"), 11, QFont::Bold);
        p.setFont(readoutFont);
        QFontMetrics rfm(readoutFont);

        const int rW = rfm.horizontalAdvance(label) + 28;
        const int rH = rfm.height() + 12;
        const int rX = (W - rW) / 2;
        const int rY = 50;

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(10, 14, 22, 210));
        p.drawRoundedRect(rX, rY, rW, rH, rH / 2, rH / 2);
        p.setPen(QPen(QColor(64, 180, 255, 180), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rX, rY, rW, rH, rH / 2, rH / 2);

        p.setPen(QColor(200, 230, 255));
        p.drawText(QRect(rX, rY, rW, rH), Qt::AlignCenter, label);
    }

    // ── Gizmo drag delta readout (move/rotate/scale) ──
    if (dragging_ && dragObjectIndex_ >= 0 && scene_ && dragObjectIndex_ < scene_->objectCount()) {
        const auto &obj = scene_->object(dragObjectIndex_);
        QString deltaLabel;
        if (activeTool_ == Tool3d::Move) {
            QVector3D delta = obj.position - dragStartPosition_;
            deltaLabel = QStringLiteral("\u0394 X:%1  Y:%2  Z:%3 mm")
                .arg(delta.x(), 0, 'f', 1).arg(delta.y(), 0, 'f', 1).arg(delta.z(), 0, 'f', 1);
        } else if (activeTool_ == Tool3d::Rotate) {
            QVector3D delta = obj.rotation - dragStartRotation_;
            deltaLabel = QStringLiteral("\u0394 X:%1\u00B0  Y:%2\u00B0  Z:%3\u00B0")
                .arg(delta.x(), 0, 'f', 1).arg(delta.y(), 0, 'f', 1).arg(delta.z(), 0, 'f', 1);
        } else if (activeTool_ == Tool3d::Scale) {
            QVector3D ratio(obj.scaleFactors.x() / qMax(0.001f, dragStartScale_.x()),
                            obj.scaleFactors.y() / qMax(0.001f, dragStartScale_.y()),
                            obj.scaleFactors.z() / qMax(0.001f, dragStartScale_.z()));
            deltaLabel = QStringLiteral("Scale X:%1  Y:%2  Z:%3")
                .arg(ratio.x(), 0, 'f', 2).arg(ratio.y(), 0, 'f', 2).arg(ratio.z(), 0, 'f', 2);
        }

        if (!deltaLabel.isEmpty()) {
            QFont readoutFont(QStringLiteral("Segoe UI"), 10, QFont::Bold);
            p.setFont(readoutFont);
            QFontMetrics dfm(readoutFont);
            const int dW = dfm.horizontalAdvance(deltaLabel) + 28;
            const int dH = dfm.height() + 12;
            const int dX = (W - dW) / 2;
            const int dY = 50;

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(10, 14, 22, 210));
            p.drawRoundedRect(dX, dY, dW, dH, dH / 2, dH / 2);
            p.setPen(QPen(QColor(64, 180, 255, 180), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(dX, dY, dW, dH, dH / 2, dH / 2);
            p.setPen(QColor(200, 230, 255));
            p.drawText(QRect(dX, dY, dW, dH), Qt::AlignCenter, deltaLabel);
        }
    }

    // ── Measurement tool overlay ──
    if (activeTool_ == Tool3d::Measure && measurePointASet_) {
        bool okA = false;
        QPointF screenA = projectWorldToScreen(measurePointA_, &okA);

        if (okA) {
            // Draw point A marker
            p.setPen(QPen(QColor(255, 200, 60), 2));
            p.setBrush(QColor(255, 200, 60, 120));
            p.drawEllipse(screenA, 5, 5);
        }

        if (measurePointBSet_) {
            bool okB = false;
            QPointF screenB = projectWorldToScreen(measurePointB_, &okB);

            if (okB) {
                // Draw point B marker
                p.setPen(QPen(QColor(255, 200, 60), 2));
                p.setBrush(QColor(255, 200, 60, 120));
                p.drawEllipse(screenB, 5, 5);
            }

            if (okA && okB) {
                // Draw measurement line
                QPen linePen(QColor(255, 200, 60, 200), 2, Qt::DashLine);
                p.setPen(linePen);
                p.setBrush(Qt::NoBrush);
                p.drawLine(screenA, screenB);

                // Draw distance label at midpoint
                float dist = (measurePointB_ - measurePointA_).length();
                QVector3D delta = measurePointB_ - measurePointA_;
                QString distLabel = QStringLiteral("%1 mm").arg(dist, 0, 'f', 2);
                QString detailLabel = QStringLiteral("\u0394X:%1  \u0394Y:%2  \u0394Z:%3")
                    .arg(qAbs(delta.x()), 0, 'f', 1)
                    .arg(qAbs(delta.y()), 0, 'f', 1)
                    .arg(qAbs(delta.z()), 0, 'f', 1);

                QFont measFont(QStringLiteral("Segoe UI"), 11, QFont::Bold);
                p.setFont(measFont);
                QFontMetrics mfm(measFont);
                QFont detailFont(QStringLiteral("Segoe UI"), 8);
                QFontMetrics dfm(detailFont);

                const int totalW = qMax(mfm.horizontalAdvance(distLabel), dfm.horizontalAdvance(detailLabel)) + 24;
                const int totalH = mfm.height() + dfm.height() + 16;
                QPointF mid = (screenA + screenB) * 0.5;
                const int mX = int(mid.x()) - totalW / 2;
                const int mY = int(mid.y()) - totalH - 10;

                p.setPen(Qt::NoPen);
                p.setBrush(QColor(10, 14, 22, 220));
                p.drawRoundedRect(mX, mY, totalW, totalH, 8, 8);
                p.setPen(QPen(QColor(255, 200, 60, 160), 1));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(mX, mY, totalW, totalH, 8, 8);

                p.setFont(measFont);
                p.setPen(QColor(255, 220, 100));
                p.drawText(QRect(mX, mY + 4, totalW, mfm.height() + 4), Qt::AlignCenter, distLabel);

                p.setFont(detailFont);
                p.setPen(QColor(180, 190, 210));
                p.drawText(QRect(mX, mY + mfm.height() + 6, totalW, dfm.height() + 4), Qt::AlignCenter, detailLabel);
            }
        }
    }

    // ── Context shortcut hints (bottom bar — show all hints as key tags) ──
    {
        QString hints = contextHintText();
        const QStringList parts = hints.split(QStringLiteral("  |  "));

        // Parse hint pairs: each "Key: Description" or just a mode label
        struct HintTag { QString key; QString desc; };
        QVector<HintTag> tags;
        for (const QString &part : parts) {
            const QString trimmed = part.trimmed();
            if (trimmed.isEmpty()) continue;
            const int colonIdx = trimmed.indexOf(QLatin1Char(':'));
            if (colonIdx > 0) {
                tags.append({trimmed.left(colonIdx).trimmed(),
                             trimmed.mid(colonIdx + 1).trimmed()});
            }
        }

        if (!tags.isEmpty()) {
            QFont keyFont(QStringLiteral("Segoe UI"), 7, QFont::Bold);
            QFont descFont(QStringLiteral("Segoe UI"), 7);
            descFont.setWeight(QFont::Medium);

            // Measure total width
            QFontMetrics kfm(keyFont);
            QFontMetrics dfm(descFont);
            const int tagPadX = 5, tagPadY = 3, tagGap = 6, tagH = kfm.height() + tagPadY * 2;
            const int barPadX = 8;
            int totalW = barPadX * 2;
            for (const auto &tag : tags) {
                totalW += kfm.horizontalAdvance(tag.key) + tagPadX * 2 + 3
                        + dfm.horizontalAdvance(tag.desc) + tagGap;
            }
            totalW = qMin(totalW, W - 16);

            const int barH = tagH + 8;
            const int barX = 8;
            const int barY = H - barH - 2;

            // Background bar
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(8, 10, 16, 195));
            p.drawRoundedRect(barX, barY, totalW, barH, 6, 6);

            // Draw tags left-to-right
            int x = barX + barPadX;
            const int tagY = barY + (barH - tagH) / 2;
            const int maxX = barX + totalW - barPadX;

            for (const auto &tag : tags) {
                const int kw = kfm.horizontalAdvance(tag.key) + tagPadX * 2;
                const int dw = dfm.horizontalAdvance(tag.desc);
                if (x + kw + 3 + dw > maxX) break;  // clip if overflow

                // Key badge
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(40, 65, 100, 200));
                p.drawRoundedRect(x, tagY, kw, tagH, 3, 3);

                p.setFont(keyFont);
                p.setPen(QColor(130, 200, 245));
                p.drawText(x + tagPadX, tagY + tagPadY + kfm.ascent(), tag.key);

                x += kw + 3;

                // Description
                p.setFont(descFont);
                p.setPen(QColor(140, 150, 170));
                p.drawText(x, tagY + tagPadY + dfm.ascent(), tag.desc);

                x += dw + tagGap;
            }
        }
    }

    // ── Active sketch entities overlay ──
    if (scene_) {
        const int activeSketchPlaneId = scene_->activeSketchPlaneId();
        const SketchPlane3d *activePlane = nullptr;
        for (const auto &plane : scene_->sketches().planes()) {
            if (plane.id != activeSketchPlaneId) continue;
            activePlane = &plane;
            break;
        }

        if (activePlane && !activePlane->entities.isEmpty()) {
            QPen linePen(QColor(80, 220, 255, 220), 2.0);
            QPen pointPen(QColor(255, 210, 80, 230), 2.0);
            QBrush pointBrush(QColor(255, 210, 80, 160));
            const int selectedSketchEntityId = scene_->selectedSketchEntityId();

            for (const auto &entity : activePlane->entities) {
                bool okA = false;
                bool okB = false;
                const QPointF a = projectWorldToScreen(entity.a, &okA);
                const QPointF b = projectWorldToScreen(entity.b, &okB);

                if (entity.type == SketchEntityType3d::Line) {
                    if (!(okA && okB)) continue;
                    QPen usePen = linePen;
                    bool selected = (entity.id == selectedSketchEntityId);
                    if (entity.id == selectedSketchEntityId) {
                        usePen.setColor(QColor(255, 155, 70, 255));
                        usePen.setWidthF(3.0);
                    }
                    p.setPen(usePen);
                    p.setBrush(Qt::NoBrush);
                    p.drawLine(a, b);

                    if (selected) {
                        const bool draggingThisLine = sketchEntityDragging_ && sketchEntityDragEntityId_ == entity.id;
                        const qreal baseRadius = 4.25;
                        const qreal activeRadius = 5.5;

                        QPen endpointPen(QColor(255, 186, 110, 255), 1.8);
                        QBrush endpointBrush(QColor(255, 186, 110, 185));
                        p.setPen(endpointPen);

                        const bool endpoint0Active = draggingThisLine && sketchEntityDragEndpoint_ == 0;
                        const bool endpoint1Active = draggingThisLine && sketchEntityDragEndpoint_ == 1;

                        p.setBrush(endpointBrush);
                        p.drawEllipse(a, endpoint0Active ? activeRadius : baseRadius, endpoint0Active ? activeRadius : baseRadius);
                        p.drawEllipse(b, endpoint1Active ? activeRadius : baseRadius, endpoint1Active ? activeRadius : baseRadius);

                        QVector3D xAxis = activePlane->xAxis;
                        QVector3D yAxis = activePlane->yAxis;
                        if (xAxis.lengthSquared() > 1e-8f && yAxis.lengthSquared() > 1e-8f) {
                            xAxis.normalize();
                            yAxis.normalize();
                        }

                        const QVector3D worldDelta = entity.b - entity.a;
                        const double dx = QVector3D::dotProduct(worldDelta, xAxis);
                        const double dy = QVector3D::dotProduct(worldDelta, yAxis);
                        const double length = std::sqrt(dx * dx + dy * dy);
                        const double angleDeg = qRadiansToDegrees(std::atan2(dy, dx));

                        const QPointF mid = (a + b) * 0.5;
                        const QPointF dir = b - a;
                        const double dirLen = std::sqrt(dir.x() * dir.x() + dir.y() * dir.y());
                        QPointF normal(0.0, -1.0);
                        if (dirLen > 1e-4) {
                            normal = QPointF(-dir.y() / dirLen, dir.x() / dirLen);
                        }

                        QFont dimFont(QStringLiteral("Segoe UI"), 8, QFont::DemiBold);
                        p.setFont(dimFont);
                        QFontMetrics dimFm(dimFont);

                        const QString lenText = QStringLiteral("L %1 mm").arg(length, 0, 'f', 2);
                        const QString angText = QStringLiteral("A %1°").arg(angleDeg, 0, 'f', 1);

                        const int textPadX = 8;
                        const int textPadY = 4;
                        const int badgeGap = 6;
                        const int lenW = dimFm.horizontalAdvance(lenText) + textPadX * 2;
                        const int angW = dimFm.horizontalAdvance(angText) + textPadX * 2;
                        const int badgeH = dimFm.height() + textPadY * 2;

                        const QPointF base = mid + normal * 16.0;
                        const QRectF lenRect(base.x() - (lenW + angW + badgeGap) * 0.5, base.y() - badgeH * 0.5, lenW, badgeH);
                        const QRectF angRect(lenRect.right() + badgeGap, base.y() - badgeH * 0.5, angW, badgeH);

                        auto drawBadge = [&](const QRectF &rect, const QString &text, bool hover) {
                            const QColor fill = hover ? QColor(34, 58, 90, 225) : QColor(14, 20, 30, 210);
                            const QColor stroke = hover ? QColor(110, 190, 255, 230) : QColor(90, 150, 210, 180);
                            p.setPen(QPen(stroke, 1.2));
                            p.setBrush(fill);
                            p.drawRoundedRect(rect, 5, 5);
                            p.setPen(QColor(196, 226, 255));
                            p.drawText(rect, Qt::AlignCenter, text);
                        };

                        const QPointF mouse = mapFromGlobal(QCursor::pos());
                        drawBadge(lenRect, lenText, lenRect.contains(mouse));
                        drawBadge(angRect, angText, angRect.contains(mouse));

                        sketchDimEntityId_ = entity.id;
                        sketchLengthBadgeRect_ = lenRect;
                        sketchAngleBadgeRect_ = angRect;
                    }
                    continue;
                }

                if (entity.type == SketchEntityType3d::Point) {
                    if (!okA) continue;
                    QPen usePen = pointPen;
                    QBrush useBrush = pointBrush;
                    qreal r = 3.5;
                    if (entity.id == selectedSketchEntityId) {
                        usePen.setColor(QColor(255, 155, 70, 255));
                        useBrush.setColor(QColor(255, 155, 70, 190));
                        r = 5.0;
                    }
                    p.setPen(usePen);
                    p.setBrush(useBrush);
                    p.drawEllipse(a, r, r);
                }
            }
        }

        if (sketchLinePlacementPending_) {
            bool ok = false;
            const QPointF pending = projectWorldToScreen(sketchLineStart_, &ok);
            if (ok) {
                p.setPen(QPen(QColor(255, 120, 80, 240), 2.0));
                p.setBrush(QBrush(QColor(255, 120, 80, 170)));
                p.drawEllipse(pending, 4.5, 4.5);
            }

            if (sketchLinePreviewValid_) {
                bool okStart = false;
                bool okEnd = false;
                const QPointF start = projectWorldToScreen(sketchLineStart_, &okStart);
                const QPointF end = projectWorldToScreen(sketchLinePreviewEnd_, &okEnd);
                if (okStart && okEnd) {
                    QPen previewPen(QColor(255, 120, 80, 220), 2.0, Qt::DashLine);
                    p.setPen(previewPen);
                    p.setBrush(Qt::NoBrush);
                    p.drawLine(start, end);
                }
            }
        }
    }

    // ── Orientation gizmo axis labels (X/Y/Z) ──
    int gSize = qMin(80, qMin(W, H) / 4);
    if (gSize >= 30) {
        int topClearance = qMax(36, hudReservedTop_);
        if (viewportCompartment_ && viewportCompartment_->isVisible()) {
            topClearance = qMax(topClearance, viewportCompartment_->geometry().bottom() + 16);
        }

        const int margin = 14;
        const int labelHeadroom = 18;
        int gizmoRightReserve = hudReservedRight_;
        if (sceneOverlayButton_ && sceneOverlayButton_->isVisible()) {
            gizmoRightReserve = qMax(gizmoRightReserve, sceneOverlayButton_->width() + margin + 8);
        }
        if (sketchOverlayButton_ && sketchOverlayButton_->isVisible()) {
            gizmoRightReserve = qMax(gizmoRightReserve, sketchOverlayButton_->width() + margin + 8);
        }

        const int gCenterX = W - gizmoRightReserve - gSize / 2 - margin;
        const int gCenterY = topClearance + labelHeadroom + margin + gSize / 2;

        // Project axis endpoints to screen coordinates
        float yawRad = qDegreesToRadians(cameraYaw_);
        float pitchRad = qDegreesToRadians(cameraPitch_);
        QVector3D eye(
            qCos(pitchRad) * qCos(yawRad),
            qCos(pitchRad) * qSin(yawRad),
            qSin(pitchRad)
        );
        QMatrix4x4 gView;
        gView.lookAt(eye * 3.5f, QVector3D(0, 0, 0), QVector3D(0, 0, 1));
        QMatrix4x4 gProj;
        gProj.ortho(-1.8f, 1.8f, -1.8f, 1.8f, 0.1f, 10.0f);
        QMatrix4x4 gVP = gProj * gView;

        auto projectAxis = [&](const QVector3D &pt) -> QPointF {
            QVector4D clip = gVP * QVector4D(pt, 1.0f);
            float ndcX = clip.x() / clip.w();
            float ndcY = clip.y() / clip.w();
            return QPointF(gCenterX + ndcX * gSize * 0.5f,
                           gCenterY - ndcY * gSize * 0.5f);
        };

        struct AxisLabel { QVector3D pos; QString label; QColor color; };
        const AxisLabel labels[] = {
            {QVector3D(1.35f, 0, 0), QStringLiteral("X"), QColor(235, 75, 75)},
            {QVector3D(0, 1.35f, 0), QStringLiteral("Y"), QColor(75, 210, 75)},
            {QVector3D(0, 0, 1.35f), QStringLiteral("Z"), QColor(85, 130, 245)},
        };

        QFont gFont(QStringLiteral("Segoe UI"), 8, QFont::Bold);
        p.setFont(gFont);

        for (const auto &lbl : labels) {
            QPointF sp = projectAxis(lbl.pos);

            // Dark circle background
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 18, 25, 210));
            p.drawEllipse(sp, 9, 9);

            // Colored border
            p.setPen(QPen(lbl.color, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(sp, 9, 9);

            // Label text
            p.setPen(lbl.color);
            QRectF labelRect(sp.x() - 8, sp.y() - 8, 16, 16);
            p.drawText(labelRect, Qt::AlignCenter, lbl.label);

            if (lbl.label == QStringLiteral("X")) {
                axisLabelXRect_ = labelRect.adjusted(-4, -4, 4, 4);
            } else if (lbl.label == QStringLiteral("Y")) {
                axisLabelYRect_ = labelRect.adjusted(-4, -4, 4, 4);
            } else if (lbl.label == QStringLiteral("Z")) {
                axisLabelZRect_ = labelRect.adjusted(-4, -4, 4, 4);
            }
        }
    }

    p.end();
}

} // namespace laserapp

