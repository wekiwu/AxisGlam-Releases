// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace laserapp {

enum class PcbIssueSeverity {
	Info,
	Warning,
	Error
};

struct PcbComponent {
	QString reference;
	QString type;
	QString value;
	QString footprint;
};

struct PcbNet {
	QString name;
	QStringList nodes;
};

struct PcbRuleSet {
	double traceWidthMm = 0.25;
	double clearanceMm = 0.20;
	double viaDrillMm = 0.30;
	double copperToEdgeMm = 0.25;
};

struct PcbDesignSpec {
	QString projectName;
	double boardWidthMm = 100.0;
	double boardHeightMm = 80.0;
	int layerCount = 2;
	QString boardShape = QStringLiteral("rect");
	QString intendedUse;
	QString inputPower;
	bool hasUsbConnector = false;
	bool requiresIsolation = false;
	bool fastPrototypeRequested = false;
	QVector<PcbComponent> components;
	QVector<PcbNet> nets;
	PcbRuleSet rules;
};

struct PcbIssue {
	PcbIssueSeverity severity = PcbIssueSeverity::Info;
	QString code;
	QString message;
	QString recommendation;
};

struct CircuitTestReport {
	QVector<PcbIssue> issues;
	int errorCount = 0;
	int warningCount = 0;

	bool hasBlockingIssues() const { return errorCount > 0; }
};

struct RapidPrototypePlan {
	QString approach;
	QStringList steps;
	QStringList requiredTools;
	QStringList deliverables;
	double estimatedHours = 0.0;
};

struct PcbConnection {
	QString from;
	QString to;
	QString net;
};

struct FullWorkingCircuit {
	QString architecture;
	QVector<PcbConnection> connections;
	QStringList testPoints;
	QStringList firmwareBringupChecklist;
};

QString pcbIssueSeverityLabel(PcbIssueSeverity severity);
QString formatFullCircuitNetlistJson(const PcbDesignSpec &spec,
							 const FullWorkingCircuit &circuit);
QString formatCircuitTestReportMarkdown(const PcbDesignSpec &spec,
										const CircuitTestReport &report,
						const RapidPrototypePlan &plan,
						const FullWorkingCircuit &circuit);

} // namespace laserapp
