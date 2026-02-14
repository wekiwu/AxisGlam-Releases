# Progress Indicators & User Feedback Enhancement Guide

## Overview
This document outlines enhancements to provide visual feedback during long-running operations in LaserApp.

## Long-Running Operations Identified

### File I/O Operations (100-1000ms)
1. **Open/Import Files**
   - `loadMeshFromFile()` - STL/OBJ parsing
   - `tryParseXcsProjectJson()` - XCS import
   - `tryParseDxfAscii()` - DXF import
   - `tryParseLightBurnProjectXml()` - LightBurn import
   - Image loading/tracing

2. **Export Operations**
   - G-code generation from complex designs
   - SVG export with rasterization
   - Image tracing to vector

3. **Processing**
   - `sliceMeshTo2D()` - 3D mesh slicing
   - Image background removal
   - Boolean operations on large selections

### Implementation Strategy

#### 1. Status Bar Updates (Low Friction)
For operations < 500ms:
- Update status bar message
- Show operation name: "Importing XCS project..."
- Clear on completion: "Ready"

```cpp
// Example:
statusBar()->showMessage("Importing XCS project...");
QApplication::processEvents(); // Allow UI to update
auto result = tryParseXcsProjectJson(data, dir, settings);
statusBar()->showMessage("Ready", 2000); // Show for 2 sec then clear
```

#### 2. Progress Dialogs (Medium Feedback)
For operations 500ms-5s:
- Modal progress dialog with Cancel button
- Estimated time remaining (if available)
- Operation description
- Percentage or indeterminate progress

```cpp
QProgressDialog progress("Slicing 3D model...", "Cancel", 0, 100, this);
progress.setWindowModality(Qt::WindowModal);
progress.setValue(0);

for (int i = 0; i < totalSlices; ++i) {
    if (progress.wasCanceled()) break;
    // Process slice i
    progress.setValue(i * 100 / totalSlices);
    QApplication::processEvents();
}
```

#### 3. Background Tasks (Non-Blocking)
For operations that can't block UI:
- Use QtConcurrent or QThread
- Show indeterminate progress in toolbar
- "Loading..." spinner icon
- Allow user to continue work

#### 4. Tooltips for Toolbar Buttons
Standard tooltip format:
```
Button Name
Brief description (one line)
Keyboard: Shortcut (if available)
```

Example:
```cpp
openAction_->setToolTip("Open File\nLoad an existing SVG or design file\nKeyboard: Ctrl+O");
```

## Priority Implementation Order

### Phase 1 (High Impact, Low Effort)
1. ✅ Add status bar messages to imports
2. ✅ Add tooltips to File menu actions
3. ✅ Add tooltips to Edit toolbar
4. ✅ Add tooltips to View toolbar
5. ✅ Add tooltips to Tool palette

### Phase 2 (Medium Effort)
1. Progress dialog for mesh slicing
2. Progress dialog for large boolean operations
3. Progress dialog for image tracing
4. Cancellation support for QtConcurrent tasks

### Phase 3 (Polish)
1. Memory usage monitoring during large imports
2. Time estimates based on file size
3. Persistent "Recent Operations" log
4. Batch operation progress

## Existing Infrastructure

### Already Available
- `QProgressDialog` - Standard progress UI
- `statusBar()->showMessage()` - Status updates
- `QtConcurrent` - Background task execution
- `QThread` - Long-running operations
- `QTimer` - Progress updates

### Good Patterns in Codebase
- Callbacks for operation completion (`onSelectionTransformCommitted`)
- Error reporting via `ParseResult`
- Settings persistence via `QSettings`

## Testing Checklist

- [ ] Import large XCS file (> 100MB) - shows progress
- [ ] Slice complex STL - shows progress, can cancel
- [ ] Trace large raster image - shows progress
- [ ] Export large G-code - shows progress
- [ ] All tooltips display correctly
- [ ] No tooltip truncation on small screens
- [ ] Keyboard shortcuts shown in tooltips match actual shortcuts
- [ ] Status messages clear after operations complete
- [ ] Dark mode tooltips readable
