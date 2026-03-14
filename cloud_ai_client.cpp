// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"

#include "cloud_ai_client.h"
#include "license_manager.h"

#include <QBuffer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <climits>

namespace laserapp::cloud_ai {
namespace {

static constexpr int kNetworkTimeoutMs = 60000;

QString normalizeBaseUrl(const QString &raw) {
    QUrl url(raw.trimmed());
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        return QStringLiteral("https://www.axisglam.com");
    }
    QString out = url.toString(QUrl::RemoveFragment | QUrl::StripTrailingSlash);
    if (out.endsWith('/')) {
        out.chop(1);
    }
    return out;
}

bool runReplyWithTimeout(QNetworkReply *reply, int timeoutMs, QString *errorOut) {
    if (!reply) {
        if (errorOut) {
            *errorOut = QStringLiteral("Network request was not created.");
        }
        return false;
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    QObject::connect(&timer, &QTimer::timeout, &loop, [&]() {
        if (reply->isRunning()) {
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

    timer.start(timeoutMs);
    loop.exec();

    if (timer.isActive()) {
        timer.stop();
    }

    if (reply->error() != QNetworkReply::NoError) {
        if (errorOut) {
            const QByteArray body = reply->readAll();
            if (!body.trimmed().isEmpty()) {
                *errorOut = QStringLiteral("%1 (%2)").arg(reply->errorString(), QString::fromUtf8(body.left(512)));
            } else {
                *errorOut = reply->errorString();
            }
        }
        return false;
    }

    return true;
}

bool postJson(QNetworkAccessManager &manager,
              const QUrl &url,
              const QJsonObject &payload,
              QJsonObject *responseOut,
              QString *errorOut) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");

    QNetworkReply *reply = manager.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);

    if (!runReplyWithTimeout(reply, kNetworkTimeoutMs, errorOut)) {
        return false;
    }

    const QByteArray body = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid JSON response from server.");
        }
        return false;
    }

    if (responseOut) {
        *responseOut = doc.object();
    }
    return true;
}

bool getJson(QNetworkAccessManager &manager,
             const QUrl &url,
             QJsonObject *responseOut,
             QString *errorOut) {
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/json");

    QNetworkReply *reply = manager.get(req);
    QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);

    if (!runReplyWithTimeout(reply, kNetworkTimeoutMs, errorOut)) {
        return false;
    }

    const QByteArray body = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid JSON response from server.");
        }
        return false;
    }

    if (responseOut) {
        *responseOut = doc.object();
    }
    return true;
}

QImage fetchImage(QNetworkAccessManager &manager, const QString &imageUrlOrData, QString *errorOut) {
    const QString source = imageUrlOrData.trimmed();
    if (source.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cloud AI returned an empty image URL.");
        }
        return QImage();
    }

    if (source.startsWith(QStringLiteral("data:image"), Qt::CaseInsensitive)) {
        const int comma = source.indexOf(',');
        if (comma < 0) {
            if (errorOut) {
                *errorOut = QStringLiteral("Invalid image data URL.");
            }
            return QImage();
        }
        const QByteArray bytes = QByteArray::fromBase64(source.mid(comma + 1).toUtf8());
        QImage img;
        if (!img.loadFromData(bytes)) {
            if (errorOut) {
                *errorOut = QStringLiteral("Failed to decode cloud image data.");
            }
            return QImage();
        }
        return img;
    }

    QNetworkRequest req{QUrl(source)};
    req.setRawHeader("Accept", "image/*");
    QNetworkReply *reply = manager.get(req);
    QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);

    if (!runReplyWithTimeout(reply, kNetworkTimeoutMs, errorOut)) {
        return QImage();
    }

    const QByteArray bytes = reply->readAll();
    QImage img;
    if (!img.loadFromData(bytes)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to decode cloud image response.");
        }
        return QImage();
    }
    return img;
}

bool encodeImageToBase64(const QImage &image, QString *encodedOut, QString *errorOut) {
    if (image.isNull()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Source image is empty.");
        }
        return false;
    }

    QByteArray pngBytes;
    QBuffer buffer(&pngBytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to encode source image.");
        }
        return false;
    }

    if (encodedOut) {
        *encodedOut = QString::fromUtf8(pngBytes.toBase64());
    }
    return true;
}

bool loginCreatorSession(QNetworkAccessManager &manager, const QString &baseUrl, QString *errorOut) {
    const auto info = LicenseManager::instance().licenseInfo();
    const QString email = info.email.trimmed();
    const QString licenseKey = info.licenseKey.trimmed();

    if (email.isEmpty() || licenseKey.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cloud AI requires an activated license (email + key).");
        }
        return false;
    }

    QJsonObject loginResponse;
    const bool loginOk = postJson(
        manager,
        QUrl(baseUrl + QStringLiteral("/api/v1/creator/login")),
        QJsonObject{
            {QStringLiteral("email"), email},
            {QStringLiteral("license_key"), licenseKey}
        },
        &loginResponse,
        errorOut);

    if (!loginOk) {
        return false;
    }

    if (!loginResponse.value(QStringLiteral("success")).toBool(false)) {
        if (errorOut) {
            *errorOut = loginResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud AI login failed."));
        }
        return false;
    }

    return true;
}

ImageResult runImageOp(const QImage &sourceImage,
                       const QString &endpointPath,
                       const QString &cloudLabel) {
    ImageResult result;

    QString encoded;
    if (!encodeImageToBase64(sourceImage, &encoded, &result.error)) {
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QNetworkAccessManager manager;
    manager.setCookieJar(new QNetworkCookieJar(&manager));

    if (!loginCreatorSession(manager, baseUrl, &result.error)) {
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            manager,
            QUrl(baseUrl + endpointPath),
            QJsonObject{{QStringLiteral("image"), encoded}},
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(cloudLabel + QStringLiteral(" failed."));
        return result;
    }

    const QString imageUrl = opResponse.value(QStringLiteral("image_url")).toString();
    result.image = fetchImage(manager, imageUrl, &result.error);
    result.usedCloud = !result.image.isNull();

    if (result.image.isNull() && result.error.isEmpty()) {
        result.error = cloudLabel + QStringLiteral(" failed.");
    }

    return result;
}

QNetworkAccessManager *createCloudManager(const QString &baseUrl, QString *errorOut) {
    auto *manager = new QNetworkAccessManager();
    manager->setCookieJar(new QNetworkCookieJar(manager));
    if (!loginCreatorSession(*manager, baseUrl, errorOut)) {
        delete manager;
        return nullptr;
    }
    return manager;
}

} // namespace

ImageResult removeBackground(const QImage &sourceImage) {
    return runImageOp(sourceImage,
        QStringLiteral("/api/v1/creator/ai/remove-background-image"),
        QStringLiteral("Cloud background removal"));
}

ImageResult enhanceImage(const QImage &sourceImage) {
    return runImageOp(sourceImage,
        QStringLiteral("/api/v1/creator/ai/enhance-image"),
        QStringLiteral("Cloud image enhancement"));
}

ImageResult generateImageFromPrompt(const QString &prompt) {
    ImageResult result;

    const QString cleanPrompt = prompt.trimmed();
    if (cleanPrompt.isEmpty()) {
        result.error = QStringLiteral("Prompt is required.");
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/generate-image")),
            QJsonObject{{QStringLiteral("prompt"), cleanPrompt}},
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud image generation failed."));
        return result;
    }

    const QString imageDataUrl = opResponse.value(QStringLiteral("image_data_url")).toString();
    const QString imageUrl = opResponse.value(QStringLiteral("image_url")).toString();
    result.image = fetchImage(*manager, imageDataUrl.isEmpty() ? imageUrl : imageDataUrl, &result.error);
    result.usedCloud = !result.image.isNull();
    return result;
}

ImageResult smartCrop(const QImage &sourceImage, const SmartCropParams &params) {
    ImageResult result;

    QString encoded;
    if (!encodeImageToBase64(sourceImage, &encoded, &result.error)) {
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/smart-crop")),
            QJsonObject{
                {QStringLiteral("image"), encoded},
                {QStringLiteral("width"), params.width},
                {QStringLiteral("height"), params.height},
                {QStringLiteral("gravity"), params.gravity}
            },
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud smart crop failed."));
        return result;
    }

    result.image = fetchImage(*manager, opResponse.value(QStringLiteral("image_url")).toString(), &result.error);
    result.usedCloud = !result.image.isNull();
    return result;
}

OcrResult extractText(const QImage &sourceImage) {
    OcrResult result;

    QString encoded;
    if (!encodeImageToBase64(sourceImage, &encoded, &result.error)) {
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/ocr-extract")),
            QJsonObject{{QStringLiteral("image"), encoded}},
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud OCR failed."));
        return result;
    }

    result.fullText = opResponse.value(QStringLiteral("full_text")).toString();
    const QJsonArray blocks = opResponse.value(QStringLiteral("blocks")).toArray();
    for (const QJsonValue &v : blocks) {
        if (!v.isObject()) {
            continue;
        }
        const QJsonObject b = v.toObject();
        const QJsonArray vertices = b.value(QStringLiteral("bounds")).toArray();
        if (vertices.isEmpty()) {
            continue;
        }
        int minX = INT_MAX;
        int minY = INT_MAX;
        int maxX = 0;
        int maxY = 0;
        for (const QJsonValue &ptVal : vertices) {
            const QJsonObject pt = ptVal.toObject();
            const int x = pt.value(QStringLiteral("x")).toInt(0);
            const int y = pt.value(QStringLiteral("y")).toInt(0);
            minX = qMin(minX, x);
            minY = qMin(minY, y);
            maxX = qMax(maxX, x);
            maxY = qMax(maxY, y);
        }
        OcrBlock block;
        block.text = b.value(QStringLiteral("text")).toString();
        block.bounds = QRect(QPoint(minX, minY), QPoint(maxX, maxY)).normalized();
        if (block.bounds.isValid()) {
            result.blocks.push_back(block);
        }
    }

    result.usedCloud = true;
    return result;
}

SessionInfo fetchSessionInfo() {
    SessionInfo info;

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        info.error = loginError;
        return info;
    }

    QJsonObject response;
    if (!getJson(*manager, QUrl(baseUrl + QStringLiteral("/api/v1/creator/session")), &response, &info.error)) {
        return info;
    }

    info.authenticated = response.value(QStringLiteral("authenticated")).toBool(false);
    info.tier = response.value(QStringLiteral("tier")).toString();
    const QJsonObject energy = response.value(QStringLiteral("energy")).toObject();
    info.totalEnergy = energy.value(QStringLiteral("total")).toInt(0);
    return info;
}

bool saveProject(const QString &name, const QByteArray &projectData, QString *errorOut) {
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Project name is required.");
        }
        return false;
    }

    if (projectData.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Project data is empty.");
        }
        return false;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        if (errorOut) {
            *errorOut = loginError;
        }
        return false;
    }

    QJsonObject response;
    QString requestError;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/save")),
            QJsonObject{
                {QStringLiteral("name"), cleanName},
                {QStringLiteral("data"), QString::fromUtf8(projectData)}
            },
            &response,
            &requestError)) {
        if (errorOut) {
            *errorOut = requestError;
        }
        return false;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        if (errorOut) {
            *errorOut = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project save failed."));
        }
        return false;
    }

    return true;
}

CloudProjectListResult listProjects() {
    CloudProjectListResult result;

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject response;
    if (!getJson(*manager, QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/list")), &response, &result.error)) {
        return result;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        result.error = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project list failed."));
        return result;
    }

    const QJsonArray projects = response.value(QStringLiteral("projects")).toArray();
    for (const QJsonValue &v : projects) {
        if (!v.isObject()) {
            continue;
        }
        const QJsonObject obj = v.toObject();
        CloudProjectInfo info;
        info.projectId = obj.value(QStringLiteral("project_id")).toString();
        info.name = obj.value(QStringLiteral("name")).toString();
        info.thumbnailUrl = obj.value(QStringLiteral("thumbnail_url")).toString();
        info.createdAt = obj.value(QStringLiteral("created_at")).toString();
        info.bytes = static_cast<qint64>(obj.value(QStringLiteral("bytes")).toDouble(0.0));
        if (!info.projectId.isEmpty()) {
            result.projects.push_back(info);
        }
    }

    return result;
}

CloudProjectDataResult loadProject(const QString &projectId) {
    CloudProjectDataResult result;

    const QString cleanId = projectId.trimmed();
    if (cleanId.isEmpty()) {
        result.error = QStringLiteral("Project ID is required.");
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject response;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/load")),
            QJsonObject{{QStringLiteral("project_id"), cleanId}},
            &response,
            &result.error)) {
        return result;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        result.error = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project load failed."));
        return result;
    }

    result.projectId = response.value(QStringLiteral("project_id")).toString();
    result.data = response.value(QStringLiteral("data")).toString().toUtf8();
    if (result.data.isEmpty()) {
        result.error = QStringLiteral("Cloud project returned empty data.");
    }
    return result;
}

bool renameProject(const QString &projectId, const QString &newName, QString *errorOut) {
    const QString cleanId = projectId.trimmed();
    const QString cleanName = newName.trimmed();
    if (cleanId.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Project ID is required.");
        }
        return false;
    }
    if (cleanName.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("New project name is required.");
        }
        return false;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        if (errorOut) {
            *errorOut = loginError;
        }
        return false;
    }

    QJsonObject response;
    QString requestError;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/rename")),
            QJsonObject{
                {QStringLiteral("project_id"), cleanId},
                {QStringLiteral("new_name"), cleanName}
            },
            &response,
            &requestError)) {
        if (errorOut) {
            *errorOut = requestError;
        }
        return false;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        if (errorOut) {
            *errorOut = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project rename failed."));
        }
        return false;
    }

    return true;
}

bool duplicateProject(const QString &projectId, const QString &newName, QString *errorOut) {
    const QString cleanId = projectId.trimmed();
    const QString cleanName = newName.trimmed();
    if (cleanId.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Project ID is required.");
        }
        return false;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        if (errorOut) {
            *errorOut = loginError;
        }
        return false;
    }

    QJsonObject payload{{QStringLiteral("project_id"), cleanId}};
    if (!cleanName.isEmpty()) {
        payload.insert(QStringLiteral("new_name"), cleanName);
    }

    QJsonObject response;
    QString requestError;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/duplicate")),
            payload,
            &response,
            &requestError)) {
        if (errorOut) {
            *errorOut = requestError;
        }
        return false;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        if (errorOut) {
            *errorOut = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project duplicate failed."));
        }
        return false;
    }

    return true;
}

bool deleteProject(const QString &projectId, QString *errorOut) {
    const QString cleanId = projectId.trimmed();
    if (cleanId.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Project ID is required.");
        }
        return false;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        if (errorOut) {
            *errorOut = loginError;
        }
        return false;
    }

    QJsonObject response;
    QString requestError;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/projects/delete")),
            QJsonObject{{QStringLiteral("project_id"), cleanId}},
            &response,
            &requestError)) {
        if (errorOut) {
            *errorOut = requestError;
        }
        return false;
    }

    if (!response.value(QStringLiteral("success")).toBool(false)) {
        if (errorOut) {
            *errorOut = response.value(QStringLiteral("message")).toString(QStringLiteral("Cloud project delete failed."));
        }
        return false;
    }

    return true;
}

SvgResult generateSvg(const QString &prompt) {
    SvgResult result;

    const QString cleanPrompt = prompt.trimmed();
    if (cleanPrompt.isEmpty() || cleanPrompt.size() > 500) {
        result.error = QStringLiteral("Prompt is required (max 500 characters).");
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/generate-svg")),
            QJsonObject{{QStringLiteral("prompt"), cleanPrompt}},
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud SVG generation failed."));
        return result;
    }

    result.svg = opResponse.value(QStringLiteral("svg")).toString();
    result.usedCloud = !result.svg.isEmpty();
    if (result.svg.isEmpty()) {
        result.error = QStringLiteral("Server returned empty SVG.");
    }
    return result;
}

SvgResult editSvg(const QString &svgCode, const QString &instruction) {
    SvgResult result;

    const QString cleanSvg = svgCode.trimmed();
    const QString cleanInstruction = instruction.trimmed();
    if (cleanSvg.isEmpty() || cleanInstruction.isEmpty()) {
        result.error = QStringLiteral("SVG and instruction are required.");
        return result;
    }
    if (cleanSvg.size() > 100000) {
        result.error = QStringLiteral("SVG is too large (max 100KB).");
        return result;
    }
    if (cleanInstruction.size() > 500) {
        result.error = QStringLiteral("Instruction too long (max 500 chars).");
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/edit-svg")),
            QJsonObject{
                {QStringLiteral("svg"), cleanSvg},
                {QStringLiteral("instruction"), cleanInstruction}
            },
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud SVG edit failed."));
        return result;
    }

    result.svg = opResponse.value(QStringLiteral("svg")).toString();
    result.usedCloud = !result.svg.isEmpty();
    if (result.svg.isEmpty()) {
        result.error = QStringLiteral("Server returned empty SVG.");
    }
    return result;
}

SvgResult styleSvg(const QString &svgCode, const QString &style) {
    SvgResult result;

    const QString cleanSvg = svgCode.trimmed();
    const QString cleanStyle = style.trimmed();
    if (cleanSvg.isEmpty() || cleanStyle.isEmpty()) {
        result.error = QStringLiteral("SVG and style are required.");
        return result;
    }
    if (cleanSvg.size() > 100000) {
        result.error = QStringLiteral("SVG is too large (max 100KB).");
        return result;
    }

    QSettings settings;
    const QString baseUrl = normalizeBaseUrl(
        settings.value(QStringLiteral("CloudLibrary/apiBaseUrl"), QStringLiteral("https://www.axisglam.com")).toString());

    QString loginError;
    QScopedPointer<QNetworkAccessManager> manager(createCloudManager(baseUrl, &loginError));
    if (!manager) {
        result.error = loginError;
        return result;
    }

    QJsonObject opResponse;
    if (!postJson(
            *manager,
            QUrl(baseUrl + QStringLiteral("/api/v1/creator/ai/style-svg")),
            QJsonObject{
                {QStringLiteral("svg"), cleanSvg},
                {QStringLiteral("style"), cleanStyle}
            },
            &opResponse,
            &result.error)) {
        return result;
    }

    if (!opResponse.value(QStringLiteral("success")).toBool(false)) {
        result.error = opResponse.value(QStringLiteral("message")).toString(QStringLiteral("Cloud SVG style transfer failed."));
        return result;
    }

    result.svg = opResponse.value(QStringLiteral("svg")).toString();
    result.usedCloud = !result.svg.isEmpty();
    if (result.svg.isEmpty()) {
        result.error = QStringLiteral("Server returned empty SVG.");
    }
    return result;
}

} // namespace laserapp::cloud_ai
