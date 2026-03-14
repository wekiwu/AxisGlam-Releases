// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "ssle_point_cloud.h"
#include "ssle_path_planner.h"
#include "ssle_gcode_export.h"
#include "mesh_import.h"

#include <QDialog>
#include <QVector3D>

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QLabel;
class QPushButton;
class QProgressBar;
class QGroupBox;
class QSlider;

/**
 * @brief Dialog for UV subsurface laser engraving (SSLE) setup.
 *
 * Provides controls for:
 * - Loading a 3D model (OBJ/STL) or depth map image
 * - Configuring point cloud generation (spacing, density, glass size)
 * - Selecting thermal path planning strategy
 * - Setting laser parameters (power, frequency, pulse width)
 * - Previewing the point cloud (XY projection + Z slice viewer)
 * - Exporting mark data for galvo or G-code for GRBL
 */
class SsleDialog : public QDialog {
    Q_OBJECT
public:
    explicit SsleDialog(QWidget *parent = nullptr);
    ~SsleDialog() override;

    /// Get the generated mark data / G-code after export.
    QByteArray exportedData() const { return exportedData_; }

    /// Whether export was completed successfully.
    bool hasExport() const { return !exportedData_.isEmpty(); }

    /// Get export settings for use by caller.
    laserapp::SsleExportSettings exportSettings() const;

signals:
    void exportReady(const QByteArray &markData);

private slots:
    void onLoadModel();
    void onLoadDepthMap();
    void onGenerateCloud();
    void onPlanPath();
    void onExport();
    void onStrategyChanged(int index);
    void onSliceSliderChanged(int value);

private:
    void setupUi();
    QGroupBox *createModelGroup();
    QGroupBox *createPointCloudGroup();
    QGroupBox *createPathGroup();
    QGroupBox *createLaserGroup();
    QGroupBox *createPreviewGroup();

    void updatePreview();
    void updateStats();
    void updateSlicePreview(int sliceIndex);
    void setStatus(const QString &msg, bool isError = false);

    // Data
    laserapp::TriangleMesh mesh_;
    QImage depthMap_;
    laserapp::SslePointCloud cloud_;
    laserapp::SslePathResult plannedPath_;
    QByteArray exportedData_;

    // ─── Model group ───
    QPushButton *loadModelBtn_    = nullptr;
    QPushButton *loadDepthMapBtn_ = nullptr;
    QLabel      *modelInfoLabel_  = nullptr;

    // ─── Glass group ───
    QDoubleSpinBox *glassWidthSpin_  = nullptr;
    QDoubleSpinBox *glassHeightSpin_ = nullptr;
    QDoubleSpinBox *glassDepthSpin_  = nullptr;
    QDoubleSpinBox *surfaceOffsetSpin_ = nullptr;

    // ─── Point cloud group ───
    QDoubleSpinBox *pointSpacingSpin_ = nullptr;
    QComboBox      *cloudModeCbo_     = nullptr; // Surface / Volumetric
    QCheckBox      *autoScaleChk_     = nullptr;
    QCheckBox      *autoCenterChk_    = nullptr;
    QPushButton    *generateBtn_      = nullptr;

    // ─── Path planning group ───
    QComboBox      *strategyCbo_       = nullptr;
    QDoubleSpinBox *zSliceSpin_        = nullptr;
    QSpinBox       *hilbertOrderSpin_  = nullptr;
    QDoubleSpinBox *minNeighborSpin_   = nullptr;
    QDoubleSpinBox *cooldownSpin_      = nullptr;
    QDoubleSpinBox *thermalBudgetSpin_ = nullptr;
    QPushButton    *planBtn_           = nullptr;

    // ─── Laser group ───
    QDoubleSpinBox *powerSpin_         = nullptr;
    QDoubleSpinBox *frequencySpin_     = nullptr;
    QDoubleSpinBox *pulseDurationSpin_ = nullptr;
    QDoubleSpinBox *dwellSpin_         = nullptr;
    QDoubleSpinBox *markSpeedSpin_     = nullptr;

    // ─── Preview group ───
    QLabel  *previewLabel_   = nullptr;
    QSlider *sliceSlider_    = nullptr;
    QLabel  *sliceInfoLabel_ = nullptr;

    // ─── Export group ───
    QComboBox   *formatCbo_    = nullptr;
    QPushButton *exportBtn_    = nullptr;
    QPushButton *saveFileBtn_  = nullptr;

    // ─── Status ───
    QLabel       *statusLabel_ = nullptr;
    QLabel       *statsLabel_  = nullptr;
    QProgressBar *progressBar_ = nullptr;
};
