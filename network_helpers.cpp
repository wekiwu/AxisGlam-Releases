// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "network_helpers.h"
#include "thread_safe_delete.h"
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QEventLoop>
#include <QTimer>

namespace network_helpers {

QByteArray httpGet(const QUrl &url, int timeoutMs, QString *errOut) {
    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
    QNetworkReply *reply = nam.get(req);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    QByteArray body;
    if (reply->error() != QNetworkReply::NoError) {
        if (errOut) *errOut = reply->errorString();
        threadSafeDeleteLater(reply);
        return {};
    }
    body = reply->readAll();
    threadSafeDeleteLater(reply);
    return body;
}

QByteArray httpPostPlain(const QUrl &url, const QByteArray &payload, int timeoutMs, QString *errOut) {
    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain"));
    QNetworkReply *reply = nam.post(req, payload);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    QByteArray body;
    if (reply->error() != QNetworkReply::NoError) {
        if (errOut) *errOut = reply->errorString();
        threadSafeDeleteLater(reply);
        return {};
    }
    body = reply->readAll();
    threadSafeDeleteLater(reply);
    return body;
}

} // namespace network_helpers
