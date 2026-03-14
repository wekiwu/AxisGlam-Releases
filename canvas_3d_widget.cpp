// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_3d_widget.h"
#include "tool_3d_compartment.h"
#include "stress_overlay_simulator.h"
#include "subdivision.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QtMath>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QVBoxLayout>
#include <QPainter>
#include <QToolTip>
#include <QCursor>
#include <QSettings>

namespace laserapp {

// Forward declarations for matcap shader sources (defined in canvas_3d_sculpt.cpp)
extern const char *kMatcapVertSrc_sculpt;
extern const char *kMatcapFragSrc_sculpt;

// ============================================================================
// Shader sources â€” enhanced lighting with two lights, hemisphere ambient,
// rim/fresnel highlight, and gamma correction
// ============================================================================

static const char *kMeshVertSrc = R"(
    attribute vec3 aPos;
    attribute vec3 aNormal;
    uniform mat4 uMVP;
    uniform mat4 uModel;
    varying vec3 vNormal;
    varying vec3 vWorldPos;
    void main() {
        vWorldPos = (uModel * vec4(aPos, 1.0)).xyz;
        vNormal = normalize(mat3(uModel) * aNormal);
        gl_Position = uMVP * vec4(aPos, 1.0);
    }
)";

static const char *kMeshFragSrc = R"(
    varying vec3 vNormal;
    varying vec3 vWorldPos;
    uniform vec4 uColor;
    uniform vec3 uLightDir;
    uniform vec3 uLightDir2;
    uniform vec3 uViewPos;
    uniform float uSelected;
    uniform float uStress;
    uniform float uStressOverlay;

    vec3 stressColor(float t) {
        float x = clamp(t, 0.0, 1.0);
        vec3 c0 = vec3(0.08, 0.35, 0.98);
        vec3 c1 = vec3(0.06, 0.85, 0.92);
        vec3 c2 = vec3(0.95, 0.92, 0.18);
        vec3 c3 = vec3(0.92, 0.20, 0.12);
        if (x < 0.33) {
            return mix(c0, c1, x / 0.33);
        } else if (x < 0.66) {
            return mix(c1, c2, (x - 0.33) / 0.33);
        }
        return mix(c2, c3, (x - 0.66) / 0.34);
    }

    void main() {
        vec3 N = normalize(vNormal);
        vec3 V = normalize(uViewPos - vWorldPos);

        // Hemisphere ambient: sky (cool blue-grey) vs ground (warm)
        float hemi = dot(N, vec3(0.0, 0.0, 1.0)) * 0.5 + 0.5;
        vec3 skyColor  = vec3(0.28, 0.30, 0.38);
        vec3 gndColor  = vec3(0.18, 0.15, 0.14);
        vec3 ambient = mix(gndColor, skyColor, hemi) * 0.75;

        // Key light (bright, directional)
        vec3 L1 = normalize(uLightDir);
        float diff1 = max(dot(N, L1), 0.0);
        vec3 H1 = normalize(L1 + V);
        float spec1 = pow(max(dot(N, H1), 0.0), 48.0);
        vec3 light1 = vec3(1.0, 0.97, 0.92) * (diff1 * 0.55 + spec1 * 0.30);

        // Fill light (softer, from opposite side)
        vec3 L2 = normalize(uLightDir2);
        float diff2 = max(dot(N, L2), 0.0);
        vec3 light2 = vec3(0.45, 0.55, 0.70) * diff2 * 0.25;

        vec3 baseColor = uColor.rgb;
        vec3 stress = stressColor(uStress);
        baseColor = mix(baseColor, stress, clamp(uStressOverlay, 0.0, 1.0) * 0.88);

        // Selection rim/fresnel effect
        if (uSelected > 0.5) {
            float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0);
            vec3 rimColor = vec3(0.3, 0.6, 1.0);
            baseColor = mix(baseColor, rimColor, fresnel * 0.6 + 0.08);
        }

        vec3 color = baseColor * (ambient + light1 + light2);

        // Gamma correction (linear -> sRGB)
        color = pow(color, vec3(1.0 / 2.2));

        gl_FragColor = vec4(color, uColor.a);
    }
)";

static const char *kLineVertSrc = R"(
    attribute vec3 aPos;
    attribute vec4 aColor;
    uniform mat4 uMVP;
    uniform float uPointSize;
    varying vec4 vColor;
    void main() {
        gl_Position = uMVP * vec4(aPos, 1.0);
        gl_PointSize = uPointSize;
        vColor = aColor;
    }
)";

static const char *kLineFragSrc = R"(
    varying vec4 vColor;
    void main() {
        gl_FragColor = vColor;
    }
)";

// Outline vertex shader: inflates along normal for selection outline
static const char *kOutlineVertSrc = R"(
    attribute vec3 aPos;
    attribute vec3 aNormal;
    uniform mat4 uMVP;
    uniform float uOutlineWidth;
    void main() {
        vec3 inflated = aPos + normalize(aNormal) * uOutlineWidth;
        gl_Position = uMVP * vec4(inflated, 1.0);
    }
)";

static const char *kOutlineFragSrc = R"(
    uniform vec4 uOutlineColor;
    void main() {
        gl_FragColor = uOutlineColor;
    }
)";

// Ground plane vertex/fragment for subtle shadow/gradient
static const char *kGroundVertSrc = R"(
    attribute vec3 aPos;
    attribute vec2 aUV;
    uniform mat4 uMVP;
    varying vec2 vUV;
    void main() {
        gl_Position = uMVP * vec4(aPos, 1.0);
        vUV = aUV;
    }
)";

static const char *kGroundFragSrc = R"(
    varying vec2 vUV;
    uniform vec4 uPlaneColor;
    void main() {
        // Radial fade from center
        float dist = length(vUV);
        float alpha = uPlaneColor.a * (1.0 - smoothstep(0.3, 1.0, dist));
        gl_FragColor = vec4(uPlaneColor.rgb, alpha);
    }
)";

// ============================================================================
// Constructor / Destructor
// ============================================================================

Canvas3dWidget::Canvas3dWidget(QWidget *parent)
    : QOpenGLWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    // Request 4x MSAA for smooth edges
    QSurfaceFormat fmt = format();
    fmt.setSamples(4);
    setFormat(fmt);

    // Create tool compartment overlay
    toolCompartment_ = new Tool3dCompartment(this);
    toolCompartment_->move(8, 8);
    toolCompartment_->show();

    createOverlayCompartments();
    layoutOverlayCompartments();

    connect(toolCompartment_, &Tool3dCompartment::toolChanged, this, [this](Tool3d tool) {
        setActiveTool(tool);
    });

    connect(toolCompartment_, &Tool3dCompartment::primitiveRequested, this, [this](Primitive3dKind primitive) {
        emit primitiveRequested(primitive);
    });

    connect(toolCompartment_, &Tool3dCompartment::booleanRequested, this, [this](Boolean3dOp op) {
        emit booleanRequested(op);
    });

    // Sculpt brush parameter signals
    connect(toolCompartment_, &Tool3dCompartment::sculptBrushRadiusChanged, this, [this](float r) {
        setSculptBrushRadius(r);
    });
    connect(toolCompartment_, &Tool3dCompartment::sculptBrushStrengthChanged, this, [this](float s) {
        setSculptBrushStrength(s);
    });
    connect(toolCompartment_, &Tool3dCompartment::sculptMirrorXChanged, this, [this](bool on) {
        setSculptMirrorX(on);
    });
    connect(toolCompartment_, &Tool3dCompartment::sculptMirrorYChanged, this, [this](bool on) {
        setSculptMirrorY(on);
    });
    connect(toolCompartment_, &Tool3dCompartment::sculptMirrorZChanged, this, [this](bool on) {
        setSculptMirrorZ(on);
    });
    connect(toolCompartment_, &Tool3dCompartment::sculptDyntopoChanged, this, [this](bool on) {
        sculptEngine_.setDyntopoEnabled(on);
    });

    connect(this, &Canvas3dWidget::selectionChanged, this, [this](const QList<int> &) {
        refreshToolCompartmentContext();
    });
    connect(this, &Canvas3dWidget::faceModeChanged, this, [this](bool) {
        refreshToolCompartmentContext();
    });

    stressAnimTimer_ = new QTimer(this);
    stressAnimTimer_->setInterval(16);
    connect(stressAnimTimer_, &QTimer::timeout, this, [this]() {
        if (!stressAnimationEnabled_) return;
        if (!stressElapsedTimer_.isValid()) {
            stressElapsedTimer_.start();
            return;
        }
        const qint64 elapsedMs = stressElapsedTimer_.restart();
        stressTimeSec_ += float(elapsedMs) * 0.001f;
        update();
    });

    // Mode-change toast timer (fades out over ~0.6s)
    modeToastTimer_ = new QTimer(this);
    modeToastTimer_->setInterval(30);
    connect(modeToastTimer_, &QTimer::timeout, this, [this]() {
        modeToastOpacity_ -= 0.04f;
        if (modeToastOpacity_ <= 0.0f) {
            modeToastOpacity_ = 0.0f;
            modeToastTimer_->stop();
        }
        update();
    });

    // Load persisted sculpt preferences
    {
        QSettings s;
        s.beginGroup(QStringLiteral("Canvas3d"));
        sculptBrushRadius_ = s.value(QStringLiteral("sculptBrushRadius"), 10.0f).toFloat();
        sculptBrushStrength_ = s.value(QStringLiteral("sculptBrushStrength"), 0.3f).toFloat();
        sculptMirrorX_ = s.value(QStringLiteral("sculptMirrorX"), false).toBool();
        sculptMirrorY_ = s.value(QStringLiteral("sculptMirrorY"), false).toBool();
        sculptMirrorZ_ = s.value(QStringLiteral("sculptMirrorZ"), false).toBool();
        showWireframe_ = s.value(QStringLiteral("showWireframe"), true).toBool();
        s.endGroup();
    }

    refreshToolCompartmentContext();
}

Canvas3dWidget::~Canvas3dWidget() {
    // Save sculpt preferences
    {
        QSettings s;
        s.beginGroup(QStringLiteral("Canvas3d"));
        s.setValue(QStringLiteral("sculptBrushRadius"), sculptBrushRadius_);
        s.setValue(QStringLiteral("sculptBrushStrength"), sculptBrushStrength_);
        s.setValue(QStringLiteral("sculptMirrorX"), sculptMirrorX_);
        s.setValue(QStringLiteral("sculptMirrorY"), sculptMirrorY_);
        s.setValue(QStringLiteral("sculptMirrorZ"), sculptMirrorZ_);
        s.setValue(QStringLiteral("showWireframe"), showWireframe_);
        s.endGroup();
    }

    if (stressAnimTimer_) stressAnimTimer_->stop();
    makeCurrent();
    for (auto &gpu : objectGpu_) {
        if (gpu.vbo.isCreated()) gpu.vbo.destroy();
        if (gpu.ibo.isCreated()) gpu.ibo.destroy();
        if (gpu.wireVbo.isCreated()) gpu.wireVbo.destroy();
    }
    if (gridVbo_.isCreated()) gridVbo_.destroy();
    if (axesVbo_.isCreated()) axesVbo_.destroy();
    if (faceVbo_.isCreated()) faceVbo_.destroy();
    if (faceIbo_.isCreated()) faceIbo_.destroy();
    if (groundVbo_.isCreated()) groundVbo_.destroy();
    delete meshShader_;
    delete lineShader_;
    delete outlineShader_;
    delete groundShader_;
    delete matcapShader_;
    if (matcapTexture_ != 0)
        glDeleteTextures(1, &matcapTexture_);
    if (gradientVbo_.isCreated()) gradientVbo_.destroy();
    doneCurrent();
}

// ============================================================================
// Scene Management
// ============================================================================

void Canvas3dWidget::setScene(Scene3dDocument *scene) {
    scene_ = scene;
    if (scene_) {
        buildPlateSize_ = scene_->buildPlateSize();
        cameraDist_ = scene_->cameraDistance();
        cameraYaw_ = scene_->cameraYaw();
        cameraPitch_ = scene_->cameraPitch();
        cameraTarget_ = scene_->cameraTarget();
    }
    rebuildFromScene();
    refreshToolCompartmentContext();
}

void Canvas3dWidget::rebuildFromScene() {
    if (!isValid()) return;
    makeCurrent();
    rebuildObjectBuffers();
    if (faceMode_) rebuildFaceBuffers();
    doneCurrent();
    update();
}

// ============================================================================
// Tool Mode
// ============================================================================

void Canvas3dWidget::setActiveTool(Tool3d tool) {
    if (activeTool_ == tool) return;

    const bool isFaceTool = (tool == Tool3d::FaceSelect || tool == Tool3d::Extrude ||
                             tool == Tool3d::Inset || tool == Tool3d::LoopCut || tool == Tool3d::Knife);
    const bool isSculptTool = (tool == Tool3d::SculptGrab || tool == Tool3d::SculptSmooth ||
                               tool == Tool3d::SculptInflate || tool == Tool3d::SculptFlatten ||
                               tool == Tool3d::SculptCrease || tool == Tool3d::SculptPinch ||
                               tool == Tool3d::SculptClay || tool == Tool3d::SculptScrape);

    if (isFaceTool && !faceMode_) {
        if (!scene_ || scene_->selectedIndices().isEmpty()) {
            QToolTip::showText(QCursor::pos(), QStringLiteral("Select an object first to enter Face Mode."), this);
            if (toolCompartment_) toolCompartment_->setActiveTool(activeTool_);
            return;
        }
        enterFaceMode(scene_->selectedIndices().first());
    } else if (!isFaceTool && faceMode_) {
        exitFaceMode();
    }

    // Auto-enter/exit sculpt mode
    if (isSculptTool && !sculptMode_) {
        if (!scene_ || scene_->selectedIndices().isEmpty()) {
            QToolTip::showText(QCursor::pos(), QStringLiteral("Select an object first to enter Sculpt Mode."), this);
            if (toolCompartment_) toolCompartment_->setActiveTool(activeTool_);
            return;
        }
        enterSculptMode();
    } else if (!isSculptTool && sculptMode_) {
        exitSculptMode();
    }

    activeTool_ = tool;
    if (toolCompartment_) toolCompartment_->setActiveTool(tool);

    setCursor(tool == Tool3d::Knife ? Qt::CrossCursor :
              tool == Tool3d::LoopCut ? Qt::CrossCursor :
              tool == Tool3d::Bevel ? Qt::SizeVerCursor :
              tool == Tool3d::Extrude ? Qt::SizeVerCursor :
              tool == Tool3d::Measure ? Qt::CrossCursor :
              isSculptTool ? Qt::CrossCursor : Qt::ArrowCursor);
    emit toolChanged(tool);
    syncOverlayState();
    refreshToolCompartmentContext();
    update();
}

void Canvas3dWidget::enterFaceMode(int objectIndex) {
    if (!scene_ || objectIndex < 0 || objectIndex >= scene_->objectCount()) return;

    if (faceMode_ && faceEditObjectIndex_ == objectIndex) {
        return;
    }

    faceMode_ = true;
    faceEditObjectIndex_ = objectIndex;
    editMesh_ = HEdgeMesh::fromTriangleMesh(scene_->object(objectIndex).originalMesh);
    faceUndoStack_.clear();
    faceRedoStack_.clear();

    // Show mode toast
    modeToastText_ = QStringLiteral("Edit Mode");
    modeToastColor_ = QColor(255, 150, 58);
    modeToastOpacity_ = 1.0f;
    if (modeToastTimer_) modeToastTimer_->start();

    makeCurrent();
    rebuildFaceBuffers();
    doneCurrent();
    emit faceModeChanged(true);
    syncOverlayState();
    refreshToolCompartmentContext();
    update();
}

void Canvas3dWidget::exitFaceMode() {
    if (!faceMode_) return;
    faceMode_ = false;
    faceEditObjectIndex_ = -1;
    editMesh_ = HEdgeMesh();
    hoveredFace_ = -1;
    faceUndoStack_.clear();
    faceRedoStack_.clear();

    // Show mode toast
    modeToastText_ = QStringLiteral("Object Mode");
    modeToastColor_ = QColor(112, 186, 255);
    modeToastOpacity_ = 1.0f;
    if (modeToastTimer_) modeToastTimer_->start();

    makeCurrent();
    if (faceVbo_.isCreated()) faceVbo_.destroy();
    if (faceIbo_.isCreated()) faceIbo_.destroy();
    faceIndexCount_ = 0;
    doneCurrent();
    emit faceModeChanged(false);
    syncOverlayState();
    refreshToolCompartmentContext();
    update();
}

void Canvas3dWidget::refreshToolCompartmentContext() {
    if (!toolCompartment_) return;
    const int selectedCount = scene_ ? scene_->selectedIndices().size() : 0;
    toolCompartment_->setContext(selectedCount, faceMode_, sculptMode_);
}

void Canvas3dWidget::commitFaceEdits() {
    if (!faceMode_ || !scene_ || faceEditObjectIndex_ < 0) return;

    // Push undo snapshot before committing
    faceUndoStack_.append(editMesh_);
    if (faceUndoStack_.size() > 32)
        faceUndoStack_.removeFirst();
    faceRedoStack_.clear();

    applyFaceEditsToScene();
}

void Canvas3dWidget::applyFaceEditsToScene() {
    if (!faceMode_ || !scene_ || faceEditObjectIndex_ < 0) return;

    auto &obj = scene_->object(faceEditObjectIndex_);
    obj.originalMesh = editMesh_.toTriangleMesh();
    obj.transformedMesh = obj.originalMesh;

    makeCurrent();
    rebuildObjectBuffers();
    rebuildFaceBuffers();
    doneCurrent();
    update();
    emit faceEditCompleted();
    emit sceneModified();
}

// ============================================================================
// Camera
// ============================================================================

void Canvas3dWidget::setCameraDistance(float d) { cameraDist_ = qMax(1.0f, d); update(); }
void Canvas3dWidget::setCameraYaw(float y) { cameraYaw_ = y; update(); }
void Canvas3dWidget::setCameraPitch(float p) { cameraPitch_ = qBound(-89.0f, p, 89.0f); update(); }
void Canvas3dWidget::setCameraTarget(const QVector3D &t) { cameraTarget_ = t; update(); }

void Canvas3dWidget::setShowGrid(bool on) { showGrid_ = on; update(); }
void Canvas3dWidget::setBuildPlateSize(const QVector3D &size) {
    buildPlateSize_ = size;
    update();
}

void Canvas3dWidget::setHudReservedMargins(int left, int top, int right, int bottom) {
    hudReservedLeft_ = qMax(0, left);
    hudReservedTop_ = qMax(0, top);
    hudReservedRight_ = qMax(0, right);
    hudReservedBottom_ = qMax(0, bottom);
    layoutOverlayCompartments();
    update();
}

float Canvas3dWidget::computeObjectStressNormalized(int objectIndex) const {
    if (!scene_ || objectIndex < 0 || objectIndex >= scene_->objectCount()) {
        return 0.0f;
    }
    const auto &obj = scene_->object(objectIndex);
    float stress = stress_overlay_simulator::computeNormalizedStress(obj, stressTimeSec_);

    float presetScale = 1.0f;
    int presetIndex = obj.stressMaterialPreset;
    if (presetIndex < 0 || presetIndex > 2) {
        presetIndex = static_cast<int>(stressMaterialPreset_);
    }

    switch (static_cast<StressMaterialPreset>(presetIndex)) {
    case StressMaterialPreset::Acrylic:
        presetScale = 1.15f;
        break;
    case StressMaterialPreset::Aluminum:
        presetScale = 1.0f;
        break;
    case StressMaterialPreset::Steel:
        presetScale = 0.78f;
        break;
    }

    return qBound(0.0f, stress * presetScale, 1.0f);
}

QMatrix4x4 Canvas3dWidget::viewMatrix() const {
    QMatrix4x4 view;
    float yawRad = qDegreesToRadians(cameraYaw_);
    float pitchRad = qDegreesToRadians(cameraPitch_);
    QVector3D eye(
        cameraDist_ * qCos(pitchRad) * qCos(yawRad),
        cameraDist_ * qCos(pitchRad) * qSin(yawRad),
        cameraDist_ * qSin(pitchRad)
    );
    eye += cameraTarget_;
    view.lookAt(eye, cameraTarget_, QVector3D(0, 0, 1));
    return view;
}

QMatrix4x4 Canvas3dWidget::projectionMatrix() const {
    QMatrix4x4 proj;
    float aspect = width() > 0 ? float(width()) / float(height()) : 1.0f;
    if (orthoProjection_) {
        float orthoHalf = cameraDist_ * 0.5f;
        proj.ortho(-orthoHalf * aspect, orthoHalf * aspect,
                   -orthoHalf, orthoHalf, 0.1f, 10000.0f);
    } else {
        proj.perspective(cameraFov_, aspect, 0.1f, 10000.0f);
    }
    return proj;
}

// ============================================================================
// OpenGL Init
// ============================================================================

void Canvas3dWidget::initializeGL() {
    initializeOpenGLFunctions();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    ensureShaders();
}

void Canvas3dWidget::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
    Q_UNUSED(w)
    Q_UNUSED(h)
    layoutOverlayCompartments();
}

void Canvas3dWidget::ensureShaders() {
    if (shadersReady_) return;

    auto linkShader = [](QOpenGLShaderProgram *prog, const char *name) {
        if (!prog->link())
            qWarning("[3D] Shader '%s' link failed: %s", name,
                     qPrintable(prog->log()));
    };

    meshShader_ = new QOpenGLShaderProgram(this);
    meshShader_->addShaderFromSourceCode(QOpenGLShader::Vertex, kMeshVertSrc);
    meshShader_->addShaderFromSourceCode(QOpenGLShader::Fragment, kMeshFragSrc);
    linkShader(meshShader_, "mesh");

    lineShader_ = new QOpenGLShaderProgram(this);
    lineShader_->addShaderFromSourceCode(QOpenGLShader::Vertex, kLineVertSrc);
    lineShader_->addShaderFromSourceCode(QOpenGLShader::Fragment, kLineFragSrc);
    linkShader(lineShader_, "line");

    outlineShader_ = new QOpenGLShaderProgram(this);
    outlineShader_->addShaderFromSourceCode(QOpenGLShader::Vertex, kOutlineVertSrc);
    outlineShader_->addShaderFromSourceCode(QOpenGLShader::Fragment, kOutlineFragSrc);
    linkShader(outlineShader_, "outline");

    groundShader_ = new QOpenGLShaderProgram(this);
    groundShader_->addShaderFromSourceCode(QOpenGLShader::Vertex, kGroundVertSrc);
    groundShader_->addShaderFromSourceCode(QOpenGLShader::Fragment, kGroundFragSrc);
    linkShader(groundShader_, "ground");

    // Matcap shader (defined in canvas_3d_sculpt.cpp)
    matcapShader_ = new QOpenGLShaderProgram(this);
    matcapShader_->addShaderFromSourceCode(QOpenGLShader::Vertex, kMatcapVertSrc_sculpt);
    matcapShader_->addShaderFromSourceCode(QOpenGLShader::Fragment, kMatcapFragSrc_sculpt);
    linkShader(matcapShader_, "matcap");

    shadersReady_ = true;
}

// ============================================================================
// Painting
// ============================================================================

void Canvas3dWidget::paintGL() {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    ensureShaders();

    // â”€â”€ 1. Gradient background (no depth test) â”€â”€
    glDisable(GL_DEPTH_TEST);
    drawGradientBackground();
    glEnable(GL_DEPTH_TEST);

    QMatrix4x4 view = viewMatrix();
    QMatrix4x4 proj = projectionMatrix();
    QMatrix4x4 vp = proj * view;

    // Compute camera eye position for specular
    float yawRad = qDegreesToRadians(cameraYaw_);
    float pitchRad = qDegreesToRadians(cameraPitch_);
    QVector3D eyePos(
        cameraDist_ * qCos(pitchRad) * qCos(yawRad) + cameraTarget_.x(),
        cameraDist_ * qCos(pitchRad) * qSin(yawRad) + cameraTarget_.y(),
        cameraDist_ * qSin(pitchRad) + cameraTarget_.z()
    );

    // â”€â”€ 2. Scene environment â”€â”€
    if (showGrid_) {
        drawGroundPlane(vp);
        drawGrid(vp);
        drawBuildPlate(vp);
    }
    drawAxes(vp);

    // â”€â”€ 3. Solid objects with PBR-ish lighting â”€â”€
    QVector3D lightDir1 = QVector3D(0.6f, 0.35f, 0.75f).normalized();
    QVector3D lightDir2 = QVector3D(-0.5f, -0.3f, 0.4f).normalized();

    if (scene_ && meshShader_) {
        bool drawSolid = (viewportShading_ != ViewportShading::Wireframe);
        bool useMatcap = (viewportShading_ == ViewportShading::Material) && matcapShader_;
        if (drawSolid) {

        if (useMatcap) {
            // ── Matcap rendering path ──
            ensureMatcapTexture();
            matcapShader_->bind();

            QMatrix4x4 modelView;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, matcapTexture_);
            matcapShader_->setUniformValue("uMatcap", 0);

            for (int i = 0; i < scene_->objectCount(); ++i) {
                if (i >= objectGpu_.size() || !objectGpu_[i].valid) continue;
                const auto &obj = scene_->object(i);
                if (!obj.visible) continue;

                QMatrix4x4 model;
                model.translate(obj.position);
                model.rotate(obj.rotation.x(), 1, 0, 0);
                model.rotate(obj.rotation.y(), 0, 1, 0);
                model.rotate(obj.rotation.z(), 0, 0, 1);
                model.scale(obj.scaleFactors);

                QMatrix4x4 mvp = vp * model;
                modelView = view * model;
                matcapShader_->setUniformValue("uMVP", mvp);
                matcapShader_->setUniformValue("uModelView", modelView);
                matcapShader_->setUniformValue("uSelected", scene_->isSelected(i) ? 1.0f : 0.0f);

                auto &gpu = objectGpu_[i];
                gpu.vbo.bind();
                matcapShader_->enableAttributeArray("aPos");
                matcapShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 6 * sizeof(float));
                matcapShader_->enableAttributeArray("aNormal");
                matcapShader_->setAttributeBuffer("aNormal", GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

                gpu.ibo.bind();
                glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);

                gpu.vbo.release();
                gpu.ibo.release();
            }
            matcapShader_->release();
        } else {
            // ── Standard PBR-ish rendering path ──
        meshShader_->bind();
        meshShader_->setUniformValue("uLightDir", lightDir1);
        meshShader_->setUniformValue("uLightDir2", lightDir2);
        meshShader_->setUniformValue("uViewPos", eyePos);
        meshShader_->setUniformValue("uStressOverlay", stressOverlayEnabled_ ? 1.0f : 0.0f);

        for (int i = 0; i < scene_->objectCount(); ++i) {
            if (i >= objectGpu_.size() || !objectGpu_[i].valid) continue;
            const auto &obj = scene_->object(i);
            if (!obj.visible) continue;

            QMatrix4x4 model;
            model.translate(obj.position);
            model.rotate(obj.rotation.x(), 1, 0, 0);
            model.rotate(obj.rotation.y(), 0, 1, 0);
            model.rotate(obj.rotation.z(), 0, 0, 1);
            model.scale(obj.scaleFactors);

            QMatrix4x4 mvp = vp * model;
            meshShader_->setUniformValue("uMVP", mvp);
            meshShader_->setUniformValue("uModel", model);

            bool selected = scene_->isSelected(i);
            meshShader_->setUniformValue("uSelected", selected ? 1.0f : 0.0f);
            meshShader_->setUniformValue("uStress", computeObjectStressNormalized(i));

            QVector4D color(obj.color.redF(), obj.color.greenF(), obj.color.blueF(), 1.0f);
            meshShader_->setUniformValue("uColor", color);

            auto &gpu = objectGpu_[i];
            gpu.vbo.bind();
            meshShader_->enableAttributeArray("aPos");
            meshShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 6 * sizeof(float));
            meshShader_->enableAttributeArray("aNormal");
            meshShader_->setAttributeBuffer("aNormal", GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

            gpu.ibo.bind();
            glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);

            gpu.vbo.release();
            gpu.ibo.release();
        }
        meshShader_->release();
        } // end else (standard rendering path)
        } // end drawSolid
        // â”€â”€ 4. Selection outlines (inflated mesh, front-face culled) â”€â”€
        for (int i = 0; i < scene_->objectCount(); ++i) {
            if (scene_->isSelected(i)) {
                drawSelectionOutline(vp, i);
            }
        }
        // Hover outline (dimmer) for non-selected object under cursor
        if (!faceMode_ && !sculptMode_ && hoveredObjectIndex_ >= 0
            && hoveredObjectIndex_ < scene_->objectCount()
            && !scene_->isSelected(hoveredObjectIndex_)) {
            drawHoverOutline(vp, hoveredObjectIndex_);
        }

        // â”€â”€ 5. Wireframe edge overlay â”€â”€
        if (showWireframe_ || viewportShading_ == ViewportShading::Wireframe) {
            drawWireframeOverlay(vp);
        }

        // â”€â”€ Transform gizmo for move/rotate/scale â”€â”€
        if (!faceMode_ && (activeTool_ == Tool3d::Move || activeTool_ == Tool3d::Rotate || activeTool_ == Tool3d::Scale)) {
            drawTransformGizmo(vp);
        }
    }

    // â”€â”€ 6. Face highlights in face mode â”€â”€
    if (faceMode_) {
        drawFaceHighlights(vp, eyePos);
        drawVertexHighlights(vp);
        drawEdgeHighlights(vp);
    }

    // Sculpt brush cursor
    if (sculptMode_) {
        drawSculptBrushCursor(vp);
    }

    // â”€â”€ 7. Orientation gizmo (corner widget) â”€â”€
    drawOrientationGizmo();

    // â”€â”€ 8. 2D HUD overlay (QPainter) â”€â”€
    drawViewportHud();

    // Box selection rectangle overlay
    drawBoxSelectRect();
}

// ============================================================================
// Grid, Axes, Build Plate Drawing
// ============================================================================

void Canvas3dWidget::drawGrid(const QMatrix4x4 &vp) {
    if (!lineShader_) return;

    // Rebuild grid only when build plate size changes
    if (gridDirty_ || lastGridBuildPlateSize_ != buildPlateSize_) {
        QVector<float> lines;
        float halfW = buildPlateSize_.x() / 2.0f;
        float halfD = buildPlateSize_.y() / 2.0f;
        float halfMax = qMax(halfW, halfD);
        float step = 10.0f;
        float majorStep = 50.0f; // every 5th line is a major line

        // Grid lines with distance-fade + major/minor + axis-colored center lines
        auto gridLine = [&](float x1, float y1, float x2, float y2,
                            bool isMajor, bool isXAxis, bool isYAxis) {
            float cx1 = x1 / halfMax, cy1 = y1 / halfMax;
            float cx2 = x2 / halfMax, cy2 = y2 / halfMax;
            float d1 = qMin(1.0f, std::sqrt(cx1*cx1 + cy1*cy1));
            float d2 = qMin(1.0f, std::sqrt(cx2*cx2 + cy2*cy2));

            float baseAlpha = isMajor ? 0.42f : 0.18f;
            float a1 = baseAlpha * (1.0f - d1 * 0.55f);
            float a2 = baseAlpha * (1.0f - d2 * 0.55f);

            float r, g, b;
            if (isXAxis) {
                r = 0.60f; g = 0.18f; b = 0.18f;
                a1 = 0.65f; a2 = 0.40f;
            } else if (isYAxis) {
                r = 0.18f; g = 0.55f; b = 0.18f;
                a1 = 0.65f; a2 = 0.40f;
            } else {
                r = 0.32f; g = 0.36f; b = 0.42f;
            }

            lines << x1 << y1 << 0.0f << r << g << b << a1;
            lines << x2 << y2 << 0.0f << r << g << b << a2;
        };

        for (float y = -halfD; y <= halfD + 0.01f; y += step) {
            bool isXAxis = std::fabs(y) < 0.5f;
            bool isMajor = isXAxis || std::fmod(std::fabs(y) + 0.5f, majorStep) < 1.0f;
            gridLine(-halfW, y, halfW, y, isMajor, isXAxis, false);
        }
        for (float x = -halfW; x <= halfW + 0.01f; x += step) {
            bool isYAxis = std::fabs(x) < 0.5f;
            bool isMajor = isYAxis || std::fmod(std::fabs(x) + 0.5f, majorStep) < 1.0f;
            gridLine(x, -halfD, x, halfD, isMajor, false, isYAxis);
        }

        if (!gridVbo_.isCreated()) gridVbo_.create();
        gridVbo_.bind();
        gridVbo_.allocate(lines.constData(), lines.size() * int(sizeof(float)));
        gridVbo_.release();
        gridVertexCount_ = lines.size() / 7;
        lastGridBuildPlateSize_ = buildPlateSize_;
        gridDirty_ = false;
    }

    if (gridVertexCount_ <= 0) return;

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", vp);

    gridVbo_.bind();
    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glDrawArrays(GL_LINES, 0, gridVertexCount_);

    gridVbo_.release();
    lineShader_->release();
}

void Canvas3dWidget::drawAxes(const QMatrix4x4 &vp) {
    if (!lineShader_) return;

    float len = 30.0f;
    float axes[] = {
        // X axis (red)
        0, 0, 0,   1.0f, 0.2f, 0.2f, 1.0f,
        len, 0, 0, 1.0f, 0.2f, 0.2f, 1.0f,
        // Y axis (green)
        0, 0, 0,   0.2f, 1.0f, 0.2f, 1.0f,
        0, len, 0, 0.2f, 1.0f, 0.2f, 1.0f,
        // Z axis (blue)
        0, 0, 0,   0.3f, 0.3f, 1.0f, 1.0f,
        0, 0, len, 0.3f, 0.3f, 1.0f, 1.0f,
    };

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", vp);

    if (!axesVbo_.isCreated()) axesVbo_.create();
    axesVbo_.bind();
    axesVbo_.allocate(axes, sizeof(axes));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(2.0f);
    glDrawArrays(GL_LINES, 0, 6);

    axesVbo_.release();
    lineShader_->release();
}

void Canvas3dWidget::drawTransformGizmo(const QMatrix4x4 &vp) {
    if (!lineShader_ || !scene_ || scene_->selectedIndices().isEmpty()) return;

    const int idx = scene_->selectedIndices().first();
    if (idx < 0 || idx >= scene_->objectCount()) return;

    const QVector3D origin = scene_->object(idx).position;
    const float len = qMax(12.0f, cameraDist_ * 0.12f);
    const QVector3D xEnd = origin + QVector3D(len, 0.0f, 0.0f);
    const QVector3D yEnd = origin + QVector3D(0.0f, len, 0.0f);
    const QVector3D zEnd = origin + QVector3D(0.0f, 0.0f, len);

    auto axisColor = [this](GizmoAxis axis, const QVector4D &base) {
        if (activeGizmoAxis_ == axis) return QVector4D(1.0f, 0.95f, 0.2f, 1.0f);
        if (hoveredGizmoAxis_ == axis) return QVector4D(base.x() * 1.2f, base.y() * 1.2f, base.z() * 1.2f, 1.0f);
        return base;
    };

    const QVector4D cx = axisColor(GizmoAxis::X, QVector4D(1.0f, 0.2f, 0.2f, 1.0f));
    const QVector4D cy = axisColor(GizmoAxis::Y, QVector4D(0.2f, 1.0f, 0.2f, 1.0f));
    const QVector4D cz = axisColor(GizmoAxis::Z, QVector4D(0.3f, 0.3f, 1.0f, 1.0f));

    float lines[] = {
        origin.x(), origin.y(), origin.z(), cx.x(), cx.y(), cx.z(), cx.w(),
        xEnd.x(), xEnd.y(), xEnd.z(), cx.x(), cx.y(), cx.z(), cx.w(),
        origin.x(), origin.y(), origin.z(), cy.x(), cy.y(), cy.z(), cy.w(),
        yEnd.x(), yEnd.y(), yEnd.z(), cy.x(), cy.y(), cy.z(), cy.w(),
        origin.x(), origin.y(), origin.z(), cz.x(), cz.y(), cz.z(), cz.w(),
        zEnd.x(), zEnd.y(), zEnd.z(), cz.x(), cz.y(), cz.z(), cz.w(),
    };

    float endPts[] = {
        xEnd.x(), xEnd.y(), xEnd.z(), cx.x(), cx.y(), cx.z(), cx.w(),
        yEnd.x(), yEnd.y(), yEnd.z(), cy.x(), cy.y(), cy.z(), cy.w(),
        zEnd.x(), zEnd.y(), zEnd.z(), cz.x(), cz.y(), cz.z(), cz.w(),
    };

    QVector<float> moveArrowHeads;
    if (activeTool_ == Tool3d::Move) {
        moveArrowHeads.reserve(6 * 2 * 7);
        const float headLen = len * 0.12f;
        auto emitHead = [&](const QVector3D &tip, const QVector3D &axis, const QVector3D &ortho, const QVector4D &c) {
            QVector3D a = tip - axis * headLen + ortho * headLen * 0.6f;
            QVector3D b = tip - axis * headLen - ortho * headLen * 0.6f;
            moveArrowHeads << tip.x() << tip.y() << tip.z() << c.x() << c.y() << c.z() << c.w();
            moveArrowHeads << a.x() << a.y() << a.z() << c.x() << c.y() << c.z() << c.w();
            moveArrowHeads << tip.x() << tip.y() << tip.z() << c.x() << c.y() << c.z() << c.w();
            moveArrowHeads << b.x() << b.y() << b.z() << c.x() << c.y() << c.z() << c.w();
        };

        emitHead(xEnd, QVector3D(1, 0, 0), QVector3D(0, 1, 0), cx);
        emitHead(yEnd, QVector3D(0, 1, 0), QVector3D(0, 0, 1), cy);
        emitHead(zEnd, QVector3D(0, 0, 1), QVector3D(1, 0, 0), cz);
    }

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", vp);

    QOpenGLBuffer tmpBuf(QOpenGLBuffer::VertexBuffer);
    tmpBuf.create();
    tmpBuf.bind();
    tmpBuf.allocate(lines, sizeof(lines));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(4.0f);
    glDrawArrays(GL_LINES, 0, 6);

    if (!moveArrowHeads.isEmpty()) {
        tmpBuf.allocate(moveArrowHeads.constData(), int(moveArrowHeads.size() * sizeof(float)));
        lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
        lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));
        glLineWidth(3.0f);
        glDrawArrays(GL_LINES, 0, moveArrowHeads.size() / 7);
    }

    if (activeTool_ != Tool3d::Rotate) {
        QVector<float> endCrosses;
        endCrosses.reserve(3 * 6 * 7);

        const float crossSize = (activeTool_ == Tool3d::Scale) ? (len * 0.08f) : (len * 0.05f);
        auto emitCross = [&](const QVector3D &center, const QVector4D &c, bool emphasizeScale) {
            QVector3D x0 = center + QVector3D(-crossSize, 0.0f, 0.0f);
            QVector3D x1 = center + QVector3D(crossSize, 0.0f, 0.0f);
            QVector3D y0 = center + QVector3D(0.0f, -crossSize, 0.0f);
            QVector3D y1 = center + QVector3D(0.0f, crossSize, 0.0f);
            QVector3D z0 = center + QVector3D(0.0f, 0.0f, -crossSize);
            QVector3D z1 = center + QVector3D(0.0f, 0.0f, crossSize);

            auto addSeg = [&](const QVector3D &a, const QVector3D &b, const QVector4D &col) {
                endCrosses << a.x() << a.y() << a.z() << col.x() << col.y() << col.z() << col.w();
                endCrosses << b.x() << b.y() << b.z() << col.x() << col.y() << col.z() << col.w();
            };

            addSeg(x0, x1, c);
            addSeg(y0, y1, c);
            if (emphasizeScale) {
                addSeg(z0, z1, QVector4D(1.0f, 1.0f, 1.0f, 0.9f));
            }
        };

        emitCross(xEnd, cx, activeTool_ == Tool3d::Scale);
        emitCross(yEnd, cy, activeTool_ == Tool3d::Scale);
        emitCross(zEnd, cz, activeTool_ == Tool3d::Scale);

        tmpBuf.allocate(endCrosses.constData(), int(endCrosses.size() * sizeof(float)));
        lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
        lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));
        glLineWidth((activeTool_ == Tool3d::Scale) ? 4.0f : 3.0f);
        glDrawArrays(GL_LINES, 0, endCrosses.size() / 7);
    }

    if (activeTool_ == Tool3d::Rotate) {
        constexpr int kSegments = 64;
        constexpr float kTau = 6.2831853071795864769f;
        const float radius = len * 0.7f;

        auto drawRing = [&](GizmoAxis axis, const QVector4D &c) {
            QVector<float> ring;
            ring.reserve(kSegments * 2 * 7);
            for (int i = 0; i < kSegments; ++i) {
                float a0 = (float(i) / kSegments) * kTau;
                float a1 = (float(i + 1) / kSegments) * kTau;

                QVector3D p0;
                QVector3D p1;
                if (axis == GizmoAxis::X) {
                    p0 = origin + QVector3D(0.0f, std::cos(a0) * radius, std::sin(a0) * radius);
                    p1 = origin + QVector3D(0.0f, std::cos(a1) * radius, std::sin(a1) * radius);
                } else if (axis == GizmoAxis::Y) {
                    p0 = origin + QVector3D(std::cos(a0) * radius, 0.0f, std::sin(a0) * radius);
                    p1 = origin + QVector3D(std::cos(a1) * radius, 0.0f, std::sin(a1) * radius);
                } else {
                    p0 = origin + QVector3D(std::cos(a0) * radius, std::sin(a0) * radius, 0.0f);
                    p1 = origin + QVector3D(std::cos(a1) * radius, std::sin(a1) * radius, 0.0f);
                }

                ring << p0.x() << p0.y() << p0.z() << c.x() << c.y() << c.z() << c.w();
                ring << p1.x() << p1.y() << p1.z() << c.x() << c.y() << c.z() << c.w();
            }

            tmpBuf.allocate(ring.constData(), int(ring.size() * sizeof(float)));
            lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
            lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));
            glLineWidth((activeGizmoAxis_ == axis) ? 4.0f : ((hoveredGizmoAxis_ == axis) ? 3.0f : 2.0f));
            glDrawArrays(GL_LINES, 0, ring.size() / 7);
        };

        drawRing(GizmoAxis::X, cx);
        drawRing(GizmoAxis::Y, cy);
        drawRing(GizmoAxis::Z, cz);
    }

    tmpBuf.release();
    tmpBuf.destroy();
    lineShader_->release();
    glLineWidth(1.0f);
}

void Canvas3dWidget::drawBuildPlate(const QMatrix4x4 &vp) {
    if (!lineShader_) return;

    float halfW = buildPlateSize_.x() / 2.0f;
    float halfD = buildPlateSize_.y() / 2.0f;

    // Brighter, slightly cyan-tinted border
    float r = 0.35f, g = 0.45f, b = 0.52f, a = 0.9f;
    float plate[] = {
        -halfW, -halfD, 0,  r, g, b, a,
         halfW, -halfD, 0,  r, g, b, a,
         halfW, -halfD, 0,  r, g, b, a,
         halfW,  halfD, 0,  r, g, b, a,
         halfW,  halfD, 0,  r, g, b, a,
        -halfW,  halfD, 0,  r, g, b, a,
        -halfW,  halfD, 0,  r, g, b, a,
        -halfW, -halfD, 0,  r, g, b, a,
    };

    lineShader_->bind();
    lineShader_->setUniformValue("uMVP", vp);

    // Use the axes VBO as temp (re-created per frame anyway for axes)
    QOpenGLBuffer tmpBuf(QOpenGLBuffer::VertexBuffer);
    tmpBuf.create();
    tmpBuf.bind();
    tmpBuf.allocate(plate, sizeof(plate));

    lineShader_->enableAttributeArray("aPos");
    lineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 7 * sizeof(float));
    lineShader_->enableAttributeArray("aColor");
    lineShader_->setAttributeBuffer("aColor", GL_FLOAT, 3 * sizeof(float), 4, 7 * sizeof(float));

    glLineWidth(2.0f);
    glDrawArrays(GL_LINES, 0, 8);

    tmpBuf.release();
    tmpBuf.destroy();
    lineShader_->release();
}

// ============================================================================
// Ground Plane â€” subtle radial gradient under the grid
// ============================================================================

void Canvas3dWidget::drawGroundPlane(const QMatrix4x4 &vp) {
    if (!groundShader_) return;

    float halfW = buildPlateSize_.x() / 2.0f * 1.5f;
    float halfD = buildPlateSize_.y() / 2.0f * 1.5f;

    if (groundVboDirty_) {
        // Quad: pos(3) + uv(2)
        float data[] = {
            -halfW, -halfD, -0.01f,   -1.0f, -1.0f,
             halfW, -halfD, -0.01f,    1.0f, -1.0f,
             halfW,  halfD, -0.01f,    1.0f,  1.0f,
            -halfW, -halfD, -0.01f,   -1.0f, -1.0f,
             halfW,  halfD, -0.01f,    1.0f,  1.0f,
            -halfW,  halfD, -0.01f,   -1.0f,  1.0f,
        };

        if (!groundVbo_.isCreated()) groundVbo_.create();
        groundVbo_.bind();
        groundVbo_.allocate(data, sizeof(data));
        groundVbo_.release();
        groundVboDirty_ = false;
    }

    glDepthMask(GL_FALSE);
    groundShader_->bind();
    groundShader_->setUniformValue("uMVP", vp);
    groundShader_->setUniformValue("uPlaneColor", QVector4D(0.08f, 0.10f, 0.14f, 0.60f));

    groundVbo_.bind();
    groundShader_->enableAttributeArray("aPos");
    groundShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 5 * sizeof(float));
    groundShader_->enableAttributeArray("aUV");
    groundShader_->setAttributeBuffer("aUV", GL_FLOAT, 3 * sizeof(float), 2, 5 * sizeof(float));

    glDrawArrays(GL_TRIANGLES, 0, 6);

    groundVbo_.release();
    groundShader_->release();
    glDepthMask(GL_TRUE);
}

// ============================================================================
// Selection Outline â€” front-face culled inflated mesh for clean outlines
// ============================================================================

void Canvas3dWidget::drawSelectionOutline(const QMatrix4x4 &vp, int objectIndex) {
    if (!outlineShader_ || !scene_ || objectIndex < 0 || objectIndex >= objectGpu_.size())
        return;
    if (!objectGpu_[objectIndex].valid) return;

    const auto &obj = scene_->object(objectIndex);
    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);
    QMatrix4x4 mvp = vp * model;

    // Calculate outline width based on object size
    float avgScale = (obj.scaleFactors.x() + obj.scaleFactors.y() + obj.scaleFactors.z()) / 3.0f;
    float outlineWidth = 0.4f * avgScale;

    outlineShader_->bind();
    outlineShader_->setUniformValue("uMVP", mvp);
    outlineShader_->setUniformValue("uOutlineWidth", outlineWidth);
    outlineShader_->setUniformValue("uOutlineColor", QVector4D(0.3f, 0.65f, 1.0f, 0.85f));

    auto &gpu = objectGpu_[objectIndex];
    gpu.vbo.bind();
    outlineShader_->enableAttributeArray("aPos");
    outlineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 6 * sizeof(float));
    outlineShader_->enableAttributeArray("aNormal");
    outlineShader_->setAttributeBuffer("aNormal", GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

    gpu.ibo.bind();

    // Cull front faces so only the inflated back faces show as an outline
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);

    gpu.vbo.release();
    gpu.ibo.release();
    outlineShader_->release();
}

void Canvas3dWidget::drawHoverOutline(const QMatrix4x4 &vp, int objectIndex) {
    if (!outlineShader_ || !scene_ || objectIndex < 0 || objectIndex >= objectGpu_.size())
        return;
    if (!objectGpu_[objectIndex].valid) return;

    const auto &obj = scene_->object(objectIndex);
    if (!obj.visible) return;

    QMatrix4x4 model;
    model.translate(obj.position);
    model.rotate(obj.rotation.x(), 1, 0, 0);
    model.rotate(obj.rotation.y(), 0, 1, 0);
    model.rotate(obj.rotation.z(), 0, 0, 1);
    model.scale(obj.scaleFactors);

    float avgScale = (obj.scaleFactors.x() + obj.scaleFactors.y() + obj.scaleFactors.z()) / 3.0f;
    float outlineWidth = 0.25f * avgScale; // thinner than selection outline

    outlineShader_->bind();
    outlineShader_->setUniformValue("uMVP", vp * model);
    outlineShader_->setUniformValue("uOutlineWidth", outlineWidth);
    // Dimmer, more transparent outline for hover
    outlineShader_->setUniformValue("uOutlineColor", QVector4D(0.35f, 0.55f, 0.85f, 0.35f));

    auto &gpu = objectGpu_[objectIndex];
    gpu.vbo.bind();
    outlineShader_->enableAttributeArray("aPos");
    outlineShader_->setAttributeBuffer("aPos", GL_FLOAT, 0, 3, 6 * sizeof(float));
    outlineShader_->enableAttributeArray("aNormal");
    outlineShader_->setAttributeBuffer("aNormal", GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

    gpu.ibo.bind();

    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);

    gpu.vbo.release();
    gpu.ibo.release();
    outlineShader_->release();
}

// ============================================================================
// GPU Buffer Management
// ============================================================================

static QVector3D computeNormal(const QVector3D &a, const QVector3D &b, const QVector3D &c) {
    return QVector3D::crossProduct(b - a, c - a).normalized();
}

void Canvas3dWidget::rebuildObjectBuffers() {
    // Clean up old
    for (auto &gpu : objectGpu_) {
        if (gpu.vbo.isCreated()) gpu.vbo.destroy();
        if (gpu.ibo.isCreated()) gpu.ibo.destroy();
        if (gpu.wireVbo.isCreated()) gpu.wireVbo.destroy();
    }
    objectGpu_.clear();
    objectSmoothShading_.clear();

    if (!scene_) return;

    for (int i = 0; i < scene_->objectCount(); ++i) {
        ObjectGpuData gpu;
        const auto &obj = scene_->object(i);

        // Apply subdivision if requested
        TriangleMesh mesh = obj.originalMesh;
        if (obj.subdivisionLevel > 0 && mesh.isValid()) {
            mesh = subdivision::subdivideLoop(mesh, obj.subdivisionLevel);
        }

        bool useSmooth = obj.smoothShading || obj.subdivisionLevel > 0;
        objectSmoothShading_.append(useSmooth);

        if (!mesh.isValid()) {
            objectGpu_.append(gpu);
            continue;
        }

        // Build interleaved vertex data: pos(3) + normal(3)
        QVector<float> vData;
        QVector<unsigned int> iData;

        if (useSmooth) {
            // Smooth shading: shared vertices, per-vertex normals
            QVector<QVector3D> normals = subdivision::computeAreaWeightedNormals(mesh);
            vData.reserve(mesh.vertices.size() * 6);
            for (int v = 0; v < mesh.vertices.size(); ++v) {
                const QVector3D &pos = mesh.vertices[v];
                const QVector3D &n = (v < normals.size()) ? normals[v] : QVector3D(0, 0, 1);
                vData << pos.x() << pos.y() << pos.z() << n.x() << n.y() << n.z();
            }
            iData.reserve(mesh.indices.size());
            for (int idx : mesh.indices) {
                iData << static_cast<unsigned int>(idx);
            }
        } else {
            // Flat shading: duplicated vertices, per-face normals
            vData.reserve(mesh.indices.size() * 6);
            iData.reserve(mesh.indices.size());

            for (int t = 0; t < mesh.indices.size(); t += 3) {
                const QVector3D &va = mesh.vertices[mesh.indices[t]];
                const QVector3D &vb = mesh.vertices[mesh.indices[t + 1]];
                const QVector3D &vc = mesh.vertices[mesh.indices[t + 2]];
                QVector3D n = computeNormal(va, vb, vc);

                unsigned int base = static_cast<unsigned int>(vData.size() / 6);
                vData << va.x() << va.y() << va.z() << n.x() << n.y() << n.z();
                vData << vb.x() << vb.y() << vb.z() << n.x() << n.y() << n.z();
                vData << vc.x() << vc.y() << vc.z() << n.x() << n.y() << n.z();
                iData << base << base + 1 << base + 2;
            }
        }

        gpu.vbo.create();
        gpu.vbo.bind();
        gpu.vbo.allocate(vData.constData(), vData.size() * int(sizeof(float)));
        gpu.vbo.release();

        gpu.ibo.create();
        gpu.ibo.bind();
        gpu.ibo.allocate(iData.constData(), iData.size() * int(sizeof(unsigned int)));
        gpu.ibo.release();

        gpu.indexCount = iData.size();

        // Build wireframe edge VBO: subtle dark lines for each triangle edge
        {
            QVector<float> wireData;
            wireData.reserve(mesh.indices.size() * 2 * 7); // 3 edges/tri, 2 verts/edge
            const float wR = 0.0f, wG = 0.0f, wB = 0.0f, wA = 0.12f;

            for (int t = 0; t < mesh.indices.size(); t += 3) {
                const QVector3D &va = mesh.vertices[mesh.indices[t]];
                const QVector3D &vb = mesh.vertices[mesh.indices[t + 1]];
                const QVector3D &vc = mesh.vertices[mesh.indices[t + 2]];

                auto emitEdge = [&](const QVector3D &p0, const QVector3D &p1) {
                    wireData << p0.x() << p0.y() << p0.z() << wR << wG << wB << wA;
                    wireData << p1.x() << p1.y() << p1.z() << wR << wG << wB << wA;
                };
                emitEdge(va, vb);
                emitEdge(vb, vc);
                emitEdge(vc, va);
            }

            gpu.wireVbo.create();
            gpu.wireVbo.bind();
            gpu.wireVbo.allocate(wireData.constData(), wireData.size() * int(sizeof(float)));
            gpu.wireVbo.release();
            gpu.wireVertexCount = wireData.size() / 7;
        }

        gpu.valid = true;
        objectGpu_.append(gpu);
    }
}

} // namespace laserapp
