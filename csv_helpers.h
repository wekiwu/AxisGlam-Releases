// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QStringList>

namespace csv_helpers {
    QStringList parseCsvLine(const QString &line);
}

inline QStringList parseCsvLine(const QString &line) { return csv_helpers::parseCsvLine(line); }
