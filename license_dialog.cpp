// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "license_dialog.h"
#include "license_manager.h"

#include <QDesktopServices>
#include <QEventLoop>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSslSocket>
#include <QTimer>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QSettings>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QScreen>

// Purchase URL — configurable via QSettings "License/purchaseUrl"
static QString purchaseUrl() {
    QSettings s;
    return s.value(QStringLiteral("License/purchaseUrl"),
                   QStringLiteral("https://axisglam.com/buy")).toString();
}

LicenseDialog::LicenseDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("License Activation"));
#ifdef Q_OS_ANDROID
    const QRect screen = QGuiApplication::primaryScreen()
        ? QGuiApplication::primaryScreen()->availableGeometry()
        : QRect(0, 0, 412, 800);
    const int dialogW = qMax(320, int(screen.width() * 0.94));
    const int dialogH = qMax(520, int(screen.height() * 0.88));
    setMinimumWidth(320);
    resize(dialogW, dialogH);
#else
    setMinimumWidth(450);
#endif
    setupUi();

    // Connect to license manager signals
    auto& lm = LicenseManager::instance();
    connect(&lm, &LicenseManager::activationComplete,
            this, &LicenseDialog::onActivationComplete);
    connect(&lm, &LicenseManager::deactivationComplete,
            this, &LicenseDialog::onDeactivationComplete);

        activationTimeoutTimer_ = new QTimer(this);
        activationTimeoutTimer_->setSingleShot(true);
        connect(activationTimeoutTimer_, &QTimer::timeout,
            this, &LicenseDialog::onActivationTimeout);

    // Set initial mode based on license status
    if (lm.isLicensed()) {
        setMode(Mode::Status);
    } else {
        setMode(Mode::Activation);
    }
}

void LicenseDialog::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);

    stackedWidget_ = new QStackedWidget;
    mainLayout->addWidget(stackedWidget_);

    // ========== Activation Page ==========
    auto* activationPage = new QWidget;
    auto* activationLayout = new QVBoxLayout(activationPage);

    // Header
    auto* headerLabel = new QLabel(tr(
        "<h2>Activate AxisGlam</h2>"
        "<p>Enter your license key to unlock all features.</p>"
    ));
    headerLabel->setWordWrap(true);
    activationLayout->addWidget(headerLabel);

    // License key input
    auto* formGroup = new QGroupBox(tr("License Information"));
    auto* formLayout = new QFormLayout(formGroup);

    licenseKeyEdit_ = new QLineEdit;
    licenseKeyEdit_->setPlaceholderText(tr("XXXX-XXXX-XXXX-XXXX"));
    licenseKeyEdit_->setMaxLength(500);
    formLayout->addRow(tr("License Key:"), licenseKeyEdit_);

    emailEdit_ = new QLineEdit;
    emailEdit_->setPlaceholderText(tr("your@email.com"));
    formLayout->addRow(tr("Email:"), emailEdit_);

    activationLayout->addWidget(formGroup);

    // Status label
    activationStatusLabel_ = new QLabel;
    activationStatusLabel_->setWordWrap(true);
    activationStatusLabel_->setStyleSheet("QLabel { color: #666; }");
    activationLayout->addWidget(activationStatusLabel_);

    // Buttons
#ifdef Q_OS_ANDROID
    auto* primaryRow = new QHBoxLayout;
    trialButton_ = new QPushButton(tr("Start 30-Day Trial"));
    trialButton_->setStyleSheet("QPushButton { color: #0066cc; }");
    connect(trialButton_, &QPushButton::clicked, this, &LicenseDialog::onStartTrialClicked);
    primaryRow->addWidget(trialButton_);

    buyButton_ = new QPushButton(tr("Buy License"));
    connect(buyButton_, &QPushButton::clicked, this, &LicenseDialog::onBuyLicenseClicked);
    primaryRow->addWidget(buyButton_);
    activationLayout->addLayout(primaryRow);

    activateButton_ = new QPushButton(tr("Activate"));
    activateButton_->setDefault(true);
    connect(activateButton_, &QPushButton::clicked, this, &LicenseDialog::onActivateClicked);
    activateButton_->setMinimumHeight(38);
    activationLayout->addWidget(activateButton_);
#else
    auto* buttonLayout = new QHBoxLayout;

    trialButton_ = new QPushButton(tr("Start 30-Day Trial"));
    trialButton_->setStyleSheet("QPushButton { color: #0066cc; }");
    connect(trialButton_, &QPushButton::clicked, this, &LicenseDialog::onStartTrialClicked);
    buttonLayout->addWidget(trialButton_);

    buttonLayout->addStretch();

    buyButton_ = new QPushButton(tr("Buy License"));
    connect(buyButton_, &QPushButton::clicked, this, &LicenseDialog::onBuyLicenseClicked);
    buttonLayout->addWidget(buyButton_);

    activateButton_ = new QPushButton(tr("Activate"));
    activateButton_->setDefault(true);
    connect(activateButton_, &QPushButton::clicked, this, &LicenseDialog::onActivateClicked);
    buttonLayout->addWidget(activateButton_);

    activationLayout->addLayout(buttonLayout);
#endif

    // Check trial status
    auto& lm = LicenseManager::instance();
    QSettings trialSettings;
    const bool trialWasStarted = trialSettings.contains(QStringLiteral("trial/started"));
    if (lm.isTrialActive()) {
        int days = lm.trialDaysRemaining();
        activationStatusLabel_->setText(tr("Trial active: %1 days remaining").arg(days));
        trialButton_->setEnabled(false);
        trialButton_->setText(tr("Trial Active (%1 days)").arg(days));
    } else if (trialWasStarted && lm.trialDaysRemaining() == 0) {
        // Trial expired
        trialButton_->setEnabled(false);
        trialButton_->setText(tr("Trial Expired"));
        activationStatusLabel_->setText(tr(
            "<span style='color: #cc0000;'>Your trial has expired. "
            "Please purchase a license to continue using AxisGlam.</span>"
        ));
    }

    stackedWidget_->addWidget(activationPage);

    // ========== Status Page ==========
    auto* statusPage = new QWidget;
    auto* statusLayout = new QVBoxLayout(statusPage);

    auto* statusHeader = new QLabel(tr("<h2>License Status</h2>"));
    statusLayout->addWidget(statusHeader);

    auto* infoGroup = new QGroupBox(tr("License Details"));
    auto* infoLayout = new QFormLayout(infoGroup);

    licenseTypeLabel_ = new QLabel;
    infoLayout->addRow(tr("License Type:"), licenseTypeLabel_);

    statusLabel_ = new QLabel;
    infoLayout->addRow(tr("Status:"), statusLabel_);

    emailLabel_ = new QLabel;
    infoLayout->addRow(tr("Registered To:"), emailLabel_);

    expirationLabel_ = new QLabel;
    infoLayout->addRow(tr("Expiration:"), expirationLabel_);

    devicesLabel_ = new QLabel;
    infoLayout->addRow(tr("Devices:"), devicesLabel_);

    statusLayout->addWidget(infoGroup);
    statusLayout->addStretch();

    auto* statusButtonLayout = new QHBoxLayout;
    statusButtonLayout->addStretch();

    deactivateButton_ = new QPushButton(tr("Deactivate This Device"));
    deactivateButton_->setStyleSheet("QPushButton { color: #cc0000; }");
    connect(deactivateButton_, &QPushButton::clicked, this, &LicenseDialog::onDeactivateClicked);
    statusButtonLayout->addWidget(deactivateButton_);

    auto* closeButton = new QPushButton(tr("Close"));
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    statusButtonLayout->addWidget(closeButton);

    statusLayout->addLayout(statusButtonLayout);

    stackedWidget_->addWidget(statusPage);
}

void LicenseDialog::setMode(Mode mode) {
    switch (mode) {
        case Mode::Activation:
        case Mode::Expired:
            stackedWidget_->setCurrentIndex(0);
            break;
        case Mode::Status:
            updateStatusDisplay();
            stackedWidget_->setCurrentIndex(1);
            break;
    }
}

void LicenseDialog::updateStatusDisplay() {
    auto& lm = LicenseManager::instance();
    auto info = lm.licenseInfo();

    licenseTypeLabel_->setText(formatLicenseType(static_cast<int>(info.type)));
    statusLabel_->setText(formatStatus(static_cast<int>(info.status)));
    emailLabel_->setText(info.email.isEmpty() ? tr("N/A") : info.email);

    if (info.expirationDate.isValid()) {
        expirationLabel_->setText(info.expirationDate.toString("MMMM d, yyyy"));
    } else {
        expirationLabel_->setText(tr("Never (Lifetime License)"));
    }

    devicesLabel_->setText(tr("%1 of %2 activated")
        .arg(info.activeDevices).arg(info.maxDevices));

    // Color-code status
    if (info.status == LicenseManager::LicenseStatus::Valid) {
        statusLabel_->setStyleSheet("QLabel { color: #00aa00; font-weight: bold; }");
    } else {
        statusLabel_->setStyleSheet("QLabel { color: #cc0000; font-weight: bold; }");
    }
}

QString LicenseDialog::formatLicenseType(int type) const {
    switch (static_cast<LicenseManager::LicenseType>(type)) {
        case LicenseManager::LicenseType::Trial:
            return tr("Trial");
        case LicenseManager::LicenseType::Beta:
            return tr("Beta Tester");
        case LicenseManager::LicenseType::Standard:
            return tr("Standard");
        case LicenseManager::LicenseType::Professional:
            return tr("Professional");
        case LicenseManager::LicenseType::Enterprise:
            return tr("Enterprise");
        default:
            return tr("None");
    }
}

QString LicenseDialog::formatStatus(int status) const {
    switch (static_cast<LicenseManager::LicenseStatus>(status)) {
        case LicenseManager::LicenseStatus::Valid:
            return tr("✓ Valid");
        case LicenseManager::LicenseStatus::Expired:
            return tr("✗ Expired");
        case LicenseManager::LicenseStatus::InvalidKey:
            return tr("✗ Invalid Key");
        case LicenseManager::LicenseStatus::DeviceLimitReached:
            return tr("✗ Device Limit Reached");
        case LicenseManager::LicenseStatus::NetworkError:
            return tr("⚠ Network Error");
        case LicenseManager::LicenseStatus::NotActivated:
            return tr("Not Activated");
        default:
            return tr("Unknown");
    }
}

void LicenseDialog::onActivateClicked() {
    QString key = licenseKeyEdit_->text().trimmed();
    QString email = emailEdit_->text().trimmed();

    if (key.isEmpty()) {
        QMessageBox::warning(this, tr("Missing Information"),
            tr("Please enter your license key."));
        licenseKeyEdit_->setFocus();
        return;
    }

    // Beta keys are validated offline — no email or server needed
    if (key.toUpper().startsWith(QStringLiteral("BETA-"))) {
        activateButton_->setEnabled(false);
        activateButton_->setText(tr("Activating..."));
        QString err;
        bool ok = LicenseManager::instance().activateBetaKey(key, &err);
        activateButton_->setEnabled(true);
        activateButton_->setText(tr("Activate"));
        if (ok) {
            activationStatusLabel_->setText(
                tr("<span style='color: #00aa00;'>Beta key activated!</span>"));
            activationStatusLabel_->setStyleSheet({});
            QMessageBox::information(this, tr("Beta Key Activated"),
                tr("Your beta key has been activated.\nThank you for testing AxisGlam!"));
            accept();
        } else {
            activationStatusLabel_->setText(
                tr("<span style='color: #cc0000;'>%1</span>").arg(err));
            activationStatusLabel_->setStyleSheet({});
        }
        return;
    }

    if (email.isEmpty() || !email.contains('@')) {
        QMessageBox::warning(this, tr("Missing Information"),
            tr("Please enter a valid email address."));
        emailEdit_->setFocus();
        return;
    }

    // --- Synchronous activation using QEventLoop ---
    // This bypasses all async signal chains that were failing.
    activateButton_->setEnabled(false);
    activateButton_->setText(tr("Activating..."));
    activationStatusLabel_->setText(tr("Contacting license server..."));
    activationStatusLabel_->setStyleSheet("QLabel { color: #666; }");

    // Force the UI to repaint so the user sees the "Activating..." state.
    QCoreApplication::processEvents();

    auto& lm = LicenseManager::instance();
    const QString serverUrl = lm.serverUrl();

    // Create a dedicated QNAM for this request to avoid any shared-state issues.
    QNetworkAccessManager nam;

    // Build the JSON payload.
    QJsonObject payload;
    payload[QStringLiteral("license_key")] = key;
    payload[QStringLiteral("email")] = email;
    payload[QStringLiteral("device_id")] = lm.deviceId();
    payload[QStringLiteral("device_name")] = QSysInfo::machineHostName();
    payload[QStringLiteral("os")] = QSysInfo::prettyProductName();
    payload[QStringLiteral("app_version")] = QCoreApplication::applicationVersion();

    QNetworkRequest request(QUrl(serverUrl + QStringLiteral("/api/v1/license/activate")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));

    QNetworkReply* reply = nam.post(request, QJsonDocument(payload).toJson());

    // Wait for the reply using a local event loop + timeout.
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(20000);
    loop.exec();

    // --- Process result ---
    activateButton_->setEnabled(true);
    activateButton_->setText(tr("Activate"));

    if (!reply->isFinished()) {
        // Timeout — reply never completed.
        reply->abort();
        reply->deleteLater();
        activationStatusLabel_->setText(
            tr("<span style='color: #cc0000;'>Connection timed out after 20s. "
               "Please check your internet connection and try again.</span>"));
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        QString errMsg = reply->errorString();
        reply->deleteLater();
        activationStatusLabel_->setText(
            tr("<span style='color: #cc0000;'>%1</span>").arg(errMsg));
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    reply->deleteLater();
    QJsonObject response = doc.object();

    if (!response[QStringLiteral("success")].toBool()) {
        QString errorMessage = response[QStringLiteral("message")].toString();
        if (errorMessage.isEmpty())
            errorMessage = tr("Activation failed (unknown server error).");
        activationStatusLabel_->setText(
            tr("<span style='color: #cc0000;'>%1</span>").arg(errorMessage));
        return;
    }

    // --- Activation successful! Save the data via LicenseManager. ---
    QJsonObject data = response[QStringLiteral("data")].toObject();
    lm.applyActivationResponse(data);

    activationStatusLabel_->setText(
        tr("<span style='color: #00aa00;'>License activated successfully!</span>"));
    QMessageBox::information(this, tr("Activation Successful"),
        tr("Your license has been activated successfully!"));
    accept();
}

void LicenseDialog::onActivationComplete(bool success, const QString& message) {
    if (activationTimeoutTimer_) {
        activationTimeoutTimer_->stop();
    }
    isActivating_ = false;
    activateButton_->setEnabled(true);
    activateButton_->setText(tr("Activate"));

    if (success) {
        activationStatusLabel_->setText(tr("<span style='color: #00aa00;'>%1</span>").arg(message));
        QMessageBox::information(this, tr("Activation Successful"),
            tr("Your license has been activated successfully!\n\n%1").arg(message));
        accept();
    } else {
        QString errorText = message.trimmed().isEmpty()
            ? tr("Activation failed. Please check your internet connection and try again.")
            : message;
        activationStatusLabel_->setText(tr("<span style='color: #cc0000;'>%1</span>").arg(errorText));
    }
}

void LicenseDialog::onActivationTimeout() {
    if (!isActivating_) {
        return;
    }

    isActivating_ = false;
    activateButton_->setEnabled(true);
    activateButton_->setText(tr("Activate"));
    activationStatusLabel_->setText(
        tr("<span style='color: #cc0000;'>Connection timed out while contacting the license server. Please try again.</span>"));
}

void LicenseDialog::onDeactivateClicked() {
    int result = QMessageBox::question(this, tr("Deactivate License"),
        tr("Are you sure you want to deactivate this device?\n\n"
           "This will free up a license slot that can be used on another device."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (result != QMessageBox::Yes) {
        return;
    }

    deactivateButton_->setEnabled(false);
    deactivateButton_->setText(tr("Deactivating..."));

    LicenseManager::instance().deactivateDevice();
}

void LicenseDialog::onDeactivationComplete(bool success, const QString& message) {
    deactivateButton_->setEnabled(true);
    deactivateButton_->setText(tr("Deactivate This Device"));

    if (success) {
        QMessageBox::information(this, tr("Deactivation Complete"), message);
        setMode(Mode::Activation);
    } else {
        QMessageBox::warning(this, tr("Deactivation Failed"), message);
    }
}

void LicenseDialog::onBuyLicenseClicked() {
    QDesktopServices::openUrl(QUrl(purchaseUrl()));
}

void LicenseDialog::onStartTrialClicked() {
    auto& lm = LicenseManager::instance();

    if (lm.startTrial()) {
        int days = lm.trialDaysRemaining();
        trialButton_->setEnabled(false);
        trialButton_->setText(tr("Trial Active (%1 days)").arg(days));
        activationStatusLabel_->setText(
            tr("<span style='color: #00aa00;'>Trial started! You have %1 days to try AxisGlam.</span>")
            .arg(days));

        QMessageBox::information(this, tr("Trial Started"),
            tr("Your 30-day trial has started!\n\n"
               "You have full access to all features during the trial period."));

        accept();
    } else {
        QMessageBox::warning(this, tr("Trial Unavailable"),
            tr("The trial period has already been used on this device.\n\n"
               "Please purchase a license to continue using AxisGlam."));
    }
}

void LicenseDialog::closeEvent(QCloseEvent *event) {
    if (isActivating_) {
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}
