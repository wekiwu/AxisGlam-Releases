#include "pch.h"
#include "design_3d_timeline_widget.h"
#include "scene_3d_document.h"

#include <QTreeWidget>
#include <QVBoxLayout>
#include <QHeaderView>

#if !defined(__ANDROID__)

namespace laserapp {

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

    layout->addWidget(tree_);
}

void Design3dTimelineWidget::setFeatures(const QVector<SceneFeature3d> &features) {
    if (!tree_) return;
    blockSignals_ = true;
    tree_->clear();

    for (int i = 0; i < features.size(); ++i) {
        const auto &feature = features[i];
        auto *item = new QTreeWidgetItem(tree_);
        item->setText(0, feature.label);
        item->setText(1, feature.kind);
        item->setData(0, Qt::UserRole, i);
        item->setData(0, Qt::UserRole + 1, feature.label);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        item->setCheckState(0, feature.suppressed ? Qt::Unchecked : Qt::Checked);
    }

    blockSignals_ = false;
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
