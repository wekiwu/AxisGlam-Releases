$path = 'D:\Github\LaserApp\test.gcode'

$curX = $null; $curY = $null; $curZ = $null
$rapidF = 3000.0; $feedF = 800.0
$totalG0Dist = 0.0; $totalG1Dist = 0.0
$countG0 = 0; $countG1 = 0

# helper to parse coords
function Parse-XY {
    param($line)
    $x = $null; $y = $null
    if ($line -match 'X\s*([\-0-9\.]+)') { $x = [double]$matches[1] }
    if ($line -match 'Y\s*([\-0-9\.]+)') { $y = [double]$matches[1] }
    return @{X=$x; Y=$y}
}

Get-Content $path | ForEach-Object {
    $ln = $_.Trim()
    if ($ln -match '^(G0|G00)') {
        if ($ln -match 'F\s*([0-9]+(?:\.[0-9]+)?)') { $rapidF = [double]$matches[1] }
        $coords = Parse-XY $ln
        if ($coords.X -ne $null -and $coords.Y -ne $null) {
            if ($curX -ne $null -and $curY -ne $null) {
                $dx = $coords.X - $curX; $dy = $coords.Y - $curY
                $d = [math]::Sqrt($dx*$dx + $dy*$dy)
                $totalG0Dist += $d; $countG0++
            }
            $curX = $coords.X; $curY = $coords.Y
        }
    } elseif ($ln -match '^(G1|G01)') {
        if ($ln -match 'F\s*([0-9]+(?:\.[0-9]+)?)') { $feedF = [double]$matches[1] }
        $coords = Parse-XY $ln
        if ($coords.X -ne $null -and $coords.Y -ne $null) {
            if ($curX -ne $null -and $curY -ne $null) {
                $dx = $coords.X - $curX; $dy = $coords.Y - $curY
                $d = [math]::Sqrt($dx*$dx + $dy*$dy)
                $totalG1Dist += $d; $countG1++
            }
            $curX = $coords.X; $curY = $coords.Y
        }
    } elseif ($ln -match '^G0\s+Z' -or $ln -match '^G00\s+Z') {
        if ($ln -match 'F\s*([0-9]+(?:\.[0-9]+)?)') { $rapidF = [double]$matches[1] }
        if ($ln -match 'Z\s*([\-0-9\.]+)') { $curZ = [double]$matches[1] }
    } elseif ($ln -match '^G1\s+Z' -or $ln -match '^G01\s+Z') {
        if ($ln -match 'F\s*([0-9]+(?:\.[0-9]+)?)') { $feedF = [double]$matches[1] }
        if ($ln -match 'Z\s*([\-0-9\.]+)') { $curZ = [double]$matches[1] }
    }
}

# compute times (seconds)
$timeG0 = 0.0; $timeG1 = 0.0
if ($rapidF -gt 0) { $timeG0 = ($totalG0Dist / $rapidF) * 60.0 }
if ($feedF -gt 0) { $timeG1 = ($totalG1Dist / $feedF) * 60.0 }
$timeTotal = $timeG0 + $timeG1

Write-Output "G0 moves: $countG0, total distance: $([math]::Round($totalG0Dist,3)) mm, time @ $rapidF mm/min = $([math]::Round($timeG0,2)) s"
Write-Output "G1 moves: $countG1, total distance: $([math]::Round($totalG1Dist,3)) mm, time @ $feedF mm/min = $([math]::Round($timeG1,2)) s"
Write-Output "Estimated total motion time: $([math]::Round($timeTotal,2)) s (~$([math]::Round($timeTotal/60.0,2)) min)"

# Also report average speeds
if ($countG0 -gt 0) { Write-Output "Avg G0 segment length: $([math]::Round($totalG0Dist/$countG0,3)) mm" }
if ($countG1 -gt 0) { Write-Output "Avg G1 segment length: $([math]::Round($totalG1Dist/$countG1,3)) mm" }
