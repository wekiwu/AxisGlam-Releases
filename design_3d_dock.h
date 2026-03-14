// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include <QWidget>
#include <QVector3D>
#include <QElapsedTimer>
#include "tool_3d_compartment.h"

class QTreeWidget;
class QTreeWidgetItem;
class QEvent;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QComboBox;
class QLabel;
class QTabWidget;
class QGroupBox;
class QSpinBox;
class QCheckBox;
class QVBoxLayout;

namespace laserapp {

class Design3dTimelineWidget;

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
    bool eventFilter(QObject *watched, QEvent *event) override;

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

    /// Bring sketch UI section (inside Scene tab) to front.
    void showSketchTab();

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
    void addPlane();
    void importMesh();
    void deleteSelected();
    void duplicateSelected();

    void boolUnion();
    void boolDifference();
    void boolIntersection();

    void onTreeSelectionChanged();
    void onTransformChanged();
    void onStressPresetChanged(int index);
    void onInfillPercentChanged(int value);
    void onInfillPatternChanged(int index);
    void onTimelineSuppressionChanged(int featureIndex, bool suppressed);
    void onTimelineLabelChanged(int featureIndex, const QString &label);
    void onTimelineFeatureActivated(int featureIndex);
    void onTimelineEditRequested();
    void onSketchPlaneChanged(int index);
    void addSketchPlaneXY();
    void addSketchPlaneXZ();
    void addSketchPlaneYZ();
    void addSketchPoint();
    void addSketchLine();
    void onSketchEntityCoordinatesChanged();
    void onSketchSnapSettingsChanged();
    void onSketchLineParametersChanged();
    void onSketchEntityEditingFinished();
    void onSubdivisionLevelChanged(int value);
    void onSmoothShadingChanged(bool checked);
    void onMatcapPresetChanged(int index);

    /// Apply noise displacement to selected object.
    void applyNoiseDisplacement();
    /// Enter sculpt mode for selected object.
    void enterSculptMode();

public:
    /// Add an object to the scene, select it, and refresh the UI.
    /// Called internally by all primitive-creation slots and importMesh();
    /// also used externally (e.g. photogrammetry, AI import).
    void addObject(SceneObject3d obj);

private:
    void buildUi();
    void buildSketchUi(QVBoxLayout *sceneLayout, QWidget *sceneTab);
    void updateSketchUndoHintLabel();
    void applyTransformToObject(SceneObject3d &obj);
    void refreshTimelineUi();
    void refreshSketchUi();
    void syncSceneSectionForContext();
    void applyTimelineToScene();
    void logFeature(const QString &kind, const QString &label, int objectIndex = -1);
    int selectedIndex() const;
    QList<int> selectedIndices() const;
    void exportSelectedAsStl();

    // ── References ──
    Scene3dDocument *scene_ = nullptr;
    Canvas3dWidget *canvas_ = nullptr;
    int nameCounter_ = 0;

    // ── UI ──
    QTabWidget *tabs_ = nullptr;
    QTabWidget *sceneSectionsTabs_ = nullptr;
    QTreeWidget *objectTree_ = nullptr;

    // Primitive creation (removed obsolete members)

    // Transform
    QDoubleSpinBox *posX_ = nullptr, *posY_ = nullptr, *posZ_ = nullptr;
    QDoubleSpinBox *rotX_ = nullptr, *rotY_ = nullptr, *rotZ_ = nullptr;
    QDoubleSpinBox *sclX_ = nullptr, *sclY_ = nullptr, *sclZ_ = nullptr;
    QDoubleSpinBox *sizeX_ = nullptr, *sizeY_ = nullptr, *sizeZ_ = nullptr;
    QComboBox *stressPreset_ = nullptr;
    QSpinBox *infillPercent_ = nullptr;
    QComboBox *infillPattern_ = nullptr;
    QComboBox *sketchPlaneCombo_ = nullptr;
    QLabel *sketchModeLabel_ = nullptr;
    QLabel *sketchShortcutHintLabel_ = nullptr;
    QLabel *sketchEntityLabel_ = nullptr;
    QLabel *sketchUndoHintLabel_ = nullptr;
    QCheckBox *sketchGridSnapCheck_ = nullptr;
    QDoubleSpinBox *sketchGridSnapStep_ = nullptr;

    // Subdivision & shading controls
    QSpinBox *subdivisionLevel_ = nullptr;
    QCheckBox *smoothShading_ = nullptr;
    QComboBox *matcapPreset_ = nullptr;

    QDoubleSpinBox *sketchAX_ = nullptr, *sketchAY_ = nullptr, *sketchAZ_ = nullptr;
    QDoubleSpinBox *sketchBX_ = nullptr, *sketchBY_ = nullptr, *sketchBZ_ = nullptr;
    QDoubleSpinBox *sketchLineLength_ = nullptr;
    QDoubleSpinBox *sketchLineAngleDeg_ = nullptr;
    Design3dTimelineWidget *timelineWidget_ = nullptr;

    // Info
    QLabel *infoLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    bool blockTransformSignals_ = false;
    bool blockSketchSignals_ = false;
    bool sketchEditDirty_ = false;
    int sketchEditEntityId_ = -1;
    QElapsedTimer transformFeatureTimer_;
    qint64 lastTransformFeatureMs_ = -10000;
};

} // namespace laserapp

