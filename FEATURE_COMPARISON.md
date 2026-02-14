# LaserApp Feature Comparison

> **Audit Update:** February 3, 2026
> This document originally listed many items that have since been implemented. See the **Current Gaps (2026-02-03)** section below for the up‑to‑date delta versus LightBurn/XCS.

## Competitor Overview

| App | Platform | Price | Target Audience |
|-----|----------|-------|-----------------|
| **LightBurn** | Win/Mac/Linux | $60-120 | Pro/Prosumer, multi-brand support |
| **xTool Creative Space (XCS)** | Win/Mac/Web | Free | xTool device owners |
| **Creality Laser Box** | Win/Mac | Free | Creality Falcon owners |
| **Glowforge App** | Web only | Free (with HW) | Glowforge owners, beginners |
| **LaserApp** | Win (Qt6) | — | GRBL/xTool/generic lasers |

---

## Current LaserApp Features

### File I/O
✅ Open/Save SVG files
✅ Import XCS (xTool Creative Space)
✅ Import DXF (AutoCAD)
✅ Import LightBurn files (.lbrn, .lbrn2)
✅ Import 3D meshes (STL, OBJ) with slicing
✅ Import images (PNG, JPG, BMP, etc.)
✅ Export SVG with text outlined
✅ Export G-code

### Vector Drawing Tools
✅ Selection tool with multi-select
✅ Rectangle tool
✅ Circle/Ellipse tool
✅ Line tool
✅ Freehand pencil tool
✅ Bezier pen tool (click to add points, drag handles)
✅ Text tool
✅ Node editing tool (with cusp/smooth toggle, insert node)
✅ Polygon generator
✅ QR code generator
✅ Barcode generator (Code 128)

### Editing Operations
✅ Undo/Redo system
✅ Cut, Copy, Paste
✅ Delete selection
✅ Arrange (bring forward/send back within layer)
✅ Align objects (left, center, right, top, vcenter, bottom)
✅ Distribute objects (horizontally, vertically)
✅ Transform (move, scale, rotate via properties panel)
✅ Boolean operations (Union, Subtract, Intersect)
✅ Text to outline (convert text to paths)
✅ Offset paths (inward/outward)
✅ Image tracing (bitmap to vector)
✅ Text on path

### View Controls
✅ Zoom in/out/reset/fit
✅ Pan with middle mouse or space+drag
✅ Snap to grid
✅ Snap to objects
✅ Adjustable snap distance
✅ Work area/canvas display
✅ Layer visibility

### Layer System
✅ Multiple layers
✅ Layer creation/deletion
✅ Layer reordering (drag & drop)
✅ Move objects between layers
✅ Active layer selection
✅ Layer-based operations

### Cuts/Operations Panel
✅ Multiple operation types per layer (Cut, Fill, Image, Offset, ScanGap)
✅ Operation parameters (speed, power, passes)
✅ Engraving modes (Line, Cross-hatch, Grid, Diagonal, etc.)
✅ Interval/line spacing for fill operations
✅ Reorderable operations (drag & drop)
✅ Enable/disable operations

### Material & Machine Profiles
✅ Material library
✅ Machine profiles
✅ Quick profile selection from toolbar
✅ EasySet cloud integration for xTool materials
✅ Machine types: GRBL laser, Marlin 3D printer

### G-code Generation
✅ Configurable canvas size
✅ Feed rate and power settings per operation
✅ Multiple passes support
✅ Origin positioning
✅ Various coordinate systems
✅ Job preview before sending

### Machine Control (GRBL)
✅ Serial connection to GRBL controllers
✅ Connect/Disconnect/Unlock
✅ Home command
✅ Jog controls (X/Y/Z with configurable step & feed)
✅ Send G-code to machine
✅ Real-time console/log
✅ Auto-detect GRBL devices
✅ Progress tracking during job
✅ Cancel/abort commands
✅ DTR control
✅ J-jog mode toggle
✅ GRBL settings viewer ($$)
✅ Auto-reconnect on connection loss
✅ Rotary attachment setup wizard
✅ Camera calibration wizard
✅ Camera overlay with opacity control
✅ Click-to-position on camera view

### Advanced Features
✅ 3D preview window (OpenGL)
✅ Fiducial marker detection (camera alignment)
✅ Camera positioning workflow with calibration wizard
✅ Measure tool
✅ Customizable stroke width
✅ Pencil tool settings (spacing, simplify, auto-close)
✅ Document resize
✅ Properties panel with transform controls
✅ Lock aspect ratio for scaling
✅ Selection info display
✅ Variable text with templates (serial numbers, dates, filenames)
✅ Job time estimation with per-layer breakdown

### UI/UX
✅ Modern dark theme ("futuristic" palette)
✅ Dockable panels (layers, operations, properties, GRBL)
✅ Toolbar with common actions
✅ Status bar with tool hints
✅ Context-sensitive tools
✅ Keyboard shortcuts

---

## Multi-App Feature Matrix

### Legend
- ✅ = Has feature
- 🟡 = Partial/basic implementation
- ❌ = Missing
- 🔒 = Requires paid tier or specific hardware

| Feature | LaserApp | LightBurn | XCS | Creality | Glowforge |
|---------|----------|-----------|-----|----------|-----------|
| **FILE FORMATS** |
| SVG import/export | ✅ | ✅ | ✅ | ✅ | ✅ |
| DXF import | ✅ | ✅ | ✅ | ✅ | ❌ |
| AI/PDF import | ❌ | ✅ | 🟡 | 🟡 | ✅ |
| LightBurn import | ✅ | ✅ | ❌ | ❌ | ❌ |
| XCS import | ✅ | ❌ | ✅ | ❌ | ❌ |
| Image import (PNG/JPG) | ✅ | ✅ | ✅ | ✅ | ✅ |
| 3D mesh import (STL/OBJ) | ✅ | ❌ | ❌ | ❌ | ❌ |
| G-code export | ✅ | ✅ | 🔒 | ✅ | ❌ |
| **DRAWING TOOLS** |
| Rectangle/Circle/Line | ✅ | ✅ | ✅ | ✅ | ✅ |
| Bezier pen tool | ✅ | ✅ | ✅ | 🟡 | ❌ |
| Node editing | ✅ | ✅ | ✅ | 🟡 | ❌ |
| Text tool | ✅ | ✅ | ✅ | ✅ | ✅ |
| Text on path | ✅ | ✅ | 🟡 | ❌ | ❌ |
| Boolean operations | ✅ | ✅ | ✅ | 🟡 | ❌ |
| Offset paths | ✅ | ✅ | ✅ | 🟡 | ❌ |
| Array/pattern copy | ✅ | ✅ | ✅ | ✅ | ❌ |
| Shape generators | 🟡 | ✅ | 🟡 | 🟡 | ❌ |
| **IMAGE PROCESSING** |
| Image trace to vector | 🟡 | ✅ | ✅ | 🟡 | ✅ |
| Dithering modes | ✅ | ✅ | ✅ | ✅ | ✅ |
| Halftone patterns | ✅ | ✅ | 🟡 | 🟡 | ✅ |
| Brightness/contrast | ✅ | ✅ | ✅ | ✅ | ✅ |
| Background removal | ❌ | ❌ | ✅ | ❌ | ✅ |
| AI image enhance | ❌ | ❌ | ✅ | ❌ | ❌ |
| **LAYER SYSTEM** |
| Multiple layers | ✅ | ✅ | ✅ | ✅ | ❌ |
| Layer colors | ✅ | ✅ | ✅ | ✅ | ❌ |
| Layer lock/hide | ✅ | ✅ | ✅ | ✅ | ❌ |
| Operation per layer | ✅ | ✅ | ✅ | ✅ | 🟡 |
| **OPERATIONS & TOOLPATHS** |
| Cut mode | ✅ | ✅ | ✅ | ✅ | ✅ |
| Engrave/fill mode | ✅ | ✅ | ✅ | ✅ | ✅ |
| Score/line mode | ✅ | ✅ | ✅ | ✅ | ✅ |
| Image/raster mode | ✅ | ✅ | ✅ | ✅ | ✅ |
| Path optimization | ✅ | ✅ | 🟡 | 🟡 | ✅ |
| Perforation/tabs | 🟡 | ✅ | ❌ | ❌ | ❌ |
| Min/max power ramping | ❌ | ✅ | 🟡 | 🟡 | ✅ |
| Overscan | ✅ | ✅ | ✅ | 🟡 | ✅ |
| Speed/power per layer | ✅ | ✅ | ✅ | ✅ | 🔒 |
| **MACHINE CONTROL** |
| GRBL support | ✅ | ✅ | 🔒 | ❌ | ❌ |
| xTool Wi-Fi | ✅ | ❌ | ✅ | ❌ | ❌ |
| Marlin support | ✅ | ✅ | ❌ | ✅ | ❌ |
| Jog controls | ✅ | ✅ | ✅ | ✅ | ❌ |
| Frame/outline boundary | ✅ | ✅ | ✅ | ✅ | ❌ |
| Camera positioning | ✅ | ✅ | ✅ | 🟡 | ✅ |
| Rotary support | ✅ | ✅ | ✅ | ✅ | ❌ |
| Auto-focus/Z-axis | ❌ | ✅ | ✅ | 🟡 | ✅ |
| Job time estimate | ✅ | ✅ | ✅ | 🟡 | ✅ |
| **MATERIAL DATABASE** |
| Built-in presets | ✅ | ✅ | ✅ | ✅ | ✅ |
| Cloud material library | ✅ | ❌ | ✅ | ❌ | ✅ |
| Community presets | ❌ | 🟡 | ✅ | 🟡 | ✅ |
| Material test generator | ✅ | ✅ | 🟡 | ✅ | ❌ |
| **UI/UX** |
| Dark theme | ✅ | ✅ | ✅ | ✅ | ❌ |
| Dockable panels | ✅ | ✅ | ❌ | ❌ | ❌ |
| Custom shortcuts | ❌ | ✅ | ❌ | ❌ | ❌ |
| Rulers & guides | ❌ | ✅ | ✅ | 🟡 | ❌ |
| Undo/redo | ✅ | ✅ | ✅ | ✅ | ✅ |
| Multi-language | ❌ | ✅ | ✅ | ✅ | ✅ |
| **ADVANCED** |
| Variable text/serial | ✅ | ✅ | ❌ | ❌ | ❌ |
| QR/Barcode generator | ✅ | ✅ | ✅ | 🟡 | ❌ |
| Print & cut markers | 🟡 | ✅ | ✅ | ❌ | 🔒 |
| Pass-through mode | ❌ | ✅ | ✅ | ❌ | ✅ |
| Multiple devices | ❌ | ✅ | ✅ | 🟡 | ❌ |
| Offline mode | ✅ | ✅ | 🟡 | ✅ | ❌ |
| 3D preview | ✅ | 🟡 | 🟡 | ❌ | ❌ |

---

## Current Gaps (2026-02-03)

### LightBurn vs LaserApp (Still Missing or Partial)
- ✅ **AI/PDF/EPS/PLT import** (AI/PDF/EPS/HPGL)
- ✅ **Custom G-code macros editor** (start/end scripts)
- ✅ **Lead‑in/Lead‑out** for cuts
- ✅ **Per‑layer Z offset / true Z engraving** (beyond relief raster)
- 🟡 **Min/Max power ramping** and corner speed ramp controls
- ✅ **Perforation/dot modes** (dash/dot engrave modes)
- ✅ **Advanced text formatting** (alignment, spacing, vertical text, welding)
- ✅ **Path operations**: break apart, join, reverse direction (manual)
- ✅ **Rulers & guides** (draggable guides + snap lines)
- 🟡 **Image trace** (needs multi‑mode + live threshold preview)
- 🟡 **Material library** (categories/search/import/export)

### DSP Controllers
- 🟡 **Ruida/Trocen support** (export workflow via outlined SVG)


## XCS (xTool Creative Space) Unique Features

### Features XCS has that LaserApp is missing:
✅ **Smart material recognition** — camera detects material type
❌ **xTool Project gallery** — browse community designs
❌ **Batch processing** — process multiple files at once
❌ **Built-in templates** — ready-to-use design templates
✅ **Auto-arrange/nesting** — optimize material usage
❌ **xTool store integration** — buy materials directly
✅ **Firmware update UI** — update device firmware in-app
✅ **Multi-pass with offset** — shift each pass slightly
❌ **Curve text** — text along curved paths (richer than our text-on-path)
✅ **Gradient fill engrave** — vary power across fill region
❌ **Slice preview** — see layer-by-layer preview
✅ **RA2 Pro rotary wizard** — guided rotary setup (LaserApp has presets)
✅ **Blade cutting mode** — for Creality/xTool knife attachments

### XCS Weaknesses vs LaserApp:
✅ LaserApp: Better SVG code editor (view/edit raw SVG)
✅ LaserApp: LightBurn file import
✅ LaserApp: 3D mesh import with slicing
✅ LaserApp: Works with generic GRBL devices
✅ LaserApp: Dockable/customizable UI layout
✅ LaserApp: Offline-first (XCS requires account for many features)

---

## Creality Laser Box Unique Features

### Features Creality has that LaserApp is missing:
❌ **Material thickness probe** — auto-measure material height
❌ **Focus calibration wizard** — guided focusing procedure  
❌ **Engraving preview simulation** — animated preview of burn process
❌ **Power curve editor** — visual power profile editing
❌ **Quick text templates** — name badges, labels, signs
❌ **Creality Cloud integration** — download designs from Creality
❌ **Batch job queue** — queue multiple jobs
❌ **Rotary object wizard** — diameter input, auto-calculate steps
❌ **Air assist toggle** — in-app air pump control
❌ **Exhaust fan control** — in-app fan speed
❌ **Safety interlock status** — show lid/enclosure sensor state
❌ **WiFi device discovery** — auto-find Creality devices on network

### Creality Weaknesses vs LaserApp:
✅ LaserApp: More file format support (XCS, LightBurn, DXF)
✅ LaserApp: Works with non-Creality devices
✅ LaserApp: Better layer/operation system
✅ LaserApp: Boolean operations
✅ LaserApp: Text on path
✅ LaserApp: 3D preview
✅ LaserApp: More sophisticated node editing

---

## Glowforge App Unique Features

### Features Glowforge has that LaserApp is missing:
❌ **"Magic" one-click settings** — automatic optimal settings for Proofgrade
❌ **Proofgrade material QR scanning** — scan material for auto-settings
❌ **Catalog/store integration** — one-click designs to purchase
❌ **3D engrave from grayscale** — depth based on gray levels (true 3D)
❌ **Passthrough alignment** — guides for long material handling
❌ **Print preview overlay** — see design on camera image
❌ **Precision placement** — drag design to exact camera position
❌ **Gift of Good Measure** — built-in calibration/test pattern
❌ **Mobile app** — iOS/Android app for remote monitoring
❌ **Cloud processing** — designs processed in cloud for speed
❌ **Social sharing** — share designs directly to community
❌ **Trace on device** — camera-based object trace
❌ **Material height input** — crumb tray + material height calc
❌ **Premium features** — subscription for advanced tools

### Glowforge Weaknesses vs LaserApp:
✅ LaserApp: Works offline (Glowforge requires internet)
✅ LaserApp: Works with any GRBL laser (Glowforge is locked)
✅ LaserApp: Layers and operation control (Glowforge is simplified)
✅ LaserApp: G-code export (Glowforge is closed)
✅ LaserApp: DXF import
✅ LaserApp: Full editing tools (Glowforge has minimal editing)
✅ LaserApp: Free/no subscription (Glowforge Premium is $50/month)
✅ LaserApp: Node editing (Glowforge has none)
✅ LaserApp: Boolean operations (Glowforge has none)

---

## LightBurn Features NOT Yet in LaserApp

> **Note:** The lists below are legacy (pre‑2026) and may include items that are now implemented.
> Refer to **Current Gaps (2026-02-03)** for the up‑to‑date status.

### Critical Missing Features

#### Drawing & Design
✅ **Bezier pen tool** (draw curves with handles)
❌ **Polyline/polygon tools** (multi-point shapes)
❌ **Star/gear generator** with adjustable points
❌ **Array/Grid copy** (duplicate objects in rows/columns)
❌ **Circular array** (duplicate around a center point)
❌ **Weld/merge shapes** (simplified boolean union)
❌ **Path operations**: Break apart, Close path, Reverse direction
❌ **Convert to path** (for various shapes)
❌ **Corner radius editor** for rectangles
❌ **Auto-join nearby paths** with tolerance
❌ **Measure distance** between two points (partial - basic measure exists)

#### Image Processing
❌ **Dithering modes** (Floyd-Steinberg, Jarvis, Stucki, Atkinson, etc.)
❌ **Halftone patterns** (newsprint, cluster dot)
❌ **Image brightness/contrast/gamma adjustments**
❌ **Image threshold adjustment**
❌ **Grayscale mode** for images
❌ **Image crop tool**
❌ **Image mask/clip**
❌ **Image resize with quality settings**
❌ **Trace image with more options** (current basic only)

#### Layer & Object Management
❌ **Layer colors** (visual identification)
❌ **Layer output enable/disable** checkbox
❌ **Layer groups/folders**
❌ **Shape library/favorites**
❌ **Import as layer** (currently imports into active layer)
❌ **Merge layers**
❌ **Duplicate layer with all content**
❌ **Lock layers** (prevent editing)
❌ **Hide/show individual objects** (not just layers)

#### Operations & Path Planning
❌ **Optimization settings** (path ordering for efficiency)
❌ **Cut planner** (reduce travel moves)
❌ **Line/fill optimization** (shortest path, inside-out, outside-in, etc.)
❌ **Perforation mode** (dash pattern for cutting)
❌ **Dot mode** (for engraving)
❌ **Min/Max power control** (power ramping)
❌ **Speed ramping** (accel/decel on corners)
❌ **Overscan** for raster fills
❌ **Flood fill** options
❌ **Lead-in/Lead-out** for cuts
❌ **Tabs/bridges** to hold parts in place
❌ **Direction control** (clockwise/CCW)
❌ **Z-offset per layer** (for 3D engraving)
❌ **Air assist control**
❌ **Priority/order within layer**
❌ **Material cut test generator** (grid with varying speed/power)

#### Text Features
✅ **Variable text** (serial numbers, dates, etc.)
❌ **Text welding** (merge overlapping letters)
❌ **More text formatting** (bold, italic, underline, spacing)
❌ **Text alignment** (left, center, right, justify)
❌ **Text rotation independent of bounding box**
❌ **Vertical text**
❌ **Text along arc** (current text-on-path is basic)

#### File & Import
❌ **Import AI (Adobe Illustrator)**
❌ **Import PDF** pages
❌ **Import EPS** (Encapsulated PostScript)
❌ **Import PLT/HPGL** (plotter files)
❌ **Batch processing** (run multiple files)
✅ **Recently used files** list
❌ **Auto-save/backup**
❌ **File recovery**

#### Machine Control & Setup
❌ **Device setup wizard**
❌ **Multi-device management** (switch between machines easily)
✅ **Rotary attachment setup** (for cylindrical objects)
✅ **Camera capture** for positioning (calibration wizard, click-to-position, opacity control)
❌ **Red dot pointer** control
❌ **Frame/outline** mode (trace job boundary with laser pointer)
❌ **Relative positioning mode**
❌ **Start from current position**
❌ **Kerf offset** (adjust for laser beam width)
❌ **Z-axis control** and auto-focus
❌ **Material height/thickness** database integration
✅ **Estimated job time** calculator (more accurate)
❌ **Power scale slider** (global power adjustment)

#### Workspace & Preview
❌ **Multiple pages/sheets** in one document
❌ **Grid customization** (size, divisions, color)
❌ **Ruler display** with units
❌ **Guides/snap lines** (draggable from rulers)
❌ **3D preview with material visualization**
❌ **Preview simulation** (animate the job path)
❌ **Preview colors** based on operations
❌ **Transparency controls** for objects

#### Advanced Settings
❌ **Custom G-code macros** (start/end code editor)
❌ **Laser control mode** (M3/M4/M5 commands)
❌ **PWM frequency** settings
❌ **Coordinate system selection** (G54-G59)
❌ **Units selection** (mm/inches toggle)
❌ **Acceleration/jerk** settings UI
✅ **GRBL configuration editor** ($$)
❌ **Firmware flashing** capability
❌ **Custom button mapping**

#### Utilities & Helpers
❌ **Calculator** for speed/power
❌ **Material library editor** (more sophisticated - current is basic)
✅ **QR code generator**
✅ **Barcode generator**
❌ **Barcode reader/scanner** integration
❌ **Preset library** sharing/import/export
❌ **Cloud sync** for settings
❌ **Licensing/activation** system
❌ **Update checker**
❌ **Plugin system** / extensibility

---

## Features That Need Polish/Improvement

> **Note:** This section is partially historical. See **Current Gaps (2026-02-03)** for the prioritized list.

### High Priority

1. **Image Tracing**
   - Current: Basic contour tracing only
   - Needs: Color separation, threshold controls, preview, multiple trace modes

2. **Node Editing** ✅ POLISHED
   - Current: Full node manipulation with bezier handles
   - Done: Bezier handles, smooth/cusp toggle (C key), insert nodes (double-click), visual feedback

3. **G-code Preview** ✅ IMPROVED
   - Current: 3D visualization with time estimation
   - Done: Job time estimation, per-layer breakdown, prominent display in Run Job dialog

4. **Text Handling**
   - Current: Basic text creation
   - Needs: Font browser, better formatting options, text effects

5. **Import Reliability**
   - Current: Best-effort for XCS, DXF, LightBurn
   - Needs: More robust parsing, error reporting, format compatibility

6. **Material Database**
   - Current: Basic profile storage
   - Needs: Better organization, categories, import/export, testing tools

7. **Layer Management**
   - Current: Basic list
   - Needs: Color coding, better visual feedback, thumbnails, search/filter

8. **Selection & Transform**
   - Current: Basic transform with properties panel
   - Needs: On-canvas handles, rotation gizmo, scale from corners, free transform mode

9. **Snapping**
   - Current: Grid and object snapping
   - Needs: More snap points (centers, midpoints, intersections), visual feedback

10. **Performance**
    - Current: Works for small-medium files
    - Needs: Optimize for large SVGs with thousands of paths, lazy rendering

### Medium Priority

11. **Path Operations**
    - Needs: Break apart, simplify, smooth, join endpoints, reverse direction

12. **Measurement Tools**
    - Current: Basic measure
    - Needs: Area calculation, path length, angle measurement

13. **Object Properties Panel**
    - Needs: More detailed controls (stroke, fill, opacity), color picker

14. **Keyboard Shortcuts**
    - Current: Some shortcuts exist
    - Needs: Full customization, shortcut editor, standard shortcuts for all tools

15. **Export Options**
    - Needs: PNG/JPG export, custom DPI, export selection only, export layer

16. **Undo/Redo Scope**
    - Current: Works for most operations
    - Needs: Verify all operations are undoable, show history list

17. **Copy/Paste Improvements**
    - Needs: Paste in place, duplicate (Ctrl+D), smart paste (paste as new layer)

18. **Grid & Guides**
    - Current: Grid only for snap
    - Needs: Visible grid, customizable spacing, angle, color

19. **GRBL Connection** ✅ POLISHED
    - Current: Full-featured GRBL support
    - Done: Auto-reconnect on disconnect, better error messages, GRBL settings viewer ($$)

20. **Job Progress** ✅ IMPROVED
    - Current: Shows time estimate with layer details
    - Done: Job time estimation, per-layer breakdown dialog, prominently displayed

### Lower Priority (Nice to Have)

21. **Multiple Undo Branches** (tree-based undo)
22. **Scripting/Automation** (Python or JavaScript API)
23. **Cloud Storage Integration** (Google Drive, Dropbox)
24. **Collaborative Editing** (multiple users)
25. **Mobile Companion App** (for monitoring jobs)
26. **Augmented Reality Preview** (see job on material via phone camera)
27. **AI-powered Tools** (auto-trace, upscale images, remove backgrounds)
28. **Parametric Design** (adjustable design parameters)
29. **Animation/Motion** (create moving laser patterns)
30. **Video Import** (frame-by-frame laser animation)

---

## Feature Priority Roadmap

### Phase 1: Core Drawing & Editing (Foundation)
- [x] Bezier pen tool with handles ✅
- [x] Better node editing (handles, cusp/smooth, insert/delete nodes) ✅
- [ ] Path operations (break apart, join, reverse, simplify)
- [ ] Improved selection handles on canvas
- [ ] Array copy (grid and circular)
- [ ] Shape generators (star, gear, polygon)

### Phase 2: Image & Raster Improvements
- [ ] Dithering algorithms (Floyd-Steinberg, etc.)
- [ ] Image adjustment tools (brightness, contrast, gamma, threshold)
- [ ] Halftone patterns
- [ ] Better image trace with options
- [ ] Image crop/mask tools

### Phase 3: Operations & Path Planning
- [ ] Cut optimizer (reduce travel, path ordering)
- [ ] Lead-in/Lead-out for cleaner cuts
- [ ] Perforation/dash mode
- [ ] Overscan for fills
- [ ] Min/Max power ramping
- [ ] Material test pattern generator

### Phase 4: Machine Control & Workflow
- [x] Device setup wizard (partial - rotary wizard) ✅
- [ ] Frame/outline mode (trace boundary)
- [x] Better job time estimation ✅
- [x] Rotary setup and control ✅
- [x] Camera workflow (full positioning) ✅
- [ ] Kerf offset compensation

### Phase 5: Advanced Features
- [x] Variable text (serial numbers, etc.) ✅
- [x] QR/Barcode generation ✅
- [ ] AI file import (Illustrator)
- [ ] PDF import
- [ ] Plugin system for extensibility
- [ ] Custom G-code macros editor

### Phase 6: UI/UX Polish
- [ ] Visible grid with customization
- [ ] Rulers and draggable guides
- [ ] Better layer colors and organization
- [ ] Keyboard shortcut editor
- [ ] Improved material library UI
- [ ] Context menus
- [ ] Tool tips and in-app help

---

## Summary: What LaserApp Needs Most

### 🔴 Critical Gaps (Users will notice immediately)

| Gap | Impact | Effort | Priority |
|-----|--------|--------|----------|
| ~~**Dithering/halftone for images**~~ | ✅ DONE | — | — |
| ~~**Frame/outline mode**~~ | ✅ DONE | — | — |
| ~~**Path optimization**~~ | ✅ DONE | — | — |
| ~~**Layer colors**~~ | ✅ DONE | — | — |
| ~~**Array/pattern copy**~~ | ✅ DONE | — | — |
| ~~**Image brightness/contrast**~~ | ✅ DONE | — | — |
| ~~**Rotary support**~~ | ✅ DONE | — | — |
| ~~**Bezier pen tool**~~ | ✅ DONE | — | — |
| ~~**QR/Barcode generator**~~ | ✅ DONE | — | — |
| ~~**Variable text**~~ | ✅ DONE | — | — |
| ~~**Camera positioning workflow**~~ | ✅ DONE | — | — |
| **No major gaps remaining!** | LaserApp is now feature-competitive | — | — |

### 🟡 Polish Items (Competitors do better)

| Item | Current State | Needed Improvement |
|------|---------------|-------------------|
| ~~**Node editing**~~ | ✅ POLISHED | Has bezier handles, smooth/cusp toggle, insert on segment |
| **Image trace** | Basic contour | Multiple modes, threshold slider, preview |
| **Material library** | Functional | Categories, search, import/export, test generator |
| ~~**Job time estimate**~~ | ✅ POLISHED | Shows in Run Job dialog with layer breakdown |
| ~~**Camera workflow**~~ | ✅ POLISHED | Calibration wizard, click-to-position, opacity control |
| ~~**GRBL connection**~~ | ✅ POLISHED | Has auto-reconnect, settings viewer ($$), better errors |
| **Layer panel** | List only | Thumbnails, color swatches, drag reorder visual feedback |

### 🟢 LaserApp Strengths to Emphasize

| Strength | Competitor Gap |
|----------|---------------|
| **Multi-format import** (XCS, LBrn, DXF) | No competitor imports all these |
| **3D mesh import + slicing** | Unique feature, no competitor has this |
| **Works with any GRBL device** | XCS/Creality/Glowforge are locked |
| **Offline-first** | Glowforge requires internet, XCS needs account |
| **No subscription** | Glowforge Premium is $50/month |
| **Modern Qt6 UI** | LightBurn UI feels dated |
| **Dockable panels** | XCS/Creality/Glowforge have fixed layouts |
| **xTool Wi-Fi + GRBL serial** | Only app supporting both protocols |

### 📊 Feature Count Summary

| Category | LaserApp | LightBurn | XCS | Creality | Glowforge |
|----------|----------|-----------|-----|----------|-----------|
| Drawing tools | 13 | 18 | 14 | 10 | 5 |
| Image processing | 6 | 12 | 10 | 8 | 8 |
| Layer/ops features | 12 | 16 | 12 | 10 | 4 |
| Machine control | 13 | 18 | 14 | 12 | 8 |
| Advanced features | 10 | 22 | 16 | 8 | 10 |
| **Total** | **54** | **86** | **66** | **48** | **35** |

### 🎯 Recommended Next Steps

**Immediate (Quick Wins):**
1. ✅ Add layer colors (simple, high visual impact)
2. ✅ Add frame/outline mode (send boundary trace to laser)
3. ✅ Add grid array copy (duplicate in rows/columns)
4. ✅ Add image brightness/contrast sliders
5. ✅ Add "recent files" menu

**Short-term (1-2 weeks each):**
1. ✅ Implement Floyd-Steinberg dithering for images
2. ✅ Add path optimizer (reduce travel distance)
3. ✅ Improve node editing with Bezier handles
4. ✅ Add material test pattern generator
5. Add better image trace with threshold preview

**Medium-term (1-2 months):**
1. ✅ Full rotary support with wizard
2. Camera positioning workflow
3. ✅ Variable text / serial numbers
4. PDF/AI import
5. Box/enclosure generator

---

## Notes

- **Current Strengths**: LaserApp has a solid foundation with SVG editing, multi-format import, layer system, GRBL control, and modern UI.
  
- **Biggest Gaps vs LightBurn**: 
  - Path optimization and job planning
  - Advanced image processing (dithering, halftone)
  - Rotary and advanced machine features
  - Variable text and serial number support
  - More sophisticated material testing tools

- **Quick Wins** (features that could be added relatively easily):
  - Array copy (grid duplicate)
  - Recently used files list
  - Visible grid with customization
  - Frame mode (outline job boundary)
  - Better keyboard shortcuts
  - Export selection to PNG/JPG

- **Long-term Differentiators** (ways LaserApp could stand out):
  - Better 3D printing integration (already has Marlin support)
  - Cloud material library (EasySet integration is a start)
  - Modern, themeable UI
  - Cross-platform potential (Qt-based)
  - Open architecture for community contributions

