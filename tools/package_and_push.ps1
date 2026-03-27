<#
.SYNOPSIS
    Non-blocking package and push workflow for AxisGlam releases.

.DESCRIPTION
    Runs the full release flow: builds Windows (MSVC) and Android (NDK) locally,
    packages the Windows installer via Inno Setup, signs the APK, publishes
    GitHub release assets, then commits/pushes source and server repos.

.PARAMETER Version
    Release version string. Defaults to 1.0.0.

.PARAMETER ReleaseNotes
    Release notes text for the GitHub release.

.PARAMETER SkipBuild
    Skip both Windows and Android build steps (use existing artifacts).

.PARAMETER SkipInstaller
    Skip the Inno Setup installer packaging step (use existing installer artifact).

.PARAMETER SkipReleaseCreate
    Skip creating/updating release assets in wekiwu/AxisGlam-Releases.

.PARAMETER SkipSourcePush
    Skip committing/pushing source repo changes.

.PARAMETER SkipServerPush
    Skip committing/pushing AxisGlam-Server changes.

.EXAMPLE
    .\tools\package_and_push.ps1
    .\tools\package_and_push.ps1 -Version 1.0.1 -ReleaseNotes "AxisGlam v1.0.1"
#>

param(
    [string]$Version = "1.0.0",

    [string]$ReleaseNotes = "AxisGlam release",

    [switch]$SkipBuild,
    [switch]$SkipInstaller,
    [switch]$SkipReleaseCreate,
    [switch]$SkipSourcePush,
    [switch]$SkipServerPush
)

$ErrorActionPreference = "Stop"
$env:GH_PAGER = "cat"
$env:NO_COLOR = "1"

# Android signing defaults (can be overridden by pre-set environment variables)
$defaultKeystore = "C:\keystore\user.keystore"
if (-not $env:KEYSTORE -and -not $env:ANDROID_KEYSTORE -and (Test-Path $defaultKeystore)) {
    $env:KEYSTORE = $defaultKeystore
}
if (-not $env:KEYSTORE_PASS -and -not $env:ANDROID_KEYSTORE_PASSWORD) {
    $env:KEYSTORE_PASS = "Ihaveacar2006"
}
if (-not $env:KEY_PASS -and -not $env:ANDROID_KEY_PASSWORD) {
    $env:KEY_PASS = "Ihaveacar2006"
}

$ProjectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$ServerRoot = Join-Path $ProjectRoot "server\AxisGlam-Server"
$Timestamp = Get-Date -Format "yyyyMMdd-HHmmss"
$LogDir = Join-Path $ProjectRoot "logs\release-v$Version-$Timestamp"
$AssetDir = Join-Path $ProjectRoot "release_assets\v$Version"

New-Item -ItemType Directory -Path $LogDir -Force | Out-Null
New-Item -ItemType Directory -Path $AssetDir -Force | Out-Null

function Write-Step {
    param([string]$Message)
    Write-Host "`n==> $Message" -ForegroundColor Cyan
}

function Invoke-LoggedProcess {
    param(
        [Parameter(Mandatory = $true)]
        [string]$FilePath,
        [Parameter(Mandatory = $true)]
        [string[]]$Arguments,
        [Parameter(Mandatory = $true)]
        [string]$WorkingDirectory,
        [Parameter(Mandatory = $true)]
        [string]$LogPrefix
    )

    $stdoutPath = Join-Path $LogDir "$LogPrefix.stdout.log"
    $stderrPath = Join-Path $LogDir "$LogPrefix.stderr.log"

    $proc = Start-Process -FilePath $FilePath -ArgumentList $Arguments -WorkingDirectory $WorkingDirectory -NoNewWindow -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath -PassThru
    $proc.WaitForExit()

    if ($proc.ExitCode -ne 0) {
        throw "Command failed: $FilePath $($Arguments -join ' ')`nCheck logs:`n$stdoutPath`n$stderrPath"
    }

    Write-Host "   Completed: $FilePath" -ForegroundColor Green
    Write-Host "   Log: $stdoutPath" -ForegroundColor DarkGray
}

function Assert-RepoRemote {
    param(
        [Parameter(Mandatory = $true)]
        [string]$RepoPath,
        [Parameter(Mandatory = $true)]
        [string]$ExpectedRemoteSubstr
    )

    Push-Location $RepoPath
    try {
        $remotes = git remote -v
        if (-not ($remotes -match [Regex]::Escape($ExpectedRemoteSubstr))) {
            throw "Unexpected git remote for $RepoPath. Expected to contain '$ExpectedRemoteSubstr'."
        }
    }
    finally {
        Pop-Location
    }
}

function Commit-And-Push-IfNeeded {
    param(
        [Parameter(Mandatory = $true)]
        [string]$RepoPath,
        [Parameter(Mandatory = $true)]
        [string]$CommitMessage
    )

    Push-Location $RepoPath
    try {
        git add -A
        & git diff --cached --quiet
        if ($LASTEXITCODE -eq 0) {
            Write-Host "   No changes to commit in $RepoPath" -ForegroundColor Yellow
            return
        }

        git commit -m $CommitMessage
        git push
        Write-Host "   Pushed: $RepoPath" -ForegroundColor Green
    }
    finally {
        Pop-Location
    }
}

Write-Host "AxisGlam package-and-push (non-blocking)" -ForegroundColor Cyan
Write-Host "Version: v$Version" -ForegroundColor Cyan
Write-Host "Logs: $LogDir" -ForegroundColor Cyan

Assert-RepoRemote -RepoPath $ProjectRoot -ExpectedRemoteSubstr "wekiwu/Axis"
if (Test-Path $ServerRoot) {
    Assert-RepoRemote -RepoPath $ServerRoot -ExpectedRemoteSubstr "wekiwu/AxisGlam-Server"
}

if ($SkipBuild) {
    Write-Step "Skip Windows desktop build"
    Write-Host "   Using existing build output." -ForegroundColor Yellow
}
else {
    Write-Step "Build Windows desktop (Release)"
    # Run cmake directly so it inherits the current session's PATH (where Qt's cmake lives)
    $cmakeBuildLog = Join-Path $LogDir "01-build-release.stdout.log"
    Push-Location $ProjectRoot
    try {
        cmake --build build --config Release --target LaserApp 2>&1 | Tee-Object -FilePath $cmakeBuildLog
        if ($LASTEXITCODE -ne 0) {
            throw "Windows build failed. Check log: $cmakeBuildLog"
        }
    }
    finally {
        Pop-Location
    }
    Write-Host "   Completed: cmake --build" -ForegroundColor Green
}

if ($SkipInstaller) {
    Write-Step "Skip installer packaging"
    Write-Host "   Using existing installer artifact." -ForegroundColor Yellow
} else {
Write-Step "Build installer"
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) {
    $iscc = "${env:ProgramFiles}\Inno Setup 6\ISCC.exe"
}
if (-not (Test-Path $iscc)) {
    throw "Inno Setup compiler (ISCC.exe) not found."
}
$installerLog = Join-Path $LogDir "02-installer.stdout.log"
Push-Location $ProjectRoot
try {
    & $iscc "AxisGlamInstaller.iss" 2>&1 | Tee-Object -FilePath $installerLog
    if ($LASTEXITCODE -ne 0) {
        throw "Installer build failed. Check log: $installerLog"
    }
}
finally {
    Pop-Location
}
Write-Host "   Completed: ISCC" -ForegroundColor Green
Write-Host "   Log: $installerLog" -ForegroundColor DarkGray

$installerPath = Join-Path $ProjectRoot "installer\AxisGlamSetup.exe"
if (-not (Test-Path $installerPath)) {
    throw "Installer output not found at $installerPath"
}
Copy-Item $installerPath -Destination (Join-Path $AssetDir "AxisGlamSetup.exe") -Force
} # end else ($SkipInstaller)

Write-Step "Build Android (local, Release)"
$androidBuildScript = Join-Path $ProjectRoot "build_android.ps1"
if (-not $SkipBuild) {
    & powershell.exe -ExecutionPolicy Bypass -File $androidBuildScript -Config Release
    if ($LASTEXITCODE -ne 0) {
        throw "Android build failed. Check output above."
    }
}

# Copy signed APK into release assets
$signedApk = Join-Path $ProjectRoot "AxisGlam-android-arm64.apk"
if (Test-Path $signedApk) {
    Copy-Item $signedApk -Destination (Join-Path $AssetDir "AxisGlam-android-arm64.apk") -Force
    Write-Host "   Copied: AxisGlam-android-arm64.apk" -ForegroundColor Green
} else {
    Write-Host "   WARNING: Signed APK not found at $signedApk - skipping copy" -ForegroundColor Yellow
}

if (-not $SkipReleaseCreate) {
    Write-Step "Create/update GitHub release assets"

    # Ensure gh CLI is available; install via winget if missing
    if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
        Write-Host "   gh CLI not found. Attempting install via winget..." -ForegroundColor Yellow
        if (Get-Command winget -ErrorAction SilentlyContinue) {
            winget install --id GitHub.cli --silent --accept-package-agreements --accept-source-agreements
            # Refresh PATH so gh is findable in this session
            $env:PATH = [System.Environment]::GetEnvironmentVariable("PATH", "Machine") + ";" +
                        [System.Environment]::GetEnvironmentVariable("PATH", "User")
        }
        if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
            Write-Host "   WARNING: gh CLI still not found. Skipping GitHub release step." -ForegroundColor Yellow
            Write-Host "   Install manually: winget install GitHub.cli  OR  https://cli.github.com/" -ForegroundColor Yellow
            Write-Host "   Then re-run with: .\tools\package_and_push.ps1 -SkipBuild" -ForegroundColor Yellow
            $SkipReleaseCreate = $true
        }
    }
}

if (-not $SkipReleaseCreate) {
    $releaseRepo = "wekiwu/AxisGlam-Releases"
    $tag = "v$Version"

    # Ensure gh is authenticated
    & gh auth status 2>&1 | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Write-Host "   gh CLI is not authenticated. Run: gh auth login" -ForegroundColor Yellow
        Write-Host "   Then re-run with: .\tools\package_and_push.ps1 -SkipBuild" -ForegroundColor Yellow
        Write-Host "   Skipping GitHub release step." -ForegroundColor Yellow
        $SkipReleaseCreate = $true
    }
}

if (-not $SkipReleaseCreate) {
    $releaseRepo = "wekiwu/AxisGlam-Releases"
    $tag = "v$Version"
    $releaseLog = Join-Path $LogDir "05-release.log"

    # Delete existing release+tag if present (non-fatal if it doesn't exist)
    # Temporarily allow errors so stderr from a missing release doesn't throw
    $prevEAP = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & gh release view $tag --repo $releaseRepo *>$null
    $releaseExists = ($LASTEXITCODE -eq 0)
    $ErrorActionPreference = $prevEAP

    if ($releaseExists) {
        Write-Host "   Deleting existing release $tag..." -ForegroundColor Yellow
        $prevEAP2 = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        & gh release delete $tag --repo $releaseRepo --yes --cleanup-tag 2>&1 | Tee-Object -FilePath $releaseLog
        $ErrorActionPreference = $prevEAP2
        if ($LASTEXITCODE -ne 0) {
            Write-Host "   WARNING: delete returned non-zero - continuing" -ForegroundColor Yellow
        }
    }

    $assetFiles = Get-ChildItem -Path $AssetDir -Recurse -File | ForEach-Object { $_.FullName }
    if ($assetFiles.Count -eq 0) {
        throw "No release assets found in $AssetDir"
    }

    Write-Host "   Creating release $tag with $($assetFiles.Count) asset(s)..." -ForegroundColor Yellow
    & gh release create $tag `
        --repo $releaseRepo `
        --title "AxisGlam v$Version" `
        --notes $ReleaseNotes `
        --latest `
        @assetFiles 2>&1 | Tee-Object -FilePath $releaseLog -Append
    if ($LASTEXITCODE -ne 0) {
        throw "gh release create failed. Check log: $releaseLog"
    }

    Write-Host "   Release created:" -ForegroundColor Green
    & gh release view $tag --repo $releaseRepo --json "assets" 2>&1 | Tee-Object -FilePath $releaseLog -Append
}

if (-not $SkipSourcePush) {
    Write-Step "Commit/push source repo"
    Commit-And-Push-IfNeeded -RepoPath $ProjectRoot -CommitMessage "Release v$Version"
}

if (-not $SkipServerPush -and (Test-Path $ServerRoot)) {
    Write-Step "Commit/push server repo"
    Commit-And-Push-IfNeeded -RepoPath $ServerRoot -CommitMessage "Update downloads for v$Version"
}

Write-Host "`nRelease flow finished successfully." -ForegroundColor Green
Write-Host "Assets: $AssetDir" -ForegroundColor Green
Write-Host "Logs: $LogDir" -ForegroundColor Green
