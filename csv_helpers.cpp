// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "csv_helpers.h"

namespace csv_helpers {

QStringList parseCsvLine(const QString &line) {
    QStringList out;
    QString cur;
    cur.reserve(line.size());
    bool inQuotes = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    cur.append('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.append(ch);
            }
        } else {
            if (ch == '"') {
                inQuotes = true;
            } else if (ch == ',') {
                out.push_back(cur);
                cur.clear();
            } else {
                cur.append(ch);
            }
        }
    }
    out.push_back(cur);
    for (auto &s : out) s = s.trimmed();
    return out;
}

} // namespace csv_helpers
