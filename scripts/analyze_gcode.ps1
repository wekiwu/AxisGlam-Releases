$path = 'D:\Github\LaserApp\test.gcode'
$rows = @{}

Get-Content $path | ForEach-Object {
    $ln = $_.Trim()
    if ($ln -match '^(G1|G01)') {
        if ($ln -match '\bS\s*=?\s*([0-9]+(?:\.[0-9]+)?)') {
            $s = [double]$matches[1]
            if ($s -le 0) { return }
            if ($ln -match 'X\s*([\-0-9\.]+).*?Y\s*([\-0-9\.]+)') {
                $x = [double]$matches[1]
                $y = [double]$matches[2]
                $yk = [Math]::Round($y, 3)
                if (-not $rows.ContainsKey($yk)) { $rows[$yk] = @() }
                $rows[$yk] += $x
            }
        }
    }
}

$spans = @()
foreach ($k in $rows.Keys) {
    $xs = $rows[$k]
    $min = ($xs | Measure-Object -Minimum).Minimum
    $max = ($xs | Measure-Object -Maximum).Maximum
    $count = $xs.Count
    $span = $max - $min
    $spans += [PSCustomObject]@{Y=$k; Min=$min; Max=$max; Span=$span; Hits=$count}
}

$spans = $spans | Sort-Object -Property Span -Descending
$rows_count = $spans.Count
$avg = 0
if ($rows_count -gt 0) { $avg = ($spans | Measure-Object -Property Span -Average).Average }

Write-Output "Rows with laser-on: $rows_count"
Write-Output ("Avg span (mm): {0:N3}" -f $avg)
Write-Output ""
Write-Output "Top 10 widest spans:"
$spans | Select-Object -First 10 | ForEach-Object {
    Write-Output ("Y={0:N3}  MinX={1:N3}  MaxX={2:N3}  Span={3:N3}  Hits={4}" -f $_.Y,$_.Min,$_.Max,$_.Span,$_.Hits)
}

# motion counts
$g0 = 0; $g1 = 0
Get-Content $path | ForEach-Object {
    $l = $_.Trim()
    if ($l -match '^(G0|G00)') { $g0++ }
    if ($l -match '^(G1|G01)') { $g1++ }
}

Write-Output ""
Write-Output "Motion counts:"
Write-Output "G0 moves: $g0"
Write-Output "G1 moves: $g1"
