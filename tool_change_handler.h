// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// tool_change_handler.h — G-code generation for M6 tool change sequences.
//
// Supports manual tool change (pause), automatic ATC, and macro-based
// sequences. Optionally generates probe sequences after tool change.

#include "tool_library.h"
#include <QString>
#include <QStringList>

namespace laserapp {

// ---------------------------------------------------------------------------
// Tool change policy — how to handle M6 tool changes.
// ---------------------------------------------------------------------------
enum class ToolChangePolicy {
	Ignore,           // Skip tool changes entirely
	PauseForManual,   // M0 pause for manual change
	AutomaticATC,     // Send M6 Tn directly (firmware handles ATC)
	MacroSequence,    // Run user-defined pre/post macros
};

QString toolChangePolicyToString(ToolChangePolicy p);
ToolChangePolicy toolChangePolicyFromString(const QString &s);
QString toolChangePolicyDisplayName(ToolChangePolicy p);

// ---------------------------------------------------------------------------
// Tool change configuration.
// ---------------------------------------------------------------------------
struct ToolChangeConfig {
	ToolChangePolicy policy = ToolChangePolicy::PauseForManual;

	// Position to move to before tool change (mm, machine coords)
	double changeX = 0;
	double changeY = 0;
	double changeZ = 50.0;    // Safe Z for tool change
	double safeZ = 5.0;       // General safe retract Z

	// Custom G-code macros
	QString preMacro;         // G-code to run before tool change
	QString postMacro;        // G-code to run after tool change

	// Post-change probe
	bool probeAfterChange = false;
	double probeFeedRate = 100.0;    // mm/min
	double probeMaxDist = 30.0;      // mm
	double probeRetract = 2.0;       // mm

	QJsonObject toJson() const;
	static ToolChangeConfig fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// ToolChangeHandler — generates G-code for tool change sequences.
// ---------------------------------------------------------------------------
class ToolChangeHandler {
public:
	ToolChangeHandler() = default;
	explicit ToolChangeHandler(const ToolChangeConfig &config);

	void setConfig(const ToolChangeConfig &config) { config_ = config; }
	ToolChangeConfig config() const { return config_; }

	// Generate complete tool change G-code sequence
	QStringList generateToolChangeGcode(int fromTool, int toTool) const;

	// Generate probe sequence for tool length offset
	QStringList generateProbeSequence(int toolNumber) const;

private:
	ToolChangeConfig config_;

	QStringList generatePauseSequence(int toTool) const;
	QStringList generateAtcSequence(int toTool) const;
	QStringList generateMacroSequence(int toTool) const;
};

} // namespace laserapp
