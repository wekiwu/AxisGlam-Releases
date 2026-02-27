#pragma once

#if !defined(__ANDROID__)

#include <QWidget>
#include <QVector3D>
#include "tool_3d_compartment.h"

class QTreeWidget;
class QTreeWidgetItem;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QComboBox;
class QLabel;
class QTabWidget;
class QGroupBox;

namespace laserapp {

class Scene3dDocument;
class Canvas3dWidget;
struct SceneObject3d;

/// Panel widget providing 3D design tools: object tree, primitive creation,
/// transforms, boolean operations, and export.
class Design3dDock : public QWidget {
    Q_OBJECT
public:
    explicit Design3dDock(QWidget *parent = nullptr);
    ~Design3dDock() override;

    /// Set the scene and canvas this dock operates on.
    void setScene(Scene3dDocument *scene);
    void setCanvas(Canvas3dWidget *canvas);

    /// Refresh the object tree from the current scene.
    void refreshObjectTree();

    /// Update transform spinboxes from current selection.
    void updateTransformUi();

    /// Create a primitive from left-rail command.
    void createPrimitive(Primitive3dKind primitive);

    /// Apply a boolean operation from left-rail command.
    void applyBooleanOperation(Boolean3dOp op);

    /// Bring properties UI (Scene tab) to front.
    void showPropertiesTab();

signals:
    /// Scene was modified (caller should mark tab dirty and rebuild preview).
    void sceneModified();

    /// Export STL requested.
    void exportStlRequested();

    /// Send to 3D printer requested.
    void sendToPrinterRequested();

private slots:
    void addBox();
    void addCylinder();
    void addSphere();
    void addCone();
    void addTorus();
    void importMesh();
    void deleteSelected();
    void duplicateSelected();

    void boolUnion();
    void boolDifference();
    void boolIntersection();

    void onTreeSelectionChanged();
    void onTransformChanged();
    void onStressPresetChanged(int index);

private:
    void buildUi();
    void addObject(SceneObject3d obj);
    void applyTransformToObject(SceneObject3d &obj);
    int selectedIndex() const;
    QList<int> selectedIndices() const;

    // ── References ──
    Scene3dDocument *scene_ = nullptr;
    Canvas3dWidget *canvas_ = nullptr;
    int nameCounter_ = 0;

    // ── UI ──
    QTabWidget *tabs_ = nullptr;
    QTreeWidget *objectTree_ = nullptr;

    // Primitive creation (removed obsolete members)

    // Transform
    QDoubleSpinBox *posX_ = nullptr, *posY_ = nullptr, *posZ_ = nullptr;
    QDoubleSpinBox *rotX_ = nullptr, *rotY_ = nullptr, *rotZ_ = nullptr;
    QDoubleSpinBox *sclX_ = nullptr, *sclY_ = nullptr, *sclZ_ = nullptr;
    QDoubleSpinBox *sizeX_ = nullptr, *sizeY_ = nullptr, *sizeZ_ = nullptr;
    QComboBox *stressPreset_ = nullptr;

    // Info
    QLabel *infoLabel_ = nullptr;

    bool blockTransformSignals_ = false;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
