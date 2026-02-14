#!/usr/bin/env python3
# Fix all single-argument makeChip calls in main.cpp

with open('main.cpp', 'r', encoding='utf-8') as f:
    content = f.read()

# Dictionary mapping single-argument calls to two-argument calls
fixes = {
    'machineStatusLabel_ = makeChip("Machine: --");': 'machineStatusLabel_ = makeChip("Machine: --", "Click to change active machine");',
    'materialLibraryStatusLabel_ = makeChip("Material: --"': 'materialLibraryStatusLabel_ = makeChip("Material: --", "Active material library"',
    'rasterToolsStatusLabel_ = makeChip("Raster: Idle"': 'rasterToolsStatusLabel_ = makeChip("Raster: Idle", "Image rasterization status"',
    'cameraStatusChip_ = makeChip("Camera: --"': 'cameraStatusChip_ = makeChip("Camera: --", "Camera overlay status"',
}

count = 0
for old, new in fixes.items():
    if old in content:
        content = content.replace(old, new)
        count += 1
        print(f"Fixed: {old[:50]}...")

if count > 0:
    with open('main.cpp', 'w', encoding='utf-8') as f:
        f.write(content)
    print(f'\nTotal fixes applied: {count}')
else:
    print('No fixes needed or patterns not found')
