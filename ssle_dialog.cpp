// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ssle_dialog.h"
#include "mesh_import.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>

// ─── Constructor / Destructor ───────────────────────────────────────────────

SsleDialog::SsleDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("UV Subsurface Laser Engraving (SSLE)"));
    setMinimumSize(700, 600);
    resize(800, 700);
    setupUi();
}

SsleDialog::~SsleDialog() = default;

// ─── UI Setup ───────────────────────────────────────────────────────────────

void SsleDialog::setupUi()
{
    auto *mainLayout = new QHBoxLayout(this);

    // Left: scrollable settings panel
    auto *settingsWidget = new QWidget;
    auto *settingsLayout = new QVBoxLayout(settingsWidget);
    settingsLayout->setSpacing(2);
    settingsLayout->setContentsMargins(4, 4, 4, 4);
    settingsLayout->addWidget(createModelGroup());
    settingsLayout->addWidget(createPointCloudGroup());  // includes glass dims
    settingsLayout->addWidget(createPathGroup());
    settingsLayout->addWidget(createLaserGroup());        // includes export
    settingsLayout->addStretch();

    auto *scrollArea = new QScrollArea;
    scrollArea->setWidget(settingsWidget);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setMinimumWidth(360);
    scrollArea->setMaximumWidth(420);

    // Right: preview + status
    auto *rightLayout = new QVBoxLayout;
    rightLayout->addWidget(createPreviewGroup());

    statsLabel_ = new QLabel;
    statsLabel_->setWordWrap(true);
    rightLayout->addWidget(statsLabel_);

    statusLabel_ = new QLabel(tr("Load a 3D model or depth map to begin."));
    statusLabel_->setWordWrap(true);
    rightLayout->addWidget(statusLabel_);

    progressBar_ = new QProgressBar;
    progressBar_->setVisible(false);
    rightLayout->addWidget(progressBar_);

    mainLayout->addWidget(scrollArea);
    mainLayout->addLayout(rightLayout, 1);
}

QGroupBox *SsleDialog::createModelGroup()
{
    auto *group = new QGroupBox(tr("3D Model Source"));
    auto *layout = new QVBoxLayout(group);
    layout->setSpacing(2);
    layout->setContentsMargins(6, 2, 6, 4);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(4);
    loadModelBtn_ = new QPushButton(tr("Load OBJ/STL..."));
    loadDepthMapBtn_ = new QPushButton(tr("Load Depth Map..."));
    btnRow->addWidget(loadModelBtn_);
    btnRow->addWidget(loadDepthMapBtn_);
    layout->addLayout(btnRow);

    modelInfoLabel_ = new QLabel(tr("No model loaded."));
    modelInfoLabel_->setWordWrap(true);
    layout->addWidget(modelInfoLabel_);

    connect(loadModelBtn_, &QPushButton::clicked, this, &SsleDialog::onLoadModel);
    connect(loadDepthMapBtn_, &QPushButton::clicked, this, &SsleDialog::onLoadDepthMap);

    return group;
}

QGroupBox *SsleDialog::createPointCloudGroup()
{
    auto *group = new QGroupBox(tr("Point Cloud & Glass"));
    auto *form = new QFormLayout(group);
    form->setSpacing(2);
    form->setContentsMargins(6, 2, 6, 4);

    // Glass dimensions (inline)
    auto makeSpin = [](double val, double max) {
        auto *s = new QDoubleSpinBox;
        s->setRange(1, max);
        s->setValue(val);
        s->setSuffix(QStringLiteral(" mm"));
        s->setDecimals(1);
        return s;
    };
    glassWidthSpin_  = makeSpin(50, 500);
    glassHeightSpin_ = makeSpin(50, 500);
    glassDepthSpin_  = makeSpin(50, 200);

    auto *glassRow = new QHBoxLayout;
    glassRow->setSpacing(2);
    glassRow->addWidget(glassWidthSpin_);
    glassRow->addWidget(new QLabel(QStringLiteral("\u00D7")));  // multiplication sign
    glassRow->addWidget(glassHeightSpin_);
    glassRow->addWidget(new QLabel(QStringLiteral("\u00D7")));
    glassRow->addWidget(glassDepthSpin_);
    form->addRow(tr("Glass (W\u00D7H\u00D7D):"), glassRow);

    surfaceOffsetSpin_ = makeSpin(0.5, 20);
    surfaceOffsetSpin_->setDecimals(2);
    form->addRow(tr("Surface offset:"), surfaceOffsetSpin_);

    // Point cloud settings
    pointSpacingSpin_ = new QDoubleSpinBox;
    pointSpacingSpin_->setRange(0.02, 2.0);
    pointSpacingSpin_->setValue(0.10);
    pointSpacingSpin_->setSuffix(QStringLiteral(" mm"));
    pointSpacingSpin_->setDecimals(2);
    pointSpacingSpin_->setSingleStep(0.01);
    form->addRow(tr("Point spacing:"), pointSpacingSpin_);

    cloudModeCbo_ = new QComboBox;
    cloudModeCbo_->addItem(tr("Surface Only"), 0);
    cloudModeCbo_->addItem(tr("Volumetric (filled)"), 1);
    form->addRow(tr("Cloud mode:"), cloudModeCbo_);

    auto *chkRow = new QHBoxLayout;
    chkRow->setSpacing(8);
    autoScaleChk_ = new QCheckBox(tr("Auto-scale"));
    autoScaleChk_->setChecked(true);
    autoCenterChk_ = new QCheckBox(tr("Auto-center"));
    autoCenterChk_->setChecked(true);
    chkRow->addWidget(autoScaleChk_);
    chkRow->addWidget(autoCenterChk_);
    form->addRow(chkRow);

    generateBtn_ = new QPushButton(tr("Generate Point Cloud"));
    generateBtn_->setEnabled(false);
    form->addRow(generateBtn_);

    connect(generateBtn_, &QPushButton::clicked, this, &SsleDialog::onGenerateCloud);

    return group;
}

QGroupBox *SsleDialog::createPathGroup()
{
    auto *group = new QGroupBox(tr("Thermal Path Planning"));
    auto *form = new QFormLayout(group);
    form->setSpacing(2);
    form->setContentsMargins(6, 2, 6, 4);

    strategyCbo_ = new QComboBox;
    strategyCbo_->addItem(tr("Bottom-Up (simple)"), static_cast<int>(laserapp::SslePathStrategy::BottomUp));
    strategyCbo_->addItem(tr("Hilbert + Bottom-Up"), static_cast<int>(laserapp::SslePathStrategy::HilbertBottomUp));
    strategyCbo_->addItem(tr("Randomized Local"), static_cast<int>(laserapp::SslePathStrategy::RandomizedLocal));
    strategyCbo_->addItem(tr("Thermal Budget (adaptive)"), static_cast<int>(laserapp::SslePathStrategy::ThermalBudget));
    strategyCbo_->setCurrentIndex(1); // Default: Hilbert
    form->addRow(tr("Strategy:"), strategyCbo_);

    zSliceSpin_ = new QDoubleSpinBox;
    zSliceSpin_->setRange(0.01, 5.0);
    zSliceSpin_->setValue(0.10);
    zSliceSpin_->setSuffix(QStringLiteral(" mm"));
    zSliceSpin_->setDecimals(2);
    form->addRow(tr("Z-slice thickness:"), zSliceSpin_);

    hilbertOrderSpin_ = new QSpinBox;
    hilbertOrderSpin_->setRange(3, 10);
    hilbertOrderSpin_->setValue(6);
    form->addRow(tr("Hilbert order:"), hilbertOrderSpin_);

    minNeighborSpin_ = new QDoubleSpinBox;
    minNeighborSpin_->setRange(0.1, 10.0);
    minNeighborSpin_->setValue(0.5);
    minNeighborSpin_->setSuffix(QStringLiteral(" mm"));
    form->addRow(tr("Min neighbor dist:"), minNeighborSpin_);

    cooldownSpin_ = new QDoubleSpinBox;
    cooldownSpin_->setRange(1, 5000);
    cooldownSpin_->setValue(50);
    cooldownSpin_->setSuffix(QStringLiteral(" ms"));
    form->addRow(tr("Cooldown pause:"), cooldownSpin_);

    thermalBudgetSpin_ = new QDoubleSpinBox;
    thermalBudgetSpin_->setRange(0.001, 1.0);
    thermalBudgetSpin_->setValue(0.05);
    thermalBudgetSpin_->setSuffix(QStringLiteral(" J"));
    thermalBudgetSpin_->setDecimals(3);
    form->addRow(tr("Thermal budget:"), thermalBudgetSpin_);

    planBtn_ = new QPushButton(tr("Plan Path"));
    planBtn_->setEnabled(false);
    form->addRow(planBtn_);

    connect(strategyCbo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SsleDialog::onStrategyChanged);
    connect(planBtn_, &QPushButton::clicked, this, &SsleDialog::onPlanPath);

    // Initial visibility based on default strategy
    onStrategyChanged(strategyCbo_->currentIndex());

    return group;
}

QGroupBox *SsleDialog::createLaserGroup()
{
    auto *group = new QGroupBox(tr("UV Laser Parameters & Export"));
    auto *form = new QFormLayout(group);
    form->setSpacing(2);
    form->setContentsMargins(6, 2, 6, 4);

    powerSpin_ = new QDoubleSpinBox;
    powerSpin_->setRange(1, 100);
    powerSpin_->setValue(30);
    powerSpin_->setSuffix(QStringLiteral(" %"));
    form->addRow(tr("Power:"), powerSpin_);

    frequencySpin_ = new QDoubleSpinBox;
    frequencySpin_->setRange(1, 200);
    frequencySpin_->setValue(40);
    frequencySpin_->setSuffix(QStringLiteral(" kHz"));
    form->addRow(tr("Frequency:"), frequencySpin_);

    pulseDurationSpin_ = new QDoubleSpinBox;
    pulseDurationSpin_->setRange(0.1, 1000);
    pulseDurationSpin_->setValue(10);
    pulseDurationSpin_->setSuffix(QStringLiteral(" µs"));
    form->addRow(tr("Pulse width:"), pulseDurationSpin_);

    dwellSpin_ = new QDoubleSpinBox;
    dwellSpin_->setRange(1, 10000);
    dwellSpin_->setValue(50);
    dwellSpin_->setSuffix(QStringLiteral(" µs"));
    form->addRow(tr("Point dwell:"), dwellSpin_);

    markSpeedSpin_ = new QDoubleSpinBox;
    markSpeedSpin_->setRange(10, 20000);
    markSpeedSpin_->setValue(500);
    markSpeedSpin_->setSuffix(QStringLiteral(" mm/s"));
    form->addRow(tr("Mark speed:"), markSpeedSpin_);

    // ─── Export (inline) ───
    formatCbo_ = new QComboBox;
    formatCbo_->addItem(tr("Galvo Mark Data (JCZ)"),
                        static_cast<int>(laserapp::SsleExportSettings::Format::GalvoMarkData));
    formatCbo_->addItem(tr("GRBL G-code"),
                        static_cast<int>(laserapp::SsleExportSettings::Format::GrblGcode));
    form->addRow(tr("Format:"), formatCbo_);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(4);
    exportBtn_ = new QPushButton(tr("Send to Machine"));
    exportBtn_->setEnabled(false);
    saveFileBtn_ = new QPushButton(tr("Save to File..."));
    saveFileBtn_->setEnabled(false);
    btnRow->addWidget(exportBtn_);
    btnRow->addWidget(saveFileBtn_);
    form->addRow(btnRow);

    connect(exportBtn_, &QPushButton::clicked, this, &SsleDialog::onExport);
    connect(saveFileBtn_, &QPushButton::clicked, this, [this]() {
        onExport();
        if (!exportedData_.isEmpty()) {
            const QString ext = formatCbo_->currentIndex() == 0
                                ? QStringLiteral("txt") : QStringLiteral("gcode");
            const QString path = QFileDialog::getSaveFileName(
                this, tr("Save SSLE Data"),
                QStringLiteral("ssle_output.") + ext,
                tr("All Files (*.*)"));
            if (!path.isEmpty()) {
                QFile f(path);
                if (f.open(QIODevice::WriteOnly)) {
                    f.write(exportedData_);
                    setStatus(tr("Saved to %1").arg(path));
                }
            }
        }
    });

    return group;
}

QGroupBox *SsleDialog::createPreviewGroup()
{
    auto *group = new QGroupBox(tr("Point Cloud Preview"));
    auto *layout = new QVBoxLayout(group);
    layout->setSpacing(2);
    layout->setContentsMargins(6, 2, 6, 4);

    previewLabel_ = new QLabel;
    previewLabel_->setMinimumSize(250, 250);
    previewLabel_->setAlignment(Qt::AlignCenter);
    previewLabel_->setStyleSheet(QStringLiteral(
        "background: #1a1a2e; border: 1px solid #333; border-radius: 4px;"));
    layout->addWidget(previewLabel_);

    sliceInfoLabel_ = new QLabel(tr("Z-Slice: —"));
    layout->addWidget(sliceInfoLabel_);

    sliceSlider_ = new QSlider(Qt::Horizontal);
    sliceSlider_->setRange(0, 100);
    sliceSlider_->setValue(0);
    sliceSlider_->setEnabled(false);
    layout->addWidget(sliceSlider_);

    connect(sliceSlider_, &QSlider::valueChanged,
            this, &SsleDialog::onSliceSliderChanged);

    return group;
}

// ─── Strategy visibility ────────────────────────────────────────────────────

void SsleDialog::onStrategyChanged(int index)
{
    const auto strategy = static_cast<laserapp::SslePathStrategy>(
        strategyCbo_->itemData(index).toInt());

    // Show/hide strategy-specific controls
    hilbertOrderSpin_->setVisible(
        strategy == laserapp::SslePathStrategy::HilbertBottomUp ||
        strategy == laserapp::SslePathStrategy::ThermalBudget);

    minNeighborSpin_->setVisible(
        strategy == laserapp::SslePathStrategy::RandomizedLocal);

    cooldownSpin_->setVisible(
        strategy == laserapp::SslePathStrategy::ThermalBudget);

    thermalBudgetSpin_->setVisible(
        strategy == laserapp::SslePathStrategy::ThermalBudget);
}

// ─── Load model ─────────────────────────────────────────────────────────────

void SsleDialog::onLoadModel()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load 3D Model"),
        QString(),
        tr("3D Models (*.obj *.stl);;All Files (*.*)"));
    if (path.isEmpty()) return;

    auto result = laserapp::loadMeshFromFile(path);
    if (!result.ok()) {
        setStatus(tr("Failed to load model: %1").arg(result.error), true);
        return;
    }

    mesh_ = std::move(result.mesh);
    depthMap_ = QImage(); // Clear depth map if any

    modelInfoLabel_->setText(tr("Model: %1\nTriangles: %2, Vertices: %3")
        .arg(QFileInfo(path).fileName(),
             QString::number(mesh_.triangleCount()),
             QString::number(mesh_.vertices.size())));

    generateBtn_->setEnabled(true);
    cloud_ = laserapp::SslePointCloud();
    plannedPath_ = laserapp::SslePathResult();
    planBtn_->setEnabled(false);
    exportBtn_->setEnabled(false);
    saveFileBtn_->setEnabled(false);

    setStatus(tr("Model loaded. Configure settings and click 'Generate Point Cloud'."));
}

void SsleDialog::onLoadDepthMap()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load Depth Map"),
        QString(),
        tr("Images (*.png *.jpg *.bmp *.tiff);;All Files (*.*)"));
    if (path.isEmpty()) return;

    depthMap_ = QImage(path);
    if (depthMap_.isNull()) {
        setStatus(tr("Failed to load image."), true);
        return;
    }

    mesh_ = laserapp::TriangleMesh(); // Clear mesh
    modelInfoLabel_->setText(tr("Depth map: %1\nSize: %2 × %3 px")
        .arg(QFileInfo(path).fileName())
        .arg(depthMap_.width())
        .arg(depthMap_.height()));

    generateBtn_->setEnabled(true);
    cloud_ = laserapp::SslePointCloud();
    plannedPath_ = laserapp::SslePathResult();
    planBtn_->setEnabled(false);
    exportBtn_->setEnabled(false);
    saveFileBtn_->setEnabled(false);

    setStatus(tr("Depth map loaded. Click 'Generate Point Cloud'."));
}

// ─── Generate point cloud ───────────────────────────────────────────────────

void SsleDialog::onGenerateCloud()
{
    laserapp::PointCloudSettings settings;
    settings.pointSpacingMm = pointSpacingSpin_->value();
    settings.surfaceOffsetMm = surfaceOffsetSpin_->value();
    settings.maxDepthMm = glassDepthSpin_->value();
    settings.glassSizeMm[0] = glassWidthSpin_->value();
    settings.glassSizeMm[1] = glassHeightSpin_->value();
    settings.glassSizeMm[2] = glassDepthSpin_->value();
    settings.autoScale = autoScaleChk_->isChecked();
    settings.autoCenter = autoCenterChk_->isChecked();

    const bool volumetric = cloudModeCbo_->currentIndex() == 1;

    setStatus(tr("Generating point cloud..."));
    QApplication::processEvents();

    laserapp::PointCloudResult result;
    if (mesh_.isValid()) {
        if (volumetric) {
            result = laserapp::generateVolumetricPointCloud(mesh_, settings);
        } else {
            result = laserapp::generateSurfacePointCloud(mesh_, settings);
        }
    } else if (!depthMap_.isNull()) {
        result = laserapp::generateDepthMapPointCloud(
            depthMap_,
            glassWidthSpin_->value(),
            glassHeightSpin_->value(),
            settings);
    } else {
        setStatus(tr("No model or depth map loaded."), true);
        return;
    }

    if (!result.ok()) {
        setStatus(tr("Point cloud generation failed: %1").arg(result.error), true);
        return;
    }

    cloud_ = std::move(result.cloud);
    planBtn_->setEnabled(true);

    updatePreview();
    updateStats();
    setStatus(tr("Point cloud generated: %1 points.").arg(cloud_.pointCount()));
}

// ─── Plan path ──────────────────────────────────────────────────────────────

void SsleDialog::onPlanPath()
{
    if (cloud_.isEmpty()) {
        setStatus(tr("Generate a point cloud first."), true);
        return;
    }

    laserapp::SslePathSettings settings;
    settings.strategy = static_cast<laserapp::SslePathStrategy>(
        strategyCbo_->currentData().toInt());
    settings.zSliceThicknessMm = zSliceSpin_->value();
    settings.hilbertOrder = hilbertOrderSpin_->value();
    settings.minNeighborDistMm = minNeighborSpin_->value();
    settings.cooldownPauseMs = cooldownSpin_->value();
    settings.maxHeatPerRegionJ = thermalBudgetSpin_->value();
    settings.pointDwellUs = dwellSpin_->value();

    setStatus(tr("Planning thermal path..."));
    QApplication::processEvents();

    plannedPath_ = laserapp::planSslePath(cloud_, settings);

    if (!plannedPath_.ok()) {
        setStatus(tr("Path planning failed: %1").arg(plannedPath_.error), true);
        return;
    }

    exportBtn_->setEnabled(true);
    saveFileBtn_->setEnabled(true);

    // Update slice slider
    sliceSlider_->setEnabled(true);
    sliceSlider_->setMaximum(qMax(0, plannedPath_.totalSlices - 1));

    updateStats();
    setStatus(tr("Path planned: %1 points, %2 slices, %3 pauses. Est. time: %4s")
        .arg(plannedPath_.points.size())
        .arg(plannedPath_.totalSlices)
        .arg(plannedPath_.pausesInserted)
        .arg(plannedPath_.estimatedTimeS, 0, 'f', 1));
}

// ─── Export ─────────────────────────────────────────────────────────────────

laserapp::SsleExportSettings SsleDialog::exportSettings() const
{
    laserapp::SsleExportSettings s;
    s.powerPercent = powerSpin_->value();
    s.frequencyKHz = frequencySpin_->value();
    s.markSpeedMmS = markSpeedSpin_->value();
    s.pulseDurationUs = pulseDurationSpin_->value();
    s.format = static_cast<laserapp::SsleExportSettings::Format>(
        formatCbo_->currentData().toInt());
    return s;
}

void SsleDialog::onExport()
{
    if (!plannedPath_.ok()) {
        setStatus(tr("Plan a path first."), true);
        return;
    }

    auto settings = exportSettings();
    auto result = laserapp::exportSslePath(plannedPath_, settings);

    if (!result.ok()) {
        setStatus(tr("Export failed: %1").arg(result.error), true);
        return;
    }

    exportedData_ = result.markData;
    emit exportReady(exportedData_);

    setStatus(tr("Export ready: %1 commands, %2 points. Est. %3s")
        .arg(result.totalCommands)
        .arg(result.pointsExported)
        .arg(result.estimatedTimeS, 0, 'f', 1));
}

// ─── Preview rendering ─────────────────────────────────────────────────────

void SsleDialog::updatePreview()
{
    if (cloud_.isEmpty()) {
        previewLabel_->setText(tr("No point cloud"));
        return;
    }

    const int w = previewLabel_->width();
    const int h = previewLabel_->height();
    if (w < 10 || h < 10) return;

    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(26, 26, 46)); // Dark background

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing);

    // Compute scale to fit cloud XY into preview
    const double cloudW = cloud_.boundingBox[3] - cloud_.boundingBox[0];
    const double cloudH = cloud_.boundingBox[4] - cloud_.boundingBox[1];
    if (cloudW < 0.001 || cloudH < 0.001) return;

    const double margin = 20;
    const double scaleX = (w - 2 * margin) / cloudW;
    const double scaleY = (h - 2 * margin) / cloudH;
    const double scale = qMin(scaleX, scaleY);

    const double offX = (w - cloudW * scale) * 0.5;
    const double offY = (h - cloudH * scale) * 0.5;

    // Depth range for color mapping
    const double zMin = cloud_.boundingBox[2];
    const double zMax = cloud_.boundingBox[5];
    const double zRange = qMax(zMax - zMin, 0.001);

    // Draw each point, colored by depth (blue=deep, cyan=shallow)
    const int maxDrawPoints = qMin(cloud_.pointCount(), 50000); // Limit for performance
    const int step = qMax(1, cloud_.pointCount() / maxDrawPoints);

    for (int i = 0; i < cloud_.pointCount(); i += step) {
        const auto &p = cloud_.points[i];
        const double px = (p.x() - cloud_.boundingBox[0]) * scale + offX;
        const double py = (p.y() - cloud_.boundingBox[1]) * scale + offY;
        const double depthNorm = (p.z() - zMin) / zRange;

        // Color: deep blue (0) → cyan (0.5) → white (1)
        int r, g, b;
        if (depthNorm < 0.5) {
            const double t = depthNorm * 2;
            r = static_cast<int>(30 + t * 0);
            g = static_cast<int>(30 + t * 200);
            b = static_cast<int>(200 + t * 55);
        } else {
            const double t = (depthNorm - 0.5) * 2;
            r = static_cast<int>(30 + t * 225);
            g = static_cast<int>(230 + t * 25);
            b = 255;
        }

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(r, g, b, 180));
        painter.drawEllipse(QPointF(px, py), 1.5, 1.5);
    }

    // Draw glass outline
    painter.setPen(QPen(QColor(100, 100, 140), 1, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(offX, offY, cloudW * scale, cloudH * scale));

    painter.end();
    previewLabel_->setPixmap(QPixmap::fromImage(img));
}

void SsleDialog::onSliceSliderChanged(int value)
{
    updateSlicePreview(value);
}

void SsleDialog::updateSlicePreview(int sliceIndex)
{
    if (cloud_.isEmpty()) return;

    const double zMin = cloud_.boundingBox[2];
    const double zMax = cloud_.boundingBox[5];
    const double zRange = qMax(zMax - zMin, 0.001);
    const double zSlice = zMin + (zRange * sliceIndex) / qMax(1, sliceSlider_->maximum());

    sliceInfoLabel_->setText(tr("Z-Slice: %1 mm (slice %2/%3)")
        .arg(zSlice, 0, 'f', 2)
        .arg(sliceIndex + 1)
        .arg(sliceSlider_->maximum() + 1));

    // Get points in this slice
    const auto pts = laserapp::sliceAtZ(cloud_, zSlice, zSliceSpin_->value());

    const int w = previewLabel_->width();
    const int h = previewLabel_->height();
    if (w < 10 || h < 10) return;

    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(26, 26, 46));

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing);

    const double cloudW = cloud_.boundingBox[3] - cloud_.boundingBox[0];
    const double cloudH = cloud_.boundingBox[4] - cloud_.boundingBox[1];
    if (cloudW < 0.001 || cloudH < 0.001) return;

    const double margin = 20;
    const double scaleX = (w - 2 * margin) / cloudW;
    const double scaleY = (h - 2 * margin) / cloudH;
    const double scale = qMin(scaleX, scaleY);
    const double offX = (w - cloudW * scale) * 0.5;
    const double offY = (h - cloudH * scale) * 0.5;

    // Draw glass outline
    painter.setPen(QPen(QColor(100, 100, 140), 1, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(offX, offY, cloudW * scale, cloudH * scale));

    // Draw slice points
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(64, 230, 255, 200));
    for (const auto &p : pts) {
        const double px = (p.x() - cloud_.boundingBox[0]) * scale + offX;
        const double py = (p.y() - cloud_.boundingBox[1]) * scale + offY;
        painter.drawEllipse(QPointF(px, py), 2.0, 2.0);
    }

    // Slice info overlay
    painter.setPen(QColor(200, 200, 220));
    painter.drawText(10, h - 10,
                     tr("%1 points in slice").arg(pts.size()));

    painter.end();
    previewLabel_->setPixmap(QPixmap::fromImage(img));
}

// ─── Stats ──────────────────────────────────────────────────────────────────

void SsleDialog::updateStats()
{
    QString stats;
    if (!cloud_.isEmpty()) {
        stats += tr("Points: %1\n").arg(cloud_.pointCount());
        stats += tr("Bounds: %1×%2×%3 mm\n")
            .arg(cloud_.boundingBox[3] - cloud_.boundingBox[0], 0, 'f', 1)
            .arg(cloud_.boundingBox[4] - cloud_.boundingBox[1], 0, 'f', 1)
            .arg(cloud_.boundingBox[5] - cloud_.boundingBox[2], 0, 'f', 1);
    }
    if (plannedPath_.ok()) {
        stats += tr("Path: %1 points, %2 slices\n")
            .arg(plannedPath_.points.size())
            .arg(plannedPath_.totalSlices);
        stats += tr("Pauses: %1, Travel: %2 mm\n")
            .arg(plannedPath_.pausesInserted)
            .arg(plannedPath_.totalTravelMm, 0, 'f', 0);
        stats += tr("Est. time: %1s (%2 min)")
            .arg(plannedPath_.estimatedTimeS, 0, 'f', 1)
            .arg(plannedPath_.estimatedTimeS / 60.0, 0, 'f', 1);
    }
    statsLabel_->setText(stats);
}

// ─── Status ─────────────────────────────────────────────────────────────────

void SsleDialog::setStatus(const QString &msg, bool isError)
{
    statusLabel_->setText(msg);
    statusLabel_->setStyleSheet(isError
        ? QStringLiteral("color: #ff5555;")
        : QStringLiteral("color: #88ccff;"));
}
