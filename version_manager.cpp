// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "version_manager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject VersionSnapshot::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")]     = commitId;
    o[QStringLiteral("parent")] = parentId;
    o[QStringLiteral("branch")] = branchName;
    o[QStringLiteral("author")] = author;
    o[QStringLiteral("msg")]    = message;
    o[QStringLiteral("ts")]     = timestamp.toString(Qt::ISODate);
    o[QStringLiteral("data")]   = documentData;
    if (!tag.isEmpty())
        o[QStringLiteral("tag")] = tag;
    return o;
}

VersionSnapshot VersionSnapshot::fromJson(const QJsonObject &obj)
{
    VersionSnapshot s;
    s.commitId     = obj[QStringLiteral("id")].toString();
    s.parentId     = obj[QStringLiteral("parent")].toString();
    s.branchName   = obj[QStringLiteral("branch")].toString();
    s.author       = obj[QStringLiteral("author")].toString();
    s.message      = obj[QStringLiteral("msg")].toString();
    s.timestamp    = QDateTime::fromString(obj[QStringLiteral("ts")].toString(), Qt::ISODate);
    s.documentData = obj[QStringLiteral("data")].toObject();
    s.tag          = obj[QStringLiteral("tag")].toString();
    return s;
}

QJsonObject BranchRef::toJson() const
{
    return QJsonObject{
        {QStringLiteral("name"), name},
        {QStringLiteral("head"), headCommitId},
        {QStringLiteral("desc"), description},
        {QStringLiteral("created"), createdAt.toString(Qt::ISODate)},
        {QStringLiteral("default"), isDefault}
    };
}

BranchRef BranchRef::fromJson(const QJsonObject &obj)
{
    BranchRef b;
    b.name           = obj[QStringLiteral("name")].toString();
    b.headCommitId   = obj[QStringLiteral("head")].toString();
    b.description    = obj[QStringLiteral("desc")].toString();
    b.createdAt      = QDateTime::fromString(obj[QStringLiteral("created")].toString(), Qt::ISODate);
    b.isDefault      = obj[QStringLiteral("default")].toBool();
    return b;
}

QJsonObject MergeConflict::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("type")]   = static_cast<int>(type);
    o[QStringLiteral("shape")]  = shapeIndex;
    o[QStringLiteral("field")]  = fieldName;
    o[QStringLiteral("base")]   = baseValue;
    o[QStringLiteral("ours")]   = oursValue;
    o[QStringLiteral("theirs")] = theirsValue;
    o[QStringLiteral("resolved")] = resolved;
    o[QStringLiteral("res")]    = static_cast<int>(resolution);
    return o;
}

MergeConflict MergeConflict::fromJson(const QJsonObject &obj)
{
    MergeConflict c;
    c.type       = static_cast<MergeConflict::ConflictType>(obj[QStringLiteral("type")].toInt());
    c.shapeIndex = obj[QStringLiteral("shape")].toInt(-1);
    c.fieldName  = obj[QStringLiteral("field")].toString();
    c.baseValue  = obj[QStringLiteral("base")];
    c.oursValue  = obj[QStringLiteral("ours")];
    c.theirsValue = obj[QStringLiteral("theirs")];
    c.resolved   = obj[QStringLiteral("resolved")].toBool();
    c.resolution = static_cast<MergeConflict::Resolution>(obj[QStringLiteral("res")].toInt());
    return c;
}

int MergeResult::unresolvedCount() const
{
    int count = 0;
    for (const auto &c : conflicts)
        if (!c.resolved) ++count;
    return count;
}

// ═══════════════════════════════════════════════════════════════
//  VersionManager
// ═══════════════════════════════════════════════════════════════

VersionManager::VersionManager(QObject *parent)
    : QObject(parent)
    , currentBranch_(QStringLiteral("main"))
{
    BranchRef main;
    main.name      = QStringLiteral("main");
    main.createdAt = QDateTime::currentDateTimeUtc();
    main.isDefault = true;
    branches_[main.name] = main;
}

VersionManager::~VersionManager() = default;

QString VersionManager::computeHash(const QJsonObject &data)
{
    QByteArray json = QJsonDocument(data).toJson(QJsonDocument::Compact);
    QByteArray timestamp = QByteArray::number(QDateTime::currentMSecsSinceEpoch());
    return QString::fromLatin1(
        QCryptographicHash::hash(json + timestamp, QCryptographicHash::Sha256).toHex().left(16));
}

// ── Commit ─────────────────────────────────────────────────────

QString VersionManager::commit(const QJsonObject &documentData,
                                const QString &author, const QString &message)
{
    VersionSnapshot snap;
    snap.commitId     = computeHash(documentData);
    snap.branchName   = currentBranch_;
    snap.author       = author;
    snap.message      = message;
    snap.timestamp    = QDateTime::currentDateTimeUtc();
    snap.documentData = documentData;

    auto brIt = branches_.find(currentBranch_);
    if (brIt != branches_.end()) {
        snap.parentId = brIt->headCommitId;
        brIt->headCommitId = snap.commitId;
    }

    commits_[snap.commitId] = snap;
    emit committed(snap.commitId);
    return snap.commitId;
}

const VersionSnapshot *VersionManager::snapshot(const QString &commitId) const
{
    auto it = commits_.constFind(commitId);
    return (it != commits_.constEnd()) ? &it.value() : nullptr;
}

QVector<VersionSnapshot> VersionManager::log(int maxCount) const
{
    QVector<VersionSnapshot> result;
    result.reserve(commits_.size());
    for (const auto &s : commits_) result.append(s);
    std::sort(result.begin(), result.end(),
              [](const VersionSnapshot &a, const VersionSnapshot &b) {
                  return a.timestamp > b.timestamp;
              });
    if (maxCount > 0 && result.size() > maxCount)
        result.resize(maxCount);
    return result;
}

QVector<VersionSnapshot> VersionManager::logForBranch(const QString &branch,
                                                       int maxCount) const
{
    QVector<VersionSnapshot> result;
    for (const auto &s : commits_)
        if (s.branchName == branch) result.append(s);
    std::sort(result.begin(), result.end(),
              [](const VersionSnapshot &a, const VersionSnapshot &b) {
                  return a.timestamp > b.timestamp;
              });
    if (maxCount > 0 && result.size() > maxCount)
        result.resize(maxCount);
    return result;
}

QString VersionManager::revertTo(const QString &commitId, const QString &author)
{
    auto it = commits_.constFind(commitId);
    if (it == commits_.constEnd()) return {};
    return commit(it->documentData, author,
                  QStringLiteral("Revert to %1").arg(commitId));
}

QString VersionManager::cherryPick(const QString &commitId, const QString &author)
{
    auto it = commits_.constFind(commitId);
    if (it == commits_.constEnd()) return {};
    return commit(it->documentData, author,
                  QStringLiteral("Cherry-pick %1: %2").arg(commitId, it->message));
}

// ── Branch ─────────────────────────────────────────────────────

bool VersionManager::createBranch(const QString &name, const QString &description)
{
    if (branches_.contains(name)) return false;
    BranchRef br;
    br.name          = name;
    br.description   = description;
    br.createdAt     = QDateTime::currentDateTimeUtc();
    auto currentHead = branches_.constFind(currentBranch_);
    if (currentHead != branches_.constEnd())
        br.headCommitId = currentHead->headCommitId;
    branches_[name] = br;
    emit branchCreated(name);
    return true;
}

bool VersionManager::deleteBranch(const QString &name)
{
    if (name == currentBranch_) return false;
    auto it = branches_.find(name);
    if (it == branches_.end() || it->isDefault) return false;
    branches_.erase(it);
    emit branchDeleted(name);
    return true;
}

bool VersionManager::switchBranch(const QString &name)
{
    if (!branches_.contains(name)) return false;
    currentBranch_ = name;
    emit branchSwitched(name);
    return true;
}

bool VersionManager::renameBranch(const QString &oldName, const QString &newName)
{
    if (!branches_.contains(oldName) || branches_.contains(newName))
        return false;
    auto br = branches_.take(oldName);
    br.name = newName;
    branches_[newName] = br;
    if (currentBranch_ == oldName) currentBranch_ = newName;
    // Update commit branch references
    for (auto &snap : commits_)
        if (snap.branchName == oldName) snap.branchName = newName;
    return true;
}

QString VersionManager::currentBranch() const { return currentBranch_; }

QVector<BranchRef> VersionManager::allBranches() const
{
    QVector<BranchRef> result;
    result.reserve(branches_.size());
    for (const auto &b : branches_) result.append(b);
    return result;
}

const BranchRef *VersionManager::branch(const QString &name) const
{
    auto it = branches_.constFind(name);
    return (it != branches_.constEnd()) ? &it.value() : nullptr;
}

// ── Merge ──────────────────────────────────────────────────────

QJsonObject VersionManager::findCommonAncestor(const QString &commitA,
                                                 const QString &commitB) const
{
    // Walk parent chains to find common ancestor
    QSet<QString> ancestorsA;
    QString cur = commitA;
    while (!cur.isEmpty()) {
        ancestorsA.insert(cur);
        auto it = commits_.constFind(cur);
        if (it == commits_.constEnd()) break;
        cur = it->parentId;
    }

    cur = commitB;
    while (!cur.isEmpty()) {
        if (ancestorsA.contains(cur)) {
            auto it = commits_.constFind(cur);
            if (it != commits_.constEnd()) return it->documentData;
            break;
        }
        auto it = commits_.constFind(cur);
        if (it == commits_.constEnd()) break;
        cur = it->parentId;
    }
    return {};
}

QJsonObject VersionManager::threeWayMerge(const QJsonObject &base,
                                            const QJsonObject &ours,
                                            const QJsonObject &theirs,
                                            QVector<MergeConflict> &conflicts) const
{
    QJsonObject merged = ours;
    QStringList allKeys;
    for (const auto &k : base.keys()) allKeys.append(k);
    for (const auto &k : theirs.keys())
        if (!allKeys.contains(k)) allKeys.append(k);

    for (const auto &key : allKeys) {
        QJsonValue bv = base[key];
        QJsonValue ov = ours[key];
        QJsonValue tv = theirs[key];

        if (ov == tv) continue;           // Both agree → no conflict
        if (ov == bv && tv != bv) {       // Only theirs changed → take theirs
            merged[key] = tv;
        } else if (ov != bv && tv == bv) { // Only ours changed → keep ours
            // merged already has ours
        } else if (ov != bv && tv != bv && ov != tv) {
            // Both changed differently → conflict
            MergeConflict c;
            c.type       = MergeConflict::PropertyChanged;
            c.fieldName  = key;
            c.baseValue  = bv;
            c.oursValue  = ov;
            c.theirsValue = tv;
            conflicts.append(c);
        }
    }
    return merged;
}

MergeResult VersionManager::merge(const QString &sourceBranch,
                                    const QString &author,
                                    const QString &message)
{
    MergeResult result = previewMerge(sourceBranch);
    if (result.hasConflicts()) {
        pendingMerge_ = result;
        emit conflictsDetected(result.unresolvedCount());
        emit merged(sourceBranch, currentBranch_, false);
        return result;
    }

    QString msg = message.isEmpty()
        ? QStringLiteral("Merge %1 into %2").arg(sourceBranch, currentBranch_)
        : message;
    result.mergeCommitId = commit(result.mergedDocument, author, msg);
    result.success = true;
    emit merged(sourceBranch, currentBranch_, true);
    return result;
}

MergeResult VersionManager::previewMerge(const QString &sourceBranch) const
{
    MergeResult result;
    auto srcIt = branches_.constFind(sourceBranch);
    auto dstIt = branches_.constFind(currentBranch_);
    if (srcIt == branches_.constEnd() || dstIt == branches_.constEnd()) {
        result.error = QStringLiteral("Branch not found");
        return result;
    }

    auto *srcSnap = snapshot(srcIt->headCommitId);
    auto *dstSnap = snapshot(dstIt->headCommitId);
    if (!srcSnap || !dstSnap) {
        result.error = QStringLiteral("Head commit not found");
        return result;
    }

    QJsonObject base = findCommonAncestor(srcIt->headCommitId, dstIt->headCommitId);
    result.mergedDocument = threeWayMerge(base, dstSnap->documentData,
                                           srcSnap->documentData, result.conflicts);
    result.success = !result.hasConflicts();
    return result;
}

bool VersionManager::resolveConflict(int conflictIndex,
                                      MergeConflict::Resolution resolution,
                                      const QJsonValue &customValue)
{
    if (conflictIndex < 0 || conflictIndex >= pendingMerge_.conflicts.size())
        return false;
    auto &c = pendingMerge_.conflicts[conflictIndex];
    c.resolved   = true;
    c.resolution = resolution;
    if (resolution == MergeConflict::Custom)
        c.customValue = customValue;

    // Apply resolution to merged document
    QJsonValue resolved;
    switch (resolution) {
    case MergeConflict::UseOurs:   resolved = c.oursValue;   break;
    case MergeConflict::UseTheirs: resolved = c.theirsValue; break;
    case MergeConflict::UseBase:   resolved = c.baseValue;   break;
    case MergeConflict::Custom:    resolved = customValue;   break;
    }
    pendingMerge_.mergedDocument[c.fieldName] = resolved;
    return true;
}

// ── Diff ───────────────────────────────────────────────────────

VersionDiff VersionManager::diff(const QString &fromId, const QString &toId) const
{
    VersionDiff d;
    d.fromCommitId = fromId;
    d.toCommitId   = toId;

    auto *fromSnap = snapshot(fromId);
    auto *toSnap   = snapshot(toId);
    if (!fromSnap || !toSnap) return d;

    const auto &fromDoc = fromSnap->documentData;
    const auto &toDoc   = toSnap->documentData;

    // Compare top-level properties
    QStringList allKeys;
    for (const auto &k : fromDoc.keys()) allKeys.append(k);
    for (const auto &k : toDoc.keys())
        if (!allKeys.contains(k)) allKeys.append(k);

    for (const auto &key : allKeys) {
        if (key == QStringLiteral("shapes")) continue;
        QJsonValue fv = fromDoc[key];
        QJsonValue tv = toDoc[key];
        if (fv != tv)
            d.propertyChanges.append({key, {fv, tv}});
    }

    // Compare shapes arrays
    QJsonArray fromShapes = fromDoc[QStringLiteral("shapes")].toArray();
    QJsonArray toShapes   = toDoc[QStringLiteral("shapes")].toArray();
    int maxIdx = std::max(fromShapes.size(), toShapes.size());

    for (int i = 0; i < maxIdx; ++i) {
        if (i >= fromShapes.size()) {
            d.shapeChanges.append({VersionDiff::ShapeChange::Added, i, {}, toShapes[i].toObject()});
            ++d.totalAdditions;
        } else if (i >= toShapes.size()) {
            d.shapeChanges.append({VersionDiff::ShapeChange::Removed, i, fromShapes[i].toObject(), {}});
            ++d.totalDeletions;
        } else if (fromShapes[i] != toShapes[i]) {
            d.shapeChanges.append({VersionDiff::ShapeChange::Modified, i,
                                   fromShapes[i].toObject(), toShapes[i].toObject()});
            ++d.totalModifications;
        }
    }
    return d;
}

VersionDiff VersionManager::diffWorkingCopy(const QJsonObject &currentDoc) const
{
    auto brIt = branches_.constFind(currentBranch_);
    if (brIt == branches_.constEnd()) return {};
    auto *headSnap = snapshot(brIt->headCommitId);
    if (!headSnap) return {};

    VersionDiff d;
    d.fromCommitId = brIt->headCommitId;
    d.toCommitId   = QStringLiteral("working");

    const auto &base = headSnap->documentData;
    QStringList allKeys;
    for (const auto &k : base.keys()) allKeys.append(k);
    for (const auto &k : currentDoc.keys())
        if (!allKeys.contains(k)) allKeys.append(k);

    for (const auto &key : allKeys) {
        if (base[key] != currentDoc[key])
            d.propertyChanges.append({key, {base[key], currentDoc[key]}});
    }
    return d;
}

// ── Tags ───────────────────────────────────────────────────────

bool VersionManager::addTag(const QString &commitId, const QString &tag)
{
    auto it = commits_.find(commitId);
    if (it == commits_.end()) return false;
    it->tag = tag;
    emit tagged(commitId, tag);
    return true;
}

bool VersionManager::removeTag(const QString &tag)
{
    for (auto &snap : commits_) {
        if (snap.tag == tag) {
            snap.tag.clear();
            return true;
        }
    }
    return false;
}

const VersionSnapshot *VersionManager::findByTag(const QString &tag) const
{
    for (const auto &snap : commits_)
        if (snap.tag == tag) return &snap;
    return nullptr;
}

// ── Stash ──────────────────────────────────────────────────────

bool VersionManager::stash(const QJsonObject &documentData, const QString &message)
{
    stashes_.prepend({message.isEmpty() ? QStringLiteral("WIP") : message, documentData});
    return true;
}

QJsonObject VersionManager::popStash()
{
    if (stashes_.isEmpty()) return {};
    auto entry = stashes_.takeFirst();
    return entry.second;
}

QVector<QPair<QString, QJsonObject>> VersionManager::listStashes() const
{
    return stashes_;
}

bool VersionManager::dropStash(int index)
{
    if (index < 0 || index >= stashes_.size()) return false;
    stashes_.removeAt(index);
    return true;
}

// ── Statistics ─────────────────────────────────────────────────

int VersionManager::commitCount() const { return commits_.size(); }
int VersionManager::branchCount() const { return branches_.size(); }

QDateTime VersionManager::lastCommitTime() const
{
    QDateTime latest;
    for (const auto &s : commits_)
        if (!latest.isValid() || s.timestamp > latest)
            latest = s.timestamp;
    return latest;
}

// ── Persistence ────────────────────────────────────────────────

QJsonObject VersionManager::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("current")] = currentBranch_;

    QJsonArray ca;
    for (const auto &s : commits_) ca.append(s.toJson());
    o[QStringLiteral("commits")] = ca;

    QJsonArray ba;
    for (const auto &b : branches_) ba.append(b.toJson());
    o[QStringLiteral("branches")] = ba;

    QJsonArray sa;
    for (const auto &s : stashes_) {
        QJsonObject so;
        so[QStringLiteral("msg")]  = s.first;
        so[QStringLiteral("data")] = s.second;
        sa.append(so);
    }
    o[QStringLiteral("stashes")] = sa;
    return o;
}

VersionManager *VersionManager::fromJson(const QJsonObject &obj, QObject *parent)
{
    auto *vm = new VersionManager(parent);
    vm->currentBranch_ = obj[QStringLiteral("current")].toString(QStringLiteral("main"));

    vm->commits_.clear();
    for (const auto &v : obj[QStringLiteral("commits")].toArray()) {
        auto s = VersionSnapshot::fromJson(v.toObject());
        vm->commits_[s.commitId] = s;
    }

    vm->branches_.clear();
    for (const auto &v : obj[QStringLiteral("branches")].toArray()) {
        auto b = BranchRef::fromJson(v.toObject());
        vm->branches_[b.name] = b;
    }

    for (const auto &v : obj[QStringLiteral("stashes")].toArray()) {
        auto so = v.toObject();
        vm->stashes_.append({so[QStringLiteral("msg")].toString(),
                             so[QStringLiteral("data")].toObject()});
    }
    return vm;
}

} // namespace laserapp
