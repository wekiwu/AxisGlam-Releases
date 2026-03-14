// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "team_workspace.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QUuid>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Role / permission helpers
// ═══════════════════════════════════════════════════════════════

static QString roleToString(TeamRole r) {
    switch (r) {
    case TeamRole::Owner:     return QStringLiteral("Owner");
    case TeamRole::Admin:     return QStringLiteral("Admin");
    case TeamRole::Editor:    return QStringLiteral("Editor");
    case TeamRole::Commenter: return QStringLiteral("Commenter");
    case TeamRole::Viewer:    return QStringLiteral("Viewer");
    }
    return QStringLiteral("Viewer");
}

static TeamRole roleFromString(const QString &s) {
    static const QHash<QString, TeamRole> map = {
        {QStringLiteral("Owner"),     TeamRole::Owner},
        {QStringLiteral("Admin"),     TeamRole::Admin},
        {QStringLiteral("Editor"),    TeamRole::Editor},
        {QStringLiteral("Commenter"), TeamRole::Commenter},
    };
    return map.value(s, TeamRole::Viewer);
}

int permissionsForRole(TeamRole role) {
    switch (role) {
    case TeamRole::Owner:
        return static_cast<int>(Permission::All);
    case TeamRole::Admin:
        return Permission::View | Permission::Comment | Permission::Edit |
               Permission::Create | Permission::Delete | Permission::Share |
               Permission::ManageMembers | Permission::Export;
    case TeamRole::Editor:
        return Permission::View | Permission::Comment | Permission::Edit |
               Permission::Create | Permission::Export;
    case TeamRole::Commenter:
        return Permission::View | Permission::Comment;
    case TeamRole::Viewer:
        return static_cast<int>(Permission::View);
    }
    return static_cast<int>(Permission::View);
}

// ═══════════════════════════════════════════════════════════════
//  Serialization helpers
// ═══════════════════════════════════════════════════════════════

QJsonObject TeamMember::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("userId")]      = userId;
    obj[QStringLiteral("displayName")] = displayName;
    obj[QStringLiteral("email")]       = email;
    obj[QStringLiteral("avatar")]      = avatarUrl;
    obj[QStringLiteral("role")]        = roleToString(role);
    obj[QStringLiteral("joinedAt")]    = joinedAt.toString(Qt::ISODate);
    obj[QStringLiteral("lastActive")]  = lastActiveAt.toString(Qt::ISODate);
    obj[QStringLiteral("invited")]     = invited;
    obj[QStringLiteral("suspended")]   = suspended;
    return obj;
}

TeamMember TeamMember::fromJson(const QJsonObject &obj) {
    TeamMember m;
    m.userId       = obj[QStringLiteral("userId")].toString();
    m.displayName  = obj[QStringLiteral("displayName")].toString();
    m.email        = obj[QStringLiteral("email")].toString();
    m.avatarUrl    = obj[QStringLiteral("avatar")].toString();
    m.role         = roleFromString(obj[QStringLiteral("role")].toString());
    m.joinedAt     = QDateTime::fromString(obj[QStringLiteral("joinedAt")].toString(), Qt::ISODate);
    m.lastActiveAt = QDateTime::fromString(obj[QStringLiteral("lastActive")].toString(), Qt::ISODate);
    m.invited      = obj[QStringLiteral("invited")].toBool();
    m.suspended    = obj[QStringLiteral("suspended")].toBool();
    return m;
}

bool TeamShareLink::isExpired() const {
    return expiresAt.isValid() && QDateTime::currentDateTime() > expiresAt;
}

bool TeamShareLink::isUsable() const {
    return active && !isExpired() && (maxUses <= 0 || useCount < maxUses);
}

QJsonObject TeamShareLink::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("token")]     = token;
    obj[QStringLiteral("role")]      = roleToString(role);
    obj[QStringLiteral("createdAt")] = createdAt.toString(Qt::ISODate);
    obj[QStringLiteral("expiresAt")] = expiresAt.toString(Qt::ISODate);
    obj[QStringLiteral("maxUses")]   = maxUses;
    obj[QStringLiteral("useCount")]  = useCount;
    obj[QStringLiteral("active")]    = active;
    obj[QStringLiteral("createdBy")] = createdBy;
    return obj;
}

TeamShareLink TeamShareLink::fromJson(const QJsonObject &obj) {
    TeamShareLink sl;
    sl.token     = obj[QStringLiteral("token")].toString();
    sl.role      = roleFromString(obj[QStringLiteral("role")].toString());
    sl.createdAt = QDateTime::fromString(obj[QStringLiteral("createdAt")].toString(), Qt::ISODate);
    sl.expiresAt = QDateTime::fromString(obj[QStringLiteral("expiresAt")].toString(), Qt::ISODate);
    sl.maxUses   = obj[QStringLiteral("maxUses")].toInt();
    sl.useCount  = obj[QStringLiteral("useCount")].toInt();
    sl.active    = obj[QStringLiteral("active")].toBool(true);
    sl.createdBy = obj[QStringLiteral("createdBy")].toString();
    return sl;
}

QJsonObject TeamFolder::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]          = id;
    obj[QStringLiteral("name")]        = name;
    obj[QStringLiteral("parentId")]    = parentId;
    obj[QStringLiteral("ownerId")]     = ownerId;
    obj[QStringLiteral("color")]       = color.name();
    obj[QStringLiteral("description")] = description;
    obj[QStringLiteral("designs")]     = QJsonArray::fromStringList(designFilePaths);
    obj[QStringLiteral("createdAt")]   = createdAt.toString(Qt::ISODate);
    obj[QStringLiteral("modifiedAt")]  = modifiedAt.toString(Qt::ISODate);
    obj[QStringLiteral("starred")]     = starred;
    obj[QStringLiteral("archived")]    = archived;
    return obj;
}

TeamFolder TeamFolder::fromJson(const QJsonObject &obj) {
    TeamFolder f;
    f.id          = obj[QStringLiteral("id")].toInt(-1);
    f.name        = obj[QStringLiteral("name")].toString();
    f.parentId    = obj[QStringLiteral("parentId")].toInt(-1);
    f.ownerId     = obj[QStringLiteral("ownerId")].toString();
    f.color       = QColor(obj[QStringLiteral("color")].toString());
    f.description = obj[QStringLiteral("description")].toString();
    f.createdAt   = QDateTime::fromString(obj[QStringLiteral("createdAt")].toString(), Qt::ISODate);
    f.modifiedAt  = QDateTime::fromString(obj[QStringLiteral("modifiedAt")].toString(), Qt::ISODate);
    f.starred     = obj[QStringLiteral("starred")].toBool();
    f.archived    = obj[QStringLiteral("archived")].toBool();
    for (const auto &v : obj[QStringLiteral("designs")].toArray())
        f.designFilePaths.append(v.toString());
    return f;
}

QJsonObject TeamActivityEntry::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]         = id;
    obj[QStringLiteral("userId")]     = userId;
    obj[QStringLiteral("action")]     = action;
    obj[QStringLiteral("targetType")] = targetType;
    obj[QStringLiteral("targetId")]   = targetId;
    obj[QStringLiteral("details")]    = details;
    obj[QStringLiteral("timestamp")]  = timestamp.toString(Qt::ISODate);
    return obj;
}

TeamActivityEntry TeamActivityEntry::fromJson(const QJsonObject &obj) {
    TeamActivityEntry e;
    e.id         = obj[QStringLiteral("id")].toInt(-1);
    e.userId     = obj[QStringLiteral("userId")].toString();
    e.action     = obj[QStringLiteral("action")].toString();
    e.targetType = obj[QStringLiteral("targetType")].toString();
    e.targetId   = obj[QStringLiteral("targetId")].toString();
    e.details    = obj[QStringLiteral("details")].toString();
    e.timestamp  = QDateTime::fromString(obj[QStringLiteral("timestamp")].toString(), Qt::ISODate);
    return e;
}

QJsonObject WorkspaceSettings::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("name")]           = name;
    obj[QStringLiteral("description")]    = description;
    obj[QStringLiteral("brandColors")]    = QJsonArray::fromStringList(brandColorHexes);
    obj[QStringLiteral("brandFonts")]     = QJsonArray::fromStringList(brandFontFamilies);
    obj[QStringLiteral("logo")]           = logoPath;
    obj[QStringLiteral("requireApproval")]= requireApproval;
    obj[QStringLiteral("watermark")]      = watermarkEnabled;
    obj[QStringLiteral("storageMB")]      = storageQuotaMB;
    return obj;
}

WorkspaceSettings WorkspaceSettings::fromJson(const QJsonObject &obj) {
    WorkspaceSettings s;
    s.name             = obj[QStringLiteral("name")].toString();
    s.description      = obj[QStringLiteral("description")].toString();
    s.logoPath         = obj[QStringLiteral("logo")].toString();
    s.requireApproval  = obj[QStringLiteral("requireApproval")].toBool();
    s.watermarkEnabled = obj[QStringLiteral("watermark")].toBool();
    s.storageQuotaMB   = obj[QStringLiteral("storageMB")].toInt(5120);
    for (const auto &v : obj[QStringLiteral("brandColors")].toArray())
        s.brandColorHexes.append(v.toString());
    for (const auto &v : obj[QStringLiteral("brandFonts")].toArray())
        s.brandFontFamilies.append(v.toString());
    return s;
}

// ═══════════════════════════════════════════════════════════════
//  TeamWorkspace implementation
// ═══════════════════════════════════════════════════════════════

TeamWorkspace::TeamWorkspace(QObject *parent) : QObject(parent) {}
TeamWorkspace::~TeamWorkspace() = default;

int TeamWorkspace::nextFolderId() { return nextFolderId_++; }
int TeamWorkspace::nextActivityId() { return nextActivityId_++; }

// ── Settings ──────────────────────────────────────────────────

WorkspaceSettings TeamWorkspace::settings() const { return settings_; }

void TeamWorkspace::setSettings(const WorkspaceSettings &s) {
    settings_ = s;
    emit settingsChanged();
}

// ── Members ───────────────────────────────────────────────────

bool TeamWorkspace::addMember(const TeamMember &member) {
    if (isMember(member.userId))
        return false;
    TeamMember m = member;
    if (!m.joinedAt.isValid())
        m.joinedAt = QDateTime::currentDateTime();
    members_.append(m);
    emit memberAdded(m.userId);
    return true;
}

bool TeamWorkspace::removeMember(const QString &userId) {
    for (int i = 0; i < members_.size(); ++i) {
        if (members_[i].userId == userId) {
            members_.removeAt(i);
            emit memberRemoved(userId);
            return true;
        }
    }
    return false;
}

bool TeamWorkspace::updateMember(const TeamMember &member) {
    for (int i = 0; i < members_.size(); ++i) {
        if (members_[i].userId == member.userId) {
            members_[i] = member;
            return true;
        }
    }
    return false;
}

bool TeamWorkspace::setMemberRole(const QString &userId, TeamRole role) {
    if (auto *m = this->member(userId)) {
        m->role = role;
        emit memberRoleChanged(userId, static_cast<int>(role));
        return true;
    }
    return false;
}

bool TeamWorkspace::suspendMember(const QString &userId) {
    if (auto *m = member(userId)) {
        m->suspended = true;
        return true;
    }
    return false;
}

bool TeamWorkspace::reactivateMember(const QString &userId) {
    if (auto *m = member(userId)) {
        m->suspended = false;
        return true;
    }
    return false;
}

TeamMember *TeamWorkspace::member(const QString &userId) {
    for (auto &m : members_)
        if (m.userId == userId) return &m;
    return nullptr;
}

const TeamMember *TeamWorkspace::member(const QString &userId) const {
    for (const auto &m : members_)
        if (m.userId == userId) return &m;
    return nullptr;
}

QVector<TeamMember> TeamWorkspace::allMembers() const { return members_; }

QVector<TeamMember> TeamWorkspace::membersByRole(TeamRole role) const {
    QVector<TeamMember> result;
    for (const auto &m : members_)
        if (m.role == role)
            result.append(m);
    return result;
}

QVector<TeamMember> TeamWorkspace::pendingInvitations() const {
    QVector<TeamMember> result;
    for (const auto &m : members_)
        if (m.invited)
            result.append(m);
    return result;
}

int TeamWorkspace::memberCount() const { return members_.size(); }

bool TeamWorkspace::hasPermission(const QString &userId,
                                   Permission perm) const {
    const auto *m = member(userId);
    if (!m || m->suspended) return false;
    const int perms = permissionsForRole(m->role);
    return (perms & static_cast<int>(perm)) != 0;
}

bool TeamWorkspace::isMember(const QString &userId) const {
    return member(userId) != nullptr;
}

// ── Folders ───────────────────────────────────────────────────

int TeamWorkspace::createFolder(const QString &name, int parentId,
                                 const QString &ownerId) {
    TeamFolder f;
    f.id = nextFolderId();
    f.name = name;
    f.parentId = parentId;
    f.ownerId = ownerId;
    f.createdAt = QDateTime::currentDateTime();
    f.modifiedAt = f.createdAt;
    folders_.append(f);
    emit folderCreated(f.id);
    return f.id;
}

bool TeamWorkspace::deleteFolder(int folderId) {
    // Also delete all child folders recursively
    QVector<int> toDelete;
    toDelete.append(folderId);
    // BFS to collect children
    for (int i = 0; i < toDelete.size(); ++i) {
        for (const auto &fl : folders_) {
            if (fl.parentId == toDelete[i] && !toDelete.contains(fl.id))
                toDelete.append(fl.id);
        }
    }
    bool any = false;
    for (int delId : toDelete) {
        for (int i = 0; i < folders_.size(); ++i) {
            if (folders_[i].id == delId) {
                folders_.removeAt(i);
                emit folderDeleted(delId);
                any = true;
                break;
            }
        }
    }
    return any;
}

bool TeamWorkspace::renameFolder(int folderId, const QString &newName) {
    if (auto *f = folder(folderId)) {
        f->name = newName;
        f->modifiedAt = QDateTime::currentDateTime();
        return true;
    }
    return false;
}

bool TeamWorkspace::moveFolder(int folderId, int newParentId) {
    // Prevent circular references
    int check = newParentId;
    while (check != -1) {
        if (check == folderId)
            return false; // Would create a cycle
        const auto *parent = folder(check);
        check = parent ? parent->parentId : -1;
    }
    if (auto *f = folder(folderId)) {
        f->parentId = newParentId;
        f->modifiedAt = QDateTime::currentDateTime();
        return true;
    }
    return false;
}

bool TeamWorkspace::addDesignToFolder(int folderId,
                                       const QString &designPath) {
    if (auto *f = folder(folderId)) {
        if (!f->designFilePaths.contains(designPath)) {
            f->designFilePaths.append(designPath);
            f->modifiedAt = QDateTime::currentDateTime();
        }
        return true;
    }
    return false;
}

bool TeamWorkspace::removeDesignFromFolder(int folderId,
                                            const QString &designPath) {
    if (auto *f = folder(folderId)) {
        f->designFilePaths.removeAll(designPath);
        f->modifiedAt = QDateTime::currentDateTime();
        return true;
    }
    return false;
}

TeamFolder *TeamWorkspace::folder(int folderId) {
    for (auto &f : folders_)
        if (f.id == folderId) return &f;
    return nullptr;
}

const TeamFolder *TeamWorkspace::folder(int folderId) const {
    for (const auto &f : folders_)
        if (f.id == folderId) return &f;
    return nullptr;
}

QVector<TeamFolder> TeamWorkspace::rootFolders() const {
    QVector<TeamFolder> result;
    for (const auto &f : folders_)
        if (f.parentId == -1 && !f.archived)
            result.append(f);
    return result;
}

QVector<TeamFolder> TeamWorkspace::childFolders(int parentId) const {
    QVector<TeamFolder> result;
    for (const auto &f : folders_)
        if (f.parentId == parentId && !f.archived)
            result.append(f);
    return result;
}

QVector<TeamFolder> TeamWorkspace::allFolders() const { return folders_; }

QVector<TeamFolder> TeamWorkspace::starredFolders() const {
    QVector<TeamFolder> result;
    for (const auto &f : folders_)
        if (f.starred)
            result.append(f);
    return result;
}

bool TeamWorkspace::starFolder(int folderId, bool starred) {
    if (auto *f = folder(folderId)) { f->starred = starred; return true; }
    return false;
}

bool TeamWorkspace::archiveFolder(int folderId, bool archived) {
    if (auto *f = folder(folderId)) {
        f->archived = archived;
        f->modifiedAt = QDateTime::currentDateTime();
        return true;
    }
    return false;
}

// ── Sharing ───────────────────────────────────────────────────

TeamShareLink TeamWorkspace::createShareLink(TeamRole role,
                                          const QDateTime &expiresAt,
                                          int maxUses,
                                          const QString &creatorId) {
    TeamShareLink sl;
    sl.token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    sl.role = role;
    sl.createdAt = QDateTime::currentDateTime();
    sl.expiresAt = expiresAt;
    sl.maxUses = maxUses;
    sl.createdBy = creatorId;
    shareLinks_.append(sl);
    emit shareLinkCreated(sl.token);
    return sl;
}

bool TeamWorkspace::revokeShareLink(const QString &token) {
    for (auto &sl : shareLinks_) {
        if (sl.token == token) {
            sl.active = false;
            emit shareLinkRevoked(token);
            return true;
        }
    }
    return false;
}

QVector<TeamShareLink> TeamWorkspace::activeShareLinks() const {
    QVector<TeamShareLink> result;
    for (const auto &sl : shareLinks_)
        if (sl.isUsable())
            result.append(sl);
    return result;
}

TeamShareLink *TeamWorkspace::shareLink(const QString &token) {
    for (auto &sl : shareLinks_)
        if (sl.token == token) return &sl;
    return nullptr;
}

bool TeamWorkspace::useShareLink(const QString &token) {
    if (auto *sl = shareLink(token)) {
        if (!sl->isUsable()) return false;
        sl->useCount++;
        return true;
    }
    return false;
}

// ── Activity log ──────────────────────────────────────────────

void TeamWorkspace::logActivity(const QString &userId, const QString &action,
                                 const QString &targetType,
                                 const QString &targetId,
                                 const QString &details) {
    TeamActivityEntry e;
    e.id = nextActivityId();
    e.userId = userId;
    e.action = action;
    e.targetType = targetType;
    e.targetId = targetId;
    e.details = details;
    e.timestamp = QDateTime::currentDateTime();
    activityLog_.append(e);
    emit activityLogged(e.id);
}

QVector<TeamActivityEntry> TeamWorkspace::recentActivity(int limit) const {
    const int count = qMin(limit, activityLog_.size());
    QVector<TeamActivityEntry> result;
    result.reserve(count);
    for (int i = activityLog_.size() - count; i < activityLog_.size(); ++i)
        result.append(activityLog_[i]);
    // Reverse so newest first
    std::reverse(result.begin(), result.end());
    return result;
}

QVector<TeamActivityEntry> TeamWorkspace::activityForUser(const QString &userId,
                                                       int limit) const {
    QVector<TeamActivityEntry> result;
    for (int i = activityLog_.size() - 1; i >= 0 && result.size() < limit; --i) {
        if (activityLog_[i].userId == userId)
            result.append(activityLog_[i]);
    }
    return result;
}

// ── Storage ───────────────────────────────────────────────────

qint64 TeamWorkspace::usedStorageBytes() const {
    qint64 total = 0;
    for (const auto &f : folders_) {
        for (const auto &path : f.designFilePaths) {
            QFileInfo fi(path);
            if (fi.exists())
                total += fi.size();
        }
    }
    return total;
}

int TeamWorkspace::usedStorageMB() const {
    return static_cast<int>(usedStorageBytes() / (1024 * 1024));
}

int TeamWorkspace::storageQuotaMB() const {
    return settings_.storageQuotaMB;
}

double TeamWorkspace::storageUsagePercent() const {
    if (settings_.storageQuotaMB <= 0) return 0.0;
    return (static_cast<double>(usedStorageMB()) / settings_.storageQuotaMB) * 100.0;
}

// ── Persistence ───────────────────────────────────────────────

QJsonObject TeamWorkspace::toJson() const {
    QJsonArray membersArr;
    for (const auto &m : members_) membersArr.append(m.toJson());

    QJsonArray foldersArr;
    for (const auto &f : folders_) foldersArr.append(f.toJson());

    QJsonArray linksArr;
    for (const auto &sl : shareLinks_) linksArr.append(sl.toJson());

    QJsonArray actArr;
    for (const auto &a : activityLog_) actArr.append(a.toJson());

    QJsonObject obj;
    obj[QStringLiteral("settings")]   = settings_.toJson();
    obj[QStringLiteral("members")]    = membersArr;
    obj[QStringLiteral("folders")]    = foldersArr;
    obj[QStringLiteral("shareLinks")] = linksArr;
    obj[QStringLiteral("activity")]   = actArr;
    obj[QStringLiteral("nextFolderId")]   = nextFolderId_;
    obj[QStringLiteral("nextActivityId")] = nextActivityId_;
    return obj;
}

TeamWorkspace *TeamWorkspace::fromJson(const QJsonObject &obj,
                                        QObject *parent) {
    auto *ws = new TeamWorkspace(parent);
    ws->settings_ = WorkspaceSettings::fromJson(
        obj[QStringLiteral("settings")].toObject());
    ws->nextFolderId_   = obj[QStringLiteral("nextFolderId")].toInt(1);
    ws->nextActivityId_ = obj[QStringLiteral("nextActivityId")].toInt(1);

    for (const auto &v : obj[QStringLiteral("members")].toArray())
        ws->members_.append(TeamMember::fromJson(v.toObject()));
    for (const auto &v : obj[QStringLiteral("folders")].toArray())
        ws->folders_.append(TeamFolder::fromJson(v.toObject()));
    for (const auto &v : obj[QStringLiteral("shareLinks")].toArray())
        ws->shareLinks_.append(TeamShareLink::fromJson(v.toObject()));
    for (const auto &v : obj[QStringLiteral("activity")].toArray())
        ws->activityLog_.append(TeamActivityEntry::fromJson(v.toObject()));

    return ws;
}

} // namespace laserapp
