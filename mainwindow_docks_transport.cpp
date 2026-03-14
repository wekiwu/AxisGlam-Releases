// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "transport_dock_compartment.h"
#include "transport_manager.h"

#include <QDockWidget>

using namespace laserapp;

void MainWindow::createTransportDock()
{
    auto *compartment = new TransportDockCompartment(this);
    compartment->setTransportManager(&TransportManager::instance());

    transportDock_ = new QDockWidget(QStringLiteral("Transport Manager"), this);
    transportDock_->setObjectName(QStringLiteral("TransportDock"));
    transportDock_->setWidget(compartment);
    // Hide before addDockWidget so QMainWindowLayout never sees a visible dock
    // during geometry initialization.
    transportDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, transportDock_);
}

void MainWindow::showTransportManager()
{
    if (transportDock_) {
        transportDock_->setVisible(!transportDock_->isVisible());
    }
}
