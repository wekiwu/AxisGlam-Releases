// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Version Manager — Git-like document version control
//    (Onshape version/branch parity)
// ═══════════════════════════════════════════════════════════════

/// A single version snapshot.
struct VersionSnapshot {
    QString commitId;         ///< SHA-256 of content hash
    QString parentId;         ///< Parent commit ID (empty for root)
    QString branchName;       ///< Branch this commit belongs to
    QString author;
    QString message;          ///< Commit message
    QDateTime timestamp;
    QJsonObject documentData; ///< Serialized SvgDocument state
    QString tag;              ///< Optional release tag (e.g., "v1.0")

    QJsonObject toJson() const;
    static VersionSnapshot fromJson(const QJsonObject &obj);
};

/// A branch head reference.
struct BranchRef {
    QString name;
    QString headCommitId;     ///< Points to latest commit on this branch
    QString description;
    QDateTime createdAt;
    bool isDefault = false;

    QJsonObject toJson() const;
    static BranchRef fromJson(const QJsonObject &obj);
};

/// Merge conflict for a single field or shape.
struct MergeConflict {
    enum ConflictType { ShapeModified, ShapeDeleted, ShapeAdded, PropertyChanged };
    ConflictType type;
    int    shapeIndex = -1;
    QString fieldName;
    QJsonValue baseValue;    ///< Value in common ancestor
    QJsonValue oursValue;    ///< Value in target branch
    QJsonValue theirsValue;  ///< Value in source branch
    bool   resolved = false;
    enum Resolution { UseOurs, UseTheirs, UseBase, Custom };
    Resolution resolution = UseOurs;
    QJsonValue customValue;

    QJsonObject toJson() const;
    static MergeConflict fromJson(const QJsonObject &obj);
};

/// Result of a merge operation.
struct MergeResult {
    bool success = false;
    QString mergeCommitId;
    QVector<MergeConflict> conflicts;
    QJsonObject mergedDocument;
    QString error;

    bool hasConflicts() const { return !conflicts.isEmpty(); }
    int unresolvedCount() const;
};

/// Diff between two versions.
struct VersionDiff {
    struct ShapeChange {
        enum ChangeType { Added, Removed, Modified };
        ChangeType type;
        int shapeIndex;
        QJsonObject oldState;  ///< Empty for Added
        QJsonObject newState;  ///< Empty for Removed
    };

    QString fromCommitId;
    QString toCommitId;
    QVector<ShapeChange> shapeChanges;
    QVector<QPair<QString, QPair<QJsonValue, QJsonValue>>> propertyChanges;
    int totalAdditions    = 0;
    int totalDeletions    = 0;
    int totalModifications = 0;
};

/// The full version control system for documents.
class VersionManager : public QObject {
    Q_OBJECT
public:
    explicit VersionManager(QObject *parent = nullptr);
    ~VersionManager() override;

    // ── Commit operations ──────────────────────────────────────
    QString commit(const QJsonObject &documentData,
                   const QString &author, const QString &message);
    const VersionSnapshot *snapshot(const QString &commitId) const;
    QVector<VersionSnapshot> log(int maxCount = 50) const;
    QVector<VersionSnapshot> logForBranch(const QString &branch,
                                          int maxCount = 50) const;

    /// Revert to a specific commit (creates a new commit).
    QString revertTo(const QString &commitId, const QString &author);

    /// Cherry-pick a commit onto current branch.
    QString cherryPick(const QString &commitId, const QString &author);

    // ── Branch operations ──────────────────────────────────────
    bool createBranch(const QString &name, const QString &description = {});
    bool deleteBranch(const QString &name);
    bool switchBranch(const QString &name);
    bool renameBranch(const QString &oldName, const QString &newName);
    QString currentBranch() const;
    QVector<BranchRef> allBranches() const;
    const BranchRef *branch(const QString &name) const;

    // ── Merge ──────────────────────────────────────────────────
    MergeResult merge(const QString &sourceBranch, const QString &author,
                      const QString &message = {});
    MergeResult previewMerge(const QString &sourceBranch) const;

    /// Resolve a conflict in a pending merge.
    bool resolveConflict(int conflictIndex,
                         MergeConflict::Resolution resolution,
                         const QJsonValue &customValue = {});

    // ── Diff ───────────────────────────────────────────────────
    VersionDiff diff(const QString &fromCommitId,
                     const QString &toCommitId) const;
    VersionDiff diffWorkingCopy(const QJsonObject &currentDoc) const;

    // ── Tags ───────────────────────────────────────────────────
    bool addTag(const QString &commitId, const QString &tag);
    bool removeTag(const QString &tag);
    const VersionSnapshot *findByTag(const QString &tag) const;

    // ── Stash (temporary work-in-progress save) ────────────────
    bool stash(const QJsonObject &documentData, const QString &message = {});
    QJsonObject popStash();
    QVector<QPair<QString, QJsonObject>> listStashes() const;
    bool dropStash(int index);

    // ── Statistics ─────────────────────────────────────────────
    int  commitCount() const;
    int  branchCount() const;
    QDateTime lastCommitTime() const;

    // ── Persistence ────────────────────────────────────────────
    QJsonObject toJson() const;
    static VersionManager *fromJson(const QJsonObject &obj,
                                     QObject *parent = nullptr);

signals:
    void committed(const QString &commitId);
    void branchCreated(const QString &name);
    void branchDeleted(const QString &name);
    void branchSwitched(const QString &name);
    void merged(const QString &source, const QString &target, bool success);
    void tagged(const QString &commitId, const QString &tag);
    void conflictsDetected(int count);

private:
    static QString computeHash(const QJsonObject &data);
    QJsonObject findCommonAncestor(const QString &commitA,
                                    const QString &commitB) const;
    QJsonObject threeWayMerge(const QJsonObject &base,
                               const QJsonObject &ours,
                               const QJsonObject &theirs,
                               QVector<MergeConflict> &conflicts) const;

    QHash<QString, VersionSnapshot> commits_;
    QHash<QString, BranchRef>       branches_;
    QString currentBranch_;
    QVector<QPair<QString, QJsonObject>> stashes_;
    MergeResult pendingMerge_;
};

} // namespace laserapp
