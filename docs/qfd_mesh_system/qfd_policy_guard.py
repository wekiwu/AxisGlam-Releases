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
    "qfd_house_of_quality_template.csv": [
        ["WHAT_ID", "Importance_1to5"],
        ["HOW_ID", "Engineering Characteristic (HOW)"],
    ],
    "mesh_gate_checklist_template.csv": [["Gate_ID", "Pass_Fail", "Evidence_Link"]],
    "mesh_readiness_index_template.csv": [["Category_ID", "Weight_Percent", "Category_Score_0to100"]],
    "risk_fmea_template.csv": [["FMEA_ID", "Severity_1to10", "Status"]],
    "verification_plan_dvpr_template.csv": [["Test_ID", "Result(P/F)", "Evidence_Link"]],
    "traceability_matrix_template.csv": [["Trace_ID", "Gate_ID", "Evidence_Link"]],
}


def _read_all_rows(path: pathlib.Path) -> List[List[str]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        return [[(c or "").strip() for c in row] for row in csv.reader(f)]


def _find_section_header_and_data(rows: List[List[str]], required_cols: List[str]) -> Tuple[List[str], bool]:
    required = {c.strip() for c in required_cols if c.strip()}
    for i, row in enumerate(rows):
        header = [c.strip() for c in row]
        if not required.issubset(set(header)):
            continue
        index_map = {name: idx for idx, name in enumerate(header)}
        has_data = False
        for j in range(i + 1, len(rows)):
            r = rows[j]
            if not any(cell.strip() for cell in r):
                break
            # Skip repeated header rows in malformed/duplicated blocks.
            if required.issubset(set(r)):
                continue
            for col in required_cols:
                idx = index_map.get(col)
                if idx is not None and idx < len(r) and r[idx].strip():
                    has_data = True
                    break
            if has_data:
                break
        return header, has_data
    return [], False


def check_file(base: pathlib.Path, name: str, required_groups: List[List[str]]) -> List[Dict[str, str]]:
    out: List[Dict[str, str]] = []
    path = base / name
    if not path.exists():
        out.append({"Check": "FileExists", "File": name, "Status": "FAIL", "Detail": "Missing required file"})
        return out

    rows = _read_all_rows(path)
    out.append({"Check": "FileExists", "File": name, "Status": "PASS", "Detail": "Found"})

    missing_groups: List[str] = []
    empty_groups: List[str] = []
    for group in required_groups:
        headers, has_data = _find_section_header_and_data(rows, group)
        label = " + ".join(group)
        if not headers:
            missing_groups.append(label)
        elif not has_data:
            empty_groups.append(label)

    if missing_groups:
        out.append({"Check": "Columns", "File": name, "Status": "FAIL", "Detail": f"Missing section headers for: {'; '.join(missing_groups)}"})
    else:
        out.append({"Check": "Columns", "File": name, "Status": "PASS", "Detail": "All required columns present"})

    if missing_groups or empty_groups:
        detail = "No non-empty data rows"
        if empty_groups:
            detail = f"No non-empty data rows for: {'; '.join(empty_groups)}"
        out.append({"Check": "DataRows", "File": name, "Status": "FAIL", "Detail": detail})
    else:
        out.append({"Check": "DataRows", "File": name, "Status": "PASS", "Detail": "Has non-empty data rows"})

    return out


def main() -> None:
    parser = argparse.ArgumentParser(description="Validate QFD policy and schema prerequisites.")
    parser.add_argument("--base", default=".", help="QFD folder path")
    args = parser.parse_args()

    base = pathlib.Path(args.base).resolve()
    report: List[Dict[str, str]] = []

    for name, groups in REQUIRED_FILES.items():
        report.extend(check_file(base, name, groups))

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
