# MainWindow Refactoring Guide

## Current State (After Initial Cleanup)

### File Structure
- **main.cpp**: 97,515 lines
  - Lines 1-736: Includes, crash handler, helpers
  - Lines 737-93251: MainWindow class (inline, ~92,514 lines)
  - Lines 93252-93343: main() function (~91 lines) 
  - Lines 93252-97511: Additional MainWindow methods (~4,259 lines)
  - Line 97514: #include "main.moc"

### Completed Refactoring
✅ Removed all .inl files (5,531 lines)
✅ Extracted helper widgets to mainwindow_helper_widgets.h (93 lines)
✅ Extracted EasySet import to easyset_material_import.cpp/.h (284 lines)

## Remaining Work: Split MainWindow Class

### The Challenge
MainWindow is a **92,514-line class** defined entirely inline in main.cpp. To meet the "500-2000 lines per file" requirement, it must be split into **46-185 separate files**.

### Recommended Approach

#### Step 1: Create MainWindow Header
File: `mainwindow_class.h` (~8,000 lines estimated)

**Content:**
- Class declaration with forward declarations
- Public/protected/private sections
- All method declarations (no implementations)
- Member variable declarations (~3,000 lines starting around line 5572 in current main.cpp)
- Nested struct/class declarations (GrblJob, GrblSession, etc.)

**Key sections to preserve:**
```cpp
class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();  // Constructor declaration only
    ~MainWindow();
    
    // Method declarations
    void openFile();
    void saveFile();
    // ... ~500+ method declarations
    
protected:
    void keyPressEvent(QKeyEvent *event) override;
    // ... other Qt overrides
    
private:
    // Friend declarations
    // Helper structs
    // Member variables (~3,000 lines)
    // Private method declarations
};
```

#### Step 2: Split Constructor
File: `mainwindow_constructor.cpp` (1,500-2,000 lines)

Extract MainWindow constructor body (currently ~4,000 lines inline). This initializes:
- UI components (preview_, editor_, status labels)
- Callbacks and signal connections
- Settings loading
- Dock widgets
- Tool compartments
- Menu bar
- Auto-save setup

**May need to split further into:**
- `mainwindow_constructor_ui.cpp` - UI initialization
- `mainwindow_constructor_signals.cpp` - Signal/slot connections

#### Step 3: Split Methods by Functional Area

**File I/O & Project Management** (`mainwindow_file_ops.cpp`, 1,500-2,000 lines):
- openFile(), saveFile(), saveAs()
- openRecentFile(), addToRecentFiles()
- newDocument(), closeDocument()
- Project serialization methods
- Auto-save methods

**Machine Control** (`mainwindow_machine_control.cpp`, 1,500-2,000 lines):
- connectGrblController()
- applyMachinePreset()
- selectMachineType()
- Machine discovery methods
- Controller communication

**GRBL Queue Management** (`mainwindow_grbl_queue.cpp`, 1,500-2,000 lines):
- enqueueCurrentDocumentAsGrblJob()
- startNextGrblJobIfAny()
- updateGrblQueueUi()
- pauseGrblQueue(), resumeGrblQueue()
- cancelActiveGrblJob()

**UI Creation - Toolbars** (`mainwindow_ui_toolbars.cpp`, 1,500-2,000 lines):
- createToolBar()
- createFileToolBar()
- createEditToolBar()
- createDrawingToolBar()
- setupMenuBar()

**UI Creation - Docks** (`mainwindow_ui_docks.cpp`, 1,500-2,000 lines):
- createGrblDock()
- createLayersDock()
- createPropertiesDock()
- Compartment creation methods

**Drawing Tools** (`mainwindow_drawing.cpp`, 1,500-2,000 lines):
- addShape() methods (rectangle, circle, line, etc.)
- Drawing tool event handlers
- Pencil tool implementation

**Selection & Transform** (`mainwindow_selection.cpp`, 1,500-2,000 lines):
- selectAll(), deselectAll()
- copySelectionToClipboard()
- pasteFromClipboard()
- commitSelectionTransform()
- groupSelection(), ungroupSelection()

**Alignment & Arrangement** (`mainwindow_alignment.cpp`, 1,000-1,500 lines):
- alignSelection() (left, right, top, bottom, center)
- distributeSelection() (horizontal, vertical)
- autoArrangeSelection()
- centerTwoSelected()

**Boolean Operations** (`mainwindow_boolean.cpp`, 1,000-1,500 lines):
- doBoolean() (union, subtract, intersect, xor)
- updateBooleanPreview()
- updateBooleanPanelVisibility()

**Image Processing** (`mainwindow_image_processing.cpp`, 1,500-2,000 lines):
- importImageAtPath()
- traceSelectedImage()
- cropSelectedImage()
- maskSelectedImageWithSelection()

**AI Tools** (`mainwindow_ai_tools.cpp`, 1,500-2,000 lines):
- aiRemoveBackgroundFromSelectedImage()
- aiUpscaleSelectedImage2x()
- AI tool panel management
- AI model integration

**G-code Generation** (`mainwindow_gcode_generation.cpp`, 2,000 lines):
- generateGcode()
- G-code settings management
- Layer-to-gcode conversion
- Optimization passes

**G-code Preview** (`mainwindow_gcode_preview.cpp`, 1,500-2,000 lines):
- showProcessScreen()
- G-code preview rendering
- Toolpath visualization
- Estimation display

**Layer Management** (`mainwindow_layers.cpp`, 1,500-2,000 lines):
- selectAllShapesInLayer()
- showLayerPropertiesDialog()
- syncLayerToolbarFromDoc()
- Layer reordering methods

**Material Library** (`mainwindow_materials.cpp`, 1,000-1,500 lines):
- Material preset management
- Material library UI
- EasySet integration

**Generators - QR/Barcode** (`mainwindow_generators_codes.cpp`, 1,500-2,000 lines):
- generateQrCode()
- generateBarcode()

**Generators - Gears** (`mainwindow_generators_gears.cpp`, 1,000-1,500 lines):
- Gear generator integration
- Gear animator dialog

**Generators - Shapes** (`mainwindow_generators_shapes.cpp`, 1,000-1,500 lines):
- Box generator
- Living hinge
- Material test patterns

**Machine Wizards** (`mainwindow_machine_wizards.cpp`, 1,500-2,000 lines):
- showRotarySetupWizard()
- showGrblSettingsViewer()
- showFirmwareUpdateDialog()
- Camera calibration wizard

**Event Handlers** (`mainwindow_events.cpp`, 500-1,000 lines):
- keyPressEvent()
- closeEvent()
- resizeEvent()
- Event filters

**Utility Methods** (`mainwindow_utils.cpp`, 1,000-1,500 lines):
- Helper methods
- Coordinate conversions
- Bounds calculations
- Status bar updates

### Step 4: Update Build System

**LaserApp.pro additions:**
```qmake
SOURCES += \
    mainwindow_constructor.cpp \
    mainwindow_file_ops.cpp \
    mainwindow_machine_control.cpp \
    mainwindow_grbl_queue.cpp \
    mainwindow_ui_toolbars.cpp \
    mainwindow_ui_docks.cpp \
    mainwindow_drawing.cpp \
    mainwindow_selection.cpp \
    mainwindow_alignment.cpp \
    mainwindow_boolean.cpp \
    mainwindow_image_processing.cpp \
    mainwindow_ai_tools.cpp \
    mainwindow_gcode_generation.cpp \
    mainwindow_gcode_preview.cpp \
    mainwindow_layers.cpp \
    mainwindow_materials.cpp \
    mainwindow_generators_codes.cpp \
    mainwindow_generators_gears.cpp \
    mainwindow_generators_shapes.cpp \
    mainwindow_machine_wizards.cpp \
    mainwindow_events.cpp \
    mainwindow_utils.cpp

HEADERS += \
    mainwindow_class.h
```

## Implementation Strategy

### Incremental Approach (Recommended)

1. **Phase 1: Extract header only**
   - Create mainwindow_class.h with all declarations
   - Update main.cpp to include header
   - Move class definition opening brace outside namespace
   - Test compilation

2. **Phase 2: Extract one module at a time**
   - Start with smallest/simplest: Event handlers (~500 lines)
   - Create .cpp file with extracted methods
   - Include mainwindow_class.h in .cpp
   - Add to build system
   - Compile and test
   - Commit

3. **Phase 3: Repeat for each module**
   - Extract next module (use functional grouping above)
   - Test after each extraction
   - Keep commits small and focused

4. **Phase 4: Extract constructor last**
   - Constructor is complex and touches everything
   - Should be last to avoid breaking dependencies

### Testing Strategy

After each extraction:
1. Compile the application
2. Run the application
3. Test the extracted functionality
4. Verify no regressions in other areas
5. Check for compilation warnings

### Common Pitfalls

1. **Q_OBJECT macro**: Ensure it's in the header, not implementation files
2. **Friend declarations**: Must be in class declaration
3. **Static members**: Declare in header, define in one .cpp file
4. **Nested types**: Keep in header where they're declared
5. **Template methods**: Must remain in header (can't be in .cpp)
6. **Inline hints**: Remove 'inline' keyword when moving to .cpp

## Tools to Help

### Script to Count Lines by Method
```bash
# Find all methods and their line ranges
awk '/^[[:space:]]*void MainWindow::/ {start=NR} /^}$/ && start {print start"-"NR" ("NR-start" lines)"; start=0}' main.cpp
```

### Script to Extract Method
```bash
# Extract lines X to Y from main.cpp
sed -n 'X,Yp' main.cpp > extracted_method.txt
```

### Validation Script
```bash
# Check that mainwindow_class.h is valid
# (compile just the header as a sanity check)
g++ -std=c++17 -fsyntax-only -I/path/to/qt/include mainwindow_class.h
```

## Estimated Timeline

- **Phase 1 (Header extraction)**: 2-3 days
- **Phase 2 (Per module extraction)**: 1-2 days per module × 20-25 modules = 4-8 weeks
- **Phase 3 (Constructor)**: 3-5 days
- **Phase 4 (Final testing)**: 1 week
- **Total**: 6-10 weeks for complete refactoring

## Success Criteria

✅ All files are 500-2000 lines
✅ Application compiles without warnings
✅ All features work as before
✅ No regressions in testing
✅ Code is more maintainable and modular
