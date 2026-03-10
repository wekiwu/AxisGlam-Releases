# Mesh QFD System

This package implements a complete Quality Function Deployment (QFD) system for mesh readiness before manufacturing.

## Included files

- `SYSTEM_OVERVIEW.md`: End-to-end architecture and release policy.
- `IMPLEMENTATION_PLAYBOOK.md`: Step-by-step execution workflow.
- `requirements_register_template.csv`: Requirement intake baseline.
- `engineering_characteristics_register_template.csv`: Measurable HOW register.
- `qfd_house_of_quality_template.csv`: WHAT-to-HOW matrix and prioritization fields.
- `risk_fmea_template.csv`: Risk analysis and mitigation tracking.
- `environment_load_cases_template.csv`: Mission/environment test conditions.
- `verification_plan_dvpr_template.csv`: Verification mapping and acceptance criteria.
- `traceability_matrix_template.csv`: Requirement-to-test-to-gate traceability.
- `mesh_gate_checklist_template.csv`: Hard pass/fail release gates.
- `mesh_readiness_index_template.csv`: Weighted scorecard and threshold decision.
- `release_decision_record_template.csv`: Final release governance record.
- `qfd_calculator.py`: Automated scoring and release recommendation.
- `qfd_policy_guard.py`: Policy/schema guard that blocks invalid runs.
- `qfd_cfd_connector.py`: Maps CFD metrics to gates and MRI categories.
- `run_full_qfd_pipeline.py`: One-command full pipeline runner.
- `qfd_signing_key.example.txt`: Example local key file for manifest signatures.
- `cfd_metrics_input_template.csv`: CFD metrics ingestion template.
- `cfd_qfd_mapping_template.csv`: CFD-to-gate/category mapping template.
- `paraview_animation_template.py`: Free ParaView animation script template.
- `FREE_TOOLCHAIN.md`: Free/open-source tool and licensing notes.
- `example_drone_motor_mount_qfd.csv`: Fully worked example.

Calculator outputs:

- `qfd_priority_output.csv`
- `mri_decision_output.csv`
- `release_decision_output.csv`

## Quick start

1. Fill `requirements_register_template.csv` and set safety class.
2. Fill `qfd_house_of_quality_template.csv` relationship matrix.
3. Fill risk (`risk_fmea_template.csv`) and environment (`environment_load_cases_template.csv`) files.
4. Build verification plan in `verification_plan_dvpr_template.csv`.
5. Run checks/tests and fill gate and MRI templates.
6. Run calculator:

```powershell
python qfd_calculator.py
```

1. Review generated outputs:

- `qfd_priority_output.csv`
- `mri_decision_output.csv`

## Full pipeline (CFD + QFD + release)

Run full pipeline and apply CFD-derived updates before QFD scoring:

```powershell
python run_full_qfd_pipeline.py --base . --apply-cfd
```

Optional flags:

- `--animation-path <path>` to explicitly provide an animation file.
- `--link-animation-all` to attach animation evidence to all gate/trace rows.
- `--run-solver none|auto|openfoam|su2` to run a CFD solver before mapping/scoring.
- `--license-policy strict-commercial|oss-research` to control solver-license mode.
- `--solver-case-dir <path>` to point at OpenFOAM/SU2 case folder (auto-detected from `results/` if omitted).
- `--postprocess-cmd "<command>"` to run custom extraction/postprocess command after solve.

Commercial-safe default:

- Default mode is `--license-policy strict-commercial` with `--run-solver none`.
- In this mode, external solver execution is blocked to avoid shipping or invoking copyleft solver flows in a commercial-as-your-own distribution path.
- To run OpenFOAM/SU2 for internal research workflows, explicitly use `--license-policy oss-research`.

Default behavior automatically searches for animation files in:

- `flow_animation.mp4`
- `animation.mp4`
- `results/flow_animation.mp4`
- `results/animation.mp4`
- `evidence/flow_animation.mp4`
- `evidence/animation.mp4`

Primary outputs:

- `qfd_policy_guard_report.csv`
- `cfd_gate_updates_output.csv`
- `cfd_category_updates_output.csv`
- `cfd_connector_summary.csv`
- `cfd_flow_report.html`
- `qfd_priority_output.csv`
- `mri_decision_output.csv`
- `release_decision_output.csv`
- `full_qfd_pipeline_summary.csv`
- `run_manifest.json`
- `run_manifest.csv`
- `run_manifest.sig` (when signing is enabled)
- `release_dashboard.html`
- `runs_index.csv`
- `runs_history.html`

`cfd_flow_report.html` shows:

- Embedded flow animation (if `flow_animation.mp4` / `animation.mp4` is available)
- Key CFD values (drag, stress/pressure, lift, vibration/separation)
- Mapped gate pass/fail rows tied to those metrics

In-app display:

- `Run Mesh QFD Analysis` now opens a built-in `CFD/QFD Reports` dock in AxisGlam.
- The dock loads `cfd_flow_report.html` (or `release_dashboard.html` fallback) directly in the app.
- Links in the dock can open local artifacts (CSV/animation) when needed.

Solver stage behavior:

- With `--license-policy oss-research`, the pipeline can launch OpenFOAM (`foamRun`, `simpleFoam`, `pimpleFoam`, or app from `controlDict`) or SU2 (`SU2_CFD`) when available in PATH.
- Solver and optional postprocess are recorded as `CFD_Solver` and `CFD_Postprocess` steps in `full_qfd_pipeline_summary.csv`.
- Any solver/postprocess failure forces final decision to `HOLD` for safety.

Run artifacts:

- Every run writes immutable artifacts to `runs/<timestamp>/`.
- Latest key outputs are mirrored to the root QFD folder for UI compatibility.
- Run manifest files include SHA-256 hashes for input/output files and tool scripts.
- Policy guard report is generated each run and can force `HOLD` when schema/policy prerequisites fail.
- Manifest signing: set `QFD_SIGNING_KEY` or create `qfd_signing_key.txt` to emit `run_manifest.sig`.

Automatic evidence insertion:

- If an animation file is found, pipeline links it into:
  - `mesh_gate_checklist_template.csv` (`Evidence_Link`) for environmental gates by default (`G11`, `G12`)
  - `traceability_matrix_template.csv` (`Evidence_Link`) for environmental/vibration-related trace rows

## Free animation workflow

Generate flow animation with free ParaView:

```powershell
pvpython paraview_animation_template.py --input results/case.foam --out flow_animation.mp4 --field U
```

Then link `flow_animation.mp4` in:

- `mesh_gate_checklist_template.csv` (`Evidence_Link`)
- `traceability_matrix_template.csv` (`Evidence_Link`)

## Scales

- Relationship: 9 = strong, 3 = medium, 1 = weak, 0 = none.
- Severity (S), Occurrence (O), Detectability (D): 1 (best) to 5 (worst).
- Environment multiplier: 1.00 (nominal), 1.15 (moderate), 1.30 (harsh), 1.50 (extreme).

## Key formulas

For each HOW row:

- QFD base score = sum(WHAT importance * relationship score).
- Risk Priority Number (RPN) = S \* O \* D.
- Normalized risk factor = RPN / 125.
- Priority score = QFD base score \* (1 + normalized risk factor) \* environment multiplier.

Mesh Readiness Index (MRI):

- MRI = sum(category score * category weight).

## Release rules

- No failed hard gates.
- No open high/critical risk actions.
- Full DVPR evidence coverage.
- Critical safety class enforces category floors (C3/C4) when configured.
- Nonconformance penalties are applied when configured in MRI scoring guide.
- MRI threshold by safety class:
  - Critical: >= 90
  - High: >= 85
  - Medium: >= 80
  - Low/prototype: >= 75
