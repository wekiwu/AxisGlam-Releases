#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Build LaserApp for Android using Qt6 and Android NDK

.DESCRIPTION
    Configures and builds LaserApp for Android ARM64 (64-bit) architecture.
    Requires:
    - Qt 6.10.2+ for Android (arm64-v8a)
    - Android SDK (API 28+)
    - Android NDK (r26c or compatible)
    - CMake 3.21+
    - Ninja build tool

.PARAMETER Clean
    Perform a clean build (remove build directory first)

.PARAMETER Config
    CMake configuration (Debug or Release). Default: Release

.PARAMETER Verbose
    Show detailed CMake output

.EXAMPLE
    .\build_android.ps1 -Clean -Config Release
#>

param(
    [switch]$Clean,
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Release",
    [switch]$Verbose
)

$ErrorActionPreference = "Stop"

# Configuration
$SCRIPT_DIR = Split-Path -Parent $MyInvocation.MyCommand.Path
$BUILD_DIR = Join-Path $SCRIPT_DIR "build-android"
$ANDROID_NDK = "C:/Android/android-ndk-r26c"
$QT_PREFIX = "C:/Qt/6.10.2/android_arm64_v8a/lib/cmake"
$QT_DIR = "C:/Qt/6.10.2/android_arm64_v8a/lib/cmake/Qt6"
$CMAKE = "C:/Program Files/CMake/bin/cmake.exe"
$NINJA = "C:/Qt/Tools/Ninja/ninja.exe"

write-host "LaserApp Android Build Script" -ForegroundColor Cyan
write-host "==============================`n" -ForegroundColor Cyan

# Verify prerequisites
write-host "Checking prerequisites..." -ForegroundColor Yellow
$missing = @()

if (-not (Test-Path $CMAKE)) { $missing += "CMake (expected at $CMAKE)" }
if (-not (Test-Path $NINJA)) { $missing += "Ninja (expected at $NINJA)" }
if (-not (Test-Path (Join-Path $ANDROID_NDK "build/cmake/android.toolchain.cmake"))) { $missing += "Android NDK (expected at $ANDROID_NDK)" }
if (-not (Test-Path (Join-Path $QT_DIR "Qt6Config.cmake"))) { $missing += "Qt6 for Android (expected at $QT_PREFIX)" }

if ($missing.Count -gt 0) {
    write-host "ERROR: Missing required tools/libraries:" -ForegroundColor Red
    $missing | ForEach-Object { write-host "  - $_" -ForegroundColor Red }
    exit 1
}

write-host "  ✓ CMake found at: $CMAKE" -ForegroundColor Green
write-host "  ✓ Ninja found at: $NINJA" -ForegroundColor Green
write-host "  ✓ Android NDK found at: $ANDROID_NDK" -ForegroundColor Green
write-host "  ✓ Qt6 for Android found at: $QT_DIR" -ForegroundColor Green

# Clean if requested
if ($Clean) {
    if (Test-Path $BUILD_DIR) {
        write-host "`nCleaning build directory..." -ForegroundColor Yellow
        Remove-Item -Recurse -Force $BUILD_DIR
        write-host "  Removed: $BUILD_DIR" -ForegroundColor Green
    }
}

# Create build directory
if (-not (Test-Path $BUILD_DIR)) {
    New-Item -ItemType Directory -Path $BUILD_DIR | Out-Null
}

# Configure CMake
write-host "`nConfiguring CMake..." -ForegroundColor Yellow

$CMAKE_ARGS = @(
    "-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake",
    "-DCMAKE_ANDROID_ARCH_ABI=arm64-v8a",
    "-DCMAKE_ANDROID_PLATFORM=android-33",
    "-DCMAKE_MAKE_PROGRAM=$NINJA",
    "-DCMAKE_PREFIX_PATH=$QT_PREFIX",
    "-DQt6_DIR=$QT_DIR",
    "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH",
    "-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER",
    "-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH",
    "-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH",
    "-DLASERAPP_USE_ZINT=OFF",
    "-DQT_NO_PACKAGE_VERSION_INCOMPATIBLE_WARNING=TRUE",
    "-G", "Ninja",
    "-S", $SCRIPT_DIR,
    "-B", $BUILD_DIR
)

if ($Verbose) {
    $CMAKE_ARGS += "--debug-output"
}

write-host "  Command: & `"$CMAKE`" @(args)`n" -ForegroundColor Gray
write-host "  Arguments:" -ForegroundColor Gray
$CMAKE_ARGS | ForEach-Object { write-host "    $_" -ForegroundColor Gray }
write-host ""

& $CMAKE @CMAKE_ARGS
if ($LASTEXITCODE -ne 0) {
    write-host "`nERROR: CMake configuration failed" -ForegroundColor Red
    exit 1
}

# Build
write-host "`nBuilding (Config: $Config)..." -ForegroundColor Yellow

& $CMAKE --build $BUILD_DIR --config $Config
if ($LASTEXITCODE -ne 0) {
    write-host "`nERROR: Build failed" -ForegroundColor Red
    exit 1
}

write-host "`n✓ Build completed successfully!" -ForegroundColor Green
write-host "Build artifacts in: $BUILD_DIR`n" -ForegroundColor Cyan

# Summary
write-host "Next steps:" -ForegroundColor Yellow
write-host "  1. Use Qt Creator to deploy to device via androiddeployqt, or"
write-host "  2. Run: androiddeployqt --input $BUILD_DIR/android-LaserApp-deployment-settings.json --output $BUILD_DIR/android-build --android-platform android-33 --gradle"
