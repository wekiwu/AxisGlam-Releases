#include "pch.h"
#include "mainwindow.h"
#include "print_3d_dialog.h"

// ---------------------------------------------------------------------------
// show3dPrintDialog — Launch the Slice & Print dialog for FDM 3D printers
// ---------------------------------------------------------------------------

void MainWindow::show3dPrintDialog()
{
	auto *dlg = new laserapp::Print3dDialog(this);
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	dlg->showMaximized();
}
