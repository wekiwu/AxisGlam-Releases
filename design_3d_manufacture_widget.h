// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include <QWidget>
#include <QString>

class QLabel;
class QComboBox;
class QDoubleSpinBox;
class QCheckBox;

namespace laserapp {

class Scene3dDocument;
struct MillParams;
struct TriangleMesh;

class Design3dManufactureWidget : public QWidget {
    Q_OBJECT
public:
    explicit Design3dManufactureWidget(QWidget *parent = nullptr);

    void setScene(Scene3dDocument *scene);

signals:
    void exportStlRequested();
    void sendToPrinterRequested();

private:
    void buildUi();
    MillParams currentMillParams() const;
    TriangleMesh currentMillingMesh() const;
    void generateMillGcodeToFile();
    void previewMillGcode();
    void updateMillingInfo(const QString &statusText = QString());

    Scene3dDocument *scene_ = nullptr;
    QLabel *infoLabel_ = nullptr;
    QComboBox *millStrategy_ = nullptr;
    QComboBox *millToolPreset_ = nullptr;
    QDoubleSpinBox *millToolDiameter_ = nullptr;
    QDoubleSpinBox *millStepDown_ = nullptr;
    QDoubleSpinBox *millStepOverPct_ = nullptr;
    QDoubleSpinBox *millSafeZ_ = nullptr;
    QDoubleSpinBox *millFeedXY_ = nullptr;
    QDoubleSpinBox *millFeedZ_ = nullptr;
    QDoubleSpinBox *millSpindleRpm_ = nullptr;
    QDoubleSpinBox *millStockTop_ = nullptr;
    QDoubleSpinBox *millTargetDepth_ = nullptr;
    QCheckBox *millClimb_ = nullptr;
    QCheckBox *millSelectedOnly_ = nullptr;
};

} // namespace laserapp

