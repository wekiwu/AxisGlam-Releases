// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "work_offset_manager.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QStandardPaths>

namespace laserapp {

// ---------------------------------------------------------------------------
// WorkOffset
// ---------------------------------------------------------------------------

QString WorkOffset::gcodeCommand() const
{
	switch (index) {
	case 1: return QStringLiteral("G54");
	case 2: return QStringLiteral("G55");
	case 3: return QStringLiteral("G56");
	case 4: return QStringLiteral("G57");
	case 5: return QStringLiteral("G58");
	case 6: return QStringLiteral("G59");
	}
	return QStringLiteral("G54");
}

QJsonObject WorkOffset::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("index")]       = index;
	obj[QStringLiteral("x")]           = x;
	obj[QStringLiteral("y")]           = y;
	obj[QStringLiteral("z")]           = z;
	obj[QStringLiteral("a")]           = a;
	obj[QStringLiteral("b")]           = b;
	obj[QStringLiteral("c")]           = c;
	obj[QStringLiteral("label")]       = label;
	obj[QStringLiteral("description")] = description;
	return obj;
}

WorkOffset WorkOffset::fromJson(const QJsonObject &obj)
{
	WorkOffset wo;
	wo.index       = obj.value(QStringLiteral("index")).toInt(1);
	wo.x           = obj.value(QStringLiteral("x")).toDouble();
	wo.y           = obj.value(QStringLiteral("y")).toDouble();
	wo.z           = obj.value(QStringLiteral("z")).toDouble();
	wo.a           = obj.value(QStringLiteral("a")).toDouble();
	wo.b           = obj.value(QStringLiteral("b")).toDouble();
	wo.c           = obj.value(QStringLiteral("c")).toDouble();
	wo.label       = obj.value(QStringLiteral("label")).toString();
	wo.description = obj.value(QStringLiteral("description")).toString();
	return wo;
}

// ---------------------------------------------------------------------------
// WorkOffsetManager
// ---------------------------------------------------------------------------

WorkOffsetManager::WorkOffsetManager()
{
	// Initialize 6 offsets (G54-G59)
	offsets_.resize(6);
	for (int i = 0; i < 6; ++i) {
		offsets_[i].index = i + 1;
		offsets_[i].label = QStringLiteral("G5%1").arg(i + 4);
	}

	load();
}

WorkOffsetManager &WorkOffsetManager::instance()
{
	static WorkOffsetManager mgr;
	return mgr;
}

QString WorkOffsetManager::defaultFilePath() const
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + QStringLiteral("/work_offsets.json");
}

// ---------------------------------------------------------------------------
// Active offset
// ---------------------------------------------------------------------------

void WorkOffsetManager::setActiveIndex(int index)
{
	if (index < 1 || index > 6 || index == activeIndex_) return;
	activeIndex_ = index;
	emit activeIndexChanged(index);
}

// ---------------------------------------------------------------------------
// Get/set
// ---------------------------------------------------------------------------

WorkOffset WorkOffsetManager::offset(int index) const
{
	if (index < 1 || index > 6) return {};
	return offsets_[index - 1];
}

void WorkOffsetManager::setOffset(int index, const WorkOffset &wo)
{
	if (index < 1 || index > 6) return;
	offsets_[index - 1] = wo;
	offsets_[index - 1].index = index; // ensure index stays correct
	save();
	emit offsetChanged(index);
}

void WorkOffsetManager::setAxisValue(int index, char axis, double value)
{
	if (index < 1 || index > 6) return;
	auto &wo = offsets_[index - 1];
	switch (axis) {
	case 'X': case 'x': wo.x = value; break;
	case 'Y': case 'y': wo.y = value; break;
	case 'Z': case 'z': wo.z = value; break;
	case 'A': case 'a': wo.a = value; break;
	case 'B': case 'b': wo.b = value; break;
	case 'C': case 'c': wo.c = value; break;
	default: return;
	}
	save();
	emit offsetChanged(index);
}

void WorkOffsetManager::setFromCurrentPosition(int index, double x, double y, double z)
{
	if (index < 1 || index > 6) return;
	auto &wo = offsets_[index - 1];
	wo.x = x;
	wo.y = y;
	wo.z = z;
	save();
	emit offsetChanged(index);
}

void WorkOffsetManager::clearOffset(int index)
{
	if (index < 1 || index > 6) return;
	auto &wo = offsets_[index - 1];
	wo.x = wo.y = wo.z = 0;
	wo.a = wo.b = wo.c = 0;
	save();
	emit offsetChanged(index);
}

// ---------------------------------------------------------------------------
// G92
// ---------------------------------------------------------------------------

void WorkOffsetManager::setG92(double x, double y, double z)
{
	g92x_ = x;
	g92y_ = y;
	g92z_ = z;
	emit g92Changed();
}

void WorkOffsetManager::clearG92()
{
	g92x_ = g92y_ = g92z_ = 0;
	emit g92Changed();
}

// ---------------------------------------------------------------------------
// G-code generation
// ---------------------------------------------------------------------------

QString WorkOffsetManager::generateSelectGcode(int index) const
{
	if (index < 1 || index > 6) return {};
	return offsets_[index - 1].gcodeCommand();
}

QString WorkOffsetManager::generateSetGcode(int index) const
{
	if (index < 1 || index > 6) return {};
	const auto &wo = offsets_[index - 1];
	// G10 L2 Pn X.. Y.. Z.. — set work offset values
	return QStringLiteral("G10 L2 P%1 X%2 Y%3 Z%4")
		.arg(index)
		.arg(wo.x, 0, 'f', 4)
		.arg(wo.y, 0, 'f', 4)
		.arg(wo.z, 0, 'f', 4);
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

bool WorkOffsetManager::load(const QString &path)
{
	filePath_ = path.isEmpty() ? defaultFilePath() : path;

	QFile f(filePath_);
	if (!f.open(QIODevice::ReadOnly))
		return false;

	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return false;

	const QJsonObject root = doc.object();
	activeIndex_ = root.value(QStringLiteral("activeIndex")).toInt(1);

	const QJsonArray arr = root.value(QStringLiteral("offsets")).toArray();
	for (const auto &val : arr) {
		const auto wo = WorkOffset::fromJson(val.toObject());
		if (wo.index >= 1 && wo.index <= 6)
			offsets_[wo.index - 1] = wo;
	}

	return true;
}

bool WorkOffsetManager::save(const QString &path) const
{
	const QString savePath = path.isEmpty() ? filePath_ : path;
	if (savePath.isEmpty())
		return false;

	QJsonArray arr;
	for (const auto &wo : offsets_)
		arr.append(wo.toJson());

	QJsonObject root;
	root[QStringLiteral("version")]     = 1;
	root[QStringLiteral("activeIndex")] = activeIndex_;
	root[QStringLiteral("offsets")]     = arr;

	QFile f(savePath);
	if (!f.open(QIODevice::WriteOnly))
		return false;

	f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return true;
}

} // namespace laserapp
