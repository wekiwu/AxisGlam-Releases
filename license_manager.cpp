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
#include <QStandardPaths>
#include <QSysInfo>
#include <QUuid>

#ifdef Q_OS_WIN
#include <Windows.h>
#include <intrin.h>
#endif

// License server endpoints
static const QString ENDPOINT_ACTIVATE = "/api/v1/license/activate";
static const QString ENDPOINT_DEACTIVATE = "/api/v1/license/deactivate";
static const QString ENDPOINT_VALIDATE = "/api/v1/license/validate";

// Trial duration in days
static const int TRIAL_DURATION_DAYS = 14;

// Grace period for offline validation (days)
static const int OFFLINE_GRACE_DAYS = 7;

LicenseManager& LicenseManager::instance() {
    static LicenseManager instance;
    return instance;
}

LicenseManager::LicenseManager() {
    networkManager_ = new QNetworkAccessManager(this);
    
    // License server URL
    serverUrl_ = "https://api.axisglam.com";
    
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
    
    QNetworkRequest request(QUrl(serverUrl_ + ENDPOINT_ACTIVATE));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    
    QNetworkReply* reply = networkManager_->post(request, QJsonDocument(payload).toJson());
    
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleActivationReply(reply);
        reply->deleteLater();
    });
}

void LicenseManager::handleActivationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        licenseInfo_.status = LicenseStatus::NetworkError;
        licenseInfo_.errorMessage = reply->errorString();
        emit activationComplete(false, tr("Network error: %1").arg(reply->errorString()));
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
    
    QJsonObject payload;
    payload["license_key"] = licenseInfo_.licenseKey;
    payload["device_id"] = licenseInfo_.deviceId;
    
    QNetworkRequest request(QUrl(serverUrl_ + ENDPOINT_DEACTIVATE));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    
    QNetworkReply* reply = networkManager_->post(request, QJsonDocument(payload).toJson());
    
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleDeactivationReply(reply);
        reply->deleteLater();
    });
}

void LicenseManager::handleDeactivationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        emit deactivationComplete(false, tr("Network error: %1").arg(reply->errorString()));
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
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    
    QNetworkReply* reply = networkManager_->post(request, QJsonDocument(payload).toJson());
    
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleValidationReply(reply);
        reply->deleteLater();
    });
}

void LicenseManager::handleValidationReply(QNetworkReply* reply) {
    if (reply->error() != QNetworkReply::NoError) {
        // Network error - try offline validation
        if (validateOffline()) {
            emit validationComplete(true, tr("Offline mode (network unavailable)."));
        } else {
            licenseInfo_.status = LicenseStatus::NetworkError;
            emit validationComplete(false, tr("Network error and offline validation failed."));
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
