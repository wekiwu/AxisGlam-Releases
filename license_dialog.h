// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>

class QLineEdit;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;

/**
 * @brief Dialog for license activation and management
 */
class LicenseDialog : public QDialog {
    Q_OBJECT

public:
    explicit LicenseDialog(QWidget* parent = nullptr);

    enum class Mode {
        Activation,
        Status,
        Expired
    };

    void setMode(Mode mode);

private slots:
    void onActivateClicked();
    void onDeactivateClicked();
    void onBuyLicenseClicked();
    void onStartTrialClicked();
    void onActivationComplete(bool success, const QString& message);
    void onActivationTimeout();
    void onDeactivationComplete(bool success, const QString& message);

private:
    void setupUi();
    void updateStatusDisplay();
    QString formatLicenseType(int type) const;
    QString formatStatus(int status) const;
    void closeEvent(QCloseEvent *event) override;

    bool isActivating_ = false;
    QTimer* activationTimeoutTimer_ = nullptr;
    QStackedWidget* stackedWidget_ = nullptr;

    // Activation page widgets
    QLineEdit* licenseKeyEdit_ = nullptr;
    QLineEdit* emailEdit_ = nullptr;
    QPushButton* activateButton_ = nullptr;
    QPushButton* buyButton_ = nullptr;
    QPushButton* trialButton_ = nullptr;
    QLabel* activationStatusLabel_ = nullptr;

    // Status page widgets
    QLabel* licenseTypeLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* emailLabel_ = nullptr;
    QLabel* expirationLabel_ = nullptr;
    QLabel* devicesLabel_ = nullptr;
    QPushButton* deactivateButton_ = nullptr;
};
