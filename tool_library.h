// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// tool_library.h — CNC tool definitions and persistent tool library.
//
// Manages a collection of cutting tools (end mills, drills, V-bits, etc.)
// with their geometry, feed rates, and RPM defaults. Persisted as JSON.

#include <QString>
#include <QVector>
#include <QJsonObject>
#include <QObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// Tool type classification.
// ---------------------------------------------------------------------------
enum class ToolType {
	EndMill,      // Flat end mill
	BallNose,     // Ball-nose end mill
	VBit,         // V-carving bit (engraving)
	Drill,        // Twist drill / spot drill
	FaceMill,     // Face mill / fly cutter
	Engraver,     // Diamond drag engraver
	Chamfer,      // Chamfer mill
	LaserHead,    // Laser module (no physical tool)
	DragKnife,    // Vinyl / drag knife
	Extruder,     // 3D printer extruder nozzle
};

// ---------------------------------------------------------------------------
// Tool definition — a single cutting tool in the library.
// ---------------------------------------------------------------------------
struct ToolDefinition {
	int    number = 1;              // T-number (for M6 Tn)
	QString name;                   // User-friendly name
	ToolType type = ToolType::EndMill;

	// Geometry (mm)
	double diameter = 3.175;        // Cutting diameter
	double length = 20.0;           // Flute / cutting length
	double shankDiameter = 3.175;   // Shank diameter
	double tipAngle = 0.0;          // V-bit half-angle (degrees), 0 for flat tools
	int    flutes = 2;              // Number of flutes

	// Default cutting parameters
	double feedRate = 800.0;        // mm/min
	double plungeRate = 200.0;      // mm/min
	double spindleRpm = 12000.0;    // RPM
	double depthPerPass = 1.0;      // mm
	double stepOver = 0.4;          // Fraction of diameter (0..1)

	// Notes
	QString notes;

	QJsonObject toJson() const;
	static ToolDefinition fromJson(const QJsonObject &obj);

	bool isValid() const { return number > 0 && !name.isEmpty(); }
};

QString toolTypeToString(ToolType t);
ToolType toolTypeFromString(const QString &s);
QString toolTypeDisplayName(ToolType t);
QVector<QPair<ToolType, QString>> allToolTypes();

// ---------------------------------------------------------------------------
// ToolLibrary — singleton managing the tool collection.
// ---------------------------------------------------------------------------
class ToolLibrary : public QObject {
	Q_OBJECT

public:
	static ToolLibrary &instance();

	// CRUD
	QVector<ToolDefinition> allTools() const { return tools_; }
	ToolDefinition tool(int number) const;
	bool hasTool(int number) const;
	void addTool(const ToolDefinition &tool);
	void updateTool(const ToolDefinition &tool);
	void removeTool(int number);
	int nextAvailableNumber() const;

	// Persistence
	bool load(const QString &path = {});
	bool save(const QString &path = {}) const;
	QString defaultFilePath() const;

	// Default presets
	void loadDefaults();

	int count() const { return tools_.size(); }

signals:
	void toolAdded(int number);
	void toolUpdated(int number);
	void toolRemoved(int number);
	void libraryChanged();

private:
	ToolLibrary();
	QVector<ToolDefinition> tools_;
	QString filePath_;
};

} // namespace laserapp
