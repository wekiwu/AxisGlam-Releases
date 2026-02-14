#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Build LaserApp for Windows Desktop using Qt6 and MSVC

.DESCRIPTION
    Configures and builds LaserApp for Windows desktop using Qt6 and MSVC compiler.
    Requires:
    - Qt 6.10.2+ for Windows (MSVC 2022)
    - Visual Studio 2022 or MSVC Build Tools
    - CMake 3.21+
    - Ninja build tool (optional, uses default build system if not found)

.PARAMETER Clean
    Perform a clean build (remove build directory first)

.PARAMETER Config
    CMake configuration (Debug or Release). Default: Release

.PARAMETER Verbose
    Show detailed CMake output

.PARAMETER UseNinja
    Use Ninja as the build generator instead of default build system

.EXAMPLE
    .\build_desktop.ps1 -Clean -Config Release
    .\build_desktop.ps1 -UseNinja
#>

param(
    [switch]$Clean,
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Release",
    [switch]$Verbose,
    [switch]$UseNinja
)

$ErrorActionPreference = "Stop"

# Configuration
$SCRIPT_DIR = Split-Path -Parent $MyInvocation.MyCommand.Path
$BUILD_DIR = Join-Path $SCRIPT_DIR "build-desktop"
$QT_PREFIX = "C:/Qt/6.10.2/msvc2022_64"
$CMAKE = "C:/Qt/Tools/CMake_64/bin/cmake.exe"
$NINJA = "C:/Qt/Tools/Ninja/ninja.exe"

write-host "LaserApp Desktop Build Script" -ForegroundColor Cyan
write-host "==============================`n" -ForegroundColor Cyan

# Verify prerequisites
write-host "Checking prerequisites..." -ForegroundColor Yellow
$missing = @()

if (-not (Test-Path $CMAKE)) { $missing += "CMake (expected at $CMAKE)" }
if (-not (Test-Path $QT_PREFIX)) { $missing += "Qt6 for Windows (expected at $QT_PREFIX)" }

if ($UseNinja -and -not (Test-Path $NINJA)) {
    write-host "  ⚠ Ninja not found at $NINJA, will use default build system" -ForegroundColor Yellow
    $UseNinja = $false
}

if ($missing.Count -gt 0) {
    write-host "ERROR: Missing required tools/libraries:" -ForegroundColor Red
    $missing | ForEach-Object { write-host "  - $_" -ForegroundColor Red }
    write-host "`nTo install:" -ForegroundColor Yellow
    write-host "  1. Download and run Qt Installer from https://www.qt.io/download-open-source" -ForegroundColor Yellow
    write-host "  2. Install Qt 6.10.2 for MSVC 2022 (64-bit)" -ForegroundColor Yellow
    write-host "  3. Install CMake 3.21+ from Qt Installer" -ForegroundColor Yellow
    exit 1
}

write-host "  ✓ CMake found at: $CMAKE" -ForegroundColor Green
write-host "  ✓ Qt6 for Windows found at: $QT_PREFIX" -ForegroundColor Green
if ($UseNinja) {
    write-host "  ✓ Ninja found at: $NINJA" -ForegroundColor Green
}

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
    "-DCMAKE_PREFIX_PATH=$QT_PREFIX",
    "-DCMAKE_BUILD_TYPE=$Config"
)

if ($UseNinja) {
    $CMAKE_ARGS += "-G", "Ninja"
} else {
    # Default to Visual Studio generator on Windows
    $CMAKE_ARGS += "-G", "Visual Studio 17 2022"
}

$CMAKE_ARGS += @(
    "-S", $SCRIPT_DIR,
    "-B", $BUILD_DIR
)

if ($Verbose) {
    $CMAKE_ARGS += "--debug-output"
}

write-host "  Generator: $(if ($UseNinja) { 'Ninja' } else { 'Visual Studio 17 2022' })" -ForegroundColor Gray
write-host "  Config: $Config" -ForegroundColor Gray
write-host ""

& $CMAKE @CMAKE_ARGS
if ($LASTEXITCODE -ne 0) {
    write-host "`nERROR: CMake configuration failed" -ForegroundColor Red
    exit 1
}

# Build
write-host "`nBuilding (Config: $Config)..." -ForegroundColor Yellow

if ($UseNinja) {
    & $CMAKE --build $BUILD_DIR
} else {
    & $CMAKE --build $BUILD_DIR --config $Config
}

if ($LASTEXITCODE -ne 0) {
    write-host "`nERROR: Build failed" -ForegroundColor Red
    exit 1
}

write-host "`n✓ Build completed successfully!" -ForegroundColor Green
write-host "Build artifacts in: $BUILD_DIR`n" -ForegroundColor Cyan

# Find the executable
$exe = Get-ChildItem -Recurse -Path $BUILD_DIR -Filter "LaserApp.exe" | Select-Object -First 1
if ($exe) {
    write-host "Executable: $($exe.FullName)" -ForegroundColor Green
    write-host "`nYou can now run the application with:" -ForegroundColor Yellow
    write-host "  & `"$($exe.FullName)`"" -ForegroundColor Gray
}
