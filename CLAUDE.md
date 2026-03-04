# CLAUDE.md - Project Context for AI Assistants

## Project Overview

**AxisGlam** (build target: `LaserApp`) is a desktop Qt6 C++ application for laser cutter/engraver design and control. It provides SVG-based 2D vector editing, raster image processing, G-code generation, and direct machine communication (GRBL, Ruida, Smoothie, Galvo, K40, Moshi, Newly). The output executable is `AxisGlam.exe`.

## Build System

- **CMake** with C++17 (`CMAKE_CXX_STANDARD 17`)
- **Qt 6.10.2** (MSVC 2022 x64 on Windows), **Qt 6.5.3** (CI: Linux gcc_64, macOS clang_64, iOS, Android arm64_v8a)
- Precompiled headers enabled (`pch.h`)
- AUTOMOC on, AUTORCC on

### Target Platforms

| Platform | Compiler | Qt target | Build location | Package format |
|----------|----------|-----------|---------------|----------------|
| **Windows** | MSVC 2022 x64 | `desktop` | Local (`build/`) | `AxisGlamSetup.exe` (Inno Setup) |
| **Linux** | GCC 12+ (x86_64) | `desktop gcc_64` | GitHub Actions | `.AppImage` (linuxdeploy) |
| **macOS** | Apple Clang 16+ | `desktop clang_64` | GitHub Actions | `.dmg` (macdeployqt + create-dmg) |
| **Android** | NDK r26 Clang (arm64-v8a) | `android_arm64_v8a` | Local | Signed `.apk` (androiddeployqt) |
| **iOS** | Apple Clang 16+ (arm64) | `ios` | GitHub Actions | Unsigned `.ipa` |

### Cross-Platform Guard Patterns

```cpp
#ifdef LASERAPP_USE_QT_SERIALPORT   // unavailable on Android & iOS
#ifdef LASERAPP_USE_QT_WEBSOCKETS   // CMake flag
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1  // no QProcess on mobile
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)  // printing
#ifdef LASERAPP_USE_ONNXRUNTIME     // Windows desktop only
#ifdef Q_OS_WIN                     // Windows-only APIs
```

### Build Commands

```bash
# Configure (first time)
cmake -B build -G "Visual Studio 17 2022" -A x64

# Build Release
cmake --build build --config Release --target LaserApp

# Build Debug
cmake --build build --config Debug
```

### Packaging & CI Workflow Policy

When the user says **"package and push"**, **"package"**, **"release"**, **"push a release"**, or **"update the download"**, it means:
1) build Windows and Android locally first,
2) build Linux/macOS/iOS on GitHub Actions,
3) package outputs,
4) upload release assets to GitHub,
5) update website download links/labels/version text if needed.

Use workflow `Cross-Platform Builds` (`.github/workflows/cross-platform-builds.yml`):

```powershell
# Linux + macOS + iOS (Android stays local unless explicitly needed)
gh workflow run "Cross-Platform Builds" --repo wekiwu/Axis --field build_linux=true --field build_macos=true --field build_ios=true --field build_android=false
```

Monitor completion before publishing:

```powershell
gh run list --repo wekiwu/Axis --workflow "Cross-Platform Builds" --limit 1
gh run watch <RUN_ID> --repo wekiwu/Axis
```

GitHub Actions minute-saving policy (strict):
- **Do not trigger `Cross-Platform Builds` on every source push.** The workflow is intentionally limited to `pull_request` and manual `workflow_dispatch`.
- **PRs are Linux-only compile checks.** Keep macOS/iOS for manual dispatch when needed.
- **Use one active run per ref.** Keep `concurrency` enabled (`cross-platform-builds-${{ github.ref }}` with `cancel-in-progress: true`) so stale runs are auto-cancelled.
- **Prefer manual dispatch while iterating CI fixes.** Push code first, then run one explicit workflow dispatch to avoid duplicate runs.
- **Before launching a new run, check for an active one** with `gh run list --repo wekiwu/Axis --workflow "Cross-Platform Builds" --limit 5`.
- **Do not run overlapping watches/polls** on multiple runs when only the latest run matters.
- **Android is always built locally.** Never use GitHub Actions for Android builds.

### CI Packaging Output

| Platform | Primary output | Fallback |
|----------|---------------|----------|
| **Linux** | `AxisGlam-linux-x64.AppImage` | `.tar.gz` |
| **macOS** | `AxisGlam-macos.dmg` | `.zip` |
| **Android** | `AxisGlam-android-arm64.apk` (signed) | `.tar.gz` |
| **iOS** | `AxisGlam-ios-unsigned.ipa` | `.tar.gz` |

### Android APK Signing

Signed in CI via GitHub Actions secrets (`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD`). Local keystore backup: `%USERPROFILE%\.axisglam-keys\`.

### GitHub Repositories

| Repo | Visibility | Purpose |
|------|-----------|---------|
| `wekiwu/Axis` | Private | Source code (this repo) |
| `wekiwu/AxisGlam-Releases` | Public | Release assets only — no source code |
| `wekiwu/AxisGlam-Server` | Private | License server + website (`server/AxisGlam-Server/`) |

### External Dependencies (FetchContent)

| Library | Purpose |
|---------|---------|
| Clipper2 (2.0.1) | Boolean polygon operations, path offsetting |
| tinyobjloader (v2.0.0rc13) | 3D OBJ mesh loading for 3D preview |
| zint (master) | Barcode/2D symbology generation |
| ONNX Runtime (1.17.3) | AI model inference (background removal, etc.) |
| qrcodegen (bundled in third_party/) | QR code matrix generation |

### Build Options

| Option | Default | Purpose |
|--------|---------|---------|
| `LASERAPP_USE_ZINT` | ON | Enable Zint barcode generation |
| `LASERAPP_USE_ONNXRUNTIME` | ON | Enable ONNX Runtime AI features |

## Architecture

### MainWindow Modular Split

The MainWindow class is split across 28 `.cpp` files. All are part of the same class; the header is `mainwindow.h`.

| File | Responsibility |
|------|---------------|
| `mainwindow_init.cpp` | Constructor, initialization, startup logic |
| `mainwindow_menus.cpp` | Action creation (`createActions()`) + minimal hidden menu bar (`createMenus()`) |
| `mainwindow_compartments.cpp` | Burger menu (the only visible menu) — all menu items go here |
| `mainwindow_toolbars.cpp` | Toolbar creation and toolbar-related UI |
| `mainwindow_events.cpp` | Event handlers (key, close, resize, drag-drop) |
| `mainwindow_document.cpp` | File I/O (open, save, export, import SVG/DXF/etc.) |
| `mainwindow_selection.cpp` | Selection, clipboard, copy/paste, array copy |
| `mainwindow_transform.cpp` | Shape transforms (move, scale, rotate, shear) |
| `mainwindow_alignment.cpp` | Align, distribute, center operations |
| `mainwindow_image.cpp` | Image import, tracing, bitmap operations |
| `mainwindow_image_ops.cpp` | Image raster processing, filters, adjustments |
| `mainwindow_generators.cpp` | Shape generators (box, gear, QR code, barcode, puzzle, etc.) |
| `mainwindow_boolean_ops.cpp` | Boolean path operations (union, diff, intersect, XOR) |
| `mainwindow_path_ops.cpp` | Path manipulation (offset, simplify, reverse, break apart) |
| `mainwindow_grbl_jobs.cpp` | GRBL job management, serial communication |
| `mainwindow_wifi_comms.cpp` | WiFi/network machine communication |
| `mainwindow_preview.cpp` | 3D preview, material preview rendering |
| `mainwindow_helpers.cpp` | Internal helper/utility methods |
| `mainwindow_status.cpp` | Status bar updates and notifications |
| `mainwindow_ui.cpp` | General UI state management, theme, layout |
| `mainwindow_tabs.cpp` | Multi-document tab management |
| `mainwindow_ai_features.cpp` | AI-powered features (background removal, etc.) |
| `mainwindow_docks_job.cpp` | Job settings dock (raster settings, speed/power) |
| `mainwindow_docks_transform.cpp` | Transform/properties dock (position, size, raster overrides) |
| `mainwindow_docks_layers.cpp` | Layers dock, operations dock |
| `mainwindow_docks_materials.cpp` | Materials library dock, EasySet import, PBR materials |
| `mainwindow_docks_camera.cpp` | Camera dock (live camera overlay, capture) |
| `mainwindow_docks_3d.cpp` | 3D preview dock |
| `mainwindow_docks_image.cpp` | Image-specific dock panels |

### Core Types (in `laserapp` namespace)

Defined in `svg_structured.h`:

- **`SvgDocument`** - Top-level document: width, height, viewBox, layers, shapes
- **`SvgShape`** - Individual shape: type, geometry, style, transforms, raster overrides, hue-band settings
- **`SvgLayer`** - Layer: name, color, operation type, speed/power, passes, engrave mode, wobble, fill strategy
- **`SvgStyle`** - Stroke/fill styling

Key enums:
- **`SvgShapeType`**: Rect, Circle, Ellipse, Line, Polyline, Polygon, Path, Text, Image
- **`LayerOperationType`**: Cut, Engrave, Tool, Label
- **`EngraveMode`**: Fill, Line
- **`TextAlign`**: Left, Center, Right

### Other Key Types

- **`GcodeSettings`** (in `gcode_export.h`) - Machine and export configuration
- **`ProfilesManager::MaterialProfile`** (in `profiles_manager.h`) - Material presets (speed, power, passes)
- **`ReplaceDocumentCommand`** (in `commands.h`) - Undo/redo via `QUndoStack`
- **`LaserController`** / **`GrblController`** / **`RuidaController`** etc. - Machine communication

### Undo System

Document modifications go through `QUndoStack` using `ReplaceDocumentCommand`. The pattern is:

```cpp
auto *cmd = new ReplaceDocumentCommand(doc_, newDoc, "Description");
undoStack_->push(cmd);
```

### Helper Modules

Extracted helper files (free functions, not MainWindow members):

| File | Purpose |
|------|---------|
| `clipboard_helpers.h/cpp` | Shape serialization for clipboard (namespace `clipboard_helpers`) |
| `geometry_helpers.h/cpp` | Geometric calculations |
| `generator_ui_helpers.h/cpp` | UI helpers shared by generator dialogs |
| `tool_button_helpers.h/cpp` | Toolbar button creation helpers |
| `crop_helpers.h/cpp` | Image crop operations |
| `easyset_helpers.h/cpp` | EasySet cloud API helpers |
| `slider_helpers.h/cpp` | Custom slider widget helpers |
| `svg_style_helpers.h/cpp` | SVG style parsing/serialization |
| `machine_helpers.h/cpp` | Machine configuration helpers |
| `network_helpers.h/cpp` | Network utility functions |
| `preview_helpers.h/cpp` | 3D preview utilities |
| `misc_helpers.h/cpp` | General-purpose utilities |

## Code Style Conventions

### File Size & Structure Rules

- **Maximum file size: 1000 lines.** No source file (`.cpp` or `.h`) should exceed 1000 lines.
- **New features get new files.** When adding a new feature, function group, or UI component, create a dedicated `.h/.cpp` pair rather than appending to an existing file.
- **Opportunistic splits.** If editing a file that exceeds 1000 lines and the code can be cleanly extracted, split it as part of the change.
- **`main.cpp` is deprecated.** It is commented out in `CMakeLists.txt`. The active entry point is `main_new.cpp`. Never edit `main.cpp`. When the process screen code in `main_new.cpp` grows too large, extract features into `main_parts/` files or standalone classes.
- **MainWindow splits** follow the existing `mainwindow_*.cpp` pattern (one file per responsibility). New MainWindow functionality should go in a new `mainwindow_*.cpp` file.
- **Reusable widgets** should be standalone classes in their own files (e.g., `machine_profile_editor.h/.cpp`), not inline code inside large functions.

### Naming

- **Files**: `snake_case.cpp`, `snake_case.h`
- **Classes**: `PascalCase` (e.g., `MainWindow`, `SvgView`, `GrblController`)
- **Functions/methods**: `camelCase` (e.g., `createActions()`, `generateQrCode()`)
- **Member variables**: `camelCase_` with trailing underscore (e.g., `doc_`, `undoStack_`, `svgView_`)
- **Enums**: `PascalCase` for type, `PascalCase` for values (e.g., `SvgShapeType::Path`)
- **Namespaces**: `snake_case` (e.g., `laserapp`, `clipboard_helpers`)
- **Constants**: mixed - some `kPascalCase`, some `ALL_CAPS`

### Patterns

- **Qt signals/slots via lambdas**: `connect(widget, &QWidget::signal, this, [this]() { ... });`
- **Guard includes**: `#pragma once` (preferred) or traditional `#ifndef` guards
- **Precompiled header**: `#include "pch.h"` as first include in `.cpp` files
- **String literals**: `QStringLiteral("...")` for compile-time QString construction
- **Static member functions**: Used for dialog helpers, utility computations that don't need `this`
- **Generator pattern**: Generator functions typically create a dialog, collect parameters, produce shapes, and push an undo command

### Important Caveats

1. **`mainwindow.h` has a duplicate `QrEccLevel` enum** - defined both at file scope (line 157) and inside the class (line 240). Be careful not to add a third.

2. **Template member functions** (e.g., `setRasterOverrideFieldForSelectedImage<T>`) must be defined in a header or in every `.cpp` file that instantiates them with a unique template argument. Currently these are defined in the relevant `mainwindow_*.cpp` files.

3. **Static free functions** used only in one `.cpp` file should be declared `static` to avoid ODR violations across the 28 translation units.

4. **`main_new.cpp`** is the entry point (contains `main()`). The old `main.cpp` is commented out in CMakeLists.txt.

5. **Pre-existing test linker errors**: `GrblControllerTests` has QSerialPort linkage issues, and `SanityExport` has missing gcode helper symbols. These are known and do not affect the main build.

## Directory Structure

```
LaserApp/
  mainwindow.h              # Main header (1000+ lines)
  mainwindow_*.cpp           # 28 modular implementation files
  svg_structured.h           # Core document/shape/layer types
  gcode_export.h/cpp         # G-code generation
  gcode_raster_export.cpp    # Raster-specific G-code
  gcode_vector_export.cpp    # Vector-specific G-code
  grbl_controller.h/cpp      # GRBL serial communication
  laser_controller.h         # Abstract controller interface
  ruida_controller.h/cpp     # Ruida protocol
  smoothie_controller.h/cpp  # Smoothie protocol
  galvo_controller.h/cpp     # Galvo laser protocol
  commands.h/cpp             # QUndoCommand subclasses
  svg_view.h/cpp             # Canvas widget (QGraphicsView)
  profiles_manager.h         # Material/machine profiles
  ai/                        # AI features (ONNX models)
  third_party/qrcodegen/     # QR code generation library
  main_parts/                # Additional extracted chunks
  build/                     # MSVC build directory
  resources.qrc              # Qt resource file
  pch.h                      # Precompiled header
```

## Planned Features

### Auxiliary Microcontroller I/O System
**Status:** Planning complete, awaiting implementation
**Priority:** High (conveyor belt control is immediate need)
**Detailed Plan:** See `AUXILIARY_CONTROLLER_PLAN.md`

Add support for Arduino/Raspberry Pi/ESP32 auxiliary I/O to enable:
- Conveyor belt control (start/stop/speed)
- Extra axes (rotary, U/V/W)
- Sensors & safety (door interlocks, temperature, flame detection)
- Auxiliary outputs (air assist, exhaust, lighting, vacuum table, coolant)
- Serial/USB and Network/WiFi communication
- Job event-driven automation (e.g., "start exhaust when job begins")

**Phase 1 Scope (3-4 weeks):**
- Text protocol controller with Arduino support
- Digital I/O, PWM, analog input
- Job event binding system (jobStarted, jobFinished, layerChanged, etc.)
- Auxiliary control dock UI
- Configuration persistence
- Conveyor controller wrapper

**New Files:** 7 files (~3000 lines)
**Modified Files:** 7 files (~300 lines)
