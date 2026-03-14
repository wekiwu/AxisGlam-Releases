// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_3d_widget.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QAction>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QTimer>


namespace laserapp {

// ============================================================================
// Object Picking (ray-AABB intersection)
// ============================================================================

int Canvas3dWidget::pickObject(const QPoint &screenPos) const {
    if (!scene_) return -1;

    // Convert screen to NDC
    float x = (2.0f * screenPos.x() / width()) - 1.0f;
    float y = 1.0f - (2.0f * screenPos.y() / height());

    QMatrix4x4 invVP = (projectionMatrix() * viewMatrix()).inverted();
    QVector3D nearPt = invVP.map(QVector3D(x, y, -1.0f));
    QVector3D farPt  = invVP.map(QVector3D(x, y,  1.0f));
    QVector3D rayDir = (farPt - nearPt).normalized();
    QVector3D rayOrig = nearPt;

    int bestIdx = -1;
    float bestT = std::numeric_limits<float>::max();

    for (int i = 0; i < scene_->objectCount(); ++i) {
        const auto &obj = scene_->object(i);
        if (!obj.visible || obj.locked) continue;
        const auto &mesh = obj.originalMesh;
        if (!mesh.isValid()) continue;

        // Compute AABB in world space
        QMatrix4x4 model;
        model.translate(obj.position);
        model.rotate(obj.rotation.x(), 1, 0, 0);
        model.rotate(obj.rotation.y(), 0, 1, 0);
        model.rotate(obj.rotation.z(), 0, 0, 1);
        model.scale(obj.scaleFactors);

        QVector3D mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
        for (const auto &v : mesh.vertices) {
            QVector3D w = model.map(v);
            mn.setX(qMin(mn.x(), w.x()));
            mn.setY(qMin(mn.y(), w.y()));
            mn.setZ(qMin(mn.z(), w.z()));
            mx.setX(qMax(mx.x(), w.x()));
            mx.setY(qMax(mx.y(), w.y()));
            mx.setZ(qMax(mx.z(), w.z()));
        }

        // Ray-AABB intersection (slab method)
        float tmin = -1e30f, tmax = 1e30f;
        for (int axis = 0; axis < 3; ++axis) {
            float orig = (axis == 0) ? rayOrig.x() : (axis == 1) ? rayOrig.y() : rayOrig.z();
            float dir  = (axis == 0) ? rayDir.x()  : (axis == 1) ? rayDir.y()  : rayDir.z();
            float lo   = (axis == 0) ? mn.x() : (axis == 1) ? mn.y() : mn.z();
            float hi   = (axis == 0) ? mx.x() : (axis == 1) ? mx.y() : mx.z();

            if (qAbs(dir) < 1e-8f) {
                if (orig < lo || orig > hi) { tmin = 1e30f; break; }
            } else {
                float t1 = (lo - orig) / dir;
                float t2 = (hi - orig) / dir;
                if (t1 > t2) std::swap(t1, t2);
                tmin = qMax(tmin, t1);
                tmax = qMin(tmax, t2);
                if (tmin > tmax) { tmin = 1e30f; break; }
            }
        }

        if (tmin < bestT && tmin > 0.0f) {
            bestT = tmin;
            bestIdx = i;
        }
    }

    return bestIdx;
}

// Mouse navigation handlers are implemented in canvas_3d_navigation.cpp.



// ============================================================================
// Face Highlighting (overlay for face mode)
// ============================================================================

void Canvas3dWidget::drawFaceHighlights(const QMatrix4x4 &vp, const QVector3D &eyePos) {
    if (!faceMode_ || !meshShader_ || faceEditObjectIndex_ < 0 || !scene_) return;

    rebuildFaceBuffers();
    if (faceIndexCount_ <= 0 || !faceVbo_.isCreated() || !faceIbo_.isCreated()) return;

    const auto &obj = scene_->object(faceEditObjectIndex_);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 mvp = vp * model;

    glDepthFunc(GL_LEQUAL);

    meshShader_->bind();
    meshShader_->setUniformValue("uMVP", mvp);
    meshShader_->setUniformValue("uModel", model);
    meshShader_->setUniformValue("uLightDir", QVector3D(0.5f, 0.3f, 0.8f).normalized());
    meshShader_->setUniformValue("uViewPos", eyePos);

    QColor c = (hoveredFace_ >= 0 && !editMesh_.isFaceSelected(hoveredFace_))
                ? faceModeHoverColor_ : faceModeSelectedColor_;
    meshShader_->setUniformValue("uColor",
        QVector4D(c.redF(), c.greenF(), c.blueF(), c.alphaF()));

    faceVbo_.bind();
    meshShader_->enableAttributeArray("aPos");
    meshShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 6 * sizeof(float));
    meshShader_->enableAttributeArray("aNormal");
    meshShader_->setAttributeBuffer("aNormal", GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

    faceIbo_.bind();
    glDrawElements(GL_TRIANGLES, faceIndexCount_, GL_UNSIGNED_INT, nullptr);

    faceIbo_.release();
    faceVbo_.release();

    meshShader_->release();
    glDepthFunc(GL_LESS);
}

// ============================================================================
// Face Buffer Rebuild
// ============================================================================

void Canvas3dWidget::rebuildFaceBuffers() {
    faceIndexCount_ = 0;
    if (!faceMode_ || faceEditObjectIndex_ < 0) {
        if (faceVbo_.isCreated()) faceVbo_.destroy();
        if (faceIbo_.isCreated()) faceIbo_.destroy();
        return;
    }

    QVector<float> vData;
    QVector<unsigned int> iData;

    for (int fi = 0; fi < editMesh_.faceCount(); ++fi) {
        const bool sel = editMesh_.isFaceSelected(fi);
        const bool hov = (fi == hoveredFace_);
        if (!sel && !hov) continue;

        auto fv = editMesh_.faceVertices(fi);
        if (fv.size() < 3) continue;

        const QVector3D n = editMesh_.faceNormal(fi);
        for (int i = 1; i < fv.size() - 1; ++i) {
            const unsigned int base = static_cast<unsigned int>(vData.size() / 6);
            auto emitVert = [&](const QVector3D &v) {
                const QVector3D offset = v + n * 0.05f;
                vData << offset.x() << offset.y() << offset.z()
                      << n.x() << n.y() << n.z();
            };
            emitVert(fv[0]);
            emitVert(fv[i]);
            emitVert(fv[i + 1]);
            iData << base << base + 1 << base + 2;
        }
    }

    if (iData.isEmpty()) {
        if (faceVbo_.isCreated()) faceVbo_.destroy();
        if (faceIbo_.isCreated()) faceIbo_.destroy();
        return;
    }

    if (!faceVbo_.isCreated()) faceVbo_.create();
    if (!faceIbo_.isCreated()) faceIbo_.create();

    faceVbo_.bind();
    faceVbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    faceVbo_.allocate(vData.constData(), vData.size() * int(sizeof(float)));
    faceVbo_.release();

    faceIbo_.bind();
    faceIbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    faceIbo_.allocate(iData.constData(), iData.size() * int(sizeof(unsigned int)));
    faceIbo_.release();

    faceIndexCount_ = iData.size();
}

// ============================================================================
// Screen-to-Ray Conversion
// ============================================================================

QVector3D Canvas3dWidget::screenToRay(const QPoint &screenPos, QVector3D &outOrigin) const {
    float x = (2.0f * screenPos.x() / width()) - 1.0f;
    float y = 1.0f - (2.0f * screenPos.y() / height());

    QMatrix4x4 invVP = (projectionMatrix() * viewMatrix()).inverted();
    QVector3D nearPt = invVP.map(QVector3D(x, y, -1.0f));
    QVector3D farPt  = invVP.map(QVector3D(x, y,  1.0f));
    outOrigin = nearPt;
    return (farPt - nearPt).normalized();
}

// ============================================================================
// Face Picking
// ============================================================================

int Canvas3dWidget::pickFaceAtScreen(const QPoint &screenPos) const {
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

    return editMesh_.pickFace(localOrig, localDir);
}

// ============================================================================
// Face Tool Mouse Handling
// ============================================================================

void Canvas3dWidget::handleFaceToolMouse(QMouseEvent *e, bool press, bool move, bool release) {
    if (!faceMode_) return;

    if (activeTool_ == Tool3d::FaceSelect || activeTool_ == Tool3d::Extrude ||
        activeTool_ == Tool3d::Inset) {

        if (move && !extruding_ && !insetting_) {
            int face = pickFaceAtScreen(e->pos());
            if (face != hoveredFace_) {
                hoveredFace_ = face;
                update();
            }
        }

        if (press && e->button() == Qt::LeftButton) {
            int face = pickFaceAtScreen(e->pos());
            if (face >= 0) {
                bool ctrl = e->modifiers() & Qt::ControlModifier;
                bool shift = e->modifiers() & Qt::ShiftModifier;
                bool additive = ctrl || shift;
                if (additive) {
                    editMesh_.selectFace(face, !editMesh_.isFaceSelected(face));
                } else {
                    if ((activeTool_ == Tool3d::Extrude || activeTool_ == Tool3d::Inset) &&
                        editMesh_.isFaceSelected(face) &&
                        editMesh_.selectedFaces().size() > 1) {
                        // Keep current multi-selection when starting a drag
                        // from an already selected face.
                    } else {
                        editMesh_.clearFaceSelection();
                        editMesh_.selectFace(face, true);
                    }
                }
                emit faceSelectionChanged(editMesh_.selectedFaces());
                update();

                if (activeTool_ == Tool3d::Extrude) {
                    if (!additive && editMesh_.selectedFaces().size() == 1) {
                        const QList<int> coplanarFaces = editMesh_.connectedCoplanarFaces(face);
                        if (coplanarFaces.size() > 1) {
                            editMesh_.clearFaceSelection();
                            for (int coplanarFace : coplanarFaces) {
                                editMesh_.selectFace(coplanarFace, true);
                            }
                            emit faceSelectionChanged(editMesh_.selectedFaces());
                            update();
                        }
                    }

                    extrudeBaseSelection_ = editMesh_.selectedFaces();
                    if (extrudeBaseSelection_.isEmpty()) {
                        extrudeBaseSelection_.append(face);
                        editMesh_.selectFace(face, true);
                    }
                    extrudeBaseMesh_ = editMesh_;
                    extruding_ = true;
                    extrudeStartPos_ = e->pos();
                    extrudeAccum_ = 0.0f;
                    numericInputBuffer_.clear();
                }

                // Interactive inset: begin drag
                if (activeTool_ == Tool3d::Inset && editMesh_.isFaceSelected(face)) {
                    insetBaseFace_ = face;
                    insetBaseMesh_ = editMesh_;
                    insetting_ = true;
                    insetStartPos_ = e->pos();
                    insetAccum_ = 0.0f;
                    numericInputBuffer_.clear();
                }
            } else if (!e->modifiers().testFlag(Qt::ControlModifier)
                    && !e->modifiers().testFlag(Qt::ShiftModifier)) {
                editMesh_.clearFaceSelection();
                emit faceSelectionChanged({});
                update();
            }
        }

        if (move && extruding_) {
            float dy = (extrudeStartPos_.y() - e->pos().y()) * 0.1f;
            float newAccum = dy;
            if (std::fabs(newAccum - extrudeAccum_) > 0.01f) {
                if (!extrudeBaseSelection_.isEmpty()) {
                    editMesh_ = extrudeBaseMesh_;
                    editMesh_.extrudeFaces(extrudeBaseSelection_, newAccum);
                    extrudeAccum_ = newAccum;
                    update();
                }
            }
        }

        // Interactive inset: drag to adjust amount
        if (move && insetting_) {
            float dy = (e->pos().y() - insetStartPos_.y()) * 0.05f;
            float newAccum = qMax(0.0f, dy);
            if (std::fabs(newAccum - insetAccum_) > 0.01f) {
                editMesh_ = insetBaseMesh_;
                if (newAccum > 0.01f) {
                    editMesh_.insetFace(insetBaseFace_, newAccum);
                }
                insetAccum_ = newAccum;
                update();
            }
        }

        if (release && e->button() == Qt::LeftButton && extruding_) {
            extruding_ = false;
            if (std::fabs(extrudeAccum_) > 0.01f) {
                commitFaceEdits();
                emit statusMessage(QString::fromUtf8("Extruded %1 face(s) by %2")
                                   .arg(extrudeBaseSelection_.size())
                                   .arg(extrudeAccum_, 0, 'f', 2));
            } else {
                editMesh_ = extrudeBaseMesh_;
            }
            extrudeBaseSelection_.clear();
        }

        // Interactive inset: release
        if (release && e->button() == Qt::LeftButton && insetting_) {
            insetting_ = false;
            if (insetAccum_ > 0.01f) {
                commitFaceEdits();
                emit statusMessage(QString::fromUtf8("Inset by %1").arg(insetAccum_, 0, 'f', 2));
            } else {
                editMesh_ = insetBaseMesh_;
            }
        }
    }

    // ── Subdivide Tool ──
    if (activeTool_ == Tool3d::Knife) {
        if (move) {
            int face = pickFaceAtScreen(e->pos());
            if (face != hoveredFace_) {
                hoveredFace_ = face;
                update();
            }
        }

        if (press && e->button() == Qt::LeftButton) {
            int face = pickFaceAtScreen(e->pos());
            if (face >= 0) {
                editMesh_.subdivideFace(face);
                commitFaceEdits();
                emit statusMessage(QStringLiteral("Face subdivided"));
            } else {
                emit statusMessage(QStringLiteral("No face under cursor"));
            }
        }
    }

    if (activeTool_ == Tool3d::LoopCut && press && e->button() == Qt::LeftButton) {
        if (loopCutPreviewing_) {
            // Confirm the loop cut
            commitFaceEdits();
            loopCutPreviewing_ = false;
            loopCutEdge_ = -1;
            emit statusMessage(QStringLiteral("Loop cut confirmed"));
        } else {
            // Pick edge and enter preview mode
            QVector3D rayOrig;
            QVector3D rayDir = screenToRay(e->pos(), rayOrig);

            const auto &obj = scene_->object(faceEditObjectIndex_);
            QMatrix4x4 model;
            model.translate(obj.position);
            model.rotate(obj.rotation.x(), 1, 0, 0);
            model.rotate(obj.rotation.y(), 0, 1, 0);
            model.rotate(obj.rotation.z(), 0, 0, 1);
            model.scale(obj.scaleFactors);
            QMatrix4x4 invModel = model.inverted();

            QVector3D localOrig = invModel.map(rayOrig);
            QVector4D dirW = invModel * QVector4D(rayDir, 0.0f);
            QVector3D localDir = QVector3D(dirW.x(), dirW.y(), dirW.z()).normalized();

            int edge = editMesh_.pickEdge(localOrig, localDir);
            if (edge >= 0) {
                loopCutBaseMesh_ = editMesh_;
                loopCutEdge_ = edge;
                loopCutPosition_ = 0.5f;
                loopCutCount_ = 1;
                loopCutPreviewing_ = true;
                // Apply initial preview
                editMesh_ = loopCutBaseMesh_;
                editMesh_.loopCut(loopCutEdge_, loopCutPosition_);
                emit statusMessage(QStringLiteral("Loop Cut: Scroll to slide, Scroll+Ctrl for count, LMB to confirm, Esc to cancel"));
                update();
            }
        }
    }

    // ── Bevel Tool (interactive drag) ──
    if (activeTool_ == Tool3d::Bevel) {
        if (press && e->button() == Qt::LeftButton) {
            QList<int> sel = editMesh_.selectedFaces();
            if (!sel.isEmpty()) {
                bevelBaseSelection_ = sel;
                bevelBaseMesh_ = editMesh_;
                beveling_ = true;
                bevelStartPos_ = e->pos();
                bevelAccum_ = 0.0f;
                numericInputBuffer_.clear();
            } else {
                emit statusMessage(QStringLiteral("No faces selected for bevel"));
            }
        }
        if (move && beveling_) {
            float dy = (bevelStartPos_.y() - e->pos().y()) * 0.05f;
            float newAccum = qMax(0.0f, dy);
            if (std::fabs(newAccum - bevelAccum_) > 0.005f) {
                editMesh_ = bevelBaseMesh_;
                if (newAccum > 0.01f) {
                    editMesh_.bevelFaces(bevelBaseSelection_, newAccum);
                }
                bevelAccum_ = newAccum;
                update();
            }
        }
        if (release && e->button() == Qt::LeftButton && beveling_) {
            beveling_ = false;
            if (bevelAccum_ > 0.01f) {
                commitFaceEdits();
                emit statusMessage(QString::fromUtf8("Beveled %1 face(s) by %2")
                                   .arg(bevelBaseSelection_.size())
                                   .arg(bevelAccum_, 0, 'f', 2));
            } else {
                editMesh_ = bevelBaseMesh_;
            }
            bevelBaseSelection_.clear();
        }
    }

    // ── Vertex Select ──
    if (activeTool_ == Tool3d::VertexSelect) {
        if (move) {
            int vert = pickVertexAtScreen(e->pos());
            if (vert != hoveredVertex_) {
                hoveredVertex_ = vert;
                update();
            }
        }
        if (press && e->button() == Qt::LeftButton) {
            // Start box select or pick single vertex
            if (!boxSelecting_) {
                int vert = pickVertexAtScreen(e->pos());
                if (vert >= 0) {
                    bool ctrl = e->modifiers() & Qt::ControlModifier;
                    bool shift = e->modifiers() & Qt::ShiftModifier;
                    if (ctrl || shift) {
                        editMesh_.selectVertex(vert, !editMesh_.isVertexSelected(vert));
                    } else {
                        editMesh_.clearVertexSelection();
                        editMesh_.selectVertex(vert, true);
                    }
                    emit statusMessage(QString::fromUtf8("%1 vertex(es) selected")
                                       .arg(editMesh_.selectedVertices().size()));
                    update();
                } else if (!e->modifiers().testFlag(Qt::ControlModifier)
                        && !e->modifiers().testFlag(Qt::ShiftModifier)) {
                    editMesh_.clearVertexSelection();
                    update();
                }
            }
        }
    }

    // ── Edge Select ──
    if (activeTool_ == Tool3d::EdgeSelect) {
        if (press && e->button() == Qt::LeftButton) {
            int edge = pickEdgeAtScreen(e->pos());
            if (edge >= 0) {
                bool ctrl = e->modifiers() & Qt::ControlModifier;
                bool shift = e->modifiers() & Qt::ShiftModifier;
                bool alt = e->modifiers() & Qt::AltModifier;

                if (alt) {
                    // Alt+Click: select entire edge loop
                    QVector<int> loop = editMesh_.traceEdgeLoop(edge);
                    if (!ctrl && !shift)
                        editMesh_.clearEdgeSelection();
                    for (int he : loop)
                        editMesh_.selectEdge(he, true);
                    emit statusMessage(QStringLiteral("Edge loop: %1 edge(s) selected")
                                       .arg(editMesh_.selectedEdges().size()));
                } else if (ctrl || shift) {
                    editMesh_.selectEdge(edge, !editMesh_.isEdgeSelected(edge));
                    emit statusMessage(QString::fromUtf8("%1 edge(s) selected")
                                       .arg(editMesh_.selectedEdges().size()));
                } else {
                    editMesh_.clearEdgeSelection();
                    editMesh_.selectEdge(edge, true);
                    emit statusMessage(QString::fromUtf8("%1 edge(s) selected")
                                       .arg(editMesh_.selectedEdges().size()));
                }
                update();
            } else if (!e->modifiers().testFlag(Qt::ControlModifier)
                    && !e->modifiers().testFlag(Qt::ShiftModifier)) {
                editMesh_.clearEdgeSelection();
                update();
            }
        }
    }

    // ── Box Select (B key activates, then drag) ──
    if (boxSelecting_) {
        if (move) {
            boxSelectEnd_ = e->pos();
            update();
        }
        if (release && e->button() == Qt::LeftButton) {
            // Finalize box select — select all elements in the rectangle
            QRect rect = QRect(boxSelectStart_, boxSelectEnd_).normalized();
            if (rect.width() > 4 && rect.height() > 4) {
                const auto &obj = scene_->object(faceEditObjectIndex_);
                QMatrix4x4 model;
                model.translate(obj.position);
                model.rotate(obj.rotation.x(), 1, 0, 0);
                model.rotate(obj.rotation.y(), 0, 1, 0);
                model.rotate(obj.rotation.z(), 0, 0, 1);
                model.scale(obj.scaleFactors);
                QMatrix4x4 mvp = projectionMatrix() * viewMatrix() * model;

                // Helper: project position to screen via clip space, rejecting behind-camera
                auto projectToScreen = [&](const QVector3D &pos, float &sx, float &sy) -> bool {
                    QVector4D clip = mvp * QVector4D(pos, 1.0f);
                    if (clip.w() <= 0.0f) return false; // behind camera
                    float invW = 1.0f / clip.w();
                    sx = (clip.x() * invW * 0.5f + 0.5f) * width();
                    sy = (1.0f - (clip.y() * invW * 0.5f + 0.5f)) * height();
                    return true;
                };

                if (activeTool_ == Tool3d::VertexSelect) {
                    editMesh_.clearVertexSelection();
                    for (int vi = 0; vi < editMesh_.vertexCount(); ++vi) {
                        float sx, sy;
                        if (!projectToScreen(editMesh_.vertex(vi).position, sx, sy)) continue;
                        if (rect.contains(int(sx), int(sy)))
                            editMesh_.selectVertex(vi, true);
                    }
                    emit statusMessage(QString::fromUtf8("%1 vertex(es) selected")
                                       .arg(editMesh_.selectedVertices().size()));
                } else if (activeTool_ == Tool3d::EdgeSelect) {
                    editMesh_.clearEdgeSelection();
                    for (int hei = 0; hei < editMesh_.halfEdgeCount(); ++hei) {
                        const auto &he = editMesh_.halfEdge(hei);
                        if (he.twin >= 0 && he.twin < hei) continue;
                        auto [v0, v1] = editMesh_.edgeVertices(hei);
                        if (v0 < 0 || v1 < 0) continue;
                        float sx0, sy0, sx1, sy1;
                        if (!projectToScreen(editMesh_.vertex(v0).position, sx0, sy0)) continue;
                        if (!projectToScreen(editMesh_.vertex(v1).position, sx1, sy1)) continue;
                        if (rect.contains(int(sx0), int(sy0)) && rect.contains(int(sx1), int(sy1)))
                            editMesh_.selectEdge(hei, true);
                    }
                    emit statusMessage(QString::fromUtf8("%1 edge(s) selected")
                                       .arg(editMesh_.selectedEdges().size()));
                } else {
                    // Face box select
                    editMesh_.clearFaceSelection();
                    for (int fi = 0; fi < editMesh_.faceCount(); ++fi) {
                        QVector3D c = editMesh_.faceCentroid(fi);
                        float sx, sy;
                        if (!projectToScreen(c, sx, sy)) continue;
                        if (rect.contains(int(sx), int(sy)))
                            editMesh_.selectFace(fi, true);
                    }
                    emit faceSelectionChanged(editMesh_.selectedFaces());
                    emit statusMessage(QString::fromUtf8("%1 face(s) selected")
                                       .arg(editMesh_.selectedFaces().size()));
                }
            }
            boxSelecting_ = false;
            update();
        }
    }
}

// ============================================================================
// Keyboard Shortcuts — Blender-standard key bindings
// ============================================================================

void Canvas3dWidget::keyPressEvent(QKeyEvent *e) {
    const bool ctrl  = e->modifiers() & Qt::ControlModifier;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    const bool alt   = e->modifiers() & Qt::AltModifier;
    Q_UNUSED(alt)

    switch (e->key()) {
    // ── Tool shortcuts ──
    case Qt::Key_V:
        setActiveTool(Tool3d::Select);
        break;
    case Qt::Key_G:
        setActiveTool(Tool3d::Move);
        break;
    case Qt::Key_R:
        if (ctrl) {
            setActiveTool(Tool3d::LoopCut);   // Ctrl+R = Loop Cut
        } else {
            setActiveTool(Tool3d::Rotate);
        }
        break;
    case Qt::Key_S:
        setActiveTool(Tool3d::Scale);
        break;
    case Qt::Key_F:
        setActiveTool(Tool3d::FaceSelect);
        break;
    case Qt::Key_E:
        setActiveTool(Tool3d::Extrude);
        break;
    case Qt::Key_I:
        setActiveTool(Tool3d::Inset);
        break;
    case Qt::Key_K:
        setActiveTool(Tool3d::Knife);
        break;
    case Qt::Key_M:
        if (!faceMode_ && !sculptMode_) {
            setActiveTool(Tool3d::Measure);
            measurePointASet_ = false;
            measurePointBSet_ = false;
            emit statusMessage(QStringLiteral("Measure tool: click two points on mesh surfaces"));
            update();
        }
        break;
    case Qt::Key_B:
        if (faceMode_ && !boxSelecting_) {
            // B key: activate box select — next LMB drag draws rectangle
            boxSelecting_ = true;
            boxSelectStart_ = boxSelectEnd_ = mapFromGlobal(QCursor::pos());
            emit statusMessage(QStringLiteral("Box select: drag to select"));
            update();
        } else if (faceMode_) {
            setActiveTool(Tool3d::Bevel);
        }
        break;
    case Qt::Key_2:
        if (sculptMode_) {
            setActiveTool(Tool3d::SculptSmooth);
            emit statusMessage(QStringLiteral("Smooth Brush"));
        } else if (faceMode_) {
            setActiveTool(Tool3d::EdgeSelect);
            emit statusMessage(QStringLiteral("Edge select mode"));
        }
        break;
    case Qt::Key_4:
        if (sculptMode_) {
            setActiveTool(Tool3d::SculptFlatten);
            emit statusMessage(QStringLiteral("Flatten Brush"));
        } else if (faceMode_) {
            setActiveTool(Tool3d::VertexSelect);
            emit statusMessage(QStringLiteral("Vertex select mode"));
        }
        break;
    case Qt::Key_P:
        if (scene_) {
            scene_->ensureDefaultSketchPlanes();
            sketchCanvasTool_ = (sketchCanvasTool_ == SketchCanvasTool::Point)
                ? SketchCanvasTool::None
                : SketchCanvasTool::Point;
            sketchLinePlacementPending_ = false;
            sketchLinePreviewValid_ = false;
            update();
        }
        break;
    case Qt::Key_L:
        if (scene_) {
            scene_->ensureDefaultSketchPlanes();
            sketchCanvasTool_ = (sketchCanvasTool_ == SketchCanvasTool::Line)
                ? SketchCanvasTool::None
                : SketchCanvasTool::Line;
            sketchLinePlacementPending_ = false;
            sketchLinePreviewValid_ = false;
            update();
        }
        break;
    case Qt::Key_Q:
        if (scene_) {
            scene_->ensureDefaultSketchPlanes();
            const auto &planes = scene_->sketches().planes();
            if (!planes.isEmpty()) {
                const int activeId = scene_->activeSketchPlaneId();
                int activeIndex = -1;
                for (int i = 0; i < planes.size(); ++i) {
                    if (planes[i].id == activeId) {
                        activeIndex = i;
                        break;
                    }
                }
                if (activeIndex < 0) activeIndex = 0;

                const int nextIndex = shift
                    ? (activeIndex - 1 + planes.size()) % planes.size()
                    : (activeIndex + 1) % planes.size();

                if (nextIndex >= 0 && nextIndex < planes.size()
                    && scene_->setActiveSketchPlaneId(planes[nextIndex].id)) {
                    scene_->addFeature(QStringLiteral("sketch"), QStringLiteral("Set Active Sketch Plane"), -1,
                                       QString(), -1, {});
                    emit sceneModified();
                    update();
                }
            }
        }
        break;

    // ── Mode toggle ──
    case Qt::Key_Tab:
        if (ctrl) {
            // Ctrl+Tab: toggle sculpt mode
            if (sculptMode_) {
                exitSculptMode();
                setActiveTool(Tool3d::Select);
            } else if (scene_ && scene_->selectedIndices().size() == 1) {
                if (faceMode_) exitFaceMode();
                enterSculptMode();
            }
        } else {
            // Tab: toggle object/face mode
            if (sculptMode_) {
                exitSculptMode();
                setActiveTool(Tool3d::Select);
            } else if (faceMode_) {
                exitFaceMode();
                setActiveTool(Tool3d::Select);
            } else if (scene_ && !scene_->selectedIndices().isEmpty()) {
                enterFaceMode(scene_->selectedIndices().first());
                setActiveTool(Tool3d::FaceSelect);
            }
        }
        break;

    // ── Selection ──
    case Qt::Key_A:
        if (shift || ctrl) {
            deselectAll();
        } else {
            selectAll();
        }
        break;

    case Qt::Key_Backslash:
        sketchAxisSnapEnabled_ = !sketchAxisSnapEnabled_;
        update();
        break;

    case Qt::Key_Escape:
        // Cancel in-progress face operations
        if (loopCutPreviewing_) {
            loopCutPreviewing_ = false;
            editMesh_ = loopCutBaseMesh_;
            loopCutEdge_ = -1;
            emit statusMessage(QStringLiteral("Loop cut cancelled"));
            update();
            break;
        }
        if (extruding_) {
            extruding_ = false;
            editMesh_ = extrudeBaseMesh_;
            extrudeBaseSelection_.clear();
            extrudeAccum_ = 0.0f;
            update();
            break;
        }
        if (insetting_) {
            insetting_ = false;
            editMesh_ = insetBaseMesh_;
            insetAccum_ = 0.0f;
            numericInputBuffer_.clear();
            update();
            break;
        }
        if (beveling_) {
            beveling_ = false;
            editMesh_ = bevelBaseMesh_;
            bevelAccum_ = 0.0f;
            bevelBaseSelection_.clear();
            numericInputBuffer_.clear();
            update();
            break;
        }
        if (sketchLinePlacementPending_) {
            sketchLinePlacementPending_ = false;
            sketchLinePreviewValid_ = false;
            sketchEntityDragEndpoint_ = -1;
            update();
            break;
        }
        if (sketchCanvasTool_ != SketchCanvasTool::None) {
            sketchCanvasTool_ = SketchCanvasTool::None;
            sketchLinePreviewValid_ = false;
            update();
            break;
        }
        // Exit face mode on ESC
        if (faceMode_) {
            exitFaceMode();
            setActiveTool(Tool3d::Select);
            break;
        }
        // Exit sculpt mode on ESC
        if (sculptMode_) {
            exitSculptMode();
            setActiveTool(Tool3d::Select);
            break;
        }
        QOpenGLWidget::keyPressEvent(e);
        return;

    case Qt::Key_X:
    case Qt::Key_Delete:
        if (scene_) {
            const int selectedSketchEntityId = scene_->selectedSketchEntityId();
            if (selectedSketchEntityId >= 0) {
                if (scene_->removeSketchEntityById(selectedSketchEntityId)) {
                    QJsonObject detail;
                    detail[QStringLiteral("entityId")] = selectedSketchEntityId;
                    scene_->addFeature(QStringLiteral("sketch"), QStringLiteral("Delete Sketch Entity"), -1,
                                       QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)), -1, {});
                    emit sceneModified();
                    update();
                    break;
                }
            }
        }
        deleteSelected();
        break;

    case Qt::Key_D:
        if (shift) {
            duplicateSelected();
        }
        break;

    // ── Viewport shading (Z key menu in Blender) ──
    case Qt::Key_Z:
        if (shift) {
            // Shift+Z = toggle wireframe overlay
            showWireframe_ = !showWireframe_;
            update();
        } else if (ctrl) {
            // Ctrl+Z routed to MainWindow's unified 3D undo stack.
            e->ignore();
            return;
        } else {
            // Cycle through shading modes: Solid → Wireframe → Material → Solid
            switch (viewportShading_) {
            case ViewportShading::Solid:
                setViewportShading(ViewportShading::Wireframe);
                break;
            case ViewportShading::Wireframe:
                setViewportShading(ViewportShading::Material);
                break;
            case ViewportShading::Material:
                setViewportShading(ViewportShading::Solid);
                break;
            }
        }
        break;

    // ── Numpad camera presets (sculpt mode overrides for 1-8) ──
    case Qt::Key_1:
        if (sculptMode_ && !ctrl) {
            setActiveTool(Tool3d::SculptGrab);
            emit statusMessage(QStringLiteral("Grab Brush"));
        } else if (!ctrl) {
            viewFront();
        }
        break;
    case Qt::Key_3:
        if (sculptMode_ && !ctrl) {
            setActiveTool(Tool3d::SculptInflate);
            emit statusMessage(QStringLiteral("Inflate Brush"));
        } else if (!ctrl) {
            viewRight();
        }
        break;
    case Qt::Key_5:
        if (sculptMode_ && !ctrl) {
            setActiveTool(Tool3d::SculptCrease);
            emit statusMessage(QStringLiteral("Crease Brush"));
        } else {
            toggleOrthoPersp();
        }
        break;
    case Qt::Key_6:
        if (sculptMode_) {
            setActiveTool(Tool3d::SculptPinch);
            emit statusMessage(QStringLiteral("Pinch Brush"));
        }
        break;
    case Qt::Key_7:
        if (sculptMode_ && !ctrl) {
            setActiveTool(Tool3d::SculptClay);
            emit statusMessage(QStringLiteral("Clay Brush"));
        } else if (!ctrl) {
            viewTop();
        }
        break;
    case Qt::Key_8:
        if (sculptMode_) {
            setActiveTool(Tool3d::SculptScrape);
            emit statusMessage(QStringLiteral("Scrape Brush"));
        }
        break;
    case Qt::Key_Period:
        focusSelected();
        break;
    case Qt::Key_Home:
        viewAll();
        break;

    // ── Misc ──
    case Qt::Key_H:
        if (scene_ && !scene_->selectedIndices().isEmpty()) {
            // Toggle hide selected objects
            for (int idx : scene_->selectedIndices()) {
                auto &obj = scene_->object(idx);
                obj.visible = !obj.visible;
            }
            rebuildFromScene();
        }
        break;

    // ── Ctrl+Y = redo ──
    case Qt::Key_Y:
        if (ctrl) {
            // Ctrl+Y routed to MainWindow's unified 3D redo stack.
            e->ignore();
            return;
        }
        break;

    // ── Brush size / strength shortcuts ──
    case Qt::Key_BracketLeft:
        if (sculptMode_) {
            setSculptBrushRadius(sculptBrushRadius_ * 0.85f);
        }
        break;
    case Qt::Key_BracketRight:
        if (sculptMode_) {
            setSculptBrushRadius(sculptBrushRadius_ * 1.18f);
        }
        break;

    default:
        // ── Numeric input during interactive extrude/inset/bevel ──
        if (extruding_ || insetting_ || beveling_) {
            const int key = e->key();
            if (key >= Qt::Key_0 && key <= Qt::Key_9) {
                numericInputBuffer_.append(QChar('0' + (key - Qt::Key_0)));
            } else if (key == Qt::Key_Period && !numericInputBuffer_.contains(QLatin1Char('.'))) {
                numericInputBuffer_.append(QLatin1Char('.'));
            } else if (key == Qt::Key_Minus && numericInputBuffer_.isEmpty()) {
                numericInputBuffer_.append(QLatin1Char('-'));
            } else if (key == Qt::Key_Backspace && !numericInputBuffer_.isEmpty()) {
                numericInputBuffer_.chop(1);
            } else if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                // Confirm numeric value and commit
                bool ok = false;
                const float val = numericInputBuffer_.toFloat(&ok);
                if (ok) {
                    if (extruding_) {
                        editMesh_ = extrudeBaseMesh_;
                        editMesh_.extrudeFaces(extrudeBaseSelection_, val);
                        extrudeAccum_ = val;
                        extruding_ = false;
                        commitFaceEdits();
                        emit statusMessage(QString::fromUtf8("Extruded %1 face(s) by %2")
                                           .arg(extrudeBaseSelection_.size()).arg(val, 0, 'f', 2));
                        extrudeBaseSelection_.clear();
                    } else if (insetting_) {
                        editMesh_ = insetBaseMesh_;
                        if (val > 0.01f) editMesh_.insetFace(insetBaseFace_, val);
                        insetAccum_ = val;
                        insetting_ = false;
                        commitFaceEdits();
                        emit statusMessage(QString::fromUtf8("Inset by %1").arg(val, 0, 'f', 2));
                    } else if (beveling_) {
                        editMesh_ = bevelBaseMesh_;
                        if (val > 0.01f) editMesh_.bevelFaces(bevelBaseSelection_, val);
                        bevelAccum_ = val;
                        beveling_ = false;
                        commitFaceEdits();
                        emit statusMessage(QString::fromUtf8("Beveled %1 face(s) by %2")
                                           .arg(bevelBaseSelection_.size()).arg(val, 0, 'f', 2));
                        bevelBaseSelection_.clear();
                    }
                }
                numericInputBuffer_.clear();
            } else {
                break;
            }

            // Live preview from typed value
            if (extruding_ || insetting_ || beveling_) {
                bool ok = false;
                const float val = numericInputBuffer_.toFloat(&ok);
                if (ok && std::fabs(val) > 0.001f) {
                    if (extruding_) {
                        editMesh_ = extrudeBaseMesh_;
                        editMesh_.extrudeFaces(extrudeBaseSelection_, val);
                        extrudeAccum_ = val;
                    } else if (insetting_) {
                        editMesh_ = insetBaseMesh_;
                        if (val > 0.01f) editMesh_.insetFace(insetBaseFace_, val);
                        insetAccum_ = val;
                    } else if (beveling_) {
                        editMesh_ = bevelBaseMesh_;
                        if (val > 0.01f) editMesh_.bevelFaces(bevelBaseSelection_, val);
                        bevelAccum_ = val;
                    }
                }
                update();
            }
            e->accept();
            return;
        }
        QOpenGLWidget::keyPressEvent(e);
        return;
    }

    e->accept();
}

// ============================================================================
// Right-Click Context Menu
// ============================================================================

void Canvas3dWidget::contextMenuEvent(QContextMenuEvent *e) {
    showContextMenu(e->pos());
    e->accept();
}

void Canvas3dWidget::showContextMenu(const QPoint &pos) {
    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu {"
        "  background: #1e2028;"
        "  border: 1px solid rgba(64, 180, 255, 0.3);"
        "  border-radius: 6px;"
        "  padding: 4px 0px;"
        "  color: #c8cdd8;"
        "  font-family: 'Segoe UI';"
        "  font-size: 12px;"
        "}"
        "QMenu::item {"
        "  padding: 6px 24px 6px 12px;"
        "  border-radius: 3px;"
        "  margin: 1px 4px;"
        "}"
        "QMenu::item:selected {"
        "  background: rgba(64, 180, 255, 0.18);"
        "  color: #e0e8f0;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: rgba(64, 180, 255, 0.15);"
        "  margin: 3px 8px;"
        "}"
        "QMenu::item:disabled {"
        "  color: #555;"
        "}"
    ));

    bool hasSel = scene_ && !scene_->selectedIndices().isEmpty();

    if (sculptMode_) {
        // ── Sculpt mode context menu ──
        auto *brushMenu = menu.addMenu(QStringLiteral("Brush"));
        brushMenu->setStyleSheet(menu.styleSheet());
        struct BrushEntry { Tool3d tool; QString name; QString key; };
        const BrushEntry brushes[] = {
            {Tool3d::SculptGrab,    QStringLiteral("Grab"),    QStringLiteral("1")},
            {Tool3d::SculptSmooth,  QStringLiteral("Smooth"),  QStringLiteral("2")},
            {Tool3d::SculptInflate, QStringLiteral("Inflate"), QStringLiteral("3")},
            {Tool3d::SculptFlatten, QStringLiteral("Flatten"), QStringLiteral("4")},
            {Tool3d::SculptCrease,  QStringLiteral("Crease"),  QStringLiteral("5")},
            {Tool3d::SculptPinch,   QStringLiteral("Pinch"),   QStringLiteral("6")},
            {Tool3d::SculptClay,    QStringLiteral("Clay"),    QStringLiteral("7")},
            {Tool3d::SculptScrape,  QStringLiteral("Scrape"),  QStringLiteral("8")},
        };
        for (auto &b : brushes) {
            auto *act = brushMenu->addAction(b.name + QStringLiteral("  (") + b.key + QStringLiteral(")"));
            act->setCheckable(true);
            act->setChecked(activeTool_ == b.tool);
            connect(act, &QAction::triggered, this, [this, t = b.tool]() { setActiveTool(t); });
        }

        menu.addSeparator();

        auto *actSymmetry = menu.addAction(QStringLiteral("Mirror X Symmetry"));
        actSymmetry->setCheckable(true);
        actSymmetry->setChecked(sculptMirrorX_);
        connect(actSymmetry, &QAction::triggered, this, [this](bool on) {
            setSculptMirrorX(on);
            update();
        });

        auto *actDynTopo = menu.addAction(QStringLiteral("Dynamic Topology"));
        actDynTopo->setCheckable(true);
        actDynTopo->setChecked(sculptEngine_.dyntopoEnabled());
        connect(actDynTopo, &QAction::triggered, this, [this](bool on) {
            sculptEngine_.setDyntopoEnabled(on);
        });

        menu.addSeparator();

        auto *actUndo = menu.addAction(QStringLiteral("Undo  (Ctrl+Z)"));
        connect(actUndo, &QAction::triggered, this, [this]() {
            sculptEngine_.undo();
            updateSculptObjectVbo();
            update();
        });

        auto *actRedo = menu.addAction(QStringLiteral("Redo  (Ctrl+Y)"));
        connect(actRedo, &QAction::triggered, this, [this]() {
            sculptEngine_.redo();
            updateSculptObjectVbo();
            update();
        });

        menu.addSeparator();

        auto *actExit = menu.addAction(QStringLiteral("Exit Sculpt Mode  (Esc)"));
        connect(actExit, &QAction::triggered, this, [this]() {
            exitSculptMode();
            setActiveTool(Tool3d::Select);
        });
    } else if (faceMode_) {
        // Face mode context menu
        auto *actSelectAll = menu.addAction(QStringLiteral("Select All Faces  (A)"));
        connect(actSelectAll, &QAction::triggered, this, &Canvas3dWidget::selectAll);

        menu.addSeparator();

        auto *actExtrude = menu.addAction(QStringLiteral("Extrude Faces  (E)"));
        connect(actExtrude, &QAction::triggered, this, [this]() { setActiveTool(Tool3d::Extrude); });
        actExtrude->setEnabled(editMesh_.selectedFaces().size() > 0);

        auto *actInset = menu.addAction(QStringLiteral("Inset Faces  (I)"));
        connect(actInset, &QAction::triggered, this, [this]() { setActiveTool(Tool3d::Inset); });
        actInset->setEnabled(editMesh_.selectedFaces().size() > 0);

        auto *actLoopCut = menu.addAction(QStringLiteral("Loop Cut  (Ctrl+R)"));
        connect(actLoopCut, &QAction::triggered, this, [this]() { setActiveTool(Tool3d::LoopCut); });

        auto *actKnife = menu.addAction(QStringLiteral("Subdivide  (K)"));
        connect(actKnife, &QAction::triggered, this, [this]() { setActiveTool(Tool3d::Knife); });

        auto *actBevel = menu.addAction(QStringLiteral("Bevel  (B)"));
        connect(actBevel, &QAction::triggered, this, [this]() { setActiveTool(Tool3d::Bevel); });
        actBevel->setEnabled(editMesh_.selectedFaces().size() > 0);

        menu.addSeparator();

        auto *actExit = menu.addAction(QStringLiteral("Exit Face Mode  (Tab)"));
        connect(actExit, &QAction::triggered, this, [this]() {
            exitFaceMode();
            setActiveTool(Tool3d::Select);
        });
    } else {
        // Object mode context menu
        auto *actSelectAll = menu.addAction(QStringLiteral("Select All  (A)"));
        connect(actSelectAll, &QAction::triggered, this, &Canvas3dWidget::selectAll);

        auto *actDeselect = menu.addAction(QStringLiteral("Deselect All  (Shift+A)"));
        connect(actDeselect, &QAction::triggered, this, &Canvas3dWidget::deselectAll);

        menu.addSeparator();

        auto *actDup = menu.addAction(QStringLiteral("Duplicate  (Shift+D)"));
        actDup->setEnabled(hasSel);
        connect(actDup, &QAction::triggered, this, &Canvas3dWidget::duplicateSelected);

        auto *actDel = menu.addAction(QStringLiteral("Delete  (X)"));
        actDel->setEnabled(hasSel);
        connect(actDel, &QAction::triggered, this, &Canvas3dWidget::deleteSelected);

        if (hasSel) {
            menu.addSeparator();

            auto *actEditMode = menu.addAction(QStringLiteral("Edit Mode  (Tab)"));
            connect(actEditMode, &QAction::triggered, this, [this]() {
                if (scene_ && !scene_->selectedIndices().isEmpty()) {
                    enterFaceMode(scene_->selectedIndices().first());
                    setActiveTool(Tool3d::FaceSelect);
                }
            });

            auto *actHide = menu.addAction(QStringLiteral("Hide  (H)"));
            connect(actHide, &QAction::triggered, this, [this]() {
                if (!scene_) return;
                for (int idx : scene_->selectedIndices())
                    scene_->object(idx).visible = false;
                rebuildFromScene();
            });
        }

        menu.addSeparator();

        auto *actFocus = menu.addAction(QStringLiteral("Focus Selected  (.)"));
        actFocus->setEnabled(hasSel);
        connect(actFocus, &QAction::triggered, this, &Canvas3dWidget::focusSelected);

        auto *actViewAll = menu.addAction(QStringLiteral("View All  (Home)"));
        connect(actViewAll, &QAction::triggered, this, &Canvas3dWidget::viewAll);

        menu.addSeparator();

        // Shading submenu
        auto *shadingMenu = menu.addMenu(QStringLiteral("Viewport Shading  (Z)"));
        shadingMenu->setStyleSheet(menu.styleSheet());
        auto *actSolid = shadingMenu->addAction(QStringLiteral("Solid"));
        actSolid->setCheckable(true);
        actSolid->setChecked(viewportShading_ == ViewportShading::Solid);
        connect(actSolid, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Solid); });

        auto *actWire = shadingMenu->addAction(QStringLiteral("Wireframe"));
        actWire->setCheckable(true);
        actWire->setChecked(viewportShading_ == ViewportShading::Wireframe);
        connect(actWire, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Wireframe); });

        auto *actMat = shadingMenu->addAction(QStringLiteral("Material Preview"));
        actMat->setCheckable(true);
        actMat->setChecked(viewportShading_ == ViewportShading::Material);
        connect(actMat, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Material); });
    }

    menu.exec(mapToGlobal(pos));
}

// ============================================================================
// Viewport Shading
// ============================================================================

void Canvas3dWidget::setViewportShading(ViewportShading mode) {
    if (viewportShading_ == mode) return;
    viewportShading_ = mode;
    showWireframe_ = (mode == ViewportShading::Wireframe);
    syncOverlayState();
    update();
}

void Canvas3dWidget::setStressOverlayEnabled(bool enabled) {
    if (stressOverlayEnabled_ == enabled) return;
    stressOverlayEnabled_ = enabled;
    syncOverlayState();
    update();
}

void Canvas3dWidget::setStressAnimationEnabled(bool enabled) {
    if (stressAnimationEnabled_ == enabled) return;
    stressAnimationEnabled_ = enabled;
    if (stressAnimationEnabled_) {
        stressElapsedTimer_.start();
        if (stressAnimTimer_) stressAnimTimer_->start();
    } else {
        if (stressAnimTimer_) stressAnimTimer_->stop();
    }
    syncOverlayState();
    update();
}

void Canvas3dWidget::setStressMaterialPreset(StressMaterialPreset preset) {
    const int presetIndex = static_cast<int>(preset);
    bool changed = false;

    if (scene_ && !scene_->selectedIndices().isEmpty()) {
        for (int idx : scene_->selectedIndices()) {
            if (idx < 0 || idx >= scene_->objectCount()) continue;
            auto &obj = scene_->object(idx);
            if (obj.stressMaterialPreset != presetIndex) {
                obj.stressMaterialPreset = presetIndex;
                changed = true;
            }
        }
        if (changed) {
            emit sceneModified();
        }
    }

    if (stressMaterialPreset_ == preset && !changed) return;
    stressMaterialPreset_ = preset;
    syncOverlayState();
    update();
}

// ============================================================================
// Camera Preset Views — smooth animated transitions
// ============================================================================

void Canvas3dWidget::viewFront() {
    targetYaw_ = 0.0f;
    targetPitch_ = 0.0f;
    targetDist_ = cameraDist_;
    animatingCamera_ = true;
    if (!cameraAnimTimer_) {
        cameraAnimTimer_ = new QTimer(this);
        cameraAnimTimer_->setInterval(16);
        connect(cameraAnimTimer_, &QTimer::timeout, this, [this]() {
            // Smooth ease-out: faster start, soft deceleration at the end
            float rawT = 0.18f;  // base lerp rate
            // Compute remaining fraction for adaptive easing
            float remainYaw = qAbs(targetYaw_ - cameraYaw_);
            float remainPitch = qAbs(targetPitch_ - cameraPitch_);
            float maxRemain = qMax(remainYaw, remainPitch);
            // When close to target, use softer factor to avoid jitter
            float lf = (maxRemain < 5.0f) ? qMin(rawT * 1.6f, 0.35f) : rawT;
            cameraYaw_ += (targetYaw_ - cameraYaw_) * lf;
            cameraPitch_ += (targetPitch_ - cameraPitch_) * lf;
            cameraDist_ += (targetDist_ - cameraDist_) * lf;
            cameraTarget_ += (targetCameraTarget_ - cameraTarget_) * lf;
            bool done = qAbs(targetYaw_ - cameraYaw_) < 0.1f &&
                        qAbs(targetPitch_ - cameraPitch_) < 0.1f &&
                        qAbs(targetDist_ - cameraDist_) < 0.5f;
            if (done) {
                cameraYaw_ = targetYaw_;
                cameraPitch_ = targetPitch_;
                cameraDist_ = targetDist_;
                cameraTarget_ = targetCameraTarget_;
                cameraAnimTimer_->stop();
                animatingCamera_ = false;
            }
            emit cameraChanged();
            update();
        });
    }
    cameraAnimTimer_->start();
}

void Canvas3dWidget::viewRight() {
    targetYaw_ = 90.0f;
    targetPitch_ = 0.0f;
    targetDist_ = cameraDist_;
    if (!cameraAnimTimer_) viewFront(); // creates the timer
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::viewTop() {
    targetYaw_ = cameraYaw_; // keep current yaw for top view
    targetPitch_ = 89.0f;
    targetDist_ = cameraDist_;
    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::viewBack() {
    targetYaw_ = 180.0f;
    targetPitch_ = 0.0f;
    targetDist_ = cameraDist_;
    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::viewLeft() {
    targetYaw_ = -90.0f;
    targetPitch_ = 0.0f;
    targetDist_ = cameraDist_;
    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::viewBottom() {
    targetYaw_ = cameraYaw_;
    targetPitch_ = -89.0f;
    targetDist_ = cameraDist_;
    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::toggleOrthoPersp() {
    orthoProjection_ = !orthoProjection_;
    syncOverlayState();
    update();
}

void Canvas3dWidget::focusSelected() {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return;

    // Compute centroid of selected objects
    QVector3D center(0, 0, 0);
    float maxExtent = 0;
    int count = 0;
    for (int idx : scene_->selectedIndices()) {
        const auto &obj = scene_->object(idx);
        center += obj.position;
        // Rough bounding sphere
        for (const auto &v : obj.originalMesh.vertices) {
            float d = (v * obj.scaleFactors.x()).length(); // approx
            maxExtent = qMax(maxExtent, d);
        }
        ++count;
    }
    if (count > 0) center /= float(count);

    targetCameraTarget_ = center;
    targetDist_ = qMax(maxExtent * 2.5f, 50.0f);
    targetYaw_ = cameraYaw_;
    targetPitch_ = cameraPitch_;

    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

void Canvas3dWidget::viewAll() {
    if (!scene_ || scene_->objectCount() == 0) return;

    QVector3D mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    for (int i = 0; i < scene_->objectCount(); ++i) {
        const auto &obj = scene_->object(i);
        if (!obj.visible) continue;
        for (const auto &v : obj.originalMesh.vertices) {
            QVector3D w = obj.position + QVector3D(v.x() * obj.scaleFactors.x(),
                                                    v.y() * obj.scaleFactors.y(),
                                                    v.z() * obj.scaleFactors.z());
            mn.setX(qMin(mn.x(), w.x())); mn.setY(qMin(mn.y(), w.y())); mn.setZ(qMin(mn.z(), w.z()));
            mx.setX(qMax(mx.x(), w.x())); mx.setY(qMax(mx.y(), w.y())); mx.setZ(qMax(mx.z(), w.z()));
        }
    }

    QVector3D center = (mn + mx) * 0.5f;
    float extent = (mx - mn).length();
    targetCameraTarget_ = center;
    targetDist_ = qMax(extent * 1.2f, 50.0f);
    targetYaw_ = 45.0f;
    targetPitch_ = 30.0f;

    if (!cameraAnimTimer_) viewFront();
    else cameraAnimTimer_->start();
    animatingCamera_ = true;
}

} // namespace laserapp

