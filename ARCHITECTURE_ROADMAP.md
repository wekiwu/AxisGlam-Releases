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

### Phase 2.5: Design Library System — Community & Marketplace (Near-term)

**Goal:** Enable users to build, share, and monetize design libraries while accessing free and paid content — compete with Canva's polish.

#### 2.5.1 Library Model

**What is a "library"?**
- **Canvas library**: Collections of curated 2D SVG designs (icons, logos, decorative elements, templates)
- **Material library**: Presets for laser settings (power, speed, freq) + material metadata
- **Machine profile library**: Saved machine configurations (GRBL parameters, tool setups)
- **3D model library**: Mesh collections, parametric primitives, CAM tool presets
- **Raster effect library**: Pre-built raster mode presets + dithering patterns
- **AI model library**: Curated ONNX models + prompts for AI operations

#### 2.5.2 Architecture

**Cloud Infrastructure:**
- RESTful API server (FastAPI/Node.js) hosted on Railway/AWS
- PostgreSQL + S3/Cloudinary for metadata + assets
- Library discovery endpoint (search, filter, sort)
- User authentication (OAuth2 via GitHub/Google or email)
- Payment processing (Stripe for monetization)
- CDN distribution (CloudFront) for fast library asset delivery

**Local Storage (Desktop):**
- User library folders: `~/.AxisGlam/libraries/{category}/`
- Library manifest format: `library.json` (metadata, version, pricing, creator)
- Asset storage: SVG, PNG (thumbnails), JSON (metadata)
- Library caching: Downloaded libraries stored locally with version tracking

**Serialization Format:**
```json
{
  "id": "uuid",
  "name": "Retro Gaming Icons",
  "version": "1.2.0",
  "creator": "username",
  "category": "canvas",
  "description": "80+ pixelated game icons for engraving",
  "thumbnail_url": "https://cdn.axisglam.io/libs/retro-gaming-icons/thumb.png",
  "tags": ["gaming", "icons", "pixel-art", "retro"],
  "free_items": 15,
  "premium_items": 35,
  "licensing": {
    "free": "CC-BY-4.0",
    "premium": "Proprietary"
  },
  "pricing": {
    "one_time": 4.99,
    "monthly_subscription": 1.99,
    "lifetime": 12.99
  },
  "stats": {
    "downloads": 12450,
    "rating": 4.8,
    "reviews": 342
  },
  "items": [
    {
      "id": "item-001",
      "name": "PacMan",
      "filename": "pacman.svg",
      "premium": false,
      "size_bytes": 4521,
      "created": "2026-02-15T10:00:00Z"
    }
  ]
}
```

#### 2.5.3 Feature Breakdown

**Phase 2.5a: Local Library Management (Weeks 1–3)**

| Feature | Details | Effort |
|---------|---------|--------|
| **Library browser dock** | Sidebar panel showing installed libraries, favorites, recent | 1 week |
| **Library creation wizard** | Dialog to name, categorize, set metadata, upload assets | 1 week |
| **Import/export library** | `.axisglam-lib` zipped manifest + assets for sharing | 3 days |
| **Library search & filter** | Local search by name/tag, sort by date/rating/downloads | 1 week |
| **Add to canvas** | Drag-and-drop library item → canvas, or right-click "Insert" | 3 days |
| **Batch operations** | Import 50+ SVGs into a library at once, auto-generate thumbnails | 4 days |

**Phase 2.5b: Cloud Integration & Marketplace (Weeks 4–8)**

| Feature | Details | Effort |
|---------|---------|--------|
| **User authentication** | OAuth2 (GitHub, Google) or email signup; JWT tokens | 1.5 weeks |
| **Cloud upload** | One-click publish library to marketplace; validates, generates CDN URLs | 1.5 weeks |
| **Library discovery page** | Browse, search, filter (free/paid), sort by downloads/rating/trending | 2 weeks |
| **Payment integration** | Stripe integration for one-time, subscription, lifetime tiers | 1.5 weeks |
| **Library marketplace UI** | In-app library browser (in-app web view or dedicated Electron renderer) | 2 weeks |
| **Analytics dashboard** | Creator sees downloads, revenue, ratings per library (web portal) | 1.5 weeks |
| **License management** | Watermarking/DRM option for paid assets; license key activation | 1 week |
| **Reviews & ratings** | Comment system, rating stars, creator responses | 1.5 weeks |

**Phase 2.5c: Social & Monetization (Weeks 9–12)**

| Feature | Details | Effort |
|---------|---------|--------|
| **Creator program** | Revenue sharing (80/20 split), minimum payout threshold | 1 week |
| **Library bundles** | Curated collections (e.g., "Holiday Bundle", "CNC Starter Pack") | 1 week |
| **Subscription tiers** | All-access library membership ($9.99/mo) vs per-library purchase | 1.5 weeks |
| **Trending/featured** | Editorial picks, algorithm-driven homepage | 1 week |
| **Creator profiles** | Public portfolios, follow creators, notifications | 1.5 weeks |
| **Licensing options** | Creators choose: CC-BY, CC-BY-SA, Proprietary, GPL, etc. | 1 week |

#### 2.5.4 Key Differences from Canva

| Aspect | Canva | AxisGlam Library Vision |
|--------|-------|------------------------|
| **Content** | Graphic design templates | Laser/CNC designs + material presets + machine profiles |
| **Export** | Raster images | Vector (SVG), code (G-code), 3D (STL) |
| **Customization** | Template editing in browser | Full local desktop editing in AxisGlam |
| **Monetization** | SaaS subscription | Per-library purchase + creator revenue share |
| **Community** | Passive content consumption | Active maker participation (upload designs, earn revenue) |
| **Target** | Casual designers | Makers, laser shop owners, CNC programmers |

#### 2.5.5 Technical Implementation Details

**Desktop Library Manager (`library_manager.h/cpp`):**
```cpp
class LibraryManager {
    void importLibrary(const QString &path);           // Load .axisglam-lib
    void exportLibrary(LibraryPtr lib, const QString &path);  // Save as .axisglam-lib
    void publishToCloud(LibraryPtr lib);               // Upload to marketplace
    QList<LibraryPtr> installedLibraries() const;
    QList<LibraryPtr> removeInstalledLibrary(const QString &id);
    void setLibraryMetadata(LibraryPtr lib, const QJsonObject &meta);
};
```

**Cloud API Client (`cloud_library_client.h/cpp`):**
```cpp
class CloudLibraryClient {
    void authenticate(const QString &token);
    QList<LibraryInfo> discoverLibraries(const SearchFilter &filter);
    void downloadLibrary(const QString &libId);       // With progress callback
    void purchaseLibrary(const QString &libId);       // Stripe checkout
    void submitLibraryForPublish(LibraryPtr lib, OnCompleteCallback);
    UserProfile getUserProfile();
};
```

**UI Components:**
- `LibraryBrowserDock` — left sidebar showing installed + cloud libraries
- `LibraryMarketplaceDlg` — in-app store (web view embedded via QWebEngineView)
- `LibraryCreateWizard` — multi-step dialog for creating + uploading new libraries
- `LibraryItemWidget` — card showing library preview, rating, download count
- `CreatorDashboard` — analytics + earnings for logged-in creator (web portal)

**Integration Points:**
- **Generator dialogs** → Add "Browse Library" button to import pre-made patterns
- **Material dock** → "Community Materials" section showing trending material libraries
- **Main menu** → File → "Browse Libraries" or Tools → "Library Manager"
- **Welcome screen** → Feature "Discover Popular Libraries" carousel
- **Drag-and-drop** → Can drag library items directly onto canvas

#### 2.5.6 Phase 2.5 Metrics

| Metric | Target |
|--------|--------|
| Launch with N sample libraries | 20 |
| Free vs paid library mix | 60/40 |
| Creator payout per sale | 80% (platform keeps 20%) |
| Library browsing performance (search) | <500ms |
| Cloud sync latency (download) | <2s for typical library (10 MB) |
| Auth + marketplace pages load | <3s |
| Minimum payout threshold | $50 per month |
| Community libraries (6 months post-launch) | 500+ |

---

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
| **Cloud sync & versioning** | Git-based project history (libgit2) + S3 backup |
| **Multi-user editing** | CRDT-based collaborative editing (Yjs + WebSocket) |
| **Education mode** | Step-by-step tutorials, interactive learning, design challenges |
| **API marketplace** | REST endpoints for third-party tools (e.g., AI services, CAM integration) |
| **Community forums** | In-app discussion + help (Discord bot integration) |

**Note:** Design library system (user-created libraries, community sharing, creator monetization) is covered in **Phase 2.5** (library marketplace is the foundation for ecosystem growth).

---

## 4. Technical Architecture Targets

### 4.1 Build Dependencies Roadmap

```
Current:
  Qt 6.10.2, Clipper2, Manifold, tinyobjloader, Zint, ONNX Runtime, qrcodegen

Phase 2.5 additions (Cloud Library System):
  + QWebEngine/QWebView      (in-app browser for marketplace)  — LGPL
  + OpenSSL 1.1+             (JWT token signing, HTTPS)        — Apache 2.0
  + nlohmann::json           (JSON parsing, library manifests) — MIT

Phase 2.5 server requirements:
  + FastAPI or Node.js/Express (REST API server)              — MIT/BSD
  + PostgreSQL 14+            (library metadata + users)        — PostgreSQL License
  + AWS S3 / Cloudinary      (asset storage + CDN)            — Commercial
  + Stripe API SDK           (payment processing)              — MIT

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
7. **Creator economy integration** — Library marketplace enables makers to monetize designs
8. **Decentralized design library** — Contrast with proprietary Canva; community-owned content

### 5.5 Phase 2.5 Library System as a Grant Differentiator

The **Design Library System (Phase 2.5)** positions AxisGlam uniquely in grant narratives:

- **NSF SBIR**: "Community-driven marketplace for manufacturing designs; revenue-sharing model enables sustainable open-source development"
- **Horizon Europe**: "Distributed design library infrastructure supports maker networks across geographies; AI-powered categorization and discovery"
- **NIST MEP**: "Library system accelerates best-practice sharing among small manufacturers; reduce design-to-production time by 40%"

---

## 6. Metrics & Success Criteria

| Metric | Current | Phase 2.5 Target | Phase 5 Target |
|--------|---------|------------------|----------------|
| Supported machine types | 21 | 25 | 35 |
| 3D modeling operations | 6 (extrude, revolve, CSG×3, mesh edit) | 6 | 25 |
| AI operations | 13 | 13 | 25 |
| File formats | 5 (SVG, DXF, OBJ, STL, G-code) | 5 | 15 |
| Tab independence | Shared canvas | Per-tab canvas pool | Full isolation |
| **Community libraries** | 0 | 20 (launch) | 500+ |
| **Creator accounts** | 0 | 50 (launch partners) | 2000+ |
| **Downloads per month** | N/A | 5K (month 1) | 100K+ |
| **Monthly creator payouts** | N/A | $500 | $25K+ |
| **Avg library rating** | N/A | 4.5+ stars | 4.7+ stars |
| Build time (clean) | ~2 min | ~3 min | ~5 min |
| Source files | ~150 | ~165 | ~250 |

---

*This document is a living plan. Update after each major milestone.*
