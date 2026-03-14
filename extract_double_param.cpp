// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "extract_double_param.h"

bool extractDoubleParam(const QString &s, QChar key, double &out) {
    const int n = s.size();
    for (int i = 0; i < n; ++i) {
        if (s[i] != key) continue;
        int j = i + 1;
        while (j < n && s[j].isSpace()) j++;
        int start = j;
        // Accept signs, decimals, and exponent notation.
        while (j < n) {
            const QChar c = s[j];
            if (c.isDigit() || c == '-' || c == '+' || c == '.' || c == 'E' || c == 'e') {
                j++;
                continue;
            }
            break;
        }
        if (j <= start) return false;
        bool ok = false;
        const double v = s.mid(start, j - start).toDouble(&ok);
        if (!ok) return false;
        out = v;
        return true;
    }
    return false;
}
