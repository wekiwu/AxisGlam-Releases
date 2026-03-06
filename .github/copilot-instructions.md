# Copilot Instructions - AxisGlam (LaserApp)

## Target Platforms

AxisGlam builds and ships on **5 platforms**. All C++ code must compile cleanly on every target:

| Platform | Compiler | Qt target | Build location | Package format |
|----------|----------|-----------|---------------|----------------|
| **Windows** | MSVC 2022 x64 | `desktop` | Local (`build/`) | `AxisGlamSetup.exe` (Inno Setup) |
| **Linux** | GCC 12+ (x86_64) | `desktop gcc_64` | GitHub Actions | `.AppImage` (linuxdeploy) |
| **macOS** | Apple Clang 16+ | `desktop clang_64` | GitHub Actions | `.dmg` (macdeployqt + create-dmg) |
| **Android** | NDK r26 Clang (arm64-v8a) | `android_arm64_v8a` | Local | Signed `.apk` (androiddeployqt) |
| **iOS** | Apple Clang 16+ (arm64) | `ios` | GitHub Actions | Unsigned `.ipa` |

## Cross-Platform Coding Rules

### Platform availability of Qt modules

| Module | Windows | Linux | macOS | Android | iOS |
|--------|---------|-------|-------|---------|-----|
| `QSerialPort` | ✅ | ✅ | ✅ | ❌ | ❌ |
| `QProcess` | ✅ | ✅ | ✅ | ❌ | ❌ |
| `QPrinter` / `QPrintDialog` | ✅ | ✅ | ✅ | ❌ | ❌ |
| `QtCharts` | ✅ | ✅ | ✅ | ❌ | ❌ |
| `QWebSocket` | ✅ | ✅ | ✅ | ❌ (cmake flag) | ❌ (cmake flag) |
| `ONNX Runtime` | ✅ | ❌ | ❌ | ❌ | ❌ |

### Guard patterns — use these exactly

```cpp
// Serial port (unavailable on Android & iOS)
#ifdef LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
// ... serial code ...
#endif

// Process (unavailable on Android & iOS)
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
#include <QProcess>
// ... process code ...
#endif

// WebSockets (CMake flag: only when Qt6::WebSockets found)
#ifdef LASERAPP_USE_QT_WEBSOCKETS
#include <QWebSocket>
// ... websocket code ...
#endif

// Printing (unavailable on Android & iOS)
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
#include <QPrinter>
// ... printing code ...
#endif

// ONNX Runtime (Windows desktop only)
#ifdef LASERAPP_USE_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
// ... AI inference code ...
#endif

// Windows-only APIs (e.g., COM, Registry, WinUSB)
#ifdef Q_OS_WIN
// ... Windows code ...
#endif
```

### Clang compatibility (macOS & iOS)

- **Nested struct default member initializers:** If a class has a nested struct with DMIs (e.g., `double x = 0.0;`) and uses `= default` on its constructor, Clang errors. Use `ClassName() {}` instead of `ClassName() = default;`.
- **No MSVC extensions:** Avoid `__int64`, `__declspec`, `#pragma comment(lib, ...)` without `#ifdef Q_OS_WIN` guards.
- **Include what you use in headers.** `.cpp` files get `<algorithm>`, `<cmath>`, etc. from `pch.h`, but headers must include their own dependencies explicitly.

### Android-specific

- No filesystem access to arbitrary paths — use Qt resource system or app-specific storage.
- No `QProcess`, `QSerialPort`, `QPrinter`, `QtCharts`.
- Android source files (`android_usb_bridge.cpp`, `android_serial_port.cpp`) are only compiled when `_ANDROID_BUILD` is set.
- `AndroidManifest.xml` and resources live in `android/`.

### iOS-specific

- Static linking (all Qt libs are `.a` archives).
- No `QProcess`, `QSerialPort`, `QPrinter`, `QtCharts`, `QWebSocket`.
- ONNX Runtime disabled. AI model files (176MB+) are NOT in git and NOT copied on iOS.
- Deployment target: 14.0. Architecture: arm64 only.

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

- CMake with C++17, Qt 6, MSVC 2022 (Windows), GCC 12+ (Linux), Apple Clang 16+ (macOS/iOS), NDK r26 Clang (Android)
- Build directory: `d:\Github\LaserApp\build` (Windows local)
- Build command: `cmake --build build --config Release --target LaserApp`
- Entry point: `main_new.cpp` (NOT `main.cpp`)
- CI workflow: `.github/workflows/cross-platform-builds.yml` — builds Linux, macOS, iOS, Android via GitHub Actions
- Qt version: 6.5.3 for CI platforms, 6.10.2 for local Windows

## Website / Server

- **Website location**: `D:\Github\LaserApp\server\AxisGlam-Server\static\` — HTML files served by the Python license server.
- **License server**: `D:\Github\LaserApp\server\AxisGlam-Server\license_server.py` — Flask app handling license activation, Stripe checkout, and static file serving.
- **Deployment**: Railway (see `railway.json`, `Procfile`, `nixpacks.toml`).

## Legal & Compliance (Always-On)

- **Compliance is mandatory at all times.** For marketplace/import/library tasks, always prefer the most restrictive safe behavior.
- **Only ingest assets with clear commercial-use permissions.** Accept explicit permissive/public-domain licenses (e.g., CC0, MIT, Apache-2.0, BSD, ISC, Unlicense) or trusted government/free-use sources with published terms.
- **Do not ingest assets with unknown, missing, conflicting, or unclear license/provenance.** Skip first; do not assume permission.
- **Respect attribution/notice obligations.** If a source requires attribution or notices, preserve attribution metadata and associated source/license links.
- **Keep source allowlists enforced.** Do not add new import sources without explicit approval and license review.
- **When uncertain, stop and ask.** Do not proceed with ambiguous legal status.
- **Never bypass policy for speed.** Legal safety takes priority over asset volume.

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

### Step 2.1: Build Android APK (local)

Android is **always** built locally, never on GitHub Actions. Use the local build script:

```powershell
.\build_android.ps1
```

Output: signed `.apk` ready for upload.

### Step 3: Build non-Windows targets via GitHub Actions

Use workflow `Cross-Platform Builds` (`.github/workflows/cross-platform-builds.yml`). **Android is excluded** — it is built locally in Step 2.1.

```powershell
# Linux + macOS + iOS only (Android is always built locally)
gh workflow run "Cross-Platform Builds" --repo wekiwu/Axis --field build_linux=true --field build_macos=true --field build_ios=true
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
- **Android is always built locally.** Never use GitHub Actions for Android builds.

### Step 4: Package release assets

- Always include `installer/AxisGlamSetup.exe` (built locally in Step 2).
- Download CI artifacts from the completed workflow run:

```powershell
gh run download <RUN_ID> --repo wekiwu/Axis --dir ci-artifacts
```

- Expected platform artifacts (when all platforms are built):
  - `AxisGlam-linux-x64.AppImage` (or `.tar.gz` fallback)
  - `AxisGlam-macos.dmg` (or `.zip` fallback)
  - `AxisGlam-android-arm64.apk` (signed, or `.tar.gz` fallback)
  - `AxisGlam-ios-unsigned.ipa` (or `.tar.gz` fallback)
- Use stable, explicit asset filenames and keep website links aligned with those names.

### Step 5: Create GitHub Release on `wekiwu/AxisGlam-Releases`

**Critical rules:**
- **NEVER push source code to `wekiwu/AxisGlam-Releases`.** It is public. Only release assets belong there.
- **NEVER create a pre-release** (`--prerelease`), because `latest/download` links skip pre-releases.
- Use `gh` CLI:

```powershell
gh release delete v<VERSION> --repo wekiwu/AxisGlam-Releases --yes --cleanup-tag 2>$null
gh release create v<VERSION> --repo wekiwu/AxisGlam-Releases `
  --title "AxisGlam v<VERSION>" --notes "<Release notes>" --latest `
  "installer\AxisGlamSetup.exe" `
  "AxisGlam-linux-x64.AppImage" `
  "AxisGlam-macos.dmg" `
  "AxisGlam-android-arm64.apk" `
  "AxisGlam-ios-unsigned.ipa"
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

| Platform | URL | Asset filename |
|----------|-----|---------------|
| Windows Installer | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlamSetup.exe` | `AxisGlamSetup.exe` |
| Linux AppImage | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlam-linux-x64.AppImage` | `AxisGlam-linux-x64.AppImage` |
| macOS DMG | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlam-macos.dmg` | `AxisGlam-macos.dmg` |
| Android APK | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlam-android-arm64.apk` | `AxisGlam-android-arm64.apk` |
| iOS IPA | `https://github.com/wekiwu/AxisGlam-Releases/releases/latest/download/AxisGlam-ios-unsigned.ipa` | `AxisGlam-ios-unsigned.ipa` |

When adding/changing assets, add/update website links so each button targets the matching uploaded filename.

### CI Packaging Output

The CI workflow produces these distributable packages per platform:

| Platform | Package step | Primary output | Fallback output |
|----------|-------------|----------------|-----------------|
| **Linux** | linuxdeploy + AppImage plugin | `AxisGlam-linux-x64.AppImage` | `AxisGlam-linux-x64.tar.gz` (self-contained tarball with Qt libs + launch script) |
| **macOS** | macdeployqt + create-dmg | `AxisGlam-macos.dmg` | `AxisGlam-macos.zip` (.app bundle) |
| **Android** | androiddeployqt + Gradle + signing | `AxisGlam-android-arm64.apk` (signed) | `AxisGlam-android-arm64-v8a.tar.gz` |
| **iOS** | .app → Payload/ → zip as .ipa | `AxisGlam-ios-unsigned.ipa` | `AxisGlam-ios.tar.gz` |

### Android APK Signing

The Android APK is signed automatically in CI using GitHub Actions secrets:

| Secret | Purpose |
|--------|---------|
| `ANDROID_KEYSTORE_BASE64` | Base64-encoded release keystore |
| `ANDROID_KEYSTORE_PASSWORD` | Keystore password |
| `ANDROID_KEY_ALIAS` | Key alias (`axisglam`) |
| `ANDROID_KEY_PASSWORD` | Key password |

Local keystore backup: `%USERPROFILE%\.axisglam-keys\` — **never lose this file**, Android requires the same key for app updates.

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
