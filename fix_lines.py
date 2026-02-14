#!/usr/bin/env python3

with open('main.cpp', 'r', encoding='utf-8') as f:
    lines = f.readlines()

# Fix line 50263 (actually index 50262)
if 'materialLibraryStatusLabel_' in lines[50262]:
    # Read the full multiline call
    full_call = lines[50262]
    idx = 50262
    while ')' not in full_call and idx < len(lines) - 1:
        idx += 1
        full_call += lines[idx]
    
    # Fix by removing the duplicate third argument
    fixed = full_call.replace(
        '"Active material library", "Active material library"',
        '"Active material library"'
    )
    
    # Now split back to lines
    new_lines = fixed.split('\n')
    for i, new_line in enumerate(new_lines[:-1]):
        lines[50262 + i] = new_line + '\n'
    if len(new_lines) > len(lines[50262:idx+1]):
        # If it got shorter, adjust
        del lines[50263:idx+1]

# Fix line 50273
if 'rasterToolsStatusLabel_' in lines[50272]:  
    full_call = lines[50272]
    idx = 50272
    while ')' not in full_call and idx < len(lines) - 1:
        idx += 1
        full_call += lines[idx]
    
    fixed = full_call.replace(
        '"Image rasterization status", "Image rasterization status"',
        '"Image rasterization status"'
    )
    
    new_lines = fixed.split('\n')
    for i, new_line in enumerate(new_lines[:-1]):
        lines[50272 + i] = new_line + '\n'
    if len(new_lines) > len(lines[50272:idx+1]):
        del lines[50273:idx+1]

# Fix line 50283 - this one is clear
if 'cameraStatusChip_' in lines[50282]:
    lines[50282] = lines[50282].replace(
        '"Camera overlay status", "Camera overlay status"',
        '"Camera overlay status"'
    )

with open('main.cpp', 'w', encoding='utf-8') as f:
    f.writelines(lines)

print('Fixed makeChip calls by removing duplicate third arguments')
