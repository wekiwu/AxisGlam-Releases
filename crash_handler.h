#pragma once

#include <QString>

#ifdef Q_OS_WIN
void installCrashHandler();
#else
void installCrashHandler();
#endif