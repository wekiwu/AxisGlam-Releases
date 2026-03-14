// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "app_utils.h"

// Auto-save recovery path
QString getAutoSavePath() {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave.laserapp";
}

QString getAutoSaveBackupPath() {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave_backup.laserapp";
}

void logAppEvent(const QString &event) {
	const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(logDir);
	QFile log(logDir + "/app_events.log");
	if (log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
		QTextStream ts(&log);
		ts << QDateTime::currentDateTime().toString(Qt::ISODate) << " - " << event << "\n";
		log.close();
	}
}

bool isDarkModeActive() {
	const QPalette palette = QGuiApplication::palette();
	const QColor bgColor = palette.color(QPalette::Base);
	const double luminance = (0.299 * bgColor.red() + 0.587 * bgColor.green() + 0.114 * bgColor.blue()) / 255.0;
	return luminance < 0.5;
}