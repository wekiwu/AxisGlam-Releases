// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "capture_source.h"
#include <QMutex>
#include <QUrl>

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

#ifdef LASERAPP_USE_QT_WEBSOCKETS
class QWebSocket;
#endif

namespace laserapp {

/// Capture source backed by a network device: Android companion app,
/// iPhone in companion mode, WiFi DSLR, IP camera, or any MJPEG/HTTP server.
///
/// Protocol auto-detected from URL:
///
///   ws[s]://host:port/          WebSocket binary JPEG stream
///                               (AxisGlam Android/iOS companion, ESP32-CAM WS)
///
///   http://host:port/stream     MJPEG multipart stream
///   http://host:port/video      (most IP cameras, Android IP Webcam app,
///                                Canon CCAPI liveview, Sony LiveView, Nest cams)
///
///   http://host:port/snap       JPEG snapshot — polled ~8fps for preview,
///                               single shot on demand for capture
///   http://host:port/           (any single-JPEG endpoint)
///
/// Android companion shorthand: enter just "192.168.x.x" and the dialog
/// auto-expands to "http://192.168.x.x:7891/stream" (AxisGlam companion port).
///
/// Multiple Android devices:
///   Each Android phone runs AxisGlam in "Camera Server" mode (Settings →
///   Share Camera). It advertises itself on the same WiFi LAN. All phones
///   can be active simultaneously — each is an independent NetworkCameraSource.
///
/// WiFi DSLR/mirrorless notes:
///   Canon EOS WiFi    → http://<ip>/ccapi/ver100/shooting/liveview
///   Sony α-series     → http://<ip>:60152/liveview/110/        (MJPEG)
///   Nikon SnapBridge  → use MJPEG endpoint from NW-9 companion spec
///   Fujifilm X-series → http://<ip>:55740/live (MJPEG)
///
/// Raspberry Pi camera: http://pi.local:8080/?action=stream (motion/MJPEG)
/// ESP32-CAM board:    http://192.168.x.x/stream (MJPEG) or /snap
///
/// LiDAR / depth notes:
///   Intel RealSense on a Raspberry Pi can stream depth as 16-bit PNG HTTP.
///   Set url = "http://pi.local:8888/depth" to receive depth frames in addition
///   to the regular colour stream. (Depth URL support: future work.)
///
/// Laser scanner (structured light via Arduino):
///   Use ScanIlluminator::setLaserOn(true) to project the laser line,
///   then capture a NetworkCameraSource frame, then setLaserOn(false) to
///   capture the background. Subtract to isolate the laser stripe.
///   This works with any IP camera on the same network as the Arduino board.
///
/// IR cameras:
///   FLIR Lepton + Raspberry Pi: serves MJPEG thermal stream over HTTP.
///   Seek Thermal: some models expose a USB camera (local webcam, not network).
///   Set ScanIlluminator::setIrOn(true) when capturing with IR cameras for
///   active illumination in dark environments.
///
/// Flash sync:
///   Call ScanOrchestrator::captureAll() — it triggers ScanIlluminator::triggerFlash()
///   BEFORE grabbing frames from this source and all other sources simultaneously.
///   Hardware flash fires for the configured duration (default 25ms), illuminating
///   all cameras at the same instant regardless of their physical location.
///
/// All platforms — no LASERAPP_USE_QT_MULTIMEDIA guard needed.
/// WebSocket mode requires LASERAPP_USE_QT_WEBSOCKETS.
class NetworkCameraSource : public CaptureSource
{
    Q_OBJECT
public:
    /// Default port for the AxisGlam Android/iOS/Desktop companion server.
    static constexpr quint16 kCompanionPort = 7891;

    explicit NetworkCameraSource(const QUrl &url, QObject *parent = nullptr);
    NetworkCameraSource(const QString &name, const QUrl &url, QObject *parent = nullptr);
    ~NetworkCameraSource() override;

    Type    type()        const override { return Type::NetworkCamera; }
    QString displayName() const override { return name_; }
    QString identifier()  const override { return url_.toString(); }
    bool    isRunning()   const override { return connected_; }
    float   fovDeg()      const override { return fovDeg_; }

    void setDisplayName(const QString &name) { name_ = name; }
    void setFov(float deg)                   { fovDeg_ = deg; }
    QUrl url() const { return url_; }

    void   start() override;
    void   stop()  override;
    QImage latestFrame()    const override;
    void   setPreviewWidget(QLabel *label) override;

private slots:
    void onPollTimer();
    void onReplyFinished();
    void onMjpegData();
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    void onWsConnected();
    void onWsDisconnected();
    void onWsBinaryMessage(const QByteArray &data);
#endif

private:
    enum class Mode { WebSocket, Mjpeg, Snapshot };
    Mode   detectMode() const;
    void   startWebSocket();
    void   startMjpeg();
    void   startSnapshot();
    void   stopInternal();
    void   deliverFrame(const QByteArray &jpeg);
    void   updatePreviewWidget();
    void   setConnected(bool c);

    QUrl    url_;
    QString name_;
    float   fovDeg_    = 0.0f;
    bool    connected_ = false;

    mutable QMutex frameMutex_;
    QImage         latestFrame_;
    QLabel        *previewWidget_ = nullptr;

    QNetworkAccessManager *nam_         = nullptr;
    QNetworkReply         *reply_       = nullptr;
    QTimer                *pollTimer_   = nullptr;
    bool                   pollPending_ = false;
    QByteArray             mjpegBuf_;
    QByteArray             mjpegBoundary_;

#ifdef LASERAPP_USE_QT_WEBSOCKETS
    QWebSocket *ws_ = nullptr;
#endif
};

} // namespace laserapp
