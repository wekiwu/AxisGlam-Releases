#Requires -Version 5.1
<#
.SYNOPSIS
    Launch AxisGlam and take screenshots of key UI states.

.DESCRIPTION
    Starts AxisGlam.exe, waits for the main window to appear, then executes
    a series of "capture steps" — each step optionally sends keyboard input,
    waits a moment, and captures the app window to a PNG file.

    Extend the $Steps array near the bottom to add or reorder captures.

.PARAMETER OutputDir
    Folder where screenshots are saved (created if it doesn't exist).
    Defaults to <repo>\screenshots\<timestamp>

.PARAMETER ExePath
    Full path to AxisGlam.exe. Defaults to build\Release\AxisGlam.exe.

.PARAMETER StartupWaitSec
    Seconds to wait after launching before the first capture.

.EXAMPLE
    .\take_screenshots.ps1
    .\take_screenshots.ps1 -OutputDir D:\Screenshots\Sprint42
#>

param(
    [string]$ExePath    = "$PSScriptRoot\build\Release\AxisGlam.exe",
    [string]$OutputDir  = "$PSScriptRoot\screenshots\$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss')",
    [int]   $StartupWaitSec = 6
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# Win32 helpers: window capture via PrintWindow (PW_RENDERFULLCONTENT = 2)
# Works correctly with hardware-accelerated / DPI-scaled Qt windows.
# ---------------------------------------------------------------------------
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

Add-Type -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;

public static class WinCapture {
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, ref RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    public static Bitmap Capture(IntPtr hWnd) {
        RECT r = new RECT();
        GetWindowRect(hWnd, ref r);
        int w = Math.Max(r.Right  - r.Left, 1);
        int h = Math.Max(r.Bottom - r.Top,  1);
        var bmp = new Bitmap(w, h, System.Drawing.Imaging.PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp)) {
            IntPtr hdc = g.GetHdc();
            PrintWindow(hWnd, hdc, 2);   // 2 = PW_RENDERFULLCONTENT
            g.ReleaseHdc(hdc);
        }
        return bmp;
    }
}
'@ -ReferencedAssemblies System.Drawing

# ---------------------------------------------------------------------------
# Helper functions
# ---------------------------------------------------------------------------

function Get-AppWindow {
    param([System.Diagnostics.Process]$Process)
    # Refresh and look for a visible main window
    $Process.Refresh()
    if ($Process.MainWindowHandle -ne [IntPtr]::Zero) {
        return $Process.MainWindowHandle
    }
    # Fallback: find by process id among all visible windows
    $hwnd = [IntPtr]::Zero
    foreach ($p in [System.Diagnostics.Process]::GetProcessesByName($Process.ProcessName)) {
        if ($p.Id -eq $Process.Id -and $p.MainWindowHandle -ne [IntPtr]::Zero) {
            $hwnd = $p.MainWindowHandle
            break
        }
    }
    return $hwnd
}

function Wait-ForWindow {
    param([System.Diagnostics.Process]$Process, [int]$TimeoutSec = 30)
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
        $hwnd = Get-AppWindow $Process
        if ($hwnd -ne [IntPtr]::Zero) { return $hwnd }
        Start-Sleep -Milliseconds 500
    }
    throw "Timed out waiting for main window after $TimeoutSec seconds."
}

function Save-Screenshot {
    param([IntPtr]$Hwnd, [string]$FilePath)
    $null = [WinCapture]::SetForegroundWindow($Hwnd)
    Start-Sleep -Milliseconds 300   # let focus settle / repaint
    $bmp = [WinCapture]::Capture($Hwnd)
    $bmp.Save($FilePath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "  Saved: $FilePath"
}

function Send-Keys {
    param([IntPtr]$Hwnd, [string]$Keys, [int]$WaitMs = 800)
    $null = [WinCapture]::SetForegroundWindow($Hwnd)
    Start-Sleep -Milliseconds 200
    [System.Windows.Forms.SendKeys]::SendWait($Keys)
    Start-Sleep -Milliseconds $WaitMs
}

# ---------------------------------------------------------------------------
# Capture step definition
#
# Each step is a hashtable:
#   Name    - filename stem (saved as <index>_<Name>.png)
#   Keys    - (optional) SendKeys string sent BEFORE capture
#   WaitMs  - (optional) extra wait after Keys, before capture (default 800ms)
#   Pre     - (optional) scriptblock run before capture (receives $hwnd)
#
# SendKeys reference (standard Windows notation):
#   {F8}  = F8 key       %  = Alt
#   ^     = Ctrl         +  = Shift
#   {ESC} = Escape       {TAB} = Tab
# ---------------------------------------------------------------------------
$Steps = @(
    @{
        Name   = '01_startup'
        WaitMs = 0
        # No keys — captures the initial state after startup delay
    }
    @{
        Name   = '02_fit_all'
        Keys   = '{F8}'      # Frame All (fit canvas to window)
        WaitMs = 600
    }
    @{
        Name   = '03_layers_open'
        # Toggle the layer table open via the compartment icon.
        # Ctrl+Shift+L is a common layers shortcut — adjust if yours differs.
        Keys   = '^+l'
        WaitMs = 800
    }
    @{
        Name   = '04_layers_and_palette'
        WaitMs = 0           # capture with layers table already open
    }
    @{
        Name   = '05_layers_close'
        Keys   = '^+l'       # toggle off
        WaitMs = 600
    }
    @{
        Name   = '06_zoom_in'
        Keys   = '^='        # Ctrl++ (ZoomIn)
        WaitMs = 400
    }
    @{
        Name   = '07_zoom_in_2'
        Keys   = '^='
        WaitMs = 400
    }
    @{
        Name   = '08_zoom_out_reset'
        Keys   = '{F8}'      # Frame All to reset view
        WaitMs = 600
    }
)

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if (-not (Test-Path $ExePath)) {
    Write-Error "AxisGlam.exe not found at: $ExePath`nBuild the project first."
    exit 1
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
Write-Host "Output folder: $OutputDir"
Write-Host "Launching: $ExePath"

$proc = Start-Process -FilePath $ExePath -PassThru

Write-Host "Waiting for main window (up to 30s)..."
$hwnd = Wait-ForWindow -Process $proc -TimeoutSec 30

Write-Host "Window found (HWND: $hwnd). Waiting $StartupWaitSec s for UI to settle..."
Start-Sleep -Seconds $StartupWaitSec

# Maximise the window for consistent screenshots
[WinCapture]::ShowWindow($hwnd, 3) | Out-Null   # 3 = SW_MAXIMIZE
Start-Sleep -Milliseconds 800

Write-Host "`nRunning capture steps..."
foreach ($step in $Steps) {
    $name   = $step.Name
    $keys   = if ($step.Keys)   { $step.Keys   } else { $null }
    $waitMs = if ($step.WaitMs) { $step.WaitMs } else { 800 }

    Write-Host "  [$name]"

    if ($keys) {
        Send-Keys -Hwnd $hwnd -Keys $keys -WaitMs $waitMs
    } elseif ($waitMs -gt 0) {
        Start-Sleep -Milliseconds $waitMs
    }

    $outFile = Join-Path $OutputDir "$name.png"
    Save-Screenshot -Hwnd $hwnd -FilePath $outFile
}

Write-Host "`nAll done. $($Steps.Count) screenshots saved to:`n  $OutputDir"

# Optional: open the folder in Explorer
Start-Process explorer.exe $OutputDir
