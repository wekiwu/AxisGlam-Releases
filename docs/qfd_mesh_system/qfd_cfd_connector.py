#!/usr/bin/env python3
"""Map CFD metrics into QFD gates and MRI categories.

Inputs (default files in this folder):
- cfd_metrics_input_template.csv
- cfd_qfd_mapping_template.csv
- mesh_gate_checklist_template.csv
- mesh_readiness_index_template.csv

Outputs:
- cfd_gate_updates_output.csv
- cfd_category_updates_output.csv
- cfd_connector_summary.csv

Optional apply mode updates gate/MRI template files in place.
"""

from __future__ import annotations

import argparse
import csv
import pathlib
from typing import Dict, List, Tuple


PASS_VALUES = {"pass", "p", "yes", "y", "true", "1"}


def _sanitize_row(row: Dict[str, str]) -> Dict[str, str]:
    out: Dict[str, str] = {}
    for k, v in row.items():
        if k is None:
            continue
        out[str(k)] = "" if v is None else str(v)
    return out


def read_csv(path: pathlib.Path) -> List[Dict[str, str]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        return [_sanitize_row(r) for r in csv.DictReader(f)]


def write_csv(path: pathlib.Path, rows: List[Dict[str, str]]) -> None:
    if not rows:
        return
    clean_rows = [_sanitize_row(r) for r in rows]
    fieldnames = [k for k in clean_rows[0].keys() if k is not None]
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, extrasaction="ignore")
        w.writeheader()
        w.writerows(clean_rows)


def _read_all_rows(path: pathlib.Path) -> List[List[str]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        return [["" if c is None else str(c) for c in row] for row in csv.reader(f)]


def _read_section_rows(path: pathlib.Path, required_headers: List[str]) -> List[Dict[str, str]]:
    all_rows = _read_all_rows(path)
    req = {h.strip() for h in required_headers}
    for i, row in enumerate(all_rows):
        header = [c.strip() for c in row]
        if not req.issubset(set(header)):
            continue
        out: List[Dict[str, str]] = []
        for j in range(i + 1, len(all_rows)):
            r = all_rows[j]
            if not any(c.strip() for c in r):
                break
            if req.issubset({c.strip() for c in r}):
                continue
            padded = list(r) + [""] * max(0, len(header) - len(r))
            row_map = {header[k]: padded[k].strip() for k in range(len(header)) if header[k]}
            if any(v for v in row_map.values()):
                out.append(row_map)
        return out
    return []


def _apply_updates_to_section_file(
    path: pathlib.Path,
    required_headers: List[str],
    key_column: str,
    updates: Dict[str, Dict[str, str]],
    updater,
) -> None:
    all_rows = _read_all_rows(path)
    req = {h.strip() for h in required_headers}
    for i, row in enumerate(all_rows):
        header = [c.strip() for c in row]
        if not req.issubset(set(header)):
            continue
        index = {name: idx for idx, name in enumerate(header)}
        if key_column not in index:
            return
        for j in range(i + 1, len(all_rows)):
            r = all_rows[j]
            if not any(c.strip() for c in r):
                break
            if req.issubset({c.strip() for c in r}):
                continue
            padded = list(r) + [""] * max(0, len(header) - len(r))
            row_map = {header[k]: padded[k].strip() for k in range(len(header)) if header[k]}
            key = row_map.get(key_column, "").strip()
            if key and key in updates:
                updater(row_map, updates[key])
                all_rows[j] = [row_map.get(col, "") for col in header]
        with path.open("w", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            writer.writerows(all_rows)
        return


def to_float(v: str, default: float = 0.0) -> float:
    try:
        return float((v or "").strip())
    except Exception:
        return default


def is_truthy(v: str, default: bool = True) -> bool:
    raw = (v or "").strip().lower()
    if not raw:
        return default
    return raw in PASS_VALUES


def compare(value: float, op: str, mn: float | None, mx: float | None) -> bool:
    op = (op or "").strip().lower()
    if op == ">=":
        return mn is not None and value >= mn
    if op == "<=":
        return mx is not None and value <= mx
    if op == "range":
        return mn is not None and mx is not None and mn <= value <= mx
    if op == "=":
        return mn is not None and abs(value - mn) <= 1e-9
    return False


def load_metrics(metrics_rows: List[Dict[str, str]]) -> Dict[str, Dict[str, str]]:
    by_name: Dict[str, Dict[str, str]] = {}
    for r in metrics_rows:
        name = (r.get("Metric_Name") or "").strip()
        if not name:
            continue
        by_name[name] = r
    return by_name


def compute_updates(metrics: Dict[str, Dict[str, str]], mapping_rows: List[Dict[str, str]]) -> Tuple[List[Dict[str, str]], List[Dict[str, str]]]:
    gate_updates: List[Dict[str, str]] = []
    category_accum: Dict[str, List[Tuple[float, float]]] = {}

    for m in mapping_rows:
        metric_name = (m.get("Metric_Name") or "").strip()
        target_type = (m.get("Target_Type") or "").strip()
        target_id = (m.get("Target_ID") or "").strip()
        if not metric_name or not target_type or not target_id:
            continue

        metric = metrics.get(metric_name)
        if not metric:
            continue

        val = to_float(metric.get("Value", "0"))
        comp = (m.get("Comparison") or "").strip()
        mn_raw = (m.get("Threshold_Min") or "").strip()
        mx_raw = (m.get("Threshold_Max") or "").strip()
        mn = to_float(mn_raw) if mn_raw else None
        mx = to_float(mx_raw) if mx_raw else None

        passed = compare(val, comp, mn, mx)
        pass_score = to_float(m.get("Pass_Score", "100"), 100.0)
        fail_score = to_float(m.get("Fail_Score", "0"), 0.0)
        weight = to_float(m.get("Weight", "1"), 1.0)
        score = pass_score if passed else fail_score

        if target_type.lower() == "gate":
            gate_updates.append(
                {
                    "Gate_ID": target_id,
                    "Metric_Name": metric_name,
                    "Measured_Result": metric.get("Value", ""),
                    "Unit": metric.get("Unit", ""),
                    "Pass_Fail": "Pass" if passed else "Fail",
                    "Comparison": comp,
                    "Threshold_Min": mn_raw,
                    "Threshold_Max": mx_raw,
                    "Source_File": metric.get("Source_File", ""),
                    "Write_Measured_Result": "Y" if is_truthy(m.get("Write_Measured_Result", "Y"), True) else "N",
                }
            )
        elif target_type.lower() == "category":
            category_accum.setdefault(target_id, []).append((score, weight))

    category_updates: List[Dict[str, str]] = []
    for category_id, vals in category_accum.items():
        denom = sum(w for _, w in vals)
        result = 0.0 if denom <= 0 else sum(s * w for s, w in vals) / denom
        category_updates.append(
            {
                "Category_ID": category_id,
                "Category_Score_0to100": f"{result:.4f}",
                "Contributing_Mappings": str(len(vals)),
            }
        )

    return gate_updates, category_updates


def apply_gate_updates(gate_rows: List[Dict[str, str]], updates: List[Dict[str, str]]) -> List[Dict[str, str]]:
    by_gate = {u["Gate_ID"]: u for u in updates}
    out: List[Dict[str, str]] = []
    for r in gate_rows:
        gate_id = (r.get("Gate_ID") or "").strip()
        if gate_id and gate_id in by_gate:
            u = by_gate[gate_id]
            if is_truthy(u.get("Write_Measured_Result", "Y"), True):
                r["Measured_Result"] = u.get("Measured_Result", r.get("Measured_Result", ""))
            r["Pass_Fail"] = u.get("Pass_Fail", r.get("Pass_Fail", ""))
            evidence = r.get("Evidence_Link", "")
            source = u.get("Source_File", "")
            if source and source not in evidence:
                r["Evidence_Link"] = source if not evidence else f"{evidence}; {source}"
        out.append(r)
    return out


def apply_category_updates(mri_rows: List[Dict[str, str]], updates: List[Dict[str, str]]) -> List[Dict[str, str]]:
    by_cat = {u["Category_ID"]: u for u in updates}
    out: List[Dict[str, str]] = []
    for r in mri_rows:
        cat_id = (r.get("Category_ID") or "").strip()
        if cat_id and cat_id in by_cat:
            r["Category_Score_0to100"] = by_cat[cat_id]["Category_Score_0to100"]
        out.append(r)
    return out


def gate_pass_ratio(gate_rows: List[Dict[str, str]]) -> Tuple[int, int]:
    total = 0
    passed = 0
    for r in gate_rows:
        gate_id = (r.get("Gate_ID") or "").strip()
        if not gate_id:
            continue
        total += 1
        if (r.get("Pass_Fail") or "").strip().lower() in PASS_VALUES:
            passed += 1
    return passed, total


def main() -> None:
    parser = argparse.ArgumentParser(description="Map CFD metrics into QFD gate/category updates.")
    parser.add_argument("--base", default=".", help="Folder containing QFD CSV files")
    parser.add_argument("--apply", action="store_true", help="Apply updates in place to gate and MRI CSV files")
    args = parser.parse_args()

    base = pathlib.Path(args.base).resolve()

    metrics_file = base / "cfd_metrics_input_template.csv"
    mapping_file = base / "cfd_qfd_mapping_template.csv"
    gate_file = base / "mesh_gate_checklist_template.csv"
    mri_file = base / "mesh_readiness_index_template.csv"

    metrics = load_metrics(read_csv(metrics_file))
    mapping_rows = read_csv(mapping_file)
    gate_rows = _read_section_rows(gate_file, ["Gate_ID", "Pass_Fail", "Evidence_Link"])
    mri_rows = _read_section_rows(mri_file, ["Category_ID", "Category_Score_0to100"])

    gate_updates, category_updates = compute_updates(metrics, mapping_rows)

    write_csv(base / "cfd_gate_updates_output.csv", gate_updates if gate_updates else [{"Gate_ID": "", "Metric_Name": "", "Measured_Result": "", "Unit": "", "Pass_Fail": "", "Comparison": "", "Threshold_Min": "", "Threshold_Max": "", "Source_File": ""}])
    write_csv(base / "cfd_category_updates_output.csv", category_updates if category_updates else [{"Category_ID": "", "Category_Score_0to100": "", "Contributing_Mappings": ""}])

    if args.apply:
        gate_rows = apply_gate_updates(gate_rows, gate_updates)
        mri_rows = apply_category_updates(mri_rows, category_updates)
        gate_updates_by_id = {u["Gate_ID"]: u for u in gate_updates if (u.get("Gate_ID") or "").strip()}
        cat_updates_by_id = {u["Category_ID"]: u for u in category_updates if (u.get("Category_ID") or "").strip()}

        def _gate_updater(row_map: Dict[str, str], upd: Dict[str, str]) -> None:
            if is_truthy(upd.get("Write_Measured_Result", "Y"), True):
                row_map["Measured_Result"] = upd.get("Measured_Result", row_map.get("Measured_Result", ""))
            row_map["Pass_Fail"] = upd.get("Pass_Fail", row_map.get("Pass_Fail", ""))
            evidence = row_map.get("Evidence_Link", "")
            source = upd.get("Source_File", "")
            if source and source not in evidence:
                row_map["Evidence_Link"] = source if not evidence else f"{evidence}; {source}"

        def _category_updater(row_map: Dict[str, str], upd: Dict[str, str]) -> None:
            row_map["Category_Score_0to100"] = upd.get("Category_Score_0to100", row_map.get("Category_Score_0to100", ""))

        _apply_updates_to_section_file(
            gate_file,
            ["Gate_ID", "Pass_Fail", "Evidence_Link"],
            "Gate_ID",
            gate_updates_by_id,
            _gate_updater,
        )
        _apply_updates_to_section_file(
            mri_file,
            ["Category_ID", "Category_Score_0to100"],
            "Category_ID",
            cat_updates_by_id,
            _category_updater,
        )

    passed, total = gate_pass_ratio(gate_rows if args.apply else apply_gate_updates(gate_rows, gate_updates))
    summary = [
        {
            "Metric": "Gate_Updates",
            "Value": str(len(gate_updates)),
            "Notes": "Mapped gate updates from CFD metrics",
        },
        {
            "Metric": "Category_Updates",
            "Value": str(len(category_updates)),
            "Notes": "Mapped MRI category updates from CFD metrics",
        },
        {
            "Metric": "Gate_Pass_Ratio",
            "Value": f"{passed}/{total}",
            "Notes": "Based on gate rows after applying mapped values",
        },
        {
            "Metric": "Apply_Mode",
            "Value": "Y" if args.apply else "N",
            "Notes": "If Y, template files were updated in place",
        },
    ]
    write_csv(base / "cfd_connector_summary.csv", summary)

    print("CFD connector complete.")
    print(f"Gate updates: {len(gate_updates)}")
    print(f"Category updates: {len(category_updates)}")
    print(f"Gate pass ratio: {passed}/{total}")


if __name__ == "__main__":
    main()
