#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Remove layer properties toolbar code from main.cpp"""

def remove_toolbar_code():
    with open('d:/Github/LaserApp/main.cpp', 'r', encoding='utf-8') as f:
        lines = f.readlines()
    
    new_lines = []
    i = 0
    while i < len(lines):
        # Lines 33147-33550 (0-indexed: 33146-33549) contain toolbar code
        if 33146 <= i < 33550:
            line = lines[i]
            # Skip lines containing toolbar references or local toolbar variables
            if ('layerPropsToolbar_' in line or 
                (line.strip().startswith('auto *layer') and '=' in line and 'Label' in line) or
                (line.strip().startswith('connect(layer') and ',' in line)):
                i += 1
                continue
        
        new_lines.append(lines[i])
        i += 1
    
    with open('d:/Github/LaserApp/main.cpp', 'w', encoding='utf-8', newline='\n') as f:
        f.writelines(new_lines)
    
    print(f"Removed {len(lines) - len(new_lines)} lines")
    print(f"Original: {len(lines)} lines, New: {len(new_lines)} lines")

if __name__ == '__main__':
    remove_toolbar_code()
