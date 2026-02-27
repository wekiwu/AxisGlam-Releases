# 3D Product Audit & Execution Plan (Fusion-Class Track)

## Current Baseline
- 3D object/face modeling viewport with transform gizmos and shortcuts.
- Scene/document persistence, multi-tab integration, and manufacture overlay panels.
- Basic additive path: STL export + print dialog handoff.
- Basic subtractive path: CNC G-code generation from mesh silhouette.
- Stress overlay with per-object material and infill parameters.

## Target Definition ("10/10")
A 10/10 consumer/prosumer score is defined by **measured outcomes**, not just features:
- SUS usability >= 85
- Task success >= 95% on first attempt for core tasks
- Crash-free sessions >= 99.8%
- Median time-to-part reduced by >= 40% from current baseline
- NPS >= 50 for 3D workflow users

## Capability Gaps vs Fusion-Class Experience
1. Parametric feature history/timeline with editable operations
2. Constraint-driven sketching and dimension workflows
3. Assembly/mates/joints and motion validation
4. CAM strategy depth, tool libraries, setup/work coordinate UX, simulation
5. Validation stack: manufacturability checks, collision checks, warnings
6. Guided onboarding and discoverability

## Execution Phases

### Phase 1 (Now) — Manufacturing & Workflow Foundation
- Deliverable A: Milling operations panel with editable tool/pathing parameters
- Deliverable B: Selected-only vs visible-object toolpath scope
- Deliverable C: Toolpath preview with move counts and export flow
- Deliverable D: More robust mesh projection contouring for 2.5D

### Phase 2 — Parametric Feature Timeline MVP
- Feature list for create/extrude/boolean/transform ops
- Suppress/reorder/edit operation parameters
- Deterministic scene rebuild from timeline

### Phase 3 — Sketch-to-Solid Workflow
- Constraint sketch mode (parallel, perpendicular, coincident, dimensions)
- Profile validation and direct extrude/revolve from sketches

### Phase 4 — CAM Expansion
- Roughing/finishing templates
- Tool library persistence (materials + feeds/speeds presets)
- Setup definitions (stock, origin, fixture assumptions)
- 2.5D toolpath simulation and collision warnings

### Phase 5 — Reliability & UX Excellence
- Task-guided onboarding
- Error diagnosis and actionable warnings
- Performance optimization and large-model handling

## Milestone Score Gates
- End Phase 1: 7.4/10
- End Phase 2: 8.2/10
- End Phase 3: 8.8/10
- End Phase 4: 9.3/10
- End Phase 5: 9.6-10/10 with validation targets met

## Notes
- Reaching 10/10 requires iterative releases and user telemetry loops.
- This plan is intentionally measurable and implementation-oriented.
