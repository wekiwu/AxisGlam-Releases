#pragma once

#include <QString>

QString getAutoSavePath();
QString getAutoSaveBackupPath();
void logAppEvent(const QString &event);
bool isDarkModeActive();