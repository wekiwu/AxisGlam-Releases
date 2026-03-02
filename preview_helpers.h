#pragma once

#include <functional>

class QObject;

namespace preview_helpers {
    // Create a scheduling callable that starts a single-shot QTimer
    // which invokes `task` after `delayMs` milliseconds. The timer
    // is parented to `owner` so its lifetime is managed by Qt.
    std::function<void()> makePreviewScheduler(QObject *owner, const std::function<void()> &task, int delayMs);
}
