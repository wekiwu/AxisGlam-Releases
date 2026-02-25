# Function Extraction Report

> **OBSOLETE** — All functions listed below have been found, extracted, and implemented.
> This file is retained for historical reference only.

## Functions Found and Located in main.cpp

### Material Functions (→ mainwindow_docks_materials.cpp)
1. **isMat erialibraryPath** (line 25674) - static function
2. **applyLibraryMaterialSelection** (line 25996)
3. **importPbrFromFolder** (line 26018)
4. **importPbrFromZip** (line 26040)
5. **editMaterialDialog** (line 60166) - static function

### Layer Functions (→ mainwindow_docks_layers.cpp)
6. **autoAssignLayerOpsFromShapes** (line 27875)

### Document/Variable Text Functions (→ mainwindow_document.cpp)
7. **resolveVariableTextForExport** (line 17715)

### Status/UI Functions (→ mainwindow_status.cpp)
8. **updateCursorStatus** (line 56125)

### Generator Functions (→ mainwindow_generators.cpp)
9. **generateQrMatrix** (line 93401) - static function (free function, not member)

### G-code/Settings Functions (→ mainwindow_document.cpp)
10. **promptGcodeSettings** (line 14676)

### 3D Preview Functions (→ mainwindow_preview.cpp or create new file)
11. **setWorkpieceFromSelection** (line 26310)

### Icon Helper Functions (Already delegate to icons_helpers.cpp)
- **makeAlignIcon** (line 8284) - delegates to icons_helpers
- **makeArrangeIcon** (line 8416) - delegates to icons_helpers
- **makeFlipIcon** (line 8406) - delegates to icons_helpers
- **makeBooleanIcon** (line 11332) - delegates to icons_helpers

## Functions NOT Found (Likely Not Implemented Yet - Need to Create)

These are declared in mainwindow.h but appear to not be implemented anywhere:

1. **padSerialValue** - Need to create implementation
2. **parseCsvLine** - Need to create implementation
3. **computeLayerReorderTargetIndex** - Need to create implementation
4. **tryParseViewBoxRect** - Need to create implementation
5. **easySetPreferredDeviceModeCode** - Need to create implementation
6. **createSliderSpinBox** - Need to create implementation
7. **threadSafeDeleteLater** - Need to create implementation

## Extraction Plan

1. Extract all found functions from main.cpp
2. Add MainWindow:: qualifier to each
3. Place in appropriate files
4. Create implementations for missing functions from their usage patterns
