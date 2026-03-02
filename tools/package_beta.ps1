<#
.SYNOPSIS
    Packages AxisGlam for beta distribution.

.DESCRIPTION
    Builds the Release target, gathers all deployed files from build/Release,
    and creates a timestamped ZIP ready to share with beta testers.

.PARAMETER SkipBuild
    Skip the CMake build step (use existing build output).

.PARAMETER Version
    Version string for the ZIP filename (default: "beta").

.PARAMETER OutputDir
    Where to place the final ZIP (default: dist/).

.EXAMPLE
    .\tools\package_beta.ps1
    .\tools\package_beta.ps1 -Version "0.2.0-beta.1" -SkipBuild
#>

param(
    [switch]$SkipBuild,
    [string]$Version = "beta",
    [string]$OutputDir = "dist"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Push-Location $ProjectRoot

try {
    $BuildDir   = Join-Path $ProjectRoot "build"
    $ReleaseDir = Join-Path $BuildDir "Release"
    $ExePath    = Join-Path $ReleaseDir "AxisGlam.exe"
    $Timestamp  = Get-Date -Format "yyyyMMdd"
    $ZipName    = "AxisGlam-$Version-$Timestamp-win64.zip"
    $StageDir   = Join-Path $BuildDir "_package_staging"

    Write-Host ""
    Write-Host "============================================" -ForegroundColor Cyan
    Write-Host "  AxisGlam Beta Packager" -ForegroundColor Cyan
    Write-Host "============================================" -ForegroundColor Cyan
    Write-Host ""

    # --- Step 1: Build ---
    if (-not $SkipBuild) {
        Write-Host "[1/4] Building Release..." -ForegroundColor Yellow
        $buildResult = & cmake --build build --config Release --target LaserApp 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Host "BUILD FAILED:" -ForegroundColor Red
            $buildResult | Write-Host
            exit 1
        }
        Write-Host "  Build succeeded." -ForegroundColor Green
    } else {
        Write-Host "[1/4] Skipping build (using existing output)." -ForegroundColor DarkGray
    }

    # --- Step 2: Verify output exists ---
    Write-Host "[2/4] Verifying build output..." -ForegroundColor Yellow
    if (-not (Test-Path $ExePath)) {
        Write-Host "  ERROR: $ExePath not found. Run without -SkipBuild." -ForegroundColor Red
        exit 1
    }

    $exeSize = (Get-Item $ExePath).Length / 1MB
    Write-Host "  AxisGlam.exe found ($([math]::Round($exeSize, 1)) MB)" -ForegroundColor Green

    # --- Step 3: Stage files ---
    Write-Host "[3/4] Staging deployment files..." -ForegroundColor Yellow

    if (Test-Path $StageDir) {
        Remove-Item $StageDir -Recurse -Force
    }
    $AppDir = Join-Path $StageDir "AxisGlam"
    New-Item -ItemType Directory -Path $AppDir -Force | Out-Null

    # Copy everything from build/Release/ (windeployqt + POST_BUILD have already populated it)
    $items = Get-ChildItem $ReleaseDir
    $excludePatterns = @("*.pdb", "*.ilk", "*.exp", "*.lib", "*.obj", "_package_staging")

    foreach ($item in $items) {
        $skip = $false
        foreach ($pat in $excludePatterns) {
            if ($item.Name -like $pat) { $skip = $true; break }
        }
        if ($item.Name -eq "_package_staging") { $skip = $true }
        if (-not $skip) {
            if ($item.PSIsContainer) {
                Copy-Item $item.FullName -Destination (Join-Path $AppDir $item.Name) -Recurse -Force
            } else {
                Copy-Item $item.FullName -Destination $AppDir -Force
            }
        }
    }

    # Count what we staged
    $fileCount = (Get-ChildItem $AppDir -Recurse -File).Count
    Write-Host "  Staged $fileCount files." -ForegroundColor Green

    # Verify critical files
    $critical = @(
        "AxisGlam.exe",
        "Qt6Core.dll",
        "Qt6Widgets.dll",
        "onnxruntime.dll"
    )
    $missing = @()
    foreach ($f in $critical) {
        if (-not (Test-Path (Join-Path $AppDir $f))) {
            $missing += $f
        }
    }
    if ($missing.Count -gt 0) {
        Write-Host "  WARNING: Missing critical files: $($missing -join ', ')" -ForegroundColor Red
        Write-Host "  The deploy target may not have run. Try building without -SkipBuild." -ForegroundColor Red
    }

    # Check for AI models
    $aiModelsDir = Join-Path $AppDir "ai_models"
    if (Test-Path $aiModelsDir) {
        $modelCount = (Get-ChildItem $aiModelsDir -Filter "*.onnx").Count
        Write-Host "  AI models: $modelCount .onnx files included." -ForegroundColor Green
    } else {
        Write-Host "  NOTE: No ai_models/ directory found (AI features won't work)." -ForegroundColor DarkYellow
    }

    # --- Step 4: Create ZIP ---
    Write-Host "[4/4] Creating ZIP archive..." -ForegroundColor Yellow

    $distDir = Join-Path $ProjectRoot $OutputDir
    if (-not (Test-Path $distDir)) {
        New-Item -ItemType Directory -Path $distDir -Force | Out-Null
    }
    $ZipPath = Join-Path $distDir $ZipName

    if (Test-Path $ZipPath) {
        Remove-Item $ZipPath -Force
    }

    Compress-Archive -Path $AppDir -DestinationPath $ZipPath -CompressionLevel Optimal
    $zipSize = (Get-Item $ZipPath).Length / 1MB

    # Cleanup staging
    Remove-Item $StageDir -Recurse -Force

    # --- Done ---
    Write-Host ""
    Write-Host "============================================" -ForegroundColor Green
    Write-Host "  Package created successfully!" -ForegroundColor Green
    Write-Host "============================================" -ForegroundColor Green
    Write-Host ""
    Write-Host "  File: $ZipPath"
    Write-Host "  Size: $([math]::Round($zipSize, 1)) MB"
    Write-Host ""
    Write-Host "  To distribute:" -ForegroundColor Cyan
    Write-Host "    1. Upload the ZIP to a GitHub Release or file share"
    Write-Host "    2. Generate beta keys:  python tools/generate_beta_key.py --tier pro"
    Write-Host "    3. Send testers the ZIP + their key"
    Write-Host ""

} finally {
    Pop-Location
}
