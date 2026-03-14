// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>
#include <QColor>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QContextMenuEvent>

#include "mesh_import.h"
#include "scene_3d_document.h"
#include "hedge_mesh.h"
#include "sculpt_engine.h"
#include "tool_3d_compartment.h"

class QMenu;
class QWidget;
class QToolBar;
class QAction;
class QToolButton;

namespace laserapp {

/// Viewport shading modes (like Blender's Z menu).
enum class ViewportShading {
    Wireframe,
    Solid,
    Material,
};

enum class StressMaterialPreset {
    Acrylic,
    Aluminum,
    Steel,
};

enum class GizmoAxis {
    None,
    X,
    Y,
    Z,
};

enum class SketchCanvasTool {
    None,
    Point,
    Line,
};

/// Snap targets for 3D transform operations.
enum class Snap3dMode {
    None     = 0,
    Vertex   = 1,
    Edge     = 2,
    Grid     = 4,
};

/// Interactive 3D viewport for the design canvas (used as a tab canvas).
/// Supports multi-object rendering, click-to-select, orbit camera,
/// build plate grid, and axis indicator.
class Canvas3dWidget final : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit Canvas3dWidget(QWidget *parent = nullptr);
    ~Canvas3dWidget() override;

    /// Set the scene document to render.
    void setScene(Scene3dDocument *scene);
    Scene3dDocument *scene() const { return scene_; }

    /// Rebuild GPU buffers from the current scene and repaint.
    void rebuildFromScene();

    // ── Tool Mode ──
    void setActiveTool(Tool3d tool);
    Tool3d activeTool() const { return activeTool_; }

    /// Access the left-side tool compartment overlay.
    Tool3dCompartment *toolCompartment() const { return toolCompartment_; }

    /// Enter face-editing mode for the given object.
    void enterFaceMode(int objectIndex);
    /// Exit face-editing mode and return to object mode.
    void exitFaceMode();
    bool inFaceMode() const { return faceMode_; }

    /// Get the half-edge mesh for face editing (only valid in face mode).
    HEdgeMesh *editMesh() { return faceMode_ ? &editMesh_ : nullptr; }

    /// Commit face edits back to the scene object's TriangleMesh.
    void commitFaceEdits();
    void applyFaceEditsToScene();

    // ── Sculpt Mode ──
    /// Enter sculpt mode for the currently selected object.
    void enterSculptMode();
    /// Exit sculpt mode and commit sculpted mesh back to scene.
    void exitSculptMode();
    /// Check if in sculpt mode.
    bool inSculptMode() const { return sculptMode_; }
    /// Get the sculpt engine.
    SculptEngine *sculptEngine() { return &sculptEngine_; }
    /// Set the matcap preset index (for Material viewport shading).
    void setMatcapPreset(int index);
    int matcapPreset() const { return matcapPresetIndex_; }

    /// Sculpt brush parameters.
    float sculptBrushRadius() const { return sculptBrushRadius_; }
    void setSculptBrushRadius(float r) {
        sculptBrushRadius_ = qBound(0.5f, r, 200.0f);
        if (toolCompartment_) toolCompartment_->setSculptBrushRadius(sculptBrushRadius_);
        update();
    }
    float sculptBrushStrength() const { return sculptBrushStrength_; }
    void setSculptBrushStrength(float s) {
        sculptBrushStrength_ = qBound(0.01f, s, 1.0f);
        if (toolCompartment_) toolCompartment_->setSculptBrushStrength(sculptBrushStrength_);
    }
    bool sculptMirrorX() const { return sculptMirrorX_; }
    void setSculptMirrorX(bool on) { sculptMirrorX_ = on; }
    bool sculptMirrorY() const { return sculptMirrorY_; }
    void setSculptMirrorY(bool on) { sculptMirrorY_ = on; }
    bool sculptMirrorZ() const { return sculptMirrorZ_; }
    void setSculptMirrorZ(bool on) { sculptMirrorZ_ = on; }

    // ── Camera ──
    float cameraDistance() const { return cameraDist_; }
    void setCameraDistance(float d);
    float cameraYaw() const { return cameraYaw_; }
    void setCameraYaw(float y);
    float cameraPitch() const { return cameraPitch_; }
    void setCameraPitch(float p);
    QVector3D cameraTarget() const { return cameraTarget_; }
    void setCameraTarget(const QVector3D &t);

    /// Show/hide the build plate grid.
    void setShowGrid(bool on);
    bool showGrid() const { return showGrid_; }

    /// Build plate dimensions (mm).
    void setBuildPlateSize(const QVector3D &size);

    /// Reserve screen-space margins (in widget pixels) for overlayed UI panels.
    void setHudReservedMargins(int left, int top, int right, int bottom);

    // ── Viewport shading ──
    void setViewportShading(ViewportShading mode);
    ViewportShading viewportShading() const { return viewportShading_; }
    void setStressOverlayEnabled(bool enabled);
    bool stressOverlayEnabled() const { return stressOverlayEnabled_; }
    void setStressAnimationEnabled(bool enabled);
    bool stressAnimationEnabled() const { return stressAnimationEnabled_; }
    void setStressMaterialPreset(StressMaterialPreset preset);
    StressMaterialPreset stressMaterialPreset() const { return stressMaterialPreset_; }
    void setSketchGridSnapEnabled(bool enabled) {
        sketchGridSnapEnabled_ = enabled;
        update();
    }
    bool sketchGridSnapEnabled() const { return sketchGridSnapEnabled_; }
    void setSketchGridSnapStep(double stepMm) {
        if (stepMm < 0.001) stepMm = 0.001;
        sketchGridSnapStepMm_ = float(stepMm);
        update();
    }
    double sketchGridSnapStep() const { return sketchGridSnapStepMm_; }

    // ── Camera FOV ──
    float cameraFov() const { return cameraFov_; }
    void setCameraFov(float fov) { cameraFov_ = qBound(10.0f, fov, 120.0f); update(); }

    // ── Camera presets (like Blender numpad) ──
    void viewFront();
    void viewRight();
    void viewTop();
    void viewBack();
    void viewLeft();
    void viewBottom();
    void toggleOrthoPersp();
    void focusSelected();
    void viewAll();

    // ── Selection helpers ──
    void selectAll();
    void deselectAll();
    void deleteSelected();
    void duplicateSelected();

signals:
    /// Emitted when the user clicks on an object or the background.
    void selectionChanged(QList<int> selectedIndices);

    /// Emitted when the user finishes dragging an object.
    void objectMoved(int objectIndex, QVector3D newPosition);

    /// Emitted when the camera changes (for state persistence).
    void cameraChanged();

    /// Emitted when a face is selected/deselected in face mode.
    void faceSelectionChanged(QList<int> faceIndices);

    /// Emitted when edit mode changes (object mode=false, face mode=true).
    void faceModeChanged(bool inFaceMode);

    /// Emitted when a face edit operation completes.
    void faceEditCompleted();

    /// Emitted when tool changes.
    void toolChanged(Tool3d tool);

    /// Emitted when objects are deleted/duplicated from the canvas.
    void sceneModified();

    /// Emitted with a brief status/feedback message (e.g. "Extruded 3 faces").
    void statusMessage(const QString &msg);

    /// Emitted when a primitive should be created from the left tool rail.
    void primitiveRequested(Primitive3dKind primitive);

    /// Emitted when a boolean operation is requested from the left tool rail.
    void booleanRequested(Boolean3dOp op);

    /// Emitted when user requests opening the manufacture overlay compartment.
    void manufactureOverlayRequested();

    /// Emitted when user toggles the Scene compartment from viewport overlay button.
    void sceneOverlayRequested();

    /// Emitted when user requests opening the Sketch section from viewport overlay button.
    void sketchOverlayRequested();

    /// Emitted when user requests the guided plate-with-center-hole generator.
    void plateWithCenterHoleRequested();

    /// Emitted when user requests mekiwu's parametric concept and print flow.
    void mekiwuParametricIdeaRequested();

    /// Emitted when user requests a specific parametric generator by key.
    void parametricGeneratorRequested(const QString &generatorKey);

    /// Emitted when user requests viewport-native sketch profile setup.
    void viewportSketchWorkspaceRequested();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void tabletEvent(QTabletEvent *e) override;

private:
    void ensureShaders();
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix() const;

    void drawGrid(const QMatrix4x4 &vp);
    void drawAxes(const QMatrix4x4 &vp);
    void drawBuildPlate(const QMatrix4x4 &vp);
    void drawGroundPlane(const QMatrix4x4 &vp);
    void drawSelectionOutline(const QMatrix4x4 &vp, int objectIndex);
    void drawHoverOutline(const QMatrix4x4 &vp, int objectIndex);
    void drawGradientBackground();
    void drawWireframeOverlay(const QMatrix4x4 &vp);
    void drawOrientationGizmo();
    void drawTransformGizmo(const QMatrix4x4 &vp);
    void drawViewportHud();
    void showContextMenu(const QPoint &pos);
    QString contextHintText() const;
    void createOverlayCompartments();
    void layoutOverlayCompartments();
    void syncOverlayState();
    void refreshToolCompartmentContext();
    float computeObjectStressNormalized(int objectIndex) const;

    void rebuildObjectBuffers();
    void rebuildFaceBuffers();
    int pickObject(const QPoint &screenPos) const;
    GizmoAxis pickGizmoAxis(const QPoint &screenPos) const;
    QPointF projectWorldToScreen(const QVector3D &worldPos, bool *ok = nullptr) const;
    QVector3D transformGizmoOrigin() const;
    QVector3D transformAxisVector(GizmoAxis axis) const;
    int pickFaceAtScreen(const QPoint &screenPos) const;
    int pickVertexAtScreen(const QPoint &screenPos) const;
    int pickEdgeAtScreen(const QPoint &screenPos) const;
    void drawFaceHighlights(const QMatrix4x4 &vp, const QVector3D &eyePos);
    void drawVertexHighlights(const QMatrix4x4 &vp);
    void drawEdgeHighlights(const QMatrix4x4 &vp);
    void drawBoxSelectRect();
    void handleFaceToolMouse(QMouseEvent *e, bool press, bool move, bool release);

    /// Snap a world-space position to nearest vertex/edge/grid based on snap modes.
    QVector3D snapPosition(const QVector3D &pos) const;
    void handleSculptMouse(QMouseEvent *e, bool press, bool move, bool release);
    void ensureMatcapTexture();
    void drawSculptBrushCursor(const QMatrix4x4 &vp);
    void updateSculptObjectVbo();
    QVector3D screenToRay(const QPoint &screenPos, QVector3D &outOrigin) const;

    // ── Data ──
    Scene3dDocument *scene_ = nullptr;
    Tool3d activeTool_ = Tool3d::Select;

    // Face editing state
    bool faceMode_ = false;
    int faceEditObjectIndex_ = -1;
    HEdgeMesh editMesh_;
    QOpenGLBuffer faceVbo_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer faceIbo_{QOpenGLBuffer::IndexBuffer};
    int faceIndexCount_ = 0;
    int hoveredFace_ = -1;
    int hoveredVertex_ = -1; // Vertex under cursor (for hover highlight)
    int hoveredObjectIndex_ = -1; // Object under cursor (for hover outline)
    bool extruding_ = false;
    QPoint extrudeStartPos_;
    float extrudeAccum_ = 0.0f;
    HEdgeMesh extrudeBaseMesh_;
    QList<int> extrudeBaseSelection_;
    // Interactive inset state
    bool insetting_ = false;
    QPoint insetStartPos_;
    float insetAccum_ = 0.0f;
    int insetBaseFace_ = -1;
    HEdgeMesh insetBaseMesh_;
    // Interactive bevel state
    bool beveling_ = false;
    QPoint bevelStartPos_;
    float bevelAccum_ = 0.0f;
    QList<int> bevelBaseSelection_;
    HEdgeMesh bevelBaseMesh_;
    // Numeric input during interactive operations (type exact distance)
    QString numericInputBuffer_;
    // Face mode undo stack
    QVector<HEdgeMesh> faceUndoStack_;
    QVector<HEdgeMesh> faceRedoStack_;

    // Box select state
    bool boxSelecting_ = false;
    QPoint boxSelectStart_;
    QPoint boxSelectEnd_;

    // Snap system
    int snap3dModes_ = 0;  ///< Bitmask of Snap3dMode
    float snapGridStep_ = 5.0f;  ///< Grid snap step in mm

    // Measurement tool state
    bool measurePointASet_ = false;
    bool measurePointBSet_ = false;
    QVector3D measurePointA_;
    QVector3D measurePointB_;

    // Loop cut preview state
    bool loopCutPreviewing_ = false;
    int loopCutEdge_ = -1;
    float loopCutPosition_ = 0.5f;
    int loopCutCount_ = 1;
    HEdgeMesh loopCutBaseMesh_;

    // Tool compartment overlay
    Tool3dCompartment *toolCompartment_ = nullptr;
    QWidget *viewportCompartment_ = nullptr;
    QToolBar *viewportToolbar_ = nullptr;
    QAction *viewAllOverlayAction_ = nullptr;
    QAction *focusOverlayAction_ = nullptr;
    QAction *manufactureOverlayAction_ = nullptr;
    QAction *modeOverlayAction_ = nullptr;
    QToolButton *sceneOverlayButton_ = nullptr;
    QToolButton *sketchOverlayButton_ = nullptr;
    QAction *viewFrontOverlayAction_ = nullptr;
    QAction *viewRightOverlayAction_ = nullptr;
    QAction *viewTopOverlayAction_ = nullptr;
    QAction *projectionOverlayAction_ = nullptr;
    QAction *wireOverlayAction_ = nullptr;
    QAction *solidOverlayAction_ = nullptr;
    QAction *materialOverlayAction_ = nullptr;
    QAction *stressOverlayAction_ = nullptr;
    QAction *stressAnimateAction_ = nullptr;
    QAction *stressPresetAction_ = nullptr;

    // Per-object GPU data
    struct ObjectGpuData {
        QOpenGLBuffer vbo{QOpenGLBuffer::VertexBuffer};
        QOpenGLBuffer ibo{QOpenGLBuffer::IndexBuffer};
        QOpenGLBuffer wireVbo{QOpenGLBuffer::VertexBuffer};
        int indexCount = 0;
        int wireVertexCount = 0;
        bool valid = false;
    };
    QVector<ObjectGpuData> objectGpu_;

    // Grid buffer
    QOpenGLBuffer gridVbo_{QOpenGLBuffer::VertexBuffer};
    int gridVertexCount_ = 0;

    // Axes buffer
    QOpenGLBuffer axesVbo_{QOpenGLBuffer::VertexBuffer};

    // Shaders
    QOpenGLShaderProgram *meshShader_ = nullptr;
    QOpenGLShaderProgram *lineShader_ = nullptr;
    QOpenGLShaderProgram *outlineShader_ = nullptr;
    QOpenGLShaderProgram *groundShader_ = nullptr;
    QOpenGLShaderProgram *matcapShader_ = nullptr;
    bool shadersReady_ = false;

    // Cached grid state
    bool gridDirty_ = true;
    QVector3D lastGridBuildPlateSize_;

    // Ground plane
    QOpenGLBuffer groundVbo_{QOpenGLBuffer::VertexBuffer};
    bool groundVboDirty_ = true;

    // Cached gradient background
    QOpenGLBuffer gradientVbo_{QOpenGLBuffer::VertexBuffer};

    // Viewport options
    ViewportShading viewportShading_ = ViewportShading::Solid;
    bool showWireframe_ = true;
    bool orthoProjection_ = false;
    bool stressOverlayEnabled_ = false;
    bool stressAnimationEnabled_ = false;
    StressMaterialPreset stressMaterialPreset_ = StressMaterialPreset::Aluminum;
    float stressTimeSec_ = 0.0f;
    QElapsedTimer stressElapsedTimer_;
    QTimer *stressAnimTimer_ = nullptr;

    // Camera
    float cameraDist_ = 300.0f;
    float cameraYaw_ = 45.0f;
    float cameraPitch_ = 30.0f;
    float cameraFov_ = 45.0f;  ///< Perspective field of view in degrees
    QVector3D cameraTarget_{0, 0, 0};

    // Mouse interaction
    QPoint lastMousePos_;
    bool orbiting_ = false;
    bool panning_ = false;
    bool dragging_ = false;
    int dragObjectIndex_ = -1;
    QPoint dragStartMouse_;
    QVector3D dragStartPosition_{0, 0, 0};
    QVector3D dragStartRotation_{0, 0, 0};
    QVector3D dragStartScale_{1, 1, 1};
    GizmoAxis activeGizmoAxis_ = GizmoAxis::None;
    GizmoAxis hoveredGizmoAxis_ = GizmoAxis::None;

    bool sketchLinePlacementPending_ = false;
    QVector3D sketchLineStart_{0, 0, 0};
    QVector3D sketchLinePreviewEnd_{0, 0, 0};
    bool sketchLinePreviewValid_ = false;
    bool sketchEntityDragging_ = false;
    bool sketchEntityDragMoved_ = false;
    int sketchEntityDragEntityId_ = -1;
    int sketchEntityDragEndpoint_ = -1;
    QVector3D sketchEntityDragStart_{0, 0, 0};
    QVector3D sketchEntityDragAnchor_{0, 0, 0};
    bool sketchAxisSnapEnabled_ = false;
    bool sketchGridSnapEnabled_ = false;
    float sketchGridSnapStepMm_ = 1.0f;
    SketchCanvasTool sketchCanvasTool_ = SketchCanvasTool::None;
    int sketchDimEntityId_ = -1;
    QRectF sketchLengthBadgeRect_;
    QRectF sketchAngleBadgeRect_;
    QRectF axisLabelXRect_;
    QRectF axisLabelYRect_;
    QRectF axisLabelZRect_;
    QRect modePillRect_;  ///< Hit-test rect for the mode pill (click to cycle modes)

    // Display
    bool showGrid_ = true;
    QVector3D buildPlateSize_{220, 220, 250};
    QColor bgColor_{45, 45, 48};
    QColor faceModeSelectedColor_{255, 120, 50, 180};
    QColor faceModeHoverColor_{100, 200, 255, 100};
    int hudReservedLeft_ = 0;
    int hudReservedTop_ = 0;
    int hudReservedRight_ = 0;
    int hudReservedBottom_ = 0;

    // Animation for smooth camera transitions
    float targetYaw_ = 45.0f;
    float targetPitch_ = 30.0f;
    float targetDist_ = 300.0f;
    QVector3D targetCameraTarget_{0, 0, 0};
    bool animatingCamera_ = false;
    QTimer *cameraAnimTimer_ = nullptr;

    // ── Sculpt Engine ──
    SculptEngine sculptEngine_;
    bool sculptMode_ = false;
    int sculptObjectIndex_ = -1;
    TriangleMesh sculptMesh_;      ///< Working copy of mesh being sculpted
    QVector3D lastSculptHit_;
    QVector3D lastSculptNormal_;   ///< Normal at last hit for brush cursor
    bool sculptStrokeActive_ = false;
    float sculptBrushRadius_ = 10.0f;
    float sculptBrushStrength_ = 0.3f;
    bool sculptMirrorX_ = false;
    bool sculptMirrorY_ = false;
    bool sculptMirrorZ_ = false;
    float tabletPressure_ = 1.0f;  ///< Tablet pen pressure (1.0 for mouse)

    // ── Mode change toast ──
    QString modeToastText_;
    QColor modeToastColor_;
    float modeToastOpacity_ = 0.0f;
    QTimer *modeToastTimer_ = nullptr;

    // ── Matcap Texture ──
    unsigned int matcapTexture_ = 0;
    bool matcapTextureDirty_ = true;
    int matcapPresetIndex_ = 0;

    // ── Smooth normals per object ──
    QVector<bool> objectSmoothShading_;
};

} // namespace laserapp
