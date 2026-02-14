#include "app_utils.h"
#include "pch.h"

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