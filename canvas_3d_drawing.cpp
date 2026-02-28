#include "pch.h"
#include "canvas_3d_widget.h"

#include <QPainter>
#include <QFontMetrics>
#include <QCursor>
#include <QtMath>

#if !defined(__ANDROID__)

namespace laserapp {

// ============================================================================
// Gradient Background — vertical gradient from dark bottom to lighter top
// ============================================================================

void Canvas3dWidget::drawGradientBackground() {
    if (!lineShader_) return;

    // Top: cool steel blue-gray.  Bottom: near-black blue
    const float tR = 0.17f, tG = 0.18f, tB = 0.22f;
    const float bR = 0.055f, bG = 0.06f, bB = 0.075f;

    float bg[] = {
        -1, -1, 0,  bR, bG, bB, 1.0f,
         1, -1, 0,  bR, bG, bB, 1.0f,
         1,  1, 0,  tR, tG, tB, 1.0f,
        -1, -1, 0,  bR, bG, bB, 1.0f,
         1,  1, 0,  tR, tG, tB, 1.0f,
        -1,  1, 0,  tR, tG, tB, 1.0f,
    };

    QMatrix4x4 identity;
    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", identity);

    QOpenGLBuffer tmpBuf(QOpenGLBuffer::VertexBuffer);
    tmpBuf.create();
    tmpBuf.bind();
    tmpBuf.allocate(bg, sizeof(bg));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glDrawArrays(GL_TRIANGLES, 0, 6);

    tmpBuf.release();
    tmpBuf.destroy();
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
    const int reservedRightPx = static_cast<int>(hudReservedRight_ * devicePixelRatioF());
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
        QString modeText = faceMode_
            ? QStringLiteral("EDIT MODE")
            : QStringLiteral("OBJECT MODE");
        QColor modeColor = faceMode_ ? QColor(255, 150, 58) : QColor(112, 186, 255);
        QColor modeBg = faceMode_ ? QColor(255, 150, 58, 34) : QColor(112, 186, 255, 30);

        QString toolText;
        switch (activeTool_) {
        case Tool3d::Select: toolText = QStringLiteral("Select"); break;
        case Tool3d::FaceSelect: toolText = QStringLiteral("Face Select"); break;
        case Tool3d::Move: toolText = QStringLiteral("Move"); break;
        case Tool3d::Rotate: toolText = QStringLiteral("Rotate"); break;
        case Tool3d::Scale: toolText = QStringLiteral("Scale"); break;
        case Tool3d::Extrude: toolText = QStringLiteral("Extrude"); break;
        case Tool3d::Inset: toolText = QStringLiteral("Inset"); break;
        case Tool3d::LoopCut: toolText = QStringLiteral("Loop Cut"); break;
        case Tool3d::Knife: toolText = QStringLiteral("Knife"); break;
        }

        QFont modeFont(QStringLiteral("Segoe UI"), 9, QFont::DemiBold);
        p.setFont(modeFont);
        QFontMetrics fm(modeFont);

        int pillX = 72, pillY = 7;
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

        // Pill text
        p.setPen(modeColor);
        p.drawText(pillX + 18, pillY + fm.ascent() + 4, modeText);

        // Active tool mini-pill
        {
            QFont miniFont(QStringLiteral("Segoe UI"), 8);
            p.setFont(miniFont);
            QFontMetrics miniFm(miniFont);
            const int x = pillX + pillW + 8;
            const int w = miniFm.horizontalAdvance(toolText) + 14;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 72));
            p.drawRoundedRect(x, pillY, w, pillH, 4, 4);
            p.setPen(QColor(188, 197, 216));
            p.drawText(x + 7, pillY + miniFm.ascent() + 4, toolText);
        }

        if (viewportCompartment_) {
            QString viewText = orthoProjection_ ? QStringLiteral("Ortho") : QStringLiteral("Persp");
            QFont miniFont(QStringLiteral("Segoe UI"), 8);
            p.setFont(miniFont);
            QFontMetrics miniFm(miniFont);
            const int x = pillX + pillW + 8 + miniFm.horizontalAdvance(toolText) + 14 + 8;
            const int w = miniFm.horizontalAdvance(viewText) + 14;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 58));
            p.drawRoundedRect(x, pillY, w, pillH, 4, 4);
            p.setPen(QColor(135, 148, 172));
            p.drawText(x + 7, pillY + miniFm.ascent() + 4, viewText);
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
        p.setFont(statFont);
        QFontMetrics sfm(statFont);
        int sW = sfm.horizontalAdvance(stats) + 4;
        int sH = sfm.height() + 6;
        int sX = 8, sY = H - sH - 24; // leave room for shortcut hints below

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(sX, sY, sW, sH, 4, 4);

        p.setPen(QColor(140, 150, 175));
        p.drawText(sX + 2, sY + sfm.ascent() + 3, stats);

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
            const int legendY = qMax(40, sY - 24);
            const int legendW = 200;
            const int legendH = 12;

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 110));
            p.drawRoundedRect(legendX - 2, legendY - 16, legendW + 4, legendH + 28, 4, 4);

            QLinearGradient lg(legendX, legendY, legendX + legendW, legendY);
            lg.setColorAt(0.0, QColor(20, 90, 250));
            lg.setColorAt(0.33, QColor(20, 205, 230));
            lg.setColorAt(0.66, QColor(236, 220, 64));
            lg.setColorAt(1.0, QColor(222, 58, 40));
            p.setBrush(lg);
            p.drawRoundedRect(legendX, legendY, legendW, legendH, 3, 3);

            QFont legendFont(QStringLiteral("Segoe UI"), 8);
            p.setFont(legendFont);
            p.setPen(QColor(170, 182, 205));
            p.drawText(legendX, legendY - 3,
                QStringLiteral("Stress (per object)  min:%1  max:%2  default:%3")
                    .arg(stressMin, 0, 'f', 2)
                    .arg(stressMax, 0, 'f', 2)
                    .arg(presetLabel));

            QString selectedLine = QStringLiteral("Selected: none");
            if (scene_ && !scene_->selectedIndices().isEmpty()) {
                const auto selected = scene_->selectedIndices();
                const int firstIdx = selected.first();
                if (firstIdx >= 0 && firstIdx < scene_->objectCount()) {
                    const auto &selObj = scene_->object(firstIdx);
                    QString selPattern = QStringLiteral("Grid");
                    switch (selObj.infillPattern) {
                    case 1: selPattern = QStringLiteral("Triangles"); break;
                    case 2: selPattern = QStringLiteral("Gyroid-like"); break;
                    default: break;
                    }

                    QString selMaterial = QStringLiteral("Aluminum");
                    switch (selObj.stressMaterialPreset) {
                    case 0: selMaterial = QStringLiteral("Acrylic"); break;
                    case 2: selMaterial = QStringLiteral("Steel"); break;
                    default: break;
                    }

                    selectedLine = QStringLiteral("Selected: %1  |  Infill: %2%  |  Pattern: %3  |  Material: %4")
                        .arg(selObj.name)
                        .arg(qBound(0, selObj.infillPercent, 100))
                        .arg(selPattern)
                        .arg(selMaterial);

                    if (selected.size() > 1) {
                        selectedLine += QStringLiteral("  (+%1 more)").arg(selected.size() - 1);
                    }
                }
            }

            p.drawText(legendX, legendY + legendH + 12, QStringLiteral("Low"));
            p.drawText(legendX + legendW - 24, legendY + legendH + 12, QStringLiteral("High"));

            p.setPen(QColor(142, 158, 186));
            p.drawText(legendX, legendY + legendH + 26, selectedLine);
        }
    }

    // ── Context shortcut hints (bottom bar, full width) ──
    {
        QString hints = contextHintText();
        QFont hintFont(QStringLiteral("Segoe UI"), 8);
        p.setFont(hintFont);
        QFontMetrics hfm(hintFont);

        int hH = hfm.height() + 8;
        int hY = H - hH - 2;

        // Full-width dark gradient bar
        QLinearGradient barGrad(0, hY, 0, H);
        barGrad.setColorAt(0, QColor(10, 12, 18, 0));
        barGrad.setColorAt(0.3, QColor(10, 12, 18, 160));
        barGrad.setColorAt(1, QColor(10, 12, 18, 200));
        p.setPen(Qt::NoPen);
        p.setBrush(barGrad);
        p.drawRect(0, hY, W, hH + 2);

        // Parse hint text and render with highlighted shortcuts
        int hX = 12;
        QStringList parts = hints.split(QStringLiteral("  |  "));
        for (int pi = 0; pi < parts.size(); ++pi) {
            if (pi > 0) {
                // Separator dot
                p.setPen(QColor(60, 70, 90));
                p.drawText(hX, hY + hfm.ascent() + 4, QStringLiteral(" \u2022 "));
                hX += hfm.horizontalAdvance(QStringLiteral(" \u2022 "));
            }

            // Split "Key: Description" into highlighted parts
            int colonIdx = parts[pi].indexOf(QLatin1Char(':'));
            if (colonIdx > 0) {
                QString key = parts[pi].left(colonIdx);
                QString desc = parts[pi].mid(colonIdx);

                // Key in bright accent
                p.setPen(QColor(100, 190, 255));
                p.drawText(hX, hY + hfm.ascent() + 4, key);
                hX += hfm.horizontalAdvance(key);

                // Description in muted
                p.setPen(QColor(120, 130, 150));
                p.drawText(hX, hY + hfm.ascent() + 4, desc);
                hX += hfm.horizontalAdvance(desc);
            } else {
                p.setPen(QColor(130, 140, 160));
                p.drawText(hX, hY + hfm.ascent() + 4, parts[pi]);
                hX += hfm.horizontalAdvance(parts[pi]);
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
        const int gCenterX = W - hudReservedRight_ - gSize / 2 - margin;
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
        }
    }

    p.end();
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
