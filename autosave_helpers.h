#pragma once

#include <QString>

namespace autosave_helpers {
	QString getAutoSavePath();
	QString getAutoSaveBackupPath();
	void logAppEvent(const QString &event);
}
