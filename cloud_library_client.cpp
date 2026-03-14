// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cloud_library_client.h"

#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QHttpPart>
#include <QJsonDocument>
#include <QJsonValue>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString trimTrailingSlash(QString value) {
	while (value.endsWith('/')) {
		value.chop(1);
	}
	return value;
}

} // namespace

namespace laserapp {

CloudLibraryClient::CloudLibraryClient(QObject *parent)
	: QObject(parent),
	  networkManager_(new QNetworkAccessManager(this)) {
}

void CloudLibraryClient::setApiBaseUrl(const QString &baseUrl) {
	apiBaseUrl_ = trimTrailingSlash(baseUrl.trimmed());
}

void CloudLibraryClient::setBearerToken(const QString &token) {
	bearerToken_ = token.trimmed();
}

void CloudLibraryClient::applyAuthHeader(QNetworkRequest &request) const {
	if (!bearerToken_.isEmpty()) {
		request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(bearerToken_).toUtf8());
	}
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
}

void CloudLibraryClient::handleNetworkError(QNetworkReply *reply, const QString &context) {
	const QString detail = reply ? reply->errorString() : QStringLiteral("Unknown network error");
	const QString body = reply ? QString::fromUtf8(reply->readAll()) : QString();
	const QString msg = body.trimmed().isEmpty()
		? QStringLiteral("%1 failed: %2").arg(context, detail)
		: QStringLiteral("%1 failed: %2 (%3)").arg(context, detail, body.left(400));
	emit operationFailed(msg);
}

void CloudLibraryClient::listAssets(const QString &libraryId) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString lib = libraryId.trimmed();
	if (lib.isEmpty()) {
		emit operationFailed(QStringLiteral("Library ID is required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/assets").arg(apiBaseUrl_));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("library_id"), lib);
	url.setQuery(query);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	QNetworkReply *reply = networkManager_->get(req);

	connect(reply, &QNetworkReply::finished, this, [this, reply, lib]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("List assets"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("List assets failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("List assets failed.")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit assetsListed(lib, data.value(QStringLiteral("assets")).toArray());
		emit statusMessage(QStringLiteral("Library refreshed."));
	});
}

void CloudLibraryClient::searchCatalog(const QString &libraryId,
	const QString &query,
	const QString &accessFilter,
	const QString &consumerEmail,
	const QString &assetType,
	const QString &sort,
	int limit,
	int offset) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog").arg(apiBaseUrl_));
	QUrlQuery q;
	const QString lib = libraryId.trimmed();
	if (!lib.isEmpty()) {
		q.addQueryItem(QStringLiteral("library_id"), lib);
	}
	const QString search = query.trimmed();
	if (!search.isEmpty()) {
		q.addQueryItem(QStringLiteral("q"), search);
	}
	const QString access = accessFilter.trimmed().toLower();
	if (!access.isEmpty()) {
		q.addQueryItem(QStringLiteral("access"), access);
	}
	const QString email = consumerEmail.trimmed();
	if (!email.isEmpty()) {
		q.addQueryItem(QStringLiteral("email"), email);
	}
	const QString mode = assetType.trimmed().toLower();
	if (!mode.isEmpty()) {
		q.addQueryItem(QStringLiteral("asset_type"), mode);
	}
	const QString sortKey = sort.trimmed().toLower();
	if (!sortKey.isEmpty()) {
		q.addQueryItem(QStringLiteral("sort"), sortKey);
	}
	q.addQueryItem(QStringLiteral("limit"), QString::number(qMax(1, limit)));
	q.addQueryItem(QStringLiteral("offset"), QString::number(qMax(0, offset)));
	url.setQuery(q);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	if (activeCatalogReply_ && activeCatalogReply_->isRunning()) {
		activeCatalogReply_->abort();
	}
	QNetworkReply *reply = networkManager_->get(req);
	activeCatalogReply_ = reply;

	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply != activeCatalogReply_) {
			return;
		}
		activeCatalogReply_.clear();
		if (reply->error() != QNetworkReply::NoError) {
			if (reply->error() == QNetworkReply::OperationCanceledError) {
				return;
			}
			handleNetworkError(reply, QStringLiteral("Search catalog"));
			return;
		}

		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Search catalog failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Search catalog failed.")));
			return;
		}

		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit catalogListed(data.value(QStringLiteral("items")).toArray(), data.value(QStringLiteral("total")).toInt());
		emit statusMessage(QStringLiteral("Catalog refreshed."));
	});
}

void CloudLibraryClient::createCatalogCheckout(const QString &publicId,
	const QString &consumerEmail,
	const QString &successUrl,
	const QString &cancelUrl) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}

	const QString pid = publicId.trimmed();
	const QString email = consumerEmail.trimmed();
	if (pid.isEmpty() || email.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id and email are required for checkout."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/checkout").arg(apiBaseUrl_));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(req);

	QJsonObject payload;
	payload.insert(QStringLiteral("public_id"), pid);
	payload.insert(QStringLiteral("email"), email);
	payload.insert(QStringLiteral("success_url"), successUrl.trimmed().isEmpty() ? QStringLiteral("https://axisglamapp.com/success") : successUrl.trimmed());
	payload.insert(QStringLiteral("cancel_url"), cancelUrl.trimmed().isEmpty() ? QStringLiteral("https://axisglamapp.com/cancel") : cancelUrl.trimmed());

	QNetworkReply *reply = networkManager_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, pid]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Create catalog checkout"));
			return;
		}

		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Create catalog checkout failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Create catalog checkout failed.")));
			return;
		}

		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit checkoutReady(
			pid,
			data.value(QStringLiteral("checkout_url")).toString(),
			data.value(QStringLiteral("checkout_required")).toBool(false),
			data.value(QStringLiteral("secure_url")).toString());
	});
}

void CloudLibraryClient::listComments(const QString &publicId) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString pid = publicId.trimmed();
	if (pid.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id is required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/comments").arg(apiBaseUrl_));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("public_id"), pid);
	url.setQuery(q);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	QNetworkReply *reply = networkManager_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, pid]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("List comments"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("List comments failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("List comments failed.")));
			return;
		}
		const QJsonArray comments = root.value(QStringLiteral("data")).toObject().value(QStringLiteral("comments")).toArray();
		emit commentsListed(pid, comments);
	});
}

void CloudLibraryClient::postComment(const QString &publicId, const QString &authorEmail, const QString &comment) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString pid = publicId.trimmed();
	const QString email = authorEmail.trimmed();
	const QString text = comment.trimmed();
	if (pid.isEmpty() || email.isEmpty() || text.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id, author_email and comment are required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/comments").arg(apiBaseUrl_));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(req);

	QJsonObject payload;
	payload.insert(QStringLiteral("public_id"), pid);
	payload.insert(QStringLiteral("author_email"), email);
	payload.insert(QStringLiteral("comment"), text);

	QNetworkReply *reply = networkManager_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, pid]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Post comment"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Post comment failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Post comment failed.")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit commentPosted(data);
		emit statusMessage(QStringLiteral("Comment posted."));
		listComments(pid);
	});
}

void CloudLibraryClient::listVersions(const QString &publicId) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString pid = publicId.trimmed();
	if (pid.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id is required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/versions").arg(apiBaseUrl_));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("public_id"), pid);
	url.setQuery(q);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	QNetworkReply *reply = networkManager_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, pid]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("List versions"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("List versions failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("List versions failed.")));
			return;
		}
		const QJsonArray versions = root.value(QStringLiteral("data")).toObject().value(QStringLiteral("versions")).toArray();
		emit versionsListed(pid, versions);
	});
}

void CloudLibraryClient::addVersion(const QString &publicId, const QString &versionLabel, const QString &changelog, const QString &createdBy) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString pid = publicId.trimmed();
	const QString label = versionLabel.trimmed();
	if (pid.isEmpty() || label.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id and version_label are required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/versions").arg(apiBaseUrl_));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(req);

	QJsonObject payload;
	payload.insert(QStringLiteral("public_id"), pid);
	payload.insert(QStringLiteral("version_label"), label);
	payload.insert(QStringLiteral("changelog"), changelog.trimmed());
	payload.insert(QStringLiteral("created_by"), createdBy.trimmed());

	QNetworkReply *reply = networkManager_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, pid]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Add version"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Add version failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Add version failed.")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit versionAdded(data);
		emit statusMessage(QStringLiteral("Version added."));
		listVersions(pid);
	});
}

void CloudLibraryClient::listMembers(const QString &libraryId) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString lib = libraryId.trimmed();
	if (lib.isEmpty()) {
		emit operationFailed(QStringLiteral("library_id is required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/collab/members").arg(apiBaseUrl_));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("library_id"), lib);
	url.setQuery(q);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	QNetworkReply *reply = networkManager_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, lib]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("List members"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("List members failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("List members failed.")));
			return;
		}
		const QJsonArray members = root.value(QStringLiteral("data")).toObject().value(QStringLiteral("members")).toArray();
		emit membersListed(lib, members);
	});
}

void CloudLibraryClient::upsertMember(const QString &libraryId, const QString &userEmail, const QString &role, const QString &addedBy) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString lib = libraryId.trimmed();
	const QString email = userEmail.trimmed();
	if (lib.isEmpty() || email.isEmpty()) {
		emit operationFailed(QStringLiteral("library_id and user_email are required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/collab/members").arg(apiBaseUrl_));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(req);

	QJsonObject payload;
	payload.insert(QStringLiteral("library_id"), lib);
	payload.insert(QStringLiteral("user_email"), email);
	payload.insert(QStringLiteral("role"), role.trimmed().toLower());
	payload.insert(QStringLiteral("added_by"), addedBy.trimmed());

	QNetworkReply *reply = networkManager_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, lib]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Save member"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Save member failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Save member failed.")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit memberUpserted(data);
		emit statusMessage(QStringLiteral("Member updated."));
		listMembers(lib);
	});
}

void CloudLibraryClient::reportAsset(const QString &publicId, const QString &reporterEmail, const QString &reason, const QString &details) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}
	const QString pid = publicId.trimmed();
	const QString email = reporterEmail.trimmed();
	const QString why = reason.trimmed();
	if (pid.isEmpty() || email.isEmpty() || why.isEmpty()) {
		emit operationFailed(QStringLiteral("public_id, reporter_email and reason are required."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/library/catalog/report").arg(apiBaseUrl_));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(req);

	QJsonObject payload;
	payload.insert(QStringLiteral("public_id"), pid);
	payload.insert(QStringLiteral("reporter_email"), email);
	payload.insert(QStringLiteral("reason"), why);
	payload.insert(QStringLiteral("details"), details.trimmed());

	QNetworkReply *reply = networkManager_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Report asset"));
			return;
		}
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
			emit operationFailed(QStringLiteral("Report asset failed: invalid JSON response."));
			return;
		}
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Report asset failed.")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		emit assetReported(data);
		emit statusMessage(QStringLiteral("Report submitted."));
	});
}

void CloudLibraryClient::uploadAsset(const QString &filePath, const QString &libraryId, const QString &creatorId) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}

	QFileInfo info(filePath);
	if (!info.exists() || !info.isFile()) {
		emit operationFailed(QStringLiteral("File not found: %1").arg(filePath));
		return;
	}

	const QString lib = libraryId.trimmed();
	const QString creator = creatorId.trimmed();
	if (lib.isEmpty() || creator.isEmpty()) {
		emit operationFailed(QStringLiteral("Library ID and Creator ID are required."));
		return;
	}

	QUrl sigUrl(QStringLiteral("%1/api/v1/library/upload-signature").arg(apiBaseUrl_));
	QNetworkRequest sigReq(sigUrl);
	sigReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	applyAuthHeader(sigReq);

	QJsonObject sigPayload;
	sigPayload.insert(QStringLiteral("library_id"), lib);
	sigPayload.insert(QStringLiteral("creator_id"), creator);
	sigPayload.insert(QStringLiteral("resource_type"), QStringLiteral("auto"));

	QNetworkReply *sigReply = networkManager_->post(sigReq, QJsonDocument(sigPayload).toJson(QJsonDocument::Compact));
	connect(sigReply, &QNetworkReply::finished, this, [this, sigReply, filePath, lib, creator]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> sigGuard(sigReply);
		if (sigReply->error() != QNetworkReply::NoError) {
			handleNetworkError(sigReply, QStringLiteral("Upload signature"));
			return;
		}

		QJsonParseError sigParseError;
		const QJsonDocument sigDoc = QJsonDocument::fromJson(sigReply->readAll(), &sigParseError);
		if (sigParseError.error != QJsonParseError::NoError || !sigDoc.isObject()) {
			emit operationFailed(QStringLiteral("Upload signature failed: invalid JSON response."));
			return;
		}
		const QJsonObject sigRoot = sigDoc.object();
		if (!sigRoot.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(sigRoot.value(QStringLiteral("message")).toString(QStringLiteral("Upload signature failed.")));
			return;
		}
		const QJsonObject sigData = sigRoot.value(QStringLiteral("data")).toObject();

		const QString uploadUrl = sigData.value(QStringLiteral("upload_url")).toString();
		const QString apiKey = sigData.value(QStringLiteral("api_key")).toString();
		const QString timestamp = QString::number(sigData.value(QStringLiteral("timestamp")).toVariant().toLongLong());
		const QString signature = sigData.value(QStringLiteral("signature")).toString();
		const QString folder = sigData.value(QStringLiteral("folder")).toString();
		const QString publicId = sigData.value(QStringLiteral("public_id")).toString();
		const QString uploadPreset = sigData.value(QStringLiteral("upload_preset")).toString();
		const QString resourceType = sigData.value(QStringLiteral("resource_type")).toString(QStringLiteral("auto"));

		if (uploadUrl.isEmpty() || apiKey.isEmpty() || timestamp.isEmpty() || signature.isEmpty() || uploadPreset.isEmpty()) {
			emit operationFailed(QStringLiteral("Upload signature response missing required fields."));
			return;
		}

		QFile *file = new QFile(filePath);
		if (!file->open(QIODevice::ReadOnly)) {
			file->deleteLater();
			emit operationFailed(QStringLiteral("Could not open file for upload: %1").arg(filePath));
			return;
		}

		QMimeDatabase mimeDb;
		const QString mimeType = mimeDb.mimeTypeForFile(filePath).name();

		auto makeTextPart = [](const QByteArray &name, const QString &value) {
			QHttpPart part;
			part.setHeader(QNetworkRequest::ContentDispositionHeader,
				QVariant(QStringLiteral("form-data; name=\"%1\"").arg(QString::fromUtf8(name))));
			part.setBody(value.toUtf8());
			return part;
		};

		QHttpMultiPart *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
		multi->append(makeTextPart("api_key", apiKey));
		multi->append(makeTextPart("timestamp", timestamp));
		multi->append(makeTextPart("signature", signature));
		multi->append(makeTextPart("upload_preset", uploadPreset));
		if (!folder.isEmpty()) multi->append(makeTextPart("folder", folder));
		if (!publicId.isEmpty()) multi->append(makeTextPart("public_id", publicId));

		QHttpPart filePart;
		filePart.setHeader(QNetworkRequest::ContentTypeHeader, mimeType.isEmpty() ? QStringLiteral("application/octet-stream") : mimeType);
		filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
			QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(QFileInfo(filePath).fileName())));
		filePart.setBodyDevice(file);
		file->setParent(multi);
		multi->append(filePart);

		QNetworkRequest uploadReq{QUrl(uploadUrl)};
		uploadReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
		QNetworkReply *uploadReply = networkManager_->post(uploadReq, multi);
		multi->setParent(uploadReply);

		connect(uploadReply, &QNetworkReply::finished, this, [this, uploadReply, lib, creator, resourceType]() {
			QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> uploadGuard(uploadReply);
			if (uploadReply->error() != QNetworkReply::NoError) {
				handleNetworkError(uploadReply, QStringLiteral("Cloudinary upload"));
				return;
			}

			QJsonParseError uploadParseError;
			const QJsonDocument uploadDoc = QJsonDocument::fromJson(uploadReply->readAll(), &uploadParseError);
			if (uploadParseError.error != QJsonParseError::NoError || !uploadDoc.isObject()) {
				emit operationFailed(QStringLiteral("Cloudinary upload failed: invalid JSON response."));
				return;
			}
			const QJsonObject uploadData = uploadDoc.object();

			QUrl completeUrl(QStringLiteral("%1/api/v1/library/assets/complete").arg(apiBaseUrl_));
			QNetworkRequest completeReq(completeUrl);
			completeReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
			applyAuthHeader(completeReq);

			QJsonObject completePayload;
			completePayload.insert(QStringLiteral("library_id"), lib);
			completePayload.insert(QStringLiteral("creator_id"), creator);
			completePayload.insert(QStringLiteral("public_id"), uploadData.value(QStringLiteral("public_id")).toString());
			completePayload.insert(QStringLiteral("secure_url"), uploadData.value(QStringLiteral("secure_url")).toString());
			completePayload.insert(QStringLiteral("bytes"), uploadData.value(QStringLiteral("bytes")).toInt());
			completePayload.insert(QStringLiteral("format"), uploadData.value(QStringLiteral("format")).toString());
			completePayload.insert(QStringLiteral("resource_type"), uploadData.value(QStringLiteral("resource_type")).toString(resourceType));
			completePayload.insert(QStringLiteral("width"), uploadData.value(QStringLiteral("width")).toInt());
			completePayload.insert(QStringLiteral("height"), uploadData.value(QStringLiteral("height")).toInt());
			completePayload.insert(QStringLiteral("version"), QString::number(uploadData.value(QStringLiteral("version")).toVariant().toLongLong()));
			completePayload.insert(QStringLiteral("original_filename"), uploadData.value(QStringLiteral("original_filename")).toString());

			QNetworkReply *completeReply = networkManager_->post(completeReq, QJsonDocument(completePayload).toJson(QJsonDocument::Compact));
			connect(completeReply, &QNetworkReply::finished, this, [this, completeReply]() {
				QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> completeGuard(completeReply);
				if (completeReply->error() != QNetworkReply::NoError) {
					handleNetworkError(completeReply, QStringLiteral("Finalize asset upload"));
					return;
				}

				QJsonParseError completeParseError;
				const QJsonDocument completeDoc = QJsonDocument::fromJson(completeReply->readAll(), &completeParseError);
				if (completeParseError.error != QJsonParseError::NoError || !completeDoc.isObject()) {
					emit operationFailed(QStringLiteral("Finalize asset upload failed: invalid JSON response."));
					return;
				}
				const QJsonObject completeRoot = completeDoc.object();
				if (!completeRoot.value(QStringLiteral("success")).toBool()) {
					emit operationFailed(completeRoot.value(QStringLiteral("message")).toString(QStringLiteral("Finalize asset upload failed.")));
					return;
				}
				const QJsonObject asset = completeRoot.value(QStringLiteral("data")).toObject();
				emit assetUploaded(asset);
				emit statusMessage(QStringLiteral("Asset uploaded."));
			});
		});
	});
}

void CloudLibraryClient::fetchBuiltinAssets(const QString &query, const QString &category, int limit) {
	if (apiBaseUrl_.isEmpty()) {
		emit operationFailed(QStringLiteral("Cloud API URL is not configured."));
		return;
	}

	QUrl url(QStringLiteral("%1/api/v1/assets/builtin").arg(apiBaseUrl_));
	QUrlQuery urlQuery;
	urlQuery.addQueryItem(QStringLiteral("limit"), QString::number(limit));
	if (!query.trimmed().isEmpty())
		urlQuery.addQueryItem(QStringLiteral("q"), query.trimmed());
	if (!category.trimmed().isEmpty() && category.trimmed().toLower() != QStringLiteral("all"))
		urlQuery.addQueryItem(QStringLiteral("category"), category.trimmed());
	url.setQuery(urlQuery);

	QNetworkRequest req(url);
	applyAuthHeader(req);
	QNetworkReply *reply = networkManager_->get(req);

	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		if (reply->error() != QNetworkReply::NoError) {
			handleNetworkError(reply, QStringLiteral("Fetch built-in assets"));
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		const QJsonObject root = doc.object();
		if (!root.value(QStringLiteral("success")).toBool()) {
			emit operationFailed(root.value(QStringLiteral("message")).toString(QStringLiteral("Unknown error")));
			return;
		}
		const QJsonObject data = root.value(QStringLiteral("data")).toObject();
		const QJsonArray items = data.value(QStringLiteral("items")).toArray();
		const int total = data.value(QStringLiteral("total")).toInt();
		const QJsonArray categories = data.value(QStringLiteral("categories")).toArray();
		emit builtinAssetsFetched(items, total, categories);
	});
}

} // namespace laserapp
