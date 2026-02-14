# 🎨 LaserApp Modern Icon Color Reference

## Quick Color Guide

### 🎨 Primary Color Palette

| Color Name | RGB Values | Hex | Usage |
|------------|------------|-----|-------|
| Electric Blue | 125, 249, 255 | #7DF9FF | Selection, primary UI |
| Neon Cyan | 0, 255, 255 | #00FFFF | Files, folders, rectangles |
| Neon Purple | 160, 32, 240 | #A020F0 | Circles, shapes, geometry |
| Neon Pink | 255, 20, 147 | #FF1493 | Delete, lines, warnings |
| Neon Green | 57, 255, 20 | #39FF14 | Add, create, pencil |
| Neon Orange | 255, 140, 0 | #FF8C00 | Export, text, measure |
| Dodger Blue | 30, 144, 255 | #1E90FF | Secondary elements |
| Gold/Yellow | 255, 215, 0 | #FFD700 | Accents, highlights |

## 🎯 Tool Icon Colors

### Drawing Tools (Left Toolbar)
```
🟦 Select       → Electric Blue gradient
🟦 Crop         → Purple + Cyan (dual)
🌈 Edit Nodes   → Multi-color (Pink/Green/Orange/Cyan)
🟦 Rectangle    → Cyan → Blue → Sky Blue
🟣 Circle       → Light Purple → Purple → Violet
💗 Line         → Hot Pink → Deep Pink → Orange
💚 Pencil       → Neon Green → Lawn Green (body), Yellow → Gold (tip)
🔵 Bezier Pen   → Electric Blue (curve), Yellow (handles)
🧡 Text         → Orange → Orange Red → Deep Pink
🔄 Offset       → Cyan (inner) + Pink (outer)
💜 Polygon/Hex  → Light Purple → Purple → Violet
💚 Trace        → Green → Turquoise (bg), Yellow → Orange (wave)
🟠 Measure      → Orange → Orange Red → Gold
```

### Action Icons (Top Toolbar)
```
🟠 Open File    → Orange → Gold (folder), Cyan (arrow)
💜 Save File    → Purple → Violet (disk), Yellow (label)
💚 Export       → Green → Turquoise (doc), Orange (arrow)
💗 Play/Process → Pink → Deep Pink → Orange
🔵 Add Layer    → Electric Blue (folder), Green (plus)
💗 Delete       → Pink → Crimson (body), Orange (lid)
🔵 Zoom In      → Blue (glass), Orange (handle), Green (plus)
💜 Zoom Out     → Purple (glass), Orange (handle), Pink (minus)
🟠 Undo         → Orange → Gold → Yellow (curve), Green (arrow)
🔵 Redo         → Electric Blue → Cyan (curve), Purple (arrow)
🔵🟠 Raster Settings → Cyan → Blue (image), Orange (sliders), Yellow (sun)
💜💗 AI Tools    → Purple → Pink (chip), Cyan (nodes), Orange (pins), Green (dots)
```

## 🌈 Gradient Patterns

### Warm Gradients
```
Orange → Pink    = Dynamic, energetic (Play, Line)
Orange → Gold    = Warm, friendly (Open, Measure)
Yellow → Gold    = Bright, highlighting (Accents)
```

### Cool Gradients
```
Cyan → Blue      = Clean, primary (Rectangle, Glass)
Purple → Violet  = Elegant, shapes (Circle, Save)
Blue → Cyan      = Fresh, selection (Curves, Pen)
```

### Complex Gradients
```
Green → Turquoise = Natural, growth (Export, Trace)
Pink → Orange     = Energetic, action (Play, Text)
Purple → Pink + Cyan = AI/intelligence (AI Tools)
Cyan → Blue + Orange = Dual-purpose, settings (Raster Settings)
Multi-color       = Special functions (Edit Nodes)
```

## 💡 Color Psychology

| Color | Meaning | Tools Using It |
|-------|---------|----------------|
| **Blue/Cyan** | Trust, reliability, primary action | Select, Rectangle, Zoom In, Undo/Redo, Raster Settings |
| **Purple** | Creative, elegant, geometric | Circle, Crop, Polygon, Save, AI Tools |
| **Pink/Red** | Warning, deletion, attention | Delete, Line |
| **Green** | Growth, creation, addition | Pencil, Add Layer, Trace, Zoom + |
| **Orange** | Energy, export, action | Text, Measure, Open, Export, Raster Sliders |
| **Yellow** | Highlight, accent, focus | Accents, labels, tips |

## 🎨 Usage Guidelines

### When to Use Each Color:

#### Electric Blue / Cyan (Primary)
- Selection tools
- Main user interactions
- Files and folders
- Primary shapes (rectangles)

#### Purple (Geometry)
- Circular shapes
- Geometric operations
- Saving/storing
- Shape tools

#### Pink / Red (Caution)
- Delete operations
- Line tools
- Warnings
- Minus/removal

#### Green (Creation)
- Add operations
- Create new
- Drawing tools (pencil)
- Plus/addition

#### Orange (Output)
- Export operations
- Text operations
- Measurements
- Handles/grips

#### Multi-color (Complex)
- Advanced tools (Edit Nodes)
- Dual operations (Offset, Crop)
- Multiple functions

## 🔆 Glow Effects

### Tool Icons (64x64)
- **Radius**: 4-6 pixels
- **Alpha**: 40-80 per layer
- **Layers**: 3 decreasing sizes

### Action Icons (20x20)
- **Radius**: 2-3 pixels
- **Alpha**: 50-100 per layer
- **Layers**: 2 decreasing sizes

## 🎯 Accessibility

All colors chosen for:
- ✅ High contrast against backgrounds
- ✅ Distinct from each other
- ✅ Visible in different lighting
- ✅ Colorblind-friendly combinations

### Contrast Ratios
- Primary colors: >7:1 against dark backgrounds
- Accent colors: >4.5:1 against fills
- Gradients: Maintain visibility throughout

## 📐 Technical Implementation

### Gradient Types Used:
1. **QLinearGradient** - Directional flow (lines, arrows, rectangles)
2. **QRadialGradient** - Circular elements (circles, nodes, glass)
3. **Multi-stop** - 2-5 color stops for smooth transitions

### Color Application:
```cpp
// Example: Blue gradient
QLinearGradient grad(x1, y1, x2, y2);
grad.setColorAt(0.0, QColor(125, 249, 255, 255));  // Electric Blue
grad.setColorAt(0.5, QColor(30, 144, 255, 255));   // Dodger Blue
grad.setColorAt(1.0, QColor(0, 191, 255, 255));    // Deep Sky Blue
```

## 🎨 Color Combinations

### Best Combinations:
```
Blue + Orange    = High contrast, clear hierarchy
Purple + Cyan    = Elegant, modern
Green + Yellow   = Natural, vibrant
Pink + Orange    = Energetic, dynamic
Blue + Purple    = Professional, creative
```

### Avoid:
```
Red + Green      = Colorblind issues
Blue + Purple    = Can merge at distance (use sparingly)
Yellow alone     = Low contrast (always with outline)
```

## 🌟 Special Effects

### Glow Colors Match Content:
- Blue glow for blue icons
- Orange glow for orange icons
- Multi-glow for multi-color icons

### Gradient Direction:
- **Top-left to bottom-right** = Standard depth
- **Center to edge** = Radial focus
- **Left to right** = Directional flow

---

**Pro Tip**: The color scheme is designed so users can quickly identify tool categories by color family at a glance! 👀✨
