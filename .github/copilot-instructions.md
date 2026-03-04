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
| `wekiwu/AxisGlam-Releases` | Public | Release assets only (`AxisGlamSetup.exe`) — no source code. All download URLs point here: `https://github.com/wekiwu/AxisGlam-Releases/releases/...` |

## Packaging & Release Workflow

When the user says **"package and push"**, **"package"**, **"release"**, **"push a release"**, or **"update the download"**, it means:
1) build Windows and Android locally first,
2) build Linux/macOS/iOS on GitHub Actions,
3) package outputs,
4) upload release assets to GitHub,
5) update website download links/labels/version text if needed.

Follow these steps **exactly**.

### Step 1: Build Desktop Windows (local)

```powershell
cmake --build build --config Release --target LaserApp
```

Run as a background process (`isBackground: true`). Wait for completion.

### Step 2: Build Windows Installer (local)

```powershell
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (!(Test-Path $iscc)) { $iscc = "${env:ProgramFiles}\Inno Setup 6\ISCC.exe" }
& $iscc "AxisGlamInstaller.iss"
```

- `<VERSION>` must match installer metadata and app version strings.
- Output: `installer/AxisGlamSetup.exe`.

### Step 3: Build non-Windows targets via GitHub Actions

Use workflow `Cross-Platform Builds` (`.github/workflows/cross-platform-builds.yml`).

```powershell
# Linux + macOS + iOS (Android stays local unless explicitly needed)
gh workflow run "Cross-Platform Builds" --repo wekiwu/Axis --field build_linux=true --field build_macos=true --field build_ios=true --field build_android=false
```

Then monitor completion and confirm success before publishing:

```powershell
gh run list --repo wekiwu/Axis --workflow "Cross-Platform Builds" --limit 1
gh run watch <RUN_ID> --repo wekiwu/Axis
```

### Step 3.1: GitHub Actions minute-saving policy (strict)

- **Do not trigger `Cross-Platform Builds` on every source push.** The workflow is intentionally limited to `pull_request` and manual `workflow_dispatch`.
- **PRs are Linux-only compile checks.** Keep macOS/iOS for manual dispatch when needed.
- **Use one active run per ref.** Keep `concurrency` enabled (`cross-platform-builds-${{ github.ref }}` with `cancel-in-progress: true`) so stale runs are auto-cancelled.
- **Prefer manual dispatch while iterating CI fixes.** Push code first, then run one explicit workflow dispatch to avoid duplicate runs.
- **Before launching a new run, check for an active one** with `gh run list --repo wekiwu/Axis --workflow "Cross-Platform Builds" --limit 5`.
- **Do not run overlapping watches/polls** on multiple runs when only the latest run matters.
- **Keep Android in local builds by default.** Use GitHub Android only when local Android toolchain parity is in question.

### Step 4: Package release assets

- Always include `installer/AxisGlamSetup.exe`.
- Include platform artifacts produced by the workflow (Linux/macOS/Android/iOS when requested).
- Use stable, explicit asset filenames and keep website links aligned with those names.

### Step 5: Create GitHub Release on `wekiwu/AxisGlam-Releases`

**Critical rules:**
- **NEVER push source code to `wekiwu/AxisGlam-Releases`.** It is public. Only release assets belong there.
- **NEVER create a pre-release** (`--prerelease`), because `latest/download` links skip pre-releases.
- Use `gh` CLI:

```powershell
gh release delete v<VERSION> --repo wekiwu/AxisGlam-Releases --yes --cleanup-tag 2>$null
gh release create v<VERSION> --repo wekiwu/AxisGlam-Releases --title "AxisGlam v<VERSION>" --notes "<Release notes>" --latest "installer\AxisGlamSetup.exe" <OTHER_ASSETS>
gh release view v<VERSION> --repo wekiwu/AxisGlam-Releases --json assets
```

### Step 6: Git Push Source Code to `wekiwu/Axis`

```powershell
Push-Location D:\Github\LaserApp
git add -A
git commit -m "<commit message>"
git push
Pop-Location
```

### Step 7: Update website/server download links (if needed) and push server repo

If any release asset names, links, or displayed version strings changed, update website files under:
- `D:\Github\LaserApp\server\AxisGlam-Server\static\`

At minimum, verify/update:
- `download.html`
- Any page that references release filenames or platform download buttons.

Then commit and push the server repo changes.

The server repo is a **separate git repo** nested inside the source tree. Always `Push-Location` first:

```powershell
Push-Location D:\Github\LaserApp\server\AxisGlam-Server
git add -A
git commit -m "<commit message>"
git push
Pop-Location
```

**CWD warning:** If you run `git commit` from the wrong directory, the commit goes to the wrong repo. Always verify CWD before committing.

### Download URL Convention

The website (`download.html`) uses release asset URLs — keep them in sync with actual uploaded filenames:

| Link | URL | Asset filename |
|------|-----|---------------|
| Windows Installer | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlamSetup.exe` | `AxisGlamSetup.exe` |

When adding/changing Linux/macOS/Android/iOS assets, add/update website links so each button targets the matching uploaded filename.

### Version String

Current version value must match across app, installer, release tag, and website text.

Currently **`1.0.0`** appears in:
- `main_new.cpp` (app version display)
- `CMakeLists.txt` (project version)
- `AxisGlamInstaller.iss` (installer metadata)
- `download.html` (download URL filename)

When bumping version, update all locations and ensure release tag is `v<VERSION>`.

## Git Safety Rules

- **NEVER push source code to `wekiwu/AxisGlam-Releases`.** That repo is public. It must contain only `README.md` and GitHub Release assets (ZIPs/installers).
- **NEVER commit to the wrong repo.** The server repo (`wekiwu/AxisGlam-Server`) lives at `D:\Github\LaserApp\server\AxisGlam-Server` — it is a separate git repo nested inside the source repo. Always `Push-Location` to the correct directory before `git add/commit/push`.
- **Always verify `git remote -v`** if unsure which repo you're in.

## Terminal Rules

- **Build command policy (strict):** Do not use the VS Code CMake Tools extension/tool for builds. Do not ask to use it. When building `LaserApp`, run only this terminal command: `cmake --build build --config Release --target LaserApp`.
- **Always run builds as background processes** (`isBackground: true`). Never run a build in the foreground shared terminal.
- **Never run any command in the foreground while a build is in progress.** The foreground terminal is shared — running another command will cancel the active build.
- After starting a background build, use `get_terminal_output` to check on it. Do not run foreground commands until the build is confirmed complete.
- **Do not poll `get_terminal_output` repeatedly.** Check once or twice, then move on to other work (research, edits, planning) while waiting. Come back to check later. Never loop-poll — it wastes tokens and produces no value.
- **Maximum 2 calls to `get_terminal_output` per build.** Call once after ~15 seconds, and if still empty, do other useful work (verify edits, plan next steps, review code) before checking a second time. If still empty after the second check, tell the user the build is still running and ask them to confirm when it finishes. Never make a third consecutive check.
- **`await_terminal` counts the same as `get_terminal_output`.** The 2-call limit applies to both tools combined. Do not use `await_terminal` to circumvent the polling limit. Violating this rule wastes money.
- **PowerShell encoding warning:** Never use `Set-Content -Encoding UTF8` on files containing non-ASCII characters (e.g., Unicode symbols, accented chars). It corrupts them. Use `replace_string_in_file` tool or `[System.IO.File]::WriteAllBytes()` instead.
