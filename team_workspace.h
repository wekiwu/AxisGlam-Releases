// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Team Workspace — folders, RBAC, sharing, activity
//    (Canva Teams / Onshape Teams parity)
// ═══════════════════════════════════════════════════════════════

/// Role in a workspace / folder.
enum class TeamRole {
    Owner,      ///< Full control, can delete workspace, manage billing
    Admin,      ///< Can manage members, create/delete folders
    Editor,     ///< Can create/edit designs, cannot manage members
    Commenter,  ///< Can view and comment, no edits
    Viewer      ///< Read-only access
};

/// Permission flags for fine-grained access.
enum class Permission : int {
    None          = 0,
    View          = 1 << 0,
    Comment       = 1 << 1,
    Edit          = 1 << 2,
    Create        = 1 << 3,
    Delete        = 1 << 4,
    Share         = 1 << 5,
    ManageMembers = 1 << 6,
    ManageSettings= 1 << 7,
    Export        = 1 << 8,
    All           = 0x1FF
};

inline int operator|(Permission a, Permission b) {
    return static_cast<int>(a) | static_cast<int>(b);
}
inline int operator|(int a, Permission b) {
    return a | static_cast<int>(b);
}

/// Get default permissions for a role.
int permissionsForRole(TeamRole role);

/// A team member.
struct TeamMember {
    QString   userId;
    QString   displayName;
    QString   email;
    QString   avatarUrl;
    TeamRole  role = TeamRole::Viewer;
    QDateTime joinedAt;
    QDateTime lastActiveAt;
    bool      invited = false;   ///< Pending invitation
    bool      suspended = false;

    QJsonObject toJson() const;
    static TeamMember fromJson(const QJsonObject &obj);
};

/// A shared link for external access.
struct TeamShareLink {
    QString   token;        ///< Unique URL token
    TeamRole  role = TeamRole::Viewer;
    QDateTime createdAt;
    QDateTime expiresAt;    ///< Null = never expires
    int       maxUses = 0;  ///< 0 = unlimited
    int       useCount = 0;
    bool      active = true;
    QString   createdBy;    ///< userId of creator

    bool isExpired() const;
    bool isUsable() const;

    QJsonObject toJson() const;
    static TeamShareLink fromJson(const QJsonObject &obj);
};

/// A folder in the workspace hierarchy.
struct TeamFolder {
    int       id = -1;
    QString   name;
    int       parentId = -1;    ///< -1 = root level
    QString   ownerId;          ///< userId who created it
    QColor    color;
    QString   description;
    QStringList designFilePaths; ///< Designs in this folder
    QDateTime createdAt;
    QDateTime modifiedAt;
    bool      starred = false;
    bool      archived = false;

    QJsonObject toJson() const;
    static TeamFolder fromJson(const QJsonObject &obj);
};

/// Activity log entry.
struct TeamActivityEntry {
    int       id = -1;
    QString   userId;
    QString   action;       ///< "created", "edited", "shared", "commented", etc.
    QString   targetType;   ///< "design", "folder", "member", "workspace"
    QString   targetId;
    QString   details;
    QDateTime timestamp;

    QJsonObject toJson() const;
    static TeamActivityEntry fromJson(const QJsonObject &obj);
};

/// Workspace-level settings.
struct WorkspaceSettings {
    QString name;
    QString description;
    QStringList brandColorHexes;   ///< Brand kit colors
    QStringList brandFontFamilies; ///< Brand kit fonts
    QString     logoPath;
    bool        requireApproval = false; ///< Designs need approval before publish
    bool        watermarkEnabled = false;
    int         storageQuotaMB = 5120;   ///< 5 GB default

    QJsonObject toJson() const;
    static WorkspaceSettings fromJson(const QJsonObject &obj);
};

/// The team workspace manager.
class TeamWorkspace : public QObject {
    Q_OBJECT
public:
    explicit TeamWorkspace(QObject *parent = nullptr);
    ~TeamWorkspace() override;

    // ── Workspace settings ────────────────────────────────────
    WorkspaceSettings settings() const;
    void setSettings(const WorkspaceSettings &s);

    // ── Members ───────────────────────────────────────────────
    bool addMember(const TeamMember &member);
    bool removeMember(const QString &userId);
    bool updateMember(const TeamMember &member);
    bool setMemberRole(const QString &userId, TeamRole role);
    bool suspendMember(const QString &userId);
    bool reactivateMember(const QString &userId);
    TeamMember *member(const QString &userId);
    const TeamMember *member(const QString &userId) const;
    QVector<TeamMember> allMembers() const;
    QVector<TeamMember> membersByRole(TeamRole role) const;
    QVector<TeamMember> pendingInvitations() const;
    int memberCount() const;
    bool hasPermission(const QString &userId, Permission perm) const;
    bool isMember(const QString &userId) const;

    // ── Folders ───────────────────────────────────────────────
    int  createFolder(const QString &name, int parentId = -1,
                      const QString &ownerId = {});
    bool deleteFolder(int folderId);
    bool renameFolder(int folderId, const QString &newName);
    bool moveFolder(int folderId, int newParentId);
    bool addDesignToFolder(int folderId, const QString &designPath);
    bool removeDesignFromFolder(int folderId, const QString &designPath);
    TeamFolder *folder(int folderId);
    const TeamFolder *folder(int folderId) const;
    QVector<TeamFolder> rootFolders() const;
    QVector<TeamFolder> childFolders(int parentId) const;
    QVector<TeamFolder> allFolders() const;
    QVector<TeamFolder> starredFolders() const;
    bool starFolder(int folderId, bool starred = true);
    bool archiveFolder(int folderId, bool archived = true);

    // ── Sharing ───────────────────────────────────────────────
    TeamShareLink createShareLink(TeamRole role,
                               const QDateTime &expiresAt = {},
                               int maxUses = 0,
                               const QString &creatorId = {});
    bool revokeShareLink(const QString &token);
    QVector<TeamShareLink> activeShareLinks() const;
    TeamShareLink *shareLink(const QString &token);
    bool useShareLink(const QString &token);

    // ── Activity log ──────────────────────────────────────────
    void logActivity(const QString &userId, const QString &action,
                     const QString &targetType, const QString &targetId,
                     const QString &details = {});
    QVector<TeamActivityEntry> recentActivity(int limit = 50) const;
    QVector<TeamActivityEntry> activityForUser(const QString &userId,
                                           int limit = 50) const;

    // ── Storage ───────────────────────────────────────────────
    qint64 usedStorageBytes() const;
    int    usedStorageMB() const;
    int    storageQuotaMB() const;
    double storageUsagePercent() const;

    // ── Persistence ───────────────────────────────────────────
    QJsonObject toJson() const;
    static TeamWorkspace *fromJson(const QJsonObject &obj,
                                    QObject *parent = nullptr);

signals:
    void memberAdded(const QString &userId);
    void memberRemoved(const QString &userId);
    void memberRoleChanged(const QString &userId, int newRole);
    void folderCreated(int folderId);
    void folderDeleted(int folderId);
    void shareLinkCreated(const QString &token);
    void shareLinkRevoked(const QString &token);
    void settingsChanged();
    void activityLogged(int entryId);

private:
    int nextFolderId();
    int nextActivityId();

    WorkspaceSettings settings_;
    QVector<TeamMember>    members_;
    QVector<TeamFolder>    folders_;
    QVector<TeamShareLink>     shareLinks_;
    QVector<TeamActivityEntry> activityLog_;
    int nextFolderId_   = 1;
    int nextActivityId_ = 1;
};

} // namespace laserapp
