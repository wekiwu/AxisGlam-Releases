# Comprehensive Testing Guide

## Overview
This guide provides systematic testing procedures to ensure LaserApp quality across all features.

---

## 1. Unit Testing

### Existing Test Suites
- **GRBL Controller Tests**: `tools/grbl_controller_tests.cpp`
- **G-code Parser Tests**: `tools/gcode_parser_tests.cpp`

### Running Tests
```bash
cd build
Release\LaserApp.exe --run-tests
# Or manually from Build directory:
.\LaserApp.exe --test
```

### Test Coverage Goals
- [ ] Geometry helpers (signed area, intersections)
- [ ] SVG parsing (structured document creation)
- [ ] G-code export (coordinate conversion)
- [ ] Import filters (XCS, DXF, LightBurn)
- [ ] Mesh slicing (3D→2D conversion)

### Sample Test Template
```cpp
#include <QtTest/QtTest>
#include "geometry_helpers.h"

class GeometryHelpersTest : public QObject {
    Q_OBJECT
private slots:
    void testPointInPolygon() {
        QVector<QPointF> triangle = {{0,0}, {10,0}, {5,10}};
        QVERIFY(pointInPolygon({5, 5}, triangle));
        QVERIFY(!pointInPolygon({15, 15}, triangle));
    }
    
    void testLineIntersection() {
        QPointF p1(0, 0), p2(10, 10);
        QPointF p3(0, 10), p4(10, 0);
        QPointF result;
        QVERIFY(lineSegmentsIntersect(p1, p2, p3, p4, result));
        QVERIFY(qFuzzyCompare(result.x(), 5.0));
        QVERIFY(qFuzzyCompare(result.y(), 5.0));
    }
};
```

---

## 2. Integration Testing

### File I/O Chain
```
Test Scenario: Round-trip SVG → Operations → G-code

1. Create design in LaserApp
   ✓ Draw rectangle (100×200 mm)
   ✓ Add circle (50mm diameter)
   ✓ Add text ("TEST")

2. Add cuts/operations
   ✓ Rectangle: Cut operation (50% power, 100 mm/min)
   ✓ Circle: Fill operation (cross-hatch, 2mm spacing)
   ✓ Text: Engrave operation (variable power)

3. Save project
   ✓ File → Save As (project.laser)
   ✓ Verify file created and not empty
   ✓ Reopen project
   ✓ Verify objects and operations preserved

4. Export G-code
   ✓ File → Export G-code
   ✓ Verify G-code contains all paths
   ✓ Manual inspection of generated commands

5. Send to virtual machine
   ✓ Machine → Connect to GRBL (use test server)
   ✓ Machine → Send G-code
   ✓ Verify correct sequence sent
```

### Import Format Tests
```
For each import format (XCS, DXF, LightBurn):

1. Import test file
   ✓ File → Import [Format]
   ✓ Select test file
   ✓ Verify "Successfully imported" message

2. Verify geometry
   ✓ Objects appear on canvas
   ✓ Correct count of shapes
   ✓ Dimensions approximately correct
   ✓ No objects off-screen

3. Verify properties
   ✓ Stroke colors preserved (where applicable)
   ✓ Layer organization imported
   ✓ Text preserved (if text-bearing format)

4. Export and compare
   ✓ Export to SVG
   ✓ Open in Inkscape or browser
   ✓ Visual comparison with original
```

---

## 3. User Acceptance Testing (UAT)

### Scenario 1: Create Engraved Wood Sign
**Goal**: Verify complete workflow from design to output

```
Setup: GRBL laser, 300×200mm bed

Steps:
1. ✓ File → New
2. ✓ Resize document to 300×200mm
3. ✓ Edit → Resize Document
4. ✓ Draw rectangle 280×180mm (border)
5. ✓ Add stroke (no fill), 1mm width
6. ✓ Import image: logo.png
7. ✓ Position logo in center
8. ✓ Edit → Trace Image → Select high detail
9. ✓ Add text "CUSTOM DESIGN"
10. ✓ Center text below image
11. ✓ Select rectangle: Cut operation, 50% power
12. ✓ Select logo: Engrave operation, 30% power
13. ✓ Select text: Fill operation, 40% power, 2mm spacing
14. ✓ View → Preview Job
15. ✓ Verify all elements visible
16. ✓ File → Export G-code
17. ✓ Machine → Connect
18. ✓ Machine → Send G-code
19. ✓ Monitor in console
20. ✓ Verify output looks correct
```

### Scenario 2: Complex Geometry Operations
**Goal**: Verify advanced editing features

```
Steps:
1. ✓ Create 3 circles arranged horizontally
2. ✓ Select all: Align → Align Bottom
3. ✓ Select all: Distribute → Distribute Horizontally
4. ✓ Select first two circles: Boolean → Union
5. ✓ Select result + third circle: Boolean → Subtract
6. ✓ Result should be crescent shape
7. ✓ Undo twice: Should restore 3 circles
8. ✓ Redo: Should return to crescent
```

### Scenario 3: 3D Model Slicing
**Goal**: Verify STL/OBJ import and slicing

```
Setup: Sample STL file (sphere or cube)

Steps:
1. ✓ File → Import → STL/OBJ
2. ✓ Select test.stl
3. ✓ Dialog appears for slicing options
4. ✓ Set layer thickness: 2mm
5. ✓ Click "Slice"
6. ✓ Progress dialog appears
7. ✓ Multiple layers added
8. ✓ Each layer contains circular paths
9. ✓ Verify layer order makes sense
10. ✓ Export each layer to G-code
```

---

## 4. Regression Testing

### Critical Path Tests (Run Before Each Release)
- [ ] File operations (New/Open/Save/Export)
- [ ] Basic drawing (Rectangle, Circle, Line, Pencil, Text)
- [ ] Selection (Single, multi, marquee, Shift+Click)
- [ ] Transform (Move, resize, rotate, flip)
- [ ] Boolean operations
- [ ] Import (at least one format: XCS or DXF)
- [ ] G-code export
- [ ] GRBL connection and send

### Must-Not-Regress
- [ ] Undo/Redo works for all edits
- [ ] No data loss on save
- [ ] No crashes when canceling dialogs
- [ ] No crashes when disconnecting machine
- [ ] Grid and snap functionality
- [ ] Layer operations

### 3D Sketch Undo/Redo Smoke Test
```
Goal: Verify snapshot-command undo for 3D sketch edits and coalescing behavior.

Setup:
1. Open a 3D Design tab.
2. Ensure Sketch panel is visible.

Test A — Coalesced drag
1. Add a sketch line on active plane.
2. Drag the same line endpoint several times within ~2 seconds.
3. Press Ctrl+Z once.
   ✓ Expected: endpoint returns to position before the drag burst (single undo step).
4. Press Ctrl+Y once.
   ✓ Expected: endpoint returns to final dragged position.

Test B — Separate operations
1. Edit line length in dock.
2. Wait >2 seconds.
3. Edit line angle in dock.
4. Press Ctrl+Z twice.
   ✓ Expected: first undo reverts angle edit, second undo reverts length edit.

Test C — Distinct entity guard
1. Move Sketch Point A.
2. Move Sketch Point B quickly.
3. Press Ctrl+Z twice.
   ✓ Expected: two distinct undo steps (no cross-entity merge).

Test D — Pending undo status preview
1. Add or edit a sketch entity from canvas or dock.
2. Watch the status bar immediately after the edit commits.
   ✓ Expected: a short message appears in the form `Next Undo: <label>`.
3. Press Ctrl+Z.
   ✓ Expected: the undone action matches the shown label.
```

---

## 5. Platform Testing

### Windows Compatibility Matrix
| Component | Win7 | Win10 | Win11 | Status |
|-----------|------|------|-------|--------|
| Launch | ? | ✓ | ✓ | Verify Win7 support |
| File I/O | ? | ✓ | ✓ | Test on Win7 |
| USB Serial | ? | ✓ | ✓ | Requires proper drivers |
| Display | ? | ✓ | ✓ | Test DPI scaling |

### Hardware Compatibility
- [ ] Laptop (Intel UHD graphics)
- [ ] Desktop (NVIDIA GPU)
- [ ] Ultra-wide display (5120×1440)
- [ ] 4K display (3840×2160)
- [ ] Touchscreen (if available)

---

## 6. Performance Testing

### Benchmarks
| Operation | Target | Actual | Status |
|-----------|--------|--------|--------|
| Load large SVG (1MB) | < 2s | — | ⏳ Measure |
| Export G-code (large) | < 5s | — | ⏳ Measure |
| Slice STL (100K tri) | < 2s | — | ⏳ Measure |
| Trace image (1MP) | < 3s | — | ⏳ Measure |
| Undo 50 operations | < 1s | — | ⏳ Measure |

### Memory Usage
- [ ] Startup memory: < 200MB
- [ ] Large file (10MB SVG): < 500MB peak
- [ ] Sustained operation: No memory leak over 1 hour

---

## 7. Edge Cases & Error Handling

### File Corruption Recovery
```
Test: Recover from corrupted project file

1. ✓ Create project with data
2. ✓ File → Save
3. ✓ Corrupt file (open in text editor, remove lines)
4. ✓ File → Open (attempt to load corrupted file)
5. ✓ Error message appears (not crash)
6. ✓ File → Recover (attempt recovery)
7. ✓ Verify partial data recovered if possible
```

### Resource Limits
```
Test: Behavior with excessive operations

1. ✓ Create 10,000 rectangles
2. ✓ Undo 10,000 times (should not crash)
3. ✓ Redo 10,000 times
4. ✓ Select all, copy, paste 5 times
5. ✓ Memory usage reasonable
```

### Invalid Input
```
Test: Handle malformed user input

1. ✓ Negative dimensions (should clamp to 0 or warn)
2. ✓ Text field: empty input (should use default)
3. ✓ File path: invalid characters (should warn)
4. ✓ Numeric overflow: 999999999999 (should truncate)
5. ✓ No crash in any scenario
```

---

## 8. Usability Testing

### Keyboard Navigation
- [ ] Tab through dialog controls (correct order)
- [ ] Enter activates default button
- [ ] Escape closes dialog without saving
- [ ] Alt+F opens File menu
- [ ] All shortcuts work as documented

### Mouse Interaction
- [ ] Right-click context menus appear
- [ ] Hover tooltips display after ~1s
- [ ] Double-click selects word (in text tool)
- [ ] Scroll wheel zooms correctly
- [ ] Middle mouse pans canvas

### Accessibility
- [ ] Tab order logical
- [ ] All buttons have keyboard access
- [ ] Color not only distinguishing feature
- [ ] Tooltips assist blind users (future: screen reader)

---

## 9. Documentation Testing

### Verify Documentation Accuracy
- [ ] Keyboard shortcuts listed in guide match actual shortcuts
- [ ] Menu paths correct (e.g., "Edit → Resize" exists)
- [ ] Feature descriptions match implementation
- [ ] No orphaned documentation (removed features)
- [ ] Screenshots up-to-date

### Test Code Examples
- [ ] All code samples compile
- [ ] Copy-paste examples work as-is
- [ ] No syntax errors in documentation

---

## 10. Post-Build Testing Checklist

Before shipping a release:

### Critical Tests (15 min)
- [ ] Launch application
- [ ] Create new file
- [ ] Draw basic shapes
- [ ] Add operations
- [ ] Export G-code
- [ ] Connect to GRBL (test mode)

### Standard Tests (30 min)
- [ ] File operations (New/Open/Save)
- [ ] All drawing tools
- [ ] Selection and transform
- [ ] One import format
- [ ] Boolean operations
- [ ] Grid and snap
- [ ] Undo/Redo

### Extended Tests (60 min)
- [ ] All import formats
- [ ] Image tracing
- [ ] 3D slicing
- [ ] Machine operations
- [ ] Edge cases
- [ ] Performance benchmarks

### Release Gate Criteria
✅ **PASS** = All critical + standard tests pass  
⚠️ **CAUTION** = Some extended tests fail (document as known)  
❌ **FAIL** = Any critical test fails (do not ship)

---

## 11. Bug Reporting Template

```
Title: [Component] Brief description

Environment:
- OS: Windows 10/11
- LaserApp Version: 2.0.1
- File: [attach if possible]

Steps to Reproduce:
1. [First step]
2. [Second step]
3. ...

Expected Behavior:
[What should happen]

Actual Behavior:
[What actually happened]

Screenshots:
[Attach if helpful]

Additional Info:
[Logs, error messages, etc.]
```

---

## 12. Test Data & Fixtures

### Sample Files Needed
- `test_simple.svg` - Basic shapes
- `test_complex.svg` - Hundreds of objects
- `test_image.png` - 1MP photo
- `test_sphere.stl` - Simple 3D mesh
- `test_geargen.laser` - Gear generator output
- `test_lightburn.lbrn` - LightBurn project
- `test_xcs.xcs` - xTool Creative Space file
- `test_dxf.dxf` - AutoCAD drawing

### Creating Test Data
See scripts in `samples/` directory:
```bash
# Generate test STL
python3 samples/generate_mesh.py sphere 100000 > test_sphere.stl

# Generate sample SVG with 10000 objects
python3 samples/generate_svg.py large 10000 > test_large.svg
```

---

## Continuous Integration

### GitHub Actions Workflow
```yaml
name: LaserApp Tests
on: [push, pull_request]

jobs:
  test:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v2
      - name: Build
        run: .\build_laserapp.bat Release
      - name: Unit Tests
        run: .\build\Release\LaserApp.exe --test
      - name: Integration Tests
        run: python3 .github/test_integration.py
```

---

**Last Updated**: February 2026  
**Next Review**: Before v2.1 release  
**Test Owner**: QA Team
