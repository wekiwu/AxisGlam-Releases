# LaserApp

A minimal C++ SVG editor for Windows using **Qt 6**.

## Features

- Open `.svg`
- Import `.xcs` (xTool Creative Space) as editable vector paths (best-effort)
- Import `.dxf` (ASCII DXF) as editable vector paths (best-effort)
- Edit SVG XML (text)
- Live preview
- Save / Save As

## Prereqs

- Install Qt 6 with the **Qt Widgets** and **Qt SVG** components.
- Install a C++ compiler toolchain (Visual Studio Build Tools recommended).
- Install CMake (3.21+).

## Build (PowerShell)

From the repo folder:

```powershell
cmake -S . -B build-msvc -DCMAKE_PREFIX_PATH="C:\Qt\6.6.0\msvc2019_64"
cmake --build build-msvc --config Release
```

## Build (Windows, MSYS2 MinGW + Ninja)

This repo is known to build well with **MSYS2 MinGW (mingw64)** + **Ninja** + the matching **MinGW Qt**.

Important: do not mix MSVC and MinGW in the same build directory. Use separate folders like `build-msvc` and `build-mingw-ninja`.

From PowerShell:

```powershell
C:\msys64\usr\bin\bash.exe -lc "export PATH=/mingw64/bin:/usr/bin:$PATH; cd /c/justin/LaserApp; cmake -S . -B build-mingw-ninja -G Ninja -DQt6_DIR=/mingw64/lib/cmake/Qt6"
C:\msys64\usr\bin\bash.exe -lc "export PATH=/mingw64/bin:/usr/bin:$PATH; cd /c/justin/LaserApp; cmake --build build-mingw-ninja -j"
```

## Run (Windows)
## Build (PowerShell / MSVC)

From the repo folder (MSVC + MSVC-built Qt):

```powershell
cmake -S . -B build-msvc-qt6 -G "Visual Studio 17 2022" -A x64 -DQt6_DIR="C:\Path\To\Qt\6.x\msvc2022_64\lib\cmake\Qt6"
cmake --build build-msvc-qt6 --config Release
```
```powershell
\.\build-msvc\Release\LaserApp.exe
If you launch `LaserApp.exe` directly from the build folder, Windows needs the Qt runtime DLLs next to the exe (or on `PATH`).

- One-time deploy (recommended):
	- `cmake --build build-msvc-qt6 --config Release --target deploy`
- Or run `windeployqt` manually (adjust path to your MSVC Qt):
	- `C:\Qt\6.x\msvc2022_64\bin\windeployqt.exe --compiler-runtime --no-translations C:\justin\LaserApp\build-msvc-qt6\Release\LaserApp.exe`
For the MSVC build:

```powershell
\.\build-msvc-qt6\Release\LaserApp.exe
- Adjust `CMAKE_PREFIX_PATH` to your Qt install folder (the one containing `lib/cmake/Qt6`).
- If you use a different Qt kit (e.g. `mingw_64`), point to that folder instead.
