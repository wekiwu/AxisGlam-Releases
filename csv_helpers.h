#pragma once

#include <QStringList>

namespace csv_helpers {
    QStringList parseCsvLine(const QString &line);
}

inline QStringList parseCsvLine(const QString &line) { return csv_helpers::parseCsvLine(line); }
