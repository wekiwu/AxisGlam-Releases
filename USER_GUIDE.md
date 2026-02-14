# LaserApp User Guide

## Table of Contents
1. [Getting Started](#getting-started)
2. [Basic Workflow](#basic-workflow)
3. [Tools & Features](#tools--features)
4. [File Management](#file-management)
5. [Machine Setup](#machine-setup)
6. [Advanced Features](#advanced-features)
7. [Troubleshooting](#troubleshooting)

---

## Getting Started

### System Requirements
- **Windows**: 7 or later (64-bit recommended)
- **Memory**: 4GB minimum, 8GB+ recommended
- **Display**: 1080p or higher resolution
- **Graphics**: Dedicated GPU recommended for large files

### First Launch
1. **Create a New Project**: File → New (Ctrl+N)
2. **Configure Machine**: Machine → Select Profile (choose GRBL, xTool, or generic)
3. **Set Work Area**: Edit → Resize Document (define cutting bed size)
4. **Enable Snap**: Enable grid and snap-to-grid in View menu for precision

---

## Basic Workflow

### Step 1: Create or Import Design
- **From Scratch**: Use drawing tools (Rectangle, Circle, Line, Pencil, Bezier)
- **Import SVG**: File → Open (Ctrl+O)
- **Import from Other Tools**:
  - xTool Creative Space: File → Import → XCS Project
  - LightBurn: File → Import → LightBurn Project
  - AutoCAD DXF: File → Import → DXF File
  - 3D Models: File → Import → STL/OBJ (auto-slices)
- **Trace Image**: File → Import Image, then Edit → Trace Image

### Step 2: Arrange & Edit
- **Select Objects**: Click to select, Shift+Click to add, Alt+Click to remove
- **Move**: Drag selected object
- **Transform**: 
  - Resize: Drag corner handle or Ctrl+R
  - Rotate: Drag rotation handle or Ctrl+Shift+R
  - Flip: Ctrl+Shift+H (horizontal) or Ctrl+Shift+V (vertical)
- **Align**: Select multiple objects, then Edit → Align → [Direction]
- **Edit Shape**: Select object, press E (Edit Nodes tool), then drag control points

### Step 3: Add Operations
For each shape that should laser cut:
1. **Select Shape(s)**: Click objects to select
2. **Cuts/Operations Panel**: Right side of screen
3. **Add Operation**: 
   - **Cut**: Use laser to cut through material
   - **Fill**: Raster engrave with parallel lines
   - **Engraving**: Use gradient for varied power/speed
   - **Image**: Raster photograph or bitmap
4. **Configure Parameters**:
   - Power: 0-100% (laser power)
   - Speed: Feed rate in mm/min
   - Passes: Repeat operation N times
   - Interval: Line spacing for fills

### Step 4: Preview & Export
1. **Preview**: View → Preview Job (Ctrl+Shift+P)
   - Shows cut path order and direction
   - Displays final dimensions
2. **Export G-code**: File → Export G-code (Ctrl+E)
   - Choose output format (GRBL, xTool native, etc.)
   - Review settings: origin, scale, feed rate
3. **Save Project**: File → Save (Ctrl+S)
   - Preserves design and all operations for future edits

### Step 5: Send to Machine
1. **Connect**: Machine → Connect to GRBL
2. **Focus Laser** (optional): Use jog controls to position
3. **Send Job**: Machine → Send G-code to Device
   - Optionally run preview first
   - Monitor progress in Real-time Console
4. **Monitor**: Watch laser operation; emergency stop available

---

## Tools & Features

### Drawing Tools (Toolbar)

#### Select (S)
- Default tool for picking/moving objects
- Transform with handles (resize, rotate)
- Multi-select with marquee drag or Shift+Click

#### Rectangle (R)
- Click and drag to create rectangle
- Hold Shift while dragging for perfect square
- Edit nodes (E) to adjust corners

#### Circle (C)
- Click center, drag to set radius
- Hold Shift for perfect circle
- Creates ellipses when dragged in X and Y

#### Line (L)
- Click endpoints to draw line segment
- Hold Shift to snap to 45° angles
- Click endpoint of previous line to continue

#### Pencil (P)
- Click and drag for freehand drawing
- Automatically simplifies curves
- Click to close path

#### Bezier Pen (B)
- Click to add control points
- Drag while placing for curved segments
- Right-click or press Enter to finish
- Double-click point to convert cusp↔smooth

#### Text (T)
- Click on canvas to place text
- Type to enter text
- Adjust font/size in Properties panel
- Press Escape to finish editing
- **Text on Path**: Select text + circle, then Edit → Text on Path

#### Edit Nodes (E)
- Select object, press E to edit vertices
- Click vertex to select/deselect
- Drag to move, double-click to toggle cusp/smooth
- Right-click for context menu (insert/delete nodes)

#### Measure (M)
- Click start point, drag to end point
- Distance displays in status bar
- Press Escape to finish

---

## File Management

### Supported Formats

#### Import
- **SVG** (.svg) - Vector graphics
- **XCS** (.xcs) - xTool Creative Space projects
- **DXF** (.dxf) - AutoCAD drawings
- **LightBurn** (.lbrn, .lbrn2*) - LightBurn projects
- **3D Models** (.stl, .obj) - Automatic slicing
- **Raster** (.png, .jpg, .bmp) - With tracing option

#### Export
- **SVG** (.svg) - Editable vector format
- **G-code** (.gcode, .nc) - Machine-ready program
- **DXF** (.dxf) - For CAD/CAM software
- **PNG** (.png) - Raster preview

### Project Files
- **Format**: JSON + embedded SVG
- **Saves**: All operations, layer order, view state
- **Backward Compat**: Old files generally load in newer versions

### AutoSave
- Enabled by default every 5 minutes
- Auto-recovery on crash: File → Recover
- Location: `~/.laserapp/autosave/`

---

## Machine Setup

### Connect to GRBL Laser

#### Prerequisites
1. USB serial cable to laser cutter
2. GRBL firmware installed on controller
3. Machine dimensions configured (bed size)

#### Connection Steps
1. Machine → Machine Type → Select "GRBL Laser"
2. Machine → Connect to GRBL
3. Select COM port from dropdown
4. Click "Connect"
5. Status shows "Connected" when ready

#### Multiple Controllers (Simultaneous Connections)
1. Open the GRBL Connection panel.
2. Use the **Controller** dropdown to switch active controllers.
3. Click **New** to add another controller session.
4. Click **Clone** to copy settings from the active controller to another.
5. Each controller keeps its own queue and log settings.

#### Jog Controls
- Use arrow buttons or keyboard (Shift+arrows for fine moves)
- Set step size (0.1mm - 100mm) in controls
- Feed rate affects motion speed
- Use Home button to return to origin

#### Emergency Stop
- Press **SPACE** or click "Unlock" button to stop
- Soft reset: **Ctrl+X**
- Hardware emergency stop (if available on machine)

### Material Profiles
- Machine → Select Material Profile
- Choose from library (Wood, Acrylic, Rubber, Leather, etc.)
- Profiles set default speed/power for each operation
- Or manually adjust per operation

---

## Advanced Features

### Gear Generator
Tools → Generators → Gear Animation
- Design spur, helical, bevel, worm gears
- Visualize meshing in real-time
- Analyze contact ratio and efficiency
- Auto-solve compound gear trains (10:1, 50:1, etc.)
- Export ready-to-cut gear profiles

### Boolean Operations
- Select multiple shapes
- Edit → Boolean → [Union/Subtract/Intersect]
- Union: Merge all shapes
- Subtract: Cut lower shapes from top shape
- Intersect: Keep only overlapping area

### Image Trace
1. File → Import Image
2. Edit → Trace Image
3. Adjust sensitivity (low = detail, high = simplification)
4. Output: Vector paths (editable)

### Offset Paths
- Select closed path
- Edit → Offset Path
- Inward/outward offset for kerf compensation
- Useful for precise fits

### Text on Path
1. Create text object (T tool)
2. Create circle or curved path
3. Select both (Shift+Click)
4. Edit → Text on Path
5. Drag text handle to position along curve

---

## Troubleshooting

### Common Issues

#### "G-code contains no paths"
- **Cause**: No shapes with Cut operations defined
- **Fix**: Select shapes, add Cut operation in Cuts/Operations panel

#### Import failed: "Invalid file format"
- **Cause**: File not in expected format, or corrupted
- **Fix**: 
  - For .lbrn2: Extract ZIP first, import .lbrn
  - For XCS: Ensure it's JSON, not binary
  - For DXF: Verify ASCII format (not binary)

#### Machine won't respond / "Connection timeout"
- **Cause**: Wrong COM port, bad USB cable, or dead serial chip
- **Fix**:
  - Check Device Manager (Windows) for "COM" ports
  - Try different USB ports
  - Restart laser cutter
  - Verify GRBL firmware (M4 command should respond "ok")

#### Laser cuts wrong position/size
- **Cause**: Origin not set, or scale mismatch
- **Fix**:
  - Machine → Home Axes (Ctrl+H) to set origin
  - Verify document size matches bed: Edit → Resize Document
  - Test cut small rectangle at known dimensions

#### Slow responsiveness on large files
- **Cause**: Complex shapes with many nodes or high resolution images
- **Fix**:
  - Reduce image resolution (File → Document Properties)
  - Simplify paths (Edit → Simplify Paths - future)
  - Split into smaller files
  - Increase available RAM

### Performance Optimization

1. **Limit Layers**: Combine similar operations
2. **Raster vs Vector**: 
   - Photos → Raster engrave (fast)
   - Logos → Vector cut (precise)
3. **Preview Before Export**: Catch mistakes early
4. **Regular Saves**: Ctrl+S after major changes
5. **Clear Undo History**: After large pastes, clear undo stack manually (future)

### Getting Help

- **Documentation**: Help → User Guide (this file)
- **Keyboard Ref**: Help → Keyboard Shortcuts
- **Report Bug**: Help → Report Issue (creates GitHub issue)
- **Community**: Check GitHub Discussions for similar issues

---

## Tips & Tricks

### Speed Up Workflow
- Learn keyboard shortcuts (Alt+S for Select, Alt+R for Rectangle, etc.)
- Create templates for common designs
- Use layers to organize (cut, engrave, fill on separate layers)
- Drag-and-drop to move objects instead of cut/paste

### Precision Work
- Enable snap-to-grid (View → Snap to Grid)
- Use guides (View → Add Guide, drag to position)
- Zoom in (Ctrl++) for fine adjustments
- Use Measure tool (M) to verify distances

### Batch Operations
- Select multiple objects (Shift+Click)
- Transform all together (Ctrl+R for resize, etc.)
- Apply same operation to all (Operations panel)

### File Organization
- Use descriptive project names
- Include material type in filename: `acrylic_box_5mm.laser`
- Archive old projects to External drive
- Back up important designs regularly

---

## Keyboard Shortcuts Quick Reference

| Action | Shortcut |
|--------|----------|
| New / Open / Save | Ctrl+N / Ctrl+O / Ctrl+S |
| Undo / Redo | Ctrl+Z / Ctrl+Y |
| Cut / Copy / Paste | Ctrl+X / Ctrl+C / Ctrl+V |
| Select All / Deselect | Ctrl+A / Esc |
| Zoom | Ctrl++ / Ctrl+- / Ctrl+0 |
| Tool Select | S / R / C / L / P / B / T / E / M |
| Transform | Ctrl+R (resize) / Ctrl+Shift+R (rotate) |
| Flip | Ctrl+Shift+H / Ctrl+Shift+V |
| Rotate 90° | Ctrl+] / Ctrl+[ |

See KEYBOARD_SHORTCUTS.md for complete reference.

---

**Last Updated**: February 2026  
**Version**: 2.0  
**Support**: Open an issue on GitHub or email support
