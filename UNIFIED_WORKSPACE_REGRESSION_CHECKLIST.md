# Unified Workspace Regression Checklist

Estimated time: 2-5 minutes

## Test Matrix

Mark each row Pass/Fail.

| ID | Flow | Steps | Expected Result | Status |
|---|---|---|---|---|
| UWS-01 | Overlay mode switching | On a 2D tab, use top overlay buttons: Cut 2D -> Design 3D -> Manufacture -> Cut 2D | Center view switches correctly each time; active mode button is checked+disabled; no duplicate prominent mode bars | ☐ |
| UWS-02 | Inline mode switching | On 2D canvas inline chips, click Design 3D, then Manufacture, then Cut 2D | All transitions route cleanly with no extra tab jumps beyond intended mode transitions | ☐ |
| UWS-03 | 3D panel mode switching | On 3D tab compartment mode row, switch Design 3D <-> Manufacture | Manufacture panel visibility follows mode exactly; switching back hides manufacture panel | ☐ |
| UWS-04 | Manufacture create path | From a 2D tab, switch directly to Manufacture | New/active 3D tab opens in Manufacture mode immediately (no transient Design 3D state) | ☐ |
| UWS-05 | Last 2D tab return | Have at least 2 tabs including a 2D tab; switch to 3D/Manufacture, then click Cut 2D | Returns to the last active Laser2D tab when valid | ☐ |
| UWS-06 | Per-tab mode restore | Open at least one 2D tab and one 3D tab; set 3D tab to Manufacture, switch tabs back/forth | Each tab restores its own mode/viewport consistently | ☐ |
| UWS-07 | Mode control dedupe | On 2D tab and 3D tab, resize window small/large and switch tabs/modes | Exactly one prominent mode control surface is shown for current context; never duplicate bars | ☐ |
| UWS-08 | 2D action gating in 3D | In Design 3D mode, try 2D-only actions (boolean/path/text-on-path/trace) | Actions are disabled; status hint indicates 2D tools require Cut 2D mode | ☐ |
| UWS-09 | 2D action restore | Switch back to Cut 2D and retry those actions | 2D actions are re-enabled and function normally | ☐ |
| UWS-10 | 3D print gating | Check 3D print action in Cut 2D vs Design3D/Manufacture | Disabled in Cut 2D, enabled in non-2D modes | ☐ |

## Quick Smoke Order

1. Run UWS-01, UWS-04, UWS-06 (core mode/tab correctness)
2. Run UWS-07 (visibility dedupe)
3. Run UWS-08 to UWS-10 (action gating)

## Failure Capture Template

- ID:
- Mode before action:
- Tab type before action:
- Trigger surface (overlay/inline/3D panel):
- Actual result:
- Expected result:
- Screenshot/video:
