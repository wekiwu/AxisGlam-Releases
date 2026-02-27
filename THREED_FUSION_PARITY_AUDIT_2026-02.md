# 3D System Audit (Fusion-Class Benchmark) — 2026-02

## Scope
This audit covers the full 3D journey in LaserApp from concept to final part output:
1. Idea → primitive/sketch-like start
2. Modeling/editing
3. Parametric/history behavior
4. Visualization/inspection
5. Manufacturing prep (additive + subtractive)
6. Output (print/G-code)
7. Reliability/UX/learnability

Benchmark target: Fusion 360-class consumer/prosumer experience.

## Evidence Baseline (Current Implementation)
- 3D scene model, persistence, timeline metadata and dependency-aware statuses: `scene_3d_document.*`
- 3D viewport and interaction stack (navigation, selection, face tools, gizmo, HUD): `canvas_3d_widget.h`, `canvas_3d_widget.cpp`, `canvas_3d_navigation.cpp`, `canvas_3d_interaction.cpp`, `canvas_3d_selection.cpp`, `canvas_3d_gizmo.cpp`, `canvas_3d_drawing.cpp`, `canvas_3d_overlays.cpp`
- 3D design UI + timeline controls: `design_3d_dock.*`, `design_3d_timeline_widget.*`, `design_3d_timeline_helpers.*`
- Manufacturing pane (STL + basic milling workflows): `design_3d_manufacture_widget.cpp`
- Print flow dialog + slicer/printer bridge path: `print_3d_dialog.cpp`, `mainwindow_3d_print.cpp`
- Main 3D tab orchestration and overlays: `mainwindow_3d_design.cpp`

## Fusion-Class Rubric (Weighted)
Scoring scale per category: 0-10

| Category | Weight | Current | Weighted |
|---|---:|---:|---:|
| Core modeling power (solid/surface/history depth) | 20% | 6.8 | 1.36 |
| Parametric reliability (timeline/deps/rebuild determinism) | 15% | 7.8 | 1.17 |
| Sketch + constraints workflow | 12% | 2.0 | 0.24 |
| Assembly/joints/motion | 8% | 1.5 | 0.12 |
| CAM depth + simulation | 15% | 5.4 | 0.81 |
| Additive workflow completeness | 10% | 6.2 | 0.62 |
| UX/discoverability/onboarding | 10% | 6.4 | 0.64 |
| Performance/stability for large scenes | 5% | 6.1 | 0.31 |
| Collaboration/versioning/review | 5% | 2.2 | 0.11 |

**Current composite score: 5.38 / 10**

## Stage-by-Stage Journey Audit

### 1) Idea to first geometry
**Strengths**
- Fast primitive authoring and boolean operations.
- Good direct entry into 3D tab flow.

**Gaps vs Fusion-class**
- No true sketch workspace with constraints/dimensions.
- No template-driven part generators with editable design intent history.

**Priority improvements**
- Add sketch plane mode with dimensions and constraints.
- Add starter templates (bracket, enclosure, plate, shaft mount) with editable parameters.

### 2) Modeling/editing
**Strengths**
- Object/face tools, transform gizmo, keyboard shortcuts.
- Existing feature timeline and replay/edit pathways now dependency-aware.

**Gaps**
- Limited advanced operations (fillet/chamfer/shell/draft/pattern/mirror).
- No robust direct-manip handles for precision edits with snap + inferencing.

**Priority improvements**
- Implement feature set: fillet, chamfer, shell, draft, mirror, linear/circular pattern.
- Add inferencing/snapping and precise manipulator input overlays.

### 3) Parametric/history
**Strengths**
- Feature IDs, dependency graph metadata, repair tooling, blocked status visibility.
- Reorder/suppress/edit flow present.

**Gaps**
- No global dependency graph visualization.
- No conflict resolution UI for dependency breakage beyond repair action.

**Priority improvements**
- Add graph view + “why blocked” drill-down panel.
- Add transaction-safe rebuild diagnostics and per-feature health badges.

### 4) Visualization/inspection
**Strengths**
- HUD, camera presets, orientation tools, shading modes.
- Stress overlay concept exists.

**Gaps**
- Limited inspection stack (section analysis, zebra/curvature, draft analysis, interference).
- No robust measure/compare tools for engineering checks.

**Priority improvements**
- Add measure toolset (distance/angle/radius/min-clearance).
- Add section analysis planes and interference checking.

### 5) Manufacturing prep (CAM)
**Strengths**
- Basic milling strategies, parameterized form, selected-only scope.
- G-code generation/preview entry points.

**Gaps**
- Missing setup model parity with Fusion (stock, WCS, fixtures, tool libraries at production depth).
- No reliable simulation/collision verification loop.

**Priority improvements**
- Add Setup object (stock, WCS, machine limits, fixtures).
- Add operation graph with roughing/finishing presets and tool libraries.
- Add simulation and collision warnings with confidence levels.

### 6) Additive path
**Strengths**
- STL export + print/slice dialog flow + bridge hooks.

**Gaps**
- No comprehensive printability checks (thin walls, overhangs, support heatmaps).
- No integrated orientation optimization and support strategy guidance.

**Priority improvements**
- Add printability analyzer and auto-orientation suggestions.
- Add support/cooling risk overlays before slicing.

### 7) UX, onboarding, reliability
**Strengths**
- Modular viewport + dock architecture.
- Context menus, shortcuts, overlays, timeline inspector enhancements.

**Gaps**
- No role/task onboarding paths and guided “first successful part” journey.
- Limited telemetry-driven UX loop and explicit reliability dashboards.

**Priority improvements**
- Add guided workflows for first 5 key tasks.
- Add instrumentation for task completion time, error types, and drop-off points.

## Top 12 Gaps to Close for Fusion-Class Perception
1. Constraint-based sketch mode
2. Parametric feature breadth (fillet/chamfer/shell/draft/pattern/mirror)
3. Assembly/joint system with motion
4. Setup-centric CAM model
5. Tool library + presets + machine profiles (deep)
6. Toolpath simulation with collision/interference checks
7. Manufacturing diagnostics and confidence warnings
8. Printability analyzer and orientation assistant
9. Measurement/inspection workspace
10. Dependency graph visualization and diagnostics
11. Guided onboarding and contextual help
12. Data lifecycle features (versioning, compare, rollback, review notes)

## 10/10 Reality Check
A “10/10 consumer rating” cannot be claimed by implementation alone; it must be proven by user outcomes.

Required validation gates:
- SUS >= 85
- Task success >= 95% for core workflows
- P95 crash-free sessions >= 99.8%
- Time-to-first-manufacturable-part reduced by >= 40%
- NPS >= 50 on active 3D users

## Recommended Execution Roadmap (Until 10/10 Metrics)

### Phase A — Sketch + Parametric Core (critical)
- Build sketch mode (constraints/dimensions/closed profile diagnostics)
- Add first-class feature operations (fillet/chamfer/shell/pattern/mirror)
- Deterministic rebuild diagnostics + graph view

**Exit criteria**: parametric workflows handle 80% of common parts without manual workaround.

### Phase B — CAM Competitiveness
- Setup object + operation tree + tool library
- Roughing/finishing templates and simulation pass
- Collision and machine-limit checks

**Exit criteria**: users can produce reliable 2.5D/3-axis jobs with confidence checks.

### Phase C — Additive Intelligence
- Printability analyzer
- Orientation/support advisor
- One-click profile presets by material/printer

**Exit criteria**: first-pass print success materially improves in user tests.

### Phase D — Assembly + Validation
- Joints/mates, simple kinematic checks
- Interference and clearance tools

**Exit criteria**: small mechanisms can be validated before fabrication.

### Phase E — UX Excellence + Telemetry Loop
- Guided workflows, inline diagnostics, progressive disclosure
- Instrumentation + monthly UX score review cycle

**Exit criteria**: metric gates above achieved for 2 consecutive releases.

## Immediate High-ROI Backlog (Next 6 Iterations)
1. Sketch mode MVP (planes, constraints, dimensions)
2. Feature operations pack: fillet/chamfer/shell
3. Setup object + CAM operation tree UI
4. Toolpath simulation and collision warnings
5. Printability analyzer with overhang/thin-wall overlays
6. Telemetry + task funnel dashboard for 3D workflows

## Final Assessment
- Current system is strong for an integrated laser/CNC/3D hybrid platform and is trending correctly.
- It is **not yet Fusion-class** in sketch/assembly/CAM-depth and validation completeness.
- With the roadmap above and outcome-based release gating, reaching sustained 9.5-10.0 user sentiment is realistic over multiple iterations.
