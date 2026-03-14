// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "pcb_design_types.h"

namespace laserapp {

struct PcbPlanningResult {
	PcbDesignSpec spec;
	CircuitTestReport testReport;
	RapidPrototypePlan prototypePlan;
	FullWorkingCircuit circuit;
	QString summary;
};

class PcbPromptPlanner {
public:
	PcbPlanningResult planFromPrompt(const QString &prompt) const;

private:
	PcbDesignSpec parsePrompt(const QString &prompt) const;
	CircuitTestReport runCircuitChecks(const PcbDesignSpec &spec) const;
	RapidPrototypePlan buildPrototypePlan(const PcbDesignSpec &spec,
										  const CircuitTestReport &report) const;
	FullWorkingCircuit synthesizeWorkingCircuit(const PcbDesignSpec &spec) const;
};

} // namespace laserapp
