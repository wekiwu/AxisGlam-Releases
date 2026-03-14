// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// sleep_guard.h — System sleep prevention during laser jobs.
//
// Prevents the OS from entering sleep/screensaver mode while a laser job
// is running.  Uses Windows SetThreadExecutionState API.
//
// Usage:
//   SleepGuard guard;
//   guard.acquire();    // called when job starts
//   // ... job runs ...
//   guard.release();    // called when job ends (also in destructor)

#pragma once

#include <QObject>
#include <QString>

namespace laserapp {

class SleepGuard : public QObject {
    Q_OBJECT
public:
    explicit SleepGuard(QObject *parent = nullptr);
    ~SleepGuard();

    /// Prevent system sleep.  Safe to call multiple times (reference-counted).
    bool acquire();

    /// Allow system sleep again.  Only actually releases when the last
    /// acquire() is matched.
    void release();

    /// True while sleep is being inhibited.
    bool isActive() const { return refCount_ > 0; }

    /// Get a human-readable status string.
    QString statusText() const;

signals:
    void sleepInhibited();
    void sleepAllowed();
    void errorOccurred(const QString &message);

private:
    int refCount_ = 0;
    bool platformAcquire();
    void platformRelease();
};

} // namespace laserapp
