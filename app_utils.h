// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>

QString getAutoSavePath();
QString getAutoSaveBackupPath();
void logAppEvent(const QString &event);
bool isDarkModeActive();