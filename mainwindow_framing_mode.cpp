// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// mainwindow_framing_mode.cpp
#include "pch.h"
#include "mainwindow.h"

void MainWindow::handleFrameSelection() {
	enterFramingMode();
	triggerFrameSelection();
}

void MainWindow::handleFrameAll() {
	if (!framingModeActive_) {
		enterFramingMode();
	}
	triggerFrameAll();
}

void MainWindow::handleFrameOutline() {
	if (!framingModeActive_) {
		enterFramingMode();
	}
	triggerFrameOutline();
}

void MainWindow::enterFramingMode() {
	if (framingModeActive_) return;

	framingModeActive_ = true;
	framingModeCount_ = 0;

	// Show status indicator
	updateFramingModeUI();

	// Show Frame Again button if it exists
	if (frameAgainButton_) {
		frameAgainButton_->setVisible(true);
	}
}

void MainWindow::exitFramingMode() {
	if (!framingModeActive_) return;

	framingModeActive_ = false;
	framingModeCount_ = 0;

	// Clear status indicator
	updateFramingModeUI();

	// Hide Frame Again button
	if (frameAgainButton_) {
		frameAgainButton_->setVisible(false);
	}

	statusBar()->showMessage("Framing mode exited", 2000);
}

void MainWindow::updateFramingModeUI() {
	if (framingModeActive_) {
		QString msg = QString("FRAMING MODE (press F7/Esc to exit, %1 frames)").arg(framingModeCount_);
		statusBar()->showMessage(msg, 0); // Show until explicitly cleared
	} else {
		statusBar()->clearMessage();
	}
}

void MainWindow::triggerFrameSelection() {
	framingModeCount_++;
	updateFramingModeUI();
	enqueueFrameSelectionJob();
}

void MainWindow::triggerFrameAll() {
	framingModeCount_++;
	updateFramingModeUI();
	enqueueFrameRectJob();
}

void MainWindow::triggerFrameOutline() {
	framingModeCount_++;
	updateFramingModeUI();
	enqueueFrameOutline();
}
