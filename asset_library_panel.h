// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QHash>
#include <QPixmap>

class QLineEdit;
class QLabel;
class QListWidget;
class QToolButton;
class QListWidgetItem;
class QComboBox;
class QTabWidget;
class QTimer;
class QNetworkAccessManager;

namespace laserapp {

class CloudLibraryClient;

class AssetLibraryPanel : public QWidget {
	Q_OBJECT
public:
	enum class DesignMode {
		Mode2D,
		Mode3D,
	};

	explicit AssetLibraryPanel(QWidget *parent = nullptr);

	void setCloudClient(CloudLibraryClient *client);
	void setDefaultLibraryId(const QString &libraryId);
	void setDefaultCreatorId(const QString &creatorId);
	void setDesignMode(DesignMode mode);

	QString libraryId() const;
	QString creatorId() const;

signals:
	void installRequested(const QJsonObject &catalogItem);

public slots:
	void refreshAssets();

private:
	void rebuildFilteredList();
	void appendAssetItem(const QJsonObject &asset);
	void updateStatus(const QString &message);
	void scheduleRefresh(int delayMs = 220);
	void showCatalogLoadingState();
	void updateCatalogLoadingPulse();
	void updateLoadingPulseState();
	void updateCollabTabTitles();
	bool isAssetAllowedInCurrentMode(const QJsonObject &asset) const;
	bool isPathAllowedInCurrentMode(const QString &filePath) const;
	QString uploadDialogFilter() const;
	QString currentModeLabel() const;
	QString currentAssetTypeFilter() const;
	QString currentAccessFilter() const;
	QString currentSortKey() const;
	QJsonObject selectedCatalogItem() const;
	QString selectedPublicId() const;
	void updatePrimaryActionButton();
	void updateCollabControls();
	void handlePrimaryAction();
	void loadCollabDataForSelection(bool force = false);
	void submitComment();
	void submitVersion();
	void submitMember();
	void submitReport();
	void refreshEntitlementPolling();
	void applyThumbnailIfReady(QListWidgetItem *item, const QString &publicId);
	void ensureThumbnailFetch(const QJsonObject &item);
	QString thumbnailUrlForItem(const QJsonObject &item) const;
	void requestCatalogPage(bool reset);

	CloudLibraryClient *client_ = nullptr;
	DesignMode designMode_ = DesignMode::Mode2D;
	QLineEdit *libraryIdEdit_ = nullptr;
	QLineEdit *creatorIdEdit_ = nullptr;
	QLineEdit *consumerEmailEdit_ = nullptr;
	QLineEdit *searchEdit_ = nullptr;
	QComboBox *accessFilterCombo_ = nullptr;
	QComboBox *sortCombo_ = nullptr;
	QToolButton *refreshButton_ = nullptr;
	QToolButton *uploadButton_ = nullptr;
	QToolButton *primaryActionButton_ = nullptr;
	QToolButton *loadMoreButton_ = nullptr;
	QLabel *catalogCountLabel_ = nullptr;
	QListWidget *assetsList_ = nullptr;
	QTabWidget *detailsTabs_ = nullptr;
	QListWidget *commentsList_ = nullptr;
	QLineEdit *commentAuthorEdit_ = nullptr;
	QLineEdit *commentTextEdit_ = nullptr;
	QToolButton *commentPostButton_ = nullptr;
	QListWidget *versionsList_ = nullptr;
	QLineEdit *versionLabelEdit_ = nullptr;
	QLineEdit *versionChangelogEdit_ = nullptr;
	QLineEdit *versionCreatedByEdit_ = nullptr;
	QToolButton *versionAddButton_ = nullptr;
	QListWidget *membersList_ = nullptr;
	QLineEdit *memberEmailEdit_ = nullptr;
	QComboBox *memberRoleCombo_ = nullptr;
	QLineEdit *memberAddedByEdit_ = nullptr;
	QToolButton *memberSaveButton_ = nullptr;
	QLineEdit *reportEmailEdit_ = nullptr;
	QLineEdit *reportReasonEdit_ = nullptr;
	QLineEdit *reportDetailsEdit_ = nullptr;
	QToolButton *reportSubmitButton_ = nullptr;
	QLabel *statusLabel_ = nullptr;
	QVector<QJsonObject> allAssets_;
	QTimer *entitlementPollTimer_ = nullptr;
	QTimer *catalogRefreshTimer_ = nullptr;
	QTimer *catalogLoadingPulseTimer_ = nullptr;
	int entitlementPollRemaining_ = 0;
	int catalogLoadingPulseStep_ = 0;
	bool catalogLoading_ = false;
	bool commentsLoading_ = false;
	bool versionsLoading_ = false;
	bool membersLoading_ = false;
	int commentsCount_ = 0;
	int versionsCount_ = 0;
	int membersCount_ = 0;
	QString pendingCheckoutPublicId_;
	QString activeCommentsPublicId_;
	QString activeVersionsPublicId_;
	QString activeMembersLibraryId_;
	bool commentPostInFlight_ = false;
	bool versionAddInFlight_ = false;
	bool memberSaveInFlight_ = false;
	bool reportSubmitInFlight_ = false;
	QNetworkAccessManager *thumbnailManager_ = nullptr;
	QHash<QString, QPixmap> thumbnailCache_;
	QHash<QString, bool> thumbnailInFlight_;
	int catalogOffset_ = 0;
	int catalogPageSize_ = 200;
	int catalogTotal_ = 0;
	bool loadingMore_ = false;
};

} // namespace laserapp
