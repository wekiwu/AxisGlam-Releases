# Copilot Instructions - AxisGlam (LaserApp)

## File Size & Structure Rules

- **Maximum file size: 1000 lines.** No source file (`.cpp` or `.h`) should exceed 1000 lines.
- **New features get new files.** When adding a new feature, function group, or UI component, create a dedicated `.h/.cpp` pair rather than appending to an existing file.
- **Opportunistic splits.** If editing a file that exceeds 1000 lines and the code can be cleanly extracted, split it as part of the change.
- **`main.cpp` is deprecated.** It is commented out in `CMakeLists.txt`. The active entry point is `main_new.cpp`. Never edit `main.cpp`. When the process screen code in `main_new.cpp` grows too large, extract features into `main_parts/` files or standalone classes.
- **MainWindow splits** follow the existing `mainwindow_*.cpp` pattern (one file per responsibility). New MainWindow functionality should go in a new `mainwindow_*.cpp` file.
- **Reusable widgets** should be standalone classes in their own files (e.g., `machine_profile_editor.h/.cpp`), not inline code inside large functions.

## Menu System

- **The traditional `QMenuBar` is hidden.** The only visible menu is the burger `MenuCompartment` overlay, populated in `mainwindow_compartments.cpp`.
- **When adding a new menu item**, add it in `mainwindow_compartments.cpp` (the `populateXxxSection()` calls). Do NOT add items to the hidden menu bar layout in `mainwindow_menus.cpp`.
- **`mainwindow_menus.cpp`** contains `createActions()` (action creation + signal connections) and a minimal `createMenus()` (hidden menu bar for `recentFilesMenu_` + keyboard shortcut registration). The actual menu structure is in `mainwindow_compartments.cpp`.

## Naming Conventions

- **Files**: `snake_case.cpp`, `snake_case.h`
- **Classes**: `PascalCase`
- **Functions/methods**: `camelCase`
- **Member variables**: `camelCase_` with trailing underscore
- **Namespaces**: `snake_case`

## Code Style

- `#include "pch.h"` as the first include in `.cpp` files
- `QStringLiteral("...")` for compile-time QString construction
- `#pragma once` for header guards (preferred)
- Qt signals/slots via lambdas: `connect(widget, &QWidget::signal, this, [this]() { ... });`

## Build

- CMake with C++17, Qt 6, MSVC 2022
- Build directory: `d:\Github\LaserApp\build`
- Build command: `cmake --build build --config Release --target LaserApp`
- Entry point: `main_new.cpp` (NOT `main.cpp`)

## Website / Server

- **Website location**: `D:\Github\LaserApp\server\AxisGlam-Server\static\` — HTML files served by the Python license server.
- **License server**: `D:\Github\LaserApp\server\AxisGlam-Server\license_server.py` — Flask app handling license activation, Stripe checkout, and static file serving.
- **Deployment**: Railway (see `railway.json`, `Procfile`, `nixpacks.toml`).

## GitHub Repositories

| Repo | Visibility | Purpose |
|------|-----------|---------|
| `wekiwu/Axis` | Private | Source code (this repo). Local path: `D:\Github\LaserApp` |
| `wekiwu/AxisGlam-Server` | Private | License server + website. Local path: `D:\Github\LaserApp\server\AxisGlam-Server` (separate git repo) |
| `wekiwu/AxisGlam-Releases` | Public | Release ZIPs only — no source code. All download URLs point here: `https://github.com/wekiwu/AxisGlam-Releases/releases/...` |

## Terminal Rules

- **Build command policy (strict):** Do not ask "Do you want to build the CMake project with the CMake Tools extension?" and do not use any alternative build invocation. When building `LaserApp`, run only: `cmake --build build --config Release --target LaserApp`.
- **Always run builds as background processes** (`isBackground: true`). Never run a build in the foreground shared terminal.
- **Never run any command in the foreground while a build is in progress.** The foreground terminal is shared — running another command will cancel the active build.
- After starting a background build, use `get_terminal_output` to check on it. Do not run foreground commands until the build is confirmed complete.
- **Do not poll `get_terminal_output` repeatedly.** Check once or twice, then move on to other work (research, edits, planning) while waiting. Come back to check later. Never loop-poll — it wastes tokens and produces no value.
- **Maximum 2 calls to `get_terminal_output` per build.** Call once after ~15 seconds, and if still empty, do other useful work (verify edits, plan next steps, review code) before checking a second time. If still empty after the second check, tell the user the build is still running and ask them to confirm when it finishes. Never make a third consecutive check.
- **`await_terminal` counts the same as `get_terminal_output`.** The 2-call limit applies to both tools combined. Do not use `await_terminal` to circumvent the polling limit. Violating this rule wastes money.
