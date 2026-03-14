// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QJsonObject>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * @brief License manager for AxisGlam
 * 
 * Handles license key validation, device activation, and enforcement.
 * Each license supports up to 10 device activations.
 */
class LicenseManager : public QObject {
    Q_OBJECT

public:
    enum class LicenseStatus {
        Unknown,
        Valid,
        Expired,
        InvalidKey,
        DeviceLimitReached,
        NetworkError,
        ServerError,
        NotActivated
    };
    Q_ENUM(LicenseStatus)

    enum class LicenseType {
        None,
        Trial,
        Beta,
        Standard,
        Professional,
        Enterprise
    };
    Q_ENUM(LicenseType)

    struct LicenseInfo {
        QString licenseKey;
        QString email;
        LicenseType type = LicenseType::None;
        LicenseStatus status = LicenseStatus::Unknown;
        QDateTime expirationDate;
        QDateTime activationDate;
        int maxDevices = 10;
        int activeDevices = 0;
        QString deviceId;
        bool isActivated = false;
        QString errorMessage;
    };

    static LicenseManager& instance();

    // Check if the app is properly licensed
    bool isLicensed() const;
    bool isTrialActive() const;
    int trialDaysRemaining() const;

    // Get current license info
    LicenseInfo licenseInfo() const { return licenseInfo_; }
    LicenseStatus status() const { return licenseInfo_.status; }
    LicenseType licenseType() const { return licenseInfo_.type; }

    // Get unique device identifier
    QString deviceId() const;

    // Activate a license key (async - emits activationComplete)
    void activateLicense(const QString& licenseKey, const QString& email);

    // Apply a successful activation response from the server (called by dialog after sync POST).
    void applyActivationResponse(const QJsonObject& responseData);

    // Deactivate current device (async - emits deactivationComplete)
    void deactivateDevice();

    // Validate current license (async - emits validationComplete)
    void validateLicense();

    // Start trial period
    bool startTrial();

    // Activate an offline-signed beta key (no server needed)
    bool activateBetaKey(const QString& betaKey, QString *errorOut = nullptr);

    // License server URL (set before using)
    void setServerUrl(const QString& url) { serverUrl_ = url; }
    QString serverUrl() const { return serverUrl_; }

signals:
    void activationComplete(bool success, const QString& message);
    void deactivationComplete(bool success, const QString& message);
    void validationComplete(bool success, const QString& message);
    void licenseStatusChanged(LicenseStatus status);

private:
    LicenseManager();
    ~LicenseManager() = default;
    LicenseManager(const LicenseManager&) = delete;
    LicenseManager& operator=(const LicenseManager&) = delete;

    // Generate unique device fingerprint
    QString generateDeviceId() const;

    // Cryptographic helpers
    QString hashString(const QString& input) const;
    bool verifySignature(const QJsonObject& payload, const QString& signature) const;
    void updateTrialUsageTimestamp();

    // Clear license data (called after server-confirmed deactivation)
    void clearLicenseData();

    // Local storage
    void saveLicenseData();
    void loadLicenseData();
    QString licenseFilePath() const;

    // Network handlers
    void sendActivationPost(const QByteArray& jsonPayload);
    void handleActivationReply(QNetworkReply* reply);
    void handleDeactivationReply(QNetworkReply* reply);
    void handleValidationReply(QNetworkReply* reply);

    // Offline validation (basic check when network unavailable)
    bool validateOffline() const;

    QNetworkAccessManager* networkManager_ = nullptr;
    LicenseInfo licenseInfo_;
    QString serverUrl_;
    QDateTime trialStartDate_;

    // Public key for signature verification (set by your server)
    static constexpr const char* PUBLIC_KEY_PLACEHOLDER = "YOUR_PUBLIC_KEY_HERE";
};

// Convenience macros for license checks
#define REQUIRE_LICENSE() \
    if (!LicenseManager::instance().isLicensed() && !LicenseManager::instance().isTrialActive()) { \
        QMessageBox::warning(this, "License Required", \
            "This feature requires a valid license. Please activate your license or start a trial."); \
        return; \
    }

#define REQUIRE_PRO_LICENSE() \
    if (LicenseManager::instance().licenseType() != LicenseManager::LicenseType::Professional \
        && LicenseManager::instance().licenseType() != LicenseManager::LicenseType::Enterprise) { \
        QMessageBox::information(this, "Pro License Required", \
            "3D design and manufacturing features require a Pro ($150) or Enterprise ($299) license.\n\n" \
            "Visit https://axisglam.com/buy to upgrade."); \
        return; \
    }

#define REQUIRE_ENTERPRISE_LICENSE() \
    if (LicenseManager::instance().licenseType() != LicenseManager::LicenseType::Enterprise) { \
        QMessageBox::information(this, "Enterprise License Required", \
            "Fleet management and production tracking require an Enterprise ($299) license.\n\n" \
            "Visit https://axisglam.com/buy to upgrade."); \
        return; \
    }
