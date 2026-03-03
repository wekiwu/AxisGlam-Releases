#include "pch.h"
#include "canvas_3d_widget.h"

#include <algorithm>
#include <limits>
#include <QPainter>
#include <QOpenGLBuffer>

#if !defined(__ANDROID__)

namespace laserapp {

// ============================================================================
// Selection Helpers
// ============================================================================

void Canvas3dWidget::selectAll() {
    if (!scene_) return;

    if (faceMode_) {
        for (int f = 0; f < editMesh_.faceCount(); ++f)
            editMesh_.selectFace(f, true);
        for (int v = 0; v < editMesh_.vertexCount(); ++v)
            editMesh_.selectVertex(v, true);
        // Select all canonical edges
        for (int hei = 0; hei < editMesh_.halfEdgeCount(); ++hei) {
            const auto &he = editMesh_.halfEdge(hei);
            if (he.twin >= 0 && he.twin < hei) continue;
            editMesh_.selectEdge(hei, true);
        }
        emit faceSelectionChanged(editMesh_.selectedFaces());
        update();
    } else {
        QList<int> all;
        for (int i = 0; i < scene_->objectCount(); ++i)
            if (scene_->object(i).visible)
                all.append(i);
        scene_->setSelectedIndices(all);
        emit selectionChanged(all);
        update();
    }
}

void Canvas3dWidget::deselectAll() {
    if (!scene_) return;

    if (faceMode_) {
        editMesh_.clearFaceSelection();
        editMesh_.clearVertexSelection();
        editMesh_.clearEdgeSelection();
        emit faceSelectionChanged({});
    } else {
        scene_->clearSelection();
        emit selectionChanged({});
    }
    update();
}

void Canvas3dWidget::deleteSelected() {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return;

    QList<int> indices = scene_->selectedIndices();
    std::sort(indices.begin(), indices.end(), std::greater<int>());
    for (int idx : indices) {
        scene_->removeObject(idx);
    }
    scene_->clearSelection();
    rebuildFromScene();
    emit selectionChanged({});
    emit sceneModified();
}

void Canvas3dWidget::duplicateSelected() {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return;

    QList<int> newIndices;
    for (int idx : scene_->selectedIndices()) {
        SceneObject3d copy = scene_->object(idx);
        copy.name += QStringLiteral(" (copy)");
        copy.position += QVector3D(10, 10, 0);
        scene_->addObject(copy);
        newIndices.append(scene_->objectCount() - 1);
    }
    scene_->setSelectedIndices(newIndices);
    rebuildFromScene();
    emit selectionChanged(newIndices);
    emit sceneModified();
}

// ============================================================================
// Context Hint Text
// ============================================================================

QString Canvas3dWidget::contextHintText() const {
    if (faceMode_) {
        switch (activeTool_) {
        case Tool3d::Extrude:
            return QStringLiteral("Face Mode  |  LMB Drag: Extrude  |  Tab: Object Mode  |  A: Select All");
        case Tool3d::Inset:
            return QStringLiteral("Face Mode  |  LMB: Inset Face  |  Tab: Object Mode  |  A: Select All");
        case Tool3d::LoopCut:
            return QStringLiteral("Face Mode  |  LMB: Loop Cut  |  Tab: Object Mode");
        case Tool3d::Knife:
            return QStringLiteral("Face Mode  |  LMB: Subdivide Face  |  Tab: Object Mode");
        case Tool3d::Bevel:
            return QStringLiteral("Face Mode  |  LMB: Bevel Selected  |  Tab: Object Mode");
        case Tool3d::FaceSelect:
            return QStringLiteral("Face Mode  |  LMB: Select Face  |  Ctrl+LMB: Multi  |  E: Extrude  |  I: Inset  |  B: Box Select");
        case Tool3d::VertexSelect:
            return QStringLiteral("Vertex Mode  |  LMB: Select Vertex  |  Ctrl+LMB: Multi  |  B: Box Select  |  F: Face Select");
        case Tool3d::EdgeSelect:
            return QStringLiteral("Edge Mode  |  LMB: Select Edge  |  Ctrl+LMB: Multi  |  B: Box Select  |  F: Face Select");
        default:
            return QStringLiteral("Face Mode  |  Tab: Object Mode  |  E: Extrude  |  I: Inset  |  Ctrl+R: Loop Cut  |  4: Vertex  |  2: Edge");
        }
        }
    }

    switch (activeTool_) {
    case Tool3d::Select:
        return QStringLiteral("Object Mode  |  LMB: Select  |  Shift+LMB: Multi  |  Ctrl+LMB: Pick/Drag Sketch Point/Line Endpoint  |  Delete: Remove Selected Sketch Entity  |  P: Toggle Live Point Tool  |  L: Toggle Live Line Tool (chain)  |  LMB: Place on Plane  |  Esc: Cancel Sketch Tool  |  \\: Toggle Sketch Axis Snap  |  Tab: Face Mode  |  G/R/S: Transform  |  Q: Cycle Sketch Plane");
    case Tool3d::Move:
        return QStringLiteral("Object Mode  |  Gizmo: Drag X/Y/Z  |  G: Move  |  R: Rotate  |  S: Scale  |  V: Select");
    case Tool3d::Rotate:
        return QStringLiteral("Object Mode  |  Gizmo: Drag Ring Axis  |  R: Rotate  |  G: Move  |  S: Scale  |  V: Select");
    case Tool3d::Scale:
        return QStringLiteral("Object Mode  |  Gizmo: Drag Axis  |  S: Scale  |  G: Move  |  R: Rotate  |  V: Select  |  Ctrl+LMB: Pick/Drag Sketch Point/Line Endpoint  |  Delete: Remove Selected Sketch Entity  |  P: Toggle Live Point Tool  |  L: Toggle Live Line Tool (chain)  |  LMB: Place on Plane  |  Esc: Cancel Sketch Tool  |  \\: Toggle Sketch Axis Snap  |  Q: Cycle Sketch Plane");
    default:
        return QStringLiteral("MMB: Orbit  |  Shift+MMB: Pan  |  Scroll: Zoom  |  1/3/7: Views  |  5: Ortho/Persp  |  Ctrl+LMB: Pick/Drag Sketch Point/Line Endpoint  |  Delete: Remove Selected Sketch Entity  |  P: Toggle Live Point Tool  |  L: Toggle Live Line Tool (chain)  |  LMB: Place on Plane  |  Esc: Cancel Sketch Tool  |  \\: Toggle Sketch Axis Snap  |  Q: Cycle Sketch Plane");
    }
}

// ============================================================================
// Vertex Picking (ray–point proximity in local mesh space)
// ============================================================================

int Canvas3dWidget::pickVertexAtScreen(const QPoint &screenPos) const {
    if (!faceMode_ || faceEditObjectIndex_ < 0 || !scene_) return -1;

    const auto &obj = scene_->object(faceEditObjectIndex_);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 invModel = model.inverted();

    QVector3D rayOrig;
    QVector3D rayDir = screenToRay(screenPos, rayOrig);

    QVector3D localOrig = invModel.map(rayOrig);
    QVector4D dirW = invModel * QVector4D(rayDir, 0.0f);
    QVector3D localDir = QVector3D(dirW.x(), dirW.y(), dirW.z()).normalized();

    float scaleFactor = qMax(0.1f, obj.scaleFactors.x());
    float threshold = 3.0f / scaleFactor;

    return editMesh_.pickVertex(localOrig, localDir, threshold);
}

// ============================================================================
// Edge Picking
// ============================================================================

int Canvas3dWidget::pickEdgeAtScreen(const QPoint &screenPos) const {
    if (!faceMode_ || faceEditObjectIndex_ < 0 || !scene_) return -1;

    const auto &obj = scene_->object(faceEditObjectIndex_);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 invModel = model.inverted();

    QVector3D rayOrig;
    QVector3D rayDir = screenToRay(screenPos, rayOrig);

    QVector3D localOrig = invModel.map(rayOrig);
    QVector4D dirW = invModel * QVector4D(rayDir, 0.0f);
    QVector3D localDir = QVector3D(dirW.x(), dirW.y(), dirW.z()).normalized();

    return editMesh_.pickEdge(localOrig, localDir);
}

// ============================================================================
// Vertex Highlights (GL_POINTS)
// ============================================================================

void Canvas3dWidget::drawVertexHighlights(const QMatrix4x4 &vp) {
    if (!faceMode_ || !lineShader_ || faceEditObjectIndex_ < 0 || !scene_) return;

    const auto &obj = scene_->object(faceEditObjectIndex_);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 mvp = vp * model;

    QVector<float> vData;
    for (int vi = 0; vi < editMesh_.vertexCount(); ++vi) {
        if (!editMesh_.isVertexSelected(vi)) continue;
        const QVector3D &p = editMesh_.vertex(vi).position;
        vData << p.x() << p.y() << p.z();
    }

    if (vData.isEmpty()) return;

    glDepthFunc(GL_LEQUAL);

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", mvp);
    lineShader_->setUniformValue("uColor", QVector4D(1.0f, 0.5f, 0.15f, 1.0f));

    QOpenGLBuffer tmpVbo(QOpenGLBuffer::VertexBuffer);
    tmpVbo.create();
    tmpVbo.bind();
    tmpVbo.allocate(vData.constData(), vData.size() * int(sizeof(float)));
    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 3 * sizeof(float));

    glDrawArrays(GL_POINTS, 0, vData.size() / 3);

    tmpVbo.release();
    tmpVbo.destroy();
    lineShader_->release();
    glDepthFunc(GL_LESS);
}

// ============================================================================
// Edge Highlights (GL_LINES)
// ============================================================================

void Canvas3dWidget::drawEdgeHighlights(const QMatrix4x4 &vp) {
    if (!faceMode_ || !lineShader_ || faceEditObjectIndex_ < 0 || !scene_) return;

    const auto &obj = scene_->object(faceEditObjectIndex_);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 mvp = vp * model;

    QVector<float> vData;
    for (int hei = 0; hei < editMesh_.halfEdgeCount(); ++hei) {
        if (!editMesh_.isEdgeSelected(hei)) continue;
        const auto &he = editMesh_.halfEdge(hei);
        if (he.twin >= 0 && he.twin < hei) continue;

        auto [v0, v1] = editMesh_.edgeVertices(hei);
        if (v0 < 0 || v1 < 0) continue;

        const QVector3D &p0 = editMesh_.vertex(v0).position;
        const QVector3D &p1 = editMesh_.vertex(v1).position;
        vData << p0.x() << p0.y() << p0.z();
        vData << p1.x() << p1.y() << p1.z();
    }

    if (vData.isEmpty()) return;

    glDepthFunc(GL_LEQUAL);
    glLineWidth(3.0f);

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", mvp);
    lineShader_->setUniformValue("uColor", QVector4D(0.3f, 0.8f, 1.0f, 1.0f));

    QOpenGLBuffer tmpVbo(QOpenGLBuffer::VertexBuffer);
    tmpVbo.create();
    tmpVbo.bind();
    tmpVbo.allocate(vData.constData(), vData.size() * int(sizeof(float)));
    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 3 * sizeof(float));

    glDrawArrays(GL_LINES, 0, vData.size() / 3);

    tmpVbo.release();
    tmpVbo.destroy();
    lineShader_->release();
    glLineWidth(1.0f);
    glDepthFunc(GL_LESS);
}

// ============================================================================
// Box Select Rectangle Overlay (QPainter on top of GL)
// ============================================================================

void Canvas3dWidget::drawBoxSelectRect() {
    if (!boxSelecting_) return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QRect rect = QRect(boxSelectStart_, boxSelectEnd_).normalized();

    painter.fillRect(rect, QColor(64, 180, 255, 30));
    QPen pen(QColor(64, 180, 255, 180));
    pen.setWidth(1);
    pen.setStyle(Qt::DashLine);
    painter.setPen(pen);
    painter.drawRect(rect);
    painter.end();
}

// ============================================================================
// Snap System — snap a world-space position to nearest vertex/edge/grid
// ============================================================================

static QVector3D snapToGrid(const QVector3D &pos, float step) {
    return QVector3D(
        std::round(pos.x() / step) * step,
        std::round(pos.y() / step) * step,
        std::round(pos.z() / step) * step);
}

QVector3D Canvas3dWidget::snapPosition(const QVector3D &pos) const {
    if (snap3dModes_ == 0) return pos;

    QVector3D best = pos;
    float bestDist = std::numeric_limits<float>::max();

    // Vertex snap — snap to nearest vertex of any visible object
    if (snap3dModes_ & static_cast<int>(Snap3dMode::Vertex)) {
        if (scene_) {
            for (int oi = 0; oi < scene_->objectCount(); ++oi) {
                const auto &obj = scene_->object(oi);
                if (!obj.visible) continue;
                QMatrix4x4 model;
                model.translate(obj.position);
                model.rotate(obj.rotation.x(), 1, 0, 0);
                model.rotate(obj.rotation.y(), 0, 1, 0);
                model.rotate(obj.rotation.z(), 0, 0, 1);
                model.scale(obj.scaleFactors);
                for (const auto &v : obj.originalMesh.vertices) {
                    QVector3D wp = model.map(v);
                    float d = (wp - pos).lengthSquared();
                    if (d < bestDist) {
                        bestDist = d;
                        best = wp;
                    }
                }
            }
        }
        // In face mode, also snap to edit mesh vertices
        if (faceMode_ && faceEditObjectIndex_ >= 0 && scene_) {
            const auto &obj = scene_->object(faceEditObjectIndex_);
            QMatrix4x4 model;
            model.translate(obj.position);
            model.rotate(obj.rotation.x(), 1, 0, 0);
            model.rotate(obj.rotation.y(), 0, 1, 0);
            model.rotate(obj.rotation.z(), 0, 0, 1);
            model.scale(obj.scaleFactors);
            for (int vi = 0; vi < editMesh_.vertexCount(); ++vi) {
                QVector3D wp = model.map(editMesh_.vertex(vi).position);
                float d = (wp - pos).lengthSquared();
                if (d < bestDist) {
                    bestDist = d;
                    best = wp;
                }
            }
        }
        // Only accept if within snap threshold (10mm world space)
        if (bestDist < 100.0f) return best; // 100 = 10^2
    }

    // Grid snap
    if (snap3dModes_ & static_cast<int>(Snap3dMode::Grid)) {
        return snapToGrid(pos, snapGridStep_);
    }

    return pos;
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
