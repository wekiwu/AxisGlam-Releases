# Dark Mode Testing & Implementation Guide

## Current Status

LaserApp supports dark mode through Qt's native palette system. The application respects Windows system theme preferences and dynamically adapts colors for readability.

### What's Already Working
- ✅ SVG canvas background adapts to theme
- ✅ UI text colors adjust for contrast
- ✅ Grid color (light blue) visible in both themes
- ✅ XCS importer uses system palette for layer colors
- ✅ Icon theming through Qt's standard icon engine
- ✅ Menu/toolbar text readable in both themes

---

## Dark Mode Components Checklist

### Canvas & Drawing
- [x] SVG view background color (dark in dark mode)
- [x] Grid display (light blue grid on dark background)
- [x] Selection overlay (should be visible)
- [x] Transform handles (visible on selection)
- [x] Cursor feedback (current tool indicator)
- [x] Path order numbers (readable)
- [x] Kerf preview (stroke color visible)
- [ ] **To Verify**: Measure tool text visibility
- [ ] **To Verify**: Node editing points contrast

### UI Elements
- [x] Menu bars
- [x] Toolbars  
- [x] Panels (Layers, Properties, Cuts/Operations)
- [x] Buttons and checkboxes
- [ ] **To Verify**: Text input fields contrast
- [ ] **To Verify**: Dialog backgrounds
- [ ] **To Verify**: Status bar text

### Dialogs
- [ ] File Open/Save (system native)
- [ ] Properties panels text readability
- [ ] Number input fields
- [ ] Dropdowns and spinboxes
- [ ] Import/Export dialogs

### Visualization Overlays
- [x] Grid (light color on dark)
- [x] Guide lines (should be visible)
- [ ] **To Verify**: Import debug overlays (suppress rects)
- [ ] **To Verify**: Job bounds overlay rect
- [ ] **To Verify**: Camera overlay

### Icons & Graphics
- [x] Standard Qt icons (auto-themed)
- [ ] **To Verify**: Custom toolbar icons (gear, measure, etc.)
- [ ] **To Verify**: Flag/alert icons in console
- [ ] **To Verify**: Warnings/errors in dialogs

---

## Testing Procedure

### Setup
1. **Enable Dark Mode (Windows 10/11)**:
   - Settings → Personalization → Colors
   - Choose "Dark" color mode
   - Restart LaserApp (or toggle in real-time if implemented)

2. **Alternative: Qt Stylesheet Override**
   ```cpp
   // Add to MainWindow constructor if needed:
   QApplication::setStyle(QStyleFactory::create("Fusion"));
   QPalette darkPalette;
   darkPalette.setColor(QPalette::Window, QColor(53, 53, 53));
   darkPalette.setColor(QPalette::WindowText, Qt::white);
   // ... configure all palette colors
   QApplication::setPalette(darkPalette);
   ```

### Test Cases

#### 1. Canvas Readability
- [ ] Grid visible (light blue on dark background)
- [ ] Black/dark paths visible (should invert or highlight)
- [ ] White/light paths visible (should show against dark background)
- [ ] Selection highlight clear (bright color on dark background)
- [ ] Measure tool text readable

**Testing**: Draw rectangle, circle, line in each color; zoom in/out

#### 2. UI Panels
- [ ] Layers panel text readable
- [ ] Properties panel inputs visible
- [ ] Operations table readable
- [ ] Checkboxes and toggles work
- [ ] Sliders have visible thumb

**Testing**: Select object, verify all panels update legibly

#### 3. Dialogs
- [ ] Open file dialog readable
- [ ] Save dialog readable
- [ ] Import dialogs (XCS, DXF, etc.) readable
- [ ] Resize/Rotate dialogs numbers visible
- [ ] Error messages visible

**Testing**: File → Open, File → Import, Edit → Resize Selection

#### 4. Machine Console
- [ ] Status messages readable
- [ ] Command history visible
- [ ] Error output distinguishable from normal output
- [ ] Input line editable

**Testing**: Machine → Connect, send test command

#### 5. Toolbar & Menus
- [ ] All toolbar icons visible
- [ ] Hover tooltips readable
- [ ] Menu items text clear
- [ ] Keyboard shortcut hints visible

**Testing**: Hover over toolbar buttons, open Edit menu

#### 6. Edge Cases
- [ ] Import file with hardcoded colors
- [ ] Text on colored background
- [ ] Gradient fills display
- [ ] Image overlay visible
- [ ] Print preview readable

**Testing**: Import sample file, apply various operations

---

## Known Issues & Workarounds

### Issue: Path color not visible on canvas in dark mode
**Status**: Monitoring  
**Workaround**: Import paths with explicit stroke color  
**Fix**: Auto-invert path colors for visibility (future)

### Issue: Image preview too dark
**Status**: Expected behavior  
**Workaround**: Adjust image gamma in external editor  
**Fix**: Brightness adjustment slider in Properties (future)

### Issue: Text on dark background hard to read
**Status**: Known limitation  
**Workaround**: Use Select tool to read text properties  
**Fix**: Implement text background highlight (future)

---

## Implementation Details

### Color Palette Setup
```cpp
// Current: Use Qt's standard palette
QGuiApplication::palette().color(QPalette::Text)      // Foreground
QGuiApplication::palette().color(QPalette::Base)      // Input background
QGuiApplication::palette().color(QPalette::Window)    // Panel background

// Grid color (hardcoded but visible in both):
QColor(0, 200, 220)  // Light cyan - visible on both dark & light

// Selection color (bright for visibility):
QColor(255, 0, 255)  // Bright magenta - visible in all contexts
```

### SVG Canvas Background
```cpp
// In SvgView::drawBackground():
QColor bgColor = palette().color(QPalette::Base);  // Auto-adjusts
painter->fillRect(rect, bgColor);
```

### Adapting Colors Dynamically
```cpp
// For imported colors (XCS, LightBurn, etc.):
if (importedColor.isValid() && isSystemDarkMode()) {
    // Increase brightness if too dark
    if (importedColor.lightness() < 30) {
        importedColor = importedColor.lighter(150);
    }
}
```

---

## Future Enhancements

### Phase 1 (Quick Wins)
- [ ] High-contrast mode detection (Windows Accessibility settings)
- [ ] Theme auto-switch with system (real-time)
- [ ] Hardcoded color warnings during import

### Phase 2 (Polish)
- [ ] Per-panel theme override (e.g., always light canvas)
- [ ] Color contrast checker for imported designs
- [ ] Accessibility report (WCAG AA compliance)
- [ ] Theme selector: Light / Dark / System (Preferences)

### Phase 3 (Advanced)
- [ ] User-defined color schemes
- [ ] Custom palette editor
- [ ] Per-shape theme override
- [ ] Print optimization (separate print theme)

---

## Testing Environment

| Component | Windows 10 | Windows 11 | Notes |
|-----------|-----------|-----------|-------|
| Light Mode | ✓ | ✓ | Default theme |
| Dark Mode | ✓ | ✓ | Full system dark mode |
| High Contrast | ? | ? | Accessibility mode |
| Large Fonts (125%) | ? | ? | DPI scaling |
| High DPI (4K) | ? | ? | Rendering quality |

**Test Status Legend**: ✓ (Tested, Works) | ? (Untested) | ✗ (Fails, Needs Fix)

---

## Reporting Theme Issues

When reporting dark mode bugs, include:
1. Windows version (10/11) and build number
2. Theme setting (Light/Dark/Custom)
3. DPI scaling percentage
4. Screenshots showing issue
5. Steps to reproduce

Example:
```
Windows 11 (Build 22621)
Theme: Dark Mode
Scaling: 125% (High DPI)
Issue: Grid color invisible in dark canvas

Steps:
1. Enable Windows Dark Mode
2. Open LaserApp
3. Create new drawing
4. Observe grid

Expected: Light grid lines visible
Actual: Grid invisible or too faint
```

---

## Testing Checklist (Comprehensive)

- [ ] All UI text readable in light mode
- [ ] All UI text readable in dark mode
- [ ] Canvas operations visible in both themes
- [ ] All dialogs function in both themes
- [ ] Import/export works with both themes
- [ ] Machine console readable in both themes
- [ ] Error messages visible in both themes
- [ ] No white text on light background (light mode)
- [ ] No black text on dark background (dark mode)
- [ ] Grid and guides always visible
- [ ] Selection highlight always visible
- [ ] Hover effects clear in both themes
- [ ] Disabled buttons distinguishable

---

**Last Updated**: February 2026  
**Responsible**: UI/Theme Team  
**Frequency**: Test before each release
