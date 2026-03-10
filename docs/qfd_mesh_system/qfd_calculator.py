#!/usr/bin/env python3
"""QFD calculator for mesh readiness.

Inputs:
- qfd_house_of_quality_template.csv (filled)
- mesh_readiness_index_template.csv (filled category scores)
- mesh_gate_checklist_template.csv (filled pass/fail)

Outputs:
- qfd_priority_output.csv
- mri_decision_output.csv
- release_decision_output.csv
"""

from __future__ import annotations

import argparse
import csv
import pathlib
from dataclasses import dataclass
from typing import Dict, List, Tuple


@dataclass
class HowRow:
    how_id: str
    name: str
    severity: float
    occurrence: float
    detectability: float
    env_mult: float


PASS_VALUES = {"pass", "p", "yes", "y", "true", "1"}
CLOSED_VALUES = {"closed", "done", "resolved", "complete", "completed", "waived"}


@dataclass
class MriModel:
    threshold: float
    safety_class: str
    categories: List[Tuple[str, float, float]]
    category_scores: Dict[str, float]
    penalty_per_nonconformance: float
    structural_floor: float
    environmental_floor: float


def _read_csv(path: pathlib.Path) -> List[Dict[str, str]]:
    with path.open("r", newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def _to_float(value: str, default: float = 0.0) -> float:
    try:
        return float(value.strip())
    except Exception:
        return default


def parse_qfd(path: pathlib.Path) -> Tuple[Dict[str, float], List[HowRow], Dict[Tuple[str, str], float]]:
    rows = _read_csv(path)

    what_importance: Dict[str, float] = {}
    how_rows: List[HowRow] = []
    relationships: Dict[Tuple[str, str], float] = {}

    for r in rows:
        what_id = (r.get("WHAT_ID") or "").strip()
        how_id = (r.get("HOW_ID") or "").strip()

        if what_id:
            imp = _to_float(r.get("Importance_1to5", "0"))
            what_importance[what_id] = imp
            for idx in range(1, 11):
                key = f"HOW_{idx}"
                relationships[(what_id, f"H{idx}")] = _to_float(r.get(key, "0"))

        if how_id:
            how_rows.append(
                HowRow(
                    how_id=how_id,
                    name=(r.get("Engineering Characteristic (HOW)") or "").strip(),
                    severity=_to_float(r.get("S_1to5", "0")),
                    occurrence=_to_float(r.get("O_1to5", "0")),
                    detectability=_to_float(r.get("D_1to5", "0")),
                    env_mult=_to_float(r.get("Environment_Multiplier", "1"), 1.0),
                )
            )

    return what_importance, how_rows, relationships


def compute_qfd(what_importance: Dict[str, float], how_rows: List[HowRow], relationships: Dict[Tuple[str, str], float]) -> List[Dict[str, str]]:
    out: List[Dict[str, str]] = []

    for how in how_rows:
        base = 0.0
        for what_id, importance in what_importance.items():
            base += importance * relationships.get((what_id, how.how_id), 0.0)

        rpn = how.severity * how.occurrence * how.detectability
        normalized_risk = rpn / 125.0
        priority = base * (1.0 + normalized_risk) * how.env_mult

        out.append(
            {
                "HOW_ID": how.how_id,
                "HOW_Name": how.name,
                "QFD_Base_Score": f"{base:.4f}",
                "RPN": f"{rpn:.4f}",
                "Normalized_Risk": f"{normalized_risk:.4f}",
                "Environment_Multiplier": f"{how.env_mult:.4f}",
                "Priority_Score": f"{priority:.4f}",
            }
        )

    out.sort(key=lambda x: float(x["Priority_Score"]), reverse=True)
    return out


def parse_mri(path: pathlib.Path) -> MriModel:
    rows = _read_csv(path)
    threshold = 85.0
    safety_class = "high"
    categories: List[Tuple[str, float, float]] = []
    category_scores: Dict[str, float] = {}
    penalty_per_nonconformance = 0.0
    structural_floor = 80.0
    environmental_floor = 75.0

    for r in rows:
        section = (r.get("Section") or "").strip().lower()
        cat_id = (r.get("Category_ID") or "").strip()
        if cat_id:
            w = _to_float(r.get("Weight_Percent", "0")) / 100.0
            score = _to_float(r.get("Category_Score_0to100", "0"))
            categories.append((cat_id, w, score))
            category_scores[cat_id] = score

        if (r.get("Field") or "").strip() == "Release MRI Threshold":
            threshold = _to_float(r.get("Value", "85"), 85.0)

        if (r.get("Field") or "").strip() == "Safety Class":
            safety_class = (r.get("Value") or "high").strip().lower()

        if section == "scoring_guide":
            rule = (r.get("Rule") or "").strip().lower()
            value = _to_float(r.get("Value", "0"), 0.0)
            if "penalty rule" in rule:
                penalty_per_nonconformance = abs(value)
            elif "structural category minimum" in rule:
                structural_floor = value
            elif "environmental category minimum" in rule:
                environmental_floor = value

    return MriModel(
        threshold=threshold,
        safety_class=safety_class,
        categories=categories,
        category_scores=category_scores,
        penalty_per_nonconformance=penalty_per_nonconformance,
        structural_floor=structural_floor,
        environmental_floor=environmental_floor,
    )


def parse_gates(path: pathlib.Path) -> Tuple[bool, int, int]:
    rows = _read_csv(path)
    total = 0
    failed = 0
    for r in rows:
        gate_id = (r.get("Gate_ID") or "").strip()
        if gate_id:
            total += 1
            result = (r.get("Pass_Fail") or "").strip().lower()
            if result not in PASS_VALUES:
                failed += 1
    return failed == 0, failed, total


def parse_risk_fmea(path: pathlib.Path) -> int:
    if not path.exists():
        return 0
    rows = _read_csv(path)
    open_high = 0
    for r in rows:
        fmea_id = (r.get("FMEA_ID") or "").strip()
        if not fmea_id:
            continue
        status = (r.get("Status") or "").strip().lower()
        if status in CLOSED_VALUES:
            continue
        sev = _to_float(r.get("Residual_Severity", "0"), 0.0)
        if sev <= 0:
            sev = _to_float(r.get("Severity_1to10", "0"), 0.0)
        if sev >= 8.0:
            open_high += 1
    return open_high


def parse_dvpr_completion(path: pathlib.Path) -> float:
    if not path.exists():
        return 0.0
    rows = _read_csv(path)
    total = 0
    completed = 0
    for r in rows:
        test_id = (r.get("Test_ID") or "").strip()
        if not test_id:
            continue
        total += 1
        result = (r.get("Result(P/F)") or "").strip().lower()
        if result in {"pass", "fail", "p", "f", "yes", "no"}:
            completed += 1
    if total == 0:
        return 0.0
    return (completed * 100.0) / total


def compute_mri(
    model: MriModel,
    all_gates_passed: bool,
    failed_gate_count: int,
    open_high_risks: int,
    dvpr_completion_percent: float,
) -> Dict[str, str]:
    raw_mri = sum(weight * score for _, weight, score in model.categories)
    penalty = model.penalty_per_nonconformance * float(failed_gate_count)
    adjusted_mri = max(0.0, raw_mri - penalty)

    reasons: List[str] = []
    if not all_gates_passed:
        reasons.append("Hard gate failure")
    if adjusted_mri < model.threshold:
        reasons.append("MRI below threshold")
    if open_high_risks > 0:
        reasons.append("Open high/critical FMEA risks")
    if dvpr_completion_percent < 100.0:
        reasons.append("DVPR incomplete")

    if model.safety_class == "critical":
        c3 = model.category_scores.get("C3", 0.0)
        c4 = model.category_scores.get("C4", 0.0)
        if c3 < model.structural_floor:
            reasons.append("C3 below critical structural floor")
        if c4 < model.environmental_floor:
            reasons.append("C4 below critical environmental floor")

    decision = "APPROVE" if not reasons else "REJECT"

    return {
        "Raw_MRI": f"{raw_mri:.4f}",
        "MRI": f"{adjusted_mri:.4f}",
        "Penalty_Applied": f"{penalty:.4f}",
        "Threshold": f"{model.threshold:.4f}",
        "All_Hard_Gates_Passed": "Y" if all_gates_passed else "N",
        "Failed_Gate_Count": str(failed_gate_count),
        "Open_High_Risk_Count": str(open_high_risks),
        "DVPR_Completion_Percent": f"{dvpr_completion_percent:.2f}",
        "Safety_Class": model.safety_class,
        "Decision": decision,
        "Decision_Reasons": "; ".join(reasons) if reasons else "All release criteria satisfied",
    }


def write_csv(path: pathlib.Path, rows: List[Dict[str, str]]) -> None:
    if not rows:
        return
    fieldnames = list(rows[0].keys())
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)


def main() -> None:
    parser = argparse.ArgumentParser(description="Compute QFD priority and release decision.")
    parser.add_argument("--base", default=".", help="Folder containing QFD CSV files")
    args = parser.parse_args()

    base = pathlib.Path(args.base).resolve()

    qfd_file = base / "qfd_house_of_quality_template.csv"
    mri_file = base / "mesh_readiness_index_template.csv"
    gate_file = base / "mesh_gate_checklist_template.csv"
    risk_file = base / "risk_fmea_template.csv"
    dvpr_file = base / "verification_plan_dvpr_template.csv"

    what_importance, how_rows, relationships = parse_qfd(qfd_file)
    qfd_output = compute_qfd(what_importance, how_rows, relationships)
    write_csv(base / "qfd_priority_output.csv", qfd_output)

    mri_model = parse_mri(mri_file)
    all_gates_passed, failed_gate_count, _ = parse_gates(gate_file)
    open_high_risk_count = parse_risk_fmea(risk_file)
    dvpr_completion_percent = parse_dvpr_completion(dvpr_file)
    mri_output = compute_mri(
        mri_model,
        all_gates_passed,
        failed_gate_count,
        open_high_risk_count,
        dvpr_completion_percent,
    )
    write_csv(base / "mri_decision_output.csv", [mri_output])
    write_csv(base / "release_decision_output.csv", [mri_output])

    print("QFD calculation complete.")
    print(f"Top HOW: {qfd_output[0]['HOW_ID']} score={qfd_output[0]['Priority_Score']}" if qfd_output else "No HOW rows parsed.")
    print(
        f"MRI={mri_output['MRI']} threshold={mri_output['Threshold']} "
        f"gates={mri_output['All_Hard_Gates_Passed']} risks={mri_output['Open_High_Risk_Count']} "
        f"dvpr={mri_output['DVPR_Completion_Percent']} decision={mri_output['Decision']}"
    )


if __name__ == "__main__":
    main()
