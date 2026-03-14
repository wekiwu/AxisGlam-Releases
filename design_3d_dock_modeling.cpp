// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_dock.h"
#include "scene_3d_document.h"
#include "canvas_3d_widget.h"
#include "subdivision.h"
#include "procedural_noise.h"
#include "matcap_material.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>


namespace laserapp {

// ============================================================================
// Subdivision Level Changed
// ============================================================================

void Design3dDock::onSubdivisionLevelChanged(int value) {
    if (blockTransformSignals_ || !scene_) return;

    auto indices = selectedIndices();
    if (indices.isEmpty()) return;

    for (int idx : indices) {
        if (idx >= 0 && idx < scene_->objectCount()) {
            scene_->object(idx).subdivisionLevel = value;
        }
    }

    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

// ============================================================================
// Smooth Shading Changed
// ============================================================================

void Design3dDock::onSmoothShadingChanged(bool checked) {
    if (blockTransformSignals_ || !scene_) return;

    auto indices = selectedIndices();
    if (indices.isEmpty()) return;

    for (int idx : indices) {
        if (idx >= 0 && idx < scene_->objectCount()) {
            scene_->object(idx).smoothShading = checked;
        }
    }

    if (canvas_) canvas_->rebuildFromScene();
    emit sceneModified();
}

// ============================================================================
// Matcap Preset Changed
// ============================================================================

void Design3dDock::onMatcapPresetChanged(int index) {
    if (canvas_) {
        canvas_->setMatcapPreset(index);
        // Switch to Material viewport shading to see the matcap
        canvas_->setViewportShading(ViewportShading::Material);
    }
}

// ============================================================================
// Noise Displacement Dialog
// ============================================================================

void Design3dDock::applyNoiseDisplacement() {
    if (!scene_ || !canvas_) return;

    auto indices = selectedIndices();
    if (indices.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Noise Displacement"),
            QStringLiteral("Select an object first."));
        return;
    }

    // Create dialog with noise parameters
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Procedural Noise Displacement"));
    dlg.setMinimumWidth(350);
    dlg.setStyleSheet(QStringLiteral(
        "QDialog { background: #1e2028; color: #c8cdd8; }"
        "QLabel { color: #c8cdd8; font-size: 12px; }"
        "QComboBox, QDoubleSpinBox, QSpinBox {"
        "  background: #282c34; color: #e0e4ec; border: 1px solid #3a3f4b;"
        "  border-radius: 4px; padding: 4px 8px; font-size: 12px;"
        "}"
        "QComboBox:hover, QDoubleSpinBox:hover, QSpinBox:hover {"
        "  border-color: rgba(64, 180, 255, 0.5);"
        "}"
        "QComboBox::drop-down { border: none; }"
        "QComboBox QAbstractItemView {"
        "  background: #1e2028; color: #c8cdd8; border: 1px solid rgba(64,180,255,0.3);"
        "  selection-background-color: rgba(64,180,255,0.2);"
        "}"
        "QCheckBox { color: #c8cdd8; font-size: 12px; spacing: 6px; }"
        "QCheckBox::indicator { width: 14px; height: 14px; border-radius: 3px;"
        "  border: 1px solid #3a3f4b; background: #282c34;"
        "}"
        "QCheckBox::indicator:checked { background: rgba(64,180,255,0.6); border-color: rgba(64,180,255,0.8); }"
        "QPushButton {"
        "  background: #282c34; color: #c8cdd8; border: 1px solid #3a3f4b;"
        "  border-radius: 4px; padding: 6px 16px; font-size: 12px;"
        "}"
        "QPushButton:hover { background: rgba(64,180,255,0.15); border-color: rgba(64,180,255,0.4); }"
        "QPushButton:pressed { background: rgba(64,180,255,0.25); }"
    ));

    auto *layout = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();

    auto *presetCombo = new QComboBox();
    presetCombo->addItem(QStringLiteral("Custom"));
    presetCombo->addItem(QStringLiteral("Scales"));
    presetCombo->addItem(QStringLiteral("Bark"));
    presetCombo->addItem(QStringLiteral("Stone"));
    presetCombo->addItem(QStringLiteral("Metal"));
    presetCombo->addItem(QStringLiteral("Organic"));
    presetCombo->addItem(QStringLiteral("Terrain"));
    presetCombo->addItem(QStringLiteral("Fabric"));
    form->addRow(QStringLiteral("Preset"), presetCombo);

    auto *typeCombo = new QComboBox();
    typeCombo->addItem(QStringLiteral("Perlin"));
    typeCombo->addItem(QStringLiteral("Simplex"));
    typeCombo->addItem(QStringLiteral("Ridged"));
    typeCombo->addItem(QStringLiteral("Turbulence"));
    typeCombo->setCurrentIndex(1); // Simplex default
    form->addRow(QStringLiteral("Noise Type"), typeCombo);

    auto *frequencySpin = new QDoubleSpinBox();
    frequencySpin->setRange(0.001, 10.0);
    frequencySpin->setValue(0.1);
    frequencySpin->setDecimals(3);
    frequencySpin->setSingleStep(0.01);
    form->addRow(QStringLiteral("Frequency"), frequencySpin);

    auto *amplitudeSpin = new QDoubleSpinBox();
    amplitudeSpin->setRange(0.01, 100.0);
    amplitudeSpin->setValue(1.0);
    amplitudeSpin->setDecimals(2);
    amplitudeSpin->setSingleStep(0.1);
    amplitudeSpin->setSuffix(QStringLiteral(" mm"));
    form->addRow(QStringLiteral("Amplitude"), amplitudeSpin);

    auto *octavesSpin = new QSpinBox();
    octavesSpin->setRange(1, 8);
    octavesSpin->setValue(4);
    form->addRow(QStringLiteral("Octaves"), octavesSpin);

    auto *persistenceSpin = new QDoubleSpinBox();
    persistenceSpin->setRange(0.1, 1.0);
    persistenceSpin->setValue(0.5);
    persistenceSpin->setDecimals(2);
    persistenceSpin->setSingleStep(0.05);
    form->addRow(QStringLiteral("Persistence"), persistenceSpin);

    auto *subdivFirstCheck = new QCheckBox(QStringLiteral("Subdivide first (smoother result)"));
    subdivFirstCheck->setChecked(true);
    form->addRow(subdivFirstCheck);

    auto *subdivLevelSpin = new QSpinBox();
    subdivLevelSpin->setRange(1, 4);
    subdivLevelSpin->setValue(2);
    form->addRow(QStringLiteral("Subdivision Level"), subdivLevelSpin);

    layout->addLayout(form);

    // Wire preset changes to update parameter fields
    connect(presetCombo, qOverload<int>(&QComboBox::currentIndexChanged), [&](int idx) {
        if (idx <= 0) return; // Custom
        auto preset = static_cast<DisplacementPreset>(idx);
        auto params = procedural_noise::presetParams(preset);
        typeCombo->setCurrentIndex(static_cast<int>(params.type));
        frequencySpin->setValue(double(params.frequency));
        amplitudeSpin->setValue(double(params.amplitude));
        octavesSpin->setValue(params.octaves);
        persistenceSpin->setValue(double(params.persistence));
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() != QDialog::Accepted) return;

    // Build noise params
    NoiseParams params;
    params.type = static_cast<NoiseType>(typeCombo->currentIndex());
    params.frequency = float(frequencySpin->value());
    params.amplitude = float(amplitudeSpin->value());
    params.octaves = octavesSpin->value();
    params.persistence = float(persistenceSpin->value());

    // Apply to selected objects
    for (int idx : indices) {
        if (idx < 0 || idx >= scene_->objectCount()) continue;
        auto &obj = scene_->object(idx);

        TriangleMesh mesh = obj.originalMesh;

        // Optionally subdivide first for more detail
        if (subdivFirstCheck->isChecked()) {
            mesh = subdivision::subdivideLoop(mesh, subdivLevelSpin->value());
        }

        // Apply noise displacement
        procedural_noise::applyDisplacement(mesh, params);

        obj.originalMesh = mesh;
        obj.smoothShading = true;
        obj.subdivisionLevel = 0; // Baked in
    }

    canvas_->rebuildFromScene();
    updateTransformUi();
    emit sceneModified();
}

// ============================================================================
// Enter Sculpt Mode
// ============================================================================

void Design3dDock::enterSculptMode() {
    if (!canvas_ || !scene_) return;

    auto indices = selectedIndices();
    if (indices.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Sculpt Mode"),
            QStringLiteral("Select an object first."));
        return;
    }

    canvas_->enterSculptMode();
}

} // namespace laserapp

