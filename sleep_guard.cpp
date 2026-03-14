// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// sleep_guard.cpp — System sleep prevention implementation.

#include "sleep_guard.h"

#include <QDebug>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#ifdef Q_OS_MACOS
#include <IOKit/pwr_mgt/IOPMLib.h>
#endif

namespace laserapp {

SleepGuard::SleepGuard(QObject *parent)
    : QObject(parent)
{
}

SleepGuard::~SleepGuard()
{
    while (refCount_ > 0)
        release();
}

bool SleepGuard::acquire()
{
    ++refCount_;
    if (refCount_ == 1) {
        if (!platformAcquire()) {
            --refCount_;
            emit errorOccurred(QStringLiteral("Failed to inhibit system sleep"));
            return false;
        }
        #ifdef QT_DEBUG
        qDebug() << "SleepGuard: system sleep inhibited";
        #endif
        emit sleepInhibited();
    }
    return true;
}

void SleepGuard::release()
{
    if (refCount_ <= 0) return;
    --refCount_;
    if (refCount_ == 0) {
        platformRelease();
        #ifdef QT_DEBUG
        qDebug() << "SleepGuard: system sleep allowed";
        #endif
        emit sleepAllowed();
    }
}

QString SleepGuard::statusText() const
{
    if (refCount_ > 0)
        return QStringLiteral("Sleep inhibited (refs: %1)").arg(refCount_);
    return QStringLiteral("Sleep allowed");
}

// ── Platform implementations ────────────────────────────────────────────

bool SleepGuard::platformAcquire()
{
#ifdef Q_OS_WIN
    // ES_CONTINUOUS: persist until explicitly cleared
    // ES_SYSTEM_REQUIRED: prevent system sleep
    // ES_DISPLAY_REQUIRED: prevent display off
    EXECUTION_STATE prev = SetThreadExecutionState(
        ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
    return (prev != 0);
#elif defined(Q_OS_MACOS)
    // macOS: create an assertion to prevent sleep
    // IOPMAssertionCreateWithName would go here, but we keep it simple
    // and note it as a stub for now.
    qWarning() << "SleepGuard: macOS sleep prevention is a stub";
    return true;
#elif defined(Q_OS_LINUX)
    // Linux: could use org.freedesktop.ScreenSaver.Inhibit over D-Bus
    // Stub for now.
    qWarning() << "SleepGuard: Linux sleep prevention is a stub";
    return true;
#elif defined(Q_OS_ANDROID)
    // Android: WakeLock integration will be added later.
    qWarning() << "SleepGuard: Android sleep prevention is a stub";
    return true;
#else
    #ifdef QT_DEBUG
    qDebug() << "SleepGuard: unsupported platform";
    #endif
    return false;
#endif
}

void SleepGuard::platformRelease()
{
#ifdef Q_OS_WIN
    // Clear the execution state flags
    SetThreadExecutionState(ES_CONTINUOUS);
#elif defined(Q_OS_MACOS)
    // Release IOPMAssertion — stub
#elif defined(Q_OS_LINUX)
    // Release D-Bus inhibit — stub
#endif
}

} // namespace laserapp
