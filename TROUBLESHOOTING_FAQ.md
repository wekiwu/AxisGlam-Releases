# LaserApp Troubleshooting FAQ

## Installation & Setup

### Q: LaserApp won't start / crashes on launch
**A:**
1. Ensure Windows 7 or later (64-bit)
2. Try running as Administrator: Right-click executable → Run as Administrator
3. Check for missing dependencies: If error mentions "msvc*.dll", install [Visual C++ Redistributable](https://support.microsoft.com/help/2977003)
4. Clear settings and try fresh install:
   ```
   Delete: C:\Users\[YourUser]\AppData\Local\LaserApp
   Delete: C:\Users\[YourUser]\AppData\Roaming\LaserApp
   ```

### Q: Missing USB serial driver for laser cutter
**A:**
1. Determine your device's chipset (typically CH340, FT232, PL2303, or FTDI)
2. Download driver from manufacturer's website
3. Install driver, then restart computer
4. Check Device Manager (Windows) for "COM" port appearing
5. Retry connection in LaserApp

### Q: Screen DPI scaling causes tiny text
**A:**
- Right-click LaserApp.exe → Properties → Compatibility tab
- Check "Disable fullscreen optimizations"
- Set DPI scaling to 100% or use Windows scaling

---

## File Operations

### Q: Can't open SVG file / "Unknown file format"
**A:**
1. Verify file isn't corrupted: Try opening in Inkscape or browser
2. If importing from LightBurn/xTool: Use File → Import [Format], not Open
3. Check file extension (must be lowercase `.svg`, `.xcs`, `.lbrn`, `.dxf`)
4. For `.lbrn2` (LightBurn 2): It's a ZIP archive
   - Extract with 7-Zip or WinRAR
   - Find `.lbrn` file inside
   - Import the `.lbrn` file

### Q: "Imported file has no visible content"
**A:**
1. Objects may be off-screen: Edit → Select All (Ctrl+A), then View → Fit to View (Ctrl+Shift+F)
2. Objects may be white on white: Select all, then set stroke color (Properties panel)
3. File may use gradients/patterns: Not fully supported; some info may be lost
4. **Solution**: Convert to simpler format in original software first

### Q: File save fails / "Permission denied"
**A:**
1. Check file isn't read-only: Right-click file → Properties, uncheck Read-only
2. Ensure folder is writable: Try saving to Documents instead
3. Disable antivirus temporarily: Some AV blocks file writes
4. Try Save As to different location
5. Restart LaserApp

### Q: Autosave consuming too much disk space
**A:**
1. Autosave directory: `C:\Users\[YourUser]\AppData\Roaming\LaserApp`
2. Safe to delete: Close LaserApp, manually delete `autosave` folder
3. To disable: File → Preferences (future) - not in current version

---

## Editing & Design

### Q: Object won't move / appears frozen
**A:**
1. Press Escape to deselect and clear any active tools
2. Ensure Select tool (S) is active, not another tool
3. Try: Click object → hold mouse → drag to new position
4. If still stuck, undo (Ctrl+Z) last action

### Q: Text characters show as boxes or ?
**A:**
1. Font not installed: Replace with standard font (Arial, Courier, Times New Roman)
2. Non-ASCII characters: Ensure text encoding is UTF-8
3. Try changing font in Properties panel

### Q: "Cannot perform boolean operation" error
**A:**
1. At least 2 objects must be selected: Click first shape, Shift+Click second
2. Objects must be closed paths (not open lines)
3. Try: Edit → Select All, then Boolean operation
4. If still fails: Shapes may be too complex or overlapping oddly; try simpler shapes first

### Q: Selection jumps around when moving
**A:**
1. Enable Snap: View → Snap to Grid (turn OFF for free movement)
2. Decrease snap distance: View → Snap Distance (e.g., 0.1mm)
3. Hold Ctrl while dragging to temporarily ignore snaps

### Q: Undo/redo not working
**A:**
1. Undo only works for edits made in this session (not saved/reopened files)
2. Max undo depth: 100 actions (oldest actions are removed)
3. Try: Ctrl+Z (undo), Ctrl+Y (redo)
4. If corrupted: Close file without saving, reopen

---

## Laser Machine Connection

### Q: "Failed to connect to GRBL" / COM port not found
**A:**
1. Verify laser is powered on and USB connected
2. Windows Device Manager check:
   - Right-click Windows Start → Device Manager
   - Expand "Ports (COM & LPT)"
   - Should see "COM#" for your device
   - If missing: Install USB serial driver (see Installation section)
3. Try different USB port / cable (verify not power-only cable)
4. Check machine firmware: Machine → Settings, should show GRBL version

### Q: "Connection timeout" during operation
**A:**
1. Laser may have entered alarm state: Press soft reset (Ctrl+X)
2. USB cable loose: Verify secure connection both ends
3. Try reconnect: Machine → Disconnect, then Machine → Connect
4. Baud rate mismatch: Verify 115200 baud in settings (most GRBL use this)

### Q: Queue is empty after switching controllers
**A:**
1. Each controller has its own queue; switching controllers shows that controller’s queue
2. Use the **Controller** dropdown to return to the controller that has the queued jobs
3. If you want the same settings on another controller, use **Clone** in the GRBL Connection panel

### Q: Commands go to the wrong machine
**A:**
1. Verify the active controller in the GRBL Connection panel
2. The queue header shows which controller is active
3. Switch the active controller before connecting or starting a job

### Q: Machine won't respond to jog commands
**A:**
1. Must be homed first: Machine → Home Axes (or Ctrl+H)
2. Verify connected: Status should show "Ready" or "Idle", not "Alarm"
3. Firmware may not support jogging: Update GRBL firmware
4. Try manual jog: Machine → Jog Controls, use arrow buttons

### Q: "Limit switch triggered" / machine won't move
**A:**
1. Machine safety feature activated (good!)
2. Manual reset: Press Reset button on laser cutter
3. Or soft reset: Machine → Soft Reset (Ctrl+X)
4. Verify coordinates valid: Z should be ≥ 0 and ≤ max height
5. Home machine: Machine → Home Axes

### Q: Laser fires at wrong position
**A:**
1. **Most common**: Origin not set. Home machine first (Ctrl+H)
2. Document size mismatch: Edit → Resize Document to match bed size
3. Scale wrong: File → Document Properties, verify units (mm)
4. Layer offset: Layers panel → check each layer position
5. **Always test with paper/cardboard first!**

### Q: G-code preview looks wrong
**A:**
1. Zoom out to see entire preview: View → Fit to View (Ctrl+Shift+F)
2. Some paths may be hidden: View → Show/Hide Options
3. Path order may look chaotic; machine optimizes during execution
4. Export G-code and inspect in Notepad for actual commands

---

## Imports & Exports

### Q: DXF import produces weird scaled output
**A:**
1. DXF unit assumptions: LaserApp assumes mm
   - If your DXF is in inches: Scale by 25.4× after import
2. Some entities not supported: Blocks, splines, hatches ignored
3. Workaround: Convert DXF to SVG in CAD first, then import

### Q: XCS import slow or hangs
**A:**
1. Large XCS files can take 10-30 seconds: Normal, be patient
2. If truly frozen (>60s): Close and try smaller file
3. Check RAM: Task Manager → Performance tab
4. Try: Save As → reduce resolution of images in XCS first

### Q: LightBurn import loses operations / power settings
**A:**
1. Not all LightBurn features supported yet: Power, speed, mode preserved where possible
2. Raster operations become Image engravings: Manual review needed
3. Workaround: Set defaults per operation after import (Cuts/Operations panel)

### Q: Image tracing takes forever
**A:**
1. Disable features: Image → Trace, try lowering detail level
2. Reduce image size: Image → Resize (e.g., 600×600px instead of 2000×2000px)
3. Simpler images trace faster: High contrast B&W faster than color
4. **For photos**: Consider raster engrave instead (faster, better results)

### Q: G-code export produces huge file (>10MB)
**A:**
1. Image resolution too high: Image operations become many G-code commands
2. Reduce raster DPI: File → Document Properties → Raster DPI (try 300 DPI)
3. Vector simplification: Edit → Simplify Paths (reduce nodes)
4. Split into smaller jobs: Export and cut in batches

---

## Performance & Crashes

### Q: Laggy responsiveness / slow zoom
**A:**
1. Too many undo states: Close and reopen file
2. Large raster images: Reduce resolution or convert to vector
3. Insufficient RAM: Close other programs, add more RAM if possible
4. Graphics driver outdated: Update GPU drivers from NVIDIA/AMD/Intel

### Q: Application crashes with "stack overflow" or "out of memory"
**A:**
1. File too complex: Too many shapes (>10,000) or large images (>4000×4000px)
2. Try: Edit → Select All → Delete, then Undo (Ctrl+Z) to rebuild
3. Split into multiple files: Design in sections, assemble on machine
4. Restart app: Close LaserApp completely, reopen
5. Increase virtual memory: Windows settings (search "virtual memory")

### Q: Freeze when importing large STL
**A:**
1. Normal for large files (can take 1-5 minutes): Have patience!
2. High triangle count: 3D mesh with 1M+ triangles will be slow
3. Workaround: Simplify mesh in Fusion 360 / Blender first
4. Check Task Manager: If CPU at 100%, it's processing (not frozen)

---

## Advanced Troubleshooting

### Q: How to capture diagnostic logs?
**A:**
1. Enable debug logging (future): Edit → Preferences → Logging
2. Current: Look in `C:\Users\[YourUser]\AppData\Roaming\LaserApp\`
3. Share logs when reporting bugs on GitHub

### Q: How to reset all settings to defaults?
**A:**
1. Close LaserApp
2. Delete settings file:
   - Windows: `C:\Users\[YourUser]\AppData\Roaming\LaserApp\settings.ini`
   - Or entire folder: `AppData\Roaming\LaserApp`
3. Reopen LaserApp (will recreate defaults)

### Q: Multi-user Windows: Settings lost between users
**A:**
Normal behavior - settings stored per-user. Each Windows user gets own LaserApp config.

### Q: How to report a bug effectively?
**A:**
1. Minimal reproduction: Exact steps to cause issue
2. Include file: Attach .laser project if possible
3. Screenshots: Before/after showing problem
4. Environment: Windows version, LaserApp version
5. Logs: Capture logs if available (see diagnostic section)
6. Submit: GitHub Issues tab

---

## Contact & Resources

- **GitHub**: https://github.com/wekiwu/LaserApp (Issues, Discussions)
- **Documentation**: User Guide (Help → User Guide)
- **Keyboard Reference**: Help → Keyboard Shortcuts
- **Machine Support**: Contact laser cutter manufacturer for hardware issues

---

**Last Updated**: February 2026  
**Version**: 1.0
