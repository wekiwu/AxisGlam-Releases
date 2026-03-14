// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MACHINE_DATABASE_H
#define MACHINE_DATABASE_H

#include <QObject>
#include <QVector>
#include <QMap>
#include <QString>
#include <QJsonObject>

class QNetworkAccessManager;
class QNetworkReply;

class MachineDatabase : public QObject {
	Q_OBJECT

public:
	struct MaterialPresetOp {
		double speedMmPerMin = 0;
		int powerPercent = 0;
		int passes = 1;
	};

	struct MaterialPreset {
		QString material;
		QString category;
		double thicknessMm = 0;
		QMap<QString, MaterialPresetOp> operations; // "cut", "engrave", "score"
	};

	struct MachineEntry {
		QString id;
		QString brand;
		QString model;
		QString displayName;
		QString firmwareFamily;  // "grbl", "fluidnc", "grblhal", "marlin"
		QString machineType;     // "grbl_laser", "grbl_spindle", "ruida_dsp"
		QString laserType;       // "diode", "co2", "fiber"
		double laserWatts = 0;
		double workspaceWidthMm = 0;
		double workspaceHeightMm = 0;
		double beamWidthMm = 0;
		double maxSpindleS = 0;
		double maxFeedXMmPerMin = 0;
		double maxFeedYMmPerMin = 0;
		double rapidMmPerMin = 0;
		double defaultFeedMmPerMin = 0;
		bool invertY = true;
		QJsonObject extras;
		QStringList matchFirmwareContains;
		QStringList matchIdentContains;
		QVector<MaterialPreset> materialPresets;
	};

	static MachineDatabase &instance();

	/// Start an async fetch from https://axisglam.com/machines.json.
	/// Falls back to local cache on failure. Emits fetchComplete when done.
	void fetchAsync();

	bool isLoaded() const;
	QVector<MachineEntry> allMachines() const;
	MachineEntry machineById(const QString &id) const;
	QVector<MachineEntry> machinesByFirmware(const QString &firmwareFamily) const;

	/// Score all entries against the detected firmware key and $I identity response.
	/// Returns entries sorted by match score (best first), only those with score > 0.
	QVector<MachineEntry> findMatches(const QString &firmwareKey,
	                                   const QString &identResponse) const;

signals:
	void fetchComplete(bool success);

private:
	MachineDatabase();
	bool loadFromJson(const QByteArray &json);
	bool loadCache();
	void saveCache(const QByteArray &json);
	QString cachePath() const;

	QVector<MachineEntry> entries_;
	bool loaded_ = false;
	QNetworkAccessManager *nam_ = nullptr;
};

#endif // MACHINE_DATABASE_H
