#!/usr/bin/env python3
import re

with open('main.cpp', 'r', encoding='utf-8') as f:
    content = f.read()

# Fix materiallibrary
content = re.sub(
    r'materialLibraryStatusLabel_\s*=\s*makeChip\s*\(\s*"Material:\s*--"\s*,\s*"Active material\s*\nlibrary"\s*,\s*"Active material library"\s*\)',
    'materialLibraryStatusLabel_ = makeChip("Material: --", "Active material library")',
    content,
    flags=re.DOTALL
)

# Fix raster tools
content = re.sub(
    r'rasterToolsStatusLabel_\s*=\s*makeChip\s*\(\s*"Raster:\s*Idle"\s*,\s*"Image rasterization\s*\nstatus"\s*,\s*"Image rasterization status"\s*\)',
    'rasterToolsStatusLabel_ = makeChip("Raster: Idle", "Image rasterization status")',
    content,
    flags=re.DOTALL
)

# Fix camera
content = re.sub(
    r'cameraStatusChip_\s*=\s*makeChip\s*\(\s*"Camera:\s*--"\s*,\s*"Camera overlay statu\s*\ns"\s*,\s*"Camera\s*\noverlay status"\s*\)',
    'cameraStatusChip_ = makeChip("Camera: --", "Camera overlay status")',
    content,
    flags=re.DOTALL
)

with open('main.cpp', 'w', encoding='utf-8') as f:
    f.write(content)

print('Fixed all triple-argument makeChip calls')
