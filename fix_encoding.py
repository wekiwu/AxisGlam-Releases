#!/usr/bin/env python3
import re

# Read the file as binary to preserve all bytes
with open('main.cpp', 'rb') as f:
    content = f.read()

# Decode as UTF-8 with error handling
text = content.decode('utf-8', errors='replace')

# Fix corrupted strings - use simple dash instead of em-dash
# These patterns are what we see in the corrupted file
replacements = [
    ('"Workspace: â€""', '"Workspace: -"'),
    ('"Grid: -€""', '"Grid: -"'),
    ('"Zoom: --"', '"Zoom: -"'),
    ('"Cursor: --"', '"Cursor: -"'),
    ('"Selection: --"', '"Selection: -"'),
    ('"Snap: --"', '"Snap: -"'),
]

for old, new in replacements:
    if old in text:
        print(f"Replacing: {repr(old)} -> {repr(new)}")
        text = text.replace(old, new)
    else:
        print(f"Pattern not found: {repr(old)}")

# Write back as UTF-8
with open('main.cpp', 'w', encoding='utf-8') as f:
    f.write(text)

print('Done fixing encoding issues in main.cpp')
