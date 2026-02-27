#pragma once

#if !defined(__ANDROID__)

#include <QWidget>
#include <QVector>

class QToolButton;
class QVBoxLayout;

namespace laserapp {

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

private:
    void buildUi();
    QToolButton *addToolButton(QVBoxLayout *layout, const QString &iconName,
                               const QString &tooltip, const QString &shortcut);
    void updateButtonStates();

    Tool3d activeTool_ = Tool3d::Select;

    struct ToolEntry {
        QToolButton *button = nullptr;
        Tool3d tool;
    };
    QVector<ToolEntry> toolButtons_;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
