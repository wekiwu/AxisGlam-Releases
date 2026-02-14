// Small header providing threadSafeDeleteLater helper
#pragma once

#include <QPointer>
#include <QMetaObject>
#include <QCoreApplication>
#include <QThread>

static inline void threadSafeDeleteLater(QObject *obj) {
    if (!obj) return;
    QThread *appThread = QCoreApplication::instance() ? QCoreApplication::instance()->thread() : nullptr;
    if (appThread && obj->thread() == appThread) {
        obj->deleteLater();
        return;
    }
    QPointer<QObject> guard(obj);
    if (QCoreApplication::instance()) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard]() {
            if (guard) guard->deleteLater();
        }, Qt::QueuedConnection);
    } else {
        if (guard) guard->deleteLater();
    }
}
