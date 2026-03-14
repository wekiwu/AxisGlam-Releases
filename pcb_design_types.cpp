// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_design_types.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace laserapp {

QString pcbIssueSeverityLabel(PcbIssueSeverity severity)
{
	switch (severity) {
	case PcbIssueSeverity::Info:
		return QStringLiteral("INFO");
	case PcbIssueSeverity::Warning:
		return QStringLiteral("WARN");
	case PcbIssueSeverity::Error:
		return QStringLiteral("ERROR");
	}
	return QStringLiteral("INFO");
}

QString formatFullCircuitNetlistJson(const PcbDesignSpec &spec,
							 const FullWorkingCircuit &circuit)
{
	QJsonObject root;
	root[QStringLiteral("project")] = spec.projectName;
	root[QStringLiteral("boardWidthMm")] = spec.boardWidthMm;
	root[QStringLiteral("boardHeightMm")] = spec.boardHeightMm;
	root[QStringLiteral("layers")] = spec.layerCount;
	root[QStringLiteral("architecture")] = circuit.architecture;

	QJsonArray components;
	for (const auto &c : spec.components) {
		QJsonObject obj;
		obj[QStringLiteral("ref")] = c.reference;
		obj[QStringLiteral("type")] = c.type;
		obj[QStringLiteral("value")] = c.value;
		obj[QStringLiteral("footprint")] = c.footprint;
		components.append(obj);
	}
	root[QStringLiteral("components")] = components;

	QJsonArray nets;
	for (const auto &n : spec.nets) {
		QJsonObject obj;
		obj[QStringLiteral("name")] = n.name;
		QJsonArray nodes;
		for (const auto &node : n.nodes)
			nodes.append(node);
		obj[QStringLiteral("nodes")] = nodes;
		nets.append(obj);
	}
	root[QStringLiteral("nets")] = nets;

	QJsonArray connections;
	for (const auto &c : circuit.connections) {
		QJsonObject obj;
		obj[QStringLiteral("from")] = c.from;
		obj[QStringLiteral("to")] = c.to;
		obj[QStringLiteral("net")] = c.net;
		connections.append(obj);
	}
	root[QStringLiteral("connections")] = connections;

	return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString formatCircuitTestReportMarkdown(const PcbDesignSpec &spec,
										const CircuitTestReport &report,
										const RapidPrototypePlan &plan,
										const FullWorkingCircuit &circuit)
{
	QString out;
	QTextStream s(&out);

	s << "# PCB Design Review\n\n";
	s << "## Design Summary\n";
	s << "- Project: " << (spec.projectName.isEmpty() ? QStringLiteral("Unnamed") : spec.projectName) << "\n";
	s << "- Board: " << spec.boardWidthMm << " mm x " << spec.boardHeightMm << " mm\n";
	s << "- Layers: " << spec.layerCount << "\n";
	s << "- Components: " << spec.components.size() << "\n";
	s << "- Nets: " << spec.nets.size() << "\n";
	s << "- Rules: trace " << spec.rules.traceWidthMm
	  << " mm, clearance " << spec.rules.clearanceMm
	  << " mm, via drill " << spec.rules.viaDrillMm << " mm\n\n";

	s << "## Circuit Tester Result\n";
	s << "- Errors: " << report.errorCount << "\n";
	s << "- Warnings: " << report.warningCount << "\n";
	s << "- Status: "
	  << (report.hasBlockingIssues() ? QStringLiteral("FAILED") : QStringLiteral("PASS (prototype-ready)"))
	  << "\n\n";

	if (report.issues.isEmpty()) {
		s << "No issues detected by the current rule set.\n\n";
	} else {
		s << "### Issues\n";
		for (const auto &issue : report.issues) {
			s << "- [" << pcbIssueSeverityLabel(issue.severity) << "] "
			  << issue.code << ": " << issue.message;
			if (!issue.recommendation.isEmpty()) {
				s << " | Fix: " << issue.recommendation;
			}
			s << "\n";
		}
		s << "\n";
	}

	s << "## Rapid Prototype Plan\n";
	s << "- Approach: " << plan.approach << "\n";
	s << "- Estimated time: " << plan.estimatedHours << " hours\n\n";

	if (!plan.requiredTools.isEmpty()) {
		s << "### Tools\n";
		for (const auto &tool : plan.requiredTools)
			s << "- " << tool << "\n";
		s << "\n";
	}

	if (!plan.steps.isEmpty()) {
		s << "### Steps\n";
		for (int i = 0; i < plan.steps.size(); ++i)
			s << i + 1 << ". " << plan.steps[i] << "\n";
		s << "\n";
	}

	if (!plan.deliverables.isEmpty()) {
		s << "### Deliverables\n";
		for (const auto &item : plan.deliverables)
			s << "- " << item << "\n";
	}

	s << "\n## Text to Full Working Circuit\n";
	s << "- Architecture: " << circuit.architecture << "\n";
	s << "- Synthesized connections: " << circuit.connections.size() << "\n";

	if (!circuit.testPoints.isEmpty()) {
		s << "\n### Recommended Test Points\n";
		for (const auto &tp : circuit.testPoints)
			s << "- " << tp << "\n";
	}

	if (!circuit.firmwareBringupChecklist.isEmpty()) {
		s << "\n### Bring-up Checklist\n";
		for (int i = 0; i < circuit.firmwareBringupChecklist.size(); ++i)
			s << i + 1 << ". " << circuit.firmwareBringupChecklist[i] << "\n";
	}

	return out;
}

} // namespace laserapp
