#pragma once

#if !defined(__ANDROID__)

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
    FaceSelect,    ///< Face-level selection
    Move,          ///< Move gizmo (translate objects)
    Rotate,        ///< Rotate gizmo
    Scale,         ///< Scale gizmo
    Extrude,       ///< Extrude selected faces
    Inset,         ///< Inset selected faces
    LoopCut,       ///< Insert edge loop
    Knife,         ///< Knife/cut tool
};

/// Floating left-side tool compartment for the 3D canvas, visually matching
/// the 2D canvas tool compartment (translucent dark panel, neon icons).
class Tool3dCompartment : public QWidget {
    Q_OBJECT
public:
    explicit Tool3dCompartment(QWidget *parent = nullptr);

    void setActiveTool(Tool3d tool);
    Tool3d activeTool() const { return activeTool_; }

signals:
    void toolChanged(Tool3d tool);
    void primitiveRequested(Primitive3dKind primitive);
    void booleanRequested(Boolean3dOp op);

private:
    void buildUi();
    QToolButton *addToolButton(QVBoxLayout *layout, const QString &iconName,
                               const QString &tooltip, const QString &shortcut);
    QToolButton *addCommandButton(QVBoxLayout *layout, const QString &iconName,
                                  const QString &tooltip);
    void updateButtonStates();
    void emitPrimitive(Primitive3dKind primitive);
    void emitBoolean(Boolean3dOp op);

    Tool3d activeTool_ = Tool3d::Select;

    struct ToolEntry {
        QToolButton *button = nullptr;
        Tool3d tool;
    };
    QVector<ToolEntry> toolButtons_;
    QToolButton *primitiveButton_ = nullptr;
    QMenu *primitiveMenu_ = nullptr;
    QToolButton *booleanButton_ = nullptr;
    QMenu *booleanMenu_ = nullptr;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
