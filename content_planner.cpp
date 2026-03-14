// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "content_planner.h"

#include <QJsonArray>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Helpers — platform / status string conversion
// ═══════════════════════════════════════════════════════════════

static QString platformToString(PublishPlatform p) {
    switch (p) {
    case PublishPlatform::Instagram: return QStringLiteral("Instagram");
    case PublishPlatform::Facebook:  return QStringLiteral("Facebook");
    case PublishPlatform::Twitter:   return QStringLiteral("Twitter");
    case PublishPlatform::LinkedIn:  return QStringLiteral("LinkedIn");
    case PublishPlatform::Pinterest: return QStringLiteral("Pinterest");
    case PublishPlatform::TikTok:    return QStringLiteral("TikTok");
    case PublishPlatform::YouTube:   return QStringLiteral("YouTube");
    case PublishPlatform::Website:   return QStringLiteral("Website");
    case PublishPlatform::Email:     return QStringLiteral("Email");
    case PublishPlatform::Print:     return QStringLiteral("Print");
    case PublishPlatform::Custom:    return QStringLiteral("Custom");
    }
    return QStringLiteral("Custom");
}

static PublishPlatform platformFromString(const QString &s) {
    static const QHash<QString, PublishPlatform> map = {
        {QStringLiteral("Instagram"), PublishPlatform::Instagram},
        {QStringLiteral("Facebook"),  PublishPlatform::Facebook},
        {QStringLiteral("Twitter"),   PublishPlatform::Twitter},
        {QStringLiteral("LinkedIn"),  PublishPlatform::LinkedIn},
        {QStringLiteral("Pinterest"), PublishPlatform::Pinterest},
        {QStringLiteral("TikTok"),    PublishPlatform::TikTok},
        {QStringLiteral("YouTube"),   PublishPlatform::YouTube},
        {QStringLiteral("Website"),   PublishPlatform::Website},
        {QStringLiteral("Email"),     PublishPlatform::Email},
        {QStringLiteral("Print"),     PublishPlatform::Print},
    };
    return map.value(s, PublishPlatform::Custom);
}

static QString statusToString(PublishStatus st) {
    switch (st) {
    case PublishStatus::Draft:     return QStringLiteral("Draft");
    case PublishStatus::Scheduled: return QStringLiteral("Scheduled");
    case PublishStatus::InReview:  return QStringLiteral("InReview");
    case PublishStatus::Approved:  return QStringLiteral("Approved");
    case PublishStatus::Published: return QStringLiteral("Published");
    case PublishStatus::Failed:    return QStringLiteral("Failed");
    case PublishStatus::Cancelled: return QStringLiteral("Cancelled");
    }
    return QStringLiteral("Draft");
}

static PublishStatus statusFromString(const QString &s) {
    static const QHash<QString, PublishStatus> map = {
        {QStringLiteral("Draft"),     PublishStatus::Draft},
        {QStringLiteral("Scheduled"), PublishStatus::Scheduled},
        {QStringLiteral("InReview"),  PublishStatus::InReview},
        {QStringLiteral("Approved"),  PublishStatus::Approved},
        {QStringLiteral("Published"), PublishStatus::Published},
        {QStringLiteral("Failed"),    PublishStatus::Failed},
        {QStringLiteral("Cancelled"), PublishStatus::Cancelled},
    };
    return map.value(s, PublishStatus::Draft);
}

// ═══════════════════════════════════════════════════════════════
//  ContentItem serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject ContentItem::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]          = id;
    obj[QStringLiteral("title")]       = title;
    obj[QStringLiteral("description")] = description;
    obj[QStringLiteral("designFile")]  = designFilePath;
    obj[QStringLiteral("thumbnail")]   = thumbnailPath;
    obj[QStringLiteral("platform")]    = platformToString(platform);
    obj[QStringLiteral("status")]      = statusToString(status);
    obj[QStringLiteral("scheduled")]   = scheduledTime.toString(Qt::ISODate);
    obj[QStringLiteral("published")]   = publishedTime.toString(Qt::ISODate);
    obj[QStringLiteral("caption")]     = caption;
    obj[QStringLiteral("hashtags")]    = QJsonArray::fromStringList(hashtags);
    obj[QStringLiteral("tags")]        = QJsonArray::fromStringList(tags);
    obj[QStringLiteral("color")]       = colorLabel.name();
    obj[QStringLiteral("assignee")]    = assignee;
    obj[QStringLiteral("presetId")]    = presetId;
    obj[QStringLiteral("campaignId")]  = campaignId;
    obj[QStringLiteral("notes")]       = notes;
    return obj;
}

ContentItem ContentItem::fromJson(const QJsonObject &obj) {
    ContentItem ci;
    ci.id             = obj[QStringLiteral("id")].toInt(-1);
    ci.title          = obj[QStringLiteral("title")].toString();
    ci.description    = obj[QStringLiteral("description")].toString();
    ci.designFilePath = obj[QStringLiteral("designFile")].toString();
    ci.thumbnailPath  = obj[QStringLiteral("thumbnail")].toString();
    ci.platform       = platformFromString(obj[QStringLiteral("platform")].toString());
    ci.status         = statusFromString(obj[QStringLiteral("status")].toString());
    ci.scheduledTime  = QDateTime::fromString(obj[QStringLiteral("scheduled")].toString(), Qt::ISODate);
    ci.publishedTime  = QDateTime::fromString(obj[QStringLiteral("published")].toString(), Qt::ISODate);
    ci.caption        = obj[QStringLiteral("caption")].toString();
    ci.assignee       = obj[QStringLiteral("assignee")].toString();
    ci.presetId       = obj[QStringLiteral("presetId")].toString();
    ci.campaignId     = obj[QStringLiteral("campaignId")].toInt(-1);
    ci.notes          = obj[QStringLiteral("notes")].toString();
    ci.colorLabel     = QColor(obj[QStringLiteral("color")].toString());

    for (const auto &v : obj[QStringLiteral("hashtags")].toArray())
        ci.hashtags.append(v.toString());
    for (const auto &v : obj[QStringLiteral("tags")].toArray())
        ci.tags.append(v.toString());

    return ci;
}

// ═══════════════════════════════════════════════════════════════
//  Campaign serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject Campaign::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]          = id;
    obj[QStringLiteral("name")]        = name;
    obj[QStringLiteral("description")] = description;
    obj[QStringLiteral("start")]       = startDate.toString(Qt::ISODate);
    obj[QStringLiteral("end")]         = endDate.toString(Qt::ISODate);
    obj[QStringLiteral("color")]       = color.name();
    obj[QStringLiteral("tags")]        = QJsonArray::fromStringList(tags);
    obj[QStringLiteral("objective")]   = objective;
    obj[QStringLiteral("archived")]    = archived;
    return obj;
}

Campaign Campaign::fromJson(const QJsonObject &obj) {
    Campaign c;
    c.id          = obj[QStringLiteral("id")].toInt(-1);
    c.name        = obj[QStringLiteral("name")].toString();
    c.description = obj[QStringLiteral("description")].toString();
    c.startDate   = QDate::fromString(obj[QStringLiteral("start")].toString(), Qt::ISODate);
    c.endDate     = QDate::fromString(obj[QStringLiteral("end")].toString(), Qt::ISODate);
    c.color       = QColor(obj[QStringLiteral("color")].toString());
    c.objective   = obj[QStringLiteral("objective")].toString();
    c.archived    = obj[QStringLiteral("archived")].toBool();
    for (const auto &v : obj[QStringLiteral("tags")].toArray())
        c.tags.append(v.toString());
    return c;
}

// ═══════════════════════════════════════════════════════════════
//  ContentAnalytics serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject ContentAnalytics::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("contentItemId")]  = contentItemId;
    obj[QStringLiteral("impressions")]    = impressions;
    obj[QStringLiteral("engagements")]    = engagements;
    obj[QStringLiteral("clicks")]         = clicks;
    obj[QStringLiteral("shares")]         = shares;
    obj[QStringLiteral("saves")]          = saves;
    obj[QStringLiteral("engagementRate")] = engagementRate;
    obj[QStringLiteral("lastUpdated")]    = lastUpdated.toString(Qt::ISODate);
    return obj;
}

ContentAnalytics ContentAnalytics::fromJson(const QJsonObject &obj) {
    ContentAnalytics a;
    a.contentItemId  = obj[QStringLiteral("contentItemId")].toInt(-1);
    a.impressions    = obj[QStringLiteral("impressions")].toInt();
    a.engagements    = obj[QStringLiteral("engagements")].toInt();
    a.clicks         = obj[QStringLiteral("clicks")].toInt();
    a.shares         = obj[QStringLiteral("shares")].toInt();
    a.saves          = obj[QStringLiteral("saves")].toInt();
    a.engagementRate = obj[QStringLiteral("engagementRate")].toDouble();
    a.lastUpdated    = QDateTime::fromString(obj[QStringLiteral("lastUpdated")].toString(), Qt::ISODate);
    return a;
}

// ═══════════════════════════════════════════════════════════════
//  ContentPlanner implementation
// ═══════════════════════════════════════════════════════════════

ContentPlanner::ContentPlanner(QObject *parent) : QObject(parent) {}
ContentPlanner::~ContentPlanner() = default;

int ContentPlanner::nextItemId() { return nextItemId_++; }
int ContentPlanner::nextCampaignId() { return nextCampaignId_++; }

// ── Content items ──────────────────────────────────────────────

int ContentPlanner::addItem(const ContentItem &item) {
    ContentItem ci = item;
    ci.id = nextItemId();
    items_.append(ci);
    emit itemAdded(ci.id);
    return ci.id;
}

bool ContentPlanner::removeItem(int id) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].id == id) {
            items_.removeAt(i);
            analytics_.remove(id);
            emit itemRemoved(id);
            return true;
        }
    }
    return false;
}

bool ContentPlanner::updateItem(const ContentItem &item) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].id == item.id) {
            items_[i] = item;
            emit itemUpdated(item.id);
            return true;
        }
    }
    return false;
}

ContentItem *ContentPlanner::item(int id) {
    for (auto &ci : items_)
        if (ci.id == id) return &ci;
    return nullptr;
}

const ContentItem *ContentPlanner::item(int id) const {
    for (const auto &ci : items_)
        if (ci.id == id) return &ci;
    return nullptr;
}

QVector<ContentItem> ContentPlanner::allItems() const { return items_; }

QVector<ContentItem> ContentPlanner::itemsForDate(const QDate &date) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_)
        if (ci.scheduledTime.date() == date)
            result.append(ci);
    return result;
}

QVector<ContentItem> ContentPlanner::itemsForDateRange(const QDate &start,
                                                        const QDate &end) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_) {
        const QDate d = ci.scheduledTime.date();
        if (d >= start && d <= end)
            result.append(ci);
    }
    return result;
}

QVector<ContentItem> ContentPlanner::itemsByStatus(PublishStatus status) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_)
        if (ci.status == status)
            result.append(ci);
    return result;
}

QVector<ContentItem> ContentPlanner::itemsByPlatform(PublishPlatform platform) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_)
        if (ci.platform == platform)
            result.append(ci);
    return result;
}

QVector<ContentItem> ContentPlanner::itemsForCampaign(int campaignId) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_)
        if (ci.campaignId == campaignId)
            result.append(ci);
    return result;
}

QVector<ContentItem> ContentPlanner::search(const QString &query) const {
    QVector<ContentItem> result;
    const QString q = query.toLower();
    for (const auto &ci : items_) {
        if (ci.title.toLower().contains(q) ||
            ci.description.toLower().contains(q) ||
            ci.caption.toLower().contains(q) ||
            ci.notes.toLower().contains(q))
            result.append(ci);
    }
    return result;
}

// ── Scheduling ─────────────────────────────────────────────────

bool ContentPlanner::scheduleItem(int id, const QDateTime &time) {
    if (auto *ci = item(id)) {
        ci->scheduledTime = time;
        ci->status = PublishStatus::Scheduled;
        emit itemScheduled(id, time);
        emit itemUpdated(id);
        return true;
    }
    return false;
}

bool ContentPlanner::rescheduleItem(int id, const QDateTime &newTime) {
    return scheduleItem(id, newTime);
}

bool ContentPlanner::cancelScheduledItem(int id) {
    if (auto *ci = item(id)) {
        ci->status = PublishStatus::Cancelled;
        emit itemUpdated(id);
        return true;
    }
    return false;
}

bool ContentPlanner::markPublished(int id) {
    if (auto *ci = item(id)) {
        ci->status = PublishStatus::Published;
        ci->publishedTime = QDateTime::currentDateTime();
        emit itemPublished(id);
        emit itemUpdated(id);
        return true;
    }
    return false;
}

bool ContentPlanner::markFailed(int id, const QString &reason) {
    if (auto *ci = item(id)) {
        ci->status = PublishStatus::Failed;
        if (!reason.isEmpty())
            ci->notes += QStringLiteral("\n[FAIL] ") + reason;
        emit itemUpdated(id);
        return true;
    }
    return false;
}

QVector<ContentItem> ContentPlanner::upcomingItems(int days) const {
    const QDate today = QDate::currentDate();
    const QDate end   = today.addDays(days);
    QVector<ContentItem> result;
    for (const auto &ci : items_) {
        if (ci.status == PublishStatus::Scheduled) {
            const QDate d = ci.scheduledTime.date();
            if (d >= today && d <= end)
                result.append(ci);
        }
    }
    // Sort by scheduled time
    std::sort(result.begin(), result.end(),
              [](const ContentItem &a, const ContentItem &b) {
                  return a.scheduledTime < b.scheduledTime;
              });
    return result;
}

QVector<ContentItem> ContentPlanner::overdueItems() const {
    const QDateTime now = QDateTime::currentDateTime();
    QVector<ContentItem> result;
    for (const auto &ci : items_) {
        if (ci.status == PublishStatus::Scheduled &&
            ci.scheduledTime < now)
            result.append(ci);
    }
    return result;
}

// ── Campaigns ──────────────────────────────────────────────────

int ContentPlanner::addCampaign(const Campaign &campaign) {
    Campaign c = campaign;
    c.id = nextCampaignId();
    campaigns_.append(c);
    emit campaignAdded(c.id);
    return c.id;
}

bool ContentPlanner::removeCampaign(int id) {
    for (int i = 0; i < campaigns_.size(); ++i) {
        if (campaigns_[i].id == id) {
            campaigns_.removeAt(i);
            emit campaignRemoved(id);
            return true;
        }
    }
    return false;
}

bool ContentPlanner::updateCampaign(const Campaign &campaign) {
    for (int i = 0; i < campaigns_.size(); ++i) {
        if (campaigns_[i].id == campaign.id) {
            campaigns_[i] = campaign;
            return true;
        }
    }
    return false;
}

Campaign *ContentPlanner::campaign(int id) {
    for (auto &c : campaigns_)
        if (c.id == id) return &c;
    return nullptr;
}

QVector<Campaign> ContentPlanner::allCampaigns() const { return campaigns_; }

QVector<Campaign> ContentPlanner::activeCampaigns() const {
    const QDate today = QDate::currentDate();
    QVector<Campaign> result;
    for (const auto &c : campaigns_) {
        if (!c.archived && c.startDate <= today && c.endDate >= today)
            result.append(c);
    }
    return result;
}

// ── Analytics ──────────────────────────────────────────────────

void ContentPlanner::setAnalytics(int contentItemId,
                                   const ContentAnalytics &a) {
    analytics_[contentItemId] = a;
    analytics_[contentItemId].contentItemId = contentItemId;
}

ContentAnalytics ContentPlanner::analytics(int contentItemId) const {
    return analytics_.value(contentItemId);
}

// ── Recommendations ────────────────────────────────────────────

QVector<PostTimeRecommendation> ContentPlanner::bestPostTimes(
    PublishPlatform platform) const
{
    // Industry-standard best-time heuristics per platform.
    // A production version would learn from analytics_ history.
    QVector<PostTimeRecommendation> recs;
    switch (platform) {
    case PublishPlatform::Instagram:
        recs.append({platform, QTime(11, 0), 3, 0.92});  // Wed 11am
        recs.append({platform, QTime(10, 0), 5, 0.87});  // Fri 10am
        recs.append({platform, QTime(14, 0), 2, 0.84});  // Tue 2pm
        break;
    case PublishPlatform::Facebook:
        recs.append({platform, QTime(9, 0),  4, 0.90});  // Thu 9am
        recs.append({platform, QTime(13, 0), 3, 0.86});  // Wed 1pm
        break;
    case PublishPlatform::Twitter:
        recs.append({platform, QTime(8, 0),  1, 0.88});  // Mon 8am
        recs.append({platform, QTime(12, 0), 4, 0.85});  // Thu noon
        break;
    case PublishPlatform::LinkedIn:
        recs.append({platform, QTime(7, 45), 2, 0.91});  // Tue 7:45am
        recs.append({platform, QTime(10, 0), 3, 0.88});  // Wed 10am
        break;
    default:
        recs.append({platform, QTime(10, 0), 3, 0.80});
        break;
    }
    return recs;
}

// ── Filtering ──────────────────────────────────────────────────

QVector<ContentItem> ContentPlanner::filter(const CalendarFilter &f) const {
    QVector<ContentItem> result;
    for (const auto &ci : items_) {
        if (!f.platforms.isEmpty() && !f.platforms.contains(ci.platform))
            continue;
        if (!f.statuses.isEmpty() && !f.statuses.contains(ci.status))
            continue;
        if (!f.assignee.isEmpty() && ci.assignee != f.assignee)
            continue;
        if (f.campaignId >= 0 && ci.campaignId != f.campaignId)
            continue;
        if (f.rangeStart.isValid() && ci.scheduledTime.date() < f.rangeStart)
            continue;
        if (f.rangeEnd.isValid() && ci.scheduledTime.date() > f.rangeEnd)
            continue;
        if (!f.tags.isEmpty()) {
            bool hasTag = false;
            for (const auto &t : f.tags) {
                if (ci.tags.contains(t)) { hasTag = true; break; }
            }
            if (!hasTag) continue;
        }
        result.append(ci);
    }
    return result;
}

// ── Statistics ─────────────────────────────────────────────────

int ContentPlanner::totalItems() const { return items_.size(); }

int ContentPlanner::scheduledCount() const {
    return static_cast<int>(std::count_if(items_.begin(), items_.end(),
        [](const ContentItem &ci) { return ci.status == PublishStatus::Scheduled; }));
}

int ContentPlanner::publishedCount() const {
    return static_cast<int>(std::count_if(items_.begin(), items_.end(),
        [](const ContentItem &ci) { return ci.status == PublishStatus::Published; }));
}

int ContentPlanner::draftCount() const {
    return static_cast<int>(std::count_if(items_.begin(), items_.end(),
        [](const ContentItem &ci) { return ci.status == PublishStatus::Draft; }));
}

// ── Persistence ────────────────────────────────────────────────

QJsonObject ContentPlanner::toJson() const {
    QJsonArray itemsArr;
    for (const auto &ci : items_)
        itemsArr.append(ci.toJson());

    QJsonArray campaignsArr;
    for (const auto &c : campaigns_)
        campaignsArr.append(c.toJson());

    QJsonArray analyticsArr;
    for (auto it = analytics_.begin(); it != analytics_.end(); ++it)
        analyticsArr.append(it.value().toJson());

    QJsonObject obj;
    obj[QStringLiteral("items")]      = itemsArr;
    obj[QStringLiteral("campaigns")]  = campaignsArr;
    obj[QStringLiteral("analytics")]  = analyticsArr;
    obj[QStringLiteral("nextItemId")]     = nextItemId_;
    obj[QStringLiteral("nextCampaignId")] = nextCampaignId_;
    return obj;
}

ContentPlanner *ContentPlanner::fromJson(const QJsonObject &obj,
                                          QObject *parent) {
    auto *planner = new ContentPlanner(parent);
    planner->nextItemId_     = obj[QStringLiteral("nextItemId")].toInt(1);
    planner->nextCampaignId_ = obj[QStringLiteral("nextCampaignId")].toInt(1);

    for (const auto &v : obj[QStringLiteral("items")].toArray())
        planner->items_.append(ContentItem::fromJson(v.toObject()));

    for (const auto &v : obj[QStringLiteral("campaigns")].toArray())
        planner->campaigns_.append(Campaign::fromJson(v.toObject()));

    for (const auto &v : obj[QStringLiteral("analytics")].toArray()) {
        auto a = ContentAnalytics::fromJson(v.toObject());
        planner->analytics_[a.contentItemId] = a;
    }
    return planner;
}

} // namespace laserapp
