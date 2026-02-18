# LaserApp Keyboard Shortcuts Reference

## File Operations
| Action | Windows/Linux | macOS | Description |
|--------|--------------|-------|-------------|
| New | Ctrl+N | Cmd+N | Create new document |
| Open | Ctrl+O | Cmd+O | Open SVG file |
| Save | Ctrl+S | Cmd+S | Save current document |
| Save As | Ctrl+Shift+S | Cmd+Shift+S | Save with new name/location |
| Export SVG | — | — | Export as SVG with text outlined |
| Export G-code | — | — | Generate G-code from design |

## Editing
| Action | Shortcut | Description |
|--------|----------|-------------|
| **Undo** | Ctrl+Z | Undo last action |
| **Redo** | Ctrl+Y | Redo last undone action |
| **Cut** | Ctrl+X | Cut selection to clipboard |
| **Copy** | Ctrl+C | Copy selection to clipboard |
| **Paste** | Ctrl+V | Paste from clipboard |
| **Delete** | Delete | Delete selected objects |
| **Select All** | Ctrl+A | Select all objects on active layer |
| **Deselect** | Escape | Clear selection |

## Transform Operations
| Action | Shortcut | Description |
|--------|----------|-------------|
| **Resize Selection** | Ctrl+R | Open resize dialog for selected objects |
| **Rotate Selection** | Ctrl+Shift+R | Open rotation dialog |
| **Rotate 90° CW** | Ctrl+] | Rotate 90 degrees clockwise |
| **Rotate 90° CCW** | Ctrl+[ | Rotate 90 degrees counter-clockwise |
| **Flip Horizontal** | Ctrl+Shift+H | Mirror objects horizontally |
| **Flip Vertical** | Ctrl+Shift+V | Mirror objects vertically |

## Alignment & Distribution
| Action | Shortcut | Description |
|--------|----------|-------------|
| **Align Left** | — | Align selected objects to left edge |
| **Align H-Center** | — | Align selected objects to horizontal center |
| **Align Right** | — | Align selected objects to right edge |
| **Align Top** | — | Align selected objects to top edge |
| **Align V-Center** | — | Align selected objects to vertical center |
| **Align Bottom** | — | Align selected objects to bottom edge |
| **Distribute H** | — | Distribute selected objects horizontally |
| **Distribute V** | — | Distribute selected objects vertically |

## View Controls
| Action | Shortcut | Description |
|--------|----------|-------------|
| **Zoom In** | Ctrl+Plus / Ctrl+= | Zoom view 20% closer |
| **Zoom Out** | Ctrl+Minus | Zoom view 20% farther |
| **Zoom 100%** | Ctrl+0 | Reset zoom to 100% |
| **Fit to View** | Ctrl+Shift+F | Fit all objects in view |
| **Pan View** | Space+Drag or Middle Mouse | Pan by dragging with space bar |
| **Grid Toggle** | — | Show/hide grid |
| **Snap to Grid** | — | Enable/disable grid snapping |

## Tool Selection
| Shortcut | Tool | Description |
|----------|------|-------------|
| **S** | Select | Object selection tool |
| **R** | Rectangle | Draw rectangle |
| **C** | Circle | Draw circle/ellipse |
| **L** | Line | Draw straight lines |
| **P** | Pencil | Freehand drawing with simplification |
| **B** | Bezier Pen | Click-to-place Bezier curves |
| **T** | Text | Add text objects |
| **E** | Edit Nodes | Edit Bezier control points |
| **M** | Measure | Measure distance between points |

## Tips
- **Multi-Select**: Click + Drag to create selection rectangle (marquee select)
- **Add to Selection**: Shift+Click to add objects to selection
- **Remove from Selection**: Alt+Click to remove objects from selection
- **Snap Assist**: Press Ctrl while transforming to ignore snaps temporarily
- **Proportional Scaling**: Hold Shift while resizing to maintain aspect ratio
- **Free Transform**: Use transform handles on selection bounding box for quick edits

## Framing Operations
| Action | Shortcut | Description |
|--------|----------|-------------|
| **Frame Selection** | F7 | Frame selected shapes (enters framing mode) |
| **Frame All** | F8 | Frame entire job bounding box |
| **Frame Outlines** | F9 | Frame actual shape outlines |
| **Exit Framing Mode** | F7 / Esc | Exit framing mode |

**Framing Mode Workflow:**
1. Press F7 to enter framing mode and frame selection
2. While in framing mode, press F7/F8/F9 to repeat framing operations
3. Status bar shows "FRAMING MODE" indicator with frame count
4. Press F7 or Esc to exit framing mode

## Machine Control
- **Connect/Disconnect**: Toggle GRBL connection (from Machine menu)
- **Home Machine**: Zero all axes (Ctrl+Home in console)
- **Soft Reset**: Ctrl+X (stops motion, can be sent via console)
- **Unlock**: Unlock machine after hard stop (from Machine menu)

## Customization
Keyboard shortcuts can be customized via **Edit → Preferences → Keyboard Shortcuts** (future enhancement).

Current shortcuts are optimized for:
- **Single-hand operation**: Common actions accessible with Ctrl combinations
- **Consistency**: Follows standard desktop application conventions
- **Power users**: Quick access to frequent operations without menu navigation
