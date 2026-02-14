$dir = Join-Path $env:TEMP 'LaserAppDiagnostics'
if (-not (Test-Path $dir)) { Write-Output 'NO_DIR'; exit 1 }
Get-ChildItem $dir -Filter *.png | Sort-Object LastWriteTime | ForEach-Object {
    $f = $_.FullName
    $bmp = [System.Drawing.Bitmap]::FromFile($f)
    $w=$bmp.Width; $h=$bmp.Height; $total=$w*$h; $trans=0; $minx=$w; $miny=$h; $maxx=0; $maxy=0
    for ($y=0;$y -lt $h;$y++) {
        for ($x=0;$x -lt $w;$x++) {
            $c = $bmp.GetPixel($x,$y)
            if ($c.A -eq 0) { $trans++ } else { if ($x -lt $minx) { $minx=$x }; if ($y -lt $miny) { $miny=$y }; if ($x -gt $maxx) { $maxx=$x }; if ($y -gt $maxy) { $maxy=$y } }
        }
    }
    if ($trans -eq $total) { $bbox='ALL_TRANSPARENT' } elseif ($trans -eq 0) { $bbox='NO_TRANSPARENCY' } else { $bbox = "$minx,$miny-$maxx,$maxy" }
    Write-Output ("$($_.Name) $total $trans $bbox")
    $bmp.Dispose()
}
