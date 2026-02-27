#include "pch.h"
#include "design_3d_manufacture_widget.h"

#include "scene_3d_document.h"
#include "extrude_ops.h"

#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

#if !defined(__ANDROID__)

namespace laserapp {

Design3dManufactureWidget::Design3dManufactureWidget(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("Design3dManufactureWidget"));
    buildUi();
}

void Design3dManufactureWidget::setScene(Scene3dDocument *scene) {
    scene_ = scene;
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

    auto *cncBtn = new QPushButton(QStringLiteral("Generate Mill G-code..."), cncGroup);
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

    auto *cncPreviewBtn = new QPushButton(QStringLiteral("Preview Mill G-code..."), cncGroup);
    connect(cncPreviewBtn, &QPushButton::clicked, this, [this]() {
        if (!scene_) return;
        TriangleMesh mesh = scene_->mergeAllVisible();
        if (!mesh.isValid()) return;

        MillParams params;
        QString gcode = generateMillGcodeFromMesh(mesh, params);
        if (gcode.isEmpty()) return;

        auto *dlg = new QDialog(this);
        dlg->setWindowTitle(QStringLiteral("Mill G-code Preview"));
        dlg->resize(600, 400);
        auto *dlgLayout = new QVBoxLayout(dlg);
        auto *edit = new QTextEdit(dlg);
        edit->setReadOnly(true);
        edit->setPlainText(gcode);
        edit->setFontFamily(QStringLiteral("Consolas"));
        dlgLayout->addWidget(edit);
        dlg->show();
    });
    cncLayout->addWidget(cncPreviewBtn);

    layout->addWidget(cncGroup);

    infoLabel_ = new QLabel(this);
    infoLabel_->setWordWrap(true);
    layout->addWidget(infoLabel_);

    layout->addStretch();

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

} // namespace laserapp

#endif // !defined(__ANDROID__)
