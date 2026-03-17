// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Advanced-panel construction for PhotoScanDialog (extracted from photo_scan_dialog.cpp
// to keep that file under the 1000-line limit).

#include "pch.h"
#include "photo_scan_dialog.h"

#include <QGraphicsDropShadowEffect>
#include <QSettings>

#ifdef Q_OS_ANDROID
#  include "android_camera_fov_bridge.h"
#endif

namespace {

// Must match the value in photo_scan_dialog.cpp
const char *kPanelSS =
    "background:rgba(10,13,22,210);"
    "border:1px solid rgba(70,88,118,140);"
    "border-radius:10px;";

} // namespace

// ─── Advanced panel ───────────────────────────────────────────────────────────
void PhotoScanDialog::buildAdvancedPanel()
{
    advPanel_ = new QWidget(this);
    advPanel_->setObjectName(QStringLiteral("AdvPanel"));
    advPanel_->setAttribute(Qt::WA_StyledBackground, true);
    advPanel_->setStyleSheet(QStringLiteral("QWidget#AdvPanel { %1 }").arg(kPanelSS));
    advPanel_->setVisible(false);
    {
        auto *fx = new QGraphicsDropShadowEffect(advPanel_);
        fx->setBlurRadius(22);
        fx->setColor(QColor(0, 0, 0, 170));
        fx->setOffset(0, 4);
        advPanel_->setGraphicsEffect(fx);
    }

    auto *fl = new QFormLayout(advPanel_);
    fl->setContentsMargins(14, 10, 14, 10);
    fl->setSpacing(7);
    fl->setRowWrapPolicy(QFormLayout::WrapLongRows);

    auto *fovLbl = new QLabel(tr("Camera FOV:"), advPanel_);
    fovLbl->setStyleSheet(QStringLiteral(
        "color:#8898b0; font-size:11px; background:transparent; border:none;"));
    fovSpin_ = new QDoubleSpinBox(advPanel_);
    fovSpin_->setRange(30.0, 150.0);
    fovSpin_->setSingleStep(1.0);
    fovSpin_->setValue(75.0);
    fovSpin_->setSuffix(tr("°"));
    fovSpin_->setFixedHeight(24);
    fovSpin_->setToolTip(tr(
        "Camera horizontal field-of-view. 75° suits most phone cameras. "
        "Bundle adjustment refines this automatically."));
    fl->addRow(fovLbl, fovSpin_);

#ifdef Q_OS_ANDROID
    // Camera2 API gives us exact, hardware-derived FOV from physical lens
    // and sensor dimensions. No permission needed to read characteristics.
    {
        const float hfov = laserapp::AndroidCameraFovBridge::hfovForBackCamera();
        if (hfov > 0.0f) {
            fovSpin_->setValue(double(hfov));
            fovSpin_->setToolTip(tr(
                "Camera FOV auto-read from Android Camera2 sensor data: %1°.\n"
                "This is the exact hardware value. Adjust only if scanning\n"
                "with the front-facing camera instead.").arg(hfov, 0, 'f', 1));
        }
    }
#endif

    denseMvsCheck_ = new QCheckBox(
        tr("Dense depth pass (5–30× more surface points)"), advPanel_);
#ifdef Q_OS_ANDROID
    denseMvsCheck_->setChecked(false);
#else
    denseMvsCheck_->setChecked(true);
#endif
    denseMvsCheck_->setToolTip(tr(
        "Run stereo disparity on all matched image pairs after SfM. "
        "Produces a much denser point cloud. Disable to speed up reconstruction."));
    fl->addRow(denseMvsCheck_);

    // Restore persisted advanced settings from the previous session
    {
        QSettings ps(QStringLiteral("AxisGlam"), QStringLiteral("PhotoScan"));
        if (ps.contains(QStringLiteral("fov")))
            fovSpin_->setValue(ps.value(QStringLiteral("fov")).toDouble());
        if (ps.contains(QStringLiteral("denseMvs")))
            denseMvsCheck_->setChecked(ps.value(QStringLiteral("denseMvs")).toBool());
    }

    isoSplatCheck_ = new QCheckBox(
        tr("Iso-Splat Fusion — Gaussian splats (experimental)"), advPanel_);
    isoSplatCheck_->setChecked(false);
    isoSplatCheck_->setToolTip(tr(
        "Use Iso-Splat Fusion instead of dense TSDF. Produces per-vertex colour. "
        "Experimental."));
    fl->addRow(isoSplatCheck_);

    const bool sfmAvail = laserapp::isPhotogrammetryAvailable();
#ifdef Q_OS_ANDROID
    const QString noticeStr = sfmAvail
        ? tr("✓ On-device SfM enabled — runs fully offline.")
        : tr("⚠ OpenCV not compiled in — on-device SfM unavailable.");
#else
    const QString noticeStr = sfmAvail
        ? tr("✓ Full SfM + bundle adjustment enabled.")
        : tr("⚠ OpenCV not found — single-image AI depth will be used.");
#endif
    noticeLabel_ = new QLabel(noticeStr, advPanel_);
    noticeLabel_->setWordWrap(true);
    noticeLabel_->setStyleSheet(sfmAvail
        ? QStringLiteral("color:#70c078; font-size:10px; background:transparent; border:none;")
        : QStringLiteral("color:#d8982a; font-size:10px; background:transparent; border:none;"));
    fl->addRow(noticeLabel_);

    // ── Scan Illuminator (Arduino/ESP32 flash+laser control) ─────────────────
    auto *illumLbl = new QLabel(tr("💡 Illuminator:"), advPanel_);
    illumLbl->setStyleSheet(QStringLiteral(
        "color:#8898b0; font-size:11px; background:transparent; border:none;"));
    illumLbl->setToolTip(tr(
        "Arduino or ESP32 connected via USB serial.\n"
        "Firmware commands: FLASH <ms>  LASER ON/OFF  IR ON/OFF  STROBE <hz>\n"
        "Flash fires before every capture — all cameras see the same light."));
    auto *illumRow = new QHBoxLayout;
    illumRow->setSpacing(5);
#ifdef LASERAPP_USE_QT_SERIALPORT
    illuminPortCombo_ = new QComboBox(advPanel_);
    illuminPortCombo_->setFixedHeight(24);
    illuminPortCombo_->setToolTip(tr("Serial port for Arduino/ESP32 illuminator"));
    // Populate with available serial ports.
    for (const QString &p : laserapp::ScanIlluminator::availableSerialPorts())
        illuminPortCombo_->addItem(p);
    if (illuminPortCombo_->count() == 0)
        illuminPortCombo_->addItem(tr("(no ports)"));
    illumRow->addWidget(illuminPortCombo_, 1);
#else
    auto *noSer = new QLabel(tr("(serial N/A on this platform)"), advPanel_);
    noSer->setStyleSheet(QStringLiteral("color:#5a6878; font-size:10px; border:none;"));
    illumRow->addWidget(noSer, 1);
#endif
    illuminConnectBtn_ = new QPushButton(tr("Connect"), advPanel_);
    illuminConnectBtn_->setFixedHeight(24);
    illuminConnectBtn_->setCheckable(true);
    illuminConnectBtn_->setStyleSheet(QStringLiteral(
        "QPushButton { background:rgba(18,38,68,0.88); border:1px solid rgba(40,80,140,0.55);"
        "  border-radius:4px; color:#70a0d0; font-size:10px; padding:2px 8px; }"
        "QPushButton:checked { background:rgba(18,60,28,0.88); border-color:rgba(40,140,60,0.6); color:#70d090; }"
        "QPushButton:hover { border-color:#4a90d9; }"));
    connect(illuminConnectBtn_, &QPushButton::clicked, this, [this](bool checked) {
#ifdef LASERAPP_USE_QT_SERIALPORT
        if (checked && illuminPortCombo_) {
            illuminator_->connectSerial(illuminPortCombo_->currentText());
            illuminConnectBtn_->setText(tr("Disconnect"));
        } else {
            illuminator_->disconnectAll();
            illuminConnectBtn_->setText(tr("Connect"));
            illuminConnectBtn_->setChecked(false);
        }
#endif
    });
    illumRow->addWidget(illuminConnectBtn_);
    fl->addRow(illumLbl, new QWidget(advPanel_));  // label only row
    fl->addRow(new QWidget(advPanel_), [illumRow]() -> QWidget* {
        auto *w = new QWidget;
        w->setLayout(illumRow);
        return w;
    }());

    // ── Rig calibration row ───────────────────────────────────────────────────
    {
        const QString btnStyle = QStringLiteral(
            "QPushButton { background:rgba(18,38,68,0.88); border:1px solid rgba(40,80,140,0.55);"
            "  border-radius:4px; color:#70a0d0; font-size:10px; padding:2px 8px; }"
            "QPushButton:hover { border-color:#4a90d9; }");

        auto *rigLbl = new QLabel(tr("Rig Cal:"), advPanel_);
        rigLbl->setStyleSheet(QStringLiteral("color:#90b0d0; font-size:10px;"));

        rigCalibLoadBtn_ = new QPushButton(tr("Load .axisrig\u2026"), advPanel_);
        rigCalibLoadBtn_->setFixedHeight(24);
        rigCalibLoadBtn_->setStyleSheet(btnStyle);
        connect(rigCalibLoadBtn_, &QPushButton::clicked,
                this, &PhotoScanDialog::onLoadRigCalibration);

        rigCalibRunBtn_ = new QPushButton(tr("Calibrate Rig\u2026"), advPanel_);
        rigCalibRunBtn_->setFixedHeight(24);
        rigCalibRunBtn_->setStyleSheet(btnStyle);
        connect(rigCalibRunBtn_, &QPushButton::clicked,
                this, &PhotoScanDialog::onRunRigCalibration);

        rigCalibStatusLbl_ = new QLabel(tr("(none loaded)"), advPanel_);
        rigCalibStatusLbl_->setStyleSheet(QStringLiteral("color:#6080a0; font-size:9px;"));

        auto *rigBtnRow = new QHBoxLayout;
        rigBtnRow->setSpacing(4);
        rigBtnRow->addWidget(rigCalibLoadBtn_);
        rigBtnRow->addWidget(rigCalibRunBtn_);
        rigBtnRow->addStretch();
        auto *rigBtnWidget = new QWidget(advPanel_);
        rigBtnWidget->setLayout(rigBtnRow);

        auto *flay = qobject_cast<QFormLayout*>(advPanel_->layout());
        if (flay) {
            flay->addRow(rigLbl, rigBtnWidget);
            flay->addRow(new QWidget(advPanel_), rigCalibStatusLbl_);
        }
    }
}
