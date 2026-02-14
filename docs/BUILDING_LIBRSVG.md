# Building with librsvg + Cairo support (Windows)

This document describes how to enable optional `librsvg` + `cairo` rendering support for `LaserApp` on Windows using `vcpkg`.

Prerequisites
- Visual Studio 2022 with "Desktop development with C++" workload (MSVC toolset + Windows SDK).
- `git`, `cmake`, and a working shell (PowerShell or cmd) on PATH.
- `vcpkg` (we use it here to install `librsvg` and dependencies).

Bootstrap vcpkg
1. Clone vcpkg (if you haven't already):
```powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
cd C:\vcpkg
.\bootstrap-vcpkg.bat
```
If `powershell.exe` is not available on your machine, install/enable PowerShell first (Windows PowerShell is bundled on most Windows installs).

Install libraries (x64 triplet)
```powershell
C:\vcpkg\vcpkg.exe install pkgconf:x64-windows --triplet x64-windows
C:\vcpkg\vcpkg.exe install cairo:x64-windows --triplet x64-windows
C:\vcpkg\vcpkg.exe install librsvg:x64-windows --triplet x64-windows
```
Install packages one at a time to capture logs if something fails.

Common issues and fixes
- `vcpkg.exe` missing after bootstrap: ensure `bootstrap-vcpkg.bat` completed successfully and that `powershell.exe` was present during bootstrap.
- `BUILD_FAILED` for a port (e.g. `expat`): ensure the Visual Studio C++ workload is installed and that `cmake`, `ninja` (if used), and `git` are on PATH. Rerun with `--clean-buildtrees` and `--debug` to capture logs.
- If a port requires MSYS tools, vcpkg will usually provide them; antivirus or long-path limitations can break extraction — temporarily disable AV or enable long paths.

Collecting logs
If an install fails, attach these files when asking for help:
- `C:\vcpkg\buildtrees\<port>\install-err.log`
- `C:\vcpkg\buildtrees\<port>\build-x64-windows-out.log`
- `C:\vcpkg\buildtrees\<port>\config-x64-windows-out.log`

CMake: configure `LaserApp` with vcpkg toolchain and enable the option
```powershell
cmake -S . -B build-msvc-qt6 -G "Visual Studio 17 2022" -A x64 \
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DVCPKG_TARGET_TRIPLET=x64-windows \
  -DLASERAPP_USE_LIBRSVG=ON
```

Notes
- If you don't want to enable `librsvg` support, the default build (without `-DLASERAPP_USE_LIBRSVG=ON`) will continue to build and run using the existing Qt SVG renderer.
- If a vcpkg port fails repeatedly, search the vcpkg issues for the port name (`https://github.com/microsoft/vcpkg/issues?q=is%3Aissue+<port>`).

If you want, I can produce a PowerShell script that runs bootstrap + installs and collects logs automatically; say "make script" and I'll add it.
