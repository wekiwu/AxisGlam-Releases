# AxisGlam — Architecture Roadmap
## From Idea → Design → Manufacturing — A Unified 2D/3D Creative Platform

*Codename: Dakiwu* | *Last updated: Session 2026-02-28*

---

## 1. Vision

AxisGlam aims to be the **first open-source, AI-integrated desktop application** that
unifies 2D laser/CNC design and 3D parametric modeling in a single tabbed workspace.
Each tab can independently host a 2D vector canvas or a 3D modeling viewport, with
seamless data flow between them — extrude a 2D laser profile into 3D, or project a
3D model's cross-section back to 2D for cutting.

**Competitive targets:**
| Domain | Competitors | AxisGlam Advantage |
|--------|------------|-------------------|
| 2D Laser | LightBurn, RDWorks, LaserGRBL | ✅ AI-powered image processing, 21 raster modes, 21 machine controllers |
| 3D Modeling | Fusion 360, FreeCAD, Shapr3D | 🔧 Mesh-based + parametric hybrid, built-in slicer, CNC toolpath |
| Manufacturing | Fusion 360 CAM, ESTLcam | 🔧 Pocket/contour/facing/drill strategies, 3D print slicer bridge |
| AI Integration | *None* | ✅ 13 ONNX-powered AI tools (background removal, vectorization, material classification, etc.) |

---

## 2. Current State (What Exists)

### 2.1 Architecture
- **Qt6 C++ application** with 28-file modular MainWindow split
- **Tabbed workspace**: 2D (SvgView/QGraphicsView) and 3D (Canvas3dWidget/QOpenGLWidget) tabs with serialize/deserialize state per tab
- **Central QStackedWidget** with 3 pages: 2D canvas, 3D preview, 3D design
- **Floating overlay compartments** (~23) managed by CanvasCompartmentManager

### 2.2 2D Design (LightBurn-competitive)
- SVG-based structured document model (`SvgDocument`, `SvgShape`, `SvgLayer`)
- Vector tools: rectangle, ellipse, polyline, polygon, path, text, image
- Boolean path ops via Clipper2
- Per-layer operation types: Cut, Engrave, Tool, Label
- 21 raster processing modes (dithering, halftone, edge detect, etc.)
- G-code generation with kerf compensation, path optimization
- QR code, barcode, shape generators (box, gear, puzzle, etc.)
- Undo/redo via QUndoStack

### 2.3 3D Design (Emerging)
- Manifold-based CSG (union, difference, intersection)
- Primitives: Box, Cylinder, Sphere, Cone, Torus
- Half-edge mesh editing: face extrude, inset, loop cut, knife
- 2D-to-3D: linear extrude (with twist/scale), revolve
- 3D sketch on planes (line, circle, arc, point) with constraints
- Feature timeline with parametric replay
- CNC manufacturing: pocket, contour, facing, drill strategies
- 3D print slicer bridge (PrusaSlicer, OrcaSlicer, CuraEngine)

### 2.4 AI Pipeline
- ONNX Runtime integration with 13 AI operations
- Background removal, super-resolution, denoising, style transfer
- Depth estimation, OCR, object detection/segmentation
- Material classification with auto-apply laser settings
- AI vectorization (raster → vector paths)
- AI task planner for automation

### 2.5 Machine Support (21 Controllers)
- GRBL, Smoothie, Ruida, Galvo, K40, Moshi, Newly, Klipper, Marlin
- Industrial (PLC/EtherCAT/Modbus), auxiliary I/O
- 31 capability flags per controller
- Serial, TCP, UDP, USB HID, WebSocket communication

---

## 3. Phase Roadmap

### Phase 1: Solid 2D/3D Tab Foundation ✅ (Current session)

**Goal:** Make 2D and 3D tabs feel like a cohesive tabbed IDE, not a mode switch.

| Task | Status |
|------|--------|
| Color-coded tab icons (cyan = 2D, orange = 3D) | ✅ Done |
| "+" button popup menu: New 2D Tab / New 3D Tab | ✅ Done |
| Tab context menu: Close, Close Others, Close Right, Duplicate, Rename | ✅ Done |
| Overlay migration (left tools, menu, tab bar) to 3D container | ✅ Done |
| Status bar workspace mode indicator | ✅ Done |

### Phase 2: Independent Canvas Per Tab (Near-term)

**Goal:** Each 3D tab gets its own Canvas3dWidget instance instead of sharing one.

| Task | Priority | Complexity | Status |
|------|----------|-----------|--------|
| Per-tab `Canvas3dWidget` pool (lazy allocation, capped at 4) | High | Medium | ✅ Implemented (slot pool + tab assignment) |
| GL context sharing between canvas instances | High | High | ✅ Implemented (uniform canvas format policy + shared context attribute at startup) |
| Tab-local undo stack (currently shared `undoStack_`) | High | Medium | ✅ Implemented (per-tab undo identity via `QUndoGroup`) |
| Tab-local 3D scene document (eliminate serialize/deserialize on switch) | Medium | Low | ✅ Implemented (live scene cache per 3D tab) |
| Cross-tab viewer pane (split view: one tab's 2D next to another's 3D) | Low | High | 🟡 In progress (live companion pane rendering + pairing/jump; full unified split-canvas polish pending) |

**Phase 2 progress snapshot (2026-02-28):**
- 3D startup preloading and tab compartment UX stabilization completed.
- 3D tab switching now uses pooled canvas slots instead of a single hard singleton path.
- 3D undo history is preserved per tab identity (no longer tied to canvas slot reuse).
- 3D document state is cached in-memory per tab and synchronized to payload snapshots.
- Cross-tab viewer now supports central workspace side-by-side companion rendering (split-pane) with pairing + quick jump workflow.
- Split-pane polish added: persistent companion width ratio and live 2D zoom/pan synchronization into the companion view.
- 3D companion views now mirror live camera changes from the active 3D canvas when they reference that same live 3D tab.

**Technical approach:**
- Use `QOpenGLWidget::setFormat(...)` with shared `QOpenGLContext` so textures/shaders can be shared across instances
- Store `Canvas3dWidget*` in `ProjectTabState` rather than using a singleton
- Tab switching becomes setCurrentWidget instead of serialize→swap→deserialize

### Phase 3: Enhanced 3D Modeling (Medium-term)

**Goal:** Close the gap with Fusion 360's core modeling capabilities.

| Feature | Library/Approach | Effort |
|---------|-----------------|--------|
| **Chamfer/fillet** on mesh edges | Half-edge mesh ops (existing `hedge_mesh.h`) | 2 weeks |
| **Loft** between 2D profiles | Custom mesh generation from profile interpolation | 2 weeks |
| **Sweep** along a path | Extrude along parametric curve | 2 weeks |
| **Shell** (hollow a solid) | Manifold offset → boolean difference | 1 week |
| **Draft angle** on faces | Shear transform on selected face normals | 1 week |
| **Pattern** (linear/circular array) | Clone + transform instances | 1 week |
| **Mirror** across plane | Transform + CSG union | 3 days |
| **STEP/IGES import** | OpenCASCADE (OCCT) or STEP file reader library | 4 weeks |

**Open-source library candidates:**
| Library | Purpose | License |
|---------|---------|---------|
| [OpenCASCADE](https://dev.opencascade.org/) | Parametric B-rep kernel, STEP/IGES | LGPL-2.1 |
| [libfive](https://libfive.com/) | Implicit surface modeling (SDF) | MPL-2.0 |
| [libigl](https://libigl.github.io/) | Mesh processing (remesh, decimate, smooth) | MPL-2.0 |
| [OpenMesh](https://www.graphics.rwth-aachen.de/software/openmesh/) | Half-edge mesh operations | BSD-3 |
| [CGAL](https://www.cgal.org/) | Computational geometry (Nef polyhedra, arrangements) | GPL/LGPL |

### Phase 4: AI-Powered Design Assistant (Medium-term)

**Goal:** AI isn't just for image processing — it assists the design workflow.

| Feature | Model/Approach | Effort |
|---------|---------------|--------|
| **Text-to-SVG generation** | ControlNet + SVG decoder or Text2SVG model | 4 weeks |
| **Natural language G-code** | LLM with tool-calling (local Llama or API) | 3 weeks |
| **Design suggestion** | Feature embedding + nearest-neighbor from template library | 2 weeks |
| **Material auto-detect** from photo | Already have material classification; extend to auto-speed/power | 1 week |
| **Error detection** | Geometric validity checks (self-intersections, unclosed paths) | 2 weeks |
| **Generative design** | Topology optimization via voxel FEA + mesh extraction | 8 weeks |

**AI model infrastructure:**
- Already uses ONNX Runtime 1.17.3
- Can add local LLM inference via `llama.cpp` (GGUF format)
- Cloud API fallback for larger models (OpenAI, Anthropic)

### Phase 5: Unified Manufacturing Pipeline (Long-term)

**Goal:** Idea → design → simulation → manufacture in one application.

| Feature | Approach |
|---------|---------|
| **FEA stress analysis** | Simple beam/plate FEM (stiffness matrix solver) |
| **Thermal simulation** | Heat distribution for laser/CNC planning |
| **Tool wear tracking** | Per-tool odometer, predictive replacement |
| **Job costing** | Material usage + time estimation + overhead |
| **Cloud job queue** | Klipper Moonraker API for remote print farms |
| **Version control** | Git-based project history (libgit2) |
| **Parametric spreadsheet** | Link dimension values to a data table (like Fusion 360 parameters) |

### Phase 6: Collaboration & Ecosystem (Long-term)

| Feature | Approach |
|---------|---------|
| **Plugin system** | Qt plugin interface or Lua/Python scripting |
| **Cloud sync** | REST API + S3 for project files |
| **Design marketplace** | Community-shared templates, materials, tool presets |
| **Education mode** | Step-by-step tutorials, interactive learning |
| **Multi-user editing** | CRDT-based collaborative editing (Yjs + WebSocket) |

---

## 4. Technical Architecture Targets

### 4.1 Build Dependencies Roadmap

```
Current:
  Qt 6.10.2, Clipper2, Manifold, tinyobjloader, Zint, ONNX Runtime, qrcodegen

Phase 3 additions:
  + OpenCASCADE 7.8+ (STEP/IGES, B-rep)     — LGPL-2.1
  + libigl 2.x        (mesh processing)      — MPL-2.0
  + Assimp 5.x        (3D format import)     — BSD-3
  + OpenVDB 11.x      (voxel operations)     — MPL-2.0

Phase 4 additions:
  + llama.cpp          (local LLM inference)  — MIT
  + Whisper.cpp        (voice commands)       — MIT

Phase 5 additions:
  + libgit2            (version control)      — GPL-2 + linking exception
  + Eigen 3.4+         (linear algebra/FEA)   — MPL-2.0
```

### 4.2 File Format Support Targets

| Format | Direction | Library | Phase |
|--------|-----------|---------|-------|
| SVG | Import/Export | Built-in | ✅ Current |
| DXF | Import/Export | Built-in | ✅ Current |
| G-code | Export | Built-in | ✅ Current |
| STL | Export | Built-in | ✅ Current |
| OBJ | Import | tinyobjloader | ✅ Current |
| STEP | Import | OpenCASCADE | Phase 3 |
| IGES | Import | OpenCASCADE | Phase 3 |
| 3MF | Import/Export | lib3mf | Phase 3 |
| GLTF/GLB | Import/Export | tinygltf | Phase 3 |
| FBX | Import | Assimp | Phase 3 |
| PDF | Export | Qt QPrinter | Phase 5 |
| AI (Adobe) | Import | Ghostscript | Phase 5 |

### 4.3 Key Architectural Principles

1. **One class, one file** — no source file exceeds 1000 lines
2. **Tabbed workspace** — every design lives in its own tab with isolated state
3. **Serialize/deserialize** — tab state is a QByteArray snapshot (fast, reliable)
4. **Overlay-based UI** — floating compartments over the canvas (not Qt docks)
5. **Controller abstraction** — all machines implement LaserController interface
6. **AI as a tool** — AI operations are composable pipeline stages, not monolithic features

---

## 5. Grant & Funding Alignment

### 5.1 NSF SBIR/STTR (USA)
- **Topic:** Advanced Manufacturing, AI/ML for Design
- **Alignment:** AI-assisted laser/CNC manufacturing with generative design

### 5.2 Horizon Europe (EU)
- **Topic:** Digital Manufacturing, Industry 4.0
- **Alignment:** Connected machine fleet management, cloud manufacturing

### 5.3 NIST MEP (USA)
- **Topic:** Small Manufacturer Competitiveness
- **Alignment:** Accessible design-to-manufacture pipeline for makerspaces

### 5.4 Key Differentiators for Grant Applications
1. **First unified 2D+3D+AI desktop manufacturing platform** (open-source)
2. **21 machine controller integrations** — broadest hardware support
3. **13 AI operations** integrated directly in the design workflow
4. **Accessibility** — single application replaces 3-4 separate tools
5. **Education** — lower barrier to entry for digital fabrication
6. **Open-source sustainability** — community-driven development model

---

## 6. Metrics & Success Criteria

| Metric | Current | Phase 2 Target | Phase 5 Target |
|--------|---------|----------------|----------------|
| Supported machine types | 21 | 25 | 35 |
| 3D modeling operations | 6 (extrude, revolve, CSG×3, mesh edit) | 14 | 25 |
| AI operations | 13 | 16 | 25 |
| File formats | 5 (SVG, DXF, OBJ, STL, G-code) | 10 | 15 |
| Tab independence | Shared canvas | Per-tab canvas pool | Full isolation |
| Build time (clean) | ~2 min | ~3 min | ~5 min |
| Source files | ~150 | ~175 | ~250 |

---

*This document is a living plan. Update after each major milestone.*
