#!/usr/bin/env python3
"""Policy and schema guard for QFD pipeline.

Checks:
- Required files exist
- Required CSV columns exist
- Core templates contain at least one data row

Outputs:
- qfd_policy_guard_report.csv
Returns non-zero on failure.
"""

from __future__ import annotations

import argparse
import csv
import pathlib
import sys
from typing import Dict, List, Tuple


REQUIRED_FILES = {
    "qfd_house_of_quality_template.csv": ["WHAT_ID", "HOW_ID", "Importance_1to5"],
    "mesh_gate_checklist_template.csv": ["Gate_ID", "Pass_Fail", "Evidence_Link"],
    "mesh_readiness_index_template.csv": ["Category_ID", "Weight_Percent", "Category_Score_0to100"],
    "risk_fmea_template.csv": ["FMEA_ID", "Severity_1to10", "Status"],
    "verification_plan_dvpr_template.csv": ["Test_ID", "Result(P/F)", "Evidence_Link"],
    "traceability_matrix_template.csv": ["Trace_ID", "Gate_ID", "Evidence_Link"],
}


def read_header_and_rows(path: pathlib.Path) -> Tuple[List[str], List[Dict[str, str]]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        rows = list(reader)
        return list(reader.fieldnames or []), rows


def check_file(base: pathlib.Path, name: str, required_cols: List[str]) -> List[Dict[str, str]]:
    out: List[Dict[str, str]] = []
    path = base / name
    if not path.exists():
        out.append({"Check": "FileExists", "File": name, "Status": "FAIL", "Detail": "Missing required file"})
        return out

    headers, rows = read_header_and_rows(path)
    out.append({"Check": "FileExists", "File": name, "Status": "PASS", "Detail": "Found"})

    missing = [c for c in required_cols if c not in headers]
    if missing:
        out.append({"Check": "Columns", "File": name, "Status": "FAIL", "Detail": f"Missing columns: {', '.join(missing)}"})
    else:
        out.append({"Check": "Columns", "File": name, "Status": "PASS", "Detail": "All required columns present"})

    has_data = any(any((v or "").strip() for v in r.values()) for r in rows)
    out.append({"Check": "DataRows", "File": name, "Status": "PASS" if has_data else "FAIL", "Detail": "Has non-empty data rows" if has_data else "No non-empty data rows"})

    return out


def main() -> None:
    parser = argparse.ArgumentParser(description="Validate QFD policy and schema prerequisites.")
    parser.add_argument("--base", default=".", help="QFD folder path")
    args = parser.parse_args()

    base = pathlib.Path(args.base).resolve()
    report: List[Dict[str, str]] = []

    for name, cols in REQUIRED_FILES.items():
        report.extend(check_file(base, name, cols))

    report_path = base / "qfd_policy_guard_report.csv"
    with report_path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=["Check", "File", "Status", "Detail"])
        writer.writeheader()
        writer.writerows(report)

    failures = [r for r in report if r["Status"] == "FAIL"]
    print(f"Policy guard report: {report_path}")
    print(f"Failures: {len(failures)}")
    if failures:
        for fail in failures[:10]:
            print(f"FAIL {fail['File']}::{fail['Check']} - {fail['Detail']}")
        sys.exit(2)


if __name__ == "__main__":
    main()
