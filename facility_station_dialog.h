// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QPair>
#include <QString>
#include <QVector>

class QComboBox;
class QDoubleSpinBox;
class QLineEdit;

namespace laserapp {

struct FacilityStation;

// ---------------------------------------------------------------------------
// FacilityStationDialog — editor for a single FacilityStation
// ---------------------------------------------------------------------------

class FacilityStationDialog : public QDialog {
    Q_OBJECT
public:
    explicit FacilityStationDialog(QWidget *parent = nullptr);

    void setStation(const FacilityStation &station);
    FacilityStation station() const;

    /// Provide available machine sessions for linking.
    void setAvailableSessions(
        const QVector<QPair<QString, QString>> &idLabelPairs);

private:
    QLineEdit *nameEdit_ = nullptr;
    QComboBox *typeCombo_ = nullptr;
    QDoubleSpinBox *posXSpin_ = nullptr;
    QDoubleSpinBox *posYSpin_ = nullptr;
    QDoubleSpinBox *radiusSpin_ = nullptr;
    QComboBox *linkedSessionCombo_ = nullptr;
    QString stationId_;
};

} // namespace laserapp
