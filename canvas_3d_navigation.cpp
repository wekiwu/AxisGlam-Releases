#include "pch.h"
#include "canvas_3d_widget.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QFont>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>
#include <QQuaternion>
#include <cmath>
#include <limits>

#if !defined(__ANDROID__)

namespace laserapp {

namespace {

int pickNearestSketchEntityIdAtScreen(const Scene3dDocument *scene,
                                      const QPointF &screenPos,
                                      std::function<QPointF(const QVector3D &, bool *)> projectFn,
                                      float maxPixels = 16.0f) {
    if (!scene) return -1;
    const int activePlaneId = scene->activeSketchPlaneId();
    if (activePlaneId < 0) return -1;

    const auto &planes = scene->sketches().planes();
    const SketchPlane3d *activePlane = nullptr;
    for (const auto &plane : planes) {
        if (plane.id != activePlaneId) continue;
        activePlane = &plane;
        break;
    }
    if (!activePlane) return -1;

    float bestDist = maxPixels;
    int bestId = -1;
    for (const auto &entity : activePlane->entities) {
        bool okA = false;
        bool okB = false;
        const QPointF a = projectFn(entity.a, &okA);
        if (!okA) continue;

        float dist = std::numeric_limits<float>::max();
        if (entity.type == SketchEntityType3d::Point) {
            const QPointF d = a - screenPos;
            dist = std::sqrt(float(d.x() * d.x() + d.y() * d.y()));
        } else if (entity.type == SketchEntityType3d::Line) {
            const QPointF b = projectFn(entity.b, &okB);
            if (!okB) continue;
            const QPointF ab = b - a;
            const float ab2 = float(ab.x() * ab.x() + ab.y() * ab.y());
            if (ab2 < 1e-6f) {
                const QPointF d = a - screenPos;
                dist = std::sqrt(float(d.x() * d.x() + d.y() * d.y()));
            } else {
                const QPointF ap = screenPos - a;
                const float t = qBound(0.0f, float((ap.x() * ab.x() + ap.y() * ab.y()) / ab2), 1.0f);
                const QPointF closest = a + ab * t;
                const QPointF d = closest - screenPos;
                dist = std::sqrt(float(d.x() * d.x() + d.y() * d.y()));
            }
        }

        if (dist < bestDist) {
            bestDist = dist;
            bestId = entity.id;
        }
    }

    return bestId;
}

} // namespace

// ============================================================================
// Mouse Events — Blender-standard: MMB=orbit, Shift+MMB=pan, Alt+LMB fallback
// ============================================================================

void Canvas3dWidget::mousePressEvent(QMouseEvent *e) {
    lastMousePos_ = e->pos();

    if (e->button() == Qt::LeftButton) {
        const QString modeText = faceMode_
            ? QStringLiteral("EDIT MODE")
            : QStringLiteral("OBJECT MODE");
        QFont modeFont(QStringLiteral("Segoe UI"), 9, QFont::DemiBold);
        QFontMetrics fm(modeFont);
        const int pillX = 72;
        const int pillY = 7;
        const int pillW = fm.horizontalAdvance(modeText) + 20;
        const int pillH = fm.height() + 8;
        const QRect pillRect(pillX, pillY, pillW, pillH);

        if (pillRect.contains(e->pos())) {
            if (faceMode_) {
                exitFaceMode();
                setActiveTool(Tool3d::Select);
            } else if (scene_ && !scene_->selectedIndices().isEmpty()) {
                enterFaceMode(scene_->selectedIndices().first());
                setActiveTool(Tool3d::FaceSelect);
            }
            e->accept();
            return;
        }
    }

    const bool alt = e->modifiers() & Qt::AltModifier;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    const bool ctrl = e->modifiers() & Qt::ControlModifier;

    if (e->button() == Qt::LeftButton && !faceMode_ && scene_ && ctrl && shift) {
        scene_->ensureDefaultSketchPlanes();
        const int activePlaneId = scene_->activeSketchPlaneId();

        const SketchPlane3d *activePlane = nullptr;
        for (const auto &plane : scene_->sketches().planes()) {
            if (plane.id != activePlaneId) continue;
            activePlane = &plane;
            break;
        }

        if (activePlane) {
            QVector3D rayOrigin;
            const QVector3D rayDir = screenToRay(e->pos(), rayOrigin);
            const QVector3D normal = activePlane->normal.normalized();
            const float denom = QVector3D::dotProduct(rayDir, normal);
            if (qAbs(denom) > 1e-6f) {
                const float t = QVector3D::dotProduct(activePlane->origin - rayOrigin, normal) / denom;
                if (t > 0.0f) {
                    const QVector3D hitPoint = rayOrigin + rayDir * t;
                    if (alt) {
                        if (!sketchLinePlacementPending_) {
                            sketchLineStart_ = hitPoint;
                            sketchLinePreviewEnd_ = hitPoint;
                            sketchLinePreviewValid_ = true;
                            sketchLinePlacementPending_ = true;
                            update();
                            e->accept();
                            return;
                        }

                        if (scene_->addSketchLineOnActivePlane(sketchLineStart_, hitPoint) >= 0) {
                            QJsonObject detail;
                            detail[QStringLiteral("planeId")] = activePlaneId;
                            detail[QStringLiteral("ax")] = sketchLineStart_.x();
                            detail[QStringLiteral("ay")] = sketchLineStart_.y();
                            detail[QStringLiteral("az")] = sketchLineStart_.z();
                            detail[QStringLiteral("bx")] = hitPoint.x();
                            detail[QStringLiteral("by")] = hitPoint.y();
                            detail[QStringLiteral("bz")] = hitPoint.z();
                            scene_->addFeature(QStringLiteral("sketch"),
                                               QStringLiteral("Sketch Line (Mouse)"),
                                               -1,
                                               QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                                               -1,
                                               {});
                            sketchLinePlacementPending_ = false;
                            sketchLinePreviewValid_ = false;
                            emit sceneModified();
                            update();
                            e->accept();
                            return;
                        }
                    }

                    if (scene_->addSketchPointOnActivePlane(hitPoint) >= 0) {
                        QJsonObject detail;
                        detail[QStringLiteral("planeId")] = activePlaneId;
                        detail[QStringLiteral("x")] = hitPoint.x();
                        detail[QStringLiteral("y")] = hitPoint.y();
                        detail[QStringLiteral("z")] = hitPoint.z();
                        scene_->addFeature(QStringLiteral("sketch"),
                                           QStringLiteral("Sketch Point (Mouse)"),
                                           -1,
                                           QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                                           -1,
                                           {});
                        emit sceneModified();
                        update();
                        e->accept();
                        return;
                    }
                }
            }
        }
    }

    if (e->button() == Qt::LeftButton && !faceMode_ && scene_ && ctrl && !shift && !alt) {
        const int hitEntityId = pickNearestSketchEntityIdAtScreen(
            scene_, e->pos(),
            [this](const QVector3D &world, bool *ok) { return projectWorldToScreen(world, ok); });
        scene_->setSelectedSketchEntityId(hitEntityId);
        update();
        e->accept();
        return;
    }

    if (e->button() == Qt::MiddleButton) {
        if (shift) panning_ = true;
        else orbiting_ = true;
        return;
    }

    if (e->button() == Qt::LeftButton && alt) {
        if (shift) panning_ = true;
        else orbiting_ = true;
        return;
    }

    if (faceMode_ && e->button() == Qt::LeftButton) {
        handleFaceToolMouse(e, true, false, false);
        return;
    }

    if (e->button() == Qt::LeftButton) {
        if (scene_ && (activeTool_ == Tool3d::Move || activeTool_ == Tool3d::Rotate || activeTool_ == Tool3d::Scale)
            && !scene_->selectedIndices().isEmpty()) {
            GizmoAxis pickedAxis = pickGizmoAxis(e->pos());
            if (pickedAxis != GizmoAxis::None) {
                const int idx = scene_->selectedIndices().first();
                if (idx >= 0 && idx < scene_->objectCount()) {
                    dragging_ = true;
                    dragObjectIndex_ = idx;
                    activeGizmoAxis_ = pickedAxis;
                    setCursor(Qt::ClosedHandCursor);
                    dragStartMouse_ = e->pos();
                    const auto &obj = scene_->object(idx);
                    dragStartPosition_ = obj.position;
                    dragStartRotation_ = obj.rotation;
                    dragStartScale_ = obj.scaleFactors;
                    return;
                }
            }

            if (activeTool_ == Tool3d::Rotate) {
                return;
            }
        }

        int hit = pickObject(e->pos());
        if (hit >= 0 && scene_) {
            bool ctrl = e->modifiers() & Qt::ControlModifier;
            bool shiftSel = e->modifiers() & Qt::ShiftModifier;
            QList<int> sel = scene_->selectedIndices();
            if (ctrl || shiftSel) {
                if (sel.contains(hit)) sel.removeAll(hit);
                else sel.append(hit);
            } else {
                sel = {hit};
            }
            scene_->setSelectedIndices(sel);
            emit selectionChanged(sel);
            update();

            if ((activeTool_ == Tool3d::Move || activeTool_ == Tool3d::Scale)
                && scene_->isSelected(hit)) {
                dragging_ = true;
                dragObjectIndex_ = hit;
                activeGizmoAxis_ = GizmoAxis::None;
                dragStartMouse_ = e->pos();
                const auto &obj = scene_->object(hit);
                dragStartPosition_ = obj.position;
                dragStartRotation_ = obj.rotation;
                dragStartScale_ = obj.scaleFactors;
            }
        } else if (scene_) {
            scene_->clearSelection();
            emit selectionChanged({});
            update();
        }
    }
}

void Canvas3dWidget::mouseMoveEvent(QMouseEvent *e) {
    QPoint delta = e->pos() - lastMousePos_;
    lastMousePos_ = e->pos();

    if (faceMode_ && !orbiting_ && !panning_) {
        handleFaceToolMouse(e, false, true, false);
    }

    if (sketchLinePlacementPending_ && scene_) {
        scene_->ensureDefaultSketchPlanes();
        const int activePlaneId = scene_->activeSketchPlaneId();
        const SketchPlane3d *activePlane = nullptr;
        for (const auto &plane : scene_->sketches().planes()) {
            if (plane.id != activePlaneId) continue;
            activePlane = &plane;
            break;
        }

        if (activePlane) {
            QVector3D rayOrigin;
            const QVector3D rayDir = screenToRay(e->pos(), rayOrigin);
            const QVector3D normal = activePlane->normal.normalized();
            const float denom = QVector3D::dotProduct(rayDir, normal);
            if (qAbs(denom) > 1e-6f) {
                const float t = QVector3D::dotProduct(activePlane->origin - rayOrigin, normal) / denom;
                if (t > 0.0f) {
                    sketchLinePreviewEnd_ = rayOrigin + rayDir * t;
                    sketchLinePreviewValid_ = true;
                }
            }
        }
    }

    if (!dragging_ && !orbiting_ && !panning_ &&
        (activeTool_ == Tool3d::Move || activeTool_ == Tool3d::Rotate || activeTool_ == Tool3d::Scale)) {
        GizmoAxis newHover = pickGizmoAxis(e->pos());
        if (newHover != hoveredGizmoAxis_) {
            hoveredGizmoAxis_ = newHover;
            update();
        }
        if (hoveredGizmoAxis_ != GizmoAxis::None) {
            setCursor(Qt::OpenHandCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
    } else if (!dragging_ && hoveredGizmoAxis_ != GizmoAxis::None) {
        hoveredGizmoAxis_ = GizmoAxis::None;
        update();
    }

    if (dragging_ && dragObjectIndex_ >= 0 && scene_) {
        auto &obj = scene_->object(dragObjectIndex_);
        QPoint totalDelta = e->pos() - dragStartMouse_;

        auto axisDragAmount = [&](GizmoAxis axis) -> float {
            bool okOrigin = false;
            bool okEnd = false;
            QVector3D axisWorld = transformAxisVector(axis).normalized();
            QPointF sOrigin = projectWorldToScreen(dragStartPosition_, &okOrigin);
            QPointF sEnd = projectWorldToScreen(dragStartPosition_ + axisWorld * qMax(12.0f, cameraDist_ * 0.12f), &okEnd);
            if (!(okOrigin && okEnd)) return 0.0f;
            QPointF axisScreen = sEnd - sOrigin;
            float axisLen = std::sqrt(axisScreen.x() * axisScreen.x() + axisScreen.y() * axisScreen.y());
            if (axisLen < 1e-5f) return 0.0f;
            QPointF axisDir = axisScreen / axisLen;
            return QPointF::dotProduct(QPointF(totalDelta), axisDir);
        };

        if (activeTool_ == Tool3d::Move) {
            if (activeGizmoAxis_ != GizmoAxis::None) {
                QVector3D axisWorld = transformAxisVector(activeGizmoAxis_).normalized();
                float worldScale = cameraDist_ * 0.002f;
                obj.position = dragStartPosition_ + axisWorld * (axisDragAmount(activeGizmoAxis_) * worldScale);
            } else {
                float worldScale = cameraDist_ * 0.002f;
                float yawRad = qDegreesToRadians(cameraYaw_);
                float pitchRad = qDegreesToRadians(cameraPitch_);
                QVector3D right(-qSin(yawRad), qCos(yawRad), 0.0f);
                QVector3D forward(
                    -qCos(pitchRad) * qCos(yawRad),
                    -qCos(pitchRad) * qSin(yawRad),
                    -qSin(pitchRad)
                );
                QVector3D up = QVector3D::crossProduct(right, -forward).normalized();
                obj.position = dragStartPosition_
                             + right * (totalDelta.x() * worldScale)
                             - up * (totalDelta.y() * worldScale);
            }
        } else if (activeTool_ == Tool3d::Rotate) {
            if (activeGizmoAxis_ != GizmoAxis::None) {
                QVector3D axisWorld = transformAxisVector(activeGizmoAxis_).normalized();
                bool okCenter = false;
                QPointF center = projectWorldToScreen(dragStartPosition_, &okCenter);
                QPointF v0 = QPointF(dragStartMouse_) - center;
                QPointF v1 = QPointF(e->pos()) - center;
                float t = 0.0f;
                if (okCenter) {
                    const float l0 = std::sqrt(v0.x() * v0.x() + v0.y() * v0.y());
                    const float l1 = std::sqrt(v1.x() * v1.x() + v1.y() * v1.y());
                    if (l0 > 1e-4f && l1 > 1e-4f) {
                        const float cross = v0.x() * v1.y() - v0.y() * v1.x();
                        const float dot = v0.x() * v1.x() + v0.y() * v1.y();
                        t = -qRadiansToDegrees(std::atan2(cross, dot));
                    }
                }

                // Make drag direction consistent with camera-facing axis orientation.
                float yawRad = qDegreesToRadians(cameraYaw_);
                float pitchRad = qDegreesToRadians(cameraPitch_);
                QVector3D eye(
                    cameraDist_ * qCos(pitchRad) * qCos(yawRad) + cameraTarget_.x(),
                    cameraDist_ * qCos(pitchRad) * qSin(yawRad) + cameraTarget_.y(),
                    cameraDist_ * qSin(pitchRad) + cameraTarget_.z()
                );
                QVector3D cameraForward = (cameraTarget_ - eye).normalized();
                if (QVector3D::dotProduct(axisWorld, cameraForward) > 0.0f) {
                    t = -t;
                }

                // Apply rotation around world axis to avoid Euler-order drift.
                QQuaternion qStart = QQuaternion::fromEulerAngles(dragStartRotation_);
                QQuaternion qDelta = QQuaternion::fromAxisAndAngle(axisWorld, t);
                QQuaternion qNew = (qDelta * qStart).normalized();
                obj.rotation = qNew.toEulerAngles();
            } else {
                obj.rotation = dragStartRotation_ + QVector3D(
                    totalDelta.y() * 0.3f,
                    totalDelta.x() * 0.3f,
                    0.0f
                );
            }
        } else if (activeTool_ == Tool3d::Scale) {
            if (activeGizmoAxis_ != GizmoAxis::None) {
                float s = qMax(0.01f, 1.0f + axisDragAmount(activeGizmoAxis_) * 0.01f);
                obj.scaleFactors = dragStartScale_;
                if (activeGizmoAxis_ == GizmoAxis::X) obj.scaleFactors.setX(dragStartScale_.x() * s);
                if (activeGizmoAxis_ == GizmoAxis::Y) obj.scaleFactors.setY(dragStartScale_.y() * s);
                if (activeGizmoAxis_ == GizmoAxis::Z) obj.scaleFactors.setZ(dragStartScale_.z() * s);
            } else {
                float s = 1.0f + (totalDelta.x() - totalDelta.y()) * 0.01f;
                s = qMax(0.01f, s);
                obj.scaleFactors = dragStartScale_ * s;
            }
        }

        update();
    }

    if (orbiting_) {
        cameraYaw_ += delta.x() * 0.3f;
        cameraPitch_ = qBound(-89.0f, cameraPitch_ + delta.y() * 0.3f, 89.0f);
        targetYaw_ = cameraYaw_;
        targetPitch_ = cameraPitch_;
        emit cameraChanged();
        update();
    } else if (panning_) {
        float scale = cameraDist_ * 0.002f;
        float yawRad = qDegreesToRadians(cameraYaw_);
        float pitchRad = qDegreesToRadians(cameraPitch_);
        QVector3D right(-qSin(yawRad), qCos(yawRad), 0);
        QVector3D forward(
            -qCos(pitchRad) * qCos(yawRad),
            -qCos(pitchRad) * qSin(yawRad),
            -qSin(pitchRad)
        );
        QVector3D up = QVector3D::crossProduct(right, -forward).normalized();
        cameraTarget_ -= right * delta.x() * scale;
        cameraTarget_ += up * delta.y() * scale;
        targetCameraTarget_ = cameraTarget_;
        emit cameraChanged();
        update();
    }
}

void Canvas3dWidget::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::MiddleButton || e->button() == Qt::LeftButton) {
        orbiting_ = false;
        panning_ = false;
    }

    if (faceMode_ && e->button() == Qt::LeftButton && !dragging_) {
        handleFaceToolMouse(e, false, false, true);
    }

    if (dragging_ && dragObjectIndex_ >= 0 && scene_) {
        emit objectMoved(dragObjectIndex_, scene_->object(dragObjectIndex_).position);
        emit sceneModified();
    }
    dragging_ = false;
    dragObjectIndex_ = -1;
    activeGizmoAxis_ = GizmoAxis::None;

    if (activeTool_ == Tool3d::Extrude) setCursor(Qt::SizeVerCursor);
    else setCursor(Qt::ArrowCursor);
}

void Canvas3dWidget::wheelEvent(QWheelEvent *e) {
    float factor = e->angleDelta().y() > 0 ? 0.9f : 1.1f;
    cameraDist_ = qBound(1.0f, cameraDist_ * factor, 5000.0f);
    emit cameraChanged();
    update();
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
