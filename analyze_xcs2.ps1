$j = Get-Content 'D:\Github\LaserApp\IrisBox.xcs' -Raw | ConvertFrom-Json
$c = $j.canvas[0]

# Find displays with different characteristics
Write-Host "=== Large displays ==="
$sorted = $c.displays | Sort-Object -Property width -Descending | Select-Object -First 3
foreach ($d in $sorted) {
    Write-Host "type=$($d.type) x=$($d.x) y=$($d.y) w=$($d.width) h=$($d.height)"
    Write-Host "  scale: x=$($d.scale.x) y=$($d.scale.y)"
    Write-Host "  offsetX=$($d.offsetX) offsetY=$($d.offsetY)"
    Write-Host "  layerTag=$($d.layerTag)"
    Write-Host "  pivot: x=$($d.pivot.x) y=$($d.pivot.y)"
    Write-Host "  skew: x=$($d.skew.x) y=$($d.skew.y)"
    Write-Host "  localSkew: x=$($d.localSkew.x) y=$($d.localSkew.y)"
    # Show first 200 chars of dPath
    $pathStart = $d.dPath.Substring(0, [Math]::Min(300, $d.dPath.Length))
    Write-Host "  dPath start: $pathStart"
    Write-Host ""
}

Write-Host "=== Red layer displays (first 3) ==="
$red = $c.displays | Where-Object { $_.layerTag -eq '#fe0002' } | Select-Object -First 3
foreach ($d in $red) {
    Write-Host "type=$($d.type) x=$($d.x) y=$($d.y) w=$($d.width) h=$($d.height) angle=$($d.angle)"
    Write-Host "  scale: x=$($d.scale.x) y=$($d.scale.y)"
    Write-Host "  offsetX=$($d.offsetX) offsetY=$($d.offsetY)"
    Write-Host "  fill: visible=$($d.fill.visible) color=$($d.fill.color)"
    Write-Host "  stroke: visible=$($d.stroke.visible) color=$($d.stroke.color)"
    Write-Host "  isFill=$($d.isFill)"
    Write-Host "  isClosePath=$($d.isClosePath)"
    $pathStart = $d.dPath.Substring(0, [Math]::Min(300, $d.dPath.Length))
    Write-Host "  dPath start: $pathStart"
    Write-Host ""
}

Write-Host "=== Rotated displays ==="
$rotated = $c.displays | Where-Object { $_.angle -ne 0 } | Select-Object -First 3
foreach ($d in $rotated) {
    Write-Host "type=$($d.type) x=$($d.x) y=$($d.y) w=$($d.width) h=$($d.height) angle=$($d.angle)"
    Write-Host "  scale: x=$($d.scale.x) y=$($d.scale.y)"
    Write-Host "  offsetX=$($d.offsetX) offsetY=$($d.offsetY)"
    Write-Host "  pivot: x=$($d.pivot.x) y=$($d.pivot.y)"
    Write-Host ""
}

Write-Host "=== Overall bounds ==="
$minX = ($c.displays | Measure-Object -Property x -Minimum).Minimum
$minY = ($c.displays | Measure-Object -Property y -Minimum).Minimum
$maxX = 0; $maxY = 0
foreach ($d in $c.displays) {
    $r = $d.x + $d.width
    $b = $d.y + $d.height
    if ($r -gt $maxX) { $maxX = $r }
    if ($b -gt $maxY) { $maxY = $b }
}
Write-Host "Min: ($minX, $minY)"
Write-Host "Max: ($maxX, $maxY)"
Write-Host "Size: $($maxX - $minX) x $($maxY - $minY)"
