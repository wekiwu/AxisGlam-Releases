// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "print_3d_dialog.h"
#include "license_manager.h"

// ---------------------------------------------------------------------------
// show3dPrintDialog — Launch the Slice & Print dialog for FDM 3D printers
// ---------------------------------------------------------------------------

void MainWindow::show3dPrintDialog()
{
	REQUIRE_PRO_LICENSE();
	auto *dlg = new laserapp::Print3dDialog(this);
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	dlg->showMaximized();
}
