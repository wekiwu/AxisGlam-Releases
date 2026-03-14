// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "ssle_dialog.h"
#include "galvo_controller.h"

#include <QMessageBox>

void MainWindow::showSsleDialog()
{
    auto *dlg = new SsleDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("UV Subsurface Laser Engraving (SSLE)"));
    dlg->resize(960, 720);

    connect(dlg, &SsleDialog::exportReady, this, [this](const QByteArray &markData) {
        if (markData.isEmpty())
            return;

        auto settings = qobject_cast<SsleDialog *>(sender())->exportSettings();
        if (settings.format == laserapp::SsleExportSettings::Format::GalvoMarkData) {
            if (!galvoController_) {
                QMessageBox::warning(this,
                    QStringLiteral("No Galvo Controller"),
                    QStringLiteral("No galvo controller is connected. "
                                   "Please connect a galvo laser first, or export as G-code instead."));
                return;
            }
            galvoController_->sendMarkData(markData);
            statusBar()->showMessage(QStringLiteral("SSLE mark data sent to galvo controller"), 5000);
        } else {
            statusBar()->showMessage(QStringLiteral("SSLE G-code exported (%1 bytes)").arg(markData.size()), 5000);
        }
    });

    dlg->show();
}
