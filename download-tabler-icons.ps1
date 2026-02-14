# Download and organize Tabler Icons for LaserApp Shape Library
# This script downloads the latest Tabler Icons and organizes them into the shapes directory

param(
    [string]$ShapesDir = "D:\Github\LaserApp\shapes",
    [string]$TempDir = "$env:TEMP\tabler-icons-download"
)

Write-Host "Tabler Icons Downloader for LaserApp" -ForegroundColor Cyan
Write-Host "====================================`n" -ForegroundColor Cyan

# Create temp directory
if (-not (Test-Path $TempDir)) {
    New-Item -ItemType Directory -Path $TempDir | Out-Null
    Write-Host "Created temp directory: $TempDir" -ForegroundColor Green
}

# Download the latest release zip
Write-Host "`nDownloading Tabler Icons from GitHub..." -ForegroundColor Yellow
$downloadUrl = "https://api.github.com/repos/tabler/tabler-icons/releases/latest"

try {
    $release = Invoke-RestMethod -Uri $downloadUrl -ErrorAction Stop
    $zipUrl = $release.assets | Where-Object { $_.name -match "tabler-icons.*\.zip$" } | Select-Object -First 1 -ExpandProperty browser_download_url
    
    if (-not $zipUrl) {
        Write-Host "Error: Could not find tabler-icons zip file in releases" -ForegroundColor Red
        exit 1
    }
    
    Write-Host "Found release: $($release.tag_name)" -ForegroundColor Green
    Write-Host "Download URL: $zipUrl" -ForegroundColor DarkGray
    
    $zipPath = Join-Path $TempDir "tabler-icons.zip"
    Write-Host "`nDownloading zip file..." -ForegroundColor Yellow
    Invoke-WebRequest -Uri $zipUrl -OutFile $zipPath -ErrorAction Stop
    Write-Host "Downloaded successfully: $zipPath" -ForegroundColor Green
    
    # Extract zip
    Write-Host "`nExtracting files..." -ForegroundColor Yellow
    Expand-Archive -Path $zipPath -DestinationPath $TempDir -Force
    Write-Host "Extracted successfully" -ForegroundColor Green
    
    # Find the icons directory in the extracted files
    $iconsDirs = Get-ChildItem -Path $TempDir -Directory -Recurse | Where-Object { $_.Name -eq "icons" }
    
    if (-not $iconsDirs) {
        Write-Host "Error: Could not find 'icons' directory in extracted files" -ForegroundColor Red
        exit 1
    }
    
    $iconsPath = $iconsDirs[0].FullName
    Write-Host "Found icons directory: $iconsPath" -ForegroundColor Green
    
    # Get all SVG files
    $svgFiles = Get-ChildItem -Path $iconsPath -Filter "*.svg" | Measure-Object
    Write-Host "Total SVG files found: $($svgFiles.Count)" -ForegroundColor Green
    
    # Organize into categories based on naming convention
    # Most tabler icons follow pattern: category-name.svg (e.g., arrow-left.svg, home-2.svg)
    Write-Host "`nOrganizing icons into categories..." -ForegroundColor Yellow
    
    $categories = @{}
    Get-ChildItem -Path $iconsPath -Filter "*.svg" | ForEach-Object {
        $name = $_.BaseName
        # Extract category (everything before the last hyphen or number)
        $parts = $name -split '-'
        
        # Rule: if it starts with a category keyword, use that
        $category = switch -Regex ($name) {
            '^arrow' { 'Arrows' }
            '^chevron|^caret' { 'Navigation' }
            '^star|^heart|^smile|^frown|^thumbs|^hand' { 'Symbols' }
            '^circle|^square|^triangle|^polygon|^hexagon|^diamond' { 'Geometric' }
            '^edit|^pen|^pencil|^eraser|^clipboard' { 'Edit' }
            '^search|^filter|^sort|^eye|^eyeglass' { 'Search' }
            '^trash|^delete|^x-|^minus|^close' { 'Actions' }
            '^plus|^add|^upload|^download|^import|^export' { 'Add' }
            '^box|^package|^folder|^file|^archive' { 'Files' }
            '^home|^building|^map|^navigation|^location' { 'Places' }
            '^user|^users|^profile|^people|^person' { 'People' }
            '^phone|^mail|^message|^comment|^chat|^bell' { 'Communication' }
            '^settings|^gear|^tools|^sliders|^adjustments' { 'Settings' }
            '^play|^pause|^stop|^skip|^music|^volume' { 'Media' }
            '^calendar|^clock|^time|^date|^watch' { 'Time' }
            '^sun|^moon|^cloud|^weather|^wind|^rain|^snow' { 'Weather' }
            default { 'Other' }
        }
        
        if (-not $categories.ContainsKey($category)) {
            $categories[$category] = @()
        }
        $categories[$category] += $_
    }
    
    # Copy files to their category directories
    $totalCopied = 0
    foreach ($category in $categories.Keys | Sort-Object) {
        $categoryDir = Join-Path $ShapesDir $category
        
        # Skip if category already exists (to avoid overwriting)
        if (Test-Path $categoryDir) {
            Write-Host "Category directory already exists: $category (skipping)" -ForegroundColor DarkGray
            continue
        }
        
        # Create category directory
        New-Item -ItemType Directory -Path $categoryDir -Force | Out-Null
        
        # Copy files
        $files = $categories[$category]
        foreach ($file in $files) {
            $destPath = Join-Path $categoryDir $file.Name
            Copy-Item -Path $file.FullName -Destination $destPath -Force
            $totalCopied++
        }
        
        Write-Host "✓ $category`: $($files.Count) icons" -ForegroundColor Green
    }
    
    Write-Host "`n====================================`n" -ForegroundColor Cyan
    Write-Host "Success! Downloaded and organized Tabler Icons" -ForegroundColor Green
    Write-Host "Total icons: $totalCopied" -ForegroundColor Green
    Write-Host "Categories: $($categories.Count)" -ForegroundColor Green
    Write-Host "Location: $ShapesDir" -ForegroundColor Green
    
    # Cleanup
    Write-Host "`nCleaning up temporary files..." -ForegroundColor Yellow
    Remove-Item -Path $TempDir -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "Cleanup complete" -ForegroundColor Green
    
    Write-Host "`nYou can now restart LaserApp to see the new shapes in the Shape Library!" -ForegroundColor Cyan
    
}
catch {
    Write-Host "Error: $_" -ForegroundColor Red
    Write-Host "Note: Make sure you have internet connection and GitHub is accessible" -ForegroundColor Yellow
    exit 1
}
