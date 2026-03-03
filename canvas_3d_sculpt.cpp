#include "pch.h"
#include "canvas_3d_widget.h"
#include "matcap_material.h"
#include "subdivision.h"
#include "sculpt_engine.h"

#include <QMouseEvent>
#include <QTabletEvent>
#include <QtMath>
#include <QOpenGLShaderProgram>

#if !defined(__ANDROID__)

namespace laserapp {

// ============================================================================
// Matcap Shader Sources — defined here, referenced by canvas_3d_widget.cpp
// via extern declarations since all files are in the same translation group.
// ============================================================================

const char *kMatcapVertSrc_sculpt = R"(
    attribute vec3 aPos;
    attribute vec3 aNormal;
    uniform mat4 uMVP;
    uniform mat4 uModelView;
    varying vec3 vViewNormal;
    void main() {
        vViewNormal = normalize(mat3(uModelView) * aNormal);
        gl_Position = uMVP * vec4(aPos, 1.0);
    }
)";

const char *kMatcapFragSrc_sculpt = R"(
    varying vec3 vViewNormal;
    uniform sampler2D uMatcap;
    uniform float uSelected;

    void main() {
        vec3 N = normalize(vViewNormal);
        // Map normal to matcap UV: [-1,1] -> [0,1]
        vec2 uv = N.xy * 0.5 + 0.5;
        vec3 color = texture2D(uMatcap, uv).rgb;

        // Selection tint
        if (uSelected > 0.5) {
            float fresnel = pow(1.0 - abs(N.z), 3.0);
            vec3 rimColor = vec3(0.3, 0.6, 1.0);
            color = mix(color, rimColor, fresnel * 0.5 + 0.05);
        }

        gl_FragColor = vec4(color, 1.0);
    }
)";

// ============================================================================
// Matcap Texture Management
// ============================================================================

void Canvas3dWidget::ensureMatcapTexture() {
    if (!matcapTextureDirty_ && matcapTexture_ != 0) return;

    auto preset = static_cast<MatcapPreset>(qBound(0, matcapPresetIndex_, matcap::presetCount() - 1));
    QImage img = matcap::generateMatcap(preset);
    QImage glImg = img.convertToFormat(QImage::Format_RGBA8888);

    if (matcapTexture_ == 0) {
        glGenTextures(1, &matcapTexture_);
    }

    glBindTexture(GL_TEXTURE_2D, matcapTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, glImg.width(), glImg.height(),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, glImg.constBits());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    matcapTextureDirty_ = false;
}

void Canvas3dWidget::setMatcapPreset(int index) {
    if (matcapPresetIndex_ != index) {
        matcapPresetIndex_ = index;
        matcapTextureDirty_ = true;
        update();
    }
}

// ============================================================================
// Sculpt Mode Enter/Exit
// ============================================================================

void Canvas3dWidget::enterSculptMode() {
    if (sculptMode_ || !scene_) return;

    auto sel = scene_->selectedIndices();
    if (sel.isEmpty()) return;

    int idx = sel.first();
    if (idx < 0 || idx >= scene_->objectCount()) return;

    sculptObjectIndex_ = idx;
    auto &obj = scene_->object(idx);

    // If object has subdivision, apply it to get a working mesh
    if (obj.subdivisionLevel > 0) {
        sculptMesh_ = subdivision::subdivideLoop(obj.originalMesh, obj.subdivisionLevel);
    } else {
        sculptMesh_ = obj.originalMesh;
    }

    sculptEngine_.setMesh(&sculptMesh_);
    sculptMode_ = true;
    sculptStrokeActive_ = false;

    // Show mode toast
    modeToastText_ = QStringLiteral("Sculpt Mode");
    modeToastColor_ = QColor(180, 130, 255);
    modeToastOpacity_ = 1.0f;
    if (modeToastTimer_) modeToastTimer_->start();

    refreshToolCompartmentContext();
    update();
}

void Canvas3dWidget::exitSculptMode() {
    if (!sculptMode_ || !scene_) return;

    // Commit sculpted mesh back to scene
    if (sculptObjectIndex_ >= 0 && sculptObjectIndex_ < scene_->objectCount()) {
        auto &obj = scene_->object(sculptObjectIndex_);
        obj.originalMesh = sculptMesh_;
        obj.subdivisionLevel = 0; // Subdivision is baked in
        obj.smoothShading = true; // Sculpted meshes look best with smooth shading
    }

    sculptEngine_.setMesh(nullptr);
    sculptMode_ = false;
    sculptObjectIndex_ = -1;
    sculptStrokeActive_ = false;

    // Show mode toast
    modeToastText_ = QStringLiteral("Object Mode");
    modeToastColor_ = QColor(112, 186, 255);
    modeToastOpacity_ = 1.0f;
    if (modeToastTimer_) modeToastTimer_->start();

    refreshToolCompartmentContext();
    rebuildFromScene();
}

// ============================================================================
// Sculpt Mouse Interaction
// ============================================================================

static SculptBrush brushFromTool(Tool3d tool) {
    switch (tool) {
    case Tool3d::SculptGrab:    return SculptBrush::Grab;
    case Tool3d::SculptSmooth:  return SculptBrush::Smooth;
    case Tool3d::SculptInflate: return SculptBrush::Inflate;
    case Tool3d::SculptFlatten: return SculptBrush::Flatten;
    case Tool3d::SculptCrease:  return SculptBrush::Crease;
    case Tool3d::SculptPinch:   return SculptBrush::Pinch;
    case Tool3d::SculptClay:    return SculptBrush::Clay;
    case Tool3d::SculptScrape:  return SculptBrush::Scrape;
    default:                    return SculptBrush::Grab;
    }
}

void Canvas3dWidget::handleSculptMouse(QMouseEvent *e, bool press, bool move, bool release) {
    if (!sculptMode_ || !scene_) return;

    bool leftButton = (e->buttons() & Qt::LeftButton) || (e->button() == Qt::LeftButton);

    // Get ray from screen position
    QVector3D rayOrigin, rayDir;
    rayDir = screenToRay(e->pos(), rayOrigin);

    // Transform ray into object local space
    QMatrix4x4 model;
    if (sculptObjectIndex_ >= 0 && sculptObjectIndex_ < scene_->objectCount()) {
        const auto &obj = scene_->object(sculptObjectIndex_);
        model.translate(obj.position);
        model.rotate(obj.rotation.x(), 1, 0, 0);
        model.rotate(obj.rotation.y(), 0, 1, 0);
        model.rotate(obj.rotation.z(), 0, 0, 1);
        model.scale(obj.scaleFactors);
        QMatrix4x4 invModel = model.inverted();

        rayOrigin = invModel.map(rayOrigin);
        rayDir = (invModel.mapVector(rayDir)).normalized();
    }

    // Always do raycast for brush cursor preview
    QVector3D hitPoint, hitNormal;
    float hitDist;
    bool hit = sculptEngine_.raycast(rayOrigin, rayDir, hitPoint, hitNormal, hitDist);
    if (hit) {
        lastSculptHit_ = hitPoint;
        lastSculptNormal_ = hitNormal;
    }

    auto buildParams = [&]() {
        SculptParams params;
        params.brush = brushFromTool(activeTool_);
        params.radius = sculptBrushRadius_;
        // Scale strength by tablet pressure (1.0 for mouse)
        params.strength = sculptBrushStrength_ * tabletPressure_;
        params.invert = (e->modifiers() & Qt::ControlModifier);
        // Shift temporarily switches to Smooth brush (Blender convention)
        if (e->modifiers() & Qt::ShiftModifier)
            params.brush = SculptBrush::Smooth;
        params.mirrorX = sculptMirrorX_;
        params.mirrorY = sculptMirrorY_;
        params.mirrorZ = sculptMirrorZ_;
        return params;
    };

    if (press && leftButton && hit) {
        sculptEngine_.beginStroke();
        sculptStrokeActive_ = true;

        SculptParams params = buildParams();
        sculptEngine_.applyBrush(params, hitPoint, rayDir, QVector3D(0, 0, 0));

        // Dynamic topology — adaptive remesh after brush application
        if (sculptEngine_.dyntopoEnabled()) {
            sculptEngine_.adaptiveRemesh(hitPoint, params.radius);
        }

        updateSculptObjectVbo();
    } else if (move && sculptStrokeActive_ && hit) {
        QVector3D delta = hitPoint - lastSculptHit_;

        SculptParams params = buildParams();
        sculptEngine_.applyBrush(params, hitPoint, rayDir, delta);

        // Dynamic topology — adaptive remesh after brush application
        if (sculptEngine_.dyntopoEnabled()) {
            sculptEngine_.adaptiveRemesh(hitPoint, params.radius);
        }

        updateSculptObjectVbo();
    } else if (release && sculptStrokeActive_) {
        sculptEngine_.endStroke();
        sculptStrokeActive_ = false;

        // Sync final mesh back to scene
        if (sculptObjectIndex_ >= 0 && sculptObjectIndex_ < scene_->objectCount()) {
            scene_->object(sculptObjectIndex_).originalMesh = sculptMesh_;
            scene_->object(sculptObjectIndex_).transformedMesh = sculptMesh_;
            emit sceneModified();
        }
        updateSculptObjectVbo();
    }

    update(); // repaint for cursor
}

// ============================================================================
// Optimized VBO update for sculpt object only
// ============================================================================

void Canvas3dWidget::updateSculptObjectVbo() {
    if (sculptObjectIndex_ < 0 || sculptObjectIndex_ >= objectGpu_.size()) return;
    if (!isValid()) return;
    makeCurrent();

    auto &gpu = objectGpu_[sculptObjectIndex_];

    // Rebuild interleaved pos(3)+normal(3) from sculptMesh_
    bool useSmooth = true; // sculpted meshes always use smooth shading
    QVector<float> vData;
    QVector<unsigned int> iData;

    if (useSmooth) {
        QVector<QVector3D> normals = sculptEngine_.normals();
        if (normals.size() != sculptMesh_.vertices.size()) {
            sculptEngine_.recomputeNormals();
            normals = sculptEngine_.normals();
        }
        vData.reserve(sculptMesh_.vertices.size() * 6);
        for (int v = 0; v < sculptMesh_.vertices.size(); ++v) {
            const QVector3D &pos = sculptMesh_.vertices[v];
            const QVector3D &n = (v < normals.size()) ? normals[v] : QVector3D(0, 0, 1);
            vData << pos.x() << pos.y() << pos.z() << n.x() << n.y() << n.z();
        }
        iData.reserve(sculptMesh_.indices.size());
        for (int idx : sculptMesh_.indices) {
            iData << static_cast<unsigned int>(idx);
        }
    }

    if (gpu.vbo.isCreated()) {
        gpu.vbo.bind();
        int newSize = vData.size() * int(sizeof(float));
        gpu.vbo.allocate(vData.constData(), newSize);
        gpu.vbo.release();
    }

    if (gpu.ibo.isCreated()) {
        gpu.ibo.bind();
        gpu.ibo.allocate(iData.constData(), iData.size() * int(sizeof(unsigned int)));
        gpu.ibo.release();
    }
    gpu.indexCount = iData.size();

    doneCurrent();
}

// ============================================================================
// Sculpt Brush Cursor (3D circle on surface)
// ============================================================================

void Canvas3dWidget::drawSculptBrushCursor(const QMatrix4x4 &vp) {
    if (!sculptMode_ || !lineShader_) return;

    // Build a circle in local space at lastSculptHit_ oriented along lastSculptNormal_
    const int segments = 48;
    const float radius = sculptBrushRadius_;
    const QVector3D center = lastSculptHit_;
    const QVector3D normal = lastSculptNormal_.normalized();

    // Build tangent frame
    QVector3D up = (qAbs(normal.z()) < 0.9f) ? QVector3D(0, 0, 1) : QVector3D(1, 0, 0);
    QVector3D tangent = QVector3D::crossProduct(up, normal).normalized();
    QVector3D bitangent = QVector3D::crossProduct(normal, tangent).normalized();

    // Generate circle vertices in object local space
    QVector<float> circleData;
    circleData.reserve(segments * 2 * 7);

    for (int i = 0; i < segments; ++i) {
        float a0 = float(i) / float(segments) * 2.0f * float(M_PI);
        float a1 = float(i + 1) / float(segments) * 2.0f * float(M_PI);

        QVector3D p0 = center + tangent * (radius * qCos(a0)) + bitangent * (radius * qSin(a0));
        QVector3D p1 = center + tangent * (radius * qCos(a1)) + bitangent * (radius * qSin(a1));

        // Neon cyan color — alpha scales with brush strength for visual feedback
        float r = 0.3f, g = 0.85f, b = 1.0f;
        float a = 0.4f + 0.55f * sculptBrushStrength_; // dim at low strength, bright at high
        circleData << p0.x() << p0.y() << p0.z() << r << g << b << a;
        circleData << p1.x() << p1.y() << p1.z() << r << g << b << a;
    }

    // Transform by object model matrix
    QMatrix4x4 modelMat;
    if (sculptObjectIndex_ >= 0 && sculptObjectIndex_ < scene_->objectCount()) {
        const auto &obj = scene_->object(sculptObjectIndex_);
        modelMat.translate(obj.position);
        modelMat.rotate(obj.rotation.x(), 1, 0, 0);
        modelMat.rotate(obj.rotation.y(), 0, 1, 0);
        modelMat.rotate(obj.rotation.z(), 0, 0, 1);
        modelMat.scale(obj.scaleFactors);
    }

    QMatrix4x4 mvp = vp * modelMat;

    // Draw using line shader
    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", mvp);

    QOpenGLBuffer tmpVbo(QOpenGLBuffer::VertexBuffer);
    tmpVbo.create();
    tmpVbo.bind();
    tmpVbo.allocate(circleData.constData(), circleData.size() * int(sizeof(float)));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(2.0f + sculptBrushStrength_ * 1.5f);
    // Use depth test with polygon offset so the cursor sits on the surface
    // instead of drawing through the back of the mesh
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_POLYGON_OFFSET_LINE);
    glPolygonOffset(-1.0f, -1.0f);
    glDrawArrays(GL_LINES, 0, segments * 2); // 1 ring × 2 verts per segment
    glDisable(GL_POLYGON_OFFSET_LINE);
    glDepthFunc(GL_LESS);

    tmpVbo.release();
    tmpVbo.destroy();
    lineShader_->release();
}

// ============================================================================
// Helper: check if tool is a sculpt tool
// ============================================================================

bool Tool3dCompartment::isSculptTool() const {
    switch (activeTool_) {
    case Tool3d::SculptGrab:
    case Tool3d::SculptSmooth:
    case Tool3d::SculptInflate:
    case Tool3d::SculptFlatten:
    case Tool3d::SculptCrease:
    case Tool3d::SculptPinch:
    case Tool3d::SculptClay:
    case Tool3d::SculptScrape:
        return true;
    default:
        return false;
    }
}

// ============================================================================
// Tablet Event — pressure sensitivity for sculpt brushes
// ============================================================================

void Canvas3dWidget::tabletEvent(QTabletEvent *e) {
    // Capture pen pressure for sculpt brush strength modulation
    if (sculptMode_) {
        tabletPressure_ = qBound(0.0f, float(e->pressure()), 1.0f);
        // Forward as mouse event so sculpt interaction picks it up
        switch (e->type()) {
        case QEvent::TabletPress: {
            QMouseEvent me(QEvent::MouseButtonPress, e->position(), e->globalPosition(),
                           Qt::LeftButton, Qt::LeftButton, e->modifiers());
            mousePressEvent(&me);
            break;
        }
        case QEvent::TabletMove: {
            QMouseEvent me(QEvent::MouseMove, e->position(), e->globalPosition(),
                           Qt::NoButton, Qt::LeftButton, e->modifiers());
            mouseMoveEvent(&me);
            break;
        }
        case QEvent::TabletRelease: {
            tabletPressure_ = 1.0f; // reset to full when pen lifts
            QMouseEvent me(QEvent::MouseButtonRelease, e->position(), e->globalPosition(),
                           Qt::LeftButton, Qt::NoButton, e->modifiers());
            mouseReleaseEvent(&me);
            break;
        }
        default:
            break;
        }
        e->accept();
        return;
    }
    QOpenGLWidget::tabletEvent(e);
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
