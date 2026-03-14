// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_timeline_widget.h"
#include "scene_3d_document.h"

#include <QTreeWidget>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QAction>
#include <QMenu>
#include <QLabel>
#include <QStringList>
#include <QBrush>
#include <QPalette>


namespace laserapp {

namespace {

bool isEditableFeatureKind(const QString &kind) {
    return kind == QStringLiteral("create") || kind == QStringLiteral("transform");
}

QHash<int, int> featureIndexById(const QVector<SceneFeature3d> &features) {
    QHash<int, int> out;
    for (int i = 0; i < features.size(); ++i) {
        if (features[i].featureId >= 0) out.insert(features[i].featureId, i);
    }
    return out;
}

QString featureTitle(const SceneFeature3d &feature, int index) {
    const QString trimmed = feature.label.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("Feature %1").arg(index + 1) : trimmed;
}

QString dependencySummary(const SceneFeature3d &feature, const QVector<SceneFeature3d> &features) {
    if (feature.dependsOnFeatureIds.isEmpty()) return QStringLiteral("None");

    const auto idxById = featureIndexById(features);
    int unresolved = 0;
    QStringList names;
    for (int depId : feature.dependsOnFeatureIds) {
        const int depIndex = idxById.value(depId, -1);
        if (depIndex < 0 || depIndex >= features.size()) {
            ++unresolved;
            continue;
        }
        names.append(featureTitle(features[depIndex], depIndex));
    }
    if (unresolved > 0) names.append(QStringLiteral("%1 unresolved").arg(unresolved));
    return names.isEmpty() ? QStringLiteral("None") : names.join(QStringLiteral(", "));
}

QString timelineRowTooltip(const SceneFeature3d &feature) {
    QStringList notes;
    if (!isEditableFeatureKind(feature.kind)) {
        notes.append(QStringLiteral("Edit unavailable: only Create/Transform features are editable."));
    }
    if (feature.objectId < 0) {
        notes.append(QStringLiteral("Jump unavailable: this feature is not linked to an object."));
    }
    if (notes.isEmpty()) {
        notes.append(QStringLiteral("Right-click for actions: Edit, Suppress, Jump to Object."));
    }
    return notes.join(QStringLiteral("\n"));
}

} // namespace

Design3dTimelineWidget::Design3dTimelineWidget(QWidget *parent)
    : QWidget(parent) {
    buildUi();
}

void Design3dTimelineWidget::buildUi() {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    tree_ = new QTreeWidget(this);
    tree_->setRootIsDecorated(false);
    tree_->setAlternatingRowColors(true);
    tree_->setHeaderLabels({QStringLiteral("Feature"), QStringLiteral("Kind"), QStringLiteral("Depends On"), QStringLiteral("Status")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (blockSignals_ || column != 0 || !item) return;
        const int featureIndex = item->data(0, Qt::UserRole).toInt();
        const bool suppressed = item->checkState(0) != Qt::Checked;
        const QString label = item->text(0).trimmed();
        const QString oldLabel = item->data(0, Qt::UserRole + 1).toString();
        emit featureSuppressionChanged(featureIndex, suppressed);
        if (!label.isEmpty() && label != oldLabel) {
            emit featureLabelChanged(featureIndex, label);
            item->setData(0, Qt::UserRole + 1, label);
        }
    });

    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        if (!item) return;
        const int featureIndex = item->data(0, Qt::UserRole).toInt();
        emit featureActivated(featureIndex);
    });

    connect(tree_, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *, QTreeWidgetItem *) { updateDependencyInspector(); });

    connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (!tree_) return;
        QMenu menu(this);
        QAction *editAction = nullptr;
        QAction *suppressAction = nullptr;
        QAction *jumpAction = nullptr;
        QAction *isolateAction = nullptr;
        QAction *moveUpAction = nullptr;
        QAction *moveDownAction = nullptr;
        int featureIndex = -1;

        auto *item = tree_->itemAt(pos);
        if (item) {
            tree_->setCurrentItem(item);
            bool ok = false;
            featureIndex = item->data(0, Qt::UserRole).toInt(&ok);
            if (!ok) featureIndex = -1;
        }

        if (featureIndex >= 0) {
            const QString featureKind = item->data(0, Qt::UserRole + 3).toString();
            const bool editable = isEditableFeatureKind(featureKind);
            const int objectId = item->data(0, Qt::UserRole + 2).toInt();
            const bool jumpable = (objectId >= 0);
            const bool reorderable = editable && objectId >= 0;
            const QString moveUpReason = moveUpBlockedReasons_.value(featureIndex);
            const QString moveDownReason = moveDownBlockedReasons_.value(featureIndex);
            const bool canMoveUp = reorderable && moveUpReason.isEmpty();
            const bool canMoveDown = reorderable && moveDownReason.isEmpty();
            const bool suppressed = item->checkState(0) != Qt::Checked;

            editAction = menu.addAction(QStringLiteral("Edit Feature"));
            suppressAction = menu.addAction(suppressed ? QStringLiteral("Unsuppress") : QStringLiteral("Suppress"));
            jumpAction = menu.addAction(QStringLiteral("Jump to Object"));
            isolateAction = menu.addAction(QStringLiteral("Isolate Feature Object"));
            moveUpAction = menu.addAction(QStringLiteral("Move Up"));
            moveDownAction = menu.addAction(QStringLiteral("Move Down"));
            editAction->setEnabled(editable);
            jumpAction->setEnabled(jumpable);
            isolateAction->setEnabled(jumpable);
            moveUpAction->setEnabled(canMoveUp);
            moveDownAction->setEnabled(canMoveDown);

            if (!editable) {
                const QString reason = QStringLiteral("Only Create/Transform features can be edited.");
                editAction->setToolTip(reason);
                editAction->setStatusTip(reason);
            }
            if (!jumpable) {
                const QString reason = QStringLiteral("This feature is not linked to a scene object.");
                jumpAction->setToolTip(reason);
                jumpAction->setStatusTip(reason);
                isolateAction->setToolTip(reason);
                isolateAction->setStatusTip(reason);
            }
            if (!reorderable) {
                const QString reason = QStringLiteral("Only linked Create/Transform features can be reordered.");
                moveUpAction->setToolTip(reason);
                moveDownAction->setToolTip(reason);
                moveUpAction->setStatusTip(reason);
                moveDownAction->setStatusTip(reason);
            } else {
                if (!moveUpReason.isEmpty()) {
                    moveUpAction->setToolTip(moveUpReason);
                    moveUpAction->setStatusTip(moveUpReason);
                }
                if (!moveDownReason.isEmpty()) {
                    moveDownAction->setToolTip(moveDownReason);
                    moveDownAction->setStatusTip(moveDownReason);
                }
            }
            menu.addSeparator();
        }

        auto *repairAction = menu.addAction(QStringLiteral("Repair Timeline Dependencies"));

        QAction *picked = menu.exec(tree_->viewport()->mapToGlobal(pos));
        if (picked == editAction) {
            emit featureActivated(featureIndex);
        } else if (picked == suppressAction) {
            emit featureToggleSuppressionRequested(featureIndex);
        } else if (picked == jumpAction) {
            emit featureJumpToObjectRequested(featureIndex);
        } else if (picked == isolateAction) {
            emit featureIsolateRequested(featureIndex);
        } else if (picked == moveUpAction) {
            emit featureMoveUpRequested(featureIndex);
        } else if (picked == moveDownAction) {
            emit featureMoveDownRequested(featureIndex);
        } else if (picked == repairAction) {
            emit repairTimelineRequested();
        }
    });

    dependencyInspectorLabel_ = new QLabel(this);
    dependencyInspectorLabel_->setWordWrap(true);
    dependencyInspectorLabel_->setText(QStringLiteral("Dependency Inspector: Select a feature to view dependencies."));

    layout->addWidget(tree_);
    layout->addWidget(dependencyInspectorLabel_);
}

void Design3dTimelineWidget::setFeatures(const QVector<SceneFeature3d> &features) {
    if (!tree_) return;
    blockSignals_ = true;
    features_ = features;
    tree_->clear();

    int readOnlyCount = 0;
    for (int i = 0; i < features.size(); ++i) {
        const auto &feature = features[i];
        const bool editable = isEditableFeatureKind(feature.kind);
        if (!editable) ++readOnlyCount;
        const QString kindLabel = editable
            ? feature.kind
            : QStringLiteral("%1 (read-only)").arg(feature.kind);
        auto *item = new QTreeWidgetItem(tree_);
        item->setText(0, feature.label);
        item->setText(1, kindLabel);
        item->setText(2, dependencySummary(feature, features));
        item->setText(3, replayStatuses_.value(i));
        item->setData(0, Qt::UserRole, i);
        item->setData(0, Qt::UserRole + 1, feature.label);
        item->setData(0, Qt::UserRole + 2, feature.objectId);
        item->setData(0, Qt::UserRole + 3, feature.kind);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        item->setCheckState(0, feature.suppressed ? Qt::Unchecked : Qt::Checked);
        const QString tip = timelineRowTooltip(feature);
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);
        item->setToolTip(2, dependencySummary(feature, features));
        item->setToolTip(3, replayStatuses_.value(i));
        if (!editable) {
            const QColor disabledText = tree_->palette().color(QPalette::Disabled, QPalette::Text);
            const QBrush disabledBrush(disabledText);
            item->setForeground(0, disabledBrush);
            item->setForeground(1, disabledBrush);
            item->setForeground(2, disabledBrush);
            item->setForeground(3, disabledBrush);
        }
    }

    if (tree_->headerItem()) {
        const QString kindHeader = readOnlyCount > 0
            ? QStringLiteral("Kind (%1 RO)").arg(readOnlyCount)
            : QStringLiteral("Kind");
        tree_->headerItem()->setText(1, kindHeader);
        tree_->headerItem()->setText(2, QStringLiteral("Depends On"));
        tree_->headerItem()->setText(3, QStringLiteral("Status"));
    }

    blockSignals_ = false;
    updateDependencyInspector();
}

int Design3dTimelineWidget::selectedFeatureIndex() const {
    if (!tree_) return -1;
    auto *item = tree_->currentItem();
    if (!item) return -1;
    bool ok = false;
    const int value = item->data(0, Qt::UserRole).toInt(&ok);
    return ok ? value : -1;
}

void Design3dTimelineWidget::setMoveBlockReasons(const QHash<int, QString> &moveUpReasons,
                                                 const QHash<int, QString> &moveDownReasons) {
    moveUpBlockedReasons_ = moveUpReasons;
    moveDownBlockedReasons_ = moveDownReasons;
}

void Design3dTimelineWidget::setReplayStatuses(const QHash<int, QString> &replayStatuses) {
    replayStatuses_ = replayStatuses;
    if (!tree_) return;
    for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
        auto *item = tree_->topLevelItem(i);
        if (!item) continue;
        bool ok = false;
        const int featureIndex = item->data(0, Qt::UserRole).toInt(&ok);
        if (!ok) continue;
        const QString status = replayStatuses_.value(featureIndex);
        item->setText(3, status);
        item->setToolTip(3, status);
    }
}

void Design3dTimelineWidget::updateDependencyInspector() {
    if (!dependencyInspectorLabel_) return;
    if (!tree_ || features_.isEmpty()) {
        dependencyInspectorLabel_->setText(QStringLiteral("Dependency Inspector: No timeline features."));
        return;
    }

    const int index = selectedFeatureIndex();
    if (index < 0 || index >= features_.size()) {
        dependencyInspectorLabel_->setText(QStringLiteral("Dependency Inspector: Select a feature to view dependencies."));
        return;
    }

    const auto &feature = features_[index];
    const QString title = featureTitle(feature, index);
    const auto idxById = featureIndexById(features_);
    QStringList details;
    for (int depId : feature.dependsOnFeatureIds) {
        const int depIndex = idxById.value(depId, -1);
        if (depIndex < 0 || depIndex >= features_.size()) {
            details.append(QStringLiteral("• missing dependency #%1").arg(depId));
            continue;
        }
        details.append(QStringLiteral("• %1").arg(featureTitle(features_[depIndex], depIndex)));
    }
    if (details.isEmpty()) details.append(QStringLiteral("• none"));

    dependencyInspectorLabel_->setText(
        QStringLiteral("Dependency Inspector: %1\n%2").arg(title, details.join(QStringLiteral("\n"))));
}

} // namespace laserapp

