// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "preview_helpers.h"
#include <QTimer>

namespace preview_helpers {

std::function<void()> makePreviewScheduler(QObject *owner, const std::function<void()> &task, int delayMs) {
    QTimer *t = new QTimer(owner);
    t->setSingleShot(true);
    QObject::connect(t, &QTimer::timeout, owner, [task]() {
        if (task) task();
    });
    return [t, delayMs]() {
        if (t) t->start(delayMs);
    };
}

} // namespace preview_helpers
