#!/usr/bin/env python3
# Fix the status label calls in main.cpp to have correct signatures

with open('main.cpp', 'r', encoding='utf-8') as f:
    lines = f.readlines()

# Find and fix the status label initialization lines
for i, line in enumerate(lines):
    # Fix zoomStatusLabel_ call
    if 'zoomStatusLabel_ = makeChip("Zoom: -");' in line:
        lines[i] = '        zoomStatusLabel_ = makeChip("Zoom: -", "Current zoom level");\n'
        print(f"Fixed line {i+1}: zoomStatusLabel_")
    
    # Fix cursorStatusLabel_ call
    elif 'cursorStatusLabel_ = makeChip("Cursor: -");' in line:
        lines[i] = '        cursorStatusLabel_ = makeChip("Cursor: -", "Cursor position on canvas");\n'
        print(f"Fixed line {i+1}: cursorStatusLabel_")
    
    # Fix selectionStatusLabel_ call
    elif 'selectionStatusLabel_ = makeChip("Selection: -");' in line:
        lines[i] = '        selectionStatusLabel_ = makeChip("Selection: -", "Selection count and bounds");\n'
        print(f"Fixed line {i+1}: selectionStatusLabel_")
    
    # Fix snapStatusLabel_ call
    elif 'snapStatusLabel_ = makeChip("Snap: -");' in line:
        lines[i] = '        snapStatusLabel_ = makeChip("Snap: -", "Toggle snap to grid/objects");\n'
        print(f"Fixed line {i+1}: snapStatusLabel_")

# Write back
with open('main.cpp', 'w', encoding='utf-8') as f:
    f.writelines(lines)

print('Done fixing status label calls')
