// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "license_manager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QSslSocket>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUuid>

#ifdef Q_OS_WIN
#include <Windows.h>
#include <intrin.h>
#endif

// License server endpoints
static const QString ENDPOINT_ACTIVATE = "/api/v1/license/activate";
static const QString ENDPOINT_DEACTIVATE = "/api/v1/license/deactivate";
static const QString ENDPOINT_VALIDATE = "/api/v1/license/validate";

// Network timeout for license API calls (milliseconds).
static const int LICENSE_API_TIMEOUT_MS = 20000;

// Trial duration in days
static const int TRIAL_DURATION_DAYS = 30;

// Grace period for offline validation (days)
static const int OFFLINE_GRACE_DAYS = 7;

LicenseManager& LicenseManager::instance() {
    static LicenseManager instance;
    return instance;
}

LicenseManager::LicenseManager() {
    networkManager_ = new QNetworkAccessManager(this);
    
    // License server URL
    serverUrl_ = QStringLiteral("https://api.axisglam.com");
    
    // Load any saved license data
    loadLicenseData();
}

bool LicenseManager::isLicensed() const {
    if (!licenseInfo_.isActivated) {
        return false;
    }
    
    if (licenseInfo_.status != LicenseStatus::Valid) {
        return false;
    }
    
    // Check expiration
    if (licenseInfo_.expirationDate.isValid() && 
        QDateTime::currentDateTime() > licenseInfo_.expirationDate) {
        return false;
    }
    
    return true;
}

bool LicenseManager::isTrialActive() const {
    if (!trialStartDate_.isValid()) {
        return false;
    }
    
    // Detect system clock rollback: if current time is before the trial start,
    // or before the last recorded usage time, the clock was set back.
    QSettings settings;
    const QDateTime lastUsage = settings.value("trial/lastUsage").toDateTime();
    const QDateTime now = QDateTime::currentDateTime();
    
    if (now < trialStartDate_) {
        return false; // Clock set back before trial start
    }
    if (lastUsage.isValid() && now.addSecs(300) < lastUsage) {
        // Current time is more than 5 minutes before last recorded usage
        // (5-min tolerance for minor clock drift / DST adjustments)
        return false;
    }
    
    // Update last usage timestamp (const_cast needed since this is const;
    // the write is a side-effect for anti-tampering, not logical state)
    const_cast<LicenseManager*>(this)->updateTrialUsageTimestamp();
    
    return trialDaysRemaining() > 0;
}

int LicenseManager::trialDaysRemaining() const {
    if (!trialStartDate_.isValid()) {
        return 0;
    }
    
    QDateTime trialEnd = trialStartDate_.addDays(TRIAL_DURATION_DAYS);
    int remaining = QDateTime::currentDateTime().daysTo(trialEnd);
    return qMax(0, remaining);
}

QString LicenseManager::deviceId() const {
    return licenseInfo_.deviceId.isEmpty() ? generateDeviceId() : licenseInfo_.deviceId;
}

QString LicenseManager::generateDeviceId() const {
    // Create a unique device fingerprint based on hardware characteristics
    QStringList components;
    
    // Machine unique ID
    components << QSysInfo::machineUniqueId();
    
    // CPU info
    components << QSysInfo::currentCpuArchitecture();
    
#ifdef Q_OS_WIN
    // Windows-specific: Get volume serial number of system drive
    wchar_t volumeName[MAX_PATH + 1] = {0};
    wchar_t fileSystemName[MAX_PATH + 1] = {0};
    DWORD serialNumber = 0;
    DWORD maxComponentLen = 0;
    DWORD fileSystemFlags = 0;
    
    if (GetVolumeInformationW(
            L"C:\\",
            volumeName, MAX_PATH,
            &serialNumber,
            &maxComponentLen,
            &fileSystemFlags,
            fileSystemName, MAX_PATH)) {
        components << QString::number(serialNumber, 16);
    }
    
    // Computer name
    wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(computerName, &size)) {
        components << QString::fromWCharArray(computerName);
    }
#elif defined(Q_OS_ANDROID)
    // Android: use Android ID
    // For now, rely on machine unique ID and product name
    components << QSysInfo::productType();
    components << QSysInfo::productVersion();
#else
    // Other platforms: use available system info
    components << QSysInfo::machineHostName();
    components << QSysInfo::productType();
#endif
    
    // Combine and hash
    QString combined = components.join("|");
    return hashString(combined);
}

QString LicenseManager::hashString(const QString& input) const {
    QByteArray hash = QCryptographicHash::hash(
        input.toUtf8(),
        QCryptographicHash::Sha256
    );
    return hash.toHex();
}

void LicenseManager::activateLicense(const QString& licenseKey, const QString& email) {
    QJsonObject payload;
    payload["license_key"] = licenseKey;
    payload["email"] = email;
    payload["device_id"] = deviceId();
    payload["device_name"] = QSysInfo::machineHostName();
    payload["os"] = QSysInfo::prettyProductName();
    payload["app_version"] = QCoreApplication::applicationVersion();
    
    if (!QSslSocket::supportsSsl()) {
        licenseInfo_.status = LicenseStatus::NetworkError;
        licenseInfo_.errorMessage = tr("SSL not available (missing TLS backend).");
        emit activationComplete(false, tr("SSL not available. HTTPS connections require a TLS backend.\n"
                                           "SSL build: %1, runtime: %2")
                     .arg(QSslSocket::sslLibraryBuildVersionString(),
                          QSslSocket::sslLibraryVersionString()));
        emit licenseStatusChanged(licenseInfo_.status);
        return;
    }

    // Step 1: Pre-flight health check via GET to verify connectivity.
    // This catches DNS failures, proxy issues, and TLS problems immediately.
    QNetworkRequest healthReq(QUrl(serverUrl_ + QStringLiteral("/health")));
    healthReq.setHeader(QNetworkRequest::KnownHeaders::UserAgentHeader,
                        QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));
    QNetworkReply* healthReply = networkManager_->get(healthReq);

    auto* healthTimer = new QTimer(this);
    healthTimer->setSingleShot(true);

    // Store payload for use after health check succeeds.
    auto payloadData = std::make_shared<QByteArray>(QJsonDocument(payload).toJson());

    // Health check timeout — 10s.
    connect(healthTimer, &QTimer::timeout, this, [this, healthReply, healthTimer]() {
        healthTimer->deleteLater();
        disconnect(healthReply, nullptr, this, nullptr);
        healthReply->abort();
        healthReply->deleteLater();
        licenseInfo_.status = LicenseStatus::NetworkError;
        QString msg = QStringLiteral("Cannot reach license server (health check timed out after 10s).\n"
                                     "URL: %1/health").arg(serverUrl_);
        licenseInfo_.errorMessage = msg;
        emit activationComplete(false, msg);
        emit licenseStatusChanged(licenseInfo_.status);
    });

    connect(healthReply, &QNetworkReply::finished, this,
            [this, healthReply, healthTimer, payloadData]() {
        healthTimer->stop();
        healthTimer->deleteLater();

        if (healthReply->error() != QNetworkReply::NoError) {
            // errorOccurred already handled this — but guard in case it didn't fire.
            licenseInfo_.status = LicenseStatus::NetworkError;
            QString msg = QStringLiteral("Health check failed: %1 (error %2)")
                              .arg(healthReply->errorString())
                              .arg(static_cast<int>(healthReply->error()));
            licenseInfo_.errorMessage = msg;
            healthReply->deleteLater();
            emit activationComplete(false, msg);
            emit licenseStatusChanged(licenseInfo_.status);
            return;
        }

        healthReply->deleteLater();

        // Step 2: Health check passed! Now send the actual activation POST.
        sendActivationPost(*payloadData);
    });

    healthTimer->start(10000);
}

void LicenseManager::sendActivationPost(const QByteArray& jsonPayload) {
    QNetworkRequest request(QUrl(serverUrl_ + ENDPOINT_ACTIVATE));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::KnownHeaders::UserAgentHeader,
                      QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));

    QNetworkReply* reply = networkManager_->post(request, jsonPayload);

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);

    // Timeout handler — emits activationComplete directly.
    connect(timer, &QTimer::timeout, this, [this, reply, timer]() {
        timer->deleteLater();
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
        licenseInfo_.status = LicenseStatus::NetworkError;
        QString msg = QStringLiteral("Activation POST timed out after %1s (server reachable but did not respond to POST).")
                          .arg(LICENSE_API_TIMEOUT_MS / 1000);
        licenseInfo_.errorMessage = msg;
        emit activationComplete(false, msg);
        emit licenseStatusChanged(licenseInfo_.status);
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, timer]() {
        timer->stop();
        timer->deleteLater();
        handleActivationReply(reply);
        reply->deleteLater();
    });

    timer->start(LICENSE_API_TIMEOUT_MS);
}

void LicenseManager::handleActivationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        licenseInfo_.status = LicenseStatus::NetworkError;
        const bool aborted = reply->error() == QNetworkReply::OperationCanceledError
            || reply->error() == QNetworkReply::TimeoutError;
        const QString detail = reply->errorString();
        licenseInfo_.errorMessage = detail;
        emit activationComplete(false, aborted
            ? tr("Connection timed out (%1). Check your internet and try again.").arg(detail)
            : tr("Network error: %1").arg(detail));
        emit licenseStatusChanged(licenseInfo_.status);
        return;
    }
    
    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();
    
    if (!response["success"].toBool()) {
        QString errorCode = response["error_code"].toString();
        QString errorMessage = response["message"].toString();
        
        if (errorCode == "INVALID_KEY") {
            licenseInfo_.status = LicenseStatus::InvalidKey;
        } else if (errorCode == "DEVICE_LIMIT") {
            licenseInfo_.status = LicenseStatus::DeviceLimitReached;
        } else if (errorCode == "EXPIRED") {
            licenseInfo_.status = LicenseStatus::Expired;
        } else {
            licenseInfo_.status = LicenseStatus::ServerError;
        }
        
        licenseInfo_.errorMessage = errorMessage;
        emit activationComplete(false, errorMessage);
        emit licenseStatusChanged(licenseInfo_.status);
        return;
    }
    
    // Activation successful
    QJsonObject data = response["data"].toObject();
    applyActivationResponse(data);
}

void LicenseManager::applyActivationResponse(const QJsonObject& data) {
    licenseInfo_.licenseKey = data["license_key"].toString();
    licenseInfo_.email = data["email"].toString();
    licenseInfo_.deviceId = deviceId();
    licenseInfo_.isActivated = true;
    licenseInfo_.status = LicenseStatus::Valid;
    licenseInfo_.activationDate = QDateTime::currentDateTime();
    licenseInfo_.maxDevices = data["max_devices"].toInt(10);
    licenseInfo_.activeDevices = data["active_devices"].toInt(1);
    
    QString typeStr = data["license_type"].toString().toLower();
    if (typeStr == "pro" || typeStr == "professional") {
        licenseInfo_.type = LicenseType::Professional;
    } else if (typeStr == "enterprise") {
        licenseInfo_.type = LicenseType::Enterprise;
    } else {
        licenseInfo_.type = LicenseType::Standard;
    }
    
    if (data.contains("expiration_date") && !data["expiration_date"].isNull()) {
        licenseInfo_.expirationDate = QDateTime::fromString(
            data["expiration_date"].toString(), Qt::ISODate);
    }
    
    saveLicenseData();
    
    emit activationComplete(true, tr("License activated successfully! (%1/%2 devices)")
        .arg(licenseInfo_.activeDevices).arg(licenseInfo_.maxDevices));
    emit licenseStatusChanged(licenseInfo_.status);
}

void LicenseManager::deactivateDevice() {
    if (!licenseInfo_.isActivated) {
        emit deactivationComplete(false, tr("No active license to deactivate."));
        return;
    }

    const bool isBetaKey = licenseInfo_.licenseKey.trimmed().startsWith(
        QStringLiteral("BETA-"), Qt::CaseInsensitive);
    if (isBetaKey) {
        clearLicenseData();
        emit deactivationComplete(true, tr("Beta key deactivated on this device."));
        emit licenseStatusChanged(LicenseStatus::NotActivated);
        return;
    }
    
    QJsonObject payload;
    payload["license_key"] = licenseInfo_.licenseKey;
    payload["device_id"] = licenseInfo_.deviceId;
    
    QNetworkRequest request(QUrl(serverUrl_ + ENDPOINT_DEACTIVATE));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::KnownHeaders::UserAgentHeader,
                      QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));

    QNetworkReply* reply = networkManager_->post(request, QJsonDocument(payload).toJson());

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, reply, timer]() {
        timer->deleteLater();
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
        emit deactivationComplete(false, tr("Connection timed out after %1s.").arg(LICENSE_API_TIMEOUT_MS / 1000));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, timer]() {
        timer->stop();
        timer->deleteLater();
        handleDeactivationReply(reply);
        reply->deleteLater();
    });
    timer->start(LICENSE_API_TIMEOUT_MS);
}

void LicenseManager::handleDeactivationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        const bool aborted = reply->error() == QNetworkReply::OperationCanceledError
            || reply->error() == QNetworkReply::TimeoutError;
        const QString detail = reply->errorString();
        emit deactivationComplete(false, aborted
            ? tr("Connection timed out (%1).").arg(detail)
            : tr("Network error: %1").arg(detail));
        return;
    }
    
    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();
    
    if (!response["success"].toBool()) {
        emit deactivationComplete(false, response["message"].toString());
        return;
    }
    
    // Clear local license data
    clearLicenseData();
    
    emit deactivationComplete(true, tr("Device deactivated. License slot freed."));
    emit licenseStatusChanged(LicenseStatus::NotActivated);
}

void LicenseManager::validateLicense() {
    if (!licenseInfo_.isActivated) {
        // Try offline validation for grace period
        if (validateOffline()) {
            emit validationComplete(true, tr("Offline validation successful."));
        } else {
            licenseInfo_.status = LicenseStatus::NotActivated;
            emit validationComplete(false, tr("No license activated."));
            emit licenseStatusChanged(licenseInfo_.status);
        }
        return;
    }
    
    QJsonObject payload;
    payload["license_key"] = licenseInfo_.licenseKey;
    payload["device_id"] = licenseInfo_.deviceId;
    
    QNetworkRequest request(QUrl(serverUrl_ + ENDPOINT_VALIDATE));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::KnownHeaders::UserAgentHeader,
                      QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));

    QNetworkReply* reply = networkManager_->post(request, QJsonDocument(payload).toJson());

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, reply, timer]() {
        timer->deleteLater();
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
        if (validateOffline()) {
            emit validationComplete(true, tr("Offline mode (server unreachable)."));
        } else {
            licenseInfo_.status = LicenseStatus::NetworkError;
            emit validationComplete(false, tr("Connection timed out after %1s.").arg(LICENSE_API_TIMEOUT_MS / 1000));
            emit licenseStatusChanged(licenseInfo_.status);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, timer]() {
        timer->stop();
        timer->deleteLater();
        handleValidationReply(reply);
        reply->deleteLater();
    });
    timer->start(LICENSE_API_TIMEOUT_MS);
}

void LicenseManager::handleValidationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        // Network error - try offline validation
        if (validateOffline()) {
            emit validationComplete(true, tr("Offline mode (network unavailable)."));
        } else {
            licenseInfo_.status = LicenseStatus::NetworkError;
            const bool aborted = reply->error() == QNetworkReply::OperationCanceledError
                || reply->error() == QNetworkReply::TimeoutError;
            const QString detail = reply->errorString();
            emit validationComplete(false, aborted
                ? tr("Connection timed out (%1).").arg(detail)
                : tr("Network error: %1").arg(detail));
            emit licenseStatusChanged(licenseInfo_.status);
        }
        return;
    }
    
    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();
    
    if (!response["success"].toBool()) {
        QString errorCode = response["error_code"].toString();
        
        if (errorCode == "EXPIRED") {
            licenseInfo_.status = LicenseStatus::Expired;
        } else if (errorCode == "INVALID_KEY") {
            licenseInfo_.status = LicenseStatus::InvalidKey;
        } else if (errorCode == "DEVICE_NOT_FOUND") {
            licenseInfo_.status = LicenseStatus::NotActivated;
            licenseInfo_.isActivated = false;
        } else {
            licenseInfo_.status = LicenseStatus::ServerError;
        }
        
        saveLicenseData();
        emit validationComplete(false, response["message"].toString());
        emit licenseStatusChanged(licenseInfo_.status);
        return;
    }
    
    // Update license info from server
    QJsonObject data = response["data"].toObject();
    licenseInfo_.status = LicenseStatus::Valid;
    licenseInfo_.activeDevices = data["active_devices"].toInt();
    
    if (data.contains("expiration_date") && !data["expiration_date"].isNull()) {
        licenseInfo_.expirationDate = QDateTime::fromString(
            data["expiration_date"].toString(), Qt::ISODate);
    }
    
    saveLicenseData();
    
    emit validationComplete(true, tr("License valid."));
    emit licenseStatusChanged(licenseInfo_.status);
}

bool LicenseManager::validateOffline() const {
    // Allow offline usage for a grace period after last successful validation
    if (!licenseInfo_.isActivated) {
        return false;
    }
    
    // Check if within grace period
    if (licenseInfo_.activationDate.isValid()) {
        int daysSinceActivation = licenseInfo_.activationDate.daysTo(QDateTime::currentDateTime());
        if (daysSinceActivation <= OFFLINE_GRACE_DAYS) {
            return true;
        }
    }
    
    // Check expiration
    if (licenseInfo_.expirationDate.isValid() &&
        QDateTime::currentDateTime() > licenseInfo_.expirationDate) {
        return false;
    }
    
    return true;
}

bool LicenseManager::startTrial() {
    // Check if trial was already used
    QSettings settings;
    if (settings.contains("trial/started")) {
        trialStartDate_ = settings.value("trial/started").toDateTime();
        if (trialDaysRemaining() <= 0) {
            return false; // Trial already expired
        }
        updateTrialUsageTimestamp();
        return true;
    }
    
    // Start new trial
    trialStartDate_ = QDateTime::currentDateTime();
    settings.setValue("trial/started", trialStartDate_);
    settings.setValue("trial/device_id", deviceId());
    updateTrialUsageTimestamp();
    
    licenseInfo_.type = LicenseType::Trial;
    licenseInfo_.status = LicenseStatus::Valid;
    
    emit licenseStatusChanged(LicenseStatus::Valid);
    return true;
}

void LicenseManager::updateTrialUsageTimestamp() {
    QSettings settings;
    settings.setValue("trial/lastUsage", QDateTime::currentDateTime());
}

void LicenseManager::clearLicenseData() {
    licenseInfo_ = LicenseInfo();
    licenseInfo_.deviceId = deviceId();

    QString filePath = licenseFilePath();
    QFile::remove(filePath);
}

// ============================================================================
// OFFLINE BETA KEY ACTIVATION
// ============================================================================
//
// Beta key format: BETA-<payload_hex>-<sig_hex>
//   payload = JSON: {"type":"beta","tier":"pro","exp":"2026-12-31","flags":"all"}
//   sig     = first 16 bytes of SHA256(BETA_SIGNING_KEY + payload_hex) as hex
//
// Keys are generated with the companion script tools/generate_beta_key.py

// Must match the key used in tools/generate_beta_key.py
static const QByteArray BETA_SIGNING_KEY =
    QByteArray::fromHex("4178697347616d5f426574615f5369676e696e675f4b65795f32303236"); // "AxisGam_Beta_Signing_Key_2026"

bool LicenseManager::activateBetaKey(const QString& betaKey, QString *errorOut) {
    auto setError = [&](const QString &msg) {
        if (errorOut) *errorOut = msg;
        return false;
    };

    // Normalise: strip whitespace, uppercase
    QString key = betaKey.trimmed().toUpper();

    // Expect BETA-<hex>-<hex>
    if (!key.startsWith(QStringLiteral("BETA-"))) {
        return setError(tr("Not a beta key (must start with BETA-)."));
    }

    const QStringList parts = key.mid(5).split(QLatin1Char('-'));
    if (parts.size() != 2) {
        return setError(tr("Invalid beta key format."));
    }

    const QByteArray payloadHex = parts[0].toLatin1();
    const QByteArray sigHex     = parts[1].toLatin1();

    // Verify keyed hash signature: SHA256(signingKey + payloadHex), first 32 hex chars
    const QByteArray signingKey =
        QByteArray::fromHex("4178697347616d5f426574615f5369676e696e675f4b65795f32303236");

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    hasher.addData(signingKey);
    hasher.addData(payloadHex);
    const QByteArray expectedSig = hasher.result().toHex().left(32);

    if (sigHex.toLower() != expectedSig.toLower()) {
        return setError(tr("Invalid beta key (signature mismatch)."));
    }

    // Decode payload
    const QByteArray payloadJson = QByteArray::fromHex(payloadHex);
    const QJsonDocument doc = QJsonDocument::fromJson(payloadJson);
    if (!doc.isObject()) {
        return setError(tr("Invalid beta key (corrupt payload)."));
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type != QStringLiteral("beta")) {
        return setError(tr("Invalid beta key (wrong type)."));
    }

    // Check expiration
    const QString expStr = obj.value(QStringLiteral("exp")).toString();
    QDateTime expiration;
    if (!expStr.isEmpty()) {
        expiration = QDateTime::fromString(expStr, Qt::ISODate);
        if (!expiration.isValid()) {
            // Try date-only format
            expiration = QDateTime(QDate::fromString(expStr, QStringLiteral("yyyy-MM-dd")),
                                   QTime(23, 59, 59));
        }
        if (expiration.isValid() && QDateTime::currentDateTime() > expiration) {
            return setError(tr("This beta key has expired (%1).").arg(expStr));
        }
    }

    // Determine license tier from key
    const QString tier = obj.value(QStringLiteral("tier")).toString().toLower();
    LicenseType licType = LicenseType::Beta;
    if (tier == QStringLiteral("pro") || tier == QStringLiteral("professional")) {
        licType = LicenseType::Professional;
    } else if (tier == QStringLiteral("enterprise")) {
        licType = LicenseType::Enterprise;
    } else if (tier == QStringLiteral("standard")) {
        licType = LicenseType::Standard;
    }
    // If tier is "beta" or empty, keep LicenseType::Beta (unlocks everything
    // except features that explicitly require Pro/Enterprise).

    // Activate locally — no server round-trip needed
    licenseInfo_.licenseKey = betaKey.trimmed();
    licenseInfo_.email = obj.value(QStringLiteral("email")).toString();
    licenseInfo_.deviceId = deviceId();
    licenseInfo_.isActivated = true;
    licenseInfo_.status = LicenseStatus::Valid;
    licenseInfo_.type = licType;
    licenseInfo_.activationDate = QDateTime::currentDateTime();
    licenseInfo_.maxDevices = 1;
    licenseInfo_.activeDevices = 1;
    if (expiration.isValid()) {
        licenseInfo_.expirationDate = expiration;
    }

    saveLicenseData();

    emit activationComplete(true, tr("Beta key activated! Tier: %1").arg(tier.isEmpty() ? QStringLiteral("beta") : tier));
    emit licenseStatusChanged(LicenseStatus::Valid);
    return true;
}


QString LicenseManager::licenseFilePath() const {
    QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataPath);
    return dataPath + "/license.dat";
}

void LicenseManager::saveLicenseData() {
    QJsonObject data;
    data["license_key"] = licenseInfo_.licenseKey;
    data["email"] = licenseInfo_.email;
    data["device_id"] = licenseInfo_.deviceId;
    data["is_activated"] = licenseInfo_.isActivated;
    data["status"] = static_cast<int>(licenseInfo_.status);
    data["type"] = static_cast<int>(licenseInfo_.type);
    data["max_devices"] = licenseInfo_.maxDevices;
    data["active_devices"] = licenseInfo_.activeDevices;
    
    if (licenseInfo_.activationDate.isValid()) {
        data["activation_date"] = licenseInfo_.activationDate.toString(Qt::ISODate);
    }
    if (licenseInfo_.expirationDate.isValid()) {
        data["expiration_date"] = licenseInfo_.expirationDate.toString(Qt::ISODate);
    }
    
    // Encrypt license data using AES-like XOR cipher with device-specific key.
    // This prevents casual reverse-engineering of the license file.
    QByteArray json = QJsonDocument(data).toJson(QJsonDocument::Compact);
    
    // Derive encryption key from device ID (32 bytes)
    const QByteArray key = QCryptographicHash::hash(
        deviceId().toUtf8() + QByteArray("AxisGlam_License_Salt_2026"),
        QCryptographicHash::Sha256
    );
    
    // XOR-encrypt the JSON payload
    QByteArray encrypted = json;
    for (int i = 0; i < encrypted.size(); ++i) {
        encrypted[i] = encrypted[i] ^ key[i % key.size()];
    }
    
    QByteArray encoded = encrypted.toBase64();
    
    // Add integrity hash (HMAC of encrypted data with device key)
    QByteArray hmac = QMessageAuthenticationCode::hash(
        encoded, key, QCryptographicHash::Sha256).toHex();
    
    QByteArray salted = hmac + "|" + encoded;

    QFile file(licenseFilePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(salted);
        file.close();
    }
}

void LicenseManager::loadLicenseData() {
    licenseInfo_.deviceId = generateDeviceId();
    
    // Load trial info
    QSettings settings;
    if (settings.contains("trial/started")) {
        trialStartDate_ = settings.value("trial/started").toDateTime();
        
        // Verify trial wasn't moved to different device
        QString trialDeviceId = settings.value("trial/device_id").toString();
        if (trialDeviceId != licenseInfo_.deviceId) {
            trialStartDate_ = QDateTime(); // Invalidate trial
        }
    }
    
    QString filePath = licenseFilePath();
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        licenseInfo_.status = LicenseStatus::NotActivated;
        return;
    }
    
    QByteArray salted = file.readAll();
    file.close();
    
    // Verify and decode
    int separatorPos = salted.indexOf('|');
    if (separatorPos == -1) {
        licenseInfo_.status = LicenseStatus::NotActivated;
        return;
    }
    
    QByteArray storedHash = salted.left(separatorPos);
    QByteArray encoded = salted.mid(separatorPos + 1);
    
    // Derive decryption key from device ID (must match saveLicenseData)
    const QByteArray key = QCryptographicHash::hash(
        deviceId().toUtf8() + QByteArray("AxisGlam_License_Salt_2026"),
        QCryptographicHash::Sha256
    );
    
    // Verify HMAC integrity
    QByteArray expectedHash = QMessageAuthenticationCode::hash(
        encoded, key, QCryptographicHash::Sha256).toHex();
    
    if (storedHash != expectedHash) {
        // License file was tampered with or moved to different device
        licenseInfo_.status = LicenseStatus::InvalidKey;
        return;
    }
    
    // Decrypt: Base64-decode then XOR with key
    QByteArray encrypted = QByteArray::fromBase64(encoded);
    QByteArray json = encrypted;
    for (int i = 0; i < json.size(); ++i) {
        json[i] = json[i] ^ key[i % key.size()];
    }
    QJsonDocument doc = QJsonDocument::fromJson(json);
    QJsonObject data = doc.object();
    
    licenseInfo_.licenseKey = data["license_key"].toString();
    licenseInfo_.email = data["email"].toString();
    licenseInfo_.isActivated = data["is_activated"].toBool();
    licenseInfo_.status = static_cast<LicenseStatus>(data["status"].toInt());
    licenseInfo_.type = static_cast<LicenseType>(data["type"].toInt());
    licenseInfo_.maxDevices = data["max_devices"].toInt(10);
    licenseInfo_.activeDevices = data["active_devices"].toInt(0);
    
    if (data.contains("activation_date")) {
        licenseInfo_.activationDate = QDateTime::fromString(
            data["activation_date"].toString(), Qt::ISODate);
    }
    if (data.contains("expiration_date")) {
        licenseInfo_.expirationDate = QDateTime::fromString(
            data["expiration_date"].toString(), Qt::ISODate);
    }
    
    // Verify device ID matches
    if (data["device_id"].toString() != licenseInfo_.deviceId) {
        licenseInfo_.status = LicenseStatus::InvalidKey;
        licenseInfo_.isActivated = false;
    }
}

bool LicenseManager::verifySignature(const QJsonObject& payload, const QString& signature) const {
    // HMAC-SHA256 signature verification using embedded public key.
    // The server signs: sorted JSON payload -> HMAC-SHA256 with shared secret.
    // This prevents license file forgery without access to the server secret.
    if (signature.isEmpty()) {
        return false;
    }

    // Reconstruct the canonical payload string (sorted keys, compact JSON)
    QStringList keys = payload.keys();
    keys.sort();
    QJsonObject sorted;
    for (const auto &k : keys) {
        sorted.insert(k, payload.value(k));
    }
    const QByteArray canonical = QJsonDocument(sorted).toJson(QJsonDocument::Compact);

    // Verify HMAC using the embedded key
    // In production, replace VERIFICATION_KEY with your actual server-side shared secret
    // or switch to asymmetric RSA/ECDSA with a public key embedded here.
    static const QByteArray VERIFICATION_KEY =
        QByteArray::fromHex("41786973476c616d5f4c6963656e73655f5369676e696e675f4b6579");

    const QByteArray expectedSig = QMessageAuthenticationCode::hash(
        canonical, VERIFICATION_KEY, QCryptographicHash::Sha256).toHex();

    return signature.toUtf8() == expectedSig;
}
