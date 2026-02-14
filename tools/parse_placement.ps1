$paths = @()
$paths += 'C:\Users\glammy\AppData\Local\LaserAppDiagnostics\placement.csv'
$paths += "$env:TEMP\LaserAppDiagnostics\placement.csv"
$paths = @()
$paths += 'C:\Users\glammy\AppData\Local\LaserAppDiagnostics\placement.csv'
$paths += "$env:TEMP\LaserAppDiagnostics\placement.csv"
foreach ($p in $paths) {
    if (Test-Path $p) {
        Write-Output "=== $p ==="
        $rows = Import-Csv $p
        $count = 0
        $sum_dx_scene = 0.0; $sum_dy_scene = 0.0; $sum_dx_item = 0.0; $sum_dy_item = 0.0
        foreach ($r in $rows) {
            $count++
            $stx = [double]$r.shape_translate_x
            $sty = [double]$r.shape_translate_y
            $ipx = [double]$r.item_pos_x
            $ipy = [double]$r.item_pos_y
            $sbrx = [double]$r.scene_br_x
            $sbry = [double]$r.scene_br_y
            $dx_scene = $sbrx - $stx
            $dy_scene = $sbry - $sty
            $dx_item = $ipx - $stx
            $dy_item = $ipy - $sty
            $sum_dx_scene += $dx_scene
            $sum_dy_scene += $dy_scene
            $sum_dx_item += $dx_item
            $sum_dy_item += $dy_item
            Write-Output ("row {0}: index={1} id='{2}' dx_scene={3:N6} dy_scene={4:N6} dx_item={5:N6} dy_item={6:N6}" -f $count,$r.index,$r.id,$dx_scene,$dy_scene,$dx_item,$dy_item)
        }
        if ($count -gt 0) {
            Write-Output ("SUMMARY: rows={0} mean_dx_scene={1:N6} mean_dy_scene={2:N6} mean_dx_item={3:N6} mean_dy_item={4:N6}" -f $count,($sum_dx_scene/$count),($sum_dy_scene/$count),($sum_dx_item/$count),($sum_dy_item/$count))
        } else {
            Write-Output "CSV empty"
        }
        Write-Output "PNG files in same dir:"
        Get-ChildItem -Path (Split-Path $p) -Filter *.png -File | ForEach-Object { Write-Output " - $($_.Name)" }
    } else {
        Write-Output "MISSING: $p"
    }
}
                    $dx_scene = $sbrx - $stx
