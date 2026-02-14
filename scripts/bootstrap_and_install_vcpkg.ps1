<#
Helper script: bootstraps vcpkg (if needed), installs pkgconf, cairo, and librsvg
for the `x64-windows` triplet and collects logs into `C:\vcpkg\logs\LaserApp`.

Run from an elevated PowerShell prompt:
  .\scripts\bootstrap_and_install_vcpkg.ps1

Options:
  -Triplet <string>   : vcpkg triplet to use (default: x64-windows)
#>

[CmdletBinding()]
param(
    [string]$Triplet = "x64-windows"
)

function Write-Header($msg) {
    Write-Host "==> $msg" -ForegroundColor Cyan
}

try {
    $vcpkgRoot = "C:\vcpkg"
    if (-not (Test-Path $vcpkgRoot)) {
        Write-Header "Cloning vcpkg into $vcpkgRoot"
        git clone https://github.com/microsoft/vcpkg.git $vcpkgRoot
    }

    Set-Location $vcpkgRoot
    Write-Header "Updating vcpkg"
    git pull

    $bootstrap = Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat'
    if (-not (Test-Path "$vcpkgRoot\vcpkg.exe")) {
        Write-Header "Bootstrapping vcpkg (requires PowerShell/Windows cmd)"
        & $bootstrap 2>&1 | Tee-Object -FilePath "$vcpkgRoot\logs\bootstrap.log"
    } else {
        Write-Header "vcpkg.exe already exists"
    }

    if (-not (Test-Path "$vcpkgRoot\vcpkg.exe")) {
        Write-Error "vcpkg.exe not found after bootstrap. Ensure PowerShell/cmd is available and re-run the script."
        exit 2
    }

    $logsDir = Join-Path $vcpkgRoot 'logs\LaserApp'
    New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

    $ports = @('pkgconf','cairo','librsvg')
    foreach ($port in $ports) {
        $pkg = "$($port):$Triplet"
        $outLog = Join-Path $logsDir "$port-install-out.log"
        $errLog = Join-Path $logsDir "$port-install-err.log"

        Write-Header "Installing $pkg"
        # Run vcpkg install with debug and capture stdout+stderr separately
        & .\vcpkg.exe install $pkg --triplet $Triplet --recurse --debug 2> $errLog | Tee-Object -FilePath $outLog

        if ($LASTEXITCODE -ne 0) {
            Write-Error "Installation of $pkg failed. See logs: $outLog and $errLog"
            exit $LASTEXITCODE
        }
    }

    Write-Header "All ports installed successfully. Logs: $logsDir"
    exit 0

} catch {
    Write-Error "Exception: $_"
    exit 1
}
