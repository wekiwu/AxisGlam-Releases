#!/usr/bin/env python3
# Fix the makeChip calls by directly replacing problematic lines

with open('main.cpp', 'r', encoding='utf-8') as f:
    lines = f.readlines()

fixed_lines = []
for i, line in enumerate(lines):
    # Only fix lines that have the triple-argument problem
    if 'materialLibraryStatusLabel_ = makeChip' in line and 'statusLabel_' in line:
        # Look at next few lines to see if it's a multi-line call
        full_line = line
        j = i + 1
        while j < len(lines) and ')' not in full_line:
            full_line += lines[j]
            j += 1
        
        # Replace the problematic triple-arg call
        if ', "Active material' in full_line and ', "Active material' in full_line.split(', "Active material')[1]:
            # This is the triple-argument version
            full_line = '\t\tmaterialLibraryStatusLabel_ = makeChip("Material: --", "Active material library");\n'
            # Skip the original lines
            for _ in range(j - i - 1):
                lines.pop(i + 1)
            fixed_lines.append(full_line)
        else:
            fixed_lines.append(line)
    elif 'rasterToolsStatusLabel_ = makeChip' in line and 'statusLabel_'in line:
        full_line = line
        j = i + 1
        while j < len(lines) and ')' not in full_line:
            full_line += lines[j]
            j += 1
        
        if ', "Image rasterization' in full_line and 'Image rasterization' in full_line.split(', "Image rasterization')[1]:
            full_line = '\t\trasterToolsStatusLabel_ = makeChip("Raster: Idle", "Image rasterization status");\n'
            for _ in range(j - i - 1):
                lines.pop(i + 1)
            fixed_lines.append(full_line)
        else:
            fixed_lines.append(line)
    elif 'cameraStatusChip_ = makeChip' in line:
        full_line = line
        j = i + 1
        while j < len(lines) and ')' not in full_line:
            full_line += lines[j]
            j += 1
        
        if ', "Camera overlay' in full_line and full_line.count(', "Camera overlay') > 1:
            full_line = '\t\tcameraStatusChip_ = makeChip("Camera: --", "Camera overlay status");\n'
            for _ in range(j - i - 1):
                lines.pop(i + 1)
            fixed_lines.append(full_line)
        else:
            fixed_lines.append(line)
    else:
        fixed_lines.append(line)

with open('main.cpp', 'w', encoding='utf-8') as f:
    f.writelines(fixed_lines)

print('Fixed makeChip calls')
