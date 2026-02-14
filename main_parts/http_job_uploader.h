// Small helper to upload G-code as multipart/form-data
#pragma once

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace main_parts {
QNetworkReply *uploadGcode(QNetworkAccessManager *mgr, const QUrl &url, const QByteArray &blob, const QString &filename = QStringLiteral("tmp.gcode"));
}
