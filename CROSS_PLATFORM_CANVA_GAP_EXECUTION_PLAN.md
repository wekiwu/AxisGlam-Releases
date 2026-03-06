# Cross-Platform Gap Audit and Canva Benchmark Execution Plan

Date: 2026-03-05
Repos: `wekiwu/Axis`, `wekiwu/AxisGlam-Server`

## 1) Executive Summary

AxisGlam currently has a split advantage:
- Native app (desktop/mobile): stronger manufacturing and machine control.
- Web app (Creator): stronger cloud, commerce, and AI service surface.

Canva's advantage is not one single feature. It is product coherence: one account, one project model, one collaboration model, one brand governance model, and one integrations ecosystem across all platforms.

This plan closes that gap in one unified backlog.

## 2) Current State Matrix (AxisGlam)

| Capability | Desktop Native | Mobile Native | Web Creator | Gap Severity |
|---|---|---|---|---|
| 2D design/editing | Strong | Good | Good | Medium |
| Machine control/send | Strong | Partial (Android constraints) | None | Medium |
| Cloud projects | Implemented | Implemented | Implemented | Medium (UX inconsistency) |
| Asset marketplace | Partial UI + backend wiring | Partial | Most complete | High |
| Team collaboration | Minimal | Minimal | Partial backend groundwork | High |
| AI workflow | Mixed local/cloud | Limited local, cloud dependent | Strong API/UI | High |
| Brand/team governance | Minimal | Minimal | Minimal | High |
| Integrations/ecosystem | Minimal | Minimal | Minimal | High |

## 3) Canva Benchmark Delta

Canva-like strengths to emulate (adapted for laser manufacturing domain):
1. Unified cross-platform project system.
2. Collaboration and approvals as first-class workflow.
3. Brand and content governance controls.
4. AI embedded in normal editing flow, not fragmented tools.
5. Integrations marketplace/API connector model.
6. Distribution and publishing workflows in-app.

## 4) Single Backlog (Do Them All) - Prioritized

## P0 (Ship first, 4-6 weeks)

### P0.1 Unified Cloud Project UX Across Desktop/Mobile/Web
Goal: same project verbs and navigation model everywhere.

Implementation start points:
- Native: `mainwindow_document.cpp`, `mainwindow_menus.cpp`, `mainwindow_compartments.cpp`, `cloud_ai_client.cpp`, `cloud_ai_client.h`
- Web: `server/AxisGlam-Server/static/creator/index.html`, `server/AxisGlam-Server/static/creator/js/app.js`, `server/AxisGlam-Server/license_server.py`

Tasks:
1. Standardize actions and naming: `Open from Cloud`, `Save to Cloud`, `Delete`, `Duplicate`, `Rename`.
2. Add `rename` and `duplicate` API endpoints for cloud projects.
3. Add recent cloud projects list with modified date and size in all clients.
4. Add conflict behavior policy (`overwrite`, `save as copy`) and apply uniformly.

Acceptance criteria:
- User can open/save/rename/duplicate/delete in all clients with the same terminology.
- 95 percent of project actions complete without platform-specific user education.

### P0.2 Native Marketplace Parity With Web Commerce
Goal: complete entitlement and purchase/install flow in native.

Implementation start points:
- Native: `asset_library_panel.cpp`, `asset_library_panel.h`, `cloud_library_client.cpp`, `cloud_library_client.h`, `mainwindow_compartments.cpp`
- Web/backend: `server/AxisGlam-Server/license_server.py`

Tasks:
1. Native purchase flow uses checkout URL handoff and entitlement refresh.
2. Unified item states: `Free`, `Owned`, `Buy`, `Install`, `Update`.
3. Add install history and retry states in native panel.
4. Match web listing filters and sorting behavior.

Acceptance criteria:
- Paid asset can be purchased and installed end-to-end from native.
- Entitlements match web account view within 10 seconds.

### P0.3 AI Surface Consolidation (Local First, Cloud Fallback)
Goal: one AI experience with transparent cost/energy and fallback behavior.

Implementation start points:
- Native: `cloud_ai_client.cpp`, `cloud_ai_client.h`, `ai/ai_tools_panel.cpp`, `mainwindow_ai_features.cpp`, `mainwindow_image_ops.cpp`
- Web: `server/AxisGlam-Server/static/creator/js/app.js`, `server/AxisGlam-Server/license_server.py`

Tasks:
1. Define one operation catalog shared by web/native names.
2. Add consistent status text: `Running locally`, `Using cloud credits`, `Fallback active`.
3. Normalize errors and recovery prompts.
4. Add session energy sync and quota warnings in native equal to web behavior.

Acceptance criteria:
- Same AI operation names and semantics in web and native.
- User always sees whether operation used local or cloud path.

## P1 (Next, 6-10 weeks)

### P1.1 Lightweight Collaboration Before Full Realtime
Goal: immediate team utility without CRDT complexity.

Implementation start points:
- Backend: `server/AxisGlam-Server/license_server.py` (comments, membership, versions models/endpoints)
- Web: `server/AxisGlam-Server/static/creator/js/app.js`
- Native: `mainwindow_document.cpp`, `asset_library_panel.cpp`

Tasks:
1. Shared project links with role permissions (`viewer`, `editor`).
2. Comment threads on projects and library assets in native + web.
3. Version snapshots with restore and changelog.
4. Activity timeline (`who changed what`).

Acceptance criteria:
- Two users can collaborate asynchronously with comments and version restore.
- Audit trail visible on both web and native.

### P1.2 Mobile Product Mode (Canva-style practical mobile)
Goal: mobile optimized for high-frequency workflows, not desktop parity overload.

Implementation start points:
- Native mobile UI: `mainwindow_compartments.cpp`, mobile-specific send paths in `android_usb_bridge.cpp` and process flow files.
- Web mobile: `server/AxisGlam-Server/static/creator/css/app.css`, `server/AxisGlam-Server/static/creator/js/app.js`

Tasks:
1. Add `Quick Mode` layout: review, annotate, simple edits, cloud actions, send/export.
2. Hide advanced tooling behind explicit `Advanced` switch.
3. Improve touch-first controls for selection, zoom, and panel navigation.

Acceptance criteria:
- Common mobile tasks require <= 3 taps from landing screen.
- No horizontal layout breakpoints on common phones.

### P1.3 Brand and Team Content Controls
Goal: Canva-like governance foundation for teams.

Implementation start points:
- Backend: `server/AxisGlam-Server/license_server.py` (team/library/member entities)
- Web/native UI: creator and asset panels in both repos.

Tasks:
1. Team folders and role-based access to assets/projects.
2. Brand presets (logos/colors/fonts/templates) attachable per team.
3. Approval-required publish/install for shared org libraries.

Acceptance criteria:
- Team admin can enforce library access and approval gates.

## P2 (Scale, 10-16 weeks)

### P2.1 Realtime Collaboration (CRDT)
Goal: multiplayer editing where it adds value.

Tasks:
1. CRDT service and conflict model for design documents.
2. Presence cursors, live comments, section locks.
3. Merge and rollback tooling.

Acceptance criteria:
- Two editors can concurrently edit without data loss.

### P2.2 Integrations and Connector Surface
Goal: Canva-like ecosystem moat.

Tasks:
1. Add integrations SDK or webhook/API connector layer.
2. First-party connectors (Drive/Dropbox/Teams/Slack equivalent for your users).
3. Publishing/export automations.

Acceptance criteria:
- External asset import and outbound publish flows run from inside AxisGlam.

### P2.3 Enterprise Security and Admin Controls
Goal: enterprise readiness for larger customers.

Tasks:
1. SSO and org policy controls.
2. Fine-grained audit logs and data retention options.
3. AI safety/admin guardrails and per-org toggles.

Acceptance criteria:
- Organization admin can centrally manage access, logging, and AI policy.

## 5) Cross-Repo Work Breakdown (Concrete)

### Axis (native app)
- Extend cloud project actions and dialogs:
  - `mainwindow_document.cpp`
  - `mainwindow_menus.cpp`
  - `mainwindow_compartments.cpp`
- Marketplace parity and entitlement UX:
  - `asset_library_panel.cpp`
  - `asset_library_panel.h`
  - `cloud_library_client.cpp`
  - `cloud_library_client.h`
- AI behavior and consistency:
  - `cloud_ai_client.cpp`
  - `cloud_ai_client.h`
  - `ai/ai_tools_panel.cpp`
  - `mainwindow_ai_features.cpp`
  - `mainwindow_image_ops.cpp`

### AxisGlam-Server (web + backend)
- Cloud project lifecycle enhancements:
  - `server/AxisGlam-Server/license_server.py`
- Creator UX unification and mobile behavior:
  - `server/AxisGlam-Server/static/creator/index.html`
  - `server/AxisGlam-Server/static/creator/js/app.js`
  - `server/AxisGlam-Server/static/creator/css/app.css`
- Collaboration/roles/workflows:
  - `server/AxisGlam-Server/license_server.py`

## 6) Milestones and KPI Targets

Milestone A (P0 done):
- KPI: +25 percent cloud project saves from native clients.
- KPI: +20 percent marketplace conversion from native users.
- KPI: AI success rate parity web/native within 5 percent.

Milestone B (P1 done):
- KPI: +30 percent weekly active team users.
- KPI: +20 percent mobile task completion.

Milestone C (P2 done):
- KPI: enterprise trials and team expansion increase.

## 7) Risks and Controls

1. Fragmented terminology across apps.
- Control: shared product glossary and action naming contract.

2. Native/web behavior drift for cloud and AI.
- Control: shared API contract tests and UX acceptance checklist.

3. Mobile overload from desktop-first UI.
- Control: enforce quick-mode pathways and progressive disclosure.

4. Collaboration complexity too early.
- Control: ship async collaboration before realtime.

## 8) Immediate Next Build Slice (Start Tomorrow)

Sprint 1 candidate scope:
1. Add project rename and duplicate APIs in `license_server.py`.
2. Add native menu/compartment actions for rename/duplicate in `mainwindow_menus.cpp` and `mainwindow_compartments.cpp`.
3. Add native handlers in `mainwindow_document.cpp` using `cloud_ai_client.cpp` extensions.
4. Add web creator project action buttons in `static/creator/js/app.js`.
5. Align labels and messages across web/native.

Definition of done:
- Rename/duplicate flow verified on desktop, Android, and web creator against the same account.

---

This document is the one-shot plan covering all identified gap areas and Canva-comparison improvements in a single implementation roadmap.
