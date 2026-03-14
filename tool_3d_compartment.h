// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QVector>

class QToolButton;
class QVBoxLayout;
class QMenu;

namespace laserapp {

enum class Primitive3dKind {
    Box,
    Cylinder,
    Sphere,
    Cone,
    Torus,
    Plane,
};

enum class Boolean3dOp {
    Union,
    Difference,
    Intersection,
};

class Canvas3dWidget;

/// Available 3D tools (mirrors SvgView::Tool for 2D).
enum class Tool3d {
    Select,        ///< Object-level selection and dragging
    VertexSelect,  ///< Vertex-level selection
    EdgeSelect,    ///< Edge-level selection
    FaceSelect,    ///< Face-level selection
    Move,          ///< Move gizmo (translate objects)
    Rotate,        ///< Rotate gizmo
    Scale,         ///< Scale gizmo
    Extrude,       ///< Extrude selected faces
    Inset,         ///< Inset selected faces
    Bevel,         ///< Bevel selected faces
    LoopCut,       ///< Insert edge loop
    Knife,         ///< Subdivide/split face tool
    // ── Sculpt tools ──
    SculptGrab,    ///< Pull/push vertices under brush
    SculptSmooth,  ///< Average vertex positions
    SculptInflate, ///< Push vertices along normals
    SculptFlatten, ///< Flatten vertices to plane
    SculptCrease,  ///< Crease/fold surface
    SculptPinch,   ///< Pinch vertices toward center
    SculptClay,    ///< Add material along normal
    SculptScrape,  ///< Scrape surface flat
    // ── Utility tools ──
    Measure,       ///< Two-point distance measurement
};

/// Floating left-side tool compartment for the 3D canvas, visually matching
/// the 2D canvas tool compartment (translucent dark panel, neon icons).
class Tool3dCompartment : public QWidget {
    Q_OBJECT
public:
    explicit Tool3dCompartment(QWidget *parent = nullptr);

    void setActiveTool(Tool3d tool);
    Tool3d activeTool() const { return activeTool_; }
    void setContext(int selectedCount, bool inFaceMode, bool inSculptMode = false);

    /// Returns true if the active tool is a sculpt brush.
    bool isSculptTool() const;

    /// Update sculpt slider positions (called from canvas when bracket keys change radius/strength)
    void setSculptBrushRadius(float radius);
    void setSculptBrushStrength(float strength);

    /// Returns the hamburger (menu) button so external code can connect it
    QToolButton *menuButton() const { return menuHamburgerBtn_; }

signals:
    void menuToggled(bool checked);
    void toolChanged(Tool3d tool);
    void primitiveRequested(Primitive3dKind primitive);
    void booleanRequested(Boolean3dOp op);
    void sculptModeEntered();     ///< Emitted when user selects a sculpt tool
    void sculptBrushRadiusChanged(float radius);
    void sculptBrushStrengthChanged(float strength);
    void sculptMirrorXChanged(bool on);
    void sculptMirrorYChanged(bool on);
    void sculptMirrorZChanged(bool on);
    void sculptDyntopoChanged(bool on);

private:
    void buildUi();
    QToolButton *addToolButton(QVBoxLayout *layout, const QString &iconName,
                               const QString &tooltip, const QString &shortcut);
    QToolButton *addCommandButton(QVBoxLayout *layout, const QString &iconName,
                                  const QString &tooltip);
    void updateButtonStates();
    void emitPrimitive(Primitive3dKind primitive);
    void emitBoolean(Boolean3dOp op);
    void updateContextStates();

    Tool3d activeTool_ = Tool3d::Select;
    int selectedCount_ = 0;
    bool inFaceMode_ = false;
    bool inSculptMode_ = false;
    qreal uiScale_ = 1.0;

    struct ToolEntry {
        QToolButton *button = nullptr;
        Tool3d tool;
    };
    QVector<ToolEntry> toolButtons_;
    QWidget *createGroup_ = nullptr;
    QWidget *editGroup_ = nullptr;
    QWidget *editObjectGroup_ = nullptr;
    QWidget *editObjectFaceDivider_ = nullptr;
    QWidget *editFaceGroup_ = nullptr;
    QWidget *booleanGroup_ = nullptr;
    QWidget *createEditDivider_ = nullptr;
    QWidget *editBooleanDivider_ = nullptr;
    QWidget *sculptGroup_ = nullptr;
    QWidget *booleanSculptDivider_ = nullptr;
    QWidget *sculptParamsGroup_ = nullptr;
    QToolButton *menuHamburgerBtn_ = nullptr;
    QToolButton *primitiveButton_ = nullptr;
    QMenu *primitiveMenu_ = nullptr;
    QToolButton *booleanButton_ = nullptr;
    QMenu *booleanMenu_ = nullptr;
    QSlider *radiusSlider_ = nullptr;
    QLabel *radiusValueLabel_ = nullptr;
    QSlider *strengthSlider_ = nullptr;
    QLabel *strengthValueLabel_ = nullptr;
};

} // namespace laserapp
