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
    addDockWidget(Qt::RightDockWidgetArea, transportDock_);
    transportDock_->hide(); // Start hidden
}

void MainWindow::showTransportManager()
{
    if (transportDock_) {
        transportDock_->setVisible(!transportDock_->isVisible());
    }
}
