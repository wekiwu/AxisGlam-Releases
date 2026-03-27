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
$ANDROID_SDK = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } elseif ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "C:/Android/Sdk" }
$ANDROID_NDK = "C:/Android/android-ndk-r26c"
$QT_PREFIX = "C:/Qt/6.10.2/android_arm64_v8a/lib/cmake"
$QT_DIR = "C:/Qt/6.10.2/android_arm64_v8a/lib/cmake/Qt6"
$QT_HOST_PATH = "C:/Qt/6.10.2/msvc2022_64"
$QT_HOST_CMAKE_DIR = "$QT_HOST_PATH/lib/cmake"
$QT_HOSTINFO_DIR = "$QT_HOST_CMAKE_DIR/Qt6HostInfo"
$QT_CORETOOLS_DIR = "$QT_HOST_CMAKE_DIR/Qt6CoreTools"
$CMAKE = "C:/Program Files/CMake/bin/cmake.exe"
$NINJA = "C:/Qt/Tools/Ninja/ninja.exe"

# Auto-detect Android SDK from common locations if not already set
$sdkCandidates = @()
if ($env:ANDROID_SDK_ROOT) { $sdkCandidates += $env:ANDROID_SDK_ROOT }
if ($env:ANDROID_HOME) { $sdkCandidates += $env:ANDROID_HOME }
if ($env:LOCALAPPDATA) { $sdkCandidates += Join-Path $env:LOCALAPPDATA 'Android/Sdk' }
$sdkCandidates += 'C:/Android/Sdk','C:/Android/sdk'
$foundSdk = $sdkCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($foundSdk) { $ANDROID_SDK = $foundSdk }

# Auto-detect Android NDK from common locations (including SDK's ndk folder)
$ndkCandidates = @()
if ($env:ANDROID_NDK_HOME) { $ndkCandidates += $env:ANDROID_NDK_HOME }
if ($env:ANDROID_NDK_ROOT) { $ndkCandidates += $env:ANDROID_NDK_ROOT }
$ndkCandidates += 'C:/Android/android-ndk-r26c'
if (Test-Path (Join-Path $ANDROID_SDK 'ndk')) {
    $ndkVersions = Get-ChildItem -Path (Join-Path $ANDROID_SDK 'ndk') -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending
    if ($ndkVersions -and $ndkVersions.Count -gt 0) { $ndkCandidates += (Join-Path $ANDROID_SDK ('ndk\' + $ndkVersions[0].Name)) }
}
$foundNdk = $ndkCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($foundNdk) { $ANDROID_NDK = $foundNdk }

# Try to find ninja on PATH if the configured path doesn't exist
if (-not (Test-Path $NINJA)) {
    try {
        $whereNinja = (Where-Object { $_ } -InputObject (cmd /c where ninja 2>$null) ) -join ''
    } catch {
        $whereNinja = $null
    }
    if ($whereNinja) { $NINJA = $whereNinja.Trim() }
}

write-host "LaserApp Android Build Script" -ForegroundColor Cyan
write-host "==============================`n" -ForegroundColor Cyan

# Verify prerequisites
write-host "Checking prerequisites..." -ForegroundColor Yellow
$missing = @()

if (-not (Test-Path $CMAKE)) { $missing += "CMake (expected at $CMAKE)" }
if (-not (Test-Path $NINJA)) { $missing += "Ninja (expected at $NINJA)" }
if (-not (Test-Path (Join-Path $ANDROID_SDK "build-tools"))) { $missing += "Android SDK build-tools (expected under $ANDROID_SDK)" }
if (-not (Test-Path (Join-Path $ANDROID_NDK "build/cmake/android.toolchain.cmake"))) { $missing += "Android NDK (expected at $ANDROID_NDK)" }
if (-not (Test-Path (Join-Path $QT_DIR "Qt6Config.cmake"))) { $missing += "Qt6 for Android (expected at $QT_PREFIX)" }

if ($missing.Count -gt 0) {
    write-host "ERROR: Missing required tools/libraries:" -ForegroundColor Red
    $missing | ForEach-Object { write-host "  - $_" -ForegroundColor Red }
    exit 1
}

write-host "  [OK] CMake found at: $CMAKE" -ForegroundColor Green
write-host "  [OK] Ninja found at: $NINJA" -ForegroundColor Green
write-host "  [OK] Android SDK found at: $ANDROID_SDK" -ForegroundColor Green
write-host "  [OK] Android NDK found at: $ANDROID_NDK" -ForegroundColor Green
write-host "  [OK] Qt6 for Android found at: $QT_DIR" -ForegroundColor Green
if (Test-Path $QT_HOST_CMAKE_DIR) {
    write-host "  [OK] Qt6 host tools found at: $QT_HOST_PATH" -ForegroundColor Green
} else {
    write-host "  [WARN] Qt6 host tools not found at: $QT_HOST_PATH (Android configure may fail)" -ForegroundColor Yellow
}

# Auto-fetch KDAB/android_openssl if not present (required for HTTPS on Android)
$OPENSSL_DIR = Join-Path $SCRIPT_DIR "third_party\android_openssl"
if (-not (Test-Path (Join-Path $OPENSSL_DIR "android_openssl.cmake"))) {
    write-host "`nFetching KDAB/android_openssl (required for TLS/HTTPS)..." -ForegroundColor Yellow
    git clone --depth 1 https://github.com/KDAB/android_openssl.git $OPENSSL_DIR 2>&1 | Out-Null
    if (-not (Test-Path (Join-Path $OPENSSL_DIR "android_openssl.cmake"))) {
        write-host "  ERROR: Failed to clone KDAB/android_openssl" -ForegroundColor Red
        exit 1
    }
    write-host "  [OK] Android OpenSSL fetched" -ForegroundColor Green
} else {
    write-host "  [OK] Android OpenSSL found at: $OPENSSL_DIR" -ForegroundColor Green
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

# Guard against stale CMake cache with wrong Android ABI (e.g., armeabi-v7a)
$cacheFile = Join-Path $BUILD_DIR "CMakeCache.txt"
if (Test-Path $cacheFile) {
    $cachedAbiLine = Select-String -Path $cacheFile -Pattern '^CMAKE_ANDROID_ARCH_ABI:.*=' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cachedAbiLine) {
        $cachedAbi = ($cachedAbiLine.Line -split '=', 2)[1].Trim()
        if ($cachedAbi -and $cachedAbi -ne "arm64-v8a") {
            write-host "`nDetected stale Android ABI in cache: $cachedAbi" -ForegroundColor Yellow
            write-host "Resetting Android build cache to enforce arm64-v8a..." -ForegroundColor Yellow
            Remove-Item -Recurse -Force $BUILD_DIR
            New-Item -ItemType Directory -Path $BUILD_DIR | Out-Null
        }
    }
}

# Configure CMake
write-host "`nConfiguring CMake..." -ForegroundColor Yellow

# Ensure Qt/CMake Android helpers see SDK paths in this process
$env:ANDROID_SDK_ROOT = $ANDROID_SDK
$env:ANDROID_HOME = $ANDROID_SDK

$CMAKE_ARGS = @(
    "-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake",
    "-DCMAKE_ANDROID_ARCH_ABI=arm64-v8a",
    "-DANDROID_ABI=arm64-v8a",
    "-DANDROID_SDK_ROOT=$ANDROID_SDK",
    "-DANDROID_HOME=$ANDROID_SDK",
    "-DANDROID_PLATFORM=android-33",
    "-DQT_ANDROID_ABIS=arm64-v8a",
    "-DCMAKE_ANDROID_PLATFORM=android-33",
    "-DCMAKE_MAKE_PROGRAM=$NINJA",
    "-DCMAKE_PREFIX_PATH=$QT_PREFIX",
    "-DQt6_DIR=$QT_DIR",
    "-DQT_HOST_PATH=$QT_HOST_PATH",
    "-DQT_HOST_PATH_CMAKE_DIR=$QT_HOST_CMAKE_DIR",
    "-DQt6HostInfo_DIR=$QT_HOSTINFO_DIR",
    "-DQt6CoreTools_DIR=$QT_CORETOOLS_DIR",
    "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH",
    "-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER",
    "-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH",
    "-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH",
    "-DLASERAPP_USE_ZINT=OFF",
    "-DLASERAPP_USE_ONNXRUNTIME=ON",
    "-DQT_NO_PACKAGE_VERSION_INCOMPATIBLE_WARNING=TRUE",
    "-G", "Ninja",
    "-S", $SCRIPT_DIR,
    "-B", $BUILD_DIR
)

if ($Verbose) {
    $CMAKE_ARGS += "--debug-output"
}

write-host ('  Command: {0} <args>' -f $CMAKE) -ForegroundColor Gray
write-host '  Arguments:' -ForegroundColor Gray
$CMAKE_ARGS | ForEach-Object { write-host ('    {0}' -f $_) -ForegroundColor Gray }
write-host ''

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

write-host ''
write-host 'Build completed successfully!' -ForegroundColor Green
write-host ('Build artifacts in: {0}' -f $BUILD_DIR) -ForegroundColor Cyan
write-host ''

# ── Zipalign & Sign ──────────────────────────────────────────────────────────
# Signing configuration (auto-detected and/or configurable via environment)
# Supported env vars:
#   ANDROID_KEYSTORE or KEYSTORE: absolute path to keystore file
#   KEY_ALIAS: key alias inside keystore (fallback: wekiwu)
#   KEYSTORE_PASS or ANDROID_KEYSTORE_PASSWORD: keystore password
#   KEY_PASS or ANDROID_KEY_PASSWORD: key password (falls back to keystore password)

# Candidate keystore locations (env > repo-local > common system paths)
$keystoreCandidates = @()
if ($env:ANDROID_KEYSTORE) { $keystoreCandidates += $env:ANDROID_KEYSTORE }
if ($env:KEYSTORE) { $keystoreCandidates += $env:KEYSTORE }
$keystoreCandidates += (Join-Path $SCRIPT_DIR 'keystore\user.keystore')
$keystoreCandidates += 'C:\keystore\user.keystore','D:\keystore\user.keystore'
$KEYSTORE = $keystoreCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1

$KEY_ALIAS = if ($env:KEY_ALIAS) { $env:KEY_ALIAS } else { 'wekiwu' }
# Support separate keystore and key passwords.
$KEYSTORE_PASS = if ($env:KEYSTORE_PASS) {
    $env:KEYSTORE_PASS
} elseif ($env:ANDROID_KEYSTORE_PASSWORD) {
    $env:ANDROID_KEYSTORE_PASSWORD
} elseif ($env:KEY_PASS) {
    $env:KEY_PASS
} elseif ($env:ANDROID_KEY_PASSWORD) {
    $env:ANDROID_KEY_PASSWORD
} else {
    $null
}

$KEY_PASS = if ($env:KEY_PASS) {
    $env:KEY_PASS
} elseif ($env:ANDROID_KEY_PASSWORD) {
    $env:ANDROID_KEY_PASSWORD
} else {
    $KEYSTORE_PASS
}

$UNSIGNED_APK  = Join-Path $BUILD_DIR "android-build\build\outputs\apk\release\android-build-release-unsigned.apk"
$ALIGNED_APK   = Join-Path $BUILD_DIR "aligned-new.apk"
$SIGNED_APK    = Join-Path $SCRIPT_DIR "AxisGlam-android-arm64.apk"

# Find latest build-tools
$BUILD_TOOLS_DIR = Get-ChildItem (Join-Path $ANDROID_SDK "build-tools") -Directory |
    Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
$ZIPALIGN = Join-Path $BUILD_TOOLS_DIR "zipalign.exe"
$APKSIGNER = Join-Path $BUILD_TOOLS_DIR "apksigner.bat"

if (-not (Test-Path $UNSIGNED_APK)) {
    write-host "`nERROR: Unsigned APK not found at: $UNSIGNED_APK" -ForegroundColor Red
    write-host "The Gradle build may not have produced an APK. Check the build output above." -ForegroundColor Red
    exit 1
}

if (-not (Test-Path $KEYSTORE)) {
    write-host "`nWARNING: Keystore not found at: $KEYSTORE" -ForegroundColor Yellow
    write-host "Skipping signing. To sign manually, run:" -ForegroundColor Yellow
    write-host "  $ZIPALIGN -f -v 4 `"$UNSIGNED_APK`" `"$ALIGNED_APK`"" -ForegroundColor Gray
    write-host "  $APKSIGNER sign --ks `"$KEYSTORE`" --ks-key-alias $KEY_ALIAS --out `"$SIGNED_APK`" `"$ALIGNED_APK`"" -ForegroundColor Gray
    exit 0
}

if ([string]::IsNullOrWhiteSpace($KEYSTORE_PASS)) {
    write-host "`nERROR: Missing keystore password." -ForegroundColor Red
    write-host "Set KEYSTORE_PASS (or ANDROID_KEYSTORE_PASSWORD)." -ForegroundColor Yellow
    exit 1
}

if ([string]::IsNullOrWhiteSpace($KEY_PASS)) {
    write-host "`nERROR: Missing key password." -ForegroundColor Red
    write-host "Set KEY_PASS (or ANDROID_KEY_PASSWORD), or leave it unset to reuse KEYSTORE_PASS." -ForegroundColor Yellow
    exit 1
}

write-host "`nZipaligning APK..." -ForegroundColor Yellow
& $ZIPALIGN -f 4 $UNSIGNED_APK $ALIGNED_APK
if ($LASTEXITCODE -ne 0) {
    write-host "ERROR: zipalign failed" -ForegroundColor Red
    exit 1
}
write-host "  [OK] Aligned: $ALIGNED_APK" -ForegroundColor Green

write-host "`nSigning APK..." -ForegroundColor Yellow
& $APKSIGNER sign --ks $KEYSTORE --ks-key-alias $KEY_ALIAS --ks-pass "pass:$KEYSTORE_PASS" --key-pass "pass:$KEY_PASS" --out $SIGNED_APK $ALIGNED_APK
if ($LASTEXITCODE -ne 0) {
    write-host "ERROR: apksigner failed" -ForegroundColor Red
    write-host "Hint: This often means alias/password mismatch." -ForegroundColor Yellow
    write-host "  KEY_ALIAS=$KEY_ALIAS" -ForegroundColor Yellow
    write-host "  Ensure KEYSTORE_PASS matches the keystore and KEY_PASS matches alias '$KEY_ALIAS'." -ForegroundColor Yellow
    exit 1
}
write-host "  [OK] Signed: $SIGNED_APK" -ForegroundColor Green

# Verify signature
write-host "`nVerifying signature..." -ForegroundColor Yellow
& $APKSIGNER verify --verbose $SIGNED_APK
if ($LASTEXITCODE -eq 0) {
    write-host "  [OK] Signature valid" -ForegroundColor Green
} else {
    write-host "  [WARN] Signature verification returned non-zero" -ForegroundColor Yellow
}

$apkSize = [math]::Round((Get-Item $SIGNED_APK).Length / 1MB, 1)
write-host "`n=============================" -ForegroundColor Cyan
write-host "Android build complete!" -ForegroundColor Cyan
write-host "  APK: $SIGNED_APK ($apkSize MB)" -ForegroundColor Cyan
write-host "=============================" -ForegroundColor Cyan
