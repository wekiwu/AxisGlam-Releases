// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include "scene_3d_document.h"

#include <QWidget>
#include <QVector>
#include <QString>
#include <QHash>

class QTreeWidget;
class QTreeWidgetItem;
class QLabel;

namespace laserapp {

class Design3dTimelineWidget : public QWidget {
    Q_OBJECT
public:
    explicit Design3dTimelineWidget(QWidget *parent = nullptr);

    void setFeatures(const QVector<SceneFeature3d> &features);
    void setMoveBlockReasons(const QHash<int, QString> &moveUpReasons,
                             const QHash<int, QString> &moveDownReasons);
    void setReplayStatuses(const QHash<int, QString> &replayStatuses);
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
    void repairTimelineRequested();

private:
    void buildUi();
    void updateDependencyInspector();

    QTreeWidget *tree_ = nullptr;
    QLabel *dependencyInspectorLabel_ = nullptr;
    bool blockSignals_ = false;
    QVector<SceneFeature3d> features_;
    QHash<int, QString> moveUpBlockedReasons_;
    QHash<int, QString> moveDownBlockedReasons_;
    QHash<int, QString> replayStatuses_;
};

} // namespace laserapp

