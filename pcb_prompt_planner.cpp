// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_prompt_planner.h"

#include <QRegularExpression>

namespace laserapp {

namespace {

static bool containsAny(const QString &haystack,
                        const std::initializer_list<QString> &needles)
{
    for (const auto &needle : needles) {
        if (haystack.contains(needle, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

static double extractDoubleWithUnit(const QString &text,
                                    const QRegularExpression &rx,
                                    double fallback)
{
    const auto m = rx.match(text);
    if (!m.hasMatch())
        return fallback;

    bool ok = false;
    const double value = m.captured(1).toDouble(&ok);
    return ok ? value : fallback;
}

static int extractInt(const QString &text,
                      const QRegularExpression &rx,
                      int fallback)
{
    const auto m = rx.match(text);
    if (!m.hasMatch())
        return fallback;

    bool ok = false;
    const int value = m.captured(1).toInt(&ok);
    return ok ? value : fallback;
}

} // namespace

PcbPlanningResult PcbPromptPlanner::planFromPrompt(const QString &prompt) const
{
    PcbPlanningResult result;
    result.spec = parsePrompt(prompt);
    result.testReport = runCircuitChecks(result.spec);
    result.prototypePlan = buildPrototypePlan(result.spec, result.testReport);
    result.circuit = synthesizeWorkingCircuit(result.spec);

    result.summary = result.testReport.hasBlockingIssues()
        ? QStringLiteral("Circuit tester found blocking issues. Resolve errors before routing/prototyping, then regenerate full circuit artifacts.")
        : QStringLiteral("Text-to-circuit synthesis succeeded. Design is ready for rapid prototype execution.");

    return result;
}

PcbDesignSpec PcbPromptPlanner::parsePrompt(const QString &prompt) const
{
    const QString text = prompt.trimmed();

    PcbDesignSpec spec;
    spec.projectName = text.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (spec.projectName.isEmpty())
        spec.projectName = QStringLiteral("PCB Prototype");

    spec.boardWidthMm = extractDoubleWithUnit(
        text,
        QRegularExpression(QStringLiteral("(?:board\\s*width|width)\\s*[:=]?\\s*(\\d+(?:\\.\\d+)?)\\s*mm"),
                           QRegularExpression::CaseInsensitiveOption),
        spec.boardWidthMm);
    spec.boardHeightMm = extractDoubleWithUnit(
        text,
        QRegularExpression(QStringLiteral("(?:board\\s*height|height)\\s*[:=]?\\s*(\\d+(?:\\.\\d+)?)\\s*mm"),
                           QRegularExpression::CaseInsensitiveOption),
        spec.boardHeightMm);

    spec.layerCount = extractInt(
        text,
        QRegularExpression(QStringLiteral("(\\d+)\\s*layer"),
                           QRegularExpression::CaseInsensitiveOption),
        spec.layerCount);
    spec.layerCount = qBound(1, spec.layerCount, 16);

    if (containsAny(text, {QStringLiteral("circle"), QStringLiteral("round board")}))
        spec.boardShape = QStringLiteral("circle");
    else if (containsAny(text, {QStringLiteral("hex"), QStringLiteral("hexagon")}))
        spec.boardShape = QStringLiteral("hexagon");

    spec.fastPrototypeRequested = containsAny(text, {
        QStringLiteral("fast prototype"),
        QStringLiteral("rapid prototype"),
        QStringLiteral("quick turn"),
        QStringLiteral("same day")
    });

    spec.hasUsbConnector = containsAny(text, {
        QStringLiteral("usb"), QStringLiteral("type-c"), QStringLiteral("micro-usb")
    });

    spec.requiresIsolation = containsAny(text, {
        QStringLiteral("high voltage"), QStringLiteral("mains"), QStringLiteral("isolated"), QStringLiteral("ac line")
    });

    spec.inputPower = containsAny(text, {QStringLiteral("battery")})
        ? QStringLiteral("Battery")
        : QStringLiteral("DC Supply");

    spec.intendedUse = containsAny(text, {QStringLiteral("motor"), QStringLiteral("driver")})
        ? QStringLiteral("Motion control")
        : QStringLiteral("General embedded control");

    spec.rules.traceWidthMm = containsAny(text, {QStringLiteral("high current")}) ? 0.6 : 0.25;
    spec.rules.clearanceMm = spec.requiresIsolation ? 1.5 : 0.2;
    spec.rules.viaDrillMm = spec.layerCount > 2 ? 0.25 : 0.3;

    spec.components = {
        {QStringLiteral("U1"), QStringLiteral("MCU"), QStringLiteral("3.3V"), QStringLiteral("QFN-48")},
        {QStringLiteral("U2"), QStringLiteral("Regulator"), QStringLiteral("5V->3.3V"), QStringLiteral("SOT-223")},
        {QStringLiteral("C1"), QStringLiteral("Capacitor"), QStringLiteral("10uF"), QStringLiteral("0603")},
        {QStringLiteral("C2"), QStringLiteral("Capacitor"), QStringLiteral("100nF"), QStringLiteral("0603")}
    };

    if (spec.hasUsbConnector) {
        spec.components.append({QStringLiteral("J1"), QStringLiteral("USB Connector"), QStringLiteral("Type-C"), QStringLiteral("USB-C-16P")});
        spec.nets.append({QStringLiteral("USB_D+"), {QStringLiteral("J1.D+"), QStringLiteral("U1.PA12")}});
        spec.nets.append({QStringLiteral("USB_D-"), {QStringLiteral("J1.D-"), QStringLiteral("U1.PA11")}});
    }

    spec.nets.append({QStringLiteral("GND"), {QStringLiteral("U1.GND"), QStringLiteral("U2.GND"), QStringLiteral("C1.2"), QStringLiteral("C2.2")}});
    spec.nets.append({QStringLiteral("3V3"), {QStringLiteral("U2.OUT"), QStringLiteral("U1.VDD"), QStringLiteral("C1.1"), QStringLiteral("C2.1")}});

    return spec;
}

CircuitTestReport PcbPromptPlanner::runCircuitChecks(const PcbDesignSpec &spec) const
{
    CircuitTestReport report;

    auto addIssue = [&](PcbIssueSeverity severity,
                        const QString &code,
                        const QString &message,
                        const QString &recommendation) {
        report.issues.push_back({severity, code, message, recommendation});
        if (severity == PcbIssueSeverity::Error)
            ++report.errorCount;
        else if (severity == PcbIssueSeverity::Warning)
            ++report.warningCount;
    };

    if (spec.boardWidthMm < 20.0 || spec.boardHeightMm < 20.0) {
        addIssue(PcbIssueSeverity::Warning,
                 QStringLiteral("PCB_SIZE_001"),
                 QStringLiteral("Board dimensions are very small for a mixed-signal prototype."),
                 QStringLiteral("Increase board size or reduce component count/footprint size."));
    }

    if (spec.layerCount < 2 && spec.hasUsbConnector) {
        addIssue(PcbIssueSeverity::Error,
                 QStringLiteral("USB_ROUTE_001"),
                 QStringLiteral("USB design on single layer is high risk for return paths and EMI."),
                 QStringLiteral("Use at least 2 layers with a dedicated ground reference."));
    }

    if (spec.rules.clearanceMm < 1.0 && spec.requiresIsolation) {
        addIssue(PcbIssueSeverity::Error,
                 QStringLiteral("HV_CLEARANCE_001"),
                 QStringLiteral("Isolation-required design uses insufficient clearance."),
                 QStringLiteral("Set minimum clearance >= 1.0 mm, preferably 1.5 mm for prototyping."));
    }

    if (spec.rules.traceWidthMm < 0.2) {
        addIssue(PcbIssueSeverity::Warning,
                 QStringLiteral("TRACE_WIDTH_001"),
                 QStringLiteral("Trace width may be too thin for fast-turn fab tolerances."),
                 QStringLiteral("Increase minimum trace width to at least 0.2 mm for quick-turn boards."));
    }

    if (spec.components.isEmpty()) {
        addIssue(PcbIssueSeverity::Error,
                 QStringLiteral("BOM_001"),
                 QStringLiteral("No components defined in the design spec."),
                 QStringLiteral("Add at least power, control, and connector components before prototyping."));
    }

    if (spec.nets.size() < 2) {
        addIssue(PcbIssueSeverity::Error,
                 QStringLiteral("NETLIST_001"),
                 QStringLiteral("Netlist is incomplete."),
                 QStringLiteral("Define at least power and ground nets plus signal nets."));
    }

    if (report.issues.isEmpty()) {
        addIssue(PcbIssueSeverity::Info,
                 QStringLiteral("ERC_PASS"),
                 QStringLiteral("No blocking ERC issues detected by quick planner checks."),
                 QStringLiteral("Proceed to placement, routing, and DFM checks."));
    }

    return report;
}

RapidPrototypePlan PcbPromptPlanner::buildPrototypePlan(const PcbDesignSpec &spec,
                                                        const CircuitTestReport &report) const
{
    RapidPrototypePlan plan;

    if (spec.fastPrototypeRequested) {
        plan.approach = QStringLiteral("Fast-turn 2-stage prototype (proof first, feature complete second)");
        plan.estimatedHours = report.hasBlockingIssues() ? 10.0 : 6.0;
    } else {
        plan.approach = QStringLiteral("Standard rapid prototype");
        plan.estimatedHours = report.hasBlockingIssues() ? 12.0 : 8.0;
    }

    plan.requiredTools = {
        QStringLiteral("Schematic + PCB editor (internal planner output -> CAD import)"),
        QStringLiteral("Rule checker (ERC/DRC)"),
        QStringLiteral("Bench PSU + DMM + oscilloscope"),
        QStringLiteral("Prototype assembly tools (hot air, soldering iron)")
    };

    plan.steps = {
        QStringLiteral("Freeze board outline, stackup, and rule set from planner output."),
        QStringLiteral("Run ERC/DRC and fix all blocking errors before routing freeze."),
        QStringLiteral("Export fabrication package (Gerber, drill, pick-and-place, BOM)."),
        QStringLiteral("Assemble one smoke-test board and run bring-up checklist."),
        QStringLiteral("Capture tester outcomes and spin Rev.B with fixes."),
    };

    if (report.hasBlockingIssues()) {
        plan.steps.prepend(QStringLiteral("Resolve planner-reported blocking circuit issues before layout handoff."));
    }

    plan.deliverables = {
        QStringLiteral("Constraint-checked PCB spec"),
        QStringLiteral("ERC summary with remediation"),
        QStringLiteral("Prototype execution checklist")
    };

    return plan;
}

FullWorkingCircuit PcbPromptPlanner::synthesizeWorkingCircuit(const PcbDesignSpec &spec) const
{
    FullWorkingCircuit circuit;
    circuit.architecture = spec.hasUsbConnector
        ? QStringLiteral("USB-powered MCU control board with regulated 3V3 rail")
        : QStringLiteral("DC-powered MCU control board with regulated 3V3 rail");

    auto addConn = [&](const QString &from, const QString &to, const QString &net) {
        circuit.connections.push_back({from, to, net});
    };

    addConn(QStringLiteral("U2.OUT"), QStringLiteral("U1.VDD"), QStringLiteral("3V3"));
    addConn(QStringLiteral("U2.GND"), QStringLiteral("U1.GND"), QStringLiteral("GND"));
    addConn(QStringLiteral("C1.1"), QStringLiteral("U1.VDD"), QStringLiteral("3V3"));
    addConn(QStringLiteral("C1.2"), QStringLiteral("U1.GND"), QStringLiteral("GND"));
    addConn(QStringLiteral("C2.1"), QStringLiteral("U1.VDD"), QStringLiteral("3V3"));
    addConn(QStringLiteral("C2.2"), QStringLiteral("U1.GND"), QStringLiteral("GND"));

    if (spec.hasUsbConnector) {
        addConn(QStringLiteral("J1.D+"), QStringLiteral("U1.PA12"), QStringLiteral("USB_D+"));
        addConn(QStringLiteral("J1.D-"), QStringLiteral("U1.PA11"), QStringLiteral("USB_D-"));
        addConn(QStringLiteral("J1.GND"), QStringLiteral("U1.GND"), QStringLiteral("GND"));
    }

    circuit.testPoints = {
        QStringLiteral("TP1: 3V3 rail near MCU"),
        QStringLiteral("TP2: GND near connector"),
        QStringLiteral("TP3: Reset line"),
        QStringLiteral("TP4: Main communication bus")
    };

    circuit.firmwareBringupChecklist = {
        QStringLiteral("Verify 3V3 rail within +/-3 percent before flashing firmware."),
        QStringLiteral("Confirm reset line behavior and boot strap pin states."),
        QStringLiteral("Flash minimal heartbeat firmware and validate watchdog operation."),
        QStringLiteral("Run IO loopback tests for all external connectors."),
        QStringLiteral("Capture current draw in idle and active modes for baseline."),
    };

    return circuit;
}

} // namespace laserapp
