// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_3d_widget.h"
#include "design_3d_timeline_helpers.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QFont>
#include <QFontMetrics>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QToolTip>
#include <QtMath>
#include <QQuaternion>
#include <cmath>
#include <limits>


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

QVector3D snapToPlaneAxis(const QVector3D &rawPoint,
                          const SketchPlane3d &plane,
                          const QVector3D &anchorPoint,
                          bool gridSnapEnabled,
                          float gridStep) {
    QVector3D axisX = plane.xAxis;
    QVector3D axisY = plane.yAxis;
    if (axisX.lengthSquared() < 1e-8f || axisY.lengthSquared() < 1e-8f) {
        return rawPoint;
    }

    axisX.normalize();
    axisY.normalize();
    const QVector3D delta = rawPoint - anchorPoint;
    const float dx = QVector3D::dotProduct(delta, axisX);
    const float dy = QVector3D::dotProduct(delta, axisY);
    auto snapScalar = [gridSnapEnabled, gridStep](float v) {
        if (!gridSnapEnabled || gridStep <= 1e-6f) return v;
        return std::round(v / gridStep) * gridStep;
    };
    if (qAbs(dx) >= qAbs(dy)) {
        return anchorPoint + axisX * snapScalar(dx);
    }
    return anchorPoint + axisY * snapScalar(dy);
}

QVector3D snapToPlaneGrid(const QVector3D &rawPoint,
                          const SketchPlane3d &plane,
                          const QVector3D &gridOrigin,
                          float gridStep) {
    QVector3D axisX = plane.xAxis;
    QVector3D axisY = plane.yAxis;
    if (axisX.lengthSquared() < 1e-8f || axisY.lengthSquared() < 1e-8f || gridStep <= 1e-6f) {
        return rawPoint;
    }

    axisX.normalize();
    axisY.normalize();
    const QVector3D delta = rawPoint - gridOrigin;
    const float dx = QVector3D::dotProduct(delta, axisX);
    const float dy = QVector3D::dotProduct(delta, axisY);
    const float sx = std::round(dx / gridStep) * gridStep;
    const float sy = std::round(dy / gridStep) * gridStep;
    return gridOrigin + axisX * sx + axisY * sy;
}

bool resolveSketchPlaneAxesForEntity(const Scene3dDocument *scene,
                                     int entityId,
                                     QVector3D *xAxisOut,
                                     QVector3D *yAxisOut) {
    if (!scene || !xAxisOut || !yAxisOut || entityId < 0) return false;
    const int planeId = scene->sketchPlaneIdForEntity(entityId);
    if (planeId < 0) return false;

    for (const auto &plane : scene->sketches().planes()) {
        if (plane.id != planeId) continue;
        QVector3D xAxis = plane.xAxis;
        QVector3D yAxis = plane.yAxis;
        if (xAxis.lengthSquared() < 1e-8f || yAxis.lengthSquared() < 1e-8f) return false;
        xAxis.normalize();
        yAxis.normalize();
        *xAxisOut = xAxis;
        *yAxisOut = yAxis;
        return true;
    }

    return false;
}

} // namespace

// ============================================================================
// Mouse Events — Blender-standard: MMB=orbit, Shift+MMB=pan, Alt+LMB fallback
// ============================================================================

void Canvas3dWidget::mousePressEvent(QMouseEvent *e) {
    lastMousePos_ = e->pos();

    // Sculpt mode intercept — LMB without Alt
    if (sculptMode_ && e->button() == Qt::LeftButton
        && !(e->modifiers() & Qt::AltModifier)) {
        handleSculptMouse(e, true, false, false);
        return;
    }

    if (e->button() == Qt::LeftButton) {
        // Mode pill click — cycle through modes
        if (modePillRect_.contains(e->pos())) {
            if (sculptMode_) {
                exitSculptMode();
                setActiveTool(Tool3d::Select);
            } else if (faceMode_) {
                exitFaceMode();
                // Enter sculpt mode if a single object is selected
                if (scene_ && scene_->selectedIndices().size() == 1) {
                    enterSculptMode();
                } else {
                    setActiveTool(Tool3d::Select);
                    if (scene_ && scene_->selectedIndices().size() > 1)
                        emit statusMessage(QStringLiteral("Select exactly 1 object for Sculpt Mode"));
                }
            } else {
                // Object mode — enter face mode if an object is selected
                if (scene_ && !scene_->selectedIndices().isEmpty()) {
                    enterFaceMode(scene_->selectedIndices().first());
                    setActiveTool(Tool3d::FaceSelect);
                }
            }
            e->accept();
            return;
        }
        const bool reverse = (e->modifiers() & Qt::ShiftModifier);
        if (axisLabelXRect_.contains(e->pos())) {
            if (reverse) {
                viewLeft();
            } else {
                viewRight();
            }
            e->accept();
            return;
        }
        if (axisLabelYRect_.contains(e->pos())) {
            if (reverse) {
                viewBack();
            } else {
                viewFront();
            }
            e->accept();
            return;
        }
        if (axisLabelZRect_.contains(e->pos())) {
            if (reverse) {
                viewBottom();
            } else {
                viewTop();
            }
            e->accept();
            return;
        }
    }

    if (e->button() == Qt::LeftButton && !faceMode_ && scene_ && sketchCanvasTool_ != SketchCanvasTool::None) {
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
                    QVector3D hitPoint = rayOrigin + rayDir * t;
                    if (sketchGridSnapEnabled_) {
                        hitPoint = snapToPlaneGrid(hitPoint, *activePlane, activePlane->origin, sketchGridSnapStepMm_);
                    }

                    if (sketchCanvasTool_ == SketchCanvasTool::Point) {
                        const int newEntityId = scene_->addSketchPointOnActivePlane(hitPoint);
                        if (newEntityId >= 0) {
                            QJsonObject detail;
                            detail[QStringLiteral("planeId")] = activePlaneId;
                            detail[QStringLiteral("entityId")] = newEntityId;
                            detail[QStringLiteral("x")] = hitPoint.x();
                            detail[QStringLiteral("y")] = hitPoint.y();
                            detail[QStringLiteral("z")] = hitPoint.z();
                            scene_->addFeature(QStringLiteral("sketch"),
                                               QStringLiteral("Sketch Point (Canvas Live)"),
                                               -1,
                                               QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                                               -1,
                                               {});
                            scene_->setSelectedSketchEntityId(newEntityId);
                            emit selectionChanged(scene_->selectedIndices());
                            emit sceneModified();
                            update();
                        }
                        e->accept();
                        return;
                    }

                    if (!sketchLinePlacementPending_) {
                        sketchLineStart_ = hitPoint;
                        sketchLinePreviewEnd_ = hitPoint;
                        sketchLinePreviewValid_ = true;
                        sketchLinePlacementPending_ = true;
                        update();
                        e->accept();
                        return;
                    }

                    const int newEntityId = scene_->addSketchLineOnActivePlane(sketchLineStart_, hitPoint);
                    if (newEntityId >= 0) {
                        QJsonObject detail;
                        detail[QStringLiteral("planeId")] = activePlaneId;
                        detail[QStringLiteral("entityId")] = newEntityId;
                        detail[QStringLiteral("ax")] = sketchLineStart_.x();
                        detail[QStringLiteral("ay")] = sketchLineStart_.y();
                        detail[QStringLiteral("az")] = sketchLineStart_.z();
                        detail[QStringLiteral("bx")] = hitPoint.x();
                        detail[QStringLiteral("by")] = hitPoint.y();
                        detail[QStringLiteral("bz")] = hitPoint.z();
                        scene_->addFeature(QStringLiteral("sketch"),
                                           QStringLiteral("Sketch Line (Canvas Live)"),
                                           -1,
                                           QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                                           -1,
                                           {});
                        scene_->setSelectedSketchEntityId(newEntityId);
                        emit selectionChanged(scene_->selectedIndices());
                        emit sceneModified();

                        sketchLineStart_ = hitPoint;
                        sketchLinePreviewEnd_ = hitPoint;
                        sketchLinePreviewValid_ = true;
                        sketchLinePlacementPending_ = true;
                        update();
                    }

                    e->accept();
                    return;
                }
            }
        }
    }

    if (e->button() == Qt::LeftButton && !faceMode_ && scene_ && sketchDimEntityId_ >= 0
        && (sketchLengthBadgeRect_.contains(e->pos()) || sketchAngleBadgeRect_.contains(e->pos()))) {
        const int entityId = scene_->selectedSketchEntityId();
        const auto *entity = scene_->sketchEntityById(entityId);
        if (entity && entity->type == SketchEntityType3d::Line && entityId == sketchDimEntityId_) {
            QVector3D xAxis;
            QVector3D yAxis;
            if (resolveSketchPlaneAxesForEntity(scene_, entityId, &xAxis, &yAxis)) {
                const QVector3D d = entity->b - entity->a;
                const double currentDx = QVector3D::dotProduct(d, xAxis);
                const double currentDy = QVector3D::dotProduct(d, yAxis);
                const double currentLength = std::sqrt(currentDx * currentDx + currentDy * currentDy);
                const double currentAngleDeg = qRadiansToDegrees(std::atan2(currentDy, currentDx));

                bool ok = false;
                const bool editLength = sketchLengthBadgeRect_.contains(e->pos());
                const double newValue = QInputDialog::getDouble(
                    this,
                    editLength ? QStringLiteral("Edit Sketch Line Length") : QStringLiteral("Edit Sketch Line Angle"),
                    editLength ? QStringLiteral("Length (mm)") : QStringLiteral("Angle (deg)"),
                    editLength ? currentLength : currentAngleDeg,
                    editLength ? 0.001 : -360.0,
                    editLength ? 999999.0 : 360.0,
                    editLength ? 3 : 2,
                    &ok);

                if (ok) {
                    const double targetLength = editLength ? newValue : currentLength;
                    const double targetAngleDeg = editLength ? currentAngleDeg : newValue;
                    const float angleRad = qDegreesToRadians(float(targetAngleDeg));
                    QVector3D dir = xAxis * std::cos(double(angleRad)) + yAxis * std::sin(double(angleRad));
                    if (dir.lengthSquared() > 1e-8f && targetLength > 1e-6) {
                        dir.normalize();
                        const QVector3D a = entity->a;
                        const QVector3D b = a + dir * float(targetLength);
                        if (scene_->setSketchEntityEndpoints(entityId, a, b)) {
                            QJsonObject detail;
                            detail[QStringLiteral("entityId")] = entityId;
                            detail[QStringLiteral("length")] = targetLength;
                            detail[QStringLiteral("angleDeg")] = targetAngleDeg;
                            detail[QStringLiteral("ax")] = a.x();
                            detail[QStringLiteral("ay")] = a.y();
                            detail[QStringLiteral("az")] = a.z();
                            detail[QStringLiteral("bx")] = b.x();
                            detail[QStringLiteral("by")] = b.y();
                            detail[QStringLiteral("bz")] = b.z();
                            scene_->addFeature(QStringLiteral("sketch"),
                                               editLength
                                                   ? QStringLiteral("Edit Sketch Line Length (Canvas)")
                                                   : QStringLiteral("Edit Sketch Line Angle (Canvas)"),
                                               -1,
                                               QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                                               -1,
                                               {});
                            emit sceneModified();
                            update();
                        }
                    }
                }

                e->accept();
                return;
            }
        }
    }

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
        emit selectionChanged(scene_->selectedIndices());

        if (hitEntityId >= 0) {
            const auto *entity = scene_->sketchEntityById(hitEntityId);
            if (entity && entity->type == SketchEntityType3d::Point) {
                sketchEntityDragging_ = true;
                sketchEntityDragMoved_ = false;
                sketchEntityDragEntityId_ = hitEntityId;
                sketchEntityDragEndpoint_ = -1;
                sketchEntityDragStart_ = entity->a;
                sketchEntityDragAnchor_ = entity->a;
            } else if (entity && entity->type == SketchEntityType3d::Line) {
                bool okA = false;
                bool okB = false;
                const QPointF aScreen = projectWorldToScreen(entity->a, &okA);
                const QPointF bScreen = projectWorldToScreen(entity->b, &okB);
                if (okA && okB) {
                    const QPointF mousePos = e->pos();
                    const QPointF da = aScreen - mousePos;
                    const QPointF db = bScreen - mousePos;
                    const float distA = std::sqrt(float(da.x() * da.x() + da.y() * da.y()));
                    const float distB = std::sqrt(float(db.x() * db.x() + db.y() * db.y()));
                    const float endpointPickRadius = 16.0f;
                    if (distA <= endpointPickRadius || distB <= endpointPickRadius) {
                        const bool dragA = distA <= distB;
                        sketchEntityDragging_ = true;
                        sketchEntityDragMoved_ = false;
                        sketchEntityDragEntityId_ = hitEntityId;
                        sketchEntityDragEndpoint_ = dragA ? 0 : 1;
                        sketchEntityDragStart_ = dragA ? entity->a : entity->b;
                        sketchEntityDragAnchor_ = dragA ? entity->b : entity->a;
                    }
                }
            }
        }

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

    // ── Measure tool (two-point distance) ──
    if (activeTool_ == Tool3d::Measure && e->button() == Qt::LeftButton && scene_) {
        QVector3D rayOrigin;
        QVector3D rayDir = screenToRay(e->pos(), rayOrigin);

        // Try to hit a mesh surface
        float bestT = 1e9f;
        bool hitSurface = false;
        QVector3D hitPoint;

        for (int i = 0; i < scene_->objectCount(); ++i) {
            const auto &obj = scene_->object(i);
            if (!obj.visible || !obj.transformedMesh.isValid()) continue;

            QMatrix4x4 model;
            model.translate(obj.position);
            model.rotate(obj.rotation.x(), 1, 0, 0);
            model.rotate(obj.rotation.y(), 0, 1, 0);
            model.rotate(obj.rotation.z(), 0, 0, 1);
            model.scale(obj.scaleFactors);
            QMatrix4x4 inv = model.inverted();
            QVector3D localOrig = inv.map(rayOrigin);
            QVector3D localDir = (inv.mapVector(rayDir)).normalized();

            const auto &mesh = obj.transformedMesh;
            for (int t = 0; t < mesh.indices.size(); t += 3) {
                const QVector3D &v0 = mesh.vertices[mesh.indices[t]];
                const QVector3D &v1 = mesh.vertices[mesh.indices[t+1]];
                const QVector3D &v2 = mesh.vertices[mesh.indices[t+2]];

                // Moller-Trumbore intersection
                QVector3D edge1 = v1 - v0, edge2 = v2 - v0;
                QVector3D h = QVector3D::crossProduct(localDir, edge2);
                float a = QVector3D::dotProduct(edge1, h);
                if (qAbs(a) < 1e-7f) continue;
                float f = 1.0f / a;
                QVector3D s = localOrig - v0;
                float u = f * QVector3D::dotProduct(s, h);
                if (u < 0.0f || u > 1.0f) continue;
                QVector3D q = QVector3D::crossProduct(s, edge1);
                float v = f * QVector3D::dotProduct(localDir, q);
                if (v < 0.0f || u + v > 1.0f) continue;
                float tt = f * QVector3D::dotProduct(edge2, q);
                if (tt > 0.001f && tt < bestT) {
                    bestT = tt;
                    hitPoint = model.map(localOrig + localDir * tt);
                    hitSurface = true;
                }
            }
        }

        if (hitSurface) {
            if (!measurePointASet_) {
                measurePointA_ = hitPoint;
                measurePointASet_ = true;
                measurePointBSet_ = false;
                emit statusMessage(QStringLiteral("Measure: first point set. Click second point."));
            } else {
                measurePointB_ = hitPoint;
                measurePointBSet_ = true;
                float dist = (measurePointB_ - measurePointA_).length();
                emit statusMessage(QStringLiteral("Distance: %1 mm").arg(dist, 0, 'f', 2));
            }
            update();
        }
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

    // Mode pill hover cursor
    if (!modePillRect_.isNull() && modePillRect_.contains(e->pos())) {
        setCursor(Qt::PointingHandCursor);
        QToolTip::showText(e->globalPosition().toPoint(),
            QStringLiteral("Click to cycle modes (Object → Edit → Sculpt)"), this);
    } else if (cursor().shape() == Qt::PointingHandCursor && !dragging_ && !orbiting_ && !panning_) {
        // Only reset if we set it for the mode pill (avoid overriding tool cursors)
        // Check if we're not hovering other interactive elements
        if (!sketchLengthBadgeRect_.contains(e->pos()) && !sketchAngleBadgeRect_.contains(e->pos()))
            unsetCursor();
    }

    // Sculpt mode stroke
    if (sculptMode_) {
        // Always track mouse for brush cursor preview; also handle active stroke
        handleSculptMouse(e, false, sculptStrokeActive_, false);
        if (sculptStrokeActive_) return;
    }

    if (!dragging_ && !orbiting_ && !panning_ && !sketchEntityDragging_ && !faceMode_ && scene_ && sketchDimEntityId_ >= 0) {
        const bool hoverLength = sketchLengthBadgeRect_.contains(e->pos());
        const bool hoverAngle = sketchAngleBadgeRect_.contains(e->pos());
        if (hoverLength || hoverAngle) {
            setCursor(Qt::PointingHandCursor);
            const QString tip = hoverLength
                ? QStringLiteral("Click to edit line length")
                : QStringLiteral("Click to edit line angle");
            QToolTip::showText(e->globalPosition().toPoint(), tip, this);
            update();
            return;
        }
        QToolTip::hideText();
    }

    if (faceMode_ && !orbiting_ && !panning_) {
        handleFaceToolMouse(e, false, true, false);
    }

    if (sketchEntityDragging_ && scene_ && sketchEntityDragEntityId_ >= 0) {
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
                    QVector3D hitPoint = rayOrigin + rayDir * t;
                    QVector3D endA = hitPoint;
                    QVector3D endB = hitPoint;
                    if (sketchEntityDragEndpoint_ >= 0) {
                        if (sketchAxisSnapEnabled_) {
                            hitPoint = snapToPlaneAxis(hitPoint,
                                                       *activePlane,
                                                       sketchEntityDragAnchor_,
                                                       sketchGridSnapEnabled_,
                                                       sketchGridSnapStepMm_);
                        } else if (sketchGridSnapEnabled_) {
                            hitPoint = snapToPlaneGrid(hitPoint,
                                                       *activePlane,
                                                       sketchEntityDragAnchor_,
                                                       sketchGridSnapStepMm_);
                        }
                        if (sketchEntityDragEndpoint_ == 0) {
                            endA = hitPoint;
                            endB = sketchEntityDragAnchor_;
                        } else {
                            endA = sketchEntityDragAnchor_;
                            endB = hitPoint;
                        }
                    } else if (sketchGridSnapEnabled_) {
                        hitPoint = snapToPlaneGrid(hitPoint,
                                                   *activePlane,
                                                   activePlane->origin,
                                                   sketchGridSnapStepMm_);
                        endA = hitPoint;
                        endB = hitPoint;
                    }

                    if (scene_->setSketchEntityEndpoints(sketchEntityDragEntityId_, endA, endB)) {
                        const float movedDist = (hitPoint - sketchEntityDragStart_).length();
                        if (movedDist > 1e-3f) sketchEntityDragMoved_ = true;
                        update();
                    }
                }
            }
        }
        return;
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

    // Object hover tracking for hover outline (object mode only)
    if (!faceMode_ && !sculptMode_ && !dragging_ && !orbiting_ && !panning_) {
        int newHover = pickObject(e->pos());
        if (newHover != hoveredObjectIndex_) {
            hoveredObjectIndex_ = newHover;
            update();
        }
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

            if (snap3dModes_ != 0) {
                obj.position = snapPosition(obj.position);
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

                if (snap3dModes_ & static_cast<int>(Snap3dMode::Grid)) {
                    t = std::round(t / 5.0f) * 5.0f;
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
                if (snap3dModes_ & static_cast<int>(Snap3dMode::Grid)) {
                    obj.rotation.setX(std::round(obj.rotation.x() / 5.0f) * 5.0f);
                    obj.rotation.setY(std::round(obj.rotation.y() / 5.0f) * 5.0f);
                    obj.rotation.setZ(std::round(obj.rotation.z() / 5.0f) * 5.0f);
                }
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

            if (snap3dModes_ & static_cast<int>(Snap3dMode::Grid)) {
                auto snapScale = [](float v) {
                    return qMax(0.01f, std::round(v / 0.1f) * 0.1f);
                };
                obj.scaleFactors.setX(snapScale(obj.scaleFactors.x()));
                obj.scaleFactors.setY(snapScale(obj.scaleFactors.y()));
                obj.scaleFactors.setZ(snapScale(obj.scaleFactors.z()));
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
    // Sculpt mode end stroke
    if (sculptMode_ && e->button() == Qt::LeftButton) {
        handleSculptMouse(e, false, false, true);
    }

    if (e->button() == Qt::MiddleButton || e->button() == Qt::LeftButton) {
        orbiting_ = false;
        panning_ = false;
    }

    if (faceMode_ && e->button() == Qt::LeftButton && !dragging_) {
        handleFaceToolMouse(e, false, false, true);
    }

    if (dragging_ && dragObjectIndex_ >= 0 && scene_) {
        // Record a transform feature so applyTimelineToScene() preserves
        // the new position instead of snapping back to the creation origin.
        const auto &obj = scene_->object(dragObjectIndex_);
        const QString detailJson =
            design_3d_timeline_helpers::transformFeatureDetailJson(obj);
        scene_->addFeature(QStringLiteral("transform"),
                           QStringLiteral("Move %1").arg(obj.name),
                           dragObjectIndex_, detailJson, obj.objectId, {});
        emit objectMoved(dragObjectIndex_, obj.position);
        emit sceneModified();
    }

    if (sketchEntityDragging_ && scene_ && sketchEntityDragEntityId_ >= 0) {
        if (sketchEntityDragMoved_) {
            const auto *entity = scene_->sketchEntityById(sketchEntityDragEntityId_);
            if (entity) {
                QJsonObject detail;
                detail[QStringLiteral("entityId")] = sketchEntityDragEntityId_;
                if (sketchEntityDragEndpoint_ < 0 || entity->type == SketchEntityType3d::Point) {
                    detail[QStringLiteral("fromX")] = sketchEntityDragStart_.x();
                    detail[QStringLiteral("fromY")] = sketchEntityDragStart_.y();
                    detail[QStringLiteral("fromZ")] = sketchEntityDragStart_.z();
                    detail[QStringLiteral("x")] = entity->a.x();
                    detail[QStringLiteral("y")] = entity->a.y();
                    detail[QStringLiteral("z")] = entity->a.z();
                } else {
                    detail[QStringLiteral("endpoint")] = sketchEntityDragEndpoint_;
                    detail[QStringLiteral("fromX")] = sketchEntityDragStart_.x();
                    detail[QStringLiteral("fromY")] = sketchEntityDragStart_.y();
                    detail[QStringLiteral("fromZ")] = sketchEntityDragStart_.z();
                    detail[QStringLiteral("ax")] = entity->a.x();
                    detail[QStringLiteral("ay")] = entity->a.y();
                    detail[QStringLiteral("az")] = entity->a.z();
                    detail[QStringLiteral("bx")] = entity->b.x();
                    detail[QStringLiteral("by")] = entity->b.y();
                    detail[QStringLiteral("bz")] = entity->b.z();
                    detail[QStringLiteral("snapAxis")] = sketchAxisSnapEnabled_;
                }
                scene_->addFeature(QStringLiteral("sketch"),
                                   (sketchEntityDragEndpoint_ < 0 || entity->type == SketchEntityType3d::Point)
                                       ? QStringLiteral("Move Sketch Point")
                                       : QStringLiteral("Move Sketch Line Endpoint"),
                                   -1,
                                   QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)), -1, {});
                emit sceneModified();
            }
        }
    }

    sketchEntityDragging_ = false;
    sketchEntityDragMoved_ = false;
    sketchEntityDragEntityId_ = -1;
    sketchEntityDragEndpoint_ = -1;

    dragging_ = false;
    dragObjectIndex_ = -1;
    activeGizmoAxis_ = GizmoAxis::None;

    if (activeTool_ == Tool3d::Extrude || activeTool_ == Tool3d::Bevel) setCursor(Qt::SizeVerCursor);
    else if (activeTool_ == Tool3d::Knife || activeTool_ == Tool3d::LoopCut) setCursor(Qt::CrossCursor);
    else setCursor(Qt::ArrowCursor);
}

void Canvas3dWidget::wheelEvent(QWheelEvent *e) {
    // Interactive loop cut: scroll to adjust position, Ctrl+scroll for cut count
    if (loopCutPreviewing_ && faceMode_) {
        const float delta = (e->angleDelta().y() > 0) ? 0.05f : -0.05f;
        if (e->modifiers() & Qt::ControlModifier) {
            // Ctrl+scroll: add/remove cuts
            loopCutCount_ = qBound(1, loopCutCount_ + (delta > 0 ? 1 : -1), 10);
        } else {
            // Scroll: slide position
            loopCutPosition_ = qBound(0.05f, loopCutPosition_ + delta, 0.95f);
        }
        // Re-apply preview
        editMesh_ = loopCutBaseMesh_;
        if (loopCutCount_ == 1) {
            editMesh_.loopCut(loopCutEdge_, loopCutPosition_);
        } else {
            // Multiple evenly-spaced cuts (apply in reverse so edge indices stay valid)
            editMesh_ = loopCutBaseMesh_;
            for (int i = loopCutCount_ - 1; i >= 0; --i) {
                float t = float(i + 1) / float(loopCutCount_ + 1);
                editMesh_.loopCut(loopCutEdge_, t);
            }
        }
        emit statusMessage(QStringLiteral("Loop Cut: pos=%1  cuts=%2")
            .arg(QString::number(loopCutPosition_, 'f', 2))
            .arg(loopCutCount_));
        update();
        e->accept();
        return;
    }

    float factor = e->angleDelta().y() > 0 ? 0.9f : 1.1f;
    cameraDist_ = qBound(1.0f, cameraDist_ * factor, 5000.0f);
    emit cameraChanged();
    update();
}

} // namespace laserapp

