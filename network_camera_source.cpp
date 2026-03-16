// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "network_camera_source.h"

#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#ifdef LASERAPP_USE_QT_WEBSOCKETS
#  include <QWebSocket>
#endif

namespace laserapp {

static QString guessNameFromUrl(const QUrl &url)
{
    const QString host = url.host();
    const QString path = url.path().toLower();
    if (path.contains(QLatin1String("axisglam")))  return QStringLiteral("AxisGlam @ ") + host;
    if (path.contains(QLatin1String("ccapi")))      return QStringLiteral("Canon EOS @ ") + host;
    if (path.contains(QLatin1String("liveview")))   return QStringLiteral("Sony Cam @ ") + host;
    if (path.contains(QLatin1String("mjpeg")))      return QStringLiteral("IP Cam @ ") + host;
    if (host.contains(QLatin1String("pi.")))        return QStringLiteral("Raspberry Pi @ ") + host;
    return QStringLiteral("Camera @ ") + host;
}

NetworkCameraSource::NetworkCameraSource(const QUrl &url, QObject *parent)
    : CaptureSource(parent)
    , url_(url)
    , name_(guessNameFromUrl(url))
    , nam_(new QNetworkAccessManager(this))
{}

NetworkCameraSource::NetworkCameraSource(const QString &name, const QUrl &url, QObject *parent)
    : CaptureSource(parent)
    , url_(url)
    , name_(name.isEmpty() ? guessNameFromUrl(url) : name)
    , nam_(new QNetworkAccessManager(this))
{}

NetworkCameraSource::~NetworkCameraSource()
{
    stopInternal();
}

NetworkCameraSource::Mode NetworkCameraSource::detectMode() const
{
    const QString scheme = url_.scheme().toLower();
    if (scheme == QLatin1String("ws") || scheme == QLatin1String("wss"))
        return Mode::WebSocket;
    const QString path = url_.path().toLower();
    if (path.contains(QLatin1String("stream")) || path.contains(QLatin1String("video"))
        || path.contains(QLatin1String("mjpeg")))
        return Mode::Mjpeg;
    return Mode::Snapshot;
}

void NetworkCameraSource::start()
{
    stopInternal();
    switch (detectMode()) {
    case Mode::WebSocket: startWebSocket(); break;
    case Mode::Mjpeg:     startMjpeg();     break;
    case Mode::Snapshot:  startSnapshot();  break;
    }
}

void NetworkCameraSource::stop()
{
    stopInternal();
}

void NetworkCameraSource::stopInternal()
{
    setConnected(false);
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    if (ws_) { ws_->abort(); ws_->deleteLater(); ws_ = nullptr; }
#endif
    if (reply_) { reply_->abort(); reply_->deleteLater(); reply_ = nullptr; }
    if (pollTimer_) { pollTimer_->stop(); pollTimer_->deleteLater(); pollTimer_ = nullptr; }
    mjpegBuf_.clear();
    mjpegBoundary_.clear();
    pollPending_ = false;
}

QImage NetworkCameraSource::latestFrame() const
{
    QMutexLocker lk(&frameMutex_);
    return latestFrame_;
}

void NetworkCameraSource::setPreviewWidget(QLabel *label)
{
    previewWidget_ = label;
}

void NetworkCameraSource::setConnected(bool c)
{
    if (connected_ == c) return;
    connected_ = c;
    emit stateChanged(c);
}

void NetworkCameraSource::deliverFrame(const QByteArray &jpeg)
{
    QImage img;
    if (!img.loadFromData(jpeg, "JPEG")) return;
    {
        QMutexLocker lk(&frameMutex_);
        latestFrame_ = img;
    }
    if (!connected_) setConnected(true);
    emit frameReady(img);
    updatePreviewWidget();
}

void NetworkCameraSource::updatePreviewWidget()
{
    if (!previewWidget_ || !previewWidget_->isVisible()) return;
    QMutexLocker lk(&frameMutex_);
    if (latestFrame_.isNull()) return;
    const QImage scaled = latestFrame_.scaled(
        previewWidget_->width(), previewWidget_->height(),
        Qt::KeepAspectRatio, Qt::FastTransformation);
    lk.unlock();
    previewWidget_->setPixmap(QPixmap::fromImage(scaled));
}

// ── Snapshot polling ──────────────────────────────────────────────────────────

void NetworkCameraSource::startSnapshot()
{
    pollTimer_ = new QTimer(this);
    pollTimer_->setInterval(125);  // ~8fps
    connect(pollTimer_, &QTimer::timeout, this, &NetworkCameraSource::onPollTimer);
    pollTimer_->start();
    onPollTimer();
}

void NetworkCameraSource::onPollTimer()
{
    if (pollPending_) return;
    pollPending_ = true;
    QNetworkRequest req(url_);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    reply_ = nam_->get(req);
    connect(reply_, &QNetworkReply::finished,
            this, &NetworkCameraSource::onReplyFinished);
}

void NetworkCameraSource::onReplyFinished()
{
    if (!reply_) return;
    const QByteArray data = reply_->readAll();
    const QNetworkReply::NetworkError err = reply_->error();
    reply_->deleteLater();
    reply_ = nullptr;
    pollPending_ = false;

    if (err != QNetworkReply::NoError) {
        if (connected_) { setConnected(false); emit errorOccurred(tr("Network error")); }
        return;
    }
    if (!data.isEmpty()) deliverFrame(data);
}

// ── MJPEG streaming ───────────────────────────────────────────────────────────
// MJPEG over HTTP is a multipart stream:
//   Content-Type: multipart/x-mixed-replace; boundary=<boundary>
//   --<boundary>\r\nContent-Type: image/jpeg\r\nContent-Length: N\r\n\r\n<bytes>

void NetworkCameraSource::startMjpeg()
{
    QNetworkRequest req(url_);
    reply_ = nam_->get(req);
    connect(reply_, &QNetworkReply::readyRead,
            this, &NetworkCameraSource::onMjpegData);
    connect(reply_, &QNetworkReply::errorOccurred, this,
            [this](QNetworkReply::NetworkError) {
        setConnected(false);
        emit errorOccurred(tr("Stream disconnected"));
        // Auto-reconnect after 3 s
        QTimer::singleShot(3000, this, [this]() { if (!connected_) start(); });
    });
}

void NetworkCameraSource::onMjpegData()
{
    if (!reply_) return;
    mjpegBuf_ += reply_->readAll();

    // Parse boundary from Content-Type on first data block
    if (mjpegBoundary_.isEmpty()) {
        const QByteArray ct =
            reply_->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        const int bi = ct.indexOf("boundary=");
        mjpegBoundary_ = (bi >= 0)
            ? "--" + ct.mid(bi + 9).trimmed()
            : QByteArrayLiteral("--frame");
    }

    // Extract complete JPEG frames
    while (true) {
        const int bs = mjpegBuf_.indexOf(mjpegBoundary_);
        if (bs < 0) break;
        const int he = mjpegBuf_.indexOf("\r\n\r\n", bs);
        if (he < 0) break;
        const int dataStart  = he + 4;
        const int nextBound  = mjpegBuf_.indexOf(mjpegBoundary_, dataStart);
        if (nextBound < 0) break;
        deliverFrame(mjpegBuf_.mid(dataStart, nextBound - dataStart));
        mjpegBuf_ = mjpegBuf_.mid(nextBound);
    }
    if (mjpegBuf_.size() > 1024 * 1024) mjpegBuf_.clear();
}

// ── WebSocket streaming ───────────────────────────────────────────────────────
// AxisGlam companion sends each frame as a raw JPEG binary message.

void NetworkCameraSource::startWebSocket()
{
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    ws_ = new QWebSocket(QString{}, QWebSocketProtocol::VersionLatest, this);
    connect(ws_, &QWebSocket::connected,
            this, &NetworkCameraSource::onWsConnected);
    connect(ws_, &QWebSocket::disconnected,
            this, &NetworkCameraSource::onWsDisconnected);
    connect(ws_, &QWebSocket::binaryMessageReceived,
            this, &NetworkCameraSource::onWsBinaryMessage);
    ws_->open(url_);
#else
    // Fallback: try the same host as an MJPEG stream
    QUrl fallback = url_;
    fallback.setScheme(QStringLiteral("http"));
    fallback.setPath(QStringLiteral("/stream"));
    url_ = fallback;
    startMjpeg();
#endif
}

#ifdef LASERAPP_USE_QT_WEBSOCKETS
void NetworkCameraSource::onWsConnected()    { setConnected(true); }
void NetworkCameraSource::onWsDisconnected() {
    setConnected(false);
    QTimer::singleShot(3000, this, [this]() { if (!connected_) start(); });
}
void NetworkCameraSource::onWsBinaryMessage(const QByteArray &data) { deliverFrame(data); }
#endif

} // namespace laserapp
