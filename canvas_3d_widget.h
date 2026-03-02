#pragma once

#if !defined(__ANDROID__)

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

    /// Enter face-editing mode for the given object.
    void enterFaceMode(int objectIndex);
    /// Exit face-editing mode and return to object mode.
    void exitFaceMode();
    bool inFaceMode() const { return faceMode_; }

    /// Get the half-edge mesh for face editing (only valid in face mode).
    HEdgeMesh *editMesh() { return faceMode_ ? &editMesh_ : nullptr; }

    /// Commit face edits back to the scene object's TriangleMesh.
    void commitFaceEdits();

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

private:
    void ensureShaders();
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix() const;

    void drawMesh(const QMatrix4x4 &mvp, const QMatrix4x4 &model,
                  const QVector4D &color, bool wireframe = false);
    void drawGrid(const QMatrix4x4 &vp);
    void drawAxes(const QMatrix4x4 &vp);
    void drawBuildPlate(const QMatrix4x4 &vp);
    void drawGroundPlane(const QMatrix4x4 &vp);
    void drawSelectionOutline(const QMatrix4x4 &vp, int objectIndex);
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
    void drawFaceHighlights(const QMatrix4x4 &vp, const QVector3D &eyePos);
    void handleFaceToolMouse(QMouseEvent *e, bool press, bool move, bool release);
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
    bool extruding_ = false;
    QPoint extrudeStartPos_;
    float extrudeAccum_ = 0.0f;
    HEdgeMesh extrudeBaseMesh_;
    QList<int> extrudeBaseSelection_;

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
    bool shadersReady_ = false;

    // Cached grid state
    bool gridDirty_ = true;
    QVector3D lastGridBuildPlateSize_;

    // Ground plane
    QOpenGLBuffer groundVbo_{QOpenGLBuffer::VertexBuffer};
    bool groundVboDirty_ = true;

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
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
