// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tool_library.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QStandardPaths>

namespace laserapp {

// ---------------------------------------------------------------------------
// ToolType helpers
// ---------------------------------------------------------------------------

QString toolTypeToString(ToolType t)
{
	switch (t) {
	case ToolType::EndMill:   return QStringLiteral("end_mill");
	case ToolType::BallNose:  return QStringLiteral("ball_nose");
	case ToolType::VBit:      return QStringLiteral("v_bit");
	case ToolType::Drill:     return QStringLiteral("drill");
	case ToolType::FaceMill:  return QStringLiteral("face_mill");
	case ToolType::Engraver:  return QStringLiteral("engraver");
	case ToolType::Chamfer:   return QStringLiteral("chamfer");
	case ToolType::LaserHead: return QStringLiteral("laser_head");
	case ToolType::DragKnife: return QStringLiteral("drag_knife");
	case ToolType::Extruder:  return QStringLiteral("extruder");
	}
	return QStringLiteral("end_mill");
}

ToolType toolTypeFromString(const QString &s)
{
	if (s == QStringLiteral("end_mill"))   return ToolType::EndMill;
	if (s == QStringLiteral("ball_nose"))  return ToolType::BallNose;
	if (s == QStringLiteral("v_bit"))      return ToolType::VBit;
	if (s == QStringLiteral("drill"))      return ToolType::Drill;
	if (s == QStringLiteral("face_mill"))  return ToolType::FaceMill;
	if (s == QStringLiteral("engraver"))   return ToolType::Engraver;
	if (s == QStringLiteral("chamfer"))    return ToolType::Chamfer;
	if (s == QStringLiteral("laser_head")) return ToolType::LaserHead;
	if (s == QStringLiteral("drag_knife")) return ToolType::DragKnife;
	if (s == QStringLiteral("extruder"))   return ToolType::Extruder;
	return ToolType::EndMill;
}

QString toolTypeDisplayName(ToolType t)
{
	switch (t) {
	case ToolType::EndMill:   return QStringLiteral("End Mill");
	case ToolType::BallNose:  return QStringLiteral("Ball Nose");
	case ToolType::VBit:      return QStringLiteral("V-Bit");
	case ToolType::Drill:     return QStringLiteral("Drill");
	case ToolType::FaceMill:  return QStringLiteral("Face Mill");
	case ToolType::Engraver:  return QStringLiteral("Engraver");
	case ToolType::Chamfer:   return QStringLiteral("Chamfer");
	case ToolType::LaserHead: return QStringLiteral("Laser Head");
	case ToolType::DragKnife: return QStringLiteral("Drag Knife");
	case ToolType::Extruder:  return QStringLiteral("Extruder");
	}
	return QStringLiteral("End Mill");
}

QVector<QPair<ToolType, QString>> allToolTypes()
{
	return {
		{ ToolType::EndMill,   QStringLiteral("End Mill") },
		{ ToolType::BallNose,  QStringLiteral("Ball Nose") },
		{ ToolType::VBit,      QStringLiteral("V-Bit") },
		{ ToolType::Drill,     QStringLiteral("Drill") },
		{ ToolType::FaceMill,  QStringLiteral("Face Mill") },
		{ ToolType::Engraver,  QStringLiteral("Engraver") },
		{ ToolType::Chamfer,   QStringLiteral("Chamfer") },
		{ ToolType::LaserHead, QStringLiteral("Laser Head") },
		{ ToolType::DragKnife, QStringLiteral("Drag Knife") },
		{ ToolType::Extruder,  QStringLiteral("Extruder") },
	};
}

// ---------------------------------------------------------------------------
// ToolDefinition serialization
// ---------------------------------------------------------------------------

QJsonObject ToolDefinition::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("number")]        = number;
	obj[QStringLiteral("name")]          = name;
	obj[QStringLiteral("type")]          = toolTypeToString(type);
	obj[QStringLiteral("diameter")]      = diameter;
	obj[QStringLiteral("length")]        = length;
	obj[QStringLiteral("shankDiameter")] = shankDiameter;
	obj[QStringLiteral("tipAngle")]      = tipAngle;
	obj[QStringLiteral("flutes")]        = flutes;
	obj[QStringLiteral("feedRate")]      = feedRate;
	obj[QStringLiteral("plungeRate")]    = plungeRate;
	obj[QStringLiteral("spindleRpm")]    = spindleRpm;
	obj[QStringLiteral("depthPerPass")]  = depthPerPass;
	obj[QStringLiteral("stepOver")]      = stepOver;
	if (!notes.isEmpty())
		obj[QStringLiteral("notes")]     = notes;
	return obj;
}

ToolDefinition ToolDefinition::fromJson(const QJsonObject &obj)
{
	ToolDefinition t;
	t.number        = obj.value(QStringLiteral("number")).toInt(1);
	t.name          = obj.value(QStringLiteral("name")).toString();
	t.type          = toolTypeFromString(obj.value(QStringLiteral("type")).toString());
	t.diameter      = obj.value(QStringLiteral("diameter")).toDouble(3.175);
	t.length        = obj.value(QStringLiteral("length")).toDouble(20.0);
	t.shankDiameter = obj.value(QStringLiteral("shankDiameter")).toDouble(t.diameter);
	t.tipAngle      = obj.value(QStringLiteral("tipAngle")).toDouble(0.0);
	t.flutes        = obj.value(QStringLiteral("flutes")).toInt(2);
	t.feedRate      = obj.value(QStringLiteral("feedRate")).toDouble(800.0);
	t.plungeRate    = obj.value(QStringLiteral("plungeRate")).toDouble(200.0);
	t.spindleRpm    = obj.value(QStringLiteral("spindleRpm")).toDouble(12000.0);
	t.depthPerPass  = obj.value(QStringLiteral("depthPerPass")).toDouble(1.0);
	t.stepOver      = obj.value(QStringLiteral("stepOver")).toDouble(0.4);
	t.notes         = obj.value(QStringLiteral("notes")).toString();
	return t;
}

// ---------------------------------------------------------------------------
// ToolLibrary singleton
// ---------------------------------------------------------------------------

ToolLibrary::ToolLibrary()
{
	load();
	if (tools_.isEmpty())
		loadDefaults();
}

ToolLibrary &ToolLibrary::instance()
{
	static ToolLibrary lib;
	return lib;
}

QString ToolLibrary::defaultFilePath() const
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + QStringLiteral("/tools.json");
}

// ---------------------------------------------------------------------------
// CRUD
// ---------------------------------------------------------------------------

ToolDefinition ToolLibrary::tool(int number) const
{
	for (const auto &t : tools_)
		if (t.number == number)
			return t;
	return {};
}

bool ToolLibrary::hasTool(int number) const
{
	for (const auto &t : tools_)
		if (t.number == number)
			return true;
	return false;
}

void ToolLibrary::addTool(const ToolDefinition &tool)
{
	tools_.append(tool);
	save();
	emit toolAdded(tool.number);
	emit libraryChanged();
}

void ToolLibrary::updateTool(const ToolDefinition &tool)
{
	for (auto &t : tools_) {
		if (t.number == tool.number) {
			t = tool;
			save();
			emit toolUpdated(tool.number);
			emit libraryChanged();
			return;
		}
	}
}

void ToolLibrary::removeTool(int number)
{
	for (int i = 0; i < tools_.size(); ++i) {
		if (tools_[i].number == number) {
			tools_.removeAt(i);
			save();
			emit toolRemoved(number);
			emit libraryChanged();
			return;
		}
	}
}

int ToolLibrary::nextAvailableNumber() const
{
	int maxNum = 0;
	for (const auto &t : tools_)
		maxNum = qMax(maxNum, t.number);
	return maxNum + 1;
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

bool ToolLibrary::load(const QString &path)
{
	filePath_ = path.isEmpty() ? defaultFilePath() : path;

	QFile f(filePath_);
	if (!f.open(QIODevice::ReadOnly))
		return false;

	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return false;

	const QJsonArray arr = doc.object().value(QStringLiteral("tools")).toArray();
	tools_.clear();
	tools_.reserve(arr.size());
	for (const auto &val : arr)
		tools_.append(ToolDefinition::fromJson(val.toObject()));

	emit libraryChanged();
	return true;
}

bool ToolLibrary::save(const QString &path) const
{
	const QString savePath = path.isEmpty() ? filePath_ : path;
	if (savePath.isEmpty())
		return false;

	QJsonArray arr;
	for (const auto &t : tools_)
		arr.append(t.toJson());

	QJsonObject root;
	root[QStringLiteral("version")] = 1;
	root[QStringLiteral("tools")]   = arr;

	QFile f(savePath);
	if (!f.open(QIODevice::WriteOnly))
		return false;

	f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return true;
}

// ---------------------------------------------------------------------------
// Default presets
// ---------------------------------------------------------------------------

void ToolLibrary::loadDefaults()
{
	tools_.clear();

	auto add = [&](int num, const QString &name, ToolType type,
	               double dia, double len, int flutes,
	               double feed, double plunge, double rpm, double dpp) {
		ToolDefinition t;
		t.number = num;
		t.name = name;
		t.type = type;
		t.diameter = dia;
		t.length = len;
		t.shankDiameter = dia;
		t.flutes = flutes;
		t.feedRate = feed;
		t.plungeRate = plunge;
		t.spindleRpm = rpm;
		t.depthPerPass = dpp;
		t.stepOver = 0.4;
		tools_.append(t);
	};

	add(1, QStringLiteral("1/8\" Flat End Mill"),     ToolType::EndMill,  3.175, 20, 2, 800,  200, 12000, 1.0);
	add(2, QStringLiteral("1/4\" Flat End Mill"),     ToolType::EndMill,  6.35,  25, 2, 1200, 300, 10000, 1.5);
	add(3, QStringLiteral("1/8\" Ball Nose"),         ToolType::BallNose, 3.175, 20, 2, 600,  150, 12000, 0.5);
	add(4, QStringLiteral("60-degree V-Bit"),         ToolType::VBit,     6.35,  15, 1, 400,  100, 15000, 0.3);
	add(5, QStringLiteral("90-degree V-Bit"),         ToolType::VBit,     12.7,  15, 1, 400,  100, 12000, 0.3);
	add(6, QStringLiteral("3mm Drill"),               ToolType::Drill,    3.0,   30, 2, 200,  100, 8000,  3.0);
	add(7, QStringLiteral("1mm Engraving Bit"),       ToolType::Engraver, 1.0,   5,  1, 300,  50,  20000, 0.1);
	add(8, QStringLiteral("25mm Face Mill"),          ToolType::FaceMill, 25.0,  5,  4, 2000, 500, 8000,  1.0);

	save();
	emit libraryChanged();
}

} // namespace laserapp
