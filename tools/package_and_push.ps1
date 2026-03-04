<#
.SYNOPSIS
    Non-blocking package and push workflow for AxisGlam releases.

.DESCRIPTION
    Runs the full release flow with low terminal output and log files to avoid
    VS Code UI lockups during long operations.

.PARAMETER Version
    Release version string (for example: 1.0.1).

.PARAMETER ReleaseNotes
    Release notes text for the GitHub release.

.PARAMETER BuildIos
    Also dispatch optional iOS build in the cross-platform workflow.

.PARAMETER SkipCrossPlatform
    Skip GitHub Actions cross-platform build dispatch/download.

.PARAMETER SkipReleaseCreate
    Skip creating/updating release assets in wekiwu/AxisGlam-Releases.

.PARAMETER SkipSourcePush
    Skip committing/pushing source repo changes.

.PARAMETER SkipServerPush
    Skip committing/pushing AxisGlam-Server changes.

.EXAMPLE
    .\tools\package_and_push.ps1 -Version 1.0.1 -ReleaseNotes "AxisGlam v1.0.1"
#>

param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^\d+\.\d+\.\d+(?:[-+][A-Za-z0-9\.\-]+)?$')]
    [string]$Version,

    [string]$ReleaseNotes = "AxisGlam release",

    [switch]$SkipBuild,
    [switch]$BuildIos,
    [ValidateRange(15, 300)]
    [int]$GhPollSeconds = 60,
    [ValidateRange(1, 20)]
    [int]$GhStatusPrintEvery = 5,
    [switch]$SkipCrossPlatform,
    [switch]$SkipReleaseCreate,
    [switch]$SkipSourcePush,
    [switch]$SkipServerPush
)

$ErrorActionPreference = "Stop"
$env:GH_PAGER = "cat"
$env:NO_COLOR = "1"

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
    Wait-Process -Id $proc.Id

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
    Invoke-LoggedProcess -FilePath "cmake" -Arguments @("--build", "build", "--config", "Release", "--target", "LaserApp") -WorkingDirectory $ProjectRoot -LogPrefix "01-build-release"
}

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
    & $iscc "AxisGlamInstaller.iss" *> $installerLog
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

$runId = $null
if (-not $SkipCrossPlatform) {
    Write-Step "Dispatch Cross-Platform Builds workflow"
    $workflowRef = "cross-platform-builds.yml"
    $dispatchArgs = @("workflow", "run", $workflowRef, "--repo", "wekiwu/Axis")
    if ($BuildIos) {
        $dispatchArgs += @("--field", "build_ios=true")
    }
    try {
        Invoke-LoggedProcess -FilePath "gh" -Arguments $dispatchArgs -WorkingDirectory $ProjectRoot -LogPrefix "03-gh-dispatch"
    }
    catch {
        $fallbackDispatchArgs = @("workflow", "run", "Cross-Platform Builds", "--repo", "wekiwu/Axis")
        if ($BuildIos) {
            $fallbackDispatchArgs += @("--field", "build_ios=true")
        }
        Invoke-LoggedProcess -FilePath "gh" -Arguments $fallbackDispatchArgs -WorkingDirectory $ProjectRoot -LogPrefix "03-gh-dispatch-fallback"
    }

    $runListRaw = gh run list --repo wekiwu/Axis --workflow $workflowRef --limit 1 --json databaseId,status,conclusion,url
    if (-not $runListRaw -or $runListRaw -eq "[]") {
        $runListRaw = gh run list --repo wekiwu/Axis --workflow "Cross-Platform Builds" --limit 1 --json databaseId,status,conclusion,url
    }
    $runList = $runListRaw | ConvertFrom-Json
    if (-not $runList -or -not $runList[0].databaseId) {
        throw "Unable to resolve GitHub Actions run id for Cross-Platform Builds."
    }
    $runId = $runList[0].databaseId
    Write-Host "   Run ID: $runId" -ForegroundColor Gray

    Write-Step "Wait for GitHub Actions run completion (quiet polling)"
    $pollCount = 0
    while ($true) {
        Start-Sleep -Seconds $GhPollSeconds
        $pollCount += 1
        $runViewRaw = gh run view $runId --repo wekiwu/Axis --json status,conclusion,url
        $runView = $runViewRaw | ConvertFrom-Json
        if (($pollCount % $GhStatusPrintEvery) -eq 0 -or $runView.status -eq "completed") {
            Write-Host "   Status: $($runView.status), Conclusion: $($runView.conclusion)" -ForegroundColor DarkGray
        }

        if ($runView.status -eq "completed") {
            if ($runView.conclusion -ne "success") {
                throw "Cross-platform workflow failed: $($runView.url)"
            }
            break
        }
    }

    Write-Step "Download cross-platform artifacts"
    Invoke-LoggedProcess -FilePath "gh" -Arguments @("run", "download", "$runId", "--repo", "wekiwu/Axis", "--dir", $AssetDir) -WorkingDirectory $ProjectRoot -LogPrefix "04-gh-download"
}

if (-not $SkipReleaseCreate) {
    Write-Step "Create/update GitHub release assets"
    $releaseRepo = "wekiwu/AxisGlam-Releases"
    $tag = "v$Version"

    & gh release view $tag --repo $releaseRepo 1>$null 2>$null
    if ($LASTEXITCODE -eq 0) {
        Invoke-LoggedProcess -FilePath "gh" -Arguments @("release", "delete", $tag, "--repo", $releaseRepo, "--yes", "--cleanup-tag") -WorkingDirectory $ProjectRoot -LogPrefix "05-release-delete"
    }

    $assetFiles = Get-ChildItem -Path $AssetDir -Recurse -File | ForEach-Object { $_.FullName }
    if ($assetFiles.Count -eq 0) {
        throw "No release assets found in $AssetDir"
    }

    $createArgs = @(
        "release", "create", $tag,
        "--repo", $releaseRepo,
        "--title", "AxisGlam v$Version",
        "--notes", $ReleaseNotes,
        "--latest"
    ) + $assetFiles

    Invoke-LoggedProcess -FilePath "gh" -Arguments $createArgs -WorkingDirectory $ProjectRoot -LogPrefix "06-release-create"
    Invoke-LoggedProcess -FilePath "gh" -Arguments @("release", "view", $tag, "--repo", $releaseRepo, "--json", "assets") -WorkingDirectory $ProjectRoot -LogPrefix "07-release-view"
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
