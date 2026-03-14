# Safety QFD + Verification Matrix

## Scope

This matrix is for high-consequence workflows where design and machine outputs may be used in pressure-vessel, aircraft/rotorcraft, and drone/UAS contexts.

## CTQ Matrix (Compact)

| Voice Of Customer / Regulator | CTQ (Critical To Quality) | Measurable Target | Verification Gate |
| --- | --- | --- | --- |
| Geometry must be dimensionally correct | Import + transform fidelity | Scale error <= 0.2%, no off-canvas loss | G1: Geometry Integrity |
| No hidden process-mode changes | Layer operation determinism | Type/mode round-trip 100% lossless | G2: Process Integrity |
| Process repeatability across environments | Stable output under stress | Parameter drift <= 1% across matrix | G3: Environmental Robustness |
| Safe operation during comms faults | Controlled fail-safe behavior | Deterministic pause/stop <= 250 ms | G4: Fault Containment |
| Traceability for audit and incidents | Reproducible run record | Complete job + settings manifest | G5: Release Readiness |

## Failure-Mode Matrix (Pressure Vessel / Aircraft / Drone)

| Domain | Failure Mode | Effect | Severity (1-10) | Detection | Mitigation | Gate |
| --- | --- | --- | --- | --- | --- | --- |
| Pressure vessel parts | Wrong scale import | Wall thickness out of spec | 10 | Import diff + dimensional check | Block run on tolerance breach | G1 |
| Pressure vessel parts | Layer type remap (e.g. Tool->Cut) | Unexpected kerf/depth | 9 | Layer round-trip tests | Unified index mapping + UI parity | G2 |
| Aircraft non-structural jigs | Fill/line mode mismatch | Wrong path density/heat | 8 | Golden gcode snapshot compare | Explicit mode lock for score layers | G2 |
| Aircraft process fixtures | Thermal drift in long jobs | Tolerance drift | 8 | Thermal soak + periodic gauge check | Adaptive cooldown policy + alerts | G3 |
| Drone frame templates | Vibration induced step error | Path offset, poor fit | 7 | Vibration profile A/B run | Speed derate profile + retry gate | G3 |
| Drone/UAS production | Power brownout during job | Incomplete/unsafe output | 9 | Fault-injection PSU tests | Safe pause/resume + checksum verify | G4 |
| All domains | WiFi/USB comms loss | Undefined machine state | 9 | Link-loss fault injection | Deterministic stop policy + timeout | G4 |
| All domains | Sensor spoof/failure | Unsafe continuation | 10 | Sensor fault simulation | Interlock hard-stop + operator ack | G4 |
| All domains | Missing provenance/logging | Cannot certify output | 8 | Manifest completeness audit | Signed manifest + immutable run id | G5 |

## Environment Stress Checklist (Mapped To Gates)

| Stress Axis | Test Condition | Pass Criteria | Gate |
| --- | --- | --- | --- |
| Temperature | Min, nominal, max ambient profile | Geometry/process within CTQ tolerance | G3 |
| Vibration | Table profile at expected shop frequencies | No path divergence beyond threshold | G3 |
| Supply stability | Brownout, transient dip, surge recover | Safe state transition, no silent continue | G4 |
| Comms loss | USB unplug, WiFi drop, packet delay/jitter | Deterministic pause/stop and recover flow | G4 |
| Sensor fault injection | Stuck-at, dropout, noisy sensor values | Interlock triggers and prevents unsafe run | G4 |
| Long-duration soak | Multi-hour repeated execution | No cumulative drift beyond CTQ limits | G3 |
| Data integrity | Import/export/job manifest round-trip | Zero loss of operation semantics | G1/G2/G5 |

## Verification Gates

- G1 Geometry Integrity: Import/export transforms preserve absolute geometry and bounds.
- G2 Process Integrity: Layer operation and mode semantics are stable across all UI paths and persistence.
- G3 Environmental Robustness: Output quality remains in tolerance across thermal, vibration, and soak tests.
- G4 Fault Containment: Any comms/power/sensor fault enters a deterministic safe state.
- G5 Release Readiness: All evidence archived with reproducible manifest and test report.

## Minimum Release Evidence

- Geometry diff report (golden files, tolerance summary).
- Layer semantic round-trip report (type/mode mapping proof).
- Stress matrix test report with pass/fail per axis.
- Fault-injection log proving safe transitions.
- Signed run manifest bundle (settings, hashes, timestamps, operator).
