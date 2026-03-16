// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Full-screen photogrammetry dialog.
// The camera preview fills the entire window; all controls are semi-transparent
// overlay panels positioned with move() / raise() — no layout manager involvement.

#include "pch.h"
#include "photo_scan_dialog.h"
#include "photo_scan_camera_panel.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QFuture>
#include <QFutureWatcher>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_ANDROID
#  include "android_orientation_bridge.h"
#  include "android_camera_fov_bridge.h"
#endif

namespace {
constexpr int kPhotoPathRole = Qt::UserRole;
constexpr int kPhotoImuRole  = Qt::UserRole + 1;

// Geometry constants for overlay positioning (all in logical pixels)
constexpr int kTopBarH      = 46;
constexpr int kBottomBarH   = 74;
constexpr int kLeftPanelW   = 228;
constexpr int kRightPanelW  = 190;
constexpr int kMargin       = 10;
constexpr int kAdvMaxW      = 460;

// Semi-transparent overlay panel background stylesheet
const char *kPanelSS =
    "background:rgba(10,13,22,210);"
    "border:1px solid rgba(70,88,118,140);"
    "border-radius:10px;";

const char *kDimTextSS =
    "color:#687888; font-size:10px; background:transparent; border:none;";

// Adds a drop-shadow effect to an overlay panel
static void addShadow(QWidget *w)
{
    auto *fx = new QGraphicsDropShadowEffect(w);
    fx->setBlurRadius(22);
    fx->setColor(QColor(0, 0, 0, 170));
    fx->setOffset(0, 4);
    w->setGraphicsEffect(fx);
}

} // namespace

// ─── Constructor / Destructor ─────────────────────────────────────────────────

PhotoScanDialog::PhotoScanDialog(QWidget *parent)
    : QDialog(parent)
    , cancelRequested_(QSharedPointer<std::atomic<bool>>::create(false))
{
    setWindowTitle(tr("Photo Scan to 3D Mesh"));
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);

    buildUi();

    // Resize to fill the parent window once the event loop starts
    QTimer::singleShot(0, this, [this]() {
        QRect target;
        if (parentWidget()) {
            target = parentWidget()->geometry();
        } else {
            QScreen *s = screen();
            if (!s) s = QGuiApplication::primaryScreen();
            if (s) target = s->availableGeometry();
        }
        if (!target.isEmpty()) setGeometry(target);
        repositionOverlays();
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
        cameraPanel_->autoStart();
        // After the primary camera registers its device, discover extra cameras.
        QTimer::singleShot(1200, this, [this]() {
            if (!orchestrator_) return;
            orchestrator_->refreshLocalCameras(cameraPanel_->currentDeviceId());
            if (orchestrator_->totalCount() > 0) {
                orchestrator_->startAll();
                updateCameraRigBar();
                repositionOverlays();
            }
        });
#endif
    });

#ifdef Q_OS_ANDROID
    sensorTimer_ = new QTimer(this);
    sensorTimer_->setInterval(250);
    connect(sensorTimer_, &QTimer::timeout, this, &PhotoScanDialog::refreshSensorGuidance);
    setSensorGuidanceEnabled(true);
#endif

    connect(&watcher_, &QFutureWatcher<ReconResult>::finished,
            this, &PhotoScanDialog::onReconstructFinished);
}

PhotoScanDialog::~PhotoScanDialog()
{
    disconnect(&watcher_, &QFutureWatcher<ReconResult>::finished,
               this, &PhotoScanDialog::onReconstructFinished);
    cancelRequested_->store(true, std::memory_order_release);
#ifdef Q_OS_ANDROID
    setSensorGuidanceEnabled(false);
#endif
}

QString PhotoScanDialog::resultName() const
{
    const QString n = objectNameEdit_ ? objectNameEdit_->text().trimmed() : QString{};
    return n.isEmpty() ? tr("Photo Scan") : n;
}

// ─── buildUi ─────────────────────────────────────────────────────────────────

void PhotoScanDialog::buildUi()
{
    // Base stylesheet — inherited by all overlay child widgets
    setStyleSheet(QStringLiteral(
        "QLabel    { color:#b8c4d4; }"
        "QLineEdit { background:rgba(18,22,32,0.9); border:1px solid rgba(70,85,120,0.5);"
        "            border-radius:5px; color:#dce4f0; padding:3px 7px; }"
        "QLineEdit:focus { border-color:#4a90d9; }"
        "QDoubleSpinBox { background:rgba(18,22,32,0.9); border:1px solid rgba(70,85,120,0.5);"
        "                 border-radius:5px; color:#dce4f0; padding:2px 6px; }"
        "QDoubleSpinBox:focus { border-color:#4a90d9; }"
        "QListWidget { background:rgba(8,10,16,0.88); border:1px solid rgba(50,62,90,0.5);"
        "              border-radius:6px; color:#c0cce0; }"
        "QListWidget::item { padding:3px 5px; border-radius:3px; }"
        "QListWidget::item:hover { background:rgba(55,75,115,0.28); }"
        "QListWidget::item:selected { background:rgba(45,95,175,0.55); color:#ddeeff; }"
        "QCheckBox { color:#a8b8cc; spacing:7px; }"
        "QCheckBox::indicator { width:15px; height:15px; border-radius:4px;"
        "  border:1px solid rgba(75,95,125,0.65); background:rgba(18,22,32,0.85); }"
        "QCheckBox::indicator:checked { background:#3a80d0; border-color:#4a90e0; }"
        "QPushButton { background:rgba(26,32,50,0.9); border:1px solid rgba(65,80,112,0.5);"
        "              border-radius:5px; color:#b0bedd; padding:4px 12px; }"
        "QPushButton:hover { background:rgba(36,46,72,0.95); border-color:#4a90d9; color:#d8eaff; }"
        "QPushButton:pressed { background:rgba(15,20,36,0.95); }"
        "QPushButton:disabled { color:rgba(70,82,106,0.65); border-color:rgba(44,52,72,0.42); }"
        "QToolButton { background:transparent; border:none; color:#6888a8; }"
        "QToolButton:hover { color:#90b4d0; }"
        "QProgressBar { background:rgba(18,22,32,0.75); border:none; border-radius:3px; }"
        "QProgressBar::chunk { background:qlineargradient(x1:0,y1:0,x2:1,y2:0,"
        "  stop:0 #3270c8,stop:1 #60aae8); border-radius:3px; }"
        "QScrollBar:vertical { background:transparent; width:4px; }"
        "QScrollBar::handle:vertical { background:rgba(70,88,118,0.55); border-radius:2px; }"
    ));

    // ── Camera panel: fills entire dialog background ─────────────────────────
    cameraPanel_ = new laserapp::PhotoScanCameraPanel(this);
    cameraPanel_->setCanvasMode(true);   // hide built-in controls; preview fills panel
    cameraPanel_->setGeometry(rect());
    cameraPanel_->lower();   // everything else overlays on top
    connect(cameraPanel_, &laserapp::PhotoScanCameraPanel::shotCaptured,
            this, &PhotoScanDialog::onCapturedFromCamera);
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
    connect(cameraPanel_, &laserapp::PhotoScanCameraPanel::fovEstimated,
            this, [this](float fov) {
        if (!fovSpin_) return;
        if (fov > 0.0f) {
            fovSpin_->setValue(double(fov));
            fovSpin_->setToolTip(tr(
                "Camera FOV auto-detected from model name: %1°.\n"
                "You can still adjust this manually.").arg(fov, 0, 'f', 1));
        } else {
            fovSpin_->setToolTip(tr(
                "FOV could not be detected for this camera.\n"
                "75° suits most built-in webcams. Bundle adjustment\n"
                "refines this value automatically."));
        }
    });
    connect(cameraPanel_, &laserapp::PhotoScanCameraPanel::cameraStateChanged,
            this, [this](bool running) {
        if (captureShotBtn_) captureShotBtn_->setEnabled(running);
    });
#endif

    // Multi-camera rig orchestrator (manages all extra sources: local + network).
    orchestrator_ = new laserapp::ScanOrchestrator(this);
    connect(orchestrator_, &laserapp::ScanOrchestrator::burstCaptured,
            this, &PhotoScanDialog::onBurstCaptured);
    connect(orchestrator_, &laserapp::ScanOrchestrator::captureFlashRequested,
            this, &PhotoScanDialog::showCaptureFlash);

    // Scan illuminator (flash/laser/IR — Arduino or ESP32, managed by dialog).
    illuminator_ = new laserapp::ScanIlluminator(this);
    orchestrator_->setIlluminator(illuminator_);

    // ── TOP BAR ──────────────────────────────────────────────────────────────
    {
        topBar_ = new QWidget(this);
        topBar_->setObjectName(QStringLiteral("TopBar"));
        topBar_->setAttribute(Qt::WA_StyledBackground, true);
        topBar_->setStyleSheet(QStringLiteral(
            "QWidget#TopBar {"
            "  background:rgba(8,10,18,0.90);"
            "  border-bottom:1px solid rgba(55,70,98,0.38);"
            "}"));
        topBar_->setFixedHeight(kTopBarH);

        auto *row = new QHBoxLayout(topBar_);
        row->setContentsMargins(14, 0, 10, 0);
        row->setSpacing(10);

        auto *dot = new QLabel(QStringLiteral("●"), topBar_);
        dot->setStyleSheet(QStringLiteral("color:#4a90d9; font-size:9px; border:none;"));
        row->addWidget(dot);

        titleLabel_ = new QLabel(tr("Photo Scan to 3D Mesh"), topBar_);
        titleLabel_->setStyleSheet(QStringLiteral(
            "color:#dce4f2; font-size:14px; font-weight:700; border:none;"));
        row->addWidget(titleLabel_);
        row->addSpacing(8);

        auto *tipsLbl = new QLabel(
            tr("Walk around the object taking 10–30 overlapping photos. "
               "Avoid reflective or transparent surfaces."),
            topBar_);
        tipsLbl->setStyleSheet(QStringLiteral(
            "color:#5a7a96; font-size:10px; border:none; background:transparent;"));
        row->addWidget(tipsLbl, 1);

        photoCountBadge_ = new QLabel(tr("0 photos"), topBar_);
        photoCountBadge_->setStyleSheet(QStringLiteral(
            "color:#70b0ff; font-size:11px; font-weight:600; border:none;"
            "background:rgba(25,55,100,0.55); border-radius:10px; padding:2px 10px;"));
        row->addWidget(photoCountBadge_);
        row->addSpacing(4);

        closeBtn_ = new QToolButton(topBar_);
        closeBtn_->setText(QStringLiteral("✕"));
        closeBtn_->setFixedSize(28, 28);
        closeBtn_->setStyleSheet(QStringLiteral(
            "QToolButton { background:rgba(72,24,24,0.55); border:1px solid rgba(130,55,55,0.42);"
            "  border-radius:14px; color:#d87878; font-size:12px; font-weight:700; }"
            "QToolButton:hover { background:rgba(110,32,32,0.75); color:#ffaaaa; }"));
        connect(closeBtn_, &QToolButton::clicked, this, &QDialog::reject);
        row->addWidget(closeBtn_);
    }

    // ── LEFT PANEL (photo list) ───────────────────────────────────────────────
    {
        leftPanel_ = new QWidget(this);
        leftPanel_->setAttribute(Qt::WA_StyledBackground, true);
        leftPanel_->setObjectName(QStringLiteral("LeftPanel"));
        leftPanel_->setStyleSheet(QStringLiteral("QWidget#LeftPanel { %1 }").arg(kPanelSS));
        leftPanel_->setFixedWidth(kLeftPanelW);
        addShadow(leftPanel_);

        auto *vl = new QVBoxLayout(leftPanel_);
        vl->setContentsMargins(10, 10, 10, 10);
        vl->setSpacing(6);

        auto *hdrRow = new QHBoxLayout;
        hdrRow->setContentsMargins(0, 0, 0, 0);
        hdrRow->setSpacing(4);
        auto *hdr = new QLabel(tr("CAMERAS"), leftPanel_);
        hdr->setStyleSheet(QStringLiteral(
            "color:#5a7a96; font-size:9px; font-weight:700; letter-spacing:1px;"
            "border:none; background:transparent;"));
        hdrRow->addWidget(hdr);
        hdrRow->addStretch(1);
        // "+" button — add a network camera (Android, IP cam, WiFi DSLR, ESP32-CAM)
        auto *addCamBtn = new QPushButton(tr("+ 📱"), leftPanel_);
        addCamBtn->setFixedSize(44, 16);
        addCamBtn->setFlat(true);
        addCamBtn->setToolTip(tr("Add a network camera (Android, iPhone, WiFi DSLR, IP cam, ESP32-CAM)"));
        addCamBtn->setStyleSheet(QStringLiteral(
            "QPushButton { color:#4a90d9; font-size:9px; border:none; background:transparent; padding:0; }"
            "QPushButton:hover { color:#80c0ff; }"));
        connect(addCamBtn, &QPushButton::clicked, this, &PhotoScanDialog::onAddNetworkCamera);
        hdrRow->addWidget(addCamBtn);
        vl->addLayout(hdrRow);

        // Camera rig live-preview bar — populated after extra cameras start.
        cameraRigBar_ = new QWidget(leftPanel_);
        cameraRigBar_->setVisible(false);
        vl->addWidget(cameraRigBar_);

        photoList_ = new QListWidget(leftPanel_);
        photoList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        photoList_->setIconSize(QSize(52, 40));
        photoList_->setSpacing(1);
        vl->addWidget(photoList_, 1);

        auto *btnRow = new QHBoxLayout;
        btnRow->setSpacing(5);
        addPhotosBtn_ = new QPushButton(tr("+ Add"), leftPanel_);
        addPhotosBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { background:rgba(18,42,78,0.88); border:1px solid rgba(45,90,168,0.55);"
            "  border-radius:4px; color:#70b2ff; font-weight:600; font-size:11px;"
            "  padding:4px 8px; }"
            "QPushButton:hover { background:rgba(26,55,98,0.92); border-color:#4a90d9; }"
            "QPushButton:pressed { background:rgba(12,32,62,0.92); }"));
        removeBtn_ = new QPushButton(tr("Remove"), leftPanel_);
        removeBtn_->setEnabled(false);
        clearBtn_  = new QPushButton(tr("Clear"), leftPanel_);
        btnRow->addWidget(addPhotosBtn_, 2);
        btnRow->addWidget(removeBtn_, 1);
        btnRow->addWidget(clearBtn_, 1);
        vl->addLayout(btnRow);
    }

    // ── RIGHT PANEL (pose guide + elevation) ──────────────────────────────────
    // We create a standalone PoseGuideWidget and elevation buttons in this
    // overlay. The dialog syncs both this guide and cameraPanel_'s guide
    // together whenever shots change.
    {
        rightPanel_ = new QWidget(this);
        rightPanel_->setAttribute(Qt::WA_StyledBackground, true);
        rightPanel_->setObjectName(QStringLiteral("RightPanel"));
        rightPanel_->setStyleSheet(QStringLiteral("QWidget#RightPanel { %1 }").arg(kPanelSS));
        rightPanel_->setFixedWidth(kRightPanelW);
        addShadow(rightPanel_);

        auto *vl = new QVBoxLayout(rightPanel_);
        vl->setContentsMargins(10, 10, 10, 10);
        vl->setSpacing(6);

        auto *hdr = new QLabel(tr("COVERAGE MAP"), rightPanel_);
        hdr->setStyleSheet(QStringLiteral(
            "color:#5a7a96; font-size:9px; font-weight:700; letter-spacing:1px;"
            "border:none; background:transparent;"));
        vl->addWidget(hdr);

        // Standalone pose guide owned by this panel
        ownPoseGuide_ = new laserapp::PoseGuideWidget(rightPanel_);
        ownPoseGuide_->setFixedSize(164, 164);
        vl->addWidget(ownPoseGuide_, 0, Qt::AlignHCenter);

        ownNextShotLabel_ = new QLabel(rightPanel_);
        ownNextShotLabel_->setAlignment(Qt::AlignCenter);
        ownNextShotLabel_->setWordWrap(true);
        ownNextShotLabel_->setStyleSheet(QStringLiteral(
            "color:#5ea8e8; font-size:10px; font-weight:600;"
            "border:none; background:transparent;"));
        ownNextShotLabel_->setFixedWidth(164);
        vl->addWidget(ownNextShotLabel_, 0, Qt::AlignHCenter);

#ifdef Q_OS_ANDROID
        vl->addSpacing(6);
        sensorGuideLabel_ = new QLabel(tr("Waiting for sensor..."), rightPanel_);
        sensorGuideLabel_->setWordWrap(true);
        sensorGuideLabel_->setStyleSheet(kDimTextSS);
        vl->addWidget(sensorGuideLabel_);
#endif
        vl->addStretch(1);
    }

    // ── BOTTOM BAR ────────────────────────────────────────────────────────────
    {
        bottomBar_ = new QWidget(this);
        bottomBar_->setObjectName(QStringLiteral("BottomBar"));
        bottomBar_->setAttribute(Qt::WA_StyledBackground, true);
        bottomBar_->setStyleSheet(QStringLiteral(
            "QWidget#BottomBar {"
            "  background:rgba(8,10,18,0.90);"
            "  border-top:1px solid rgba(55,70,98,0.40);"
            "}"));
        bottomBar_->setFixedHeight(kBottomBarH);

        auto *row = new QHBoxLayout(bottomBar_);
        row->setContentsMargins(14, 8, 14, 8);
        row->setSpacing(8);

        // Object name
        auto *nameLbl = new QLabel(tr("Name:"), bottomBar_);
        nameLbl->setStyleSheet(QStringLiteral("color:#708898; font-size:11px; border:none;"));
        nameLbl->setFixedWidth(38);
        row->addWidget(nameLbl);
        objectNameEdit_ = new QLineEdit(bottomBar_);
        objectNameEdit_->setPlaceholderText(tr("Untitled scan"));
        objectNameEdit_->setFixedWidth(165);
        objectNameEdit_->setFixedHeight(28);
        row->addWidget(objectNameEdit_);

        // Advanced toggle
        advToggleBtn_ = new QToolButton(bottomBar_);
        advToggleBtn_->setText(tr("⚙ Options"));
        advToggleBtn_->setCheckable(true);
        advToggleBtn_->setFixedHeight(28);
        advToggleBtn_->setStyleSheet(QStringLiteral(
            "QToolButton { background:rgba(22,28,44,0.82);"
            "  border:1px solid rgba(65,80,110,0.52); border-radius:5px;"
            "  color:#6888a8; font-size:11px; padding:4px 10px; }"
            "QToolButton:hover { border-color:#4a90d9; color:#90b4d2; }"
            "QToolButton:checked { border-color:#4a90d9; color:#70b0ff;"
            "  background:rgba(18,42,80,0.75); }"));
        connect(advToggleBtn_, &QToolButton::toggled,
                this, &PhotoScanDialog::setAdvancedVisible);
        row->addWidget(advToggleBtn_);
        row->addSpacing(8);

        // Capture button — fires all cameras simultaneously.
        captureShotBtn_ = new QPushButton(tr("📷  Capture"), bottomBar_);
        captureShotBtn_->setFixedHeight(34);
        captureShotBtn_->setEnabled(false);
        captureShotBtn_->setToolTip(tr("Capture a shot from all connected cameras at once."));
        captureShotBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "  stop:0 #1e4a80,stop:1 #142e5a);"
            "  border:1px solid #1a3868; border-radius:5px;"
            "  color:#70a8e8; font-size:12px; font-weight:600; padding:4px 14px; }"
            "QPushButton:hover { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "  stop:0 #2a5a96,stop:1 #1c3e70); color:#a0c8ff; }"
            "QPushButton:pressed { background:#0e2248; }"
            "QPushButton:disabled { background:rgba(18,24,40,0.72);"
            "  color:rgba(50,72,110,0.65); border-color:rgba(30,48,78,0.42); }"));
        connect(captureShotBtn_, &QPushButton::clicked,
                this, &PhotoScanDialog::onCaptureAll);
        row->addWidget(captureShotBtn_);
        row->addStretch(1);

        // Progress bar (slim strip)
        progressBar_ = new QProgressBar(bottomBar_);
        progressBar_->setRange(0, 100);
        progressBar_->setValue(0);
        progressBar_->setVisible(false);
        progressBar_->setTextVisible(false);
        progressBar_->setFixedHeight(3);
        progressBar_->setFixedWidth(130);
        row->addWidget(progressBar_);

        // Status label
        statusLabel_ = new QLabel(bottomBar_);
        statusLabel_->setStyleSheet(QStringLiteral(
            "color:#6a8898; font-size:10px; border:none;"));
        statusLabel_->setWordWrap(false);
        statusLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        row->addWidget(statusLabel_, 1);

        // Cancel Reconstruction
        cancelReconBtn_ = new QPushButton(tr("Cancel"), bottomBar_);
        cancelReconBtn_->setVisible(false);
        cancelReconBtn_->setFixedHeight(34);
        cancelReconBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { background:rgba(55,18,18,0.8);"
            "  border:1px solid rgba(115,45,45,0.65);"
            "  border-radius:5px; color:#d86868; font-weight:600; padding:4px 14px; }"
            "QPushButton:hover { background:rgba(78,22,22,0.92); border-color:#b04040; }"
            "QPushButton:pressed { background:rgba(38,12,12,0.92); }"));
        connect(cancelReconBtn_, &QPushButton::clicked, this, [this]() {
            cancelRequested_->store(true, std::memory_order_release);
            cancelReconBtn_->setEnabled(false);
            statusLabel_->setText(tr("Cancelling…"));
        });
        row->addWidget(cancelReconBtn_);

        // Reconstruct CTA
        reconstructBtn_ = new QPushButton(tr("Reconstruct 3D  ▶"), bottomBar_);
        reconstructBtn_->setEnabled(false);
        reconstructBtn_->setFixedHeight(38);
        reconstructBtn_->setMinimumWidth(165);
        reconstructBtn_->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "    stop:0 #3675cc,stop:1 #254ea8);"
            "  border:1px solid #1c3e8a; border-radius:6px;"
            "  color:#ffffff; font-size:13px; font-weight:700; padding:5px 18px; }"
            "QPushButton:hover {"
            "  background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "    stop:0 #4485dc,stop:1 #3060ba); }"
            "QPushButton:pressed { background:#1a3880; }"
            "QPushButton:disabled { background:rgba(22,28,50,0.72);"
            "  color:rgba(72,85,115,0.72); border-color:rgba(36,46,78,0.52); }"));
        connect(reconstructBtn_, &QPushButton::clicked, this, &PhotoScanDialog::onReconstruct);
        row->addWidget(reconstructBtn_);

        // "Use Mesh" — shown after a successful reconstruction
        auto *useMeshBtn = new QPushButton(tr("Use Mesh  ✓"), bottomBar_);
        useMeshBtn->setObjectName(QStringLiteral("UseMeshBtn"));
        useMeshBtn->setVisible(false);
        useMeshBtn->setFixedHeight(38);
        useMeshBtn->setMinimumWidth(120);
        useMeshBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "  stop:0 #286838,stop:1 #1a4a28);"
            "  border:1px solid #164022; border-radius:6px;"
            "  color:#90e8b0; font-size:13px; font-weight:700; padding:5px 14px; }"
            "QPushButton:hover { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "  stop:0 #347848,stop:1 #225834); color:#b8f8cc; }"
            "QPushButton:pressed { background:#123820; }"));
        connect(useMeshBtn, &QPushButton::clicked, this, &QDialog::accept);
        row->addWidget(useMeshBtn);

        auto *discardBtn = new QPushButton(tr("Discard"), bottomBar_);
        discardBtn->setObjectName(QStringLiteral("DiscardBtn"));
        discardBtn->setVisible(false);
        discardBtn->setFixedHeight(38);
        discardBtn->setStyleSheet(QStringLiteral(
            "QPushButton { color:#7888a0; background:rgba(18,22,36,0.82);"
            "  border:1px solid rgba(52,64,92,0.55); border-radius:6px;"
            "  padding:5px 12px; }"
            "QPushButton:hover { color:#aabace; border-color:#9999bb; }"));
        connect(discardBtn, &QPushButton::clicked, this, [this]() {
            mesh_ = {};
            reconstructBtn_->setVisible(true);
            auto *useMesh = findChild<QPushButton*>(QStringLiteral("UseMeshBtn"));
            auto *discard = findChild<QPushButton*>(QStringLiteral("DiscardBtn"));
            if (useMesh) useMesh->setVisible(false);
            if (discard) discard->setVisible(false);
            statusLabel_->clear();
            progressBar_->setValue(0);
        });
        row->addWidget(discardBtn);
    }

    // ── ADVANCED PANEL (collapsible, floats above the bottom bar) ────────────
    {
        advPanel_ = new QWidget(this);
        advPanel_->setObjectName(QStringLiteral("AdvPanel"));
        advPanel_->setAttribute(Qt::WA_StyledBackground, true);
        advPanel_->setStyleSheet(QStringLiteral("QWidget#AdvPanel { %1 }").arg(kPanelSS));
        advPanel_->setVisible(false);
        addShadow(advPanel_);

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

        // ── Scan Illuminator (Arduino/ESP32 flash+laser control) ──────────────────────────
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
    }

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

    // Capture flash overlay — covers entire dialog briefly on each capture burst.
    captureFlashOverlay_ = new QWidget(this);
    captureFlashOverlay_->setAttribute(Qt::WA_TransparentForMouseEvents);
    captureFlashOverlay_->setStyleSheet(QStringLiteral("background:#ffffd4;"));
    {
        auto *effect = new QGraphicsOpacityEffect(captureFlashOverlay_);
        effect->setOpacity(0.0);
        captureFlashOverlay_->setGraphicsEffect(effect);
    }
    captureFlashOverlay_->setGeometry(rect());
    captureFlashOverlay_->hide();

    // ── Wire shared signals ───────────────────────────────────────────────────
    connect(addPhotosBtn_,  &QPushButton::clicked, this, &PhotoScanDialog::onAddPhotos);
    connect(removeBtn_,     &QPushButton::clicked, this, &PhotoScanDialog::onRemoveSelected);
    connect(clearBtn_,      &QPushButton::clicked, this, &PhotoScanDialog::onClearPhotos);
    connect(photoList_, &QListWidget::itemSelectionChanged,
            this, &PhotoScanDialog::onListSelectionChanged);

#ifdef Q_OS_ANDROID
    refreshSensorGuidance();
#endif
}

// ─── Layout / Resize ─────────────────────────────────────────────────────────

void PhotoScanDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if (cameraPanel_) cameraPanel_->setGeometry(rect());
    if (captureFlashOverlay_) captureFlashOverlay_->setGeometry(rect());
    repositionOverlays();
}

void PhotoScanDialog::repositionOverlays()
{
    const int W = width();
    const int H = height();

    if (topBar_) {
        topBar_->setFixedWidth(W);
        topBar_->move(0, 0);
        topBar_->raise();
    }
    if (bottomBar_) {
        bottomBar_->setFixedWidth(W);
        bottomBar_->move(0, H - kBottomBarH);
        bottomBar_->raise();
    }

    const int contentTop = kTopBarH + kMargin;
    const int contentBot = H - kBottomBarH - kMargin;
    const int availH     = contentBot - contentTop;

    if (leftPanel_) {
        const int rigExtra = (cameraRigBar_ && cameraRigBar_->isVisible()) ? 70 : 0;
        leftPanel_->setFixedHeight(qBound(200, availH, 560 + rigExtra));
        leftPanel_->move(kMargin, contentTop);
        leftPanel_->raise();
    }
    if (rightPanel_) {
        rightPanel_->setFixedHeight(qBound(200, availH, 500));
        rightPanel_->move(W - kRightPanelW - kMargin, contentTop);
        rightPanel_->raise();
    }
    if (advPanel_ && advVisible_) {
        advPanel_->adjustSize();
        const int aw = qMin(kAdvMaxW, W - kLeftPanelW - kRightPanelW - kMargin * 4);
        advPanel_->setFixedWidth(qMax(280, aw));
        advPanel_->adjustSize();
        advPanel_->move(W - advPanel_->width() - kRightPanelW - kMargin * 2,
                         H - kBottomBarH - advPanel_->height() - kMargin);
        advPanel_->raise();
    }
}

void PhotoScanDialog::setAdvancedVisible(bool visible)
{
    advVisible_ = visible;
    if (advPanel_) {
        advPanel_->setVisible(visible);
        if (visible) {
            repositionOverlays();
            advPanel_->raise();
        }
    }
}

void PhotoScanDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) { reject(); return; }
    QDialog::keyPressEvent(event);
}

// ─── Photo-count badge ────────────────────────────────────────────────────────

void PhotoScanDialog::updatePhotoCountBadge()
{
    if (!photoCountBadge_) return;
    const int n = photoList_ ? photoList_->count() : 0;
    photoCountBadge_->setText(tr("%n photo(s)", nullptr, n));
}

// ─── Shared shot-history sync ─────────────────────────────────────────────────

void PhotoScanDialog::syncShotHistoryToPoseGuides()
{
    QVector<std::pair<float, float>> history;
    for (int i = 0; i < photoList_->count(); ++i) {
        const QVariant v = photoList_->item(i)->data(kPhotoImuRole);
        if (!v.isValid()) continue;
        const QVariantMap imu = v.toMap();
        history.append({float(imu.value(QStringLiteral("yawDeg")).toDouble()),
                         float(imu.value(QStringLiteral("pitchDeg")).toDouble())});
    }
    // Sync into the camera panel's internal pose guide
    if (cameraPanel_) cameraPanel_->setShotHistory(history);
    // Sync into the right-panel overlay's standalone pose guide
    if (ownPoseGuide_) {
        ownPoseGuide_->resetShots();
        for (const auto &[az, el] : history)
            ownPoseGuide_->addShot(az, el);
        updateOwnNextShotLabel();
        ownPoseGuide_->update();
    }
}

void PhotoScanDialog::updateOwnNextShotLabel()
{
    if (!ownPoseGuide_ || !ownNextShotLabel_) return;
    const float az = ownPoseGuide_->nextBestAzimuth();
    const float el = ownPoseGuide_->nextBestElevation();
    const QString ring = (el < -5.0f) ? tr("low") : (el > 5.0f ? tr("high") : tr("middle"));
    ownNextShotLabel_->setText(
        tr("Next: %1° — %2 ring").arg(qRound(az)).arg(ring));
}

// ─── Static thumbnail loader ──────────────────────────────────────────────────

// static
QPixmap PhotoScanDialog::loadThumbnail(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize full = reader.size();
    if (full.isValid() && (full.width() > 320 || full.height() > 240))
        reader.setScaledSize(full.scaled(320, 240, Qt::KeepAspectRatio));
    const QImage img = reader.read();
    if (img.isNull()) return {};
    return QPixmap::fromImage(
        img.scaled(80, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

// ─── Slots ────────────────────────────────────────────────────────────────────

void PhotoScanDialog::onAddPhotos()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this,
        tr("Select Photos"),
        QString(),
        tr("Images (*.jpg *.jpeg *.png *.webp *.bmp *.tif *.tiff);;All Files (*)"));

    for (const auto &f : files) {
        bool dup = false;
        for (int i = 0; i < photoList_->count(); ++i)
            if (photoList_->item(i)->data(kPhotoPathRole).toString() == f) { dup = true; break; }
        if (dup) continue;

        auto *item = new QListWidgetItem(QFileInfo(f).fileName(), photoList_);
        item->setToolTip(f);
        item->setData(kPhotoPathRole, f);
#ifdef Q_OS_ANDROID
        float pitchDeg = 0.0f, rollDeg = 0.0f, yawDeg = 0.0f;
        if (laserapp::AndroidOrientationBridge::latestDegrees(pitchDeg, rollDeg, yawDeg)) {
            QVariantMap imu;
            imu.insert(QStringLiteral("pitchDeg"), pitchDeg);
            imu.insert(QStringLiteral("rollDeg"),  rollDeg);
            imu.insert(QStringLiteral("yawDeg"),   yawDeg);
            imu.insert(QStringLiteral("confidence"), 0.85);
            item->setData(kPhotoImuRole, imu);
        }
#endif
        const QPixmap thumb = loadThumbnail(f);
        if (!thumb.isNull()) item->setIcon(QIcon(thumb));
    }

    reconstructBtn_->setEnabled(photoList_->count() > 0);
    updatePhotoCountBadge();
    syncShotHistoryToPoseGuides();
}

void PhotoScanDialog::onRemoveSelected()
{
    const QList<QListWidgetItem *> sel = photoList_->selectedItems();
    for (QListWidgetItem *item : sel)
        delete photoList_->takeItem(photoList_->row(item));
    reconstructBtn_->setEnabled(photoList_->count() > 0);
    updatePhotoCountBadge();
    onListSelectionChanged();
    syncShotHistoryToPoseGuides();
}

void PhotoScanDialog::onListSelectionChanged()
{
    removeBtn_->setEnabled(!photoList_->selectedItems().isEmpty());
}

void PhotoScanDialog::onClearPhotos()
{
    photoList_->clear();
    reconstructBtn_->setEnabled(false);
    statusLabel_->clear();
    updatePhotoCountBadge();
    onListSelectionChanged();
    syncShotHistoryToPoseGuides();
}

void PhotoScanDialog::onCapturedFromCamera(const QImage &frame,
                                            float pitchDeg, float yawDeg,
                                            bool hasImu)
{
    if (frame.isNull()) return;

    const QString path = QStringLiteral("%1/capture_%2.jpg")
        .arg(capturedFramesDir_.path())
        .arg(photoList_->count(), 4, 10, QLatin1Char('0'));
    if (!frame.save(path, "JPEG", 90)) {
        statusLabel_->setText(tr("Failed to save captured frame."));
        return;
    }

    auto *item = new QListWidgetItem(
        tr("Capture %1").arg(photoList_->count() + 1), photoList_);
    item->setToolTip(path);
    item->setData(kPhotoPathRole, path);

    if (hasImu) {
        QVariantMap imu;
        imu.insert(QStringLiteral("pitchDeg"), pitchDeg);
        imu.insert(QStringLiteral("rollDeg"),  0.0);
        imu.insert(QStringLiteral("yawDeg"),   yawDeg);
        imu.insert(QStringLiteral("confidence"), 0.75);
        item->setData(kPhotoImuRole, imu);
    }

    const QPixmap thumb = QPixmap::fromImage(
        frame.scaled(80, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    if (!thumb.isNull()) item->setIcon(QIcon(thumb));

    reconstructBtn_->setEnabled(true);
    updatePhotoCountBadge();
    syncShotHistoryToPoseGuides();
}

void PhotoScanDialog::setRunning(bool running)
{
    addPhotosBtn_   ->setEnabled(!running);
    removeBtn_      ->setEnabled(!running && !photoList_->selectedItems().isEmpty());
    clearBtn_       ->setEnabled(!running);
    reconstructBtn_ ->setVisible(!running);
    reconstructBtn_ ->setEnabled(!running && photoList_->count() > 0);
    cancelReconBtn_ ->setVisible(running);
    cancelReconBtn_ ->setEnabled(running);
    progressBar_    ->setVisible(running);
    if (captureShotBtn_)
        captureShotBtn_->setEnabled(!running && cameraPanel_ && cameraPanel_->isCameraRunning());
    if (running) {
        progressBar_->setValue(0);
        statusLabel_->setText(tr("Reconstructing…"));
    }
}

void PhotoScanDialog::showCaptureFlash()
{
    if (!captureFlashOverlay_) return;
    captureFlashOverlay_->setGeometry(rect());
    captureFlashOverlay_->raise();
    captureFlashOverlay_->show();
    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(
        captureFlashOverlay_->graphicsEffect());
    if (!effect) return;
    auto *anim = new QPropertyAnimation(effect, "opacity", this);
    anim->setStartValue(0.88);
    anim->setEndValue(0.0);
    anim->setDuration(380);
    anim->setEasingCurve(QEasingCurve::OutQuart);
    connect(anim, &QPropertyAnimation::finished, captureFlashOverlay_, &QWidget::hide);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}
