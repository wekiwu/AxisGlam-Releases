#!/usr/bin/env python3
# Fix the triple-argument makeChip calls - they should only have 2 arguments

with open('main.cpp', 'r', encoding='utf-8') as f:
    content = f.read()

# Fix the triple-argument calls by removing the duplicate third argument
fixes = [
    (
        'makeChip("Material: --", "Active material\nlibrary", "Active material library")',
        'makeChip("Material: --", "Active material library")'
    ),
    (
        'makeChip("Raster: Idle", "Image rasterization\nstatus", "Image rasterization status")',
        'makeChip("Raster: Idle", "Image rasterization status")'
    ),
    (
        'makeChip("Camera: --", "Camera overlay statu\ns", "Camera\noverlay status")',
        'makeChip("Camera: --", "Camera overlay status")'
    ),
]

count = 0
# Try with various whitespace patterns
import re
patterns = [
    (r'makeChip\("Material: --", "Active material\nlibrary", "Active material library"\)', r'makeChip("Material: --", "Active material library")'),
    (r'makeChip\("Raster: Idle", "Image rasterization\nstatus", "Image rasterization status"\)', r'makeChip("Raster: Idle", "Image rasterization status")'),
    (r'makeChip\("Camera: --", "Camera overlay statu\ns", "Camera\noverlay status"\)', r'makeChip("Camera: --", "Camera overlay status")'),
]

for pattern, replacement in patterns:
    new_content = re.sub(pattern, replacement, content)
    if new_content != content:
        count += 1
        content = new_content
        print(f"Fixed pattern: {pattern[:60]}...")

# Simple text replacements for common patterns
simple_fixes = [
    ('makeChip("Material: --", "Active material\nlibrary", "Active material library")', 'makeChip("Material: --", "Active material library")'),
    ('makeChip("Raster: Idle", "Image rasterization\nstatus", "Image rasterization status")', 'makeChip("Raster: Idle", "Image rasterization status")'),
    ('makeChip("Camera: --", "Camera overlay status", "Camera\noverlay status")', 'makeChip("Camera: --", "Camera overlay status")'),
]

for old, new in simple_fixes:
    if old in content:
        content = content.replace(old, new)
        count += 1
        print(f"Fixed: {old[:50]}...")

with open('main.cpp', 'w', encoding='utf-8') as f:
    f.write(content)

print(f'\nTotal patterns processed: {count}')
