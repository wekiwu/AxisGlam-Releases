$file = "d:\Github\LaserApp\main.cpp"
$content = [System.IO.File]::ReadAllText($file, [System.Text.Encoding]::UTF8)

# Find the location to insert the code
$searchPattern = "sb->addPermanentWidget\(machineStatusLabel_\);"
$insertPosition = $content.IndexOf($searchPattern)

if ($insertPosition -eq -1) {
    Write-Host "Pattern not found"
    exit
}

# Move to the end of the addPermanentWidget line
$endOfLine = $content.IndexOf("`n", $insertPosition)
$insertPoint = $endOfLine + 1

# The code to insert
$newCode = @"

		// Material library status pill
		materialLibraryStatusLabel_ = makeChip("Material: —", "Active material library");
		materialLibraryStatusLabel_->setMinimumWidth(120);
		sb->addPermanentWidget(materialLibraryStatusLabel_);

		// Raster tools status pill
		rasterToolsStatusLabel_ = makeChip("Raster: Idle", "Image rasterization status");
		rasterToolsStatusLabel_->setMinimumWidth(110);
		sb->addPermanentWidget(rasterToolsStatusLabel_);

		// Camera status pill
		cameraStatusChip_ = makeChip("Camera: —", "Camera overlay status");
		cameraStatusChip_->setMinimumWidth(130);
		sb->addPermanentWidget(cameraStatusChip_);
"@

# Insert the new code
$newContent = $content.Insert($insertPoint, $newCode)

# Write the file back
[System.IO.File]::WriteAllText($file, $newContent, [System.Text.Encoding]::UTF8)

Write-Host "Status pills added successfully"
