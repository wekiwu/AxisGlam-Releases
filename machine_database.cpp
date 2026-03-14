// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "machine_database.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QDebug>

static const char *kDatabaseUrl = "https://www.axisglam.com/machines.json";

MachineDatabase &MachineDatabase::instance()
{
	static MachineDatabase db;
	return db;
}

MachineDatabase::MachineDatabase()
	: QObject(nullptr)
{
}

QString MachineDatabase::cachePath() const
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir(dir).mkpath(QStringLiteral("."));
	return QDir(dir).filePath(QStringLiteral("machine_database_cache.json"));
}

void MachineDatabase::fetchAsync()
{
	if (!nam_) {
		nam_ = new QNetworkAccessManager(this);
	}

	QNetworkRequest req(QUrl(QString::fromLatin1(kDatabaseUrl)));
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	req.setTransferTimeout(10000); // 10 second timeout

	QNetworkReply *reply = nam_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		reply->deleteLater();
		if (reply->error() == QNetworkReply::NoError) {
			const QByteArray data = reply->readAll();
			if (loadFromJson(data)) {
				saveCache(data);
				qInfo() << "[MachineDatabase] Fetched" << entries_.size() << "machines from server";
				emit fetchComplete(true);
				return;
			}
		}
		// Network failed or parse failed — try cache
		qWarning() << "[MachineDatabase] Network fetch failed:" << reply->errorString()
		           << "— trying cache";
		if (loadCache()) {
			qInfo() << "[MachineDatabase] Loaded" << entries_.size() << "machines from cache";
			emit fetchComplete(true);
		} else {
			qWarning() << "[MachineDatabase] No cache available";
			emit fetchComplete(false);
		}
	});
}

bool MachineDatabase::loadCache()
{
	QFile f(cachePath());
	if (!f.open(QIODevice::ReadOnly))
		return false;
	return loadFromJson(f.readAll());
}

void MachineDatabase::saveCache(const QByteArray &json)
{
	QFile f(cachePath());
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(json);
	}
}

bool MachineDatabase::loadFromJson(const QByteArray &json)
{
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
	if (doc.isNull()) {
		qWarning() << "[MachineDatabase] JSON parse error:" << err.errorString();
		return false;
	}

	const QJsonObject root = doc.object();
	const QJsonArray machines = root.value(QStringLiteral("machines")).toArray();
	if (machines.isEmpty())
		return false;

	QVector<MachineEntry> entries;
	entries.reserve(machines.size());

	for (const QJsonValue &v : machines) {
		const QJsonObject o = v.toObject();
		MachineEntry e;
		e.id               = o.value(QStringLiteral("id")).toString();
		e.brand            = o.value(QStringLiteral("brand")).toString();
		e.model            = o.value(QStringLiteral("model")).toString();
		e.displayName      = o.value(QStringLiteral("displayName")).toString();
		e.firmwareFamily   = o.value(QStringLiteral("firmwareFamily")).toString();
		e.machineType      = o.value(QStringLiteral("machineType")).toString();
		e.laserType        = o.value(QStringLiteral("laserType")).toString();
		e.laserWatts       = o.value(QStringLiteral("laserWatts")).toDouble();
		e.workspaceWidthMm = o.value(QStringLiteral("workspaceWidthMm")).toDouble();
		e.workspaceHeightMm = o.value(QStringLiteral("workspaceHeightMm")).toDouble();
		e.beamWidthMm      = o.value(QStringLiteral("beamWidthMm")).toDouble();
		e.maxSpindleS      = o.value(QStringLiteral("maxSpindleS")).toDouble();
		e.maxFeedXMmPerMin = o.value(QStringLiteral("maxFeedXMmPerMin")).toDouble();
		e.maxFeedYMmPerMin = o.value(QStringLiteral("maxFeedYMmPerMin")).toDouble();
		e.rapidMmPerMin    = o.value(QStringLiteral("rapidMmPerMin")).toDouble();
		e.defaultFeedMmPerMin = o.value(QStringLiteral("defaultFeedMmPerMin")).toDouble();
		e.invertY          = o.value(QStringLiteral("invertY")).toBool(true);
		e.extras           = o.value(QStringLiteral("extras")).toObject();

		// Parse matchHints
		const QJsonObject hints = o.value(QStringLiteral("matchHints")).toObject();
		const QJsonArray fwHints = hints.value(QStringLiteral("firmwareContains")).toArray();
		for (const QJsonValue &h : fwHints)
			e.matchFirmwareContains.append(h.toString());
		const QJsonArray idHints = hints.value(QStringLiteral("identContains")).toArray();
		for (const QJsonValue &h : idHints)
			e.matchIdentContains.append(h.toString());

		// Parse materialPresets
		const QJsonArray presets = o.value(QStringLiteral("materialPresets")).toArray();
		for (const QJsonValue &pv : presets) {
			const QJsonObject po = pv.toObject();
			MaterialPreset mp;
			mp.material    = po.value(QStringLiteral("material")).toString();
			mp.category    = po.value(QStringLiteral("category")).toString();
			mp.thicknessMm = po.value(QStringLiteral("thicknessMm")).toDouble();

			const QJsonObject ops = po.value(QStringLiteral("operations")).toObject();
			for (auto it = ops.begin(); it != ops.end(); ++it) {
				const QJsonObject opObj = it.value().toObject();
				MaterialPresetOp op;
				op.speedMmPerMin = opObj.value(QStringLiteral("speedMmPerMin")).toDouble();
				op.powerPercent  = opObj.value(QStringLiteral("powerPercent")).toInt();
				op.passes        = opObj.value(QStringLiteral("passes")).toInt(1);
				mp.operations.insert(it.key(), op);
			}
			e.materialPresets.append(mp);
		}

		if (!e.id.isEmpty())
			entries.append(e);
	}

	entries_ = entries;
	loaded_ = true;
	return true;
}

bool MachineDatabase::isLoaded() const
{
	return loaded_;
}

QVector<MachineDatabase::MachineEntry> MachineDatabase::allMachines() const
{
	return entries_;
}

MachineDatabase::MachineEntry MachineDatabase::machineById(const QString &id) const
{
	for (const auto &e : entries_) {
		if (e.id == id)
			return e;
	}
	return MachineEntry();
}

QVector<MachineDatabase::MachineEntry> MachineDatabase::machinesByFirmware(const QString &firmwareFamily) const
{
	QVector<MachineEntry> out;
	for (const auto &e : entries_) {
		if (e.firmwareFamily.compare(firmwareFamily, Qt::CaseInsensitive) == 0)
			out.append(e);
	}
	return out;
}

QVector<MachineDatabase::MachineEntry> MachineDatabase::findMatches(
	const QString &firmwareKey, const QString &identResponse) const
{
	struct Scored {
		MachineEntry entry;
		int score = 0;
	};

	QVector<Scored> scored;
	const QString fwLower = firmwareKey.toLower();
	const QString idLower = identResponse.toLower();

	for (const auto &e : entries_) {
		int s = 0;

		// Firmware family match
		if (!e.firmwareFamily.isEmpty() && fwLower.contains(e.firmwareFamily.toLower()))
			s += 50;

		// Firmware contains hints
		for (const QString &hint : e.matchFirmwareContains) {
			if (fwLower.contains(hint.toLower()))
				s += 30;
		}

		// Identity response contains hints
		for (const QString &hint : e.matchIdentContains) {
			if (idLower.contains(hint.toLower()))
				s += 20;
		}

		if (s > 0)
			scored.append({e, s});
	}

	// Sort descending by score
	std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
		return a.score > b.score;
	});

	QVector<MachineEntry> out;
	out.reserve(scored.size());
	for (const auto &s : scored)
		out.append(s.entry);
	return out;
}
