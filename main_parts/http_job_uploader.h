// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Small helper to upload G-code as multipart/form-data
#pragma once

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace main_parts {
QNetworkReply *uploadGcode(QNetworkAccessManager *mgr, const QUrl &url, const QByteArray &blob, const QString &filename = QStringLiteral("tmp.gcode"));
}
