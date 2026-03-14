// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

namespace laserapp {

class CloudLibraryClient : public QObject {
	Q_OBJECT
public:
	explicit CloudLibraryClient(QObject *parent = nullptr);

	void setApiBaseUrl(const QString &baseUrl);
	void setBearerToken(const QString &token);

	QString apiBaseUrl() const { return apiBaseUrl_; }
	QString bearerToken() const { return bearerToken_; }

	void listAssets(const QString &libraryId);
	void searchCatalog(const QString &libraryId,
		const QString &query,
		const QString &accessFilter,
		const QString &consumerEmail,
		const QString &assetType = QString(),
		const QString &sort = QStringLiteral("newest"),
		int limit = 200,
		int offset = 0);
	void createCatalogCheckout(const QString &publicId,
		const QString &consumerEmail,
		const QString &successUrl = QString(),
		const QString &cancelUrl = QString());
	void listComments(const QString &publicId);
	void postComment(const QString &publicId, const QString &authorEmail, const QString &comment);
	void listVersions(const QString &publicId);
	void addVersion(const QString &publicId, const QString &versionLabel, const QString &changelog, const QString &createdBy);
	void listMembers(const QString &libraryId);
	void upsertMember(const QString &libraryId, const QString &userEmail, const QString &role, const QString &addedBy);
	void reportAsset(const QString &publicId, const QString &reporterEmail, const QString &reason, const QString &details);
	void uploadAsset(const QString &filePath, const QString &libraryId, const QString &creatorId);
	void fetchBuiltinAssets(const QString &query = QString(), const QString &category = QString(), int limit = 1000);

signals:
	void assetsListed(const QString &libraryId, const QJsonArray &assets);
	void catalogListed(const QJsonArray &items, int total);
	void builtinAssetsFetched(const QJsonArray &items, int total, const QJsonArray &categories);
	void checkoutReady(const QString &publicId, const QString &checkoutUrl, bool checkoutRequired, const QString &secureUrl);
	void commentsListed(const QString &publicId, const QJsonArray &comments);
	void commentPosted(const QJsonObject &comment);
	void versionsListed(const QString &publicId, const QJsonArray &versions);
	void versionAdded(const QJsonObject &version);
	void membersListed(const QString &libraryId, const QJsonArray &members);
	void memberUpserted(const QJsonObject &member);
	void assetReported(const QJsonObject &report);
	void assetUploaded(const QJsonObject &asset);
	void operationFailed(const QString &message);
	void statusMessage(const QString &message);

private:
	void applyAuthHeader(class QNetworkRequest &request) const;
	void handleNetworkError(QNetworkReply *reply, const QString &context);

	QNetworkAccessManager *networkManager_ = nullptr;
	QPointer<QNetworkReply> activeCatalogReply_;
	QString apiBaseUrl_;
	QString bearerToken_;
};

} // namespace laserapp
