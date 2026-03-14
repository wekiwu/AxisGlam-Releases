// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_manufacture_widget.h"

#include "scene_3d_document.h"
#include "extrude_ops.h"

#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>


namespace laserapp {

Design3dManufactureWidget::Design3dManufactureWidget(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("Design3dManufactureWidget"));
    buildUi();
}

void Design3dManufactureWidget::setScene(Scene3dDocument *scene) {
    scene_ = scene;
    updateMillingInfo();
}

void Design3dManufactureWidget::buildUi() {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *printGroup = new QGroupBox(QStringLiteral("3D Printing (Additive)"), this);
    auto *printLayout = new QVBoxLayout(printGroup);

    auto *stlBtn = new QPushButton(QStringLiteral("Export as STL..."), printGroup);
    connect(stlBtn, &QPushButton::clicked, this, [this]() { emit exportStlRequested(); });
    printLayout->addWidget(stlBtn);

    auto *printBtn = new QPushButton(QStringLiteral("Send to 3D Printer..."), printGroup);
    connect(printBtn, &QPushButton::clicked, this, [this]() { emit sendToPrinterRequested(); });
    printLayout->addWidget(printBtn);

    layout->addWidget(printGroup);

    auto *cncGroup = new QGroupBox(QStringLiteral("CNC Milling (Subtractive)"), this);
    auto *cncLayout = new QVBoxLayout(cncGroup);

    auto makeSpin = [](double minVal, double maxVal, double value, int decimals = 2) {
        auto *s = new QDoubleSpinBox();
        s->setRange(minVal, maxVal);
        s->setDecimals(decimals);
        s->setValue(value);
        return s;
    };

    auto *cncForm = new QFormLayout();
    cncForm->setContentsMargins(0, 0, 0, 0);
    cncForm->setSpacing(6);

    millStrategy_ = new QComboBox(cncGroup);
    millStrategy_->addItem(QStringLiteral("Pocket"), int(MillParams::Strategy::Pocket));
    millStrategy_->addItem(QStringLiteral("Contour"), int(MillParams::Strategy::Contour));
    millStrategy_->addItem(QStringLiteral("Facing"), int(MillParams::Strategy::Facing));
    millStrategy_->addItem(QStringLiteral("Drill"), int(MillParams::Strategy::Drill));
    cncForm->addRow(QStringLiteral("Operation"), millStrategy_);

    millToolPreset_ = new QComboBox(cncGroup);
    millToolPreset_->addItem(QStringLiteral("1/8\" End Mill (3.175mm)"), 3.175);
    millToolPreset_->addItem(QStringLiteral("1/4\" End Mill (6.35mm)"), 6.35);
    millToolPreset_->addItem(QStringLiteral("2mm End Mill"), 2.0);
    millToolPreset_->addItem(QStringLiteral("1mm Detail Mill"), 1.0);
    cncForm->addRow(QStringLiteral("Tool Preset"), millToolPreset_);

    millToolDiameter_ = makeSpin(0.2, 25.0, 3.175, 3);
    millToolDiameter_->setSuffix(QStringLiteral(" mm"));
    cncForm->addRow(QStringLiteral("Tool Diameter"), millToolDiameter_);

    millStepDown_ = makeSpin(0.05, 20.0, 1.0, 3);
    millStepDown_->setSuffix(QStringLiteral(" mm"));
    cncForm->addRow(QStringLiteral("Step Down"), millStepDown_);

    millStepOverPct_ = makeSpin(5.0, 95.0, 40.0, 1);
    millStepOverPct_->setSuffix(QStringLiteral(" %"));
    cncForm->addRow(QStringLiteral("Step Over"), millStepOverPct_);

    millSafeZ_ = makeSpin(0.5, 50.0, 5.0, 2);
    millSafeZ_->setSuffix(QStringLiteral(" mm"));
    cncForm->addRow(QStringLiteral("Safe Z"), millSafeZ_);

    millFeedXY_ = makeSpin(10.0, 20000.0, 600.0, 1);
    millFeedXY_->setSuffix(QStringLiteral(" mm/min"));
    cncForm->addRow(QStringLiteral("Feed XY"), millFeedXY_);

    millFeedZ_ = makeSpin(5.0, 10000.0, 100.0, 1);
    millFeedZ_->setSuffix(QStringLiteral(" mm/min"));
    cncForm->addRow(QStringLiteral("Feed Z"), millFeedZ_);

    millSpindleRpm_ = makeSpin(100.0, 60000.0, 12000.0, 0);
    millSpindleRpm_->setSuffix(QStringLiteral(" rpm"));
    cncForm->addRow(QStringLiteral("Spindle"), millSpindleRpm_);

    millStockTop_ = makeSpin(-1000.0, 1000.0, 0.0, 3);
    millStockTop_->setSuffix(QStringLiteral(" mm"));
    cncForm->addRow(QStringLiteral("Stock Top Z"), millStockTop_);

    millTargetDepth_ = makeSpin(-1000.0, 1000.0, -5.0, 3);
    millTargetDepth_->setSuffix(QStringLiteral(" mm"));
    cncForm->addRow(QStringLiteral("Target Depth Z"), millTargetDepth_);

    millClimb_ = new QCheckBox(QStringLiteral("Climb Milling"), cncGroup);
    millClimb_->setChecked(true);
    cncForm->addRow(QString(), millClimb_);

    millSelectedOnly_ = new QCheckBox(QStringLiteral("Selected Objects Only"), cncGroup);
    millSelectedOnly_->setChecked(false);
    cncForm->addRow(QString(), millSelectedOnly_);

    cncLayout->addLayout(cncForm);

    connect(millToolPreset_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        const double d = millToolPreset_->itemData(idx).toDouble();
        if (d > 0.0) {
            millToolDiameter_->setValue(d);
            if (d >= 6.0) {
                millStepDown_->setValue(qMax(1.5, d * 0.4));
                millFeedXY_->setValue(900.0);
                millFeedZ_->setValue(180.0);
            } else if (d <= 1.2) {
                millStepDown_->setValue(0.35);
                millFeedXY_->setValue(280.0);
                millFeedZ_->setValue(70.0);
            }
        }
        updateMillingInfo();
    });

    connect(millStrategy_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) { updateMillingInfo(); });
    connect(millToolDiameter_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millStepDown_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millStepOverPct_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millSafeZ_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millFeedXY_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millFeedZ_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millSpindleRpm_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millStockTop_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millTargetDepth_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { updateMillingInfo(); });
    connect(millClimb_, &QCheckBox::toggled, this, [this](bool) { updateMillingInfo(); });
    connect(millSelectedOnly_, &QCheckBox::toggled, this, [this](bool) { updateMillingInfo(); });

    auto *cncBtn = new QPushButton(QStringLiteral("Generate Mill G-code..."), cncGroup);
    connect(cncBtn, &QPushButton::clicked, this, &Design3dManufactureWidget::generateMillGcodeToFile);
    cncLayout->addWidget(cncBtn);

    auto *cncPreviewBtn = new QPushButton(QStringLiteral("Preview Mill G-code..."), cncGroup);
    connect(cncPreviewBtn, &QPushButton::clicked, this, &Design3dManufactureWidget::previewMillGcode);
    cncLayout->addWidget(cncPreviewBtn);

    layout->addWidget(cncGroup);

    infoLabel_ = new QLabel(this);
    infoLabel_->setWordWrap(true);
    layout->addWidget(infoLabel_);

    layout->addStretch();

    updateMillingInfo();

    setStyleSheet(QStringLiteral(R"(
        QWidget#Design3dManufactureWidget {
            background: transparent;
            color: #c8ccd4;
            font-size: 12px;
        }
        QGroupBox {
            border: 1px solid #2a2d38;
            border-radius: 6px;
            margin-top: 8px;
            padding-top: 8px;
            background: #1b1e27;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 8px;
            padding: 0 4px;
            color: #9fb2d6;
        }
        QPushButton {
            background: #2a2f3d;
            border: 1px solid #3b4256;
            border-radius: 4px;
            padding: 6px 8px;
            color: #d4d9e4;
        }
        QPushButton:hover {
            background: #33405a;
            border-color: #4a90d9;
        }
    )"));
}

MillParams Design3dManufactureWidget::currentMillParams() const {
    MillParams params;
    if (!millStrategy_) return params;

    params.strategy = static_cast<MillParams::Strategy>(millStrategy_->currentData().toInt());
    params.toolDiameter = float(millToolDiameter_->value());
    params.stepDown = float(millStepDown_->value());
    params.stepOver = float(millStepOverPct_->value() / 100.0);
    params.safeZ = float(millSafeZ_->value());
    params.feedXY = float(millFeedXY_->value());
    params.feedZ = float(millFeedZ_->value());
    params.spindleRpm = float(millSpindleRpm_->value());
    params.stockTop = float(millStockTop_->value());
    params.targetDepth = float(millTargetDepth_->value());
    params.climbMill = millClimb_ ? millClimb_->isChecked() : true;
    return params;
}

TriangleMesh Design3dManufactureWidget::currentMillingMesh() const {
    if (!scene_) return {};
    if (millSelectedOnly_ && millSelectedOnly_->isChecked() && !scene_->selectedIndices().isEmpty()) {
        return scene_->mergeSelected();
    }
    return scene_->mergeAllVisible();
}

void Design3dManufactureWidget::generateMillGcodeToFile() {
    TriangleMesh mesh = currentMillingMesh();
    if (!mesh.isValid()) {
        QMessageBox::warning(this, QStringLiteral("CNC Export"), QStringLiteral("No valid mesh to mill."));
        return;
    }

    const MillParams params = currentMillParams();
    const QString gcode = generateMillGcodeFromMesh(mesh, params);
    if (gcode.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("CNC Export"), QStringLiteral("Failed to generate G-code."));
        return;
    }

    const QString path = QFileDialog::getSaveFileName(this,
        QStringLiteral("Save Mill G-code"), QString(),
        QStringLiteral("G-code Files (*.gcode *.nc *.ngc);;All Files (*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("CNC Export"), QStringLiteral("Failed to write file."));
        return;
    }

    file.write(gcode.toUtf8());
    file.close();

    updateMillingInfo(QStringLiteral("Generated %1 lines to %2")
        .arg(gcode.count('\n'))
        .arg(QFileInfo(path).fileName()));

    QMessageBox::information(this, QStringLiteral("CNC Export"), QStringLiteral("Mill G-code saved successfully."));
}

void Design3dManufactureWidget::previewMillGcode() {
    TriangleMesh mesh = currentMillingMesh();
    if (!mesh.isValid()) {
        QMessageBox::warning(this, QStringLiteral("CNC Preview"), QStringLiteral("No valid mesh to mill."));
        return;
    }

    const MillParams params = currentMillParams();
    const QString gcode = generateMillGcodeFromMesh(mesh, params);
    if (gcode.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("CNC Preview"), QStringLiteral("Failed to generate G-code."));
        return;
    }

    int rapidCount = 0;
    int cutCount = 0;
    const QStringList lines = gcode.split('\n');
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed().toUpper();
        if (trimmed.startsWith(QStringLiteral("G0"))) ++rapidCount;
        if (trimmed.startsWith(QStringLiteral("G1")) || trimmed.startsWith(QStringLiteral("G2")) || trimmed.startsWith(QStringLiteral("G3"))) ++cutCount;
    }

    auto *dlg = new QDialog(this);
    dlg->setWindowTitle(QStringLiteral("Mill Toolpath Preview"));
    dlg->resize(760, 520);
    auto *dlgLayout = new QVBoxLayout(dlg);

    auto *summary = new QLabel(QStringLiteral("Lines: %1  |  Rapids: %2  |  Cutting moves: %3")
        .arg(lines.size()).arg(rapidCount).arg(cutCount), dlg);
    dlgLayout->addWidget(summary);

    auto *edit = new QTextEdit(dlg);
    edit->setReadOnly(true);
    edit->setPlainText(gcode);
    edit->setFontFamily(QStringLiteral("Consolas"));
    dlgLayout->addWidget(edit);
    dlg->show();

    updateMillingInfo(QStringLiteral("Previewed toolpath (%1 lines)").arg(lines.size()));
}

void Design3dManufactureWidget::updateMillingInfo(const QString &statusText) {
    if (!infoLabel_) return;

    const int objectCount = scene_ ? scene_->objectCount() : 0;
    const int selectedCount = scene_ ? scene_->selectedIndices().size() : 0;
    const QString scope = (millSelectedOnly_ && millSelectedOnly_->isChecked())
        ? QStringLiteral("selected")
        : QStringLiteral("visible");

    QString text = QStringLiteral("Milling scope: %1 objects (%2 selected)")
        .arg(objectCount)
        .arg(selectedCount);
    text += QStringLiteral("  |  Mesh source: %1").arg(scope);

    if (!statusText.isEmpty()) {
        text += QStringLiteral("\n%1").arg(statusText);
    }

    infoLabel_->setText(text);
}

} // namespace laserapp

