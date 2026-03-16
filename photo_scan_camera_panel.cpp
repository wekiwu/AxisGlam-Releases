// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "photo_scan_camera_panel.h"
#include "camera_utils.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QGradient>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSizePolicy>
#include <QSplitter>
#include <QVBoxLayout>

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
#  include <QCamera>
#  include <QCameraDevice>
#  include <QMediaCaptureSession>
#  include <QMediaDevices>
#  include <QVideoFrame>
#  include <QVideoSink>
#endif

#ifdef Q_OS_ANDROID
#  include "android_orientation_bridge.h"
#endif

#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════════════
//  PoseGuideWidget
// ═══════════════════════════════════════════════════════════════════════════

PoseGuideWidget::PoseGuideWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    setToolTip(tr(
        "Hemisphere coverage map.\n"
        "• Blue sector = shots already taken\n"
        "• Green sector = recommended next position\n"
        "• Yellow dot = current camera orientation (IMU)\n"
        "Outer ring = Low angle, inner ring = High angle.\n"
        "N = azimuth 0° (front of object)."));
}

void PoseGuideWidget::addShot(float azimuthDeg, float elevationDeg)
{
    shots_.append({azimuthDeg, elevationDeg});
    update();
}

void PoseGuideWidget::resetShots()
{
    shots_.clear();
    update();
}

void PoseGuideWidget::setLiveOrientation(float azimuthDeg, float elevationDeg)
{
    liveAz_ = azimuthDeg;
    liveEl_ = elevationDeg;
    update();
}

// static
int PoseGuideWidget::elevRing(float el)
{
    if (el < -12.0f) return 0;   // Low:  < −12°  → −25° target ring
    if (el >  12.0f) return 2;   // High: > +12°  → +25° target ring
    return 1;                    // Mid:  −12° … +12°
}

int PoseGuideWidget::coverage(int azIdx, int ring) const
{
    int count = 0;
    for (const ShotRecord &s : shots_) {
        float a = std::fmod(s.az + 360.0f, 360.0f);
        int   ai = static_cast<int>(a / (360.0f / kAzSectors)) % kAzSectors;
        if (ai == azIdx && elevRing(s.el) == ring)
            ++count;
    }
    return count;
}

bool PoseGuideWidget::bestEmptyCell(int &outAzIdx, int &outRing) const
{
    // Priority order: Mid ring first (horizontal baseline), then Low, then High.
    const int priority[kElRings] = {1, 0, 2};

    for (int p = 0; p < kElRings; ++p) {
        int ring = priority[p];
        for (int az = 0; az < kAzSectors; ++az) {
            if (coverage(az, ring) == 0) {
                outAzIdx = az;
                outRing  = ring;
                return true;
            }
        }
    }
    // All 24 cells have at least one shot — return the cell with fewest shots.
    int minCount = INT_MAX;
    bool found   = false;
    for (int p = 0; p < kElRings; ++p) {
        int ring = priority[p];
        for (int az = 0; az < kAzSectors; ++az) {
            int c = coverage(az, ring);
            if (c < minCount) {
                minCount = c;
                outAzIdx = az;
                outRing  = ring;
                found    = true;
            }
        }
    }
    return found;
}

float PoseGuideWidget::nextBestAzimuth() const
{
    int az = 0, ring = 1;
    bestEmptyCell(az, ring);
    return az * (360.0f / kAzSectors) + (360.0f / kAzSectors / 2.0f);
}

float PoseGuideWidget::nextBestElevation() const
{
    static const float kElDeg[3] = {-25.0f, 0.0f, 25.0f};
    int az = 0, ring = 1;
    bestEmptyCell(az, ring);
    return kElDeg[ring];
}

// static — compass azimuth 0°=North/top, clockwise.  Uses screen coords (Y↓).
QPolygonF PoseGuideWidget::makeAnnularSector(float cx, float cy, float r0, float r1,
                                              float az0deg, float az1deg)
{
    const int steps = 16;
    QPolygonF poly;
    poly.reserve(steps * 2 + 4);

    // Outer arc: az0 → az1 (clockwise around compass)
    for (int i = 0; i <= steps; ++i) {
        float az = qDegreesToRadians(az0deg + (az1deg - az0deg) * float(i) / steps);
        poly << QPointF(cx + r1 * std::sin(az), cy - r1 * std::cos(az));
    }
    // Inner arc: az1 → az0 (counterclockwise, closes the ring shape)
    for (int i = steps; i >= 0; --i) {
        float az = qDegreesToRadians(az0deg + (az1deg - az0deg) * float(i) / steps);
        poly << QPointF(cx + r0 * std::sin(az), cy - r0 * std::cos(az));
    }
    return poly;
}

void PoseGuideWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const int   side = qMin(width(), height()) - 6;
    const float cx   = width()  / 2.0f;
    const float cy   = height() / 2.0f;
    const float maxR = side / 2.0f;

    // Ring radii — 3 concentric bands
    const float rOuter[3] = {maxR,            maxR * 0.65f, maxR * 0.38f};
    const float rInner[3] = {maxR * 0.65f,    maxR * 0.38f, 0.0f};
    const float rDot[3]   = {(rOuter[0]+rInner[0])*0.5f,
                              (rOuter[1]+rInner[1])*0.5f,
                              (rOuter[2]+rInner[2])*0.5f};

    const float sectorDeg = 360.0f / kAzSectors;

    // ── Background disc ──────────────────────────────────────────────────────
    {
        QRadialGradient bg(cx, cy, maxR);
        bg.setColorAt(0.0, QColor(22, 28, 44));
        bg.setColorAt(1.0, QColor(12, 14, 20));
        p.setBrush(bg);
        p.setPen(QPen(QColor(40, 47, 64), 1.5f));
        p.drawEllipse(QPointF(cx, cy), maxR, maxR);
    }

    // ── Ring separator subtle fill (alternate band shading) ─────────────────
    p.setPen(Qt::NoPen);
    for (int ring = 0; ring < kElRings; ++ring) {
        if (ring == 1) {
            // Mid ring: slightly lighter background
            p.setBrush(QColor(30, 36, 54, 60));
            p.drawEllipse(QPointF(cx, cy), rOuter[ring], rOuter[ring]);
            p.setBrush(QColor(12, 14, 20));
            p.drawEllipse(QPointF(cx, cy), rInner[ring], rInner[ring]);
        }
    }

    // ── Recommend next sector highlight ─────────────────────────────────────
    {
        int bestAz = 0, bestRing = 1;
        if (bestEmptyCell(bestAz, bestRing)) {
            const float az0 = bestAz * sectorDeg;
            const float az1 = az0 + sectorDeg;
            QPolygonF sector = makeAnnularSector(cx, cy,
                rInner[bestRing] + 1.5f, rOuter[bestRing] - 1.5f, az0, az1);
            p.setBrush(QColor(48, 192, 96, 80));
            p.setPen(QPen(QColor(72, 220, 120, 180), 1.5f));
            p.drawPolygon(sector);
        }
    }

    // ── Covered sectors ──────────────────────────────────────────────────────
    p.setPen(Qt::NoPen);
    for (int ring = 0; ring < kElRings; ++ring) {
        for (int az = 0; az < kAzSectors; ++az) {
            if (coverage(az, ring) > 0) {
                const float az0 = az * sectorDeg;
                QPolygonF sector = makeAnnularSector(cx, cy,
                    rInner[ring] + 1.5f, rOuter[ring] - 1.5f, az0, az0 + sectorDeg);
                p.setBrush(QColor(50, 110, 220, 100));
                p.drawPolygon(sector);
            }
        }
    }

    // ── Ring boundary lines ───────────────────────────────────────────────────
    {
        QPen ringPen(QColor(55, 65, 90), 1.0f, Qt::SolidLine);
        p.setBrush(Qt::NoBrush);
        p.setPen(ringPen);
        for (int i = 0; i < kElRings; ++i) {
            p.drawEllipse(QPointF(cx, cy), rOuter[i], rOuter[i]);
        }
        // Centre dot
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(55, 65, 90));
        p.drawEllipse(QPointF(cx, cy), 2.5f, 2.5f);
    }

    // ── Radial sector dividers ────────────────────────────────────────────────
    {
        QPen divPen(QColor(40, 50, 72), 1.0f, Qt::SolidLine);
        p.setPen(divPen);
        for (int i = 0; i < kAzSectors; ++i) {
            const float az = qDegreesToRadians(i * sectorDeg);
            p.drawLine(QPointF(cx, cy),
                       QPointF(cx + maxR * std::sin(az), cy - maxR * std::cos(az)));
        }
    }

    // ── Shot dots ────────────────────────────────────────────────────────────
    for (const ShotRecord &s : shots_) {
        const float az = qDegreesToRadians(s.az);
        const float r  = rDot[elevRing(s.el)];
        const QPointF pt(cx + r * std::sin(az), cy - r * std::cos(az));
        // Glow halo
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(80, 140, 255, 50));
        p.drawEllipse(pt, 8.0f, 8.0f);
        // Filled dot
        p.setBrush(QColor(70, 130, 240));
        p.setPen(QPen(QColor(160, 200, 255), 1.0f));
        p.drawEllipse(pt, 4.5f, 4.5f);
    }

    // ── Live IMU orientation dot ──────────────────────────────────────────────
    if (liveAz_ >= 0.0f) {
        const float az = qDegreesToRadians(liveAz_);
        const float r  = rDot[elevRing(liveEl_)];
        const QPointF pt(cx + r * std::sin(az), cy - r * std::cos(az));
        // Glow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 200, 30, 60));
        p.drawEllipse(pt, 10.0f, 10.0f);
        // Dot
        p.setBrush(QColor(255, 200, 30));
        p.setPen(QPen(Qt::white, 1.5f));
        p.drawEllipse(pt, 5.5f, 5.5f);
    }

    // ── Labels ───────────────────────────────────────────────────────────────
    {
        QFont lf = p.font();
        lf.setPixelSize(9);
        lf.setBold(true);
        p.setFont(lf);
        p.setPen(QColor(140, 160, 190));

        // "N" at top
        p.drawText(QRectF(cx - 8.0f, cy - maxR - 14.0f, 16.0f, 13.0f),
                   Qt::AlignCenter, QStringLiteral("N"));

        // Ring labels
        lf.setBold(false);
        lf.setPixelSize(8);
        p.setFont(lf);
        p.setPen(QColor(90, 108, 136));
        const char *const kRingLabel[3] = {"Lo", "Md", "Hi"};
        for (int i = 0; i < kElRings; ++i) {
            const float x = cx + rDot[i] + 2.0f;
            const float y = cy + 4.5f;
            p.drawText(QPointF(x, y), QString::fromLatin1(kRingLabel[i]));
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  PhotoScanCameraPanel
// ═══════════════════════════════════════════════════════════════════════════

PhotoScanCameraPanel::PhotoScanCameraPanel(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
}

PhotoScanCameraPanel::~PhotoScanCameraPanel()
{
    stopCamera();
}

void PhotoScanCameraPanel::buildUi()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(6);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    // ── Top row: camera selector + start/stop (desktop only) ────────────────
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    {
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        cameraCombo_ = new QComboBox(this);
        cameraCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        cameraCombo_->setMinimumHeight(26);
        cameraCombo_->setStyleSheet(QStringLiteral(
            "QComboBox{ background:#242830; border:1px solid #3a3f4d; border-radius:4px;"
            "  color:#c8d0de; padding:2px 6px; }"
            "QComboBox:focus{ border-color:#4a90d9; }"
            "QComboBox::drop-down{ border:none; width:20px; }"
            "QComboBox QAbstractItemView{ background:#1e2230; border:1px solid #3a3f4d;"
            "  color:#c8d0de; selection-background-color:#2a4a72; }"));

        const auto devices = QMediaDevices::videoInputs();
        if (devices.isEmpty()) {
            cameraCombo_->addItem(tr("No camera detected"), QString());
        } else {
            for (const QCameraDevice &dev : devices)
                cameraCombo_->addItem(dev.description(), dev.id());
        }

        startStopBtn_ = new QPushButton(tr("▶ Start Camera"), this);
        startStopBtn_->setEnabled(!devices.isEmpty());
        startStopBtn_->setMinimumHeight(26);
        startStopBtn_->setStyleSheet(QStringLiteral(
            "QPushButton{ background:#1e3550; border:1px solid #2e5080; border-radius:4px;"
            "  color:#79b8ff; font-weight:600; padding:3px 12px; }"
            "QPushButton:hover{ background:#264060; border-color:#4a90d9; }"
            "QPushButton:pressed{ background:#152840; }"
            "QPushButton:disabled{ background:#1a1d24; color:#404858; border-color:#2a2f3b; }"));

        row->addWidget(cameraCombo_, 1);
        row->addWidget(startStopBtn_);
        mainLayout->addLayout(row);

        connect(cameraCombo_,   QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &PhotoScanCameraPanel::onCameraComboChanged);
        connect(startStopBtn_, &QPushButton::clicked,
                this, &PhotoScanCameraPanel::onStartStopClicked);
    }
#else
    {
        infoPlatformLabel_ = new QLabel(
#  ifdef Q_OS_ANDROID
            tr("Use your camera app to take photos, then tap Add Photos above.\n"
               "The pose guide below shows which angles still need coverage."),
#  else
            tr("Live camera capture is not available on this platform.\n"
               "Add photos manually using the button above."),
#  endif
            this);
        infoPlatformLabel_->setWordWrap(true);
        infoPlatformLabel_->setStyleSheet(QStringLiteral("QLabel{ color:#8898b0; font-size:11px; }"));
        mainLayout->addWidget(infoPlatformLabel_);
    }
#endif

    // ── Two-column content: preview (left) | pose guide (right) ─────────────
    auto *contentRow = new QHBoxLayout;
    contentRow->setSpacing(8);

    // Left: live preview label
    previewLabel_ = new QLabel(this);
    previewLabel_->setAlignment(Qt::AlignCenter);
    previewLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    previewLabel_->setMinimumSize(180, 135);
    previewLabel_->setMaximumHeight(200);
    previewLabel_->setText(tr("No preview"));
    previewLabel_->setStyleSheet(QStringLiteral(
        "QLabel{"
        "  background:#0d0f14;"
        "  color:#3a4252;"
        "  border:1px solid #252830;"
        "  border-radius:6px;"
        "  font-size:12px;"
        "}"));
#if !defined(LASERAPP_USE_QT_MULTIMEDIA)
    previewLabel_->setVisible(false);
#endif
    contentRow->addWidget(previewLabel_, 3);

    // Right: pose guide + next-shot label stacked vertically
    auto *guideCol = new QVBoxLayout;
    guideCol->setSpacing(4);

    poseGuide_ = new PoseGuideWidget(this);
    poseGuide_->setFixedSize(148, 148);
    guideCol->addWidget(poseGuide_, 0, Qt::AlignHCenter);

    nextShotLabel_ = new QLabel(tr("Add photos to see guidance"), this);
    nextShotLabel_->setWordWrap(true);
    nextShotLabel_->setAlignment(Qt::AlignCenter);
    nextShotLabel_->setFixedWidth(148);
    nextShotLabel_->setStyleSheet(QStringLiteral(
        "QLabel{ color:#6aabf0; font-size:10px; font-weight:600;"
        "  background:transparent; border:none; padding:0; }"));
    guideCol->addWidget(nextShotLabel_);

    contentRow->addLayout(guideCol, 0);
    mainLayout->addLayout(contentRow, 1);

    // ── Elevation ring selector ───────────────────────────────────────────────
    {
        auto *elevRow = new QHBoxLayout;
        elevRow->setSpacing(4);

        elevLabel_ = new QLabel(tr("Height:"), this);
        elevLabel_->setStyleSheet(QStringLiteral("QLabel{ color:#8898b0; font-size:11px; }"));
        elevLabel_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        elevRow->addWidget(elevLabel_);

        auto *elevGrp = new QButtonGroup(this);
        const char *const kElLabel[3] = {"Low (↑)", "Mid (→)", "High (↓)"};
        const char *const kElTip[3] = {
            QT_TR_NOOP("Camera low, aimed slightly upward — captures bottom half of object"),
            QT_TR_NOOP("Camera at mid-height, horizontal — captures equator of object"),
            QT_TR_NOOP("Camera high, aimed slightly downward — captures top of object")
        };
        for (int i = 0; i < 3; ++i) {
            elevBtns_[i] = new QPushButton(tr(kElLabel[i]), this);
            elevBtns_[i]->setCheckable(true);
            elevBtns_[i]->setMinimumHeight(24);
            elevBtns_[i]->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            elevBtns_[i]->setToolTip(tr(kElTip[i]));
            elevBtns_[i]->setStyleSheet(QStringLiteral(
                "QPushButton{ background:#1e2230; border:1px solid #30364a; border-radius:3px;"
                "  color:#8898b0; font-size:11px; padding:2px 6px; }"
                "QPushButton:hover{ background:#242a3a; border-color:#4a90d9; color:#c8d0de; }"
                "QPushButton:checked{ background:#1e3550; border-color:#4a90d9; color:#79b8ff; font-weight:600; }"
                "QPushButton:pressed{ background:#162840; }"));
            elevGrp->addButton(elevBtns_[i], i);
            elevRow->addWidget(elevBtns_[i]);
        }
        elevBtns_[1]->setChecked(true);
        mainLayout->addLayout(elevRow);

        connect(elevGrp, &QButtonGroup::idClicked,
                this, &PhotoScanCameraPanel::setElevRing);
    }

    // ── Capture button ────────────────────────────────────────────────────────
    captureBtn_ = new QPushButton(tr("Capture Shot"), this);
    captureBtn_->setEnabled(false);
    captureBtn_->setStyleSheet(QStringLiteral(
        "QPushButton{"
        "  background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
        "    stop:0 #2e6e40, stop:1 #1e5030);"
        "  border:1px solid #1a4828;"
        "  border-radius:4px; color:#a0e8b8;"
        "  font-size:12px; font-weight:700; padding:6px 16px; }"
        "QPushButton:hover{"
        "  background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
        "    stop:0 #3a8050, stop:1 #286040); color:#c8ffdc; }"
        "QPushButton:pressed{ background:#164030; }"
        "QPushButton:disabled{"
        "  background:#1a1d24; color:#384040; border-color:#202428; }"));
#if defined(Q_OS_ANDROID)
    captureBtn_->setMinimumHeight(48);
#else
    captureBtn_->setMinimumHeight(32);
#endif
    mainLayout->addWidget(captureBtn_);

    connect(captureBtn_, &QPushButton::clicked, this, &PhotoScanCameraPanel::onCaptureClicked);
}

void PhotoScanCameraPanel::setElevRing(int ring)
{
    if (ring < 0 || ring >= 3) return;
    currentElRing_ = ring;
    if (elevBtns_[ring])
        elevBtns_[ring]->setChecked(true);
}

void PhotoScanCameraPanel::setCurrentElevationRing(int ring)
{
    setElevRing(ring);
}

void PhotoScanCameraPanel::autoStart()
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (!running_) startCamera();
#endif
}

void PhotoScanCameraPanel::triggerCapture()
{
    onCaptureClicked();
}

QByteArray PhotoScanCameraPanel::currentDeviceId() const
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    return cameraCombo_ ? cameraCombo_->currentData().toByteArray() : QByteArray{};
#else
    return {};
#endif
}

void PhotoScanCameraPanel::setCanvasMode(bool canvas)
{
    autoElev_ = canvas; // enable auto elevation detection on capture

    // In canvas mode every built-in control is hidden so the preview label
    // (and camera feed) fills the entire panel unobstructed.
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (cameraCombo_)            cameraCombo_->setVisible(!canvas);
    if (startStopBtn_)           startStopBtn_->setVisible(!canvas);
#else
    if (infoPlatformLabel_)      infoPlatformLabel_->setVisible(!canvas);
#endif
    if (poseGuide_)              poseGuide_->setVisible(!canvas);
    if (nextShotLabel_)          nextShotLabel_->setVisible(!canvas);
    if (elevLabel_)              elevLabel_->setVisible(!canvas);
    for (auto *b : elevBtns_)    if (b) b->setVisible(!canvas);
    if (captureBtn_)             captureBtn_->setVisible(!canvas);

    if (previewLabel_) {
        if (canvas) {
            previewLabel_->setMaximumHeight(QWIDGETSIZE_MAX);
            previewLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            previewLabel_->setStyleSheet(QStringLiteral(
                "QLabel{ background:#0a0c12; color:#3a4252; border:none; }"));
        } else {
            previewLabel_->setMaximumHeight(200);
            previewLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            previewLabel_->setStyleSheet(QStringLiteral(
                "QLabel{"
                "  background:#0d0f14;"
                "  color:#3a4252;"
                "  border:1px solid #252830;"
                "  border-radius:6px;"
                "  font-size:12px;"
                "}"));
        }
    }
}

void PhotoScanCameraPanel::setShotHistory(const QVector<std::pair<float, float>> &shots)
{
    poseGuide_->resetShots();
    for (const auto &[az, el] : shots)
        poseGuide_->addShot(az, el);
    updateNextShotLabel();
}

void PhotoScanCameraPanel::setLiveOrientation(float azimuthDeg, float elevationDeg)
{
    poseGuide_->setLiveOrientation(azimuthDeg, elevationDeg);
}

void PhotoScanCameraPanel::updateNextShotLabel()
{
    if (!nextShotLabel_) return;

    const float az = poseGuide_->nextBestAzimuth();
    const float el = poseGuide_->nextBestElevation();

    // Map azimuth sector centre to a compass direction name.
    const int sector = static_cast<int>(std::fmod(az + 22.5f, 360.0f) / 45.0f) % 8;
    static const char *const kDir[8] = {
        QT_TR_NOOP("Front"),       QT_TR_NOOP("Front-right"),
        QT_TR_NOOP("Right"),       QT_TR_NOOP("Back-right"),
        QT_TR_NOOP("Back"),        QT_TR_NOOP("Back-left"),
        QT_TR_NOOP("Left"),        QT_TR_NOOP("Front-left"),
    };
    const QString dirStr = tr(kDir[sector]);

    QString elStr;
    if (el < -12.0f)      elStr = tr("low (aim camera up)");
    else if (el > 12.0f)  elStr = tr("high (aim camera down)");
    else                   elStr = tr("mid-height (horizontal)");

    nextShotLabel_->setText(tr("📍 Next: Walk to %1 side, hold camera %2").arg(dirStr, elStr));
}

// ─── Desktop camera control ──────────────────────────────────────────────────

// ─── Qt Multimedia slots ─────────────────────────────────────────────────────

#if defined(LASERAPP_USE_QT_MULTIMEDIA)

void PhotoScanCameraPanel::onCameraComboChanged(int index)
{
    if (running_) stopCamera();

    // Emit FOV estimate for the newly selected camera so the dialog can
    // pre-fill its FOV spin box without waiting for camera start.
    const QString desc = cameraCombo_ ? cameraCombo_->itemText(index) : QString{};
    const float fov = fovForDevice(desc);
    emit fovEstimated(fov);  // 0 = unknown; dialog uses its own default
}

void PhotoScanCameraPanel::onStartStopClicked()
{
    if (running_)
        stopCamera();
    else
        startCamera();
}

void PhotoScanCameraPanel::startCamera()
{
    if (running_ || !cameraCombo_) return;

    const QByteArray deviceId = cameraCombo_->currentData().toByteArray();

    // Find matching device
    QCameraDevice selectedDevice;
    for (const QCameraDevice &dev : QMediaDevices::videoInputs()) {
        if (dev.id() == deviceId) {
            selectedDevice = dev;
            break;
        }
    }
    if (selectedDevice.isNull()) {
        previewLabel_->setText(tr("Camera not found."));
        return;
    }

    camera_  = new QCamera(selectedDevice, this);
    session_ = new QMediaCaptureSession(this);
    sink_    = new QVideoSink(this);

    session_->setCamera(camera_);
    session_->setVideoSink(sink_);

    connect(sink_, &QVideoSink::videoFrameChanged,
            this,  &PhotoScanCameraPanel::onVideoFrameChanged,
            Qt::QueuedConnection);

    camera_->start();
    running_ = true;
    emit cameraStateChanged(true);

    startStopBtn_->setText(tr("⏹ Stop Camera"));
    captureBtn_->setEnabled(true);
    previewLabel_->setText(tr("Starting…"));
}

void PhotoScanCameraPanel::stopCamera()
{
    if (!running_) return;

    if (camera_) {
        camera_->stop();
        camera_->deleteLater();
        camera_ = nullptr;
    }
    if (session_) {
        session_->deleteLater();
        session_ = nullptr;
    }
    if (sink_) {
        sink_->deleteLater();
        sink_ = nullptr;
    }

    running_ = false;
    emit cameraStateChanged(false);
    currentFrame_ = QImage();

    if (startStopBtn_) startStopBtn_->setText(tr("▶ Start Camera"));
    captureBtn_->setEnabled(false);
    previewLabel_->setText(tr("No preview"));
}

void PhotoScanCameraPanel::onVideoFrameChanged(const QVideoFrame &frame)
{
    if (!frame.isValid()) return;

    QImage img = frame.toImage();
    if (img.isNull()) return;

    currentFrame_ = img;

    // Scale to fit the preview label without blocking — toImage() is already
    // on the GUI thread (Qt::QueuedConnection), so this is safe.
    const QSize labelSz = previewLabel_->size();
    if (labelSz.isValid()) {
        previewLabel_->setPixmap(
            QPixmap::fromImage(img.scaled(labelSz, Qt::KeepAspectRatio,
                                          Qt::SmoothTransformation)));
    }
}

#else // !LASERAPP_USE_QT_MULTIMEDIA

void PhotoScanCameraPanel::startCamera()  {}
void PhotoScanCameraPanel::stopCamera()   {}

#endif // LASERAPP_USE_QT_MULTIMEDIA

// ─── Capture ─────────────────────────────────────────────────────────────────

void PhotoScanCameraPanel::onCaptureClicked()
{
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    if (currentFrame_.isNull()) return;

    const QImage frame = currentFrame_;

    // Auto-detect elevation from image content when manual buttons are hidden.
    // Falls back to currentElRing_ (default: Mid) if frame analysis is inconclusive.
    if (autoElev_) setElevRing(detectElevRingFromFrame(frame));

    // Azimuth: use the pose guide's recommended next position so the dialog
    // can record where in the hemisphere this shot best fills the gap.
    const float suggestedAz = poseGuide_->nextBestAzimuth();
    const float elDeg       = kElDeg[currentElRing_];

    // Desktop has no orientation sensor: record the shot at the suggested
    // position so the guide advances, but mark hasImu=false so the dialog
    // does NOT store it as real IMU metadata for the SfM pipeline.
    poseGuide_->addShot(suggestedAz, elDeg);
    updateNextShotLabel();

    emit shotCaptured(frame, elDeg, suggestedAz, /*hasImu=*/false);
#endif
    // Android: captureBtn_ is never enabled (no live stream), so this slot
    // is never invoked on Android. No dead code or unused-variable risk.
}

} // namespace laserapp
