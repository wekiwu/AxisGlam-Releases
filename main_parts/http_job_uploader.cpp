// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_parts/http_job_uploader.h"
#include "pch.h"

#include <QtNetwork/QHttpMultiPart>
#include <QtNetwork/QHttpPart>
#include <QtCore/QBuffer>

namespace main_parts {

QNetworkReply *uploadGcode(QNetworkAccessManager *mgr, const QUrl &url, const QByteArray &blob, const QString &filename) {
    if (!mgr) return nullptr;
    auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);

    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(filename)));
    auto *buf = new QBuffer();
    buf->setData(blob);
    buf->open(QIODevice::ReadOnly);
    part.setBodyDevice(buf);
    buf->setParent(multi);

    multi->append(part);

    QNetworkRequest req(url);
    // caller configures auth/headers as needed
    QNetworkReply *reply = mgr->post(req, multi);
    multi->setParent(reply);
    return reply;
}

} // namespace main_parts
