# XCS File Import Guide

## Overview

XCS (xTool Creative Space) files are **JSON-based project files** from xTool's design software. LaserApp includes built-in support for importing XCS projects, converting them to editable SVG documents.

## File Format

XCS files are essentially JSON documents with the following key structure:

```json
{
  "version": "1.3.6",
  "canvas": [
    {
      "id": "canvas-uuid",
      "title": "Project Name",
      "layerData": {
        "#color-code": {
          "name": "Layer Name",
          "order": 1,
          "visible": true
        }
      },
      "displays": [
        {
          "id": "display-uuid",
          "type": "PATH",  // Currently supports PATH only
          "dPath": "M10,10 L20,20...",  // SVG path data
          "layerTag": "#color-code",
          "layerColor": "#00befe",
          "x": 100,
          "y": 200,
          "angle": 0,
          "scale": { "x": 1.0, "y": 1.0 },
          "width": 50,
          "height": 50,
          "stroke": {
            "visible": true,
            "color": 0,
            "width": 1
          }
        }
      ]
    }
  ],
  "device": {
    "id": "D1Pro 2.0",
    "power": 10,
    "data": { /* machine settings */ }
  }
}
```

## How XCS Import Works

### 1. **File Detection**
When you open a file with `.xcs` extension, LaserApp detects it and routes it to the XCS parser.

### 2. **JSON Parsing** (`xcs_import.cpp`)
The importer performs these steps:

```cpp
ParseResult tryParseXcsProjectJson(
    const QByteArray &jsonUtf8,
    const QString &baseDir,
    const GcodeSettings &defaults
)
```

**Steps:**
1. Parse JSON document
2. Extract canvas layer definitions
3. Extract display objects (vector paths)
4. For each PATH display:
   - Read layer metadata (color, name, order)
   - Read geometry data (d path, transform, scale, rotation)
   - Convert pixel coordinates to millimeters using scale factor
   - Build SVG transform stack: `translate() rotate() scale()`

### 3. **Coordinate System Conversion**

XCS uses **pixel coordinates** with a scale factor. LaserApp converts to **millimeters**:

```cpp
// Scale factors typically represent px-per-mm
double sx = scale.x;  // pixels per mm (usually 1.0 or similar)
double sy = scale.y;

// Invert to get mm per pixel
double invSx = 1.0 / sx;
double invSy = 1.0 / sy;

// Convert offset and dimensions
double tx = offsetX * invSx;      // in mm
double ty = offsetY * invSy;      // in mm
double wMm = widthPx * invSx;     // in mm
double hMm = heightPx * invSy;    // in mm
```

**Transform construction:**
```cpp
QString transform = QString("translate(%1 %2) rotate(%3) scale(%4 %5)")
    .arg(tx, ty, angleDeg, invSx, invSy);
```

### 4. **SVG Generation**

The importer constructs a temporary SVG with all paths:

```xml
<svg xmlns="http://www.w3.org/2000/svg" 
     width="100" height="100" 
     data-laserapp-layers="Layer1|#00ff00|engrave|fill|0|100|50|1;Layer2|#0000ff|engrave|fill|0|100|100|1">
  <path d="M10,10 L20,20..." 
        data-laserapp-layer="Layer1" 
        data-laserapp-layer-color="#00ff00" 
        stroke="#00ff00" 
        transform="translate(10 10) scale(1 1)"/>
</svg>
```

### 5. **SVG Re-parsing**

The generated SVG is re-parsed using LaserApp's standard structured SVG parser to ensure consistency:

```cpp
ParseResult parsed = tryParseStructuredSvg(svg.toUtf8(), StructuredSvgMode::BestEffortEditable);
```

### 6. **Document Normalization**

- Bounds are normalized to positive space (no negative coordinates)
- Layer colors are assigned from XCS metadata
- Final document dimensions are calculated from shape bounds

## Current Limitations

| Limitation | Details |
|-----------|---------|
| **PATH only** | Only vector PATH displays are imported. Other geometry types (RECT, TEXT, IMAGE) are skipped. |
| **No raster images** | Embedded images in XCS are not extracted. |
| **No material/process parameters** | Machine settings and processing parameters in `device.data` are ignored. |
| **Simple transforms** | Complex grouped objects or nested transforms may not preserve perfectly. |
| **No fill support** | Only stroke geometry is imported (fill data is discarded). |

## Using XCS Files in LaserApp

### Opening a File

**Via Menu:**
- Click **File → Open** (or drag-and-drop)
- Select a `.xcs` file
- Click **Open**

**File Dialog Filter:**
- The file dialog now supports `.xcs` files
- Example filter: `"SVG / Images / LightBurn (*.svg *.png *.jpg *.jpeg *.bmp *.lbrn *.lbrn2)"`
- *(Note: XCS currently requires manual addition to openFile() filter)*

### Import Pipeline

1. **Open** → File dialog
2. **Detect** → Extension is `.xcs`
3. **Read** → Load file into memory as JSON
4. **Parse** → Extract layer and display data
5. **Convert** → Generate intermediate SVG with transforms
6. **Reparse** → Parse as structured SVG
7. **Normalize** → Adjust bounds and finalize
8. **Display** → Show in editor with layers intact

### Example Test File

Your `test.xcs` contains:
- **1 Canvas** with one display layer (cyan `#00befe`)
- **1 Rectangle** (RECT type, 18.56 × 22.18 px)
- **Position**: (225.7, 89.4)
- **Properties**: Stroke-only, 1px black stroke

**Expected import result:**
- Single rectangle shape at approximately (225.7, 89.4) mm
- In a layer named "Cyan" or "{Cyan}"
- Stroke-only (no fill)

## Integration Points in LaserApp

### Header File (`xcs_import.h`)
```cpp
namespace laserapp {
    ParseResult tryParseXcsProjectJson(
        const QByteArray &jsonUtf8,
        const QString &baseDir,
        const GcodeSettings &defaults
    );
}
```

### Main File (`main.cpp`)
```cpp
#include "xcs_import.h"
```

### UI Integration (`mainwindow_05.inl` - openFilePath)

To enable XCS in the Open dialog, modify the file filter:

```cpp
const QString path = QFileDialog::getOpenFileName(
    this,
    "Open File",
    QString(),
    "SVG / Images / LightBurn / XCS (*.svg *.png *.jpg *.jpeg *.bmp *.lbrn *.lbrn2 *.xcs);;XCS Files (*.xcs);;LightBurn Files (*.lbrn *.lbrn2);;SVG Files (*.svg);;Image Files (*.png *.jpg *.jpeg *.bmp);;All Files (*.*)");
```

Then add XCS handling alongside LightBurn:

```cpp
const bool isXcs = (ext == "xcs");

// ... existing LightBurn block ...

if (isXcs) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(path));
        return false;
    }
    const QByteArray bytes = file.readAll();
    const QString baseDir = QFileInfo(path).absoluteDir().absolutePath();
    auto parsed = laserapp::tryParseXcsProjectJson(bytes, baseDir, lastGcodeSettings_);
    
    if (!parsed.doc.has_value()) {
        QMessageBox::critical(this, "Import Failed", 
            parsed.reason.isEmpty() ? "Failed to import XCS project." : parsed.reason);
        return false;
    }

    laserapp::SvgDocument doc = *parsed.doc;
    const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open XCS");
    const QString svgText = laserapp::documentToSvg(doc);
    editor_->blockSignals(true);
    editor_->setPlainText(svgText);
    editor_->blockSignals(false);

    // Import-only: don't bind Save() to overwrite the XCS file
    currentPath_.clear();
    setDirty(true);
    promptFitOnNextPreview_ = true;
    refreshPreview();
    statusBar()->showMessage(QString("Imported %1%2")
        .arg(QFileInfo(path).fileName())
        .arg(scaled ? " (scaled)" : ""),
        4000);
    return true;
}
```

### Command-Line Tool (`sanity_export.cpp`)

XCS files are also supported in the command-line export utility:

```cpp
if (ext == "xcs") {
    laserapp::GcodeSettings defaults;
    defaults.machineType = laserapp::MachineType::GrblLaser;
    parsed = laserapp::tryParseXcsProjectJson(bytes, 
        QFileInfo(inputPath).absoluteDir().absolutePath(), 
        defaults);
}
```

## Troubleshooting

### Issue: "Not a JSON XCS project"
- **Cause**: File is not valid JSON or doesn't start with `{` or `[`
- **Solution**: Verify file is a valid xTool export (not corrupted)

### Issue: "XCS JSON missing 'canvas' array"
- **Cause**: Different XCS version or format
- **Solution**: Check if file structure matches specification

### Issue: "No supported geometry found in XCS"
- **Cause**: No PATH displays or all displays are non-vector types
- **Solution**: XCS import only supports vector paths; raster content will be skipped

### Issue: Shape appears at wrong position/scale
- **Cause**: Scale factor interpretation differs from file
- **Solution**: Manual scaling can be done via "Scale to fit workspace" or edit coordinates

### Issue: Layers not recognized
- **Cause**: Layer color codes don't match layer definitions
- **Solution**: Unmatched layers get fallback names; check XCS layerData

## Advanced: XCS File Structure Analysis

### Layer Data
```json
"layerData": {
  "#00befe": {
    "name": "{Cyan}",      // Layer display name
    "order": 1,            // Sort order
    "visible": true        // Visibility in xCS (ignored on import)
  }
}
```

### Display Types

| Type | Supported | Notes |
|------|-----------|-------|
| `PATH` | ✅ Yes | Vector paths - primary import type |
| `RECT` | ❌ No | Could be added (convert to path) |
| `CIRCLE` | ❌ No | Could be added (convert to path) |
| `TEXT` | ❌ No | Would require font handling |
| `IMAGE` | ❌ No | Embedded raster not extracted |

### Transform Components

XCS transforms can include:
- **x, y**: Position offsets in pixels
- **angle**: Rotation in degrees
- **scale**: {x, y} pixel scale factors
- **width, height**: Bounding box in pixels

All are converted to SVG `transform` attributes with proper unit conversion.

## Next Steps for Enhancement

1. **Add RECT/CIRCLE support**: Convert geometric primitives to paths
2. **Image extraction**: Export embedded image data and create references
3. **Process parameters**: Extract xTool machine settings and map to LaserApp profiles
4. **Layer operations**: Preserve per-layer cutting/engraving parameters
5. **Color mapping**: Map xTool material presets to LaserApp layer settings

---

## Files Involved

- **Header**: `xcs_import.h` (13 lines)
- **Implementation**: `xcs_import.cpp` (389 lines)
- **Integration point**: `mainwindow_05.inl` (openFilePath function)
- **Command-line**: `sanity_export.cpp` (utility program)
- **CMakeLists**: Includes xcs_import.cpp in build

## Summary

XCS files are fully parseable by LaserApp's JSON-based importer. The current implementation handles **vector geometry** well and converts it to editable SVG. For best results, export simple vector designs from xTool Creative Space and import them into LaserApp for laser engraving workflow customization.
