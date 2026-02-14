# Laser Ecosystem Compatibility (Research + Roadmap)

This document is a practical map of **laser software** and **laser hardware/controller ecosystems**, focused on what LaserApp can realistically support:

- **Open file import/export** (SVG/DXF/etc.)
- **Project file import** (like `.xcs` and LightBurn projects)
- **Machine connectivity** (direct streaming/control where protocols are open)

> Note: Many commercial laser controllers and project formats are proprietary. For those, the safest/most sustainable path is:
> 1) use a published spec or vendor SDK, or
> 2) support “interop” via export/import using open formats (SVG/DXF/G-code) instead of reverse-engineering.

## What LaserApp Already Has

- **Open/import**
  - SVG editor/viewer workflow (native).
  - XCS project import (best-effort): see `xcs_import.*`.
  - LightBurn project import (best-effort): see `lightburn_import.*`.
  - DXF import (best-effort): see `dxf_import.*`.
- **Machine connectivity**
  - GRBL-like + Marlin-like streaming (serial + TCP): see `grbl_controller.*` and `grbl_auto_detector.*`.
  - G-code export: see `gcode_export.*`.

## The Reality: Two Separate Problems

### A) “Open their files” (Project / design formats)
- Goal: open/edit geometry, layers, and basic cut parameters.
- Best path: support widely-used **interchange formats** and selectively support **project formats** when they are documented.

### B) “Communicate with those machines” (Device control)
- Goal: send jobs, start/stop, status, framing, etc.
- Best path: prioritize **open protocols** (G-code streaming) and then add **device adapters** for networked controllers where legal/spec access exists.

## Software Ecosystems (File Formats)

### Interchange formats to prioritize (high leverage)
These cover a large fraction of workflows regardless of vendor software.

- **SVG**: already supported. Laser-centric conventions vary (strokes as cuts, fills as engraves, colors as layers).
- **DXF (ASCII)**: already supported (best-effort). Add more entities over time (splines, blocks, arcs).
- **PDF / AI / EPS**: typically require external libraries and careful licensing decisions.
  - Practical approach: encourage “Export as SVG/DXF” in other tools; optionally add PDF vector import later.
- **PLT/HPGL**: common plotter/vector interchange; often used by older laser workflows.
- **G-code**: for CAM output and many diode/DIY machines.

### Project formats (vendor/app specific)
These are the “open it like LightBurn/XCS” items.

| Software | Company | Typical audience | Project/file formats | Best integration path |
|---|---|---:|---|---|
| LightBurn | LightBurn Software | hobby → pro | `.lbrn2` / `.lbrn` (XML-based), plus device profiles | Already: best-effort project import. Extend as new tags appear. |
| xTool Creative Space (XCS) | xTool | consumer | `.xcs` (JSON project) | Already: best-effort JSON import. Extend for images/material/process params. |
| LaserGRBL | community | diode/GRBL | images + G-code | Prefer: import/export G-code + image toolchain interop. |
| RDWorks | Ruida ecosystem | CO2 DSP | `.rd`/related (varies) | Prefer: export-based interop unless spec/SDK available. |
| EZCAD | JCZ / galvo ecosystem | fiber/galvo | `.ezd` etc. | Vendor SDK/spec required (galvo control is specialized). |
| CorelDRAW | Corel | design | `.cdr` | Prefer: export SVG/PDF from Corel. Direct `.cdr` import typically needs a 3rd-party parser. |
| Adobe Illustrator | Adobe | design | `.ai` | Prefer: export SVG/PDF. Direct AI import is non-trivial. |

### Cloud / locked-down ecosystems (expect “interop only”)
These are often “design + send” pipelines that depend on cloud services or proprietary device APIs.

| Ecosystem / software | Company | Typical audience | Notes | Practical LaserApp approach |
|---|---|---:|---|---|
| Glowforge App | Glowforge | consumer | Cloud-first; device access is not a simple open protocol | Interop via SVG/PDF export; avoid promises of direct control without an official API. |
| FLUX software | FLUX Inc. | consumer/prosumer | Often app-driven workflows | Interop via SVG/DXF export/import. |
| Toolchains bundled with diode brands | many | consumer | Frequently GRBL under the hood but varies by firmware | Prefer device-class detection and robust GRBL streaming. |

## Hardware / Controller Ecosystems (Connectivity)

### Tier 1: G-code streaming controllers (do first)
These are the easiest to support well because the protocol is relatively open and already matches LaserApp’s current code.

| Controller/firmware family | Common in | Transport | Status | Notes |
|---|---:|---|---|---|
| GRBL | diode + DIY | Serial | Partial (exists) | Add more robust status parsing, alarm recovery, and “frame” commands per profile. |
| grblHAL / FluidNC | DIY + higher-end retrofits | Serial + TCP | Partial (TCP exists) | Add profile-specific settings + probing/homing handling. |
| Marlin (laser mode) | 3D-printer conversions | Serial | Partial (profile exists) | Need Marlin-flavored realtime controls and temperature-less assumptions. |
| Smoothieware / RepRapFirmware | some CNC/laser | Serial + TCP | Planned | Similar streaming model; protocol differs in details. |

### Tier 2: DSP CO2 controllers (harder)
Ruida / Trocen / TopWisdom-style controllers are extremely common in CO2 gantry lasers. Direct job upload often uses proprietary formats and/or proprietary network/USB protocols.

Best near-term approach:
- Export job formats those controllers accept (when specs are available), or
- Export to LightBurn (or RDWorks) workflow via interchange formats.

### Tier 3: Galvo controllers (specialized)
Fiber/galvo systems (JCZ/EZCAD class) typically require:
- vendor driver stacks
- SDKs
- Windows-specific APIs

These are feasible only with vendor cooperation or a documented SDK.

### Tier 4: Turnkey pro systems (often driver-based)
Higher-end brands often ship their own “print driver” / spooler or dedicated software.

Examples (non-exhaustive): Epilog, Trotec, Universal Laser Systems.

Practical approach:
- Focus on excellent design + CAM export (SVG/PDF/DXF, and G-code where applicable).
- Only attempt direct send/control if the vendor provides an official API/SDK.

## Proposed Compatibility Roadmap (Actionable)

### Phase 1 — Maximize interchange (fast wins)
- Improve SVG/DXF import fidelity.
- Add optional **PLT/HPGL** import.
- Add **PDF vector import** only if we choose a library with acceptable licensing and maintenance cost.

### Phase 2 — Strengthen “project import” parity
- LightBurn: support more elements (text, images, layers, cut settings mapping) and more transform edge cases.
- XCS: support more display object types and process metadata; map layers → LaserApp layers consistently.

### Phase 3 — Make GRBL-class connectivity “excellent”
- Better device detection (GRBL vs grblHAL vs FluidNC vs Marlin).
- Robust streaming: resend strategy, queueing, pause/resume safety, feed hold, cancel semantics.
- Device profiles: framing, homing, origin modes, $ settings helpers.

### Phase 4 — DSP & proprietary ecosystems (only with a safe path)
- Identify top 2–3 DSP ecosystems to target (e.g., Ruida + Trocen).
- For each, decide one of:
  - official SDK/spec integration
  - file-based export support (if format documented)
  - “interop only” via SVG/DXF → vendor software

## What I Need From You to “Make Sure We Can”
To turn this from research into implementation, we need to pick targets:

1) **Which machines do you want to support first?**
   - Example: xTool (already import), Glowforge, OmTech/Ruida CO2, Sculpfun/Ortur GRBL diode, etc.
2) **What level of support counts as success?**
   - “Open project files” (edit + re-export)
   - “Send jobs directly to device” (connect, stream, start/pause/stop)
   - “Upload proprietary job files” (DSP/galvo class)

If you tell me your top 5 machines/software combos (or share 1–2 sample project files per ecosystem), I can update this doc into a concrete per-target checklist and start implementing the highest-leverage pieces.
