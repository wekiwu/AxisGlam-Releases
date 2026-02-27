#pragma once

#if !defined(__ANDROID__)

#include "scene_3d_document.h"

#include <QWidget>
#include <QVector>
#include <QString>

class QTreeWidget;
class QTreeWidgetItem;

namespace laserapp {

class Design3dTimelineWidget : public QWidget {
    Q_OBJECT
public:
    explicit Design3dTimelineWidget(QWidget *parent = nullptr);

    void setFeatures(const QVector<SceneFeature3d> &features);

signals:
    void featureSuppressionChanged(int featureIndex, bool suppressed);
    void featureLabelChanged(int featureIndex, const QString &label);

private:
    void buildUi();

    QTreeWidget *tree_ = nullptr;
    bool blockSignals_ = false;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
