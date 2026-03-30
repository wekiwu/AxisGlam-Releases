# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

AxisGlam (internal project name: LaserApp) is a Qt 6 C++17 desktop application for laser cutting/engraving, CNC machining, and 3D printing. It provides SVG-based 2D design, parametric 3D CAD, G-code generation, and direct machine control across multiple controller protocols.

## Build Commands

### Linux (Ninja, existing build directory)

```bash
# Configure (first time or after CMakeLists.txt changes)
cmake -S . -B build-linux -G Ninja -DQt6_DIR=$HOME/Qt/6.10.2/gcc_64/lib/cmake/Qt6

# Build (Release)
cmake --build build-linux -j

# Run
./build-linux/bin/AxisGlam
```

### Windows (MSVC)

```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64 -DQt6_DIR="C:\Qt\6.10.2\msvc2022_64\lib\cmake\Qt6"
cmake --build build-msvc --config Release

# Deploy Qt DLLs
cmake --build build-msvc --config Release --target deploy
```

### Tests

Tests are standalone executables (no test framework — just Qt-based assertions):

```bash
cmake --build build-linux --target GrblControllerTests -j
cmake --build build-linux --target GcodeParserTests -j

# Run directly
./build-linux/GrblControllerTests
./build-linux/GcodeParserTests
```

`SanityExport` is a headless CLI for G-code generation smoke tests.

## Architecture

### Entry Point and Main Window

- `main_new.cpp` — application entry, splash screen, initialization
- `mainwindow.h` — the monolithic `MainWindow` class (QMainWindow subclass)
- `mainwindow_*.cpp` — MainWindow is split across ~40 implementation files by feature domain (e.g., `mainwindow_grbl_jobs.cpp`, `mainwindow_3d_print.cpp`, `mainwindow_ai_features.cpp`)
- `launcher_main.cpp` — lightweight splash launcher (desktop only, invokes the real `AxisGlam_app` binary)

### Core Document Model

- `svg_structured.h/cpp` — the `laserapp::SvgDocument` value type: layers, shapes, styles, operation types (Cut/Engrave/Tool/Label). This is the central data model for 2D design.
- `commands.h` — QUndoCommand subclasses for undo/redo (MoveShapeCommand, BooleanCommand, TransformShapeCommand, etc.)
- `project_serializer.cpp` — save/load `.axisglam` project files

### Canvas / Editor

- `svg_view.h` + `svg_view_*.cpp` — `SvgView` (QGraphicsView subclass) handles rendering, mouse/key interaction, node editing, snapping, overlays. Scene coordinates are in **millimeters**.
- `canvas_compartment_manager.h` — manages right-rail UI panels ("compartments")
- `canvas_compartment.h` / `right_rail_compartment.h` — base classes for sidebar panels

### 3D Design Subsystem

- `scene_3d_document.h` — 3D scene data model
- `hedge_mesh.h/cpp` + `hedge_mesh_ops.cpp` — half-edge mesh data structure
- `canvas_3d_*.cpp` — 3D viewport widget (drawing, interaction, navigation, gizmo, sculpting)
- `design_3d_dock.h` + `design_3d_dock_*.cpp` — 3D modeling dock panels
- `extrude_ops.*`, `subdivision.*`, `sculpt_engine.*`, `mesh_boolean_ops.*` — geometry operations

### Machine Controller Hierarchy

- `laser_controller.h` — abstract `LaserController` interface with `ControllerCap` capability flags. All controller backends implement this.
- Implementations: `grbl_controller`, `ruida_controller`, `galvo_controller`, `smoothie_controller`, `marlin_controller`, `klipper_controller`, `industrial_controller`, `gweike_controller`, `k40_controller`, `moshi_controller`, `newly_controller`
- `grbl_auto_detector.cpp` — serial port auto-detection
- `chained_controller.h` — multi-machine chaining

### G-code Pipeline

- `gcode_export.h/cpp` — core G-code generation from SvgDocument
- `gcode_vector_export.cpp` — vector cutting paths
- `gcode_raster_export.cpp` + `gcode_raster_modes.cpp` — raster/engrave export
- `gcode_parser.cpp` — G-code parser for preview/import
- `gcode_preview_view.cpp` — visual G-code preview widget
- `gcode_path_optimizer.cpp` / `gcode_raster_optimizer.cpp` — path optimization

### AI / ML Features (`ai/` directory)

- `ai_model_runner.h/cpp` — ONNX Runtime inference wrapper
- `ai_inference_imaging.cpp` — background removal (U2Net), super-resolution (RealESRGAN)
- `ai_nesting.h/cpp` — AI-assisted part nesting
- `ai_tools_panel.h/cpp` — UI panel for AI features
- Models stored in `resources/ai_models/` (`.onnx` files)

### Generator Overlays

Parametric shape generators (`*_overlay.cpp`) provide live-preview interactive design tools (box joints, gears, puzzles, jewelry, etc.). Each is a `GeneratorOverlay` subclass registered in `mainwindow_generator_overlays.cpp`.

### Camera and Sensors

- `camera_manager.h/cpp`, `camera_source.h` — camera abstraction (USB, IP, phone, CSI)
- `sensor_manager.h/cpp` — external sensor integration (ToF, MCU bridge)
- `height_map.h/cpp` — bed surface mapping and Z compensation
- `photogrammetry_pipeline.h/cpp` — multi-view 3D reconstruction (requires OpenCV + optionally Ceres for bundle adjustment)

### Namespace

All non-UI domain types live in `namespace laserapp`. MainWindow and QUndoCommand subclasses are in the global namespace.

## Key Dependencies (FetchContent)

| Library | Purpose |
|---------|---------|
| Clipper2 | 2D polygon boolean/offset operations |
| tinyobjloader | OBJ mesh import |
| Manifold | CSG boolean operations for 3D |
| Zint | Barcode/QR code generation |
| OpenCV (core, imgproc, features2d, calib3d) | Photogrammetry/SfM |
| Eigen3 + Ceres Solver | Bundle adjustment (desktop only) |
| ONNX Runtime | AI model inference (Windows/Android) |

## Platform Targets

- **Windows** (primary): MSVC 2022 + Qt 6.10.2
- **Linux**: GCC + Qt 6.10.2 (Ninja generator)
- **Android**: arm64-v8a via NDK + Qt 6 for Android (QMake fallback in `LaserApp.pro`)
- **iOS**: Xcode + Qt 6
- **WebAssembly**: Emscripten + Qt 6 (limited feature set)

Conditional compilation uses `_ANDROID_BUILD`, `_IOS_BUILD`, `_WASM_BUILD` CMake variables and corresponding `#ifdef`/`#if defined(...)` guards. Feature toggles use `LASERAPP_USE_*` compile definitions (e.g., `LASERAPP_USE_ONNXRUNTIME`, `LASERAPP_USE_ZINT`, `LASERAPP_USE_MANIFOLD`, `LASERAPP_USE_PHOTOGRAMMETRY`).

## Code Conventions

- C++17, `#pragma once` for header guards
- Tabs for indentation
- Precompiled header: `pch.h` (includes common Qt and STL headers)
- Source files are flat in the repo root (not nested in `src/`), except `ai/`, `src/3d_preview/`, `src/material_preview/`, `main_parts/`, `third_party/`
- MainWindow functionality is organized by splitting implementation across `mainwindow_<domain>.cpp` files — add new MainWindow methods to the appropriate domain file
