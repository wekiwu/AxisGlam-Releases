# AxisGlam WebAssembly Build (Qt for WebAssembly)

This repository now includes first-pass CMake support for building LaserApp with the Emscripten toolchain.

## What is enabled

- Auto-detects WebAssembly builds via `CMAKE_SYSTEM_NAME=Emscripten` or `EMSCRIPTEN`.
- Disables unsupported native-heavy features in wasm mode:
  - ONNX Runtime (`LASERAPP_USE_ONNXRUNTIME=OFF`)
  - OpenCV / photogrammetry native stack
  - Ceres/Eigen desktop BA integration
  - SerialPort feature toggle (`LASERAPP_USE_QT_SERIALPORT=OFF`)
- Avoids desktop-only test targets in wasm builds.
- Guards PrintSupport/Charts precompiled-header includes for `Q_OS_WASM`.

## Prerequisites

1. Qt installation with WebAssembly kit (Qt 6.x).
2. Emscripten SDK initialized in the shell.
3. Use the Qt-provided `qt-cmake` from the wasm kit.

## Configure

Example (Windows PowerShell):

```powershell
$qtWasmCmake = "C:/Qt/6.10.2/wasm_singlethread/bin/qt-cmake.bat"
& $qtWasmCmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
```

## Build

```powershell
cmake --build build-wasm --config Release --target LaserApp
```

## Current status and scope

This is build-system groundwork for full-web compilation of the core app target.

Some runtime functionality remains desktop-native by design (machine IO, firmware flashing, local process spawning, printer paths, native Windows integrations). Those subsystems need feature-specific wasm UI/transport substitutions for full parity in browser runtime.

The existing browser-native Creator app under server/AxisGlam-Server/static/creator/ remains the fastest production path for web delivery while wasm parity is expanded.

## One Big Web App Shell

The Creator UI now includes a WebApp mode that embeds the full wasm build in the same workspace shell:

- Mode button: WebApp in the top mode switch
- Embedded host viewport: static/creator/wasm/
- Loader fallback: static/creator/wasm/index.html

To enable the full runtime in that mode:

1. Build wasm artifacts into your build-wasm directory.

2. Copy the generated web bundle files (including LaserApp.html and .wasm/.js assets) into:

- server/AxisGlam-Server/static/creator/wasm/

1. Open /creator and switch to WebApp mode.

The shell will try these entries in order:

1. /creator/wasm/LaserApp.html
2. /creator/wasm/index.html
