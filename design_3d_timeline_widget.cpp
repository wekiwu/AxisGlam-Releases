#include "pch.h"
#include "design_3d_timeline_widget.h"
#include "scene_3d_document.h"

#include <QTreeWidget>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QAction>
#include <QMenu>
#include <QStringList>
#include <QBrush>
#include <QPalette>

#if !defined(__ANDROID__)

namespace laserapp {

namespace {

bool isEditableFeatureKind(const QString &kind) {
    return kind == QStringLiteral("create") || kind == QStringLiteral("transform");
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
    tree_->setHeaderLabels({QStringLiteral("Feature"), QStringLiteral("Kind")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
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

    connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (!tree_) return;
        auto *item = tree_->itemAt(pos);
        if (!item) return;
        tree_->setCurrentItem(item);

        const int featureIndex = item->data(0, Qt::UserRole).toInt(-1);
        if (featureIndex < 0) return;
        const QString featureKind = item->data(0, Qt::UserRole + 3).toString();
        const bool editable = isEditableFeatureKind(featureKind);
        const int objectId = item->data(0, Qt::UserRole + 2).toInt(-1);
        const bool jumpable = (objectId >= 0);
        const bool reorderable = editable && objectId >= 0;
        const QString moveUpReason = moveUpBlockedReasons_.value(featureIndex);
        const QString moveDownReason = moveDownBlockedReasons_.value(featureIndex);
        const bool canMoveUp = reorderable && moveUpReason.isEmpty();
        const bool canMoveDown = reorderable && moveDownReason.isEmpty();
        const bool suppressed = item->checkState(0) != Qt::Checked;

        QMenu menu(this);
        auto *editAction = menu.addAction(QStringLiteral("Edit Feature"));
        auto *suppressAction = menu.addAction(suppressed ? QStringLiteral("Unsuppress") : QStringLiteral("Suppress"));
        auto *jumpAction = menu.addAction(QStringLiteral("Jump to Object"));
        auto *isolateAction = menu.addAction(QStringLiteral("Isolate Feature Object"));
        auto *moveUpAction = menu.addAction(QStringLiteral("Move Up"));
        auto *moveDownAction = menu.addAction(QStringLiteral("Move Down"));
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
        }
    });

    layout->addWidget(tree_);
}

void Design3dTimelineWidget::setFeatures(const QVector<SceneFeature3d> &features) {
    if (!tree_) return;
    blockSignals_ = true;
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
        item->setData(0, Qt::UserRole, i);
        item->setData(0, Qt::UserRole + 1, feature.label);
        item->setData(0, Qt::UserRole + 2, feature.objectId);
        item->setData(0, Qt::UserRole + 3, feature.kind);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        item->setCheckState(0, feature.suppressed ? Qt::Unchecked : Qt::Checked);
        const QString tip = timelineRowTooltip(feature);
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);
        if (!editable) {
            const QColor disabledText = tree_->palette().color(QPalette::Disabled, QPalette::Text);
            const QBrush disabledBrush(disabledText);
            item->setForeground(0, disabledBrush);
            item->setForeground(1, disabledBrush);
        }
    }

    if (tree_->headerItem()) {
        const QString kindHeader = readOnlyCount > 0
            ? QStringLiteral("Kind (%1 RO)").arg(readOnlyCount)
            : QStringLiteral("Kind");
        tree_->headerItem()->setText(1, kindHeader);
    }

    blockSignals_ = false;
}

int Design3dTimelineWidget::selectedFeatureIndex() const {
    if (!tree_) return -1;
    auto *item = tree_->currentItem();
    if (!item) return -1;
    return item->data(0, Qt::UserRole).toInt(-1);
}

void Design3dTimelineWidget::setMoveBlockReasons(const QHash<int, QString> &moveUpReasons,
                                                 const QHash<int, QString> &moveDownReasons) {
    moveUpBlockedReasons_ = moveUpReasons;
    moveDownBlockedReasons_ = moveDownReasons;
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
