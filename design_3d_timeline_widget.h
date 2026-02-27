#pragma once

#if !defined(__ANDROID__)

#include "scene_3d_document.h"

#include <QWidget>
#include <QVector>
#include <QString>
#include <QHash>

class QTreeWidget;
class QTreeWidgetItem;

namespace laserapp {

class Design3dTimelineWidget : public QWidget {
    Q_OBJECT
public:
    explicit Design3dTimelineWidget(QWidget *parent = nullptr);

    void setFeatures(const QVector<SceneFeature3d> &features);
    void setMoveBlockReasons(const QHash<int, QString> &moveUpReasons,
                             const QHash<int, QString> &moveDownReasons);
    int selectedFeatureIndex() const;

signals:
    void featureSuppressionChanged(int featureIndex, bool suppressed);
    void featureLabelChanged(int featureIndex, const QString &label);
    void featureActivated(int featureIndex);
    void featureToggleSuppressionRequested(int featureIndex);
    void featureJumpToObjectRequested(int featureIndex);
    void featureIsolateRequested(int featureIndex);
    void featureMoveUpRequested(int featureIndex);
    void featureMoveDownRequested(int featureIndex);

private:
    void buildUi();

    QTreeWidget *tree_ = nullptr;
    bool blockSignals_ = false;
    QHash<int, QString> moveUpBlockedReasons_;
    QHash<int, QString> moveDownBlockedReasons_;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
