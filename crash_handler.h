// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>

#ifdef Q_OS_WIN
void installCrashHandler();
#else
void installCrashHandler();
#endif