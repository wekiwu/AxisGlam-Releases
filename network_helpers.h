// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QUrl>
#include <QString>

namespace network_helpers {
    QByteArray httpGet(const QUrl &url, int timeoutMs, QString *errOut);
    QByteArray httpPostPlain(const QUrl &url, const QByteArray &payload, int timeoutMs, QString *errOut);
}
