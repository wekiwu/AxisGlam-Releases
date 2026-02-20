#include "mainwindow.h"
#include "camera_dock_widget.h"
#include "camera_manager.h"

void MainWindow::createCameraDock() {

	// Multi-camera dock widget – floats on canvas
	cameraDockWidget_ = new CameraDockWidget(cameraManager_, preview_, canvasContainer_);
	cameraDockWidget_->setObjectName(QStringLiteral("CameraDockWidget"));
	cameraDockWidget_->setAttribute(Qt::WA_StyledBackground, true);
	cameraDockWidget_->setStyleSheet(
		"QWidget#CameraDockWidget { background: rgba(0,0,0,0.6); "
		"border: 1px solid rgba(79,170,255,0.25); border-radius: 10px; }");
	cameraDockWidget_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

	// Alias for toggle action compatibility
	cameraDock_ = cameraDockWidget_;

	// Stack onto canvas grid cell (1,1) aligned to bottom
	if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
		cGrid->addWidget(cameraDockWidget_, 1, 1, Qt::AlignBottom | Qt::AlignHCenter);
	}
	cameraDockWidget_->raise();
	cameraDockWidget_->hide();

	if (toggleCameraDockAction_) {

		QSignalBlocker b(toggleCameraDockAction_);

		toggleCameraDockAction_->setChecked(false);

		connect(toggleCameraDockAction_, &QAction::toggled, this, [this](bool visible) {

			if (cameraDockWidget_) {

				cameraDockWidget_->setVisible(visible);

				if (visible) cameraDockWidget_->raise();

			}

		});

	}

}
