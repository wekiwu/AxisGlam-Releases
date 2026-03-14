// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QVector3D>
#include <QString>
#include <QVector>

#include "mesh_import.h"


class QSplitter;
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

class Gl3DPreviewWidget;

/// Represents one object in the 3D design scene.
struct SceneObject {
    QString name;                  ///< Display name (e.g. "Box 1")
    QString primitiveType;         ///< "box", "cylinder", "sphere", "cone", "torus", "imported"
    TriangleMesh originalMesh;     ///< Mesh before transform (in local coords)
    TriangleMesh transformedMesh;  ///< Mesh after position/rotation/scale

    // Transform
    QVector3D position{0, 0, 0};
    QVector3D rotation{0, 0, 0};  ///< Euler angles in degrees
    QVector3D scaleFactors{1, 1, 1};

    // Primitive parameters (for re-generation)
    double paramA = 10.0;   ///< Box: width,   Cyl: height,   Sphere: radius, Cone: height,   Torus: majorR
    double paramB = 10.0;   ///< Box: depth,   Cyl: radius,   —,              Cone: rBottom,  Torus: minorR
    double paramC = 10.0;   ///< Box: height,  —,              —,              Cone: rTop
    int    segments = 32;   ///< Circular segments
};

/**
 * @brief Full-screen 3D design dialog with CSG boolean operations.
 *
 * Lets users create primitives, position them, perform boolean operations,
 * and export the result to STL or send to the 3D printer dialog.
 */
class Design3dDialog : public QDialog {
    Q_OBJECT
public:
    explicit Design3dDialog(QWidget *parent = nullptr);
    ~Design3dDialog() override;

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

    void onSelectionChanged();
    void onTransformChanged();
    void onPrimitiveParamChanged();

    void exportStl();
    void sendToPrinter();

private:
    void buildUi();
    void addObject(SceneObject obj);
    void rebuildPreview();
    void updateTransformUi();
    void applyTransformToObject(SceneObject &obj);
    TriangleMesh mergeAllObjects() const;
    int selectedIndex() const;
    QList<int> selectedIndices() const;
    void renumberNames();

    // ── UI ──
    Gl3DPreviewWidget *preview3d_ = nullptr;
    QSplitter *splitter_ = nullptr;
    QTreeWidget *objectTree_ = nullptr;
    QTabWidget *rightTabs_ = nullptr;

    // Primitive creation
    QDoubleSpinBox *primParamA_ = nullptr;
    QDoubleSpinBox *primParamB_ = nullptr;
    QDoubleSpinBox *primParamC_ = nullptr;
    QSpinBox *primSegments_ = nullptr;
    QComboBox *primTypeCombo_ = nullptr;
    QLabel *primLabelA_ = nullptr;
    QLabel *primLabelB_ = nullptr;
    QLabel *primLabelC_ = nullptr;

    // Transform
    QDoubleSpinBox *posX_ = nullptr, *posY_ = nullptr, *posZ_ = nullptr;
    QDoubleSpinBox *rotX_ = nullptr, *rotY_ = nullptr, *rotZ_ = nullptr;
    QDoubleSpinBox *sclX_ = nullptr, *sclY_ = nullptr, *sclZ_ = nullptr;

    // Info
    QLabel *infoLabel_ = nullptr;

    // ── Data ──
    QVector<SceneObject> objects_;
    int nameCounter_ = 0;
    bool blockTransformSignals_ = false;
};

} // namespace laserapp

