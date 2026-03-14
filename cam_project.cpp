// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cam_project.h"
#include "gcode_export.h"
#include "gcode_dialect.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace laserapp {

// ---------------------------------------------------------------------------
// StockDef JSON
// ---------------------------------------------------------------------------

QJsonObject StockDef::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("width")]     = width;
	obj[QStringLiteral("height")]    = height;
	obj[QStringLiteral("thickness")] = thickness;
	obj[QStringLiteral("originX")]   = originX;
	obj[QStringLiteral("originY")]   = originY;
	obj[QStringLiteral("topZ")]      = topZ;
	return obj;
}

StockDef StockDef::fromJson(const QJsonObject &obj)
{
	StockDef s;
	s.width     = obj.value(QStringLiteral("width")).toDouble(100.0);
	s.height    = obj.value(QStringLiteral("height")).toDouble(100.0);
	s.thickness = obj.value(QStringLiteral("thickness")).toDouble(10.0);
	s.originX   = obj.value(QStringLiteral("originX")).toDouble(0.0);
	s.originY   = obj.value(QStringLiteral("originY")).toDouble(0.0);
	s.topZ      = obj.value(QStringLiteral("topZ")).toDouble(0.0);
	return s;
}

// ---------------------------------------------------------------------------
// CamJobEntry JSON
// ---------------------------------------------------------------------------

QJsonObject CamJobEntry::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("enabled")] = enabled;
	obj[QStringLiteral("name")]    = def.name;
	obj[QStringLiteral("type")]    = camOpTypeToString(def.type);
	obj[QStringLiteral("tool")]    = def.toolNumber;
	obj[QStringLiteral("feed")]    = def.feedRate;
	obj[QStringLiteral("plunge")]  = def.plungeRate;
	obj[QStringLiteral("rpm")]     = def.spindleRpm;
	obj[QStringLiteral("totalDepth")]   = def.totalDepth;
	obj[QStringLiteral("depthPerPass")] = def.depthPerPass;
	obj[QStringLiteral("safeZ")]        = def.safeZ;
	obj[QStringLiteral("topOfStock")]   = def.topOfStock;
	obj[QStringLiteral("stepOver")]     = def.stepOver;
	obj[QStringLiteral("tabsEnabled")]  = def.tabsEnabled;
	obj[QStringLiteral("tabCount")]     = def.tabCount;
	obj[QStringLiteral("tabWidth")]     = def.tabWidth;
	obj[QStringLiteral("tabHeight")]    = def.tabHeight;
	obj[QStringLiteral("rampEntry")]    = def.rampEntry;
	obj[QStringLiteral("peckDepth")]    = def.peckDepth;
	obj[QStringLiteral("dwellSeconds")] = def.dwellSeconds;
	return obj;
}

CamJobEntry CamJobEntry::fromJson(const QJsonObject &obj)
{
	CamJobEntry e;
	e.enabled              = obj.value(QStringLiteral("enabled")).toBool(true);
	e.def.name             = obj.value(QStringLiteral("name")).toString();
	e.def.type             = camOpTypeFromString(obj.value(QStringLiteral("type")).toString());
	e.def.toolNumber       = obj.value(QStringLiteral("tool")).toInt(1);
	e.def.feedRate         = obj.value(QStringLiteral("feed")).toDouble(800.0);
	e.def.plungeRate       = obj.value(QStringLiteral("plunge")).toDouble(200.0);
	e.def.spindleRpm       = obj.value(QStringLiteral("rpm")).toDouble(12000.0);
	e.def.totalDepth       = obj.value(QStringLiteral("totalDepth")).toDouble(3.0);
	e.def.depthPerPass     = obj.value(QStringLiteral("depthPerPass")).toDouble(1.0);
	e.def.safeZ            = obj.value(QStringLiteral("safeZ")).toDouble(5.0);
	e.def.topOfStock       = obj.value(QStringLiteral("topOfStock")).toDouble(0.0);
	e.def.stepOver         = obj.value(QStringLiteral("stepOver")).toDouble(0.4);
	e.def.tabsEnabled      = obj.value(QStringLiteral("tabsEnabled")).toBool(false);
	e.def.tabCount         = obj.value(QStringLiteral("tabCount")).toInt(4);
	e.def.tabWidth         = obj.value(QStringLiteral("tabWidth")).toDouble(5.0);
	e.def.tabHeight        = obj.value(QStringLiteral("tabHeight")).toDouble(1.0);
	e.def.rampEntry        = obj.value(QStringLiteral("rampEntry")).toBool(false);
	e.def.peckDepth        = obj.value(QStringLiteral("peckDepth")).toDouble(2.0);
	e.def.dwellSeconds     = obj.value(QStringLiteral("dwellSeconds")).toDouble(0.5);
	return e;
}

// ---------------------------------------------------------------------------
// CamJob operations management
// ---------------------------------------------------------------------------

void CamJob::addOperation(const CamJobEntry &entry)
{
	operations.append(entry);
}

void CamJob::removeOperation(int index)
{
	if (index >= 0 && index < operations.size())
		operations.removeAt(index);
}

void CamJob::moveOperation(int from, int to)
{
	if (from < 0 || from >= operations.size()) return;
	if (to < 0 || to >= operations.size()) return;
	if (from == to) return;

	auto entry = operations.takeAt(from);
	operations.insert(to, entry);
}

// ---------------------------------------------------------------------------
// G-code generation
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamJob::generateAllOps(const GcodeSettings &settings) const
{
	QVector<ToolpathOp> allOps;
	auto &lib = ToolLibrary::instance();
	int currentTool = settings.activeToolNumber;

	for (const auto &entry : operations) {
		if (!entry.enabled) continue;

		// Tool change if needed
		if (entry.def.toolNumber != currentTool) {
			ToolChangeConfig tcConfig;
			tcConfig.policy = static_cast<ToolChangePolicy>(settings.toolChangePolicy);
			ToolChangeHandler handler(tcConfig);
			const auto tcGcode = handler.generateToolChangeGcode(currentTool, entry.def.toolNumber);

			// Insert tool change as custom ops
			for (const auto &line : tcGcode)
				allOps.append(ToolpathOp::custom(line));
			currentTool = entry.def.toolNumber;
		}

		// Spindle on
		allOps.append(ToolpathOp::spindleOn(entry.def.spindleRpm, true));

		// Get tool definition
		ToolDefinition tool;
		if (lib.hasTool(entry.def.toolNumber))
			tool = lib.tool(entry.def.toolNumber);
		else {
			tool.diameter = 3.175; // default 1/8" endmill
			tool.number = entry.def.toolNumber;
		}

		// Generate operation toolpath
		allOps += CamOperation::generate(entry.contour, entry.def, tool);

		// Spindle off after operation
		allOps.append(ToolpathOp::spindleOff());
	}

	return allOps;
}

QString CamJob::generateGcode(const GcodeSettings &settings) const
{
	const auto ops = generateAllOps(settings);
	const auto dialectCfg = dialectConfigFor(settings.gcodeDialect);
	GcodePostProcessor postProc(dialectCfg);
	return postProc.process(ops);
}

// ---------------------------------------------------------------------------
// CamJob JSON
// ---------------------------------------------------------------------------

QJsonObject CamJob::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("version")] = 1;
	obj[QStringLiteral("stock")]   = stock.toJson();

	QJsonArray opsArr;
	for (const auto &op : operations)
		opsArr.append(op.toJson());
	obj[QStringLiteral("operations")] = opsArr;

	return obj;
}

CamJob CamJob::fromJson(const QJsonObject &obj)
{
	CamJob job;
	job.stock = StockDef::fromJson(obj.value(QStringLiteral("stock")).toObject());

	const auto opsArr = obj.value(QStringLiteral("operations")).toArray();
	for (const auto &val : opsArr)
		job.operations.append(CamJobEntry::fromJson(val.toObject()));

	return job;
}

} // namespace laserapp
