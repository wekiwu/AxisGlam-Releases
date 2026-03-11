#!/usr/bin/env python3
"""Run full CFD-to-QFD pipeline.

Steps:
1) Optional CFD->QFD mapping apply
2) QFD priority/MRI calculation
3) Write final pipeline summary
"""

from __future__ import annotations

import argparse
import csv
import datetime
import hashlib
import hmac
import json
import os
import platform
import pathlib
import shlex
import shutil
import subprocess
import sys
from typing import Dict, List, Tuple


STRICT_COMMERCIAL = "strict-commercial"
OSS_RESEARCH = "oss-research"


def utc_now_iso_z() -> str:
    return datetime.datetime.now(datetime.UTC).isoformat(timespec="seconds").replace("+00:00", "Z")


def read_csv(path: pathlib.Path) -> List[Dict[str, str]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        out: List[Dict[str, str]] = []
        for row in csv.DictReader(f):
            clean: Dict[str, str] = {}
            for k, v in row.items():
                if k is None:
                    continue
                clean[str(k)] = "" if v is None else str(v)
            out.append(clean)
        return out


def write_csv(path: pathlib.Path, rows: List[Dict[str, str]]) -> None:
    if not rows:
        return
    clean_rows: List[Dict[str, str]] = []
    for row in rows:
        clean: Dict[str, str] = {}
        for k, v in row.items():
            if k is None:
                continue
            clean[str(k)] = "" if v is None else str(v)
        clean_rows.append(clean)
    fieldnames = [k for k in clean_rows[0].keys() if k is not None]
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, extrasaction="ignore")
        w.writeheader()
        w.writerows(clean_rows)


def run_python(script: pathlib.Path, args: List[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run([sys.executable, str(script), *args], cwd=str(script.parent), text=True, capture_output=True, check=False)


def find_solver_case_dir(base: pathlib.Path, explicit: str) -> pathlib.Path | None:
    if explicit:
        p = pathlib.Path(explicit)
        if not p.is_absolute():
            p = base / p
        return p if p.exists() else None

    candidates = [
        base / "results",
        base / "case",
        base / "openfoam_case",
        base / "su2_case",
    ]
    for c in candidates:
        if not c.exists() or not c.is_dir():
            continue
        if (c / "system" / "controlDict").exists():
            return c
        if list(c.glob("*.cfg")):
            return c
    return None


def parse_openfoam_application(case_dir: pathlib.Path) -> str:
    control_dict = case_dir / "system" / "controlDict"
    if not control_dict.exists():
        return ""
    try:
        text = control_dict.read_text(encoding="utf-8", errors="ignore")
    except Exception:
        return ""
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("application"):
            parts = stripped.replace(";", " ").split()
            if len(parts) >= 2:
                return parts[1].strip()
    return ""


def detect_solver_command(mode: str, case_dir: pathlib.Path) -> Tuple[List[str], str]:
    mode_norm = (mode or "auto").strip().lower()
    if mode_norm in {"none", "off", "skip"}:
        return ([], "")

    if mode_norm in {"auto", "openfoam"}:
        app = parse_openfoam_application(case_dir)
        if app and shutil.which(app):
            return ([app], f"OpenFOAM ({app})")
        for cmd in ["foamRun", "simpleFoam", "pimpleFoam", "icoFoam"]:
            if shutil.which(cmd):
                return ([cmd], f"OpenFOAM ({cmd})")
        if mode_norm == "openfoam":
            return ([], "OpenFOAM")

    if mode_norm in {"auto", "su2"}:
        su2 = shutil.which("su2_cfd") or shutil.which("SU2_CFD")
        if su2:
            cfg_candidates = [
                case_dir / "config.cfg",
                case_dir / "su2.cfg",
                case_dir / "case.cfg",
            ]
            cfg = None
            for c in cfg_candidates:
                if c.exists():
                    cfg = c
                    break
            if cfg is None:
                cfgs = sorted(case_dir.glob("*.cfg"))
                cfg = cfgs[0] if cfgs else None
            if cfg is not None:
                return ([su2, str(cfg)], "SU2")
            return ([su2], "SU2")

    return ([], "")


def normalize_solver_mode(mode: str) -> str:
    return (mode or "auto").strip().lower()


def validate_solver_policy(run_mode: str, license_policy: str) -> Tuple[bool, str]:
    mode_norm = normalize_solver_mode(run_mode)
    policy_norm = (license_policy or STRICT_COMMERCIAL).strip().lower()

    if policy_norm == STRICT_COMMERCIAL and mode_norm not in {"none", "off", "skip"}:
        return (
            False,
            "Policy '%s' blocks external CFD solvers. Use --run-solver none (or set --license-policy %s)."
            % (STRICT_COMMERCIAL, OSS_RESEARCH),
        )

    return (True, "")


def run_solver_stage(
    base: pathlib.Path,
    run_mode: str,
    explicit_case_dir: str,
    timeout_sec: int,
    license_policy: str,
) -> Dict[str, str]:
    case_dir = find_solver_case_dir(base, explicit_case_dir)
    mode_norm = normalize_solver_mode(run_mode)

    allowed, policy_msg = validate_solver_policy(mode_norm, license_policy)
    if not allowed:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "1",
            "Stdout": "",
            "Stderr": policy_msg,
        }

    if mode_norm in {"none", "off", "skip"}:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "0",
            "Stdout": "Solver stage skipped (--run-solver none)",
            "Stderr": "",
        }

    if case_dir is None:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "0",
            "Stdout": "Solver stage skipped (no case directory found)",
            "Stderr": "",
        }

    command, solver_label = detect_solver_command(mode_norm, case_dir)
    if not command:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "1",
            "Stdout": "",
            "Stderr": f"No solver executable found for mode '{mode_norm}' in PATH (case={case_dir})",
        }

    try:
        cp = subprocess.run(
            command,
            cwd=str(case_dir),
            text=True,
            capture_output=True,
            check=False,
            timeout=max(1, int(timeout_sec)),
        )
        out = (cp.stdout or "").strip()
        err = (cp.stderr or "").strip()
        prefix = f"solver={solver_label}; case={case_dir}; cmd={' '.join(command)}"
        return {
            "Step": "CFD_Solver",
            "ReturnCode": str(cp.returncode),
            "Stdout": f"{prefix}\n{out}".strip(),
            "Stderr": err,
        }
    except subprocess.TimeoutExpired:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "124",
            "Stdout": "",
            "Stderr": f"Solver timeout after {timeout_sec}s (case={case_dir})",
        }
    except Exception as ex:
        return {
            "Step": "CFD_Solver",
            "ReturnCode": "2",
            "Stdout": "",
            "Stderr": f"Solver execution error: {ex}",
        }


def run_postprocess_stage(base: pathlib.Path, explicit_case_dir: str, postprocess_cmd: str, timeout_sec: int) -> Dict[str, str]:
    cmd_raw = (postprocess_cmd or "").strip()
    if not cmd_raw:
        return {
            "Step": "CFD_Postprocess",
            "ReturnCode": "0",
            "Stdout": "Postprocess stage skipped (no --postprocess-cmd provided)",
            "Stderr": "",
        }

    case_dir = find_solver_case_dir(base, explicit_case_dir) or base
    try:
        command = shlex.split(cmd_raw, posix=False)
        cp = subprocess.run(
            command,
            cwd=str(case_dir),
            text=True,
            capture_output=True,
            check=False,
            timeout=max(1, int(timeout_sec)),
        )
        out = (cp.stdout or "").strip()
        err = (cp.stderr or "").strip()
        return {
            "Step": "CFD_Postprocess",
            "ReturnCode": str(cp.returncode),
            "Stdout": f"case={case_dir}; cmd={cmd_raw}\n{out}".strip(),
            "Stderr": err,
        }
    except subprocess.TimeoutExpired:
        return {
            "Step": "CFD_Postprocess",
            "ReturnCode": "124",
            "Stdout": "",
            "Stderr": f"Postprocess timeout after {timeout_sec}s (case={case_dir})",
        }
    except Exception as ex:
        return {
            "Step": "CFD_Postprocess",
            "ReturnCode": "2",
            "Stdout": "",
            "Stderr": f"Postprocess execution error: {ex}",
        }


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def load_single_row(path: pathlib.Path) -> Dict[str, str]:
    if not path.exists():
        return {}
    rows = read_csv(path)
    return rows[0] if rows else {}


def create_run_dir(base: pathlib.Path) -> pathlib.Path:
    runs_dir = base / "runs"
    runs_dir.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    run_dir = runs_dir / stamp
    i = 1
    while run_dir.exists():
        run_dir = runs_dir / f"{stamp}_{i:02d}"
        i += 1
    run_dir.mkdir(parents=True, exist_ok=False)
    return run_dir


def copy_inputs_to_run_dir(base: pathlib.Path, run_dir: pathlib.Path) -> None:
    inputs = [
        "qfd_house_of_quality_template.csv",
        "mesh_readiness_index_template.csv",
        "mesh_gate_checklist_template.csv",
        "risk_fmea_template.csv",
        "verification_plan_dvpr_template.csv",
        "traceability_matrix_template.csv",
        "cfd_metrics_input_template.csv",
        "cfd_qfd_mapping_template.csv",
        "release_decision_record_template.csv",
    ]
    for name in inputs:
        src = base / name
        if src.exists():
            shutil.copy2(src, run_dir / name)


def mirror_latest_outputs(run_dir: pathlib.Path, base: pathlib.Path) -> None:
    outputs = [
        "qfd_policy_guard_report.csv",
        "qfd_priority_output.csv",
        "mri_decision_output.csv",
        "release_decision_output.csv",
        "cfd_gate_updates_output.csv",
        "cfd_category_updates_output.csv",
        "cfd_connector_summary.csv",
        "cfd_flow_report.html",
        "full_qfd_pipeline_summary.csv",
        "run_manifest.json",
        "run_manifest.csv",
        "run_manifest.sig",
        "release_dashboard.html",
        "runs_index.csv",
        "runs_history.html",
    ]
    for name in outputs:
        src = run_dir / name
        if src.exists():
            shutil.copy2(src, base / name)


def write_cfd_flow_report(run_dir: pathlib.Path, animation_path: pathlib.Path | None) -> None:
    metrics = read_csv(run_dir / "cfd_metrics_input_template.csv") if (run_dir / "cfd_metrics_input_template.csv").exists() else []
    gate_updates = read_csv(run_dir / "cfd_gate_updates_output.csv") if (run_dir / "cfd_gate_updates_output.csv").exists() else []

    metric_map: Dict[str, Dict[str, str]] = {}
    for row in metrics:
        name = (row.get("Metric_Name") or "").strip().lower()
        if name:
            metric_map[name] = row

    def metric_value(*names: str) -> Tuple[str, str]:
        for n in names:
            row = metric_map.get(n.lower())
            if row:
                return (row.get("Value", ""), row.get("Unit", ""))
        return ("", "")

    drag_value, drag_unit = metric_value("drag_coefficient", "drag", "cd")
    stress_value, stress_unit = metric_value("max_von_mises_stress", "von_mises_stress", "max_surface_pressure", "stress_ratio")
    lift_value, lift_unit = metric_value("lift_coefficient", "lift", "cl")
    vib_value, vib_unit = metric_value("rms_accel_response", "vibration", "resonance_separation_margin", "separation_margin_percent")

    animation_label = "No animation file found"
    animation_html = "<div class=\"missing\">No animation file found. Add flow_animation.mp4/animation.mp4 to the QFD folder or pass --animation-path.</div>"
    if animation_path is not None and animation_path.exists():
        try:
            rel = str(animation_path.resolve().relative_to(run_dir.resolve())).replace("\\", "/")
        except Exception:
            rel = str(animation_path.resolve()).replace("\\", "/")
        animation_label = rel
        animation_html = (
            "<video controls autoplay loop muted playsinline preload=\"metadata\" style=\"width:100%;border-radius:10px;border:1px solid #d9e1ef;background:#000\">"
            f"<source src=\"{rel}\" type=\"video/mp4\"/>"
            "Your browser does not support MP4 playback."
            "</video>"
        )

    gate_rows = "".join(
        f"<tr><td>{r.get('Gate_ID','')}</td><td>{r.get('Metric_Name','')}</td><td>{r.get('Measured_Result','')} {r.get('Unit','')}</td><td>{r.get('Pass_Fail','')}</td></tr>"
        for r in gate_updates
        if (r.get("Gate_ID") or "").strip()
    )
    if not gate_rows:
        gate_rows = "<tr><td colspan=\"4\">No mapped gate updates found for this run.</td></tr>"

    def safe(value: str, unit: str) -> str:
        text = (value or "").strip()
        if not text:
            return "n/a"
        suffix = f" {unit.strip()}" if (unit or "").strip() else ""
        return f"{text}{suffix}"

    html = f"""<!doctype html>
<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>CFD 3D Flow Report</title>
<style>
body{{font-family:Segoe UI,Arial,sans-serif;margin:22px;background:#f5f8fc;color:#1f2a3d}}
.card{{background:#fff;border:1px solid #d9e1ef;border-radius:12px;padding:14px;margin-bottom:12px}}
.title{{font-size:22px;font-weight:700}}
.muted{{color:#5f708b;font-size:12px}}
.grid{{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:10px}}
.k{{font-size:12px;text-transform:uppercase;color:#5d6c83}}
.v{{font-size:18px;font-weight:600}}
table{{width:100%;border-collapse:collapse}}
th,td{{border:1px solid #d9e1ef;padding:8px;font-size:12px;text-align:left}}
th{{background:#eef3fb}}
.missing{{padding:12px;border:1px dashed #b8c6de;border-radius:10px;background:#f7faff;color:#42526b}}
</style>
</head>
<body>
  <div class=\"card\"><div class=\"title\">CFD 3D Flow And Load Evidence</div><div class=\"muted\">Run folder: {run_dir}</div></div>
  <div class=\"card\"><div class=\"k\">Animation Source</div><div class=\"v\" style=\"font-size:14px\">{animation_label}</div><div style=\"margin-top:10px\">{animation_html}</div></div>
  <div class=\"card\"><div class=\"grid\">
    <div><div class=\"k\">Drag</div><div class=\"v\">{safe(drag_value, drag_unit)}</div></div>
    <div><div class=\"k\">Stress/Pressure</div><div class=\"v\">{safe(stress_value, stress_unit)}</div></div>
    <div><div class=\"k\">Lift</div><div class=\"v\">{safe(lift_value, lift_unit)}</div></div>
    <div><div class=\"k\">Vibration/Separation</div><div class=\"v\">{safe(vib_value, vib_unit)}</div></div>
  </div></div>
  <div class=\"card\"><h3 style=\"margin-top:0\">Mapped Gate Results</h3>
    <table><thead><tr><th>Gate</th><th>Metric</th><th>Measured</th><th>Pass/Fail</th></tr></thead><tbody>{gate_rows}</tbody></table>
  </div>
</body></html>"""

    (run_dir / "cfd_flow_report.html").write_text(html, encoding="utf-8")


def build_run_manifest(
        run_dir: pathlib.Path,
        base: pathlib.Path,
        connector: pathlib.Path,
        calculator: pathlib.Path,
        pipeline_rows: List[Dict[str, str]],
        decision: str,
) -> Dict[str, object]:
        input_files: List[str] = []
        output_files: List[str] = []
        file_hashes: Dict[str, str] = {}

        for f in sorted(run_dir.iterdir()):
                if not f.is_file():
                        continue
                rel = f.name
                if rel.endswith("_template.csv"):
                        input_files.append(rel)
                else:
                        output_files.append(rel)
                try:
                        file_hashes[rel] = sha256_file(f)
                except Exception:
                        file_hashes[rel] = ""

        tool_hashes: Dict[str, str] = {}
        for tool in [connector, calculator, base / "qfd_cfd_connector.py", base / "qfd_calculator.py", base / "run_full_qfd_pipeline.py"]:
                if tool.exists() and tool.name not in tool_hashes:
                        tool_hashes[tool.name] = sha256_file(tool)

        manifest: Dict[str, object] = {
                "run_directory": str(run_dir),
            "generated_utc": utc_now_iso_z(),
                "decision": decision,
                "python_version": sys.version,
                "platform": platform.platform(),
                "input_files": input_files,
                "output_files": output_files,
                "file_sha256": file_hashes,
                "tool_sha256": tool_hashes,
                "pipeline_steps": pipeline_rows,
        }
        return manifest


def get_signing_key(base: pathlib.Path) -> bytes:
    env_key = os.environ.get("QFD_SIGNING_KEY", "")
    if env_key:
        return env_key.encode("utf-8")
    key_file = base / "qfd_signing_key.txt"
    if key_file.exists():
        raw = key_file.read_text(encoding="utf-8").strip()
        if raw:
            return raw.encode("utf-8")
    return b""


def write_manifest_files(run_dir: pathlib.Path, manifest: Dict[str, object]) -> None:
        json_path = run_dir / "run_manifest.json"
        with json_path.open("w", encoding="utf-8") as f:
                json.dump(manifest, f, indent=2, ensure_ascii=True)

        rows: List[Dict[str, str]] = []
        rows.append({"Section": "Meta", "Key": "run_directory", "Value": str(manifest.get("run_directory", ""))})
        rows.append({"Section": "Meta", "Key": "generated_utc", "Value": str(manifest.get("generated_utc", ""))})
        rows.append({"Section": "Meta", "Key": "decision", "Value": str(manifest.get("decision", ""))})
        rows.append({"Section": "Meta", "Key": "python_version", "Value": str(manifest.get("python_version", ""))})
        rows.append({"Section": "Meta", "Key": "platform", "Value": str(manifest.get("platform", ""))})

        for name, digest in (manifest.get("tool_sha256", {}) or {}).items():
                rows.append({"Section": "ToolHash", "Key": str(name), "Value": str(digest)})

        for name, digest in (manifest.get("file_sha256", {}) or {}).items():
                rows.append({"Section": "FileHash", "Key": str(name), "Value": str(digest)})

        write_csv(run_dir / "run_manifest.csv", rows)


def sign_manifest(base: pathlib.Path, run_dir: pathlib.Path) -> str:
    key = get_signing_key(base)
    manifest_path = run_dir / "run_manifest.json"
    if not manifest_path.exists() or not key:
        return "UNSIGNED"
    payload = manifest_path.read_bytes()
    digest = hmac.new(key, payload, hashlib.sha256).hexdigest()
    (run_dir / "run_manifest.sig").write_text(digest, encoding="utf-8")
    return "HMAC-SHA256"


def update_runs_history(base: pathlib.Path) -> None:
    runs_dir = base / "runs"
    rows: List[Dict[str, str]] = []
    if runs_dir.exists():
        for d in sorted([p for p in runs_dir.iterdir() if p.is_dir()], reverse=True):
            release = load_single_row(d / "release_decision_output.csv")
            mri = load_single_row(d / "mri_decision_output.csv")
            manifest = {}
            if (d / "run_manifest.json").exists():
                try:
                    manifest = json.loads((d / "run_manifest.json").read_text(encoding="utf-8"))
                except Exception:
                    manifest = {}

            rows.append(
                {
                    "Run": d.name,
                    "GeneratedUTC": str(manifest.get("generated_utc", "")),
                    "Decision": str(manifest.get("decision", release.get("Decision", mri.get("Decision", "UNKNOWN")))),
                    "MRI": release.get("MRI", mri.get("MRI", "")),
                    "Threshold": release.get("Threshold", mri.get("Threshold", "")),
                    "OpenHighRisks": release.get("Open_High_Risk_Count", ""),
                    "DVPR": release.get("DVPR_Completion_Percent", ""),
                    "Path": str(d),
                }
            )

    write_csv(base / "runs_index.csv", rows if rows else [{"Run": "", "GeneratedUTC": "", "Decision": "", "MRI": "", "Threshold": "", "OpenHighRisks": "", "DVPR": "", "Path": ""}])

    table_rows = "".join(
        f"<tr><td>{r['Run']}</td><td>{r['GeneratedUTC']}</td><td>{r['Decision']}</td><td>{r['MRI']}</td><td>{r['Threshold']}</td><td>{r['OpenHighRisks']}</td><td>{r['DVPR']}</td><td>{r['Path']}</td></tr>"
        for r in rows
    )
    html = f"""<!doctype html>
<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>QFD Run History</title>
<style>body{{font-family:Segoe UI,Arial,sans-serif;margin:20px;background:#f7f9fc;color:#1f2a3d}}table{{width:100%;border-collapse:collapse;background:#fff}}th,td{{border:1px solid #d9e1ef;padding:8px;font-size:12px;text-align:left}}th{{background:#eef3fb}}</style>
</head><body><h2>QFD Run History</h2><table><thead><tr><th>Run</th><th>UTC</th><th>Decision</th><th>MRI</th><th>Threshold</th><th>OpenHighRisks</th><th>DVPR%</th><th>Path</th></tr></thead><tbody>{table_rows}</tbody></table></body></html>"""
    (base / "runs_history.html").write_text(html, encoding="utf-8")


def write_release_dashboard(run_dir: pathlib.Path, pipeline_rows: List[Dict[str, str]]) -> None:
        release = load_single_row(run_dir / "release_decision_output.csv")
        mri = load_single_row(run_dir / "mri_decision_output.csv")

        decision = release.get("Decision", mri.get("Decision", "UNKNOWN"))
        reasons = release.get("Decision_Reasons", "")
        mri_value = release.get("MRI", mri.get("MRI", ""))
        threshold = release.get("Threshold", mri.get("Threshold", ""))
        gates = release.get("All_Hard_Gates_Passed", mri.get("All_Hard_Gates_Passed", ""))
        risks = release.get("Open_High_Risk_Count", "")
        dvpr = release.get("DVPR_Completion_Percent", "")

        decision_color = "#0a7a2f" if decision == "APPROVE" else "#a02222"

        step_rows = "".join(
                f"<tr><td>{row.get('Step','')}</td><td>{row.get('ReturnCode','')}</td><td>{(row.get('Stdout','') or '')[:140]}</td><td>{(row.get('Stderr','') or '')[:140]}</td></tr>"
                for row in pipeline_rows
        )

        html = f"""<!doctype html>
<html lang=\"en\">
<head>
    <meta charset=\"utf-8\" />
    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1\" />
    <title>QFD Release Dashboard</title>
    <style>
        body {{ font-family: Segoe UI, Arial, sans-serif; margin: 24px; color: #1e1e1e; background: #f7f9fc; }}
        .card {{ background: #fff; border: 1px solid #d9e1ef; border-radius: 12px; padding: 16px; margin-bottom: 14px; }}
        .decision {{ font-size: 22px; font-weight: 700; color: {decision_color}; }}
        .grid {{ display: grid; grid-template-columns: repeat(auto-fit,minmax(180px,1fr)); gap: 10px; }}
        .k {{ color: #54627a; font-size: 12px; text-transform: uppercase; }}
        .v {{ font-size: 18px; font-weight: 600; }}
        table {{ width: 100%; border-collapse: collapse; }}
        th, td {{ border: 1px solid #d9e1ef; padding: 8px; font-size: 12px; text-align: left; }}
        th {{ background: #eef3fb; }}
    </style>
</head>
<body>
    <div class=\"card\">
        <div class=\"decision\">Decision: {decision}</div>
        <div style=\"margin-top:8px; color:#5d6c83;\">Reasons: {reasons or 'n/a'}</div>
    </div>
    <div class=\"card\">
        <div class=\"grid\">
            <div><div class=\"k\">MRI</div><div class=\"v\">{mri_value}</div></div>
            <div><div class=\"k\">Threshold</div><div class=\"v\">{threshold}</div></div>
            <div><div class=\"k\">Gates Passed</div><div class=\"v\">{gates}</div></div>
            <div><div class=\"k\">Open High Risks</div><div class=\"v\">{risks}</div></div>
            <div><div class=\"k\">DVPR %</div><div class=\"v\">{dvpr}</div></div>
        </div>
    </div>
    <div class=\"card\">
        <h3 style=\"margin-top:0\">Pipeline Steps</h3>
        <table>
            <thead><tr><th>Step</th><th>Code</th><th>Stdout</th><th>Stderr</th></tr></thead>
            <tbody>{step_rows}</tbody>
        </table>
    </div>
</body>
</html>
"""
        (run_dir / "release_dashboard.html").write_text(html, encoding="utf-8")


def append_unique_evidence(existing: str, value: str) -> str:
    value = (value or "").strip()
    if not value:
        return existing
    parts = [p.strip() for p in (existing or "").split(";") if p.strip()]
    if value in parts:
        return existing
    parts.append(value)
    return "; ".join(parts)


def detect_animation_path(base: pathlib.Path, explicit: str) -> pathlib.Path | None:
    if explicit:
        p = pathlib.Path(explicit)
        if not p.is_absolute():
            p = base / p
        return p if p.exists() else None

    candidates = [
        base / "flow_animation.mp4",
        base / "animation.mp4",
        base / "results" / "flow_animation.mp4",
        base / "results" / "animation.mp4",
        base / "evidence" / "flow_animation.mp4",
        base / "evidence" / "animation.mp4",
    ]
    for c in candidates:
        if c.exists():
            return c
    return None


def apply_animation_evidence(
    base: pathlib.Path,
    animation_path: pathlib.Path,
    link_all: bool,
) -> Tuple[int, int, str]:
    gate_file = base / "mesh_gate_checklist_template.csv"
    trace_file = base / "traceability_matrix_template.csv"
    rel_path = ""
    if animation_path.exists():
        try:
            rel_path = str(animation_path.resolve().relative_to(base.resolve())).replace("\\", "/")
        except Exception:
            rel_path = str(animation_path.resolve()).replace("\\", "/")

    gate_updates = 0
    trace_updates = 0

    if gate_file.exists():
        gate_rows = read_csv(gate_file)
        out_rows: List[Dict[str, str]] = []
        for r in gate_rows:
            gate_id = (r.get("Gate_ID") or "").strip()
            should_link = bool(gate_id) and (link_all or gate_id in {"G11", "G12"})
            if should_link:
                current = r.get("Evidence_Link", "")
                updated = append_unique_evidence(current, rel_path)
                if updated != current:
                    gate_updates += 1
                r["Evidence_Link"] = updated
            out_rows.append(r)
        write_csv(gate_file, out_rows)

    if trace_file.exists():
        trace_rows = read_csv(trace_file)
        out_rows = []
        for r in trace_rows:
            gate_id = (r.get("Gate_ID") or "").strip()
            what = (r.get("WHAT") or "").strip().lower()
            should_link = bool(gate_id) and (
                link_all
                or gate_id in {"G11", "G12"}
                or "environment" in what
                or "vibration" in what
            )
            if should_link:
                current = r.get("Evidence_Link", "")
                updated = append_unique_evidence(current, rel_path)
                if updated != current:
                    trace_updates += 1
                r["Evidence_Link"] = updated
            out_rows.append(r)
        write_csv(trace_file, out_rows)

    return gate_updates, trace_updates, rel_path


def main() -> None:
    parser = argparse.ArgumentParser(description="Run full QFD pipeline with optional CFD mapping apply.")
    parser.add_argument("--base", default=".", help="QFD folder path")
    parser.add_argument("--apply-cfd", action="store_true", help="Apply CFD mapping updates to gate/MRI files before QFD compute")
    parser.add_argument("--run-solver", default="none", choices=["none", "auto", "openfoam", "su2"], help="Run external CFD solver before connector stage")
    parser.add_argument(
        "--license-policy",
        default=STRICT_COMMERCIAL,
        choices=[STRICT_COMMERCIAL, OSS_RESEARCH],
        help="License policy for external solver execution",
    )
    parser.add_argument("--solver-case-dir", default="", help="Optional CFD solver case directory (default: auto-detect under base)")
    parser.add_argument("--solver-timeout-sec", type=int, default=1800, help="Timeout for solver and postprocess commands")
    parser.add_argument("--postprocess-cmd", default="", help="Optional postprocess command to run in case directory after solver")
    parser.add_argument("--animation-path", default="", help="Optional animation path to link as evidence")
    parser.add_argument("--link-animation-all", action="store_true", help="Link animation evidence to all gate/trace rows, not only environmental rows")
    args = parser.parse_args()

    base = pathlib.Path(args.base).resolve()
    connector = base / "qfd_cfd_connector.py"
    calculator = base / "qfd_calculator.py"
    policy_guard = base / "qfd_policy_guard.py"
    run_dir = create_run_dir(base)
    copy_inputs_to_run_dir(base, run_dir)

    pipeline_rows: List[Dict[str, str]] = []

    policy_ok, policy_msg = validate_solver_policy(args.run_solver, args.license_policy)
    pipeline_rows.append(
        {
            "Step": "License_Policy",
            "ReturnCode": "0" if policy_ok else "1",
            "Stdout": f"policy={args.license_policy}; run_solver={normalize_solver_mode(args.run_solver)}",
            "Stderr": "" if policy_ok else policy_msg,
        }
    )

    guard_return_code = -1
    if policy_guard.exists():
        gp = run_python(policy_guard, ["--base", str(run_dir)])
        guard_return_code = gp.returncode
        pipeline_rows.append(
            {
                "Step": "Policy_Guard",
                "ReturnCode": str(gp.returncode),
                "Stdout": (gp.stdout or "").strip(),
                "Stderr": (gp.stderr or "").strip(),
            }
        )
    else:
        pipeline_rows.append(
            {
                "Step": "Policy_Guard",
                "ReturnCode": "-1",
                "Stdout": "",
                "Stderr": "qfd_policy_guard.py not found",
            }
        )

    solver_row = run_solver_stage(base, args.run_solver, args.solver_case_dir, args.solver_timeout_sec, args.license_policy)
    pipeline_rows.append(solver_row)

    post_row = run_postprocess_stage(base, args.solver_case_dir, args.postprocess_cmd, args.solver_timeout_sec)
    pipeline_rows.append(post_row)

    connector_return_code = -1
    if connector.exists():
        connector_args = ["--base", str(run_dir)]
        if args.apply_cfd:
            connector_args.append("--apply")
        cp = run_python(connector, connector_args)
        connector_return_code = cp.returncode
        pipeline_rows.append(
            {
                "Step": "CFD_Connector",
                "ReturnCode": str(cp.returncode),
                "Stdout": (cp.stdout or "").strip(),
                "Stderr": (cp.stderr or "").strip(),
            }
        )
    else:
        pipeline_rows.append(
            {
                "Step": "CFD_Connector",
                "ReturnCode": "-1",
                "Stdout": "",
                "Stderr": "qfd_cfd_connector.py not found",
            }
        )

    cp2 = run_python(calculator, ["--base", str(run_dir)])
    pipeline_rows.append(
        {
            "Step": "QFD_Calculator",
            "ReturnCode": str(cp2.returncode),
            "Stdout": (cp2.stdout or "").strip(),
            "Stderr": (cp2.stderr or "").strip(),
        }
    )

    decision = "UNKNOWN"
    mri_file = run_dir / "mri_decision_output.csv"
    if mri_file.exists():
        rows = read_csv(mri_file)
        if rows:
            decision = rows[0].get("Decision", "UNKNOWN") or "UNKNOWN"

    solver_rc = int(solver_row.get("ReturnCode", "0") or "0")
    post_rc = int(post_row.get("ReturnCode", "0") or "0")
    if guard_return_code > 0 or connector_return_code > 0 or cp2.returncode != 0 or solver_rc > 0 or post_rc > 0:
        decision = "HOLD"

    pipeline_rows.append(
        {
            "Step": "Final_Decision",
            "ReturnCode": "0",
            "Stdout": decision,
            "Stderr": "",
        }
    )

    animation = detect_animation_path(base, args.animation_path)
    if animation is None:
        animation = detect_animation_path(run_dir, "")
    if animation is not None:
        gate_updates, trace_updates, rel = apply_animation_evidence(run_dir, animation, args.link_animation_all)
        pipeline_rows.append(
            {
                "Step": "Animation_Evidence_Link",
                "ReturnCode": "0",
                "Stdout": f"animation={rel}; gate_updates={gate_updates}; trace_updates={trace_updates}",
                "Stderr": "",
            }
        )
    else:
        pipeline_rows.append(
            {
                "Step": "Animation_Evidence_Link",
                "ReturnCode": "0",
                "Stdout": "No animation file found; evidence link step skipped",
                "Stderr": "",
            }
        )

    write_cfd_flow_report(run_dir, animation)

    pipeline_rows.append(
        {
            "Step": "Run_Directory",
            "ReturnCode": "0",
            "Stdout": str(run_dir),
            "Stderr": "",
        }
    )

    write_csv(run_dir / "full_qfd_pipeline_summary.csv", pipeline_rows)
    write_release_dashboard(run_dir, pipeline_rows)
    manifest = build_run_manifest(run_dir, base, connector, calculator, pipeline_rows, decision)
    write_manifest_files(run_dir, manifest)
    signature_mode = sign_manifest(base, run_dir)
    pipeline_rows.append(
        {
            "Step": "Manifest_Signature",
            "ReturnCode": "0",
            "Stdout": signature_mode,
            "Stderr": "Set QFD_SIGNING_KEY or qfd_signing_key.txt to enable signing" if signature_mode == "UNSIGNED" else "",
        }
    )

    # Rebuild manifest after adding signature step so pipeline_steps and file hashes are complete.
    manifest = build_run_manifest(run_dir, base, connector, calculator, pipeline_rows, decision)
    write_manifest_files(run_dir, manifest)
    if signature_mode != "UNSIGNED":
        sign_manifest(base, run_dir)

    write_csv(run_dir / "full_qfd_pipeline_summary.csv", pipeline_rows)
    update_runs_history(base)
    mirror_latest_outputs(run_dir, base)

    print("Full QFD pipeline completed.")
    print(f"Decision: {decision}")
    print(f"Run directory: {run_dir}")


if __name__ == "__main__":
    main()
