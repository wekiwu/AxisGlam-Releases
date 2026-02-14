# Process Job Dialog UI Improvements

## Current Layout Issue
The current Process Job dialog shows:
- Tiling options at the top
- Small GCode preview at bottom-left

## Proposed New Layout

### Layout Structure (Top to Bottom)
```
┌─ Dialog Title: "Process Job" ─────────────────────┐
├─ Warnings Banner (if any) ───────────────────────┤
├─────────────────────────────────────────────────┤
│                                                  │
│  [ LARGE GCODE PREVIEW - 60% of dialog height ] │
│  - Zoom/Pan controls (top-right)                │
│  - Material bounds overlay                      │
│  - Color-coded paths:                           │
│    • Cyan: Rapid moves (G0)                    │
│    • Green: Laser on - cutting (full power)    │
│    • Orange: Laser on - engraving (variable)   │
│    • Red: Oversized/warning areas              │
│  - Layer visibility toggles (left panel)        │
│  - Stats overlay (top-left):                    │
│    ✓ Est. Time: 2m 34s                        │
│    ✓ Est. Power: 120W max                      │
│    ✓ Work area: 430 x 290 mm (FITS!)          │
│    ⚠ Warnings: 1                                │
│                                                  │
├─ Compact Stats Bar ──────────────────────────────┤
│ 🕐 Time: 2m 34s │ ⚡ Power: 120W │ 📏 Area: OK │
├─ Collapsible Tiling Controls ────────────────────┤
│ ▼ Tiling (Oversized Jobs)                      │
│   [X] Enable tiling    Tile: 400×300 mm        │
│   Overlap: 5mm  [Marks] Size: 6mm Offset: 5mm │
│   [<<] Col 1 / Row 1  [>>]  [Export All Tiles] │
│   Grid: 1 × 1    Tile offset: 0mm, 0mm        │
├─────────────────────────────────────────────────┤
│  [Frame/Setup] [Advanced ▼] [Cancel] [Send...]  │
└─────────────────────────────────────────────────┘
```

## Key Improvements

### 1. Preview Size & Position
- **Before**: Small preview in bottom-left corner
- **After**: Large preview taking 60% of dialog height at top
- **Benefit**: Users see exactly what they're about to cut before sending

### 2. Job Stats Overlay
Show directly on preview (top-left corner):
- Estimated runtime
- Max laser power
- Work area utilization (fits / oversized)
- Warning count

### 3. Color-Coded Paths
Update gcode preview rendering:
```cpp
- Rapid moves (G0):      Cyan (#00BFFF)
- Cut (laser full):      Green (#00FF00)
- Engrave (variable):    Orange (#FFA500)
- Invalid/oversized:     Red (#FF4444)
```

### 4. Material Boundary Overlay
Draw the work area boundary (400×400mm for xTool D1 Pro 2):
- Semi-transparent background
- Red dashed boundary if job exceeds
- Green solid boundary if fits

### 5. Layer Visibility Toggles
Left side panel showing:
```
Layers:
[X] Cut - Red lines (320 segments)
[X] Engrave - Blue lines (1240 segments)  
[ ] Registration marks (unchecked)
[X] Material boundary
```
- Can toggle layers on/off in preview
- Shows segment count per layer

### 6. Zoom/Pan Controls
Top-right of preview:
- Mouse wheel: zoom
- Right-click drag: pan
- Buttons: Fit All, Zoom In, Zoom Out, Reset View
- Display current zoom level (e.g., "125%")

### 7. Progress Simulation
Optional: Animate the laser path with a progress indicator
- Shows speed of cut (adjustable)
- Can pause/resume

### 8. Compact Stats Bar
Horizontal bar below preview showing:
- 🕐 Estimated Time (color: green if <30min, yellow if <60min, red if >60min)
- ⚡ Max Power usage
- 📏 Work area status (green if fits, red if oversized)
- ⚠ Warning count (if any)

### 9. Collapsible Tiling Section
Tiling controls default to COLLAPSED to save space
- Click ▼ to expand when needed
- Auto-expands if job is oversized

### 10. View Mode Toggle
Add buttons for different preview modes:
- **Path View**: Show G-code path (current)
- **Material View**: Show simulated cut on material
- **Power View**: Color-code by laser power (0-100%)
- **Time View**: Color-code by cut time density

## Implementation Priority

1. **HIGH** - Reorganize layout: preview at top (large)
2. **HIGH** - Add stats overlay to preview
3. **HIGH** - Color-code paths
4. **MEDIUM** - Add material boundary overlay
5. **MEDIUM** - Add layer visibility toggles
6. **MEDIUM** - Zoom/pan controls
7. **LOW** - Progress animation
8. **LOW** - View mode toggle

## Code Locations to Modify

- `main.cpp` lines 22194-23000+: `processJob()` dialog creation
- `gcode_preview_view.cpp`: `drawForeground()` - add colors, overlays
- `gcode_preview_view.h`: Add view modes, layer visibility state
- Update color constants in `gcode_parser.h`

## Benefits

✅ Users see exactly what will be cut before sending
✅ Obvious visual warnings for oversized jobs
✅ Professional appearance (comparable to LightBurn)
✅ Faster workflow (tiling hidden until needed)
✅ Better for demonstrations/learning
✅ Reduces mistakes and wasted material
