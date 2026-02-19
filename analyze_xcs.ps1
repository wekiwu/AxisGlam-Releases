$j = Get-Content 'D:\Github\LaserApp\IrisBox.xcs' -Raw | ConvertFrom-Json
$c = $j.canvas[0]
Write-Host "Title: $($c.title)"
Write-Host "Display count: $($c.displays.Count)"
Write-Host ""
Write-Host "Layer data:"
$c.layerData | Format-List
Write-Host ""
Write-Host "Display types:"
$c.displays | Group-Object -Property type | Format-Table Name, Count
Write-Host ""
Write-Host "--- First 3 displays ---"
for ($i = 0; $i -lt [Math]::Min(3, $c.displays.Count); $i++) {
    $d = $c.displays[$i]
    Write-Host "Display $i : type=$($d.type) x=$($d.x) y=$($d.y) w=$($d.width) h=$($d.height) angle=$($d.angle)"
    Write-Host "  scale: x=$($d.scale.x) y=$($d.scale.y)"
    Write-Host "  offsetX=$($d.offsetX) offsetY=$($d.offsetY)"
    Write-Host "  layerTag=$($d.layerTag) layerColor=$($d.layerColor)"
    Write-Host "  isClosePath=$($d.isClosePath)"
    Write-Host "  fill: visible=$($d.fill.visible) color=$($d.fill.color) paintType=$($d.fill.paintType)"
    Write-Host "  stroke: visible=$($d.stroke.visible) color=$($d.stroke.color) width=$($d.stroke.width)"
    Write-Host "  isFill=$($d.isFill)"
    Write-Host "  groupTag=$($d.groupTag)"
    Write-Host "  dPath length=$($d.dPath.Length)"
    Write-Host ""
}

Write-Host "--- Group Tags ---"
$groups = $c.displays | Where-Object { $_.groupTag } | Group-Object -Property groupTag
Write-Host "Number of unique groups: $($groups.Count)"
foreach ($g in $groups | Select-Object -First 5) {
    Write-Host "  Group $($g.Name): $($g.Count) displays"
}
Write-Host ""

Write-Host "--- Layer distribution ---"
$c.displays | Group-Object -Property layerTag | Format-Table Name, Count
