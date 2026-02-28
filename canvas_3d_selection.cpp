#include "pch.h"
#include "canvas_3d_widget.h"

#include <algorithm>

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
        case Tool3d::FaceSelect:
            return QStringLiteral("Face Mode  |  LMB: Select Face  |  Ctrl+LMB: Multi  |  E: Extrude  |  I: Inset");
        default:
            return QStringLiteral("Face Mode  |  Tab: Object Mode  |  E: Extrude  |  I: Inset  |  Ctrl+R: Loop Cut");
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

} // namespace laserapp

#endif // !defined(__ANDROID__)
