#include "mainwindow.h"

void MainWindow::createCameraDock() {

	// Camera overlay (non-multimedia fallback) – floats on canvas
	cameraDock_ = new QWidget(canvasContainer_);
	cameraDock_->setObjectName(QStringLiteral("CameraOverlay"));
	cameraDock_->setAttribute(Qt::WA_StyledBackground, true);
	cameraDock_->setStyleSheet(
		"QWidget#CameraOverlay { background: rgba(0,0,0,0.6); "
		"border: 1px solid rgba(79,170,255,0.25); border-radius: 10px; }");
	cameraDock_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

	auto *layout = new QVBoxLayout(cameraDock_);
	layout->setContentsMargins(10, 10, 10, 10);
	layout->setSpacing(10);

	auto *msg = new QLabel(

		"Camera panel is disabled because Qt6 Multimedia is not installed.\n\n"

		"To enable camera registration / alignment:\n"

		"- Install MSYS2 package: mingw-w64-x86_64-qt6-multimedia\n"

		"- Reconfigure + rebuild LaserApp\n",

		cameraDock_);

	msg->setWordWrap(true);
	msg->setStyleSheet("QLabel { color: rgba(255,255,255,0.7); font-size: 11px; background: transparent; border: none; }");

	layout->addWidget(msg);

	// Stack onto canvas grid cell (1,1) aligned to bottom
	if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
		cGrid->addWidget(cameraDock_, 1, 1, Qt::AlignBottom | Qt::AlignHCenter);
	}
	cameraDock_->raise();
	cameraDock_->hide();

	if (toggleCameraDockAction_) {

		QSignalBlocker b(toggleCameraDockAction_);

		toggleCameraDockAction_->setChecked(false);

		connect(toggleCameraDockAction_, &QAction::toggled, this, [this](bool visible) {

			if (cameraDock_) {

				cameraDock_->setVisible(visible);

				if (visible) cameraDock_->raise();

			}

		});

	}

}
