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
            return QStringLiteral("LMB: Select + Drag to extrude  |  Tab: Exit edit mode  |  A: Select all");
        case Tool3d::Inset:
            return QStringLiteral("LMB: Click face to inset  |  Tab: Exit edit mode  |  A: Select all");
        case Tool3d::LoopCut:
            return QStringLiteral("LMB: Click edge for loop cut  |  Tab: Exit edit mode");
        case Tool3d::FaceSelect:
            return QStringLiteral("LMB: Select face  |  Ctrl+LMB: Multi-select  |  E: Extrude  |  I: Inset");
        default:
            return QStringLiteral("Tab: Exit edit mode  |  E: Extrude  |  I: Inset  |  Ctrl+R: Loop cut");
        }
    }

    switch (activeTool_) {
    case Tool3d::Select:
        return QStringLiteral("LMB: Select  |  Shift+LMB: Multi-select  |  Tab: Edit mode  |  G: Move  |  R: Rotate  |  S: Scale");
    case Tool3d::Move:
        return QStringLiteral("Gizmo: Drag X/Y/Z handle  |  G: Move  |  R: Rotate  |  S: Scale  |  V: Select");
    case Tool3d::Rotate:
        return QStringLiteral("Gizmo: Drag X/Y/Z ring axis  |  R: Rotate  |  G: Move  |  S: Scale  |  V: Select");
    case Tool3d::Scale:
        return QStringLiteral("Gizmo: Drag X/Y/Z axis  |  S: Scale  |  G: Move  |  R: Rotate  |  V: Select");
    default:
        return QStringLiteral("MMB: Orbit  |  Shift+MMB: Pan  |  Scroll: Zoom  |  1/3/7: Views  |  5: Ortho/Persp");
    }
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
