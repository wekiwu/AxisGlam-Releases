# QFD Implementation Playbook

## Phase 0: Setup

1. Create release folder for each part revision.
2. Copy all CSV templates into that folder.
3. Assign owners and due dates.

## Phase 1: Intake and decomposition

1. Fill `requirements_register_template.csv`.
2. Define safety class and mission profile.
3. Approve requirement set baseline.

## Phase 2: QFD prioritization

1. Fill WHAT importance (1..5) and relationship matrix (9/3/1/0).
2. Fill HOW risk terms (S, O, D) and environment multiplier.
3. Calculate priority scores with `qfd_calculator.py`.
4. Select top HOW controls for budget and schedule focus.

## Phase 3: Risk controls

1. Fill `risk_fmea_template.csv` for all top HOW controls.
2. Add preventive and detection actions.
3. Re-score residual risk after actions.

## Phase 4: Verification plan

1. Fill `verification_plan_dvpr_template.csv`.
2. Ensure each high-priority HOW has at least one objective test.
3. Tie every test to load cases in `environment_load_cases_template.csv`.

## Phase 5: Execute and score

1. Run geometry checks and simulations/tests.
2. Export CFD metrics into `cfd_metrics_input_template.csv` format.
3. Configure thresholds/targets in `cfd_qfd_mapping_template.csv`.
4. Run `python run_full_qfd_pipeline.py --base . --apply-cfd`.
5. Commercial-safe default keeps solver stage off (`--run-solver none`, `--license-policy strict-commercial`).
6. Optional internal research solve: add `--license-policy oss-research --run-solver auto` (or `openfoam`/`su2`) and `--solver-case-dir <case_path>`.
7. Optional postprocess extraction: add `--postprocess-cmd "<command>"`.
8. Record evidence links and measured values.
9. Complete `mesh_gate_checklist_template.csv` and MRI sheet.
10. Compute release recommendation via calculator.

Execution behavior:

- The pipeline creates immutable run outputs under `runs/<timestamp>/`.
- Latest summary outputs are mirrored to the root QFD folder for quick access.
- Release decision enforces: hard gates, MRI threshold, open high-risk FMEA count, DVPR completion, and critical-class category floors.
- Each run generates a release dashboard (`release_dashboard.html`) and hash manifest (`run_manifest.json`, `run_manifest.csv`).
- A policy guard step validates required files/columns and can force a `HOLD` decision when prerequisites fail.
- If signing key is configured, each run emits `run_manifest.sig` for tamper-evidence.
- Run history is aggregated in `runs_index.csv` and `runs_history.html`.

Note: The full pipeline auto-links discovered animation evidence into gate and traceability files.
Use `--animation-path <path>` to force a specific animation file.

## Phase 5A: Optional animation evidence (free)

1. Use ParaView and `paraview_animation_template.py` to export MP4.
2. Attach animation paths to gate and traceability evidence fields.
3. Use animation for review context, not as a substitute for numeric acceptance criteria.

## Phase 6: Release governance

1. Complete `release_decision_record_template.csv`.
2. Close or disposition all high/critical risk actions.
3. Final signoff by quality + engineering authority.

## Cadence recommendation

- Daily during active design iteration.
- Formal gate review at each revision candidate.

## Change control

Any threshold change requires:

- Change request ID.
- Rationale.
- Impact assessment.
- Re-approval by quality and engineering authority.
