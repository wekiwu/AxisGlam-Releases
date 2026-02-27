#pragma once

#if !defined(__ANDROID__)

#include <QString>

class QWidget;

namespace laserapp {

struct SceneObject3d;
struct SceneFeature3d;

namespace design_3d_timeline_helpers {

QString createFeatureDetailJson(const SceneObject3d &obj);
QString transformFeatureDetailJson(const SceneObject3d &obj);

bool applyFeatureToObject(const SceneFeature3d &feature, SceneObject3d &obj);
bool editFeatureParameters(QWidget *parent, SceneFeature3d &feature, SceneObject3d &obj);

} // namespace design_3d_timeline_helpers

} // namespace laserapp

#endif // !defined(__ANDROID__)
