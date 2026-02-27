#include "pch.h"
#include "design_3d_dock.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "mesh_ops.h"
#include "mesh_import.h"
#include "extrude_ops.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QMatrix4x4>
#include <QTextEdit>

#if !defined(__ANDROID__)

namespace laserapp {

static QVector3D meshLocalExtents(const TriangleMesh &mesh) {
    if (mesh.vertices.isEmpty()) return QVector3D(1.0f, 1.0f, 1.0f);

    QVector3D mn(1e9f, 1e9f, 1e9f);
    QVector3D mx(-1e9f, -1e9f, -1e9f);
    for (const auto &v : mesh.vertices) {
        mn.setX(qMin(mn.x(), v.x()));
        mn.setY(qMin(mn.y(), v.y()));
        mn.setZ(qMin(mn.z(), v.z()));
        mx.setX(qMax(mx.x(), v.x()));
        mx.setY(qMax(mx.y(), v.y()));
        mx.setZ(qMax(mx.z(), v.z()));
    }

    QVector3D ext = mx - mn;
    ext.setX(qMax(ext.x(), 1e-6f));
    ext.setY(qMax(ext.y(), 1e-6f));
    ext.setZ(qMax(ext.z(), 1e-6f));
    return ext;
}

// ============================================================================
// Constructor / Destructor
// ============================================================================

Design3dDock::Design3dDock(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("Design3dToolsDock"));
    buildUi();
}

Design3dDock::~Design3dDock() = default;

// ============================================================================
// Scene / Canvas
// ============================================================================

void Design3dDock::setScene(Scene3dDocument *scene) {
    scene_ = scene;
    refreshObjectTree();
    updateTransformUi();
}

void Design3dDock::setCanvas(Canvas3dWidget *canvas) {
    canvas_ = canvas;
}

// ============================================================================
// Build UI
// ============================================================================

void Design3dDock::buildUi() {
    auto *container = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(container);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    tabs_ = new QTabWidget(container);

    // ── Tab 1: Scene (Object Tree) ──
    {
        auto *sceneTab = new QWidget();
        auto *sceneLayout = new QVBoxLayout(sceneTab);
        sceneLayout->setContentsMargins(4, 4, 4, 4);

        objectTree_ = new QTreeWidget(sceneTab);
        objectTree_->setHeaderLabels({QStringLiteral("Object"), QStringLiteral("Type")});
        objectTree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        objectTree_->setRootIsDecorated(false);
        connect(objectTree_, &QTreeWidget::itemSelectionChanged, this, &Design3dDock::onTreeSelectionChanged);
        sceneLayout->addWidget(objectTree_, 1);

        auto *btnRow = new QHBoxLayout();
        auto *delBtn = new QPushButton(QStringLiteral("Delete"));
        auto *dupBtn = new QPushButton(QStringLiteral("Duplicate"));
        connect(delBtn, &QPushButton::clicked, this, &Design3dDock::deleteSelected);
        connect(dupBtn, &QPushButton::clicked, this, &Design3dDock::duplicateSelected);
        btnRow->addWidget(delBtn);
        btnRow->addWidget(dupBtn);
        btnRow->addStretch();
        sceneLayout->addLayout(btnRow);

        // Transform section
        auto *txGroup = new QGroupBox(QStringLiteral("Transform"));
        auto *txForm = new QFormLayout(txGroup);

        auto makeSpin = [](double mn, double mx, double val, int dec = 2) {
            auto *s = new QDoubleSpinBox();
            s->setRange(mn, mx);
            s->setDecimals(dec);
            s->setValue(val);
            s->setSingleStep(1.0);
            return s;
        };

        auto *posRow = new QHBoxLayout();
        posX_ = makeSpin(-9999, 9999, 0);
        posY_ = makeSpin(-9999, 9999, 0);
        posZ_ = makeSpin(-9999, 9999, 0);
        posRow->addWidget(new QLabel(QStringLiteral("X")));
        posRow->addWidget(posX_);
        posRow->addWidget(new QLabel(QStringLiteral("Y")));
        posRow->addWidget(posY_);
        posRow->addWidget(new QLabel(QStringLiteral("Z")));
        posRow->addWidget(posZ_);
        txForm->addRow(QStringLiteral("Position"), posRow);

        auto *rotRow = new QHBoxLayout();
        rotX_ = makeSpin(-360, 360, 0, 1);
        rotY_ = makeSpin(-360, 360, 0, 1);
        rotZ_ = makeSpin(-360, 360, 0, 1);
        rotRow->addWidget(new QLabel(QStringLiteral("X")));
        rotRow->addWidget(rotX_);
        rotRow->addWidget(new QLabel(QStringLiteral("Y")));
        rotRow->addWidget(rotY_);
        rotRow->addWidget(new QLabel(QStringLiteral("Z")));
        rotRow->addWidget(rotZ_);
        txForm->addRow(QStringLiteral("Rotation"), rotRow);

        auto *sclRow = new QHBoxLayout();
        sclX_ = makeSpin(0.01, 100, 1, 3);
        sclY_ = makeSpin(0.01, 100, 1, 3);
        sclZ_ = makeSpin(0.01, 100, 1, 3);
        sclRow->addWidget(new QLabel(QStringLiteral("X")));
        sclRow->addWidget(sclX_);
        sclRow->addWidget(new QLabel(QStringLiteral("Y")));
        sclRow->addWidget(sclY_);
        sclRow->addWidget(new QLabel(QStringLiteral("Z")));
        sclRow->addWidget(sclZ_);
        txForm->addRow(QStringLiteral("Scale"), sclRow);

        auto *sizeRow = new QHBoxLayout();
        sizeX_ = makeSpin(0.01, 99999, 1, 3);
        sizeY_ = makeSpin(0.01, 99999, 1, 3);
        sizeZ_ = makeSpin(0.01, 99999, 1, 3);
        sizeRow->addWidget(new QLabel(QStringLiteral("X")));
        sizeRow->addWidget(sizeX_);
        sizeRow->addWidget(new QLabel(QStringLiteral("Y")));
        sizeRow->addWidget(sizeY_);
        sizeRow->addWidget(new QLabel(QStringLiteral("Z")));
        sizeRow->addWidget(sizeZ_);
        txForm->addRow(QStringLiteral("Size (mm)"), sizeRow);

        for (auto *s : {posX_, posY_, posZ_, rotX_, rotY_, rotZ_, sclX_, sclY_, sclZ_, sizeX_, sizeY_, sizeZ_}) {
            connect(s, &QDoubleSpinBox::valueChanged, this, &Design3dDock::onTransformChanged);
        }

        sceneLayout->addWidget(txGroup);
        tabs_->addTab(sceneTab, QStringLiteral("Scene"));
    }

    // ── Tab 2: Create ──
    {
        auto *createTab = new QWidget();
        auto *createLayout = new QVBoxLayout(createTab);
        createLayout->setContentsMargins(4, 4, 4, 4);

        primTypeCombo_ = new QComboBox(createTab);
        primTypeCombo_->addItems({
            QStringLiteral("Box"),
            QStringLiteral("Cylinder"),
            QStringLiteral("Sphere"),
            QStringLiteral("Cone"),
            QStringLiteral("Torus")
        });
        createLayout->addWidget(primTypeCombo_);

        auto *paramForm = new QFormLayout();
        primParamA_ = new QDoubleSpinBox(); primParamA_->setRange(0.1, 9999); primParamA_->setValue(20);
        primParamB_ = new QDoubleSpinBox(); primParamB_->setRange(0.1, 9999); primParamB_->setValue(20);
        primParamC_ = new QDoubleSpinBox(); primParamC_->setRange(0.0, 9999); primParamC_->setValue(20);
        primSegments_ = new QSpinBox(); primSegments_->setRange(3, 256); primSegments_->setValue(32);
        primLabelA_ = new QLabel(QStringLiteral("Width"));
        primLabelB_ = new QLabel(QStringLiteral("Depth"));
        primLabelC_ = new QLabel(QStringLiteral("Height"));
        paramForm->addRow(primLabelA_, primParamA_);
        paramForm->addRow(primLabelB_, primParamB_);
        paramForm->addRow(primLabelC_, primParamC_);
        paramForm->addRow(QStringLiteral("Segments"), primSegments_);
        createLayout->addLayout(paramForm);

        connect(primTypeCombo_, &QComboBox::currentIndexChanged, this, &Design3dDock::onPrimitiveParamChanged);

        auto *addBtn = new QPushButton(QStringLiteral("Add Primitive"));
        connect(addBtn, &QPushButton::clicked, this, [this]() {
            int type = primTypeCombo_ ? primTypeCombo_->currentIndex() : 0;
            switch (type) {
                case 0: addBox(); break;
                case 1: addCylinder(); break;
                case 2: addSphere(); break;
                case 3: addCone(); break;
                case 4: addTorus(); break;
            }
        });
        createLayout->addWidget(addBtn);

        auto *importBtn = new QPushButton(QStringLiteral("Import Mesh (STL/OBJ)..."));
        connect(importBtn, &QPushButton::clicked, this, &Design3dDock::importMesh);
        createLayout->addWidget(importBtn);

        createLayout->addStretch();
        tabs_->addTab(createTab, QStringLiteral("Create"));
    }

    // ── Tab 3: Boolean ──
    {
        auto *boolTab = new QWidget();
        auto *boolLayout = new QVBoxLayout(boolTab);
        boolLayout->setContentsMargins(4, 4, 4, 4);

        auto *info = new QLabel(QStringLiteral("Select two or more objects, then apply a boolean operation."));
        info->setWordWrap(true);
        boolLayout->addWidget(info);

        auto *unionBtn = new QPushButton(QStringLiteral("Union (A + B)"));
        auto *diffBtn  = new QPushButton(QStringLiteral("Difference (A - B)"));
        auto *interBtn = new QPushButton(QStringLiteral("Intersection (A ∩ B)"));
        connect(unionBtn, &QPushButton::clicked, this, &Design3dDock::boolUnion);
        connect(diffBtn, &QPushButton::clicked, this, &Design3dDock::boolDifference);
        connect(interBtn, &QPushButton::clicked, this, &Design3dDock::boolIntersection);
        boolLayout->addWidget(unionBtn);
        boolLayout->addWidget(diffBtn);
        boolLayout->addWidget(interBtn);

        boolLayout->addStretch();
        tabs_->addTab(boolTab, QStringLiteral("Boolean"));
    }

    // ── Tab 4: Face Edit ──
    {
        auto *faceTab = new QWidget();
        auto *faceLayout = new QVBoxLayout(faceTab);
        faceLayout->setContentsMargins(4, 4, 4, 4);

        auto *faceInfo = new QLabel(QStringLiteral(
            "Select an object and use the left toolbar to enter face editing mode.\n\n"
            "Tools:\n"
            "• Face Select (F) — click faces to select\n"
            "• Extrude (E) — select face, drag to extrude\n"
            "• Inset (I) — shrink face inward\n"
            "• Loop Cut (Ctrl+R) — cut edge loops\n"
            "• Knife (K) — cut through mesh"));
        faceInfo->setWordWrap(true);
        faceLayout->addWidget(faceInfo);

        auto *enterFaceBtn = new QPushButton(QStringLiteral("Enter Face Mode"));
        connect(enterFaceBtn, &QPushButton::clicked, this, [this]() {
            if (!canvas_ || !scene_) return;
            auto sel = scene_->selectedIndices();
            if (sel.isEmpty()) {
                QMessageBox::information(this, QStringLiteral("Face Mode"),
                    QStringLiteral("Select an object first."));
                return;
            }
            canvas_->enterFaceMode(sel.first());
            canvas_->setActiveTool(Tool3d::FaceSelect);
        });
        faceLayout->addWidget(enterFaceBtn);

        auto *exitFaceBtn = new QPushButton(QStringLiteral("Exit Face Mode"));
        connect(exitFaceBtn, &QPushButton::clicked, this, [this]() {
            if (canvas_) {
                canvas_->commitFaceEdits();
                canvas_->exitFaceMode();
                canvas_->setActiveTool(Tool3d::Select);
                refreshObjectTree();
                emit sceneModified();
            }
        });
        faceLayout->addWidget(exitFaceBtn);

        auto *subdivBtn = new QPushButton(QStringLiteral("Subdivide Selected Faces"));
        connect(subdivBtn, &QPushButton::clicked, this, [this]() {
            if (!canvas_ || !canvas_->inFaceMode()) return;
            auto *hm = canvas_->editMesh();
            if (!hm) return;
            auto selFaces = hm->selectedFaces();
            for (int fi : selFaces) {
                hm->subdivideFace(fi);
            }
            canvas_->commitFaceEdits();
            emit sceneModified();
        });
        faceLayout->addWidget(subdivBtn);

        auto *numericGroup = new QGroupBox(QStringLiteral("Exact Face Operations"));
        auto *numericForm = new QFormLayout(numericGroup);

        auto *extrudeAmountSpin = new QDoubleSpinBox(numericGroup);
        extrudeAmountSpin->setRange(-10000.0, 10000.0);
        extrudeAmountSpin->setDecimals(3);
        extrudeAmountSpin->setSingleStep(0.1);
        extrudeAmountSpin->setValue(2.0);
        extrudeAmountSpin->setSuffix(QStringLiteral(" mm"));
        numericForm->addRow(QStringLiteral("Extrude"), extrudeAmountSpin);

        auto *insetAmountSpin = new QDoubleSpinBox(numericGroup);
        insetAmountSpin->setRange(0.001, 10000.0);
        insetAmountSpin->setDecimals(3);
        insetAmountSpin->setSingleStep(0.1);
        insetAmountSpin->setValue(2.0);
        insetAmountSpin->setSuffix(QStringLiteral(" mm"));
        numericForm->addRow(QStringLiteral("Inset"), insetAmountSpin);

        auto *applyExtrudeBtn = new QPushButton(QStringLiteral("Apply Exact Extrude"), numericGroup);
        connect(applyExtrudeBtn, &QPushButton::clicked, this, [this, extrudeAmountSpin]() {
            if (!canvas_ || !scene_) return;

            if (!canvas_->inFaceMode()) {
                auto sel = scene_->selectedIndices();
                if (sel.isEmpty()) {
                    QMessageBox::information(this, QStringLiteral("Exact Extrude"),
                        QStringLiteral("Select an object first, then select faces."));
                    return;
                }
                canvas_->enterFaceMode(sel.first());
            }

            auto *hm = canvas_->editMesh();
            if (!hm) return;
            const QList<int> selFaces = hm->selectedFaces();
            if (selFaces.isEmpty()) {
                QMessageBox::information(this, QStringLiteral("Exact Extrude"),
                    QStringLiteral("Select one or more faces first."));
                return;
            }

            hm->extrudeFaces(selFaces, float(extrudeAmountSpin->value()));
            canvas_->commitFaceEdits();
            emit sceneModified();
        });
        numericForm->addRow(applyExtrudeBtn);

        auto *applyInsetBtn = new QPushButton(QStringLiteral("Apply Exact Inset"), numericGroup);
        connect(applyInsetBtn, &QPushButton::clicked, this, [this, insetAmountSpin]() {
            if (!canvas_ || !scene_) return;

            if (!canvas_->inFaceMode()) {
                auto sel = scene_->selectedIndices();
                if (sel.isEmpty()) {
                    QMessageBox::information(this, QStringLiteral("Exact Inset"),
                        QStringLiteral("Select an object first, then select faces."));
                    return;
                }
                canvas_->enterFaceMode(sel.first());
            }

            auto *hm = canvas_->editMesh();
            if (!hm) return;
            QList<int> selFaces = hm->selectedFaces();
            if (selFaces.isEmpty()) {
                QMessageBox::information(this, QStringLiteral("Exact Inset"),
                    QStringLiteral("Select one or more faces first."));
                return;
            }

            std::sort(selFaces.begin(), selFaces.end(), std::greater<int>());
            const float amount = float(insetAmountSpin->value());
            for (int fi : selFaces) {
                hm->insetFace(fi, amount);
            }

            canvas_->commitFaceEdits();
            emit sceneModified();
        });
        numericForm->addRow(applyInsetBtn);

        faceLayout->addWidget(numericGroup);

        faceLayout->addStretch();
        tabs_->addTab(faceTab, QStringLiteral("Face Edit"));
    }

    // ── Tab 5: Export / Manufacturing ──
    {
        auto *exportTab = new QWidget();
        auto *exportLayout = new QVBoxLayout(exportTab);
        exportLayout->setContentsMargins(4, 4, 4, 4);

        // 3D Printing section
        auto *printGroup = new QGroupBox(QStringLiteral("3D Printing (Additive)"));
        auto *printLayout = new QVBoxLayout(printGroup);

        auto *stlBtn = new QPushButton(QStringLiteral("Export as STL..."));
        connect(stlBtn, &QPushButton::clicked, this, [this]() { emit exportStlRequested(); });
        printLayout->addWidget(stlBtn);

        auto *printBtn = new QPushButton(QStringLiteral("Send to 3D Printer..."));
        connect(printBtn, &QPushButton::clicked, this, [this]() { emit sendToPrinterRequested(); });
        printLayout->addWidget(printBtn);
        exportLayout->addWidget(printGroup);

        // CNC Milling section
        auto *cncGroup = new QGroupBox(QStringLiteral("CNC Milling (Subtractive)"));
        auto *cncLayout = new QVBoxLayout(cncGroup);

        auto *cncBtn = new QPushButton(QStringLiteral("Generate Mill G-code..."));
        connect(cncBtn, &QPushButton::clicked, this, [this]() {
            if (!scene_) return;
            TriangleMesh mesh = scene_->mergeAllVisible();
            if (!mesh.isValid()) {
                QMessageBox::warning(this, QStringLiteral("CNC Export"),
                    QStringLiteral("No valid mesh to mill."));
                return;
            }

            MillParams params;
            QString gcode = generateMillGcodeFromMesh(mesh, params);
            if (gcode.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("CNC Export"),
                    QStringLiteral("Failed to generate G-code."));
                return;
            }

            QString path = QFileDialog::getSaveFileName(this,
                QStringLiteral("Save Mill G-code"), QString(),
                QStringLiteral("G-code Files (*.gcode *.nc *.ngc);;All Files (*)"));
            if (path.isEmpty()) return;

            QFile file(path);
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                file.write(gcode.toUtf8());
                file.close();
                QMessageBox::information(this, QStringLiteral("CNC Export"),
                    QStringLiteral("Mill G-code saved successfully."));
            }
        });
        cncLayout->addWidget(cncBtn);

        auto *cncPreviewBtn = new QPushButton(QStringLiteral("Preview Mill G-code..."));
        connect(cncPreviewBtn, &QPushButton::clicked, this, [this]() {
            if (!scene_) return;
            TriangleMesh mesh = scene_->mergeAllVisible();
            if (!mesh.isValid()) return;

            MillParams params;
            QString gcode = generateMillGcodeFromMesh(mesh, params);
            if (gcode.isEmpty()) return;

            // Show preview in a dialog
            auto *dlg = new QDialog(this);
            dlg->setWindowTitle(QStringLiteral("Mill G-code Preview"));
            dlg->resize(600, 400);
            auto *layout = new QVBoxLayout(dlg);
            auto *edit = new QTextEdit(dlg);
            edit->setReadOnly(true);
            edit->setPlainText(gcode);
            edit->setFontFamily(QStringLiteral("Consolas"));
            layout->addWidget(edit);
            dlg->show();
        });
        cncLayout->addWidget(cncPreviewBtn);

        exportLayout->addWidget(cncGroup);

        infoLabel_ = new QLabel(exportTab);
        infoLabel_->setWordWrap(true);
        exportLayout->addWidget(infoLabel_);

        exportLayout->addStretch();
        tabs_->addTab(exportTab, QStringLiteral("Manufacture"));
    }

    mainLayout->addWidget(tabs_);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(container);

    // ── Dark Theme Styling ──
    container->setStyleSheet(QStringLiteral(R"(
        QWidget {
            background-color: #1e2028;
            color: #c8ccd4;
            font-size: 12px;
        }
        QTabWidget::pane {
            border: 1px solid #2a2d38;
            border-top: none;
            background: #1e2028;
        }
        QTabBar::tab {
            background: #252830;
            color: #8890a0;
            padding: 6px 12px;
            border: 1px solid #2a2d38;
            border-bottom: none;
            border-top-left-radius: 4px;
            border-top-right-radius: 4px;
            margin-right: 2px;
            min-width: 50px;
        }
        QTabBar::tab:selected {
            background: #1e2028;
            color: #e0e4ec;
            border-bottom: 2px solid #4a90d9;
        }
        QTabBar::tab:hover:!selected {
            background: #2e3140;
            color: #b0b8c8;
        }
        QTreeWidget {
            background: #1a1c24;
            border: 1px solid #2a2d38;
            border-radius: 4px;
            alternate-background-color: #1e2028;
            selection-background-color: rgba(70, 130, 210, 0.35);
            selection-color: #e0e8f0;
        }
        QTreeWidget::item {
            padding: 3px 4px;
            border-bottom: 1px solid #22252e;
        }
        QTreeWidget::item:hover {
            background: rgba(70, 130, 210, 0.15);
        }
        QHeaderView::section {
            background: #252830;
            color: #8890a0;
            padding: 4px 8px;
            border: none;
            border-bottom: 1px solid #2a2d38;
            font-weight: 600;
            font-size: 11px;
            text-transform: uppercase;
        }
        QPushButton {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #3a3f50, stop:1 #2e3240);
            color: #c8ccd4;
            border: 1px solid #3a3f50;
            border-radius: 4px;
            padding: 5px 12px;
            font-weight: 500;
        }
        QPushButton:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #4a5068, stop:1 #3a4058);
            border-color: #4a6090;
            color: #e0e8f0;
        }
        QPushButton:pressed {
            background: #2a2e3a;
            border-color: #4a90d9;
        }
        QGroupBox {
            font-weight: 600;
            font-size: 11px;
            color: #8890a0;
            border: 1px solid #2a2d38;
            border-radius: 6px;
            margin-top: 12px;
            padding-top: 16px;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            padding: 2px 8px;
            background: #252830;
            border-radius: 3px;
        }
        QDoubleSpinBox, QSpinBox {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            border-radius: 3px;
            padding: 2px 4px;
            selection-background-color: rgba(70, 130, 210, 0.4);
        }
        QDoubleSpinBox:focus, QSpinBox:focus {
            border-color: #4a90d9;
        }
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button,
        QSpinBox::up-button, QSpinBox::down-button {
            background: #2e3240;
            border: none;
            width: 14px;
        }
        QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover,
        QSpinBox::up-button:hover, QSpinBox::down-button:hover {
            background: #3a4058;
        }
        QComboBox {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            border-radius: 3px;
            padding: 3px 8px;
        }
        QComboBox:hover {
            border-color: #3a5080;
        }
        QComboBox::drop-down {
            background: #2e3240;
            border: none;
            width: 20px;
        }
        QComboBox QAbstractItemView {
            background: #1a1c24;
            color: #c8ccd4;
            border: 1px solid #2a2d38;
            selection-background-color: rgba(70, 130, 210, 0.35);
        }
        QLabel {
            background: transparent;
            color: #8890a0;
        }
        QScrollBar:vertical {
            background: #1a1c24;
            width: 8px;
            border: none;
        }
        QScrollBar::handle:vertical {
            background: #3a3f50;
            border-radius: 4px;
            min-height: 24px;
        }
        QScrollBar::handle:vertical:hover {
            background: #4a5068;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
    )"));
}

// ============================================================================
// Object Tree
// ============================================================================

void Design3dDock::refreshObjectTree() {
    if (!objectTree_) return;
    objectTree_->blockSignals(true);
    objectTree_->clear();

    if (scene_) {
        for (int i = 0; i < scene_->objectCount(); ++i) {
            const auto &obj = scene_->object(i);
            auto *item = new QTreeWidgetItem(objectTree_);
            item->setText(0, obj.name);
            item->setText(1, obj.primitiveType);
            item->setData(0, Qt::UserRole, i);
            if (scene_->isSelected(i)) {
                item->setSelected(true);
            }
        }
    }
    objectTree_->blockSignals(false);
    updateTransformUi();
}

// ============================================================================
// Selection sync
// ============================================================================

void Design3dDock::onTreeSelectionChanged() {
    if (!scene_) return;
    QList<int> sel;
    for (auto *item : objectTree_->selectedItems()) {
        sel.append(item->data(0, Qt::UserRole).toInt());
    }
    scene_->setSelectedIndices(sel);
    updateTransformUi();
    if (canvas_) canvas_->update();
}

int Design3dDock::selectedIndex() const {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return -1;
    return scene_->selectedIndices().first();
}

QList<int> Design3dDock::selectedIndices() const {
    if (!scene_) return {};
    return scene_->selectedIndices();
}

// ============================================================================
// Transform
// ============================================================================

void Design3dDock::updateTransformUi() {
    blockTransformSignals_ = true;
    int idx = selectedIndex();
    bool hasSelection = (idx >= 0 && scene_ && idx < scene_->objectCount());

    for (auto *s : {posX_, posY_, posZ_, rotX_, rotY_, rotZ_, sclX_, sclY_, sclZ_, sizeX_, sizeY_, sizeZ_}) {
        if (s) s->setEnabled(hasSelection);
    }

    if (hasSelection) {
        const auto &obj = scene_->object(idx);
        posX_->setValue(obj.position.x());
        posY_->setValue(obj.position.y());
        posZ_->setValue(obj.position.z());
        rotX_->setValue(obj.rotation.x());
        rotY_->setValue(obj.rotation.y());
        rotZ_->setValue(obj.rotation.z());
        sclX_->setValue(obj.scaleFactors.x());
        sclY_->setValue(obj.scaleFactors.y());
        sclZ_->setValue(obj.scaleFactors.z());

        const QVector3D baseExt = meshLocalExtents(obj.originalMesh);
        sizeX_->setValue(baseExt.x() * qAbs(obj.scaleFactors.x()));
        sizeY_->setValue(baseExt.y() * qAbs(obj.scaleFactors.y()));
        sizeZ_->setValue(baseExt.z() * qAbs(obj.scaleFactors.z()));
    }
    blockTransformSignals_ = false;

    // Update info label
    if (infoLabel_ && scene_) {
        int total = 0;
        for (int i = 0; i < scene_->objectCount(); ++i) {
            total += scene_->object(i).originalMesh.triangleCount();
        }
        infoLabel_->setText(QStringLiteral("Objects: %1  |  Triangles: %2")
            .arg(scene_->objectCount()).arg(total));
    }
}

void Design3dDock::onTransformChanged() {
    if (blockTransformSignals_) return;
    int idx = selectedIndex();
    if (!scene_ || idx < 0 || idx >= scene_->objectCount()) return;

    auto &obj = scene_->object(idx);
    obj.position = QVector3D(posX_->value(), posY_->value(), posZ_->value());
    obj.rotation = QVector3D(rotX_->value(), rotY_->value(), rotZ_->value());

    const bool sizeEdited = (sender() == sizeX_ || sender() == sizeY_ || sender() == sizeZ_);
    if (sizeEdited) {
        const QVector3D baseExt = meshLocalExtents(obj.originalMesh);
        auto signedScale = [](float oldScale, float sizeValue, float baseExtent) -> float {
            if (baseExtent <= 1e-6f) return oldScale;
            const float sign = oldScale < 0.0f ? -1.0f : 1.0f;
            return sign * (sizeValue / baseExtent);
        };

        obj.scaleFactors = QVector3D(
            signedScale(obj.scaleFactors.x(), float(sizeX_->value()), baseExt.x()),
            signedScale(obj.scaleFactors.y(), float(sizeY_->value()), baseExt.y()),
            signedScale(obj.scaleFactors.z(), float(sizeZ_->value()), baseExt.z())
        );
    } else {
        obj.scaleFactors = QVector3D(sclX_->value(), sclY_->value(), sclZ_->value());
    }

    applyTransformToObject(obj);

    if (sizeEdited) {
        updateTransformUi();
    }

    if (canvas_) {
        canvas_->rebuildFromScene();
    }
    emit sceneModified();
}

void Design3dDock::applyTransformToObject(SceneObject3d &obj) {
    QMatrix4x4 mat;
    mat.translate(obj.position);
    mat.rotate(obj.rotation.x(), 1, 0, 0);
    mat.rotate(obj.rotation.y(), 0, 1, 0);
    mat.rotate(obj.rotation.z(), 0, 0, 1);
    mat.scale(obj.scaleFactors);

    obj.transformedMesh.vertices.clear();
    obj.transformedMesh.vertices.reserve(obj.originalMesh.vertices.size());
    for (const auto &v : obj.originalMesh.vertices) {
        obj.transformedMesh.vertices.append(mat.map(v));
    }
    obj.transformedMesh.indices = obj.originalMesh.indices;
}

// ============================================================================
// Primitive param UI
// ============================================================================

void Design3dDock::onPrimitiveParamChanged() {
    if (!primTypeCombo_) return;
    int type = primTypeCombo_->currentIndex();
    static const char *labelsA[] = {"Width", "Height", "Radius", "Height", "Major R"};
    static const char *labelsB[] = {"Depth", "Radius", "", "Bottom R", "Minor R"};
    static const char *labelsC[] = {"Height", "", "", "Top R", ""};

    if (primLabelA_) primLabelA_->setText(QString::fromLatin1(labelsA[type]));
    if (primLabelB_) primLabelB_->setText(QString::fromLatin1(labelsB[type]));
    if (primLabelC_) primLabelC_->setText(QString::fromLatin1(labelsC[type]));
    if (primParamB_) primParamB_->setVisible(type != 2);
    if (primParamC_) primParamC_->setVisible(type == 0 || type == 3);
    if (primLabelB_) primLabelB_->setVisible(type != 2);
    if (primLabelC_) primLabelC_->setVisible(type == 0 || type == 3);
}

// ============================================================================
// Add Primitives
// ============================================================================

void Design3dDock::addObject(SceneObject3d obj) {
    if (!scene_) return;
    applyTransformToObject(obj);
    int idx = scene_->addObject(std::move(obj));
    scene_->setSelectedIndices({idx});
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::addBox() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Box %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("box");
    obj.paramA = primParamA_ ? primParamA_->value() : 20;
    obj.paramB = primParamB_ ? primParamB_->value() : 20;
    obj.paramC = primParamC_ ? primParamC_->value() : 20;
    obj.originalMesh = mesh_ops::createBox(QVector3D(obj.paramA, obj.paramB, obj.paramC));
    addObject(std::move(obj));
}

void Design3dDock::addCylinder() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Cylinder %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("cylinder");
    obj.paramA = primParamA_ ? primParamA_->value() : 20;
    obj.paramB = primParamB_ ? primParamB_->value() : 10;
    obj.segments = primSegments_ ? primSegments_->value() : 32;
    obj.originalMesh = mesh_ops::createCylinder(obj.paramA, obj.paramB, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addSphere() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Sphere %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("sphere");
    obj.paramA = primParamA_ ? primParamA_->value() : 10;
    obj.segments = primSegments_ ? primSegments_->value() : 32;
    obj.originalMesh = mesh_ops::createSphere(obj.paramA, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addCone() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Cone %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("cone");
    obj.paramA = primParamA_ ? primParamA_->value() : 20;
    obj.paramB = primParamB_ ? primParamB_->value() : 10;
    obj.paramC = primParamC_ ? primParamC_->value() : 0;
    obj.segments = primSegments_ ? primSegments_->value() : 32;
    obj.originalMesh = mesh_ops::createCone(obj.paramA, obj.paramB, obj.paramC, obj.segments);
    addObject(std::move(obj));
}

void Design3dDock::addTorus() {
    SceneObject3d obj;
    obj.name = QStringLiteral("Torus %1").arg(++nameCounter_);
    obj.primitiveType = QStringLiteral("torus");
    obj.paramA = primParamA_ ? primParamA_->value() : 15;
    obj.paramB = primParamB_ ? primParamB_->value() : 5;
    obj.segments = primSegments_ ? primSegments_->value() : 32;
    obj.originalMesh = mesh_ops::createTorus(obj.paramA, obj.paramB, obj.segments, obj.segments / 2);
    addObject(std::move(obj));
}

void Design3dDock::importMesh() {
    if (!scene_) return;
    QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Import 3D Mesh"),
        QString(), QStringLiteral("3D Files (*.stl *.obj);;All Files (*)"));
    if (path.isEmpty()) return;

    auto result = importTriangleMesh(path);
    if (!result.ok()) {
        QMessageBox::warning(this, QStringLiteral("Import Error"), result.error);
        return;
    }

    SceneObject3d obj;
    obj.name = QFileInfo(path).baseName();
    obj.primitiveType = QStringLiteral("imported");
    obj.originalMesh = std::move(result.mesh);
    addObject(std::move(obj));
}

// ============================================================================
// Delete / Duplicate
// ============================================================================

void Design3dDock::deleteSelected() {
    if (!scene_) return;
    auto sel = selectedIndices();
    if (sel.isEmpty()) return;
    scene_->removeObjects(sel);
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

void Design3dDock::duplicateSelected() {
    if (!scene_) return;
    auto sel = selectedIndices();
    if (sel.isEmpty()) return;

    QList<int> newIndices;
    for (int idx : sel) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        SceneObject3d copy = scene_->object(idx);
        copy.name = QStringLiteral("%1 Copy").arg(copy.name);
        copy.position += QVector3D(10, 10, 0); // Offset so it's visible
        applyTransformToObject(copy);
        int newIdx = scene_->addObject(std::move(copy));
        newIndices.append(newIdx);
    }
    scene_->setSelectedIndices(newIndices);
    refreshObjectTree();
    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

// ============================================================================
// Boolean Operations
// ============================================================================

static void performBoolean(Scene3dDocument *scene, Canvas3dWidget *canvas,
                            Design3dDock *dock,
                            TriangleMesh (*op)(const TriangleMesh&, const TriangleMesh&),
                            const QString &resultName) {
    if (!scene) return;
    auto sel = scene->selectedIndices();
    if (sel.size() < 2) {
        QMessageBox::information(dock, QStringLiteral("Boolean"),
            QStringLiteral("Select at least two objects to perform a boolean operation."));
        return;
    }

    std::sort(sel.begin(), sel.end());
    TriangleMesh result = scene->object(sel[0]).transformedMesh;
    for (int i = 1; i < sel.size(); ++i) {
        result = op(result, scene->object(sel[i]).transformedMesh);
    }

    if (!result.isValid()) {
        QMessageBox::warning(dock, QStringLiteral("Boolean"),
            QStringLiteral("Boolean operation failed. Ensure meshes are valid and overlapping."));
        return;
    }

    // Remove old objects (reverse order)
    scene->removeObjects(sel);

    SceneObject3d obj;
    obj.name = resultName;
    obj.primitiveType = QStringLiteral("boolean");
    obj.originalMesh = result;
    obj.transformedMesh = result;
    int idx = scene->addObject(std::move(obj));
    scene->setSelectedIndices({idx});

    dock->refreshObjectTree();
    if (canvas) canvas->rebuildFromScene();
    emit dock->sceneModified();
}

void Design3dDock::boolUnion() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshUnion, QStringLiteral("Union"));
}

void Design3dDock::boolDifference() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshDifference, QStringLiteral("Difference"));
}

void Design3dDock::boolIntersection() {
    performBoolean(scene_, canvas_, this, mesh_ops::meshIntersection, QStringLiteral("Intersection"));
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
