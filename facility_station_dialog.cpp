// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "facility_station_dialog.h"
#include "facility_graph.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QVBoxLayout>

namespace laserapp {

// ===========================================================================
// Construction
// ===========================================================================

FacilityStationDialog::FacilityStationDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Edit Station"));
    setMinimumWidth(320);

    auto *mainLayout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    // Name
    nameEdit_ = new QLineEdit(this);
    nameEdit_->setPlaceholderText(QStringLiteral("Station name"));
    form->addRow(QStringLiteral("Name:"), nameEdit_);

    // Type
    typeCombo_ = new QComboBox(this);
    typeCombo_->addItem(QStringLiteral("Machine"),
                        static_cast<int>(FacilityStation::Type::Machine));
    typeCombo_->addItem(QStringLiteral("Storage"),
                        static_cast<int>(FacilityStation::Type::Storage));
    typeCombo_->addItem(QStringLiteral("Inspection"),
                        static_cast<int>(FacilityStation::Type::Inspection));
    typeCombo_->addItem(QStringLiteral("Charging Dock"),
                        static_cast<int>(FacilityStation::Type::ChargingDock));
    typeCombo_->addItem(QStringLiteral("Loading Zone"),
                        static_cast<int>(FacilityStation::Type::LoadingZone));
    form->addRow(QStringLiteral("Type:"), typeCombo_);

    // Position X
    posXSpin_ = new QDoubleSpinBox(this);
    posXSpin_->setRange(-1000.0, 1000.0);
    posXSpin_->setDecimals(2);
    posXSpin_->setSuffix(QStringLiteral(" m"));
    form->addRow(QStringLiteral("Position X:"), posXSpin_);

    // Position Y
    posYSpin_ = new QDoubleSpinBox(this);
    posYSpin_->setRange(-1000.0, 1000.0);
    posYSpin_->setDecimals(2);
    posYSpin_->setSuffix(QStringLiteral(" m"));
    form->addRow(QStringLiteral("Position Y:"), posYSpin_);

    // Radius
    radiusSpin_ = new QDoubleSpinBox(this);
    radiusSpin_->setRange(0.1, 10.0);
    radiusSpin_->setDecimals(2);
    radiusSpin_->setValue(0.5);
    radiusSpin_->setSuffix(QStringLiteral(" m"));
    form->addRow(QStringLiteral("Radius:"), radiusSpin_);

    // Linked Machine Session
    linkedSessionCombo_ = new QComboBox(this);
    linkedSessionCombo_->addItem(QStringLiteral("(None)"), QString());
    linkedSessionCombo_->setEnabled(false);
    form->addRow(QStringLiteral("Linked Machine:"), linkedSessionCombo_);

    mainLayout->addLayout(form);

    // Buttons
    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // Enable/disable linked session combo based on type
    connect(typeCombo_, &QComboBox::currentIndexChanged, this,
            [this](int /*index*/) {
                auto type = static_cast<FacilityStation::Type>(
                    typeCombo_->currentData().toInt());
                linkedSessionCombo_->setEnabled(
                    type == FacilityStation::Type::Machine);
            });
}

// ===========================================================================
// Station accessors
// ===========================================================================

void FacilityStationDialog::setStation(const FacilityStation &station)
{
    stationId_ = station.id;
    nameEdit_->setText(station.name);

    int typeIdx = typeCombo_->findData(static_cast<int>(station.type));
    if (typeIdx >= 0)
        typeCombo_->setCurrentIndex(typeIdx);

    posXSpin_->setValue(station.position.x());
    posYSpin_->setValue(station.position.y());
    radiusSpin_->setValue(station.radius);

    // Select linked session
    if (!station.linkedSessionId.isEmpty()) {
        int idx = linkedSessionCombo_->findData(station.linkedSessionId);
        if (idx >= 0)
            linkedSessionCombo_->setCurrentIndex(idx);
    } else {
        linkedSessionCombo_->setCurrentIndex(0);
    }
}

FacilityStation FacilityStationDialog::station() const
{
    FacilityStation s;
    s.id = stationId_;
    s.name = nameEdit_->text();
    s.type = static_cast<FacilityStation::Type>(
        typeCombo_->currentData().toInt());
    s.position = QPointF(posXSpin_->value(), posYSpin_->value());
    s.radius = radiusSpin_->value();

    if (s.type == FacilityStation::Type::Machine)
        s.linkedSessionId = linkedSessionCombo_->currentData().toString();
    else
        s.linkedSessionId.clear();

    return s;
}

// ===========================================================================
// Available sessions
// ===========================================================================

void FacilityStationDialog::setAvailableSessions(
    const QVector<QPair<QString, QString>> &idLabelPairs)
{
    linkedSessionCombo_->clear();
    linkedSessionCombo_->addItem(QStringLiteral("(None)"), QString());
    for (const auto &pair : idLabelPairs)
        linkedSessionCombo_->addItem(pair.second, pair.first);
}

} // namespace laserapp
