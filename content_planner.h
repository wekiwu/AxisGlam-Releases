// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTime>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Content Planner — scheduling & calendar for design campaigns
//    (Canva Content Planner parity)
// ═══════════════════════════════════════════════════════════════

/// Publishing platform target.
enum class PublishPlatform {
    Instagram,
    Facebook,
    Twitter,
    LinkedIn,
    Pinterest,
    TikTok,
    YouTube,
    Website,
    Email,
    Print,
    Custom
};

/// Publication status.
enum class PublishStatus {
    Draft,
    Scheduled,
    InReview,
    Approved,
    Published,
    Failed,
    Cancelled
};

/// A single scheduled content item.
struct ContentItem {
    int       id = -1;
    QString   title;
    QString   description;
    QString   designFilePath;     ///< .axisglam project file
    QString   thumbnailPath;      ///< Preview PNG path
    PublishPlatform platform = PublishPlatform::Instagram;
    PublishStatus   status   = PublishStatus::Draft;
    QDateTime scheduledTime;
    QDateTime publishedTime;
    QString   caption;            ///< Social media caption text
    QStringList hashtags;
    QStringList tags;             ///< Internal classification tags
    QColor    colorLabel;         ///< Visual color in calendar view
    QString   assignee;           ///< Team member responsible
    QString   presetId;           ///< MagicResize preset ID for auto-format
    int       campaignId = -1;    ///< Parent campaign (-1 = standalone)
    QString   notes;

    QJsonObject toJson() const;
    static ContentItem fromJson(const QJsonObject &obj);
};

/// A campaign grouping multiple content items.
struct Campaign {
    int       id = -1;
    QString   name;
    QString   description;
    QDate     startDate;
    QDate     endDate;
    QColor    color;
    QStringList tags;
    QString   objective;       ///< "Awareness", "Engagement", "Conversion", etc.
    bool      archived = false;

    QJsonObject toJson() const;
    static Campaign fromJson(const QJsonObject &obj);
};

/// Calendar view filter settings.
struct CalendarFilter {
    QVector<PublishPlatform> platforms;
    QVector<PublishStatus>   statuses;
    QStringList tags;
    QString assignee;
    int campaignId = -1;
    QDate rangeStart;
    QDate rangeEnd;
};

/// Analytics for a published item (basic tracking).
struct ContentAnalytics {
    int     contentItemId = -1;
    int     impressions   = 0;
    int     engagements   = 0;
    int     clicks        = 0;
    int     shares        = 0;
    int     saves          = 0;
    double  engagementRate = 0.0;
    QDateTime lastUpdated;

    QJsonObject toJson() const;
    static ContentAnalytics fromJson(const QJsonObject &obj);
};

/// Best-time recommendation for posting.
struct PostTimeRecommendation {
    PublishPlatform platform;
    QTime bestTime;
    int   dayOfWeek;     ///< 1=Mon ... 7=Sun
    double score;        ///< Confidence 0..1
};

/// The content planning system.
class ContentPlanner : public QObject {
    Q_OBJECT
public:
    explicit ContentPlanner(QObject *parent = nullptr);
    ~ContentPlanner() override;

    // ── Content items ──────────────────────────────────────────
    int  addItem(const ContentItem &item);
    bool removeItem(int id);
    bool updateItem(const ContentItem &item);
    ContentItem *item(int id);
    const ContentItem *item(int id) const;
    QVector<ContentItem> allItems() const;
    QVector<ContentItem> itemsForDate(const QDate &date) const;
    QVector<ContentItem> itemsForDateRange(const QDate &start,
                                            const QDate &end) const;
    QVector<ContentItem> itemsByStatus(PublishStatus status) const;
    QVector<ContentItem> itemsByPlatform(PublishPlatform platform) const;
    QVector<ContentItem> itemsForCampaign(int campaignId) const;
    QVector<ContentItem> search(const QString &query) const;

    // ── Scheduling ─────────────────────────────────────────────
    bool scheduleItem(int id, const QDateTime &time);
    bool rescheduleItem(int id, const QDateTime &newTime);
    bool cancelScheduledItem(int id);
    bool markPublished(int id);
    bool markFailed(int id, const QString &reason = {});
    QVector<ContentItem> upcomingItems(int days = 7) const;
    QVector<ContentItem> overdueItems() const;

    // ── Campaigns ──────────────────────────────────────────────
    int  addCampaign(const Campaign &campaign);
    bool removeCampaign(int id);
    bool updateCampaign(const Campaign &campaign);
    Campaign *campaign(int id);
    QVector<Campaign> allCampaigns() const;
    QVector<Campaign> activeCampaigns() const;

    // ── Analytics ──────────────────────────────────────────────
    void setAnalytics(int contentItemId, const ContentAnalytics &analytics);
    ContentAnalytics analytics(int contentItemId) const;

    // ── Recommendations ────────────────────────────────────────
    QVector<PostTimeRecommendation> bestPostTimes(PublishPlatform platform) const;

    // ── Filtering ──────────────────────────────────────────────
    QVector<ContentItem> filter(const CalendarFilter &f) const;

    // ── Statistics ─────────────────────────────────────────────
    int totalItems() const;
    int scheduledCount() const;
    int publishedCount() const;
    int draftCount() const;

    // ── Persistence ────────────────────────────────────────────
    QJsonObject toJson() const;
    static ContentPlanner *fromJson(const QJsonObject &obj,
                                     QObject *parent = nullptr);

signals:
    void itemAdded(int id);
    void itemRemoved(int id);
    void itemUpdated(int id);
    void itemScheduled(int id, const QDateTime &time);
    void itemPublished(int id);
    void campaignAdded(int id);
    void campaignRemoved(int id);

private:
    int nextItemId();
    int nextCampaignId();

    QVector<ContentItem>   items_;
    QVector<Campaign>      campaigns_;
    QHash<int, ContentAnalytics> analytics_;
    int nextItemId_     = 1;
    int nextCampaignId_ = 1;
};

} // namespace laserapp
